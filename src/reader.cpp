#include "reader.h"

#include <css/Css.h>
#include <epub/ImageProbe.h>
#include <string.h>

#include <algorithm>
#include <new>

#include "library.h"

using namespace freeink::book;

namespace {

const char* explain(BookStatus s) {
  switch (s) {
    case BookStatus::Encrypted: return "This book is locked to another app, so it can’t be opened here.";
    case BookStatus::OutOfMemory: return "This book needs more memory than the X3 has.";
    case BookStatus::IoError: return "The memory card could not be read.";
    default: return "This file is damaged, or it is not an EPUB.";
  }
}

// Start again from nothing, in place.
template <class T>
void renew(T& t) {
  t.~T();
  new (&t) T();
}

}  // namespace

std::string Reader::open(const std::string& path, const PageStyle& style) {
  close();
  if (!source_.open(path)) return "This book is no longer on the memory card.";
  id_ = bookId(path, uint32_t(source_.size()));
  BookStatus status = BookStatus::OutOfMemory;
  for (const int kb : {32, 48, 60}) {
    Memory scratch;
    if (!index_.take(size_t(kb) * 1024) || !scratch.takeWorkspace(64 * 1024)) break;
    renew(book_);
    status = book_.open(source_, index_.arena, scratch.arena);
    if (status != BookStatus::Ok) {
      note_ += "; index " + std::to_string(kb) + " KB: " + bookStatusName(status) + ", used " +
               std::to_string(index_.arena.highWater()) + " and " + std::to_string(scratch.arena.highWater());
    }
    if (status != BookStatus::OutOfMemory) break;
  }
  if (status == BookStatus::Ok && (!index_.trim() || !pageMemory_.take(16 * 1024))) status = BookStatus::OutOfMemory;
  if (status == BookStatus::Ok && !book_.spineCount()) status = BookStatus::NotEpub;
  if (status != BookStatus::Ok) {
    close();
    return explain(status);
  }
  before_.assign(book_.spineCount() + 1, 0);
  for (size_t i = 0; i < book_.spineCount(); ++i) {
    const ZipEntry* e = entry(int(i));
    before_[i + 1] = before_[i] + (e ? e->uncompressedSize : 0);
  }
  contentsSpine_.assign(book_.tocCount(), 0);
  for (size_t i = 0; i < book_.tocCount(); ++i) {
    for (size_t s = 0; s < book_.spineCount(); ++s) {
      if (strcmp(book_.spineItem(s)->href, book_.tocEntry(i)->href) == 0) {
        contentsSpine_[i] = uint16_t(s);
        break;
      }
    }
  }
  open_ = true;
  style_ = style;
  return "";
}

void Reader::close() {
  closeChapter();
  open_ = seeking_ = false;
  renew(book_);
  source_.close();
  index_.give();
  pageMemory_.give();
  std::vector<uint32_t>().swap(before_);
  std::vector<uint16_t>().swap(contentsSpine_);
  problem_.clear();
  place_ = Place();
}

std::string Reader::title() const { return book_.metadata().title ? book_.metadata().title : ""; }
std::string Reader::author() const { return book_.metadata().author ? book_.metadata().author : ""; }

const ZipEntry* Reader::entry(int spine) const {
  const ManifestItem* item = book_.spineItem(size_t(spine));
  return item ? book_.zip().find(item->href) : nullptr;
}

void Reader::setParams() {
  static constexpr int kMargin[] = {20, 32, 44};
  LayoutParams& p = params_;
  p = LayoutParams();
  p.pageWidth = Canvas::kWidth;
  p.pageHeight = Canvas::kHeight;
  const int margin = kMargin[style_.margins % 3];
  p.marginLeft = p.marginRight = int16_t(margin);
  font_.setFamily(FontFamily(style_.family));
  p.baseSizePx = font_.base();
  p.font = &font_;
  p.lineSpacingPct = style_.lines ? 125 : 100;
  // The same margin above and below, measured from the letters and not from the room their
  // lines leave: the top of a capital, and the lowest line the last row of text can stand on.
  const PixelFont& f = pixelFont(FontFamily(style_.family));
  p.marginTop = int16_t(margin - f.capTop());
  p.marginBottom = int16_t(std::max(0, margin - (f.line * p.lineSpacingPct / 100 - f.ascent)));
  // Paragraphs are set here, not by the book: half a line apart, or indented.
  Memory memory;
  CssStylesheetBuilder builder;
  if (memory.takeWorkspace(16 * 1024) && builder.begin(memory.arena)) {
    const char* css = style_.paragraphs ? "p{margin-top:0;margin-bottom:0;text-indent:1.2em}div{margin-bottom:0}"
                                        : "p{margin-top:0;margin-bottom:.5em;text-indent:0}div{margin-bottom:0}";
    builder.addText(css, uint32_t(strlen(css)));
    sheet_ = builder.finish();
    rules_.assign(sheet_.rules, sheet_.rules + sheet_.ruleCount);
    sheet_.rules = rules_.data();
    p.stylesheet = &sheet_;
  }
}

