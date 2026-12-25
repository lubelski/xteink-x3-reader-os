// The screens of the device test, drawn with no knowledge of the device, so the Mac can
// draw them too (test/draw_screens.cpp).
#pragma once
#include "canvas.h"

struct ListRow {
  const char* label;
  const char* value;
};

extern const ListRow kContents[];
constexpr int kContentsCount = 12;

// The control bar along the bottom: a word over each of the first two buttons, and up and
// down over the right rocker.
void drawControlBar(Canvas& c, const char* first, const char* second);
// Every button, how often it was pressed, and the last one. In the order of InputManager.
constexpr int kButtonCount = 7;
void drawButtons(Canvas& c, const int* counts, int last);
// Alice's opening, as the reader will set it.
void drawPage(Canvas& c, FontFamily family);
// The Contents drawer over a page. `selected` is -1 for none.
void drawContents(Canvas& c, int selected);
// Lines of plain text, for results and errors.
void drawLines(Canvas& c, const char* title, const char* const* lines, int count);
