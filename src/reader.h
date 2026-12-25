// One open book: its chapters laid out into pages, and where the reader is.
//
// Going somewhere only sets a goal. A page appears once its chapter is laid out that far, so
// call work() until ready(). The rest of the chapter is laid out by further calls to work(),
// a page at a time, so a button is never kept waiting.
#pragma once
#include <FreeInkBook.h>
#include <cache/PageCache.h>
#include <css/Css.h>
#include <layout/ChapterLayout.h>

#include <string>
#include <vector>

#include "book_font.h"
#include "card.h"
#include "memory.h"
#include "pictures.h"

struct PageStyle {
  uint8_t family = kCompact;
  uint8_t lines = 0;       // normal, open
  uint8_t margins = 0;     // narrow, normal, wide
  uint8_t paragraphs = 0;  // spaced, indented
  bool operator==(const PageStyle&) const = default;
};

struct Place {
  int spine = 0;
  uint32_t at = 0;  // characters into the chapter, so a new font keeps the place
};

class Reader {
 public:
  // An empty answer is success. Otherwise it says what went wrong.
  std::string open(const std::string& path, const PageStyle& style);
  void close();
  bool isOpen() const { return open_; }
  const std::string& id() const { return id_; }
  std::string title() const, author() const;

  void setStyle(const PageStyle& style);
  void goTo(Place place);
  void goToContents(int index);
  void turn(int by);  // 1 or -1
  bool ready() const { return !seeking_; }
  bool busy() const { return session_.active(); }
  bool work();  // false when there is nothing left to do
  std::string takeProblem();
  std::string takeNote() { std::string n; n.swap(note_); return n; }  // for tryBooks

  // Draws the text. True if the page has pictures too, which drawPictures() adds.
  bool drawText(Canvas& c);
  Picture drawPictures(Canvas& c, const Stop& stop);
  Picture drawCover(Canvas& c);
  bool hasCover() const { return open_ && coverItem(book_); }

  Place place() const { return place_; }
  int permille() const;
  int chapterCount() const { return int(book_.spineCount()); }
  int contentsCount() const { return int(book_.tocCount()); }
  std::string contentsTitle(int index) const;
  int contentsDepth(int index) const { return book_.tocEntry(size_t(index))->depth; }
  int contentsPermille(int index) const;  // where it starts, to its file
  int contentsHere() const;               // the entry the page is in, or -1

 private:
  enum class Goal : uint8_t { kPage, kCharacter, kAnchor, kLastPage };
  // Hands pages to the cache.
  class Sink : public freeink::book::PageSink {
   public:
    freeink::book::PageCacheWriter* to = nullptr;
    void onAnchor(uint32_t id, uint32_t at) override { to->onAnchor(id, at); }
    bool onPage(const freeink::book::Page& p) override { return to->onPage(p); }
  };

  void seek(int spine, Goal goal, uint32_t value);
  void openChapter(int spine);
  void closeChapter();
  void openPages();
  void failChapter(freeink::book::BookStatus status);
  bool resolve();  // reaches the goal if the pages for it are there
  bool done() const { return !session_.active(); }
  uint32_t pageCount() const { return reading_ ? pages_.pageCount() : writing_ ? writer_.pageCount() : 0; }
  uint32_t charStart(uint32_t page) const { return reading_ ? pages_.charStart(page) : writer_.charStart(page); }
  bool readPage(freeink::book::Page* out);
  void setPage(uint32_t page);
  void setParams();
  const freeink::book::ZipEntry* entry(int spine) const;

  bool open_ = false;
  std::string id_, problem_, note_;
  card::Book source_;
  card::Pages cache_;
  freeink::book::Book book_;
  Memory index_, pageMemory_, layoutMemory_, parseMemory_;
  freeink::book::CssStylesheet sheet_;
  std::vector<freeink::book::CssRule> rules_;
  PageStyle style_;
  freeink::book::LayoutParams params_;  // the engine reads these for as long as it lays out
  BookPixelFont font_{kCompact};
  std::vector<uint32_t> before_;    // bytes of text before each chapter, and in all
  std::vector<uint16_t> contentsSpine_;

  int spine_ = -1;  // the chapter whose pages are open
  std::string name_;
  uint32_t generation_ = 0;
  freeink::book::ChapterLayoutSession session_;
  freeink::book::PageCacheWriter writer_;
  freeink::book::PageCacheReader pages_;
  Sink sink_;
  bool reading_ = false, writing_ = false, incomplete_ = false;

  bool seeking_ = false;
  Goal goal_ = Goal::kPage;
  uint32_t goalValue_ = 0;
  int skipped_ = 0;
  uint32_t page_ = 0;
  Place place_;
};