void Reader::setStyle(const PageStyle& style) {
  if (style == style_) return;
  style_ = style;
  if (!open_) return;
  closeChapter();
  goTo(place_);
}

void Reader::goTo(Place p) {
  const int spine = std::clamp(p.spine, 0, int(book_.spineCount()) - 1);
  seek(spine, Goal::kCharacter, spine == p.spine ? p.at : 0);
}

void Reader::goToContents(int index) {
  const TocEntry* e = book_.tocEntry(size_t(index));
  if (!e) return;
  if (e->fragment) seek(contentsSpine_[size_t(index)], Goal::kAnchor, ZipCatalog::hashPath(e->fragment));
  else seek(contentsSpine_[size_t(index)], Goal::kPage, 0);
}

void Reader::turn(int by) {
  if (seeking_ && goal_ != Goal::kPage) return;  // one jump at a time
  const uint32_t from = seeking_ ? goalValue_ : page_;
  if (by > 0) seek(spine_, Goal::kPage, from + 1);
  else if (from > 0) seek(spine_, Goal::kPage, from - 1);
  else if (spine_ > 0) seek(spine_ - 1, Goal::kLastPage, 0);
}

void Reader::seek(int spine, Goal goal, uint32_t value) {
  goal_ = goal;
  goalValue_ = value;
  seeking_ = true;
  skipped_ = 0;
  if (spine != spine_) openChapter(spine);
  resolve();
}

void Reader::closeChapter() {
  session_.abort();
  if (writing_) cache_.abandonWrite();
  cache_.closeRead();
  if (incomplete_) cache_.remove(name_.c_str());  // try it again another time
  reading_ = writing_ = incomplete_ = false;
  layoutMemory_.give();
  parseMemory_.give();
  spine_ = -1;
}

void Reader::openChapter(int spine) {
  closeChapter();
  spine_ = spine;
  page_ = 0;
  setParams();
  // The number goes up when the way pages are laid out changes, so old ones are not used.
  generation_ = layoutGenerationHash(params_, 0x58330100u + style_.family);
  char part[48];
  pageCacheName(uint16_t(spine), generation_, part, sizeof part);
  name_ = id_ + "-" + part;
  if (cache_.exists(name_.c_str())) {
    openPages();
    if (reading_) return;
  }
  const ZipEntry* e = entry(spine);
  if (!e) return;
  if (!layoutMemory_.takeWorkspace(56 * 1024) || !parseMemory_.takeWorkspace(52 * 1024)) return failChapter(BookStatus::OutOfMemory);
  renew(writer_);
  if (!writer_.begin(cache_, name_.c_str(), generation_, layoutMemory_.arena)) {
    cache_.abandonWrite();
    return failChapter(BookStatus::IoError);
  }
  writing_ = true;
  sink_.to = &writer_;
  const BookStatus status = session_.begin(source_, &book_.zip(), source_, *e, book_.spineItem(size_t(spine))->href,
                                           params_, layoutMemory_.arena, sink_, &parseMemory_.arena);
  if (status != BookStatus::Ok) failChapter(status);
}

void Reader::failChapter(BookStatus status) {
  session_.abort();
  const bool some = writing_ && writer_.pageCount() > 0;
  problem_ = status == BookStatus::OutOfMemory ? "Part of this chapter is missing. It needs more memory than the X3 has."
                                               : "Part of this chapter is missing. The file is damaged there.";
  incomplete_ = some;
  if (some && writer_.finish()) {
    writing_ = false;
  } else if (writing_) {
    cache_.abandonWrite();
    writing_ = false;
  }
  layoutMemory_.give();
  parseMemory_.give();
  if (some) openPages();
}

