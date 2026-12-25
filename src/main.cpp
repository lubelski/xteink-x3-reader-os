// The first test on a real X3: is Compact large enough, how fast does the selection move,
// and can the book engine lay out a real chapter in this chip's memory? It writes only a
// cache folder of its own on the memory card.
//
// The buttons come first: each press is shown and counted. From there the first front
// button steps through the tests. In the page test the right rocker and the side buttons
// change the font; in the list the rocker moves the selection; in the book test both turn
// pages.
//
// Over USB (scripts/device.py): press N, presses, shot, info, chapters, open N, book N.
#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <FreeInkBook.h>
#include <InputManager.h>
#include <SDCardManager.h>
#include <XteinkDetect.h>
#include <cache/PageCache.h>
#include <layout/ChapterLayout.h>

#include <algorithm>
#include <string>
#include <vector>

#include "book_font.h"
#include "test_screens.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

using namespace freeink::book;

namespace {

constexpr auto& kPins = BoardConfig::XTEINK_X3.display;
EInkDisplay display(kPins.sclk, kPins.mosi, kPins.cs, kPins.dc, kPins.rst, kPins.busy);

// The buttons are read by a task of their own, so a press made while the screen refreshes
// is kept. After input.begin(), only that task may use `input`.
InputManager input;
struct Press {
  uint32_t ms;
  int button;
  int raw1, raw2;  // both button readings, 0 to 4095, about 4095 with nothing pressed
};
QueueHandle_t presses;
Press pressLog[32];  // the latest, for the `presses` command
uint32_t pressCount = 0;
int counts[kButtonCount] = {};
int lastButton = -1;

void watchButtons(void*) {
  for (;;) {
    input.update();
    for (int b = 0; b < kButtonCount; ++b) {
      if (!input.wasPressed(b)) continue;
      InputManager::ButtonAdcSample one{}, two{};
      input.readButtonAdc(one, two);
      const Press p{millis(), b, one.raw, two.raw};
      xQueueSend(presses, &p, 0);
    }
    vTaskDelay(pdMS_TO_TICKS(4));
  }
}

enum Test { kButtons, kPage, kList, kBook, kTestCount };
int test = kButtons;
int family = kCompact;
int selected = -1;
const char* kCacheDir = "/.xteink-x3-reader-os";

// ---- The memory card, as the book engine wants it ----

class CardBook : public BookSource {
 public:
  bool open(const char* path) {
    file_.close();
    file_ = SdMan.open(path);
    return bool(file_);
  }
  int32_t readAt(uint64_t at, void* dst, uint32_t len) override {
    return file_.seekSet(at) ? file_.read(dst, len) : -1;
  }
  uint64_t size() const override { return file_.fileSize(); }

 private:
  FsFile file_;
};

class CardCache : public CacheStorage {
 public:
  bool exists(const char* n) override { return SdMan.exists(path(n).c_str()); }
  bool remove(const char* n) override { return SdMan.remove(path(n).c_str()); }
  int64_t fileSize(const char* n) override { return openRead(n) ? int64_t(read_.fileSize()) : -1; }
  int32_t readAt(const char* n, uint32_t at, void* dst, uint32_t len) override {
    return openRead(n) && read_.seekSet(at) ? read_.read(dst, len) : -1;
  }
  bool beginWrite(const char* n) override {
    closeRead();
    name_ = path(n);
    write_ = SdMan.open((name_ + ".new").c_str(), O_RDWR | O_CREAT | O_TRUNC);
    return bool(write_);
  }
  bool write(const void* data, uint32_t len) override { return write_.write(data, len) == len; }
  bool endWrite() override {
    if (!write_.close()) return false;
    SdMan.remove(name_.c_str());
    return SdMan.rename((name_ + ".new").c_str(), name_.c_str());
  }

 private:
  std::string path(const char* n) { return std::string(kCacheDir) + "/" + n; }
  bool openRead(const char* n) {
    if (read_ && open_ == n) return true;
    closeRead();
    read_ = SdMan.open(path(n).c_str());
    open_ = n;
    return bool(read_);
  }
  void closeRead() { read_.close(), open_.clear(); }
  FsFile read_, write_;
  std::string name_, open_;
};

// Notes when the first page is ready, on its way to the cache.
class TimedSink : public PageSink {
 public:
  TimedSink(PageCacheWriter& next, uint32_t start) : next_(next), start_(start) {}
  void onAnchor(uint32_t id, uint32_t at) override { next_.onAnchor(id, at); }
  bool onPage(const Page& p) override {
    const bool ok = next_.onPage(p);
    if (!pages++) firstMs = millis() - start_;
    return ok;
  }
  uint32_t pages = 0, firstMs = 0;

