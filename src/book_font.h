// Gives the book engine our fonts' measurements. It asks for sizes in pixels, which these
// fonts do not have, so every size is the font's own and headings stand out by being bold.
#pragma once
#include <Font.h>

#include "pixel_font.h"

class BookPixelFont : public freeink::font::Font {
 public:
  explicit BookPixelFont(FontFamily family) : family_(family) {}
  void setFamily(FontFamily family) { family_ = family; }
  const PixelFont& face(uint16_t sizePx, uint8_t flags) const {
    return pixelFont(family_, (flags & freeink::font::StyleBold) || sizePx > base());
  }
  uint16_t base() const { return pixelFont(family_).line; }

  int16_t advance(uint32_t cp, uint16_t sizePx, uint8_t flags) override {
    const PixelFont& f = face(sizePx, flags);
    return f.widths[f.findOrFallback(cp)];
  }
  int16_t lineHeight(uint16_t) override { return pixelFont(family_).line; }
  int16_t ascent(uint16_t) override { return pixelFont(family_).ascent; }
  int16_t kerning(uint32_t l, uint32_t r, uint16_t sizePx, uint8_t flags) override {
    return int16_t(face(sizePx, flags).kern(l, r));
  }
  bool covers(uint32_t cp) override { return pixelFont(family_).find(cp) >= 0; }

 private:
  FontFamily family_;
};