void Reader::openPages() {
  for (const int kb : {16, 48}) {
    if (!pageMemory_.take(size_t(kb) * 1024)) break;
    renew(pages_);
    const BookStatus status = pages_.open(cache_, name_.c_str(), generation_, pageMemory_.arena);
    reading_ = status == BookStatus::Ok && !pages_.isPartial();
    if (status != BookStatus::OutOfMemory) break;
  }
  if (!reading_) pageMemory_.take(16 * 1024);
}

bool Reader::work() {
  if (!open_) return false;
  if (session_.active()) {
    const BookStatus status = session_.step(1);
    if (status != BookStatus::Ok) {
      failChapter(status);
    } else if (writer_.failed()) {
      failChapter(BookStatus::IoError);
    } else if (session_.done()) {
      writer_.setTotalChars(session_.totalChars());
      session_.abort();
      writing_ = false;
      if (writer_.finish()) {
        layoutMemory_.give();
        parseMemory_.give();
        openPages();
      } else {
        failChapter(BookStatus::IoError);
      }
    }
    if (seeking_) resolve();
    return true;
  }
  if (seeking_) {
    resolve();
    return true;
  }
  return false;
}

void Reader::setPage(uint32_t page) {
  page_ = page;
  place_ = Place{spine_, charStart(page)};
  seeking_ = false;
}

bool Reader::resolve() {
  while (seeking_) {
    const uint32_t count = pageCount();
    if (done() && !count) {
      // Nothing in this chapter. Go on the way we were going, and turn round at the ends.
      const bool back = goal_ == Goal::kLastPage && spine_ > 0;
      const int next = back ? spine_ - 1 : spine_ + 1;
      if (++skipped_ > int(book_.spineCount()) || next >= int(book_.spineCount())) {
        seeking_ = false;
        place_ = Place{spine_, 0};
        if (problem_.empty()) problem_ = "There is nothing to show here.";
        return true;
      }
      if (!back) goal_ = Goal::kPage, goalValue_ = 0;
      openChapter(next);
      continue;
    }
    if (!count) return false;
    switch (goal_) {
      case Goal::kPage:
        if (goalValue_ < count) {
          setPage(goalValue_);
        } else if (!done()) {
          return false;
        } else if (spine_ + 1 < int(book_.spineCount())) {
          goalValue_ = 0;
          openChapter(spine_ + 1);
        } else {
          setPage(count - 1);  // the end of the book
        }
        break;
      case Goal::kLastPage:
        if (!done()) return false;
        setPage(count - 1);
        break;
      case Goal::kCharacter:
        // The last page so far may still be the right one, but only the next page shows it.
        if (!done() && goalValue_ && charStart(count - 1) <= goalValue_) return false;
        setPage(reading_ ? pages_.pageForChar(goalValue_) : writer_.pageForChar(goalValue_));
        // Keep the character itself, or every change of font would slip back to a page's start.
        place_.at = std::max(place_.at, goalValue_);
        break;
      case Goal::kAnchor: {
        uint32_t at = 0;
        const bool found = reading_ ? pages_.charForAnchor(goalValue_, &at) : writer_.charForAnchor(goalValue_, &at);
        if (!found && !done()) return false;
        goal_ = Goal::kCharacter;
        goalValue_ = found ? at : 0;
        break;
      }
    }
  }
  return true;
}

std::string Reader::takeProblem() {
  std::string p;
  p.swap(problem_);
  return p;
}

bool Reader::readPage(Page* out) {
  if (page_ >= pageCount()) return false;
  BookStatus status =
      reading_ ? pages_.readPage(page_, pageMemory_.arena, out) : writer_.readPage(page_, pageMemory_.arena, out);
  if (status == BookStatus::OutOfMemory && reading_ && pageMemory_.take(40 * 1024)) {
    // An unusually full page. What was in the old block is read again into the new one.
    renew(pages_);
    status = pages_.open(cache_, name_.c_str(), generation_, pageMemory_.arena);
    reading_ = status == BookStatus::Ok;
    if (reading_) status = pages_.readPage(page_, pageMemory_.arena, out);
  }
  if (status != BookStatus::Ok) {
    note_ += std::string("; page ") + std::to_string(page_) + " of " + std::to_string(pageCount()) + ": " + bookStatusName(status) +
             (reading_ ? "" : " while laying out") + ", used " + std::to_string(pageMemory_.arena.highWater());
  }
  if (status != BookStatus::Ok) problem_ = "This page could not be read from the memory card.";
  return status == BookStatus::Ok;
}

