#include "ui.h"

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

void pageBar(Canvas& c, int pages, int page, const char* label) {
  constexpr int kMost = 7;  // numbers that fit beside the label
  c.dots(0, kBarTop, Canvas::kWidth, 2);
  c.dots(0, kListTop, Canvas::kWidth, 2);
  const int first = pages <= kMost ? 0 : std::clamp(page - kMost / 2, 0, pages - kMost);
  for (int i = 0; i < std::min(pages, kMost); ++i) text(c, font(), std::to_string(first + i + 1), 64 + 48 * i, 195, kCenter);
  c.fill(48 + 48 * (page - first), kListTop - 2, 32, 4);
  if (label) text(c, font(), label, 480, 195, kRight);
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

void controlBar(Canvas& c, const char* first, const char* second, bool rocker) {
  c.fill(0, kListBottom, Canvas::kWidth, Canvas::kHeight - kListBottom, Canvas::kWhite);
  c.fill(0, kListBottom, Canvas::kWidth, 1);
  text(c, font(), first, 91, 775, kCenter);
  text(c, font(), second, 207, 775, kCenter);
  if (!rocker) return;
  c.chevron(321, 775, 'u', 3);
  c.dotsDown(379, 766, 18, 2);
  c.chevron(437, 775, 'd', 3);
}

void battery(Canvas& c, int percent) {
  if (percent < 0) return;
  const int x = std::min(412, 480 - text(c, font(), std::to_string(percent) + "%", 480, 41, kRight) - 35);
  c.fill(x, 34, 24, 15);
  c.fill(x + 2, 36, 20, 11, Canvas::kWhite);
  c.fill(x + 24, 38, 3, 7);
  c.fill(x + 4, 38, std::max(1, 16 * std::min(percent, 100) / 100), 7);
}

void progress(Canvas& c, int x, int y, int width, int permille) {
  c.dots(x, y, width, 2);
  if (permille > 0) c.fill(x, y - 1, std::clamp(width * permille / 1000, 4, width), 3);
}

void cover(Canvas& c, const BookRecord& book, const CoverSize& size, int x, int y) {
  shadow(c, x, y, size.w, size.h);
  if (!book.hasCover || !drawSavedCover(c, book.id, size, x, y)) {
    const int most = size.key == 'm' ? 4 : 3;
    const int below = wrapped(c, bold(), book.title, x + 12, y + 14, size.w - 20, most);
    if (size.key == 'm') wrapped(c, font(), book.author, x + 12, below + 8, size.w - 20, 2);
  }
  c.fill(x, y, size.w, 1);
  c.fill(x, y + size.h - 1, size.w, 1);
  c.fill(x, y, 3, size.h);  // the spine
  c.fill(x + size.w - 1, y, 1, size.h);
}

void shelfRing(Canvas& c, int index, bool draw) {
  c.ring(37 + 151 * (index / 2), 225 + 260 * (index % 2), 156, 250, draw ? Canvas::kBlack : Canvas::kWhite);
}

void shelf(Canvas& c, const std::vector<const BookRecord*>& books, int chosen) {
  for (int i = 0; i < int(books.size()) && i < kCoversPerPage; ++i) {
    const BookRecord& b = *books[size_t(i)];
    const int x = 48 + 151 * (i / 2), y = 236 + 260 * (i % 2);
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

void message(Canvas& c, const std::string& s) {
  const int w = 456, x = 36, inside = w - 60;
  const int h = wrapped(c, font(), s, 0, 0, inside, 8, false) + 36, y = 744 - h;
  box(c, x, y, w, h);
  wrapped(c, font(), s, x + 30, y + 18, inside, 8);
}

}  // namespace ui
