// Everything that needs the device: start-up, the screen, the buttons, sleep, and commands
// over USB. The reader itself is App (app.h).
#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <SDCardManager.h>
#include <XteinkDetect.h>
#include <esp_rom_crc.h>
#include <esp_sleep.h>
#include <esp_system.h>

#include "app.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {

constexpr auto& kPins = BoardConfig::XTEINK_X3.display;
EInkDisplay display(kPins.sclk, kPins.mosi, kPins.cs, kPins.dc, kPins.rst, kPins.busy);

// The buttons are read by a task of their own, so a press made while the screen refreshes
// is kept. After input.begin(), only that task may use `input`.
InputManager input;
struct Press {
  uint32_t ms;
  Button button;
};
QueueHandle_t presses;

// InputManager's numbers happen to be in the same order as ours.
static_assert(InputManager::BTN_BACK == int(Button::kFirst) && InputManager::BTN_CONFIRM == int(Button::kSecond) &&
              InputManager::BTN_LEFT == int(Button::kUp) && InputManager::BTN_RIGHT == int(Button::kDown) &&
              InputManager::BTN_UP == int(Button::kLeftSide) && InputManager::BTN_DOWN == int(Button::kRightSide) &&
              InputManager::BTN_POWER == int(Button::kPower));

// Holding power and pressing any other button saves the screen to the card. So power sleeps
// when it is let go, not when it goes down, and only if no other button came while it was held.
constexpr Button kShot = Button(int(Button::kPower) + 1);

void watchButtons(void*) {
  // The press that woke the X3 may still be held, and must not put it back to sleep.
  bool powerReady = false, powerHeld = false, shotTaken = false;
  auto send = [](Button b) {
    const Press p{millis(), b};
    xQueueSend(presses, &p, 0);
  };
  for (;;) {
    input.update();
    for (int b = 0; b <= int(Button::kPower); ++b) {
      if (!input.wasPressed(b)) continue;
      if (b == int(Button::kPower)) {
        if (powerReady) powerHeld = true, shotTaken = false;
      } else if (powerHeld) {
        send(kShot);
        shotTaken = true;
      } else {
        send(Button(b));
      }
    }
    const bool powerDown = input.isPowerButtonPhysicallyPressed() || input.isPressed(InputManager::BTN_POWER);
    if (powerHeld && !powerDown) {
      if (!shotTaken) send(Button::kPower);
      powerHeld = false;
    }
    if (!powerDown) powerReady = true;
    vTaskDelay(pdMS_TO_TICKS(4));
  }
}

int batteryPercent() {
  static int last = -1;
  static uint32_t at = 0;
  if (last < 0 || millis() - at > 30000) {
    uint16_t now = 0;
    static BatteryMonitor battery;
    if (battery.readPercentageChecked(now)) last = now;
    at = millis();
  }
  return last;
}

App* app = nullptr;
uint32_t lastPress = 0;
uint32_t slowest = 0;  // from a press to its screen, since the last `info`

// How long a write to USB may wait for room. A computer that has the cable but no program
// reading would otherwise hold up every line of the log, for a second each, so the log never
// waits and loses lines. Only the answer to a command waits, since someone is reading.
constexpr uint32_t kLogWait = 0, kAnswerWait = 50;

void put(Refresh r, uint32_t since) {
  if (r == Refresh::kNone) return;
  const uint32_t start = millis();
  display.displayBuffer(r == Refresh::kClean ? EInkDisplay::HALF_REFRESH : EInkDisplay::FAST_REFRESH);
  if (since) slowest = std::max(slowest, uint32_t(millis() - since));
  Serial.printf("%s refresh %u ms", r == Refresh::kClean ? "clean" : "fast", unsigned(millis() - start));
  if (since) Serial.printf(", %u ms from the press", unsigned(millis() - since));
  Serial.println();
}

