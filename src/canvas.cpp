#include "canvas.h"

#include <string.h>

#include <initializer_list>

void Canvas::clear() { memset(frame_, 0xFF, kFrameBytes); }

void Canvas::fill(int x, int y, int w, int h, Ink ink) {
  const int x2 = x + w < kWidth ? x + w : kWidth, y2 = y + h < kHeight ? y + h : kHeight;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x >= x2 || y >= y2) return;
  // Down the screen is along a panel row, so each column is a run of bytes.
  const int first = y >> 3, last = (y2 - 1) >> 3;
  uint8_t head = uint8_t(0xFF >> (y & 7));
  const uint8_t tail = uint8_t(0xFF << (7 - ((y2 - 1) & 7)));
  if (first == last) head &= tail;
  for (; x < x2; ++x) {
    uint8_t* row = frame_ + (kWidth - 1 - x) * kStride;
    if (ink == kBlack) {
      row[first] &= uint8_t(~head);
      if (first == last) continue;
      memset(row + first + 1, 0x00, size_t(last - first - 1));
      row[last] &= uint8_t(~tail);
    } else {
      row[first] |= head;
      if (first == last) continue;
      memset(row + first + 1, 0xFF, size_t(last - first - 1));
      row[last] |= tail;
    }
  }
}

void Canvas::dots(int x, int y, int w, int step) {
  for (int i = 0; i < w; i += step) pixel(x + i, y);
}

void Canvas::dotsDown(int x, int y, int h, int step) {
  for (int i = 0; i < h; i += step) pixel(x, y + i);
}

void Canvas::dim(int x, int y, int w, int h) {
  for (int j = 0; j < h; j += 3)
    for (int i = (j / 3) % 2; i < w; i += 3) pixel(x + i, y + j);
}

void Canvas::ring(int x, int y, int w, int h, Ink ink) {
  static constexpr int kInset[4] = {4, 2, 1, 1};  // a 4 px corner, a row at a time
  for (int j = 0; j < h; ++j) {
    const int edge = j < h - 1 - j ? j : h - 1 - j;
    const int in = edge < 4 ? kInset[edge] : 0;
    if (edge < 4) {
      fill(x + in, y + j, w - 2 * in, 1, ink);
    } else {
      const int thick = edge == 4 ? 6 : edge == 5 ? 5 : 4;
      fill(x, y + j, thick, 1, ink);
      fill(x + w - thick, y + j, thick, 1, ink);
    }
  }
}

int Canvas::text(const PixelFont& font, int x, int baseline, const char* at, size_t len) {
  const char* end = at + len;
  const int top = baseline - font.ascent;
  const int deep = (font.line + 7) / 8;
  uint32_t prev = 0;
  while (at < end) {
    const uint32_t cp = nextCodepoint(at, end);
    if (prev) x += font.kern(prev, cp);
    const int g = font.findOrFallback(cp);
    const int w = font.widths[g];
    const uint8_t* column = font.bits + font.offsets[g];
    if (x >= 0 && x + w <= kWidth && top >= 0 && top + deep * 8 + 8 <= kHeight) {
      const int shift = top & 7;
      uint8_t* panel = frame_ + (kWidth - 1 - x) * kStride + (top >> 3);
      for (int i = 0; i < w; ++i, column += deep, panel -= kStride) {
        for (int k = 0; k < deep; ++k) {
          panel[k] &= uint8_t(~(column[k] >> shift));
          panel[k + 1] &= uint8_t(~(column[k] << (8 - shift)));
        }
      }
    } else {  // over an edge
      for (int i = 0; i < w; ++i, column += deep)
        for (int j = 0; j < font.line; ++j)
          if (column[j >> 3] & (0x80 >> (j & 7))) pixel(x + i, top + j);
    }
    x += w;
    prev = cp;
  }
  return x;
}

int Canvas::text(const PixelFont& font, int x, int baseline, const char* s) {
  return text(font, x, baseline, s, strlen(s));
}

void Canvas::chevron(int cx, int cy, char way, int weight) {
  for (int r = 0; r < 6; ++r) {
    const int a = way == 'r' || way == 'd' ? r : 5 - r;
    for (const int q : {r, 11 - r}) {
      if (way == 'l' || way == 'r') fill(cx - 4 + a, cy - 6 + q, weight, 1);
      else fill(cx - 6 + q, cy - 4 + a, 1, weight);
    }
  }
}

void Canvas::arrow(int cx, int cy) {
  fill(cx - 8, cy - 1, 17, 3);
  for (int i = 0; i < 7; ++i) {
    fill(cx - 9 + i, cy - i, 3, 1);
    fill(cx - 9 + i, cy + i, 3, 1);
  }
}

void Canvas::ellipsis(int cx, int cy) {
  for (const int x : {-9, -1, 7}) fill(cx + x, cy - 1, 3, 3);
}

void Canvas::cog(int cx, int cy) {
  static constexpr uint32_t kRows[19] = {
      0x00700, 0x00700, 0x0C718, 0x1EFBC, 0x1FFFC, 0x0FFF8, 0x078F0,
      0x0F078, 0x7E03F, 0x7E03F, 0x7E03F, 0x0F078, 0x078F0, 0x0FFF8,
      0x1FFFC, 0x1EFBC, 0x0C718, 0x00700, 0x00700};
  for (int j = 0; j < 19; ++j)
    for (int i = 0; i < 19; ++i)
      if (kRows[j] >> (18 - i) & 1) pixel(cx - 9 + i, cy - 9 + j);
}
