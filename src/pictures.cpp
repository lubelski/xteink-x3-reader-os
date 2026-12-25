#include "pictures.h"

#include <epub/ImageProbe.h>
#include <render/ImageRenderer.h>
#include <string.h>

#include <algorithm>

#include "card.h"
#include "memory.h"

using namespace freeink::book;

namespace {

// Floyd and Steinberg's way of spreading each dot's error to its neighbours.
class Dots {
 public:
  explicit Dots(int width) : here_(width + 2), below_(width + 2) {}
  template <class Put>
  void row(const uint8_t* gray, int width, Put put) {
    for (int i = 0; i < width; ++i) {
      const int v = std::clamp(gray[i] + here_[i + 1], 0, 255);
      const bool black = v < 128;
      put(i, black);
      const int e = v - (black ? 0 : 255);
      here_[i + 2] += int16_t(e * 7 / 16);
      below_[i] += int16_t(e * 3 / 16);
      below_[i + 1] += int16_t(e * 5 / 16);
      below_[i + 2] += int16_t(e / 16);
    }
    here_.swap(below_);
    std::fill(below_.begin(), below_.end(), 0);
  }

 private:
  std::vector<int16_t> here_, below_;
};

// The black and white points of a cover: what all but 3 in 100 of its pixels are inside.
struct Levels {
  uint8_t low = 0, high = 255;
};

Levels levelsOf(const uint8_t* gray, size_t count) {
  std::vector<uint32_t> seen(256);
  for (size_t i = 0; i < count; ++i) ++seen[gray[i]];
  const uint32_t few = uint32_t(count * 3 / 100);
  int low = 0, high = 255;
  for (uint32_t sum = seen[0]; sum <= few && low < 255; sum += seen[size_t(++low)]) {}
  for (uint32_t sum = seen[255]; sum <= few && high > 0; sum += seen[size_t(--high)]) {}
  if (high - low < 16) return {};  // nearly one gray, which stretching would only make noisy
  return {uint8_t(low), uint8_t(high)};
}

// Covers get more care than pictures in the text: the contrast is stretched, the edges are
// sharpened, and the dots are Atkinson's, which let an eighth of the error or two go by, so
// that black and white stay clean. Rows go in from the top and come out two rows later.
class Clear {
 public:
  Clear(int width, Levels levels)
      : w_(width), raw_(size_t(width) * 5), soft_(size_t(width) * 5), stretch_(256), tone_(256) {
    for (auto& e : error_) e.assign(size_t(width) + 4, 0);
    const int range = std::max(1, levels.high - levels.low);
    for (int i = 0; i < 256; ++i) {
      stretch_[size_t(i)] = uint8_t(std::clamp((i - levels.low) * 255 / range, 0, 255));
      const float t = float(i) / 255;
      tone_[size_t(i)] = uint8_t(255 * (0.3f * t + 0.7f * t * t * (3 - 2 * t)) + 0.5f);
    }
  }
  template <class Put>
  void row(const uint8_t* gray, int width, Put put) {
    uint8_t* raw = &raw_[size_t(in_ % 5) * w_];
    uint8_t* soft = &soft_[size_t(in_ % 5) * w_];
    for (int x = 0; x < w_; ++x) raw[x] = x < width ? stretch_[gray[x]] : 255;
    for (int x = 0; x < w_; ++x) {
      int sum = 0;
      for (int k = -2; k <= 2; ++k) sum += kBlur[k + 2] * raw[std::clamp(x + k, 0, w_ - 1)];
      soft[x] = uint8_t(sum / 64);
    }
    ++in_;
    if (in_ >= 3) out(put);
  }
  template <class Put>
  void finish(Put put) {
    while (out_ < in_) out(put);
  }

