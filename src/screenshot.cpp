#include "screenshot.h"

#include <stdio.h>

#include <algorithm>

#include "canvas.h"
#include "card.h"

namespace screenshot {

const char* const kFolder = "/screenshots";

namespace {

// The PNG is written a row at a time, so it needs no more memory than a row. The picture is
// left uncompressed, in "stored" blocks, which keeps this short: about 53 KB a file.
constexpr int kRowBytes = 1 + Canvas::kWidth / 8;  // a filter byte, then the dots
constexpr uint32_t kRaw = uint32_t(kRowBytes) * Canvas::kHeight;
constexpr uint32_t kBlock = 65535;  // the most a stored block holds
constexpr uint32_t kBlocks = (kRaw + kBlock - 1) / kBlock;
constexpr uint32_t kData = 2 + kBlocks * 5 + kRaw + 4;  // zlib header, block headers, adler

uint32_t crcTable[256];

uint32_t crc(uint32_t c, const uint8_t* p, size_t n) {
  if (!crcTable[1])
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t v = i;
      for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
      crcTable[i] = v;
    }
  c = ~c;
  while (n--) c = crcTable[(c ^ *p++) & 0xFF] ^ (c >> 8);
  return ~c;
}

void be32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24), p[1] = uint8_t(v >> 16), p[2] = uint8_t(v >> 8), p[3] = uint8_t(v);
}

class Writer {
 public:
  explicit Writer(card::File& f) : f_(f) {}
  bool ok = true;
  void raw(const uint8_t* p, uint32_t n) { ok = ok && f_.append(p, n); }
  // Inside a chunk, what is written also counts toward its CRC.
  void chunk(const char* type, uint32_t length) {
    uint8_t h[8];
    be32(h, length);
    for (int i = 0; i < 4; ++i) h[4 + i] = uint8_t(type[i]);
    raw(h, 8);
    crc_ = crc(0, h + 4, 4);
  }
  void put(const uint8_t* p, uint32_t n) {
    crc_ = crc(crc_, p, n);
    raw(p, n);
  }
  void end() {
    uint8_t c[4];
    be32(c, crc_);
    raw(c, 4);
  }

 private:
  card::File& f_;
  uint32_t crc_ = 0;
};

std::string nextFree() {
  char path[48];
  for (int n = 1; n <= 9999; ++n) {
    snprintf(path, sizeof path, "%s/x3-%04d.png", kFolder, n);
    if (!card::exists(path)) return path;
  }
  return "";
}

}  // namespace

std::string save(const uint8_t* frame) {
  card::makeFolder(kFolder);
  const std::string path = nextFree();
  if (path.empty()) return "";
  card::File f;
  if (!f.create(path)) return "";
  Writer w(f);
  static const uint8_t kSignature[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  w.raw(kSignature, sizeof kSignature);

  uint8_t ihdr[13] = {};
  be32(ihdr, Canvas::kWidth);
  be32(ihdr + 4, Canvas::kHeight);
  ihdr[8] = 1;  // one bit a dot, gray, 1 is white: as the frame has it
  w.chunk("IHDR", sizeof ihdr);
  w.put(ihdr, sizeof ihdr);
  w.end();

  w.chunk("IDAT", kData);
  static const uint8_t kZlib[] = {0x78, 0x01};
  w.put(kZlib, 2);
  uint32_t a = 1, b = 0;  // Adler-32
  uint32_t left = kRaw, inBlock = 0;
  const Canvas c(const_cast<uint8_t*>(frame));
  uint8_t row[kRowBytes];
  for (int y = 0; y < Canvas::kHeight; ++y) {
    row[0] = 0;  // no filter
    for (int x = 0; x < Canvas::kWidth; x += 8) {
      uint8_t v = 0;
      for (int i = 0; i < 8; ++i) v = uint8_t(v << 1 | !c.isBlack(x + i, y));
      row[1 + x / 8] = v;
    }
    for (int i = 0; i < kRowBytes; ++i) a = (a + row[i]) % 65521, b = (b + a) % 65521;
    // A row may cross from one stored block into the next.
    for (int at = 0; at < kRowBytes;) {
      if (!inBlock) {
        inBlock = left < kBlock ? left : kBlock;
        const uint8_t h[5] = {uint8_t(left == inBlock), uint8_t(inBlock), uint8_t(inBlock >> 8),
                              uint8_t(~inBlock), uint8_t(~inBlock >> 8)};
        w.put(h, 5);
      }
      const uint32_t n = std::min(uint32_t(kRowBytes - at), inBlock);
      w.put(row + at, n);
      at += n, inBlock -= n, left -= n;
    }
  }
  uint8_t adler[4];
  be32(adler, b << 16 | a);
  w.put(adler, 4);
  w.end();

  w.chunk("IEND", 0);
  w.end();
  if (!f.close() || !w.ok) {
    card::remove(path);
    return "";
  }
  return path;
}

}  // namespace screenshot
