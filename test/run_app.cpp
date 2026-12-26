// The whole app on a computer, with a folder for a memory card and a list of things to do.
//   run_app CARD OUT step...
// Steps: 0 to 6 do a job (first, go, up, down, left side, right side, power) with whichever
// button has it on that screen, "b0" to "b6" press the button in that place,
// "wait" finishes all the work there is, "=name" saves the screen, "?" says where it is,
// "?text" fails unless what it says has that text in it, "restart" sleeps and wakes,
// "sleep=name" saves the sleep screen on the way, and "shot" is power with another button:
// the screen goes to the card.
#include <stdio.h>
#include <stdlib.h>

#include <memory>
#include <string>
#include <vector>

#include "../src/app.h"
#include "../src/card.h"

static std::vector<uint8_t> frame(Canvas::kFrameBytes, 0xFF);
static uint32_t clockMs = 0;

static bool save(const std::string& path) {
  Canvas c(frame.data());
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  fprintf(f, "P1\n%d %d\n", Canvas::kWidth, Canvas::kHeight);
  for (int y = 0; y < Canvas::kHeight; ++y) {
    for (int x = 0; x < Canvas::kWidth; ++x) fputc(c.isBlack(x, y) ? '1' : '0', f);
    fputc('\n', f);
  }
  return fclose(f) == 0;
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  card::root = argv[1];
  const std::string out = std::string(argv[2]) + "/";
  std::unique_ptr<App> app;
  const auto begin = [&] {
    app = std::make_unique<App>(
        Canvas(frame.data()),
        App::Host{[] { return 81; }, [] { return clockMs; }, [] { return false; }});
    app->start();
  };
  // Work until the screen has caught up, or until there is none left.
  const auto settle = [&](bool all) {
    for (int i = 0; i < 100000; ++i) {
      clockMs += 20;
      const bool drew = app->draw() != Refresh::kNone;
      if (!app->work()) break;
      if (!all && drew) break;
    }
    app->draw();
  };
  begin();
  settle(false);
  for (int i = 3; i < argc; ++i) {
    const std::string step = argv[i];
    if (step == "wait") {
      settle(true);
    } else if (step == "try") {
      app->tryBooks([](const std::string& s) { printf("%s\n", s.c_str()); });
      settle(false);
    } else if (step == "?") {
      printf("%s\n", app->about().c_str());
    } else if (step[0] == '?') {
      if (app->about().find(step.substr(1)) == std::string::npos) {
        fprintf(stderr, "step %d: expected \"%s\", but: %s\n", i - 2, step.c_str() + 1, app->about().c_str());
        return 1;
      }
    } else if (step == "restart" || step.rfind("sleep=", 0) == 0) {
      app->sleep();
      if (step != "restart" && !save(out + step.substr(6) + ".pbm")) return 1;
      begin();
      settle(false);
    } else if (step == "shot") {
      app->saveScreen();
      settle(false);
    } else if (step[0] == '=') {
      if (!save(out + step.substr(1) + ".pbm")) return 1;
    } else if (step.size() == 1 && step[0] >= '0' && step[0] <= '6') {
      app->press(app->buttonFor(Button(step[0] - '0')));
      settle(false);
    } else if (step.size() == 2 && step[0] == 'b' && step[1] >= '0' && step[1] <= '6') {
      app->press(Button(step[1] - '0'));
      settle(false);
    } else {
      fprintf(stderr, "unknown step: %s\n", step.c_str());
      return 2;
    }
  }
}
