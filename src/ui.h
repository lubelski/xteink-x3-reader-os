// The parts every screen is made of. A list is always pages: the bar at the top has their
// numbers, and a dotted line down a side means there is another page that way.
#pragma once
#include <string>
#include <vector>

#include "canvas.h"
#include "library.h"

namespace ui {

constexpr int kDrawerTop = 132, kBarTop = 174, kListTop = 216, kListBottom = 756, kRow = 36;
constexpr int kRowsPerPage = 15, kCoversPerPage = 6;

struct Row {
  std::string label, value;
  bool opens = false;     // leads somewhere: a small chevron
  int indent = 0;
  bool here = false;      // a dot: the reader is here
  const char* act = "Go"; // the second button's word when this row is chosen
};

const PixelFont& font();
const PixelFont& bold();
std::string cut(const PixelFont& f, const std::string& s, int width);  // with an ellipsis
enum Align { kLeft, kCenter, kRight };
// One line, its capitals centered on cy. Returns its width.
int text(Canvas& c, const PixelFont& f, const std::string& s, int x, int cy, Align align = kLeft, int width = 0);
// Several lines from the top. Returns the y below them.
int wrapped(Canvas& c, const PixelFont& f, const std::string& s, int x, int top, int width, int mostLines,
            bool draw = true);

void drawerFrame(Canvas& c);  // clears the drawer and draws its edge
void dimAbove(Canvas& c);     // what is over the drawer
void title(Canvas& c, const std::string& s);
void pageBar(Canvas& c, int pages, int page, const char* label = nullptr);
void rows(Canvas& c, const std::vector<Row>& rows, int chosen);
void controlBar(Canvas& c, const char* first, const char* second, bool rocker = true);
void battery(Canvas& c, int percent);
void progress(Canvas& c, int x, int y, int width, int permille);
void cover(Canvas& c, const BookRecord& book, const CoverSize& size, int x, int y);
void shelf(Canvas& c, const std::vector<const BookRecord*>& books, int chosen);
void shelfRing(Canvas& c, int index, bool draw = true);
void readingNow(Canvas& c, const BookRecord& book);
void fontPicker(Canvas& c, int chosen);
void message(Canvas& c, const std::string& s);  // a box over whatever is there

const char* familyName(int family);

}  // namespace ui
