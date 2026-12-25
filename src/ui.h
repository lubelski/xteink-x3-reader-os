// The parts every screen is made of. A list is always pages: the bar at the top has their
// numbers, and a dotted line down a side means there is another page that way.
#pragma once
#include <string>
#include <vector>

#include "canvas.h"
#include "library.h"

namespace ui {

constexpr int kDrawerTop = 132, kBarTop = 174, kListTop = 216, kListBottom = 756, kRow = 36,
              kBookRow = 60;
constexpr int kRowsPerPage = 15, kBooksPerPage = 9, kCoversPerPage = 6;

// What the control bar can say without a word. Anything else is written out, which is for
// what a mark could not say, such as Delete.
inline constexpr const char* kBack = "<-";    // up one level
inline constexpr const char* kMore = "...";   // about what is selected
inline constexpr const char* kGo = ">";       // into it, or on to its next value

struct Row {
  std::string label, value;
  bool opens = false;     // leads somewhere: a small chevron
  int indent = 0;
  bool here = false;      // a dot: the reader is here
  const char* act = kGo;  // the second button when this row is chosen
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
void pageBar(Canvas& c, int pages, int page, const char* label);
void rows(Canvas& c, const std::vector<Row>& rows, int chosen);
void bookRows(Canvas& c, const std::vector<const BookRecord*>& books, int chosen);
// The marks stand over the buttons. Go is on the last one, or on the second.
void controlBar(Canvas& c, const char* first, const char* go, bool moves, bool goLast);
void battery(Canvas& c, int percent);
void cog(Canvas& c);
void cogRing(Canvas& c, bool draw = true);
void progress(Canvas& c, int x, int y, int width, int permille);
void cover(Canvas& c, const BookRecord& book, const CoverSize& size, int x, int y);
void shelf(Canvas& c, const std::vector<const BookRecord*>& books, int chosen);
void shelfRing(Canvas& c, int index, bool draw = true);
void readingNow(Canvas& c, const BookRecord& book);
void readingNowRing(Canvas& c, bool draw = true);
void fontPicker(Canvas& c, int chosen);
void letteredPage(Canvas& c, const BookRecord& book);  // the sleep screen in our lettering
void message(Canvas& c, const std::string& s);  // a box over whatever is there

const char* familyName(int family);

}  // namespace ui
