// The pixel fonts: one bit to a pixel, one size each. A font's size is the font.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct PixelKern {
  uint16_t left, right;
  int8_t dx;
};

struct PixelFont {
  const char* name;
  uint8_t line;    // rows from one line to the next
  uint8_t ascent;  // rows above the baseline
  uint16_t count;
  const uint16_t* codepoints;  // sorted
  const uint8_t* widths;       // each glyph's advance, blank columns included
  const uint16_t* offsets;     // into bits
  const uint8_t* bits;         // rows of (width + 7) / 8 bytes, a set bit is ink
  const PixelKern* kerns;      // sorted by left, then right
  uint16_t kernCount;

  int find(uint32_t codepoint) const;            // -1 when the font has no such glyph
  int findOrFallback(uint32_t codepoint) const;  // U+FFFD, or a question mark
  int kern(uint32_t left, uint32_t right) const;
  int width(const char* text, size_t len) const;
  int width(const char* text) const;
};

enum FontFamily : uint8_t { kCompact, kClassic, kThin, kBlock, kFamilyCount };
extern const PixelFont kFonts[];  // family * 2, plus 1 for bold

inline const PixelFont& pixelFont(FontFamily family, bool bold = false) { return kFonts[family * 2 + (bold ? 1 : 0)]; }

// The next character of UTF-8 text, moving `at` past it. Bad bytes give U+FFFD.
uint32_t nextCodepoint(const char*& at, const char* end);