// Does not come back: waking starts the program again. `seconds` wakes it without the
// button, for tests.
void goToSleep(uint32_t seconds = 0) {
  setCpuFrequencyMhz(160);
  const uint32_t start = millis();
  app->sleep();
  Serial.printf("sleep screen drawn in %u ms, lowest free memory %u\n", unsigned(millis() - start),
                unsigned(ESP.getMinFreeHeap()));
  display.displayBuffer(EInkDisplay::HALF_REFRESH);
  display.deepSleep();
  Serial.setTxTimeoutMs(kAnswerWait);  // at 0 a flush throws the text away
  Serial.flush();
  Serial.end();
  freeink::PowerManager::waitForPowerButtonRelease();
  freeink::PowerManager::powerDownRailsForSleep();  // the card's switch is also the battery's
  freeink::PowerManager::armPowerButtonWakeup();
  if (seconds) esp_sleep_enable_timer_wakeup(uint64_t(seconds) * 1000000);
  freeink::PowerManager::deepSleep();
}

void shot() {
  static const char k64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const uint8_t* f = display.getFrameBuffer();
  Serial.printf("shot begin %d\n", Canvas::kFrameBytes);
  char line[133];
  for (int at = 0; at < Canvas::kFrameBytes; at += 99) {  // a panel row, 99 bytes, is 132 characters
    int o = 0;
    for (int i = 0; i < 99; i += 3) {
      const uint32_t v = f[at + i] << 16 | f[at + i + 1] << 8 | f[at + i + 2];
      for (int s = 18; s >= 0; s -= 6) line[o++] = k64[v >> s & 63];
    }
    line[o] = 0;
    Serial.printf("shot %s\n", line);
    Serial.flush();
  }
  Serial.println("shot end");
}

void info() {
  Serial.printf("%s\n", app->about().c_str());
  Serial.printf("board %s, panel %s, battery %d%%, card %s, up %u s, started by %d after sleep %d\n",
                BoardConfig::ACTIVE.name, display.getControllerName(), batteryPercent(),
                SdMan.ready() ? "ready" : "missing", unsigned(millis() / 1000), int(esp_reset_reason()),
                int(esp_sleep_get_wakeup_cause()));
  Serial.printf("slowest press %u ms\n", unsigned(slowest));
  slowest = 0;
  Serial.printf("memory free %u, largest block %u, lowest free %u, loop stack left %u\n", unsigned(ESP.getFreeHeap()),
                unsigned(ESP.getMaxAllocHeap()), unsigned(ESP.getMinFreeHeap()),
                unsigned(uxTaskGetStackHighWaterMark(nullptr)));
}

bool idle = false;  // the last look for work found none
bool answerWhenIdle = false;

// Takes a file from the computer: "put SIZE CRC32 PATH", then the bytes, a piece at a time.
// Each piece waits for the answer to the one before, so none is lost while the card writes.
// It goes in under another name until all of it is there and matches.
constexpr uint32_t kPiece = 1024;

void take(const String& line) {
  unsigned size = 0, crc = 0;
  int at = 0;
  if (sscanf(line.c_str(), "put %u %x %n", &size, &crc, &at) != 2 || !at || line[at] != '/') {
    Serial.println("put failed: expected put SIZE CRC32 /PATH");
    return;
  }
  const std::string path = line.c_str() + at;
  if (card::exists(path)) {
    Serial.println("put failed: the card has a file with that name");
    return;
  }
  const std::string part = path + ".new";
  card::File f;
  if (!f.create(part)) {
    Serial.println("put failed: the card did not take the file");
    return;
  }
  const char* wrong = nullptr;
  uint8_t piece[kPiece];
  uint32_t sum = 0;
  Serial.setTimeout(5000);
  Serial.printf("send %u\n", unsigned(kPiece));
  for (uint32_t done = 0; done < size && !wrong;) {
    const uint32_t want = std::min(kPiece, uint32_t(size - done));
    if (Serial.readBytes(piece, want) != want) wrong = "the computer stopped sending";
    else if (!f.append(piece, want)) wrong = "the card did not take it all";
    else {
      sum = esp_rom_crc32_le(sum, piece, want);
      done += want;
      Serial.printf("got %u\n", unsigned(done));
    }
  }
  if (!f.close() && !wrong) wrong = "the card did not take it all";
  if (!wrong && sum != crc) wrong = "what arrived is not what was sent";
  if (!wrong && !card::rename(part, path)) wrong = "the card did not take the name";
  if (wrong) {
    card::remove(part);
    Serial.printf("put failed: %s\n", wrong);
  } else {
    Serial.println("put done");
  }
}