bool Reader::drawText(Canvas& c) {
  if (!open_) return false;
  const size_t mark = pageMemory_.arena.mark();
  Page p{};
  bool pictures = false;
  if (readPage(&p)) {
    font_.setFamily(FontFamily(style_.family));
    for (int i = 0; i < p.runCount; ++i) {
      const PageTextRun& r = p.runs[i];
      const int end = c.text(font_.face(r.sizePx, r.styleFlags), r.x, r.baselineY, r.text, r.len);
      if (r.styleFlags & freeink::font::StyleUnderline) c.fill(r.x, r.baselineY + 2, end - r.x, 1);
    }
    pictures = p.imageCount > 0;
  }
  pageMemory_.arena.release(mark);
  return pictures;
}

Picture Reader::drawPictures(Canvas& c, const Stop& stop) {
  const size_t mark = pageMemory_.arena.mark();
  Page p{};
  Picture result = Picture::kDrawn;
  if (readPage(&p)) {
    for (int i = 0; i < p.imageCount && result != Picture::kStopped; ++i) {
      const PageImage& image = p.images[i];
      const Picture drawn = drawPicture(source_, book_.zip(), image, c, stop);
      if (drawn == Picture::kDrawn) continue;
      freeink::book::ImageInfo info;
      const ZipEntry* e = book_.zip().find(image.href);
      Memory memory;
      if (e && memory.takeWorkspace(60 * 1024) && probeImage(source_, *e, memory.arena, &info) == BookStatus::Ok) {
        note_ += "; picture kind " + std::to_string(int(info.kind)) + (info.progressive ? " progressive " : " ") +
                 std::to_string(info.width) + "x" + std::to_string(info.height) + " at " + std::to_string(image.width) + "x" +
                 std::to_string(image.height) + ", workspace " + std::to_string(Memory::workspaceLeft());
      }
      c.fill(image.x, image.y, image.width, image.height, Canvas::kWhite);
      result = drawn;
    }
  }
  pageMemory_.arena.release(mark);
  return result;
}

Picture Reader::drawCover(Canvas& c) {
  if (!open_) return Picture::kNone;
  closeChapter();  // a large picture needs the room
  return drawFullCover(source_, book_, id_, c);
}

int Reader::permille() const {
  if (!open_ || before_.empty() || !before_.back()) return 0;
  const uint32_t count = pageCount();
  const int spine = place_.spine;
  if (done() && spine_ == spine && spine + 1 == int(book_.spineCount()) && count && page_ + 1 == count) return 1000;
  double part = 0;
  if (spine_ == spine && count) {
    if (reading_) part = pages_.totalChars() ? double(place_.at) / pages_.totalChars() : 0;
    else if (session_.totalChars()) part = double(place_.at) / session_.totalChars() * double(session_.bytesConsumed()) /
                                           double(std::max<uint64_t>(session_.bytesTotal(), 1));
  }
  const double bytes = before_[size_t(spine)] + std::min(part, 1.0) * (before_[size_t(spine) + 1] - before_[size_t(spine)]);
  return std::min(999, int(bytes * 1000 / before_.back()));
}

std::string Reader::contentsTitle(int i) const {
  const TocEntry* e = book_.tocEntry(size_t(i));
  std::string out;
  for (const char* s = e && e->title ? e->title : ""; *s; ++s) {
    const bool space = uint8_t(*s) <= ' ';
    if (space && (out.empty() || out.back() == ' ')) continue;
    out += space ? ' ' : *s;
  }
  return out;
}

int Reader::contentsPermille(int i) const {
  return before_.back() ? int(uint64_t(before_[contentsSpine_[size_t(i)]]) * 1000 / before_.back()) : 0;
}

int Reader::contentsHere() const {
  int here = -1;
  for (int i = 0; i < contentsCount(); ++i) {
    const int spine = contentsSpine_[size_t(i)];
    if (spine > place_.spine) continue;
    if (spine == place_.spine && spine_ == spine && pageCount()) {
      const TocEntry* e = book_.tocEntry(size_t(i));
      uint32_t at = 0;
      if (e->fragment) {
        const uint32_t id = ZipCatalog::hashPath(e->fragment);
        const bool found = reading_ ? pages_.charForAnchor(id, &at) : writer_.charForAnchor(id, &at);
        // An entry that starts on this page counts as here.
        const uint32_t end = page_ + 1 < pageCount() ? charStart(page_ + 1) : UINT32_MAX;
        if (!found || (at > place_.at && at >= end)) continue;
      }
    }
    here = i;
  }
  return here;
}
