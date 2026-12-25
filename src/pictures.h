// Pictures, turned into dots.
#pragma once
#include <FreeInkBook.h>
#include <layout/ChapterLayout.h>

#include <functional>
#include <string>
#include <vector>

#include "canvas.h"

enum class Picture : uint8_t { kDrawn, kStopped, kNone, kNoMemory, kBad };
using Stop = std::function<bool()>;  // asked often: true gives up, for a waiting button

// Draws a book's picture into its place on the screen.
Picture drawPicture(freeink::book::BookSource& source, const freeink::book::ZipCatalog& zip,
                    const freeink::book::PageImage& image, Canvas& c, const Stop& stop);

// Covers are kept on the card at the two sizes the Library draws.
struct CoverSize {
  char key;
  int w, h;
};
constexpr CoverSize kShelfCover{'m', 130, 194}, kSmallCover{'s', 76, 112};

const freeink::book::ManifestItem* coverItem(const freeink::book::Book& book);
Picture saveCovers(freeink::book::BookSource& source, const freeink::book::Book& book, const std::string& id,
                   const Stop& stop);
bool drawSavedCover(Canvas& c, const std::string& id, const CoverSize& size, int x, int y);
void removeCovers(const std::string& id);
// The cover over the whole screen, cropped a little if its shape is close.
Picture drawFullCover(freeink::book::BookSource& source, const freeink::book::Book& book, const std::string& id,
                      Canvas& c);

// Whether the reader chose our lettering over the book's picture. Kept as an empty file, so
// that it is there to ask for while the Library is out of memory.
bool lettered(const std::string& id);
void setLettered(const std::string& id, bool on);