void command(const String& line) {
  const int n = line.substring(line.indexOf(' ') + 1).toInt();
  if (line.startsWith("press ")) {  // 7 is power with another button: a screenshot
    const Press p{millis(), Button(constrain(n, 0, 7))};
    xQueueSend(presses, &p, 0);
  } else if (line == "wait") {  // answers once nothing is left to do
    idle = false;
    answerWhenIdle = true;
    return;
  } else if (line == "shot") {
    shot();
  } else if (line == "info") {
    info();
  } else if (line.startsWith("put ")) {
    take(line);
  } else if (line == "try" || line.startsWith("try ")) {
    app->tryBooks([](const std::string& s) { Serial.printf("%s, memory lowest %u\n", s.c_str(), unsigned(ESP.getMinFreeHeap())); },
                  line == "try" ? -1 : n);
    idle = false;
  } else if (line == "sleep" || line.startsWith("sleep ")) {
    Serial.println("ok");
    goToSleep(line == "sleep" ? 0 : uint32_t(n));
  } else {
    Serial.println("unknown command");
  }
  Serial.println("ok");
}

}  // namespace

void setup() {
  Memory::reserveWorkspace();  // while memory is still in one piece
  BoardConfig::holdPowerRails();
  Serial.setTxTimeoutMs(kLogWait);
  Serial.setTxBufferSize(1024);
  Serial.setRxBufferSize(kPiece);  // what is past this is lost
  Serial.begin(115200);
  freeink::selectXteinkDevice();
  input.begin();
  presses = xQueueCreate(16, sizeof(Press));
  xTaskCreate(watchButtons, "buttons", 3072, nullptr, 2, nullptr);
  SdMan.begin();
  display.setDisplayX3();
  display.begin();
  // One full clean at start-up. The driver would do two, and the second, about 2 s, would
  // land on the first press.
  display.skipInitialResync();
  display.requestResync();
  app = new App(Canvas(display.getFrameBuffer()),
                App::Host{batteryPercent, [] { return uint32_t(millis()); },
                          [] { return uxQueueMessagesWaiting(presses) > 0; }});
  const esp_reset_reason_t why = esp_reset_reason();
  app->start(why != ESP_RST_PANIC && why != ESP_RST_INT_WDT && why != ESP_RST_TASK_WDT && why != ESP_RST_WDT);
  lastPress = millis();
  Serial.printf("started in %u ms\n", unsigned(millis()));
}

void loop() {
  Press p;
  uint32_t since = 0;
  while (xQueueReceive(presses, &p, 0)) {
    if (getCpuFrequencyMhz() != 160) setCpuFrequencyMhz(160);
    if (p.button == Button::kPower) goToSleep();
    if (p.button == kShot) {
      const uint32_t start = millis();
      app->saveScreen();
      Serial.printf("screenshot saved in %u ms\n", unsigned(millis() - start));
      lastPress = millis();
      idle = false;
      continue;
    }
    if (!since) since = p.ms;
    app->press(p.button);
    lastPress = millis();
    idle = false;
  }
  put(app->draw(), since);
  static String line;
  while (Serial.available()) {
    const char ch = char(Serial.read());
    if (ch == '\n') {
      Serial.setTxTimeoutMs(kAnswerWait);
      command(line);
      Serial.setTxTimeoutMs(kLogWait);
      line = "";
    } else if (ch != '\r') line += ch;
  }
  // The check for a cable drops out for moments at a time, so only believe a long absence.
  static uint32_t cableSeen = 0;
  if (Serial.isPlugged()) cableSeen = millis();
  if (!idle) idle = !app->work();
  if (idle) {
    if (answerWhenIdle) answerWhenIdle = false, Serial.println("ok");
    // Slower while there is nothing to do. USB needs no less than 80 MHz.
    if (millis() - lastPress > 3000 && getCpuFrequencyMhz() != 80) setCpuFrequencyMhz(80);
    // It stays awake on a computer's cable, so tests can reach it.
    if (millis() - lastPress > uint32_t(app->sleepMinutes()) * 60000 && millis() - cableSeen > 5000) goToSleep();
    delay(5);
  }
}