 private:
  PageCacheWriter& next_;
  uint32_t start_;
};

// ---- The book test ----

struct Memory {
  uint8_t* at = nullptr;
  Arena arena;
  bool take(size_t bytes) {
    at = static_cast<uint8_t*>(malloc(bytes));
    if (at) arena.init(at, bytes);
    return at;
  }
  void give() { free(at), at = nullptr, arena.init(nullptr, 0); }
};

std::vector<std::string> books;
size_t bookIndex = 0;
CardBook source;
CardCache cache;
Book book;
bool bookOpen = false;
Memory bookMemory;
BookPixelFont bookFont(kCompact);
PageCacheReader pages;
Memory pagesMemory;
int chapter = 0;
uint32_t pageAt = 0;
std::string problem;

void findBooks(const char* dir, int depth) {
  FsFile d = SdMan.open(dir);
  if (!d || !d.isDirectory()) return;
  FsFile f;
  while (books.size() < 100 && f.openNext(&d, O_RDONLY)) {
    char name[256];
    f.getName(name, sizeof name);
    const std::string path = std::string(dir) == "/" ? std::string("/") + name : std::string(dir) + "/" + name;
    if (name[0] != '.') {
      if (f.isDirectory()) {
        if (depth > 0) findBooks(path.c_str(), depth - 1);
      } else if (path.size() > 5 && strcasecmp(path.c_str() + path.size() - 5, ".epub") == 0) {
        books.push_back(path);
      }
    }
    f.close();
  }
}

void heap(const char* when) {
  Serial.printf("heap %s: free %u, largest block %u, lowest free %u\n", when, unsigned(ESP.getFreeHeap()),
                unsigned(ESP.getMaxAllocHeap()), unsigned(ESP.getMinFreeHeap()));
}

const ZipEntry* chapterEntry(int i) {
  const ManifestItem* item = book.spineItem(i);
  return item ? book.zip().find(item->href) : nullptr;
}

bool openChapter(int i, bool rebuild) {
  const ZipEntry* entry = chapterEntry(i);
  if (!entry) return false;
  pagesMemory.give();
  pages = PageCacheReader();

  LayoutParams p;
  p.pageWidth = Canvas::kWidth;
  p.pageHeight = Canvas::kHeight;
  p.marginLeft = p.marginRight = 20;
  p.marginTop = 24;
  p.marginBottom = 16;
  bookFont.setFamily(FontFamily(family));
  p.baseSizePx = bookFont.base();
  p.font = &bookFont;
  p.paragraphSpacingPct = 50;
  const uint32_t generation = layoutGenerationHash(p, 0x58330000u + family);
  char part[40];
  pageCacheName(uint16_t(i), generation, part, sizeof part);
  const std::string name = "b" + std::to_string(bookIndex) + "-" + part;

  if (rebuild || !cache.exists(name.c_str())) {
    Memory layout, parse;
    const bool got = layout.take(56 * 1024) && parse.take(52 * 1024);
    heap("while laying out");
    BookStatus status = BookStatus::OutOfMemory;
    if (got) {
      const uint32_t start = millis();
      PageCacheWriter writer;
      if (writer.begin(cache, name.c_str(), generation, layout.arena)) {
        TimedSink sink(writer, start);
        uint32_t chars = 0;
        status = ChapterLayout::layout(source, book.zip(), *entry, book.spineItem(i)->href, p, layout.arena, sink,
                                       nullptr, &chars, &parse.arena);
        writer.setTotalChars(chars);
        if (status == BookStatus::Ok && !writer.finish()) status = BookStatus::IoError;
        Serial.printf("chapter %d: %s, %u bytes, %u pages, first page %u ms, all %u ms, memory %u + %u\n", i,
                      bookStatusName(status), unsigned(entry->uncompressedSize), unsigned(sink.pages),
                      unsigned(sink.firstMs), unsigned(millis() - start), unsigned(layout.arena.highWater()),
                      unsigned(parse.arena.highWater()));
      } else {
        status = BookStatus::IoError;
      }
    }
    layout.give();
    parse.give();
    if (status != BookStatus::Ok) {
      problem = std::string("Chapter ") + std::to_string(i) + ": " + bookStatusName(status);
      return false;
    }
  }
  if (!pagesMemory.take(24 * 1024)) return problem = "No memory to read pages.", false;
  const BookStatus status = pages.open(cache, name.c_str(), generation, pagesMemory.arena);
  if (status != BookStatus::Ok) return problem = std::string("Pages: ") + bookStatusName(status), false;
  chapter = i;
  pageAt = 0;
  problem.clear();
  return true;
}

void openBook(size_t index) {
  pagesMemory.give();
  bookMemory.give();
  bookOpen = false;
  if (index >= books.size()) {
    problem = "No EPUB was found on the memory card.";
    return;
  }
  bookIndex = index;
  heap("before the book");
  Memory scratch;
  BookStatus status = BookStatus::OutOfMemory;
  const uint32_t start = millis();
  if (bookMemory.take(48 * 1024) && scratch.take(64 * 1024)) {
    if (!source.open(books[index].c_str())) status = BookStatus::IoError;
    else status = book.open(source, bookMemory.arena, scratch.arena);
  }
  Serial.printf("book %u: %s, %u bytes, %u chapters, %u contents, %u ms, memory %u + %u\n", unsigned(index),
                bookStatusName(status), unsigned(source.size()), unsigned(book.spineCount()),
                unsigned(book.tocCount()), unsigned(millis() - start), unsigned(bookMemory.arena.highWater()),
                unsigned(scratch.arena.highWater()));
  scratch.give();
  if (status != BookStatus::Ok) {
    problem = std::string("The book did not open: ") + bookStatusName(status);
    return;
  }
  bookOpen = true;
  for (size_t i = 0; i < book.spineCount(); ++i) {
    const ZipEntry* e = chapterEntry(int(i));
    if (e && e->uncompressedSize > 8 * 1024) {
      openChapter(int(i), false);
      return;
    }
  }
  openChapter(0, false);
}

void drawBook(Canvas& c) {
  if (!bookOpen && problem.empty()) openBook(bookIndex);
  Arena& memory = pagesMemory.arena;
  const size_t mark = memory.mark();
  Page p{};
  if (problem.empty()) {
    const BookStatus status = pages.readPage(pageAt, memory, &p);
    if (status != BookStatus::Ok) problem = std::string("Page: ") + bookStatusName(status);
  }
  if (!problem.empty()) {
    const char* lines[] = {problem.c_str()};
    drawLines(c, "A book from the card", lines, 1);
    problem.clear();
    return;
  }
  c.clear();
  for (int i = 0; i < p.runCount; ++i) {
    const PageTextRun& r = p.runs[i];
    c.text(bookFont.face(r.sizePx, r.styleFlags), r.x, r.baselineY, r.text, r.len);
  }
  memory.release(mark);
}

void turn(int by) {
  if (!bookOpen) return;
  const int64_t to = int64_t(pageAt) + by;
  if (to >= 0 && to < pages.pageCount()) {
    pageAt = uint32_t(to);
  } else if (chapter + by >= 0 && chapter + by < int(book.spineCount())) {
    if (openChapter(chapter + by, false) && by < 0 && pages.pageCount()) pageAt = pages.pageCount() - 1;
  }
}

// ---- Drawing and buttons ----

void draw(EInkDisplay::RefreshMode mode = EInkDisplay::FAST_REFRESH) {
  Canvas c(display.getFrameBuffer());
  const uint32_t start = micros();
  if (test == kButtons) drawButtons(c, counts, lastButton);
  if (test == kPage) drawPage(c, FontFamily(family));
  if (test == kList) drawContents(c, selected);
  if (test == kBook) drawBook(c);
  const uint32_t drawn = micros();
  display.displayBuffer(mode);
  Serial.printf("test %d: draw %u ms, screen %u ms\n", test, unsigned((drawn - start) / 1000),
                unsigned((micros() - drawn) / 1000));
}

// What the screen needs after a press. Several presses can share one refresh.
enum Redraw { kNone, kChanged, kNewScreen };

Redraw press(int button) {
  Serial.printf("button %d %s\n", button, InputManager::getButtonName(button));
  if (button < 0 || button >= kButtonCount) return kNone;
  const bool again = button == lastButton;
  lastButton = button;
  ++counts[button];
  const bool up = button == InputManager::BTN_LEFT, down = button == InputManager::BTN_RIGHT;
  const bool back = up || button == InputManager::BTN_UP, on = down || button == InputManager::BTN_DOWN;
  if (button == InputManager::BTN_BACK && (test != kButtons || again)) {
    test = (test + 1) % kTestCount;
    lastButton = -1;
    return kNewScreen;
  }
  if (test == kButtons) return kChanged;
  if (test == kPage && (back || on)) {
    family = (family + (on ? 1 : kFamilyCount - 1)) % kFamilyCount;
  } else if (test == kList && (up || down)) {
    selected = selected < 0 ? (down ? 0 : kContentsCount - 1)
                            : (selected + (down ? 1 : kContentsCount - 1)) % kContentsCount;
  } else if (test == kBook && (back || on)) {
    turn(on ? 1 : -1);
  } else {
    return kNone;
  }
  return kChanged;
}

void show(Redraw what) {
  if (what != kNone) draw(what == kNewScreen ? EInkDisplay::HALF_REFRESH : EInkDisplay::FAST_REFRESH);
}

// ---- Commands over USB ----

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
  BatteryMonitor battery;
  Serial.printf("board %s, panel %s, battery %u%%\n", BoardConfig::ACTIVE.name, display.getControllerName(),
                unsigned(battery.readPercentage()));
  Serial.printf("card %s, %u books\n", SdMan.ready() ? "ready" : "missing", unsigned(books.size()));
  heap("now");
}

