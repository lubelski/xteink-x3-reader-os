// Draws the test screens on the Mac, to build/screens/*.pbm. Run by scripts/draw_screens.sh.
#include <stdio.h>

#include <string>
#include <vector>

#include "../src/test_screens.h"

static std::vector<uint8_t> frame(Canvas::kFrameBytes);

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
  if (argc != 2) return 2;
  const std::string out = std::string(argv[1]) + "/";
  Canvas c(frame.data());
  bool ok = true;
  static const char* const kNames[] = {"page-compact", "page-classic", "page-thin", "page-block"};
  for (int i = 0; i < kFamilyCount; ++i) {
    drawPage(c, FontFamily(i));
    ok &= save(out + kNames[i] + ".pbm");
  }
  static const int kCounts[kButtonCount] = {1, 1, 1, 0, 12, 0, 0};
  drawButtons(c, kCounts, 4);
  ok &= save(out + "buttons.pbm");
  drawContents(c, 3);
  ok &= save(out + "contents.pbm");
  static const char* const kLines[] = {"No EPUB was found on the memory card.", "Copy one to the card and try again."};
  drawLines(c, "A book from the card", kLines, 2);
  ok &= save(out + "lines.pbm");
  return ok ? 0 : 1;
}
