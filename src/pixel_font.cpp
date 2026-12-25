#include "pixel_font.h"

#include <string.h>

int PixelFont::find(uint32_t cp) const {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    if (codepoints[mid] == cp) return mid;
    if (codepoints[mid] < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return -1;
}

int PixelFont::findOrFallback(uint32_t cp) const {
  int g = find(cp);
  if (g < 0 && cp == 0xA0) g = find(' ');
  if (g < 0) g = find(0xFFFD);
  if (g < 0) g = find('?');
  return g < 0 ? 0 : g;
}

int PixelFont::kern(uint32_t left, uint32_t right) const {
  int lo = 0, hi = int(kernCount) - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    const PixelKern& k = kerns[mid];
    if (k.left == left && k.right == right) return k.dx;
    if (k.left < left || (k.left == left && k.right < right)) lo = mid + 1;
    else hi = mid - 1;
  }
  return 0;
}

int PixelFont::width(const char* text, size_t len) const {
  const char* end = text + len;
  int w = 0;
  uint32_t prev = 0;
  while (text < end) {
    const uint32_t cp = nextCodepoint(text, end);
    if (prev) w += kern(prev, cp);
    w += widths[findOrFallback(cp)];
    prev = cp;
  }
  return w;
}

int PixelFont::width(const char* text) const { return width(text, strlen(text)); }

uint32_t nextCodepoint(const char*& at, const char* end) {
  const uint8_t first = uint8_t(*at++);
  if (first < 0x80) return first;
  const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
  if (!more) return 0xFFFD;
  uint32_t cp = first & (0x3F >> more);
  for (int i = 0; i < more; ++i) {
    if (at >= end || (uint8_t(*at) & 0xC0) != 0x80) return 0xFFFD;
    cp = cp << 6 | (uint8_t(*at++) & 0x3F);
  }
  return cp;
}

int PixelFont::capTop() const {
  const int glyph = find('H'), bytes = (line + 7) / 8;
  if (glyph < 0) return 0;
  for (int row = 0; row < line; ++row) {
    for (int x = 0; x < widths[glyph]; ++x) {
      if (bits[offsets[glyph] + x * bytes + row / 8] & (0x80 >> (row % 8))) return row;
    }
  }
  return 0;
}
