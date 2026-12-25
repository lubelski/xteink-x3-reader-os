#include "ui.h"

#include <string.h>

#include <algorithm>

namespace ui {

namespace {

int capitals(const PixelFont& f) { return &f == &font() || &f == &bold() ? 14 : 21; }

// The shadow and outline of a box that floats: a cover, the font picker, a message.
void shadow(Canvas& c, int x, int y, int w, int h) {
  for (int q = 0; q < 4; ++q) {
    for (int i = y + 4 + q % 2; i < y + h + 4; i += 2) c.pixel(x + w + q, i);
    for (int i = x + 4 + q % 2; i < x + w; i += 2) c.pixel(i, y + h + q);
  }
}

void box(Canvas& c, int x, int y, int w, int h) {
  c.fill(0, y - 8, Canvas::kWidth, h + 16, Canvas::kWhite);
  shadow(c, x, y, w, h);
  c.fill(x + 2, y, w - 4, h);
  c.fill(x + 1, y + 1, w - 2, h - 2);
  c.fill(x, y + 2, w, h - 4);
  c.fill(x + 2, y + 2, w - 4, h - 4, Canvas::kWhite);
}

std::string percent(int permille) { return std::to_string(std::clamp(permille, 0, 1000) / 10) + "%"; }

}  // namespace

const PixelFont& font() { return pixelFont(kCompact); }
const PixelFont& bold() { return pixelFont(kCompact, true); }

const char* familyName(int family) {
  static const char* const kNames[] = {"Compact", "Classic", "Thin", "Block"};
  return kNames[family % kFamilyCount];
}

std::string cut(const PixelFont& f, const std::string& s, int width) {
  if (f.width(s.data(), s.size()) <= width) return s;
  const int room = width - f.width("…");
  const char *at = s.data(), *end = at + s.size(), *keep = at;
  while (at < end) {
    nextCodepoint(at, end);
    if (f.width(s.data(), size_t(at - s.data())) > room) break;
    keep = at;
  }
  std::string out(s.data(), size_t(keep - s.data()));
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out + "…";
}

int text(Canvas& c, const PixelFont& f, const std::string& s, int x, int cy, Align align, int width) {
  const std::string t = width ? cut(f, s, width) : s;
  const int w = f.width(t.data(), t.size());
  c.text(f, align == kLeft ? x : align == kRight ? x - w : x - w / 2, cy + capitals(f) / 2, t.data(), t.size());
  return w;
}

int wrapped(Canvas& c, const PixelFont& f, const std::string& s, int x, int top, int width, int mostLines, bool draw) {
  size_t from = 0;
  for (int line = 0; from < s.size() && line < mostLines; ++line) {
    size_t to = from, at = from;
    while (at < s.size()) {
      size_t end = s.find(' ', at);
      if (end == std::string::npos) end = s.size();
      if (f.width(s.data() + from, end - from) > width) break;
      to = end;
      at = end + 1;
    }
    std::string t;
    if (to == from || line + 1 == mostLines) {  // a word too long, or the last line there is
      t = cut(f, s.substr(from, to == from ? s.find(' ', from) - from : std::string::npos), width);
      to = to == from ? std::min(s.find(' ', from), s.size()) : s.size();
    } else {
      t = s.substr(from, to - from);
    }
    if (draw) c.text(f, x, top + f.ascent, t.data(), t.size());
    top += f.line;
    from = to;
    while (from < s.size() && s[from] == ' ') ++from;
  }
  return top;
}

void drawerFrame(Canvas& c) {
  c.fill(0, kDrawerTop, Canvas::kWidth, Canvas::kHeight - kDrawerTop, Canvas::kWhite);
  c.fill(0, kDrawerTop, Canvas::kWidth, 2);
}

void dimAbove(Canvas& c) { c.dim(0, 0, Canvas::kWidth, kDrawerTop); }

void title(Canvas& c, const std::string& s) { text(c, bold(), s, 48, kDrawerTop + 22, kLeft, 432); }

// Up to five places. A long list always has five, so the numbers stay where they are: the
// pages on either side of this one, and the last.
void pageBar(Canvas& c, int pages, int page, const char* label) {
  constexpr int kSlots = 5, kStep = 40, kLast = 464;
  c.dots(0, kBarTop, Canvas::kWidth, 2);
  c.dots(0, kListTop, Canvas::kWidth, 2);
  const int slots = std::min(pages, kSlots);
  const bool nearEnd = page >= pages - 3;
  const int first = pages <= kSlots ? 0 : nearEnd ? pages - kSlots : std::max(0, page - 1);
  for (int i = 0; i < slots; ++i) {
    const int x = kLast - kStep * (slots - 1 - i);
    const bool gap = pages > kSlots && !nearEnd && i == 3;
    const int shown = pages > kSlots && !nearEnd && i == 4 ? pages - 1 : first + i;
    text(c, font(), gap ? "…" : std::to_string(shown + 1), x, 195, kCenter);
    if (!gap && shown == page) c.fill(x - 16, kListTop - 2, 32, 4);
  }
  text(c, bold(), label, 48, 195, kLeft, kLast - kStep * (slots - 1) - 80);
  if (page > 0) {
    c.chevron(20, 195, 'l', 3);
    c.dotsDown(12, kListTop, kListBottom - kListTop, 2);
  }
  if (page < pages - 1) {
    c.chevron(508, 195, 'r', 3);
    c.dotsDown(516, kListTop, kListBottom - kListTop, 2);
  }
}

void rows(Canvas& c, const std::vector<Row>& rows, int chosen) {
  for (int i = 0; i < int(rows.size()) && i < kRowsPerPage; ++i) {
    const Row& r = rows[size_t(i)];
    const int cy = kListTop + i * kRow + kRow / 2, right = r.opens ? 462 : 480, left = 48 + 16 * std::min(r.indent, 4);
    const int w = r.value.empty() ? 0 : text(c, font(), r.value, right, cy, kRight, 220);
    text(c, font(), r.label, left, cy, kLeft, right - left - w - 14);
    if (r.opens) c.chevron(476, cy, 'r', 1);
    if (i + 1 < kRowsPerPage) c.dots(12, kListTop + (i + 1) * kRow, 504, 4);
    if (r.here) {
      static constexpr int kInset[] = {1, 0, 0, 0, 0, 1};
      for (int j = 0; j < 6; ++j) c.fill(26 + kInset[j], cy - 3 + j, 6 - 2 * kInset[j], 1);
    }
  }
  if (chosen >= 0) c.ring(34, kListTop + chosen * kRow + 3, 460, kRow - 5);
}

// Two lines to a book: the title has all of the first.
void bookRows(Canvas& c, const std::vector<const BookRecord*>& books, int chosen) {
  for (int i = 0; i < int(books.size()) && i < kBooksPerPage; ++i) {
    const BookRecord& b = *books[size_t(i)];
    const int y = kListTop + i * kBookRow;
    text(c, bold(), b.title, 48, y + 19, kLeft, 432);
    text(c, font(), b.author, 48, y + 40, kLeft, b.permille >= 0 ? 354 : 432);
    if (b.permille >= 0) progress(c, 416, y + 40, 64, b.permille);
    if (i + 1 < kBooksPerPage) c.dots(12, y + kBookRow, 504, 4);
  }
  if (chosen >= 0) c.ring(34, kListTop + chosen * kBookRow + 3, 460, kBookRow - 5);
}

static void mark(Canvas& c, const char* s, int cx) {
  if (!strcmp(s, kBack)) c.arrow(cx, 775);
  else if (!strcmp(s, kMore)) c.ellipsis(cx, 775);
  else if (!strcmp(s, kGo)) c.chevron(cx, 775, 'r', 3);
  else text(c, font(), s, cx, 775, kCenter);
}

void controlBar(Canvas& c, const char* first, const char* go, bool moves, bool goLast) {
  static constexpr int kButton[] = {91, 207, 321, 437};
  c.fill(0, kListBottom, Canvas::kWidth, Canvas::kHeight - kListBottom, Canvas::kWhite);
  c.fill(0, kListBottom, Canvas::kWidth, 1);
  mark(c, first, kButton[0]);
  mark(c, go, kButton[goLast ? 3 : 1]);
  if (!moves) return;
  c.chevron(kButton[goLast ? 1 : 2], 775, 'u', 3);
  c.chevron(kButton[goLast ? 2 : 3], 775, 'd', 3);
  if (!goLast) c.dotsDown(379, 766, 18, 2);
}

void battery(Canvas& c, int percent) {
  if (percent < 0) return;
  const int x = std::min(372, 440 - text(c, font(), std::to_string(percent) + "%", 440, 41, kRight) - 35);
  c.fill(x, 34, 24, 15);
  c.fill(x + 2, 36, 20, 11, Canvas::kWhite);
  c.fill(x + 24, 38, 3, 7);
  c.fill(x + 4, 38, std::max(1, 16 * std::min(percent, 100) / 100), 7);
}

void cog(Canvas& c) { c.cog(471, 41); }
void cogRing(Canvas& c, bool draw) { c.ring(454, 24, 35, 35, draw ? Canvas::kBlack : Canvas::kWhite); }

void progress(Canvas& c, int x, int y, int width, int permille) {
  c.dots(x, y, width, 2);
  if (permille > 0) c.fill(x, y - 1, std::clamp(width * permille / 1000, 4, width), 3);
}

void cover(Canvas& c, const BookRecord& book, const CoverSize& size, int x, int y) {
  shadow(c, x, y, size.w, size.h);
  if (!book.hasCover || lettered(book.id) || !drawSavedCover(c, book.id, size, x, y)) {
    // Our own lettering: all of the title that fits, and the author under it.
    const bool large = size.key == 'm';
    const int wide = size.w - 20, line = bold().line, lines = (size.h - 20) / line;
    const int below = wrapped(c, bold(), book.title, x + 12, y + 10, wide, large ? lines - 3 : lines);
    if (large) wrapped(c, font(), book.author, x + 12, below + 10, wide, (y + size.h - 10 - below - 10) / line);
  }
  c.fill(x, y, size.w, 1);
  c.fill(x, y + size.h - 1, size.w, 1);
  c.fill(x, y, 3, size.h);  // the spine
  c.fill(x + size.w - 1, y, 1, size.h);
}

void shelfRing(Canvas& c, int index, bool draw) {
  c.ring(37 + 151 * (index % 3), 225 + 260 * (index / 3), 156, 250, draw ? Canvas::kBlack : Canvas::kWhite);
}

void shelf(Canvas& c, const std::vector<const BookRecord*>& books, int chosen) {
  for (int i = 0; i < int(books.size()) && i < kCoversPerPage; ++i) {
    const BookRecord& b = *books[size_t(i)];
    const int x = 48 + 151 * (i % 3), y = 236 + 260 * (i / 3);
    if (i == chosen) shelfRing(c, i);
    cover(c, b, kShelfCover, x, y);
    text(c, font(), b.title, x, y + 211, kLeft, kShelfCover.w);
    if (b.permille >= 0) progress(c, x, y + 229, kShelfCover.w, b.permille);
  }
}

void readingNow(Canvas& c, const BookRecord& book) {
  cover(c, book, kSmallCover, 48, 32);
  text(c, font(), "Reading now", 146, 41);
  text(c, bold(), book.title, 146, 69, kLeft, 334);
  text(c, font(), book.author, 146, 93, kLeft, 334);
  const std::string far = percent(book.permille);
  text(c, font(), far, 480, 117, kRight);
  text(c, font(), book.chapter, 146, 117, kLeft, 334 - font().width(far.c_str()) - 14);
  progress(c, 146, 141, 334, book.permille);
}

// Around the cover alone, since the cog is beside the title.
void readingNowRing(Canvas& c, bool draw) { c.ring(37, 21, 102, 136, draw ? Canvas::kBlack : Canvas::kWhite); }

void fontPicker(Canvas& c, int chosen) {
  const int x = 36, w = 456, h = kRow * (1 + kFamilyCount), y = 744 - h;
  box(c, x, y, w, h);
  text(c, bold(), "Font", x + 30, y + 19);
  text(c, font(), "1", x + 412, y + 19, kCenter);
  c.dots(x + 2, y + kRow, w - 4, 2);
  c.fill(x + 398, y + kRow - 2, 28, 4);
  for (int i = 0; i < kFamilyCount; ++i) {
    text(c, pixelFont(FontFamily(i)), familyName(i), x + 30, y + kRow * (i + 1) + kRow / 2);
    if (i + 1 < kFamilyCount) c.dots(x + 12, y + kRow * (i + 2), w - 24, 4);
  }
  if (chosen >= 0) c.ring(x + 14, y + kRow * (chosen + 1) + 3, w - 28, kRow - 5);
}

namespace {

// A line with every pixel of the font made `scale` wide and tall.
void largeText(Canvas& c, const PixelFont& f, const std::string& s, int x, int top, int scale) {
  const char *at = s.data(), *end = at + s.size();
  uint32_t before = 0;
  while (at < end) {
    const uint32_t cp = nextCodepoint(at, end);
    if (before) x += scale * f.kern(before, cp);
    const int g = f.findOrFallback(cp), deep = (f.line + 7) / 8;
    const uint8_t* column = f.bits + f.offsets[g];
    for (int i = 0; i < f.widths[g]; ++i, column += deep, x += scale)
      for (int j = 0; j < f.line; ++j)
        if (column[j >> 3] & (0x80 >> (j & 7))) c.fill(x, top + j * scale, scale, scale);
    before = cp;
  }
}

}  // namespace

void letteredPage(Canvas& c, const BookRecord& book) {
  const PixelFont& f = pixelFont(kClassic, true);
  // As large as leaves each word whole and the title in six lines or fewer.
  int scale = 3;
  std::vector<std::string> lines;
  for (;; --scale) {
    lines.assign(1, "");
    bool fits = true;
    for (size_t at = 0; at < book.title.size();) {
      const size_t end = std::min(book.title.find(' ', at), book.title.size());
      const std::string word = book.title.substr(at, end - at);
      const std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
      if (lines.back().empty() || f.width(longer.c_str()) * scale <= 432) lines.back() = longer;
      else lines.push_back(word);
      fits = fits && f.width(word.c_str()) * scale <= 432;
      at = end + 1;
    }
    if (scale == 1 || (fits && int(lines.size()) <= (scale == 3 ? 5 : 8))) break;
  }
  int y = 60;
  for (const std::string& l : lines) largeText(c, f, l, 48, y, scale), y += f.line * scale;
  c.fill(48, y + 16, 96, 6);
  const PixelFont& small = pixelFont(kClassic);
  wrapped(c, small, book.author, 48, y + 44, 432, 3);
  if (book.permille < 0) return;
  const std::string far = percent(book.permille);
  text(c, small, far, 480, 716, kRight);
  text(c, small, book.chapter, 48, 716, kLeft, 432 - small.width(far.c_str()) - 20);
  progress(c, 48, 744, 432, book.permille);
}

void message(Canvas& c, const std::string& s) {
  const int w = 456, x = 36, inside = w - 60;
  const int h = wrapped(c, font(), s, 0, 0, inside, 8, false) + 36, y = 744 - h;
  box(c, x, y, w, h);
  wrapped(c, font(), s, x + 30, y + 18, inside, 8);
}

}  // namespace ui