void command(const String& line) {
  const int n = line.substring(line.indexOf(' ') + 1).toInt();
  if (line.startsWith("press ")) show(press(n));
  else if (line == "shot") shot();
  else if (line == "info") info();
  else if (line == "books") {
    for (size_t i = 0; i < books.size(); ++i) Serial.printf("%u %s\n", unsigned(i), books[i].c_str());
  } else if (line == "presses") {
    for (uint32_t i = pressCount > 32 ? pressCount - 32 : 0; i < pressCount; ++i) {
      const Press& p = pressLog[i % 32];
      Serial.printf("%u ms: %s, readings %d and %d\n", unsigned(p.ms), InputManager::getButtonName(p.button), p.raw1,
                    p.raw2);
    }
  } else if (line == "chapters") {  // lay out every chapter again, for the timings
    if (!bookOpen) openBook(bookIndex);
    for (size_t i = 0; bookOpen && i < book.spineCount(); ++i) openChapter(int(i), true);
  } else if (line.startsWith("open ")) {
    if (!bookOpen) openBook(bookIndex);
    test = kBook;
    openChapter(n, false);
    draw();
  } else if (line.startsWith("book ")) {
    test = kBook;
    problem.clear();
    openBook(size_t(n));
    draw();
  } else {
    Serial.println("unknown command");
  }
  Serial.println("ok");
}

}  // namespace