 private:
  static constexpr int kBlur[5] = {5, 16, 22, 16, 5};  // of 64
  template <class Put>
  void out(Put put) {
    const uint8_t* raw = &raw_[size_t(out_ % 5) * w_];
    const uint8_t* soft[5];
    for (int k = -2; k <= 2; ++k) soft[k + 2] = &soft_[size_t(std::clamp(out_ + k, 0, in_ - 1) % 5) * w_];
    int16_t *here = error_[0].data() + 2, *next = error_[1].data() + 2, *after = error_[2].data() + 2;
    for (int x = 0; x < w_; ++x) {
      int sum = 0;
      for (int k = 0; k < 5; ++k) sum += kBlur[k] * soft[k][x];
      const int sharp = std::clamp(raw[x] + (raw[x] - sum / 64) * 3 / 2, 0, 255);
      const int v = std::clamp(tone_[size_t(sharp)] + here[x], 0, 255);
      const bool black = v < 128;
      if (black) put(x, out_);
      const int16_t e = int16_t((v - (black ? 0 : 255)) / 8);
      here[x + 1] += e, here[x + 2] += e;  // there are two to spare at each end
      next[x - 1] += e, next[x] += e, next[x + 1] += e;
      after[x] += e;
    }
    error_[0].swap(error_[1]);
    error_[1].swap(error_[2]);
    std::fill(error_[2].begin(), error_[2].end(), 0);
    ++out_;
  }
  int w_, in_ = 0, out_ = 0;
  std::vector<uint8_t> raw_, soft_, stretch_, tone_;
  std::vector<int16_t> error_[3];
};

// Decodes a picture and hands over its rows, using the workspace that is free.
template <class Row>
Picture decode(BookSource& source, const ZipCatalog& zip, const PageImage& image, const Stop& stop, Row row) {
  struct Call {
    const Stop& stop;
    Row& row;
    bool stopped = false;
    static bool each(void* user, uint16_t y, const uint8_t* gray, uint16_t width) {
      Call* me = static_cast<Call*>(user);
      if (me->stop && me->stop()) return me->stopped = true, false;
      me->row(int(y), gray, int(width));
      return true;
    }
  } call{stop, row};
  Memory memory;
  if (Memory::workspaceLeft() < 40 * 1024 || !memory.takeWorkspace(Memory::workspaceLeft() & ~size_t(15))) return Picture::kNoMemory;
  const BookStatus status = ImageRenderer::render(source, zip, image, memory.arena, Call::each, &call);
  if (call.stopped) return Picture::kStopped;
  if (status == BookStatus::OutOfMemory) return Picture::kNoMemory;
  return status == BookStatus::Ok ? Picture::kDrawn : Picture::kBad;
}

// The size to decode a w x h picture at so that it covers a box.
void cover(int w, int h, int boxW, int boxH, int* outW, int* outH) {
  if (int64_t(w) * boxH >= int64_t(h) * boxW) {
    *outH = boxH;
    *outW = std::max(boxW, int(int64_t(w) * boxH / h));
  } else {
    *outW = boxW;
    *outH = std::max(boxH, int(int64_t(h) * boxW / w));
  }
}

Picture probe(BookSource& source, const Book& book, const ManifestItem* item, ImageInfo* info) {
  if (!item) return Picture::kNone;
  const ZipEntry* entry = book.zip().find(item->href);
  if (!entry) return Picture::kNone;
  Memory memory;
  if (!memory.takeWorkspace(Memory::workspaceLeft() & ~size_t(15))) return Picture::kNoMemory;
  if (probeImage(source, *entry, memory.arena, info) != BookStatus::Ok) return Picture::kBad;
  return info->width && info->height && info->kind != ImageInfo::Kind::Unknown ? Picture::kDrawn : Picture::kBad;
}

std::string coverPath(const std::string& id, const CoverSize& size) {
  return std::string(card::kFolder) + "/covers/" + id + "." + size.key;
}

// The whole sleep screen, since a large PNG takes many seconds to draw.
std::string fullPath(const std::string& id) { return std::string(card::kFolder) + "/covers/" + id + ".full"; }

std::string letteredPath(const std::string& id) { return std::string(card::kFolder) + "/covers/" + id + ".own"; }

// The dots, then the two levels, which the full-screen cover uses.
bool saveBits(const std::string& id, const CoverSize& size, const uint8_t* gray, int grayW, int grayH, Levels levels) {
  const int stride = (size.w + 7) / 8;
  std::vector<uint8_t> bits(size_t(stride) * size.h), row(size.w);
  Clear dots(size.w, levels);
  const auto put = [&](int x, int y) { bits[size_t(y) * stride + (x >> 3)] |= uint8_t(0x80 >> (x & 7)); };
  for (int y = 0; y < size.h; ++y) {
    const int y0 = y * grayH / size.h, y1 = std::max(y0 + 1, (y + 1) * grayH / size.h);
    for (int x = 0; x < size.w; ++x) {
      const int x0 = x * grayW / size.w, x1 = std::max(x0 + 1, (x + 1) * grayW / size.w);
      int sum = 0;
      for (int j = y0; j < y1; ++j)
        for (int i = x0; i < x1; ++i) sum += gray[size_t(j) * grayW + i];
      row[x] = uint8_t(sum / ((y1 - y0) * (x1 - x0)));
    }
    dots.row(row.data(), size.w, put);
  }
  dots.finish(put);
  bits.push_back(levels.low);
  bits.push_back(levels.high);
  card::File f;
  return f.create(coverPath(id, size)) && f.append(bits.data(), uint32_t(bits.size())) && f.close();
}

}  // namespace

Picture drawPicture(BookSource& source, const ZipCatalog& zip, const PageImage& image, Canvas& c, const Stop& stop) {
  Dots dots(image.width);
  return decode(source, zip, image, stop, [&](int y, const uint8_t* gray, int width) {
    dots.row(gray, std::min(width, int(image.width)), [&](int x, bool black) {
      if (black) c.pixel(image.x + x, image.y + y);
    });
  });
}

const ManifestItem* coverItem(const Book& book) {
  const ManifestItem* named = nullptr;
  for (size_t i = 0; i < book.manifestCount(); ++i) {
    const ManifestItem* m = book.manifestItem(i);
    if (!m->mediaType || strncmp(m->mediaType, "image/", 6) != 0) continue;
    if (m->isCoverImage) return m;
    if (!named && ((m->id && strcasestr(m->id, "cover")) || (m->href && strcasestr(m->href, "cover")))) named = m;
  }
  return named;
}

