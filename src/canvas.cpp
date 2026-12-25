#include "canvas.h"

#include <string.h>

void Canvas::clear() { memset(frame_, 0xFF, kFrameBytes); }

void Canvas::fill(int x, int y, int w, int h, Ink ink) {
  for (int j = 0; j < h; ++j)
    for (int i = 0; i < w; ++i) pixel(x + i, y + j, ink);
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

void Canvas::ring(int x, int y, int w, int h) {
  static constexpr int kInset[4] = {4, 2, 1, 1};  // a 4 px corner, a row at a time
  for (int j = 0; j < h; ++j) {
    const int edge = j < h - 1 - j ? j : h - 1 - j;
    const int in = edge < 4 ? kInset[edge] : 0;
    if (edge < 4) {
      fill(x + in, y + j, w - 2 * in, 1);
    } else {
      const int thick = edge == 4 ? 6 : edge == 5 ? 5 : 4;
      fill(x, y + j, thick, 1);
      fill(x + w - thick, y + j, thick, 1);
    }
  }
}

int Canvas::text(const PixelFont& font, int x, int baseline, const char* at, size_t len) {
  const char* end = at + len;
  const int top = baseline - font.ascent;
  uint32_t prev = 0;
  while (at < end) {
    const uint32_t cp = nextCodepoint(at, end);
    if (prev) x += font.kern(prev, cp);
    const int g = font.findOrFallback(cp);
    const int w = font.widths[g];
    const uint8_t* row = font.bits + font.offsets[g];
    for (int j = 0; j < font.line; ++j, row += (w + 7) / 8)
      for (int i = 0; i < w; ++i)
        if (row[i >> 3] & (0x80 >> (i & 7))) pixel(x + i, top + j);
    x += w;
    prev = cp;
  }
  return x;
}

int Canvas::text(const PixelFont& font, int x, int baseline, const char* s) {
  return text(font, x, baseline, s, strlen(s));
}

void Canvas::chevron(int cx, int cy, char way, int weight) {
  for (int k = -5; k <= 5; ++k) {
    const int d = k < 0 ? -k : k;
    for (int t = 0; t < weight; ++t) {
      if (way == 'r') pixel(cx + 2 - d + t, cy + k);
      if (way == 'l') pixel(cx - 2 + d - t, cy + k);
      if (way == 'd') pixel(cx + k, cy + 2 - d + t);
      if (way == 'u') pixel(cx + k, cy - 2 + d - t);
    }
  }
}