void setup() {
  Serial.setTxTimeoutMs(50);
  Serial.begin(115200);
  delay(300);
  freeink::selectXteinkDevice();
  input.begin();
  presses = xQueueCreate(16, sizeof(Press));
  xTaskCreate(watchButtons, "buttons", 3072, nullptr, 2, nullptr);
  if (SdMan.begin()) {
    SdMan.ensureDirectoryExists(kCacheDir);
    findBooks("/", 2);
    std::sort(books.begin(), books.end());
  }
  display.setDisplayX3();
  display.begin();
  // One full clean at start-up. The driver would do two, and the second, about 2 s, would
  // land on the first press.
  display.skipInitialResync();
  display.requestResync();
  info();
  draw(EInkDisplay::FULL_REFRESH);
}

void loop() {
  Press p;
  Redraw need = kNone;
  uint32_t since = 0;
  while (xQueueReceive(presses, &p, 0)) {
    pressLog[pressCount++ % 32] = p;
    if (!since) since = p.ms;
    need = std::max(need, press(p.button));
  }
  show(need);
  if (need != kNone) Serial.printf("press to finished: %u ms\n", unsigned(millis() - since));
  static String line;
  while (Serial.available()) {
    const char ch = char(Serial.read());
    if (ch == '\n') command(line), line = "";
    else if (ch != '\r') line += ch;
  }
  delay(5);
}
