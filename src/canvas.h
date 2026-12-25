// Draws on the X3's screen as it is held: 528 wide and 792 tall. The panel itself is
// 792 x 528, so every point is turned a quarter on its way into the frame.
#pragma once
#include <stdint.h>

#include "pixel_font.h"

class Canvas {
 public:
  static constexpr int kWidth = 528, kHeight = 792, kStride = 792 / 8;
  static constexpr int kFrameBytes = kStride * kWidth;
  enum Ink { kBlack, kWhite };

  explicit Canvas(uint8_t* frame) : frame_(frame) {}  // a clear bit is ink

  void clear();
  uint8_t* bytes() { return frame_; }  // kFrameBytes of them
  void pixel(int x, int y, Ink ink = kBlack) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    uint8_t& b = frame_[(kWidth - 1 - x) * kStride + (y >> 3)];
    const uint8_t bit = uint8_t(0x80 >> (y & 7));
    if (ink == kBlack) b &= uint8_t(~bit);
    else b |= bit;
  }
  bool isBlack(int x, int y) const {
    return !(frame_[(kWidth - 1 - x) * kStride + (y >> 3)] & (0x80 >> (y & 7)));
  }
  void fill(int x, int y, int w, int h, Ink ink = kBlack);
  void dots(int x, int y, int w, int step);          // a light line across
  void dotsDown(int x, int y, int h, int step);      // and down
  void dim(int x, int y, int w, int h);              // one pixel in six, over what is there
  void ring(int x, int y, int w, int h, Ink ink = kBlack);             // the selection: 4 px, with 4 px corners
  // Text from the baseline. Returns the x after it.
  int text(const PixelFont& font, int x, int baseline, const char* text, size_t len);
  int text(const PixelFont& font, int x, int baseline, const char* text);
  void chevron(int cx, int cy, char way, int weight);  // 'u', 'd', 'l' or 'r'
  void arrow(int cx, int cy);     // to the left
  void ellipsis(int cx, int cy);
  void cog(int cx, int cy);

 private:
  uint8_t* frame_;
};
