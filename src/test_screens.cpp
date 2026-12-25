#include "test_screens.h"

#include <string.h>

const ListRow kContents[] = {
    {"Down the Rabbit-Hole", "1"},      {"The Pool of Tears", "14"},
    {"A Caucus-Race", "27"},            {"The Rabbit Sends a Bill", "38"},
    {"Advice from a Caterpillar", "53"}, {"Pig and Pepper", "69"},
    {"A Mad Tea-Party", "85"},          {"The Queen’s Croquet-Ground", "99"},
    {"The Mock Turtle’s Story", "114"}, {"The Lobster Quadrille", "128"},
    {"Who Stole the Tarts?", "141"},    {"Alice’s Evidence", "154"},
};

namespace {

// Alice's Adventures in Wonderland, Lewis Carroll, 1865. Public domain.
const char* const kAlice[] = {
    "Alice was beginning to get very tired of sitting by her sister on the bank, and of having "
    "nothing to do: once or twice she had peeped into the book her sister was reading, but it had "
    "no pictures or conversations in it, “and what is the use of a book,” thought Alice “without "
    "pictures or conversations?”",
    "So she was considering in her own mind (as well as she could, for the hot day made her feel "
    "very sleepy and stupid), whether the pleasure of making a daisy-chain would be worth the "
    "trouble of getting up and picking the daisies, when suddenly a White Rabbit with pink eyes ran "
    "close by her.",
    "There was nothing so very remarkable in that; nor did Alice think it so very much out of the "
    "way to hear the Rabbit say to itself, “Oh dear! Oh dear! I shall be late!” (when she thought "
    "it over afterwards, it occurred to her that she ought to have wondered at this, but at the "
    "time it all seemed quite natural); but when the Rabbit actually took a watch out of its "
    "waistcoat-pocket, and looked at it, and then hurried on, Alice started to her feet, for it "
    "flashed across her mind that she had never before seen a rabbit with either a "
    "waistcoat-pocket, or a watch to take out of it, and burning with curiosity, she ran across the "
    "field after it, and fortunately was just in time to see it pop down a large rabbit-hole under "
    "the hedge.",
    "In another moment down went Alice after it, never once considering how in the world she was to "
    "get out again.",
    "The rabbit-hole went straight on like a tunnel for some way, and then dipped suddenly down, so "
    "suddenly that Alice had not a moment to think about stopping herself before she found herself "
    "falling down a very deep well.",
};

constexpr int kBarTop = 756, kDrawerTop = 132, kListTop = 216, kRow = 36;

// Text sits with its capitals centered on y.
int middle(const PixelFont& f, int y) {
  const int caps = f.name[0] == 'C' && f.name[2] == 'm' ? 14 : 21;
  return y + caps / 2;
}
void centered(Canvas& c, const PixelFont& f, int cx, int y, const char* s) {
  c.text(f, cx - f.width(s) / 2, middle(f, y), s);
}

// One paragraph, wrapped. Returns the next line's top, or -1 once the page is full.
int paragraph(Canvas& c, const PixelFont& f, const char* text, int x, int top, int width, int bottom) {
  const char* line = text;
  while (*line) {
    const char* fit = line;
    const char* at = line;
    while (*at) {
      while (*at && *at != ' ') ++at;
      if (f.width(line, size_t(at - line)) > width && fit != line) break;
      fit = at;
      while (*at == ' ') ++at;
    }
    if (top + f.line > bottom) return -1;
    c.text(f, x, top + f.ascent, line, size_t(fit - line));
    top += f.line;
    line = fit;
    while (*line == ' ') ++line;
  }
  return top;
}

void page(Canvas& c, const PixelFont& f, int bottom) {
  int y = 24;
  for (const char* p : kAlice) {
    y = paragraph(c, f, p, 20, y, Canvas::kWidth - 40, bottom);
    if (y < 0) return;
    y += f.line / 2;
  }
}

}  // namespace

void drawControlBar(Canvas& c, const char* first, const char* second) {
  const PixelFont& f = pixelFont(kCompact);
  c.fill(0, kBarTop, Canvas::kWidth, Canvas::kHeight - kBarTop, Canvas::kWhite);
  c.fill(0, kBarTop, Canvas::kWidth, 1);
  centered(c, f, 91, 774, first);
  centered(c, f, 207, 774, second);
  c.chevron(321, 774, 'u', 2);
  c.dotsDown(379, 766, 18, 2);
  c.chevron(437, 774, 'd', 2);
}

void drawButtons(Canvas& c, const int* counts, int last) {
  static const char* const kNames[kButtonCount] = {"Front 1",      "Front 2",      "Front 3", "Front 4",
                                                   "Side, upper", "Side, lower", "Power"};
  const PixelFont& f = pixelFont(kCompact);
  c.clear();
  c.text(pixelFont(kCompact, true), 48, 60, "Press every button once");
  c.text(f, 48, 90, "Then press Front 1 twice to go on.");
  for (int i = 0; i < kButtonCount; ++i) {
    const int top = 132 + i * kRow;
    c.dots(12, top, 504, 4);
    c.text(f, 48, middle(f, top + kRow / 2), kNames[i]);
    char n[12];
    int at = sizeof n - 1;
    n[at] = 0;
    int v = counts[i];
    do n[--at] = char('0' + v % 10);
    while (v /= 10);
    c.text(f, 480 - f.width(n + at), middle(f, top + kRow / 2), n + at);
    if (i == last) c.ring(34, top + 3, 460, kRow - 5);
  }
  c.dots(12, 132 + kButtonCount * kRow, 504, 4);
}

void drawPage(Canvas& c, FontFamily family) {
  c.clear();
  page(c, pixelFont(family), 776);
}

void drawContents(Canvas& c, int selected) {
  const PixelFont& f = pixelFont(kCompact);
  c.clear();
  page(c, f, kDrawerTop + 22);
  c.dim(0, 0, Canvas::kWidth, kDrawerTop);
  c.fill(0, kDrawerTop, Canvas::kWidth, Canvas::kHeight - kDrawerTop, Canvas::kWhite);
  c.fill(0, kDrawerTop, Canvas::kWidth, 2);
  c.text(pixelFont(kCompact, true), 48, middle(f, 154), "Contents");
  c.dots(0, 174, Canvas::kWidth, 2);
  c.dots(0, kListTop, Canvas::kWidth, 2);
  centered(c, f, 62, 195, "1");
  c.fill(48, kListTop - 2, 32, 4);
  for (int i = 0; i < kContentsCount; ++i) {
    const int cy = kListTop + i * kRow + kRow / 2;
    c.text(f, 48, middle(f, cy), kContents[i].label);
    c.text(f, 480 - f.width(kContents[i].value), middle(f, cy), kContents[i].value);
    c.dots(12, kListTop + (i + 1) * kRow, 504, 4);
  }
  if (selected >= 0) c.ring(34, kListTop + selected * kRow + 3, 460, kRow - 5);
  drawControlBar(c, "Next test", "Go");
}

void drawLines(Canvas& c, const char* title, const char* const* lines, int count) {
  c.clear();
  c.text(pixelFont(kCompact, true), 48, 60, title);
  int y = 90;
  for (int i = 0; i < count && y > 0; ++i) {
    y = paragraph(c, pixelFont(kCompact), lines[i], 48, y, 432, 740);
    if (y > 0) y += 8;
  }
  drawControlBar(c, "Next test", "");
}