Picture saveCovers(BookSource& source, const Book& book, const std::string& id, const Stop& stop) {
  ImageInfo info;
  const ManifestItem* item = coverItem(book);
  Picture result = probe(source, book, item, &info);
  if (result != Picture::kDrawn) return result;
  const int w = kShelfCover.w, h = kShelfCover.h;
  int wide, tall;
  cover(info.width, info.height, w, h, &wide, &tall);
  Memory grays;
  if (!grays.takeWorkspace(size_t(w) * h + 16)) return Picture::kNoMemory;
  uint8_t* gray = static_cast<uint8_t*>(grays.arena.alloc(size_t(w) * h, 1));
  memset(gray, 255, size_t(w) * h);
  const PageImage image{item->href, 0, 0, uint16_t(wide), uint16_t(tall)};
  result = decode(source, book.zip(), image, stop, [&](int y, const uint8_t* from, int width) {
    const int to = y - (tall - h) / 2, skip = std::max(0, (width - w) / 2);
    if (to >= 0 && to < h) memcpy(&gray[size_t(to) * w], from + skip, size_t(std::min(w, width - skip)));
  });
  if (result != Picture::kDrawn) return result;
  card::remove(fullPath(id));  // it is drawn again from the new levels
  const Levels levels = levelsOf(gray, size_t(w) * h);
  return saveBits(id, kShelfCover, gray, w, h, levels) && saveBits(id, kSmallCover, gray, w, h, levels)
             ? Picture::kDrawn
             : Picture::kBad;
}

bool drawSavedCover(Canvas& c, const std::string& id, const CoverSize& size, int x, int y) {
  const int stride = (size.w + 7) / 8;
  std::vector<uint8_t> bits(size_t(stride) * size.h);
  card::File f;
  if (!f.open(coverPath(id, size)) || f.read(0, bits.data(), uint32_t(bits.size())) != int(bits.size())) return false;
  for (int j = 0; j < size.h; ++j)
    for (int i = 0; i < size.w; ++i)
      if (bits[size_t(j) * stride + (i >> 3)] & (0x80 >> (i & 7))) c.pixel(x + i, y + j);
  return true;
}

void removeCovers(const std::string& id) {
  card::remove(coverPath(id, kShelfCover));
  card::remove(coverPath(id, kSmallCover));
  card::remove(fullPath(id));
  card::remove(letteredPath(id));
}

bool lettered(const std::string& id) { return card::exists(letteredPath(id)); }

void setLettered(const std::string& id, bool on) {
  if (!on) {
    card::remove(letteredPath(id));
    return;
  }
  card::File f;
  if (f.create(letteredPath(id))) f.close();
}

Picture drawFullCover(BookSource& source, const Book& book, const std::string& id, Canvas& c) {
  {
    card::File f;
    if (f.open(fullPath(id)) && f.size() == Canvas::kFrameBytes &&
        f.read(0, c.bytes(), Canvas::kFrameBytes) == Canvas::kFrameBytes) {
      return Picture::kDrawn;
    }
    c.clear();
  }
  ImageInfo info;
  const ManifestItem* item = coverItem(book);
  const Picture found = probe(source, book, item, &info);
  if (found != Picture::kDrawn) return found;
  const int w = Canvas::kWidth, h = Canvas::kHeight;
  int wide, tall;
  cover(info.width, info.height, w, h, &wide, &tall);
  if (wide > w * 8 / 7 || tall > h * 8 / 7 || info.width < w || info.height < h) {
    // Another shape, or too small to fill the screen: show all of it, in the middle.
    wide = std::min({w, int(info.width), int(int64_t(info.width) * h / info.height)});
    tall = std::max(1, int(int64_t(info.height) * wide / info.width));
  }
  const PageImage image{item->href, int16_t((w - wide) / 2), int16_t((h - tall) / 2), uint16_t(wide), uint16_t(tall)};
  Levels levels;
  {
    uint8_t kept[2];
    card::File f;
    const uint32_t at = uint32_t((kShelfCover.w + 7) / 8 * kShelfCover.h);
    if (f.open(coverPath(id, kShelfCover)) && f.read(at, kept, 2) == 2 && kept[0] < kept[1]) levels = {kept[0], kept[1]};
  }
  Clear dots(wide, levels);
  const auto put = [&](int x, int y) { c.pixel(image.x + x, image.y + y); };
  const Picture drawn = decode(source, book.zip(), image, nullptr,
                               [&](int, const uint8_t* gray, int width) { dots.row(gray, std::min(width, wide), put); });
  dots.finish(put);
  if (drawn == Picture::kDrawn) {
    card::File f;
    const bool kept = f.create(fullPath(id)) && f.append(c.bytes(), Canvas::kFrameBytes);
    if (!f.close() || !kept) card::remove(fullPath(id));
  }
  return drawn;
}
