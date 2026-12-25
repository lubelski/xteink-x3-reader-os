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

bool saveBits(const std::string& id, const CoverSize& size, const uint8_t* gray, int grayW, int grayH) {
  const int stride = (size.w + 7) / 8;
  std::vector<uint8_t> bits(size_t(stride) * size.h), row(size.w);
  Dots dots(size.w);
  for (int y = 0; y < size.h; ++y) {
    const int y0 = y * grayH / size.h, y1 = std::max(y0 + 1, (y + 1) * grayH / size.h);
    for (int x = 0; x < size.w; ++x) {
      const int x0 = x * grayW / size.w, x1 = std::max(x0 + 1, (x + 1) * grayW / size.w);
      int sum = 0;
      for (int j = y0; j < y1; ++j)
        for (int i = x0; i < x1; ++i) sum += gray[size_t(j) * grayW + i];
      row[x] = uint8_t(sum / ((y1 - y0) * (x1 - x0)));
    }
    dots.row(row.data(), size.w, [&](int x, bool black) {
      if (black) bits[size_t(y) * stride + (x >> 3)] |= uint8_t(0x80 >> (x & 7));
    });
  }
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
  return saveBits(id, kShelfCover, gray, w, h) && saveBits(id, kSmallCover, gray, w, h) ? Picture::kDrawn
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
}

Picture drawFullCover(BookSource& source, const Book& book, Canvas& c) {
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
  return drawPicture(source, book.zip(), image, c, nullptr);
}
