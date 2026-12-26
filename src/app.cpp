#include "app.h"

#include <stdlib.h>

#include <algorithm>

#include "card.h"
#include "screenshot.h"

#ifndef READER_VERSION
#define READER_VERSION "0.1"
#endif

namespace {

constexpr int kFastBeforeClean = 12;
std::string settingsPath() { return std::string(card::kFolder) + "/settings.txt"; }
std::string placePath(const std::string& id) { return std::string(card::kFolder) + "/places/" + id; }
std::string percent(int permille) { return std::to_string(std::max(permille, 0) / 10) + "%"; }

// The value of one "name=value" line.
std::string setting(const std::string& text, const std::string& name) {
  const std::string find = "\n" + name + "=";
  const size_t at = ("\n" + text).find(find);
  if (at == std::string::npos) return "";
  const size_t from = at + find.size() - 1;
  return text.substr(from, text.find('\n', from) - from);
}

const char* const kLines[] = {"Normal", "Open"};
const char* const kMargins[] = {"Narrow", "Normal", "Wide"};
const char* const kParagraphs[] = {"Spaced", "Indented"};
const char* const kOrders[] = {"Recent", "Title", "Author"};

ui::Row coverRow(const std::string& id, bool has) {
  if (!has) return {"Cover", "Lettering", false, 0, false, ""};  // there is no picture
  return {"Cover", lettered(id) ? "Lettering" : "Picture"};
}

}  // namespace

// ---- What is kept on the card ----

void App::loadSettings() {
  std::string t;
  if (!card::readText(settingsPath(), t)) return;
  const auto number = [&](const char* name, int most, int otherwise) {
    const std::string v = setting(t, name);
    const int n = v.empty() ? otherwise : atoi(v.c_str());
    return n >= 0 && n < most ? n : otherwise;
  };
  style_.family = uint8_t(number("font", kFamilyCount, kCompact));
  style_.lines = uint8_t(number("lines", 2, 0));
  style_.margins = uint8_t(number("margins", 3, 0));
  style_.paragraphs = uint8_t(number("paragraphs", 2, 0));
  order_ = Order(number("order", int(Order::kCount), 0));
  covers_ = number("covers", 2, 1);
  sleepAfter_ = number("sleep", 4, 1);
  goLast_ = number("go_button", 2, 0);
  wasReading_ = number("reading", 2, 0);
  path_ = setting(t, "book");
}

void App::saveSettings() {
  std::string t;
  const auto put = [&](const char* name, int v) { t += std::string(name) + "=" + std::to_string(v) + "\n"; };
  put("font", s_ == Screen::kPicker ? familyBefore_ : style_.family);
  put("lines", style_.lines);
  put("margins", style_.margins);
  put("paragraphs", style_.paragraphs);
  put("order", int(order_));
  put("covers", covers_);
  put("sleep", sleepAfter_);
  put("go_button", goLast_);
  put("reading", overBook());
  t += "book=" + path_ + "\n";
  card::writeText(settingsPath(), t);
}

void App::keepPlace() {
  placeMoved_ = false;
  if (!reader_.isOpen() || !reader_.ready()) return;
  const Place p = reader_.place();
  const int here = reader_.contentsHere();
  card::writeText(placePath(reader_.id()), "spine=" + std::to_string(p.spine) + "\nat=" + std::to_string(p.at) +
                                               "\npermille=" + std::to_string(reader_.permille()) + "\nchapter=" +
                                               (here >= 0 ? reader_.contentsTitle(here) : "") + "\n");
}

BookRecord App::readPlace(const std::string& id) const {
  BookRecord b;
  std::string t;
  if (id.empty() || !card::readText(placePath(id), t)) return b;
  b.permille = atoi(setting(t, "permille").c_str());
  b.chapter = setting(t, "chapter");
  return b;
}

// ---- Going places ----

void App::start(bool resume) {
  Memory::reserveWorkspace();
  card::makeFolders();
  loadSettings();
  if (resume && wasReading_ && !path_.empty() && card::exists(path_)) openBook(path_);
  else openLibrary();
}

void App::show(Screen s, int page, int chosen) {
  // Only the drawers of one book, or of the Library, share what is over them.
  const bool drawers = isList() && s_ != Screen::kLibrary && s != Screen::kLibrary && s != Screen::kReading &&
                       s != Screen::kPicker;
  behindKept_ = behindKept_ && drawers;
  if (s_ == Screen::kLibrary && s != Screen::kLibrary) libraryPage_ = page_;
  s_ = s;
  page_ = page;
  chosen_ = chosen;
  sure_ = onlyRing_ = false;
  changed_ = true;
}

void App::backToLibrary() {
  show(Screen::kLibrary);
  page_ = std::min(libraryPage_, pages() - 1);
}

void App::openLibrary() {
  if (reader_.isOpen()) {
    keepPlace();
    reader_.close();
  }
  if (!library_.loaded()) library_.load();
  current_ = path_.empty() ? -1 : library_.find(path_);
  if (current_ >= 0) {
    BookRecord& b = library_.books[size_t(current_)];
    const BookRecord place = readPlace(b.id);
    if (place.permille >= 0 && b.lastRead) b.permille = place.permille, b.chapter = place.chapter;
  }
  sortLibrary();
  libraryPage_ = 0;
  show(Screen::kLibrary);
  library_.save();
  saveSettings();
}

void App::sortLibrary() {
  library_.sort(order_);
  current_ = path_.empty() ? -1 : library_.find(path_);
  if (current_ >= 0 && !library_.books[size_t(current_)].lastRead) current_ = -1;
  shelf_.clear();
  for (int i = 0; i < library_.count(); ++i)
    if (i != current_ || order_ != Order::kRecent) shelf_.push_back(i);
}

// By value: the record it may come from goes away here.
void App::openBook(std::string path) {
  if (library_.loaded()) {
    const int i = library_.find(path);
    if (i >= 0) {
      uint32_t latest = 0;
      for (const BookRecord& b : library_.books) latest = std::max(latest, b.lastRead);
      BookRecord& b = library_.books[size_t(i)];
      b.lastRead = latest + 1;
      b.permille = std::max(b.permille, 0);
      library_.save();
    }
    library_.unload();
  }
  shelf_.clear();
  const std::string problem = reader_.open(path, style_);
  if (!problem.empty()) {
    openLibrary();
    say(problem);
    return;
  }
  path_ = path;
  Place p;
  std::string t;
  if (card::readText(placePath(reader_.id()), t)) {
    p.spine = atoi(setting(t, "spine").c_str());
    p.at = uint32_t(strtoul(setting(t, "at").c_str(), nullptr, 10));
  }
  reader_.goTo(p);
  wantedAt_ = host_.now();
  show(Screen::kReading);
  saveSettings();
  marks_ = true;  // a new book starts on a clean screen
}

void App::saveScreen() {
  const std::string path = screenshot::save(c_.bytes());
  say(path.empty() ? "The card did not take the screenshot." : "Saved " + path.substr(1));
}

void App::say(const std::string& s) {
  message_ = s;
  waiting_ = false;
  changed_ = true;
}

// ---- What each screen holds ----

int App::count() const {
  switch (s_) {
    case Screen::kLibrary: return int(shelf_.size());
    case Screen::kLibraryMenu: return 3;
    case Screen::kDevice: return 5;
    case Screen::kBook: return 6;
    case Screen::kMenu: return 3;
    case Screen::kContents: return reader_.contentsCount();
    case Screen::kText: return 4;
    case Screen::kPicker: return kFamilyCount;
    case Screen::kThisBook: return 3;
    default: return 0;
  }
}

ui::Row App::row(int i) const {
  switch (s_) {
    case Screen::kLibrary: {
      const BookRecord& b = library_.books[size_t(shelf_[size_t(i)])];
      return {b.title, b.author};
    }
    case Screen::kLibraryMenu:
      if (i == 0) return {"Order", kOrders[int(order_)]};
      if (i == 1) return {"Show", covers_ ? "Covers" : "List"};
      return {"Device", "", true};
    case Screen::kDevice: {
      if (i == 0) return {"Sleep after", std::to_string(sleepMinutes()) + " minutes"};
      if (i == 1) return {"Go button", goLast_ ? "Last" : "Second"};
      const int level = host_.battery();
      if (i == 2) return {"Battery", level < 0 ? "Not known" : std::to_string(level) + "%", false, 0, false, ""};
      if (i == 3) return {"Books", std::to_string(library_.count()) + (library_.count() == kMostBooks ? ", the most" : ""), false, 0, false, ""};
      return {"Version", READER_VERSION, false, 0, false, ""};
    }
    case Screen::kBook: {
      const BookRecord& b = library_.books[size_t(book_)];
      if (i == 0) return {b.author.empty() ? "Author not given" : b.author,
                          b.permille < 0 ? "Not started" : percent(b.permille), false, 0, false, ""};
      if (i == 1) return coverRow(b.id, b.hasCover);
      if (i == 2) return {"Start over", ""};
      if (i == 3) return {"Mark as finished", ""};
      if (i == 4) return {"Take off Recent", ""};
      return {"Delete", sure_ ? "Press again to delete" : "", false, 0, false, "Delete"};
    }
    case Screen::kMenu: {
      if (i == 0) {
        const int here = reader_.contentsHere(), n = reader_.contentsCount();
        return {"Contents", n ? std::to_string(std::max(here, 0) + 1) + " of " + std::to_string(n) : "None", true};
      }
      if (i == 1) return {"Text", ui::familyName(style_.family), true};
      return {"Book info", "", true};
    }
    case Screen::kContents:
      return {reader_.contentsTitle(i), percent(reader_.contentsPermille(i)), false, reader_.contentsDepth(i),
              i == reader_.contentsHere()};
    case Screen::kText:
      if (i == 0) return {"Font", ui::familyName(style_.family)};
      if (i == 1) return {"Lines", kLines[style_.lines]};
      if (i == 2) return {"Margins", kMargins[style_.margins]};
      return {"Paragraphs", kParagraphs[style_.paragraphs]};
    case Screen::kThisBook:
      if (i == 0) return {reader_.author().empty() ? "Author not given" : reader_.author(),
                          percent(reader_.permille()), false, 0, false, ""};
      if (i == 1) return coverRow(reader_.id(), reader_.hasCover());
      return {"Start over", ""};
    default: return {};
  }
}

// The top line of a drawer says what it is about, and the page bar says which part this is.
std::string App::heading() const {
  switch (s_) {
    case Screen::kLibraryMenu: case Screen::kDevice: return "Library";
    case Screen::kBook: return library_.books[size_t(book_)].title;
    default: return reader_.title().empty() ? "This book" : reader_.title();
  }
}

const char* App::label() const {
  switch (s_) {
    case Screen::kLibrary: return kOrders[int(order_)];
    case Screen::kDevice: return "Device";
    case Screen::kBook: case Screen::kThisBook: return "Book info";
    case Screen::kContents: return "Contents";
    case Screen::kText: return "Text";
    default: return "Menu";
  }
}

int App::atHand() const {
  if (chosen_ == kNow) return current_;
  return chosen_ >= 0 ? shelf_[size_t(chosen_)] : -1;
}

const char* App::firstMark() const {
  if (s_ != Screen::kLibrary) return ui::kBack;
  return atHand() >= 0 ? ui::kMore : "";
}

const char* App::secondMark() const {
  if (s_ == Screen::kPicker) return ui::kGo;
  // With nothing selected, go selects something.
  return chosen_ >= 0 && s_ != Screen::kLibrary ? row(chosen_).act : ui::kGo;
}

// ---- Buttons ----

// Where the selection goes. It stays in what is showing, and stops at its ends. From nothing,
// down goes to the first thing, which on the Library's first page is the book being read.
int App::moved(int by) const {
  const int n = count(), from = page_ * perPage(), to = std::min(n, from + perPage()) - 1;
  if (s_ != Screen::kLibrary) return !n ? kNothing : chosen_ < 0 ? from : std::clamp(chosen_ + by, from, to);
  const bool now = current_ >= 0;
  if (by < 0) {
    if (chosen_ > from) return chosen_ - 1;
    return chosen_ == from && now ? kNow : kCog;
  }
  if (chosen_ >= 0) return std::min(chosen_ + 1, to);
  if (now && (chosen_ == kCog || (chosen_ == kNothing && (!page_ || !n)))) return kNow;
  return n ? from : chosen_ == kNothing ? kCog : chosen_;
}

void App::move(int by) {
  const int n = count(), was = chosen_;
  if (s_ == Screen::kPicker) {
    chosen_ = std::clamp(chosen_ + by, 0, n - 1);
    if (chosen_ == was) return;
    style_.family = uint8_t(chosen_);
    reader_.setStyle(style_);
    wantedAt_ = host_.now();
  } else {
    chosen_ = moved(by);
    if (chosen_ == was) return;
    onlyRingMoves(was);
  }
  sure_ = false;
  changed_ = true;
}

// Covers take time to read from the card, so where the ring is all that moves, only it is drawn.
void App::onlyRingMoves(int was) {
  if (s_ != Screen::kLibrary || !covers_ || (changed_ && !onlyRing_)) {
    onlyRing_ = false;
    return;
  }
  if (!onlyRing_) ringAt_ = was;
  onlyRing_ = true;
}

void App::turnPage(int by) {
  const int to = std::clamp(page_ + by, 0, pages() - 1), was = chosen_;
  if (to == page_ && (by > 0 || was == kNothing)) return;
  chosen_ = kNothing;  // and left of the first page, that is all it does
  if (to == page_) onlyRingMoves(was);
  else onlyRing_ = false;
  page_ = to;
  sure_ = false;
  changed_ = true;
}

Button App::buttonFor(Button job) const {
  if (!goLast_ || !barShows()) return job;  // reading has no bar, and keeps its own buttons
  switch (job) {
    case Button::kUp: return Button::kSecond;
    case Button::kDown: return Button::kUp;
    case Button::kSecond: return Button::kDown;
    default: return job;
  }
}

void App::press(Button b) {
  if (!message_.empty() && !waiting_) {  // any button puts a message away
    message_.clear();
    changed_ = true;
    behindKept_ = false;
    return;
  }
  for (const Button job : {Button::kSecond, Button::kUp, Button::kDown}) {
    if (buttonFor(job) != b) continue;
    b = job;
    break;
  }
  if (b == Button::kFirst) return first();
  if (b == Button::kSecond) return second();
  if (b == Button::kPower) return;
  if (s_ == Screen::kReading) {
    reader_.turn(b == Button::kDown || b == Button::kRightSide ? 1 : -1);
    wantedAt_ = host_.now();
    movedAt_ = wantedAt_;
    placeMoved_ = changed_ = true;
    return;
  }
  if (b == Button::kUp || b == Button::kDown) return move(b == Button::kDown ? 1 : -1);
  if (isList()) turnPage(b == Button::kRightSide ? 1 : -1);
}

void App::first() {
  switch (s_) {
    case Screen::kLibrary:
      if (atHand() < 0) return;
      book_ = atHand();
      return show(Screen::kBook);
    case Screen::kLibraryMenu: case Screen::kBook: return backToLibrary();
    case Screen::kDevice: return show(Screen::kLibraryMenu);
    case Screen::kReading: return openLibrary();
    case Screen::kMenu: return show(Screen::kReading);
    case Screen::kPicker:
      style_.family = familyBefore_;
      reader_.setStyle(style_);
      wantedAt_ = host_.now();
      return show(Screen::kText, 0, 0);
    default: return show(Screen::kMenu);
  }
}

void App::second() {
  if (s_ == Screen::kReading) return show(Screen::kMenu);
  if (s_ == Screen::kPicker) {
    show(Screen::kText, 0, 0);
    return saveSettings();
  }
  if (chosen_ == kNothing) return move(1);
  if (s_ == Screen::kLibrary) {
    if (chosen_ == kCog) return show(Screen::kLibraryMenu);
    if (atHand() >= 0) openBook(library_.books[size_t(atHand())].path);
    return;
  }
  changed_ = true;
  const int i = chosen_;
  switch (s_) {
    case Screen::kLibraryMenu:
      if (i == 2) return show(Screen::kDevice);
      if (i == 0) order_ = Order((int(order_) + 1) % int(Order::kCount));
      if (i == 1) covers_ = !covers_;
      libraryPage_ = 0;
      sortLibrary();
      return saveSettings();
    case Screen::kDevice:
      if (i > 1) return;
      if (i == 0) sleepAfter_ = (sleepAfter_ + 1) % 4;
      else goLast_ = !goLast_;
      return saveSettings();
    case Screen::kBook: {
      BookRecord& b = library_.books[size_t(book_)];
      if (i == 0) return;
      if (i == 1) {
        if (b.hasCover) setLettered(b.id, !lettered(b.id));
        behindKept_ = false;  // it may show there too
        return;
      }
      if (i == 5) {
        if (!sure_) {
          sure_ = true;
          return;
        }
        if (b.path == path_) path_.clear();
        library_.remove(book_);
      } else {
        if (i == 2) {
          card::remove(placePath(b.id));
          b.permille = b.lastRead ? 0 : -1;
          b.chapter.clear();
        }
        if (i == 3) {
          b.permille = 1000;
          // Opening it again still goes to the page it was left on.
          std::string t;
          card::readText(placePath(b.id), t);
          card::writeText(placePath(b.id), "spine=" + setting(t, "spine") + "\nat=" + setting(t, "at") +
                                               "\npermille=1000\nchapter=" + b.chapter + "\n");
        }
        if (i == 4) {
          b.lastRead = 0;
          if (b.path == path_) path_.clear();
        }
        library_.save();
      }
      sortLibrary();
      saveSettings();
      return backToLibrary();
    }
    case Screen::kMenu:
      if (i == 0 && !reader_.contentsCount()) return;
      if (i == 0) return show(Screen::kContents, std::max(0, reader_.contentsHere()) / ui::kRowsPerPage);
      return show(i == 1 ? Screen::kText : Screen::kThisBook);
    case Screen::kContents: reader_.goToContents(i); break;
    case Screen::kText:
      if (i == 0) {
        familyBefore_ = style_.family;
        return show(Screen::kPicker, 0, style_.family);
      }
      if (i == 1) style_.lines = uint8_t((style_.lines + 1) % 2);
      if (i == 2) style_.margins = uint8_t((style_.margins + 1) % 3);
      if (i == 3) style_.paragraphs = uint8_t((style_.paragraphs + 1) % 2);
      reader_.setStyle(style_);
      wantedAt_ = host_.now();
      behindKept_ = false;  // the page over the drawer shows the change
      return saveSettings();
    case Screen::kThisBook:
      if (i == 0) return;
      if (i == 1) {
        if (reader_.hasCover()) setLettered(reader_.id(), !lettered(reader_.id()));
        return;
      }
      reader_.goTo(Place{0, 0});
      break;
    default: return;
  }
  // Somewhere else in the book.
  wantedAt_ = movedAt_ = host_.now();
  placeMoved_ = true;
  show(Screen::kReading);
}

// ---- Between presses ----

bool App::work() {
  if (overBook()) {
    const bool was = reader_.ready();
    const bool more = reader_.work();
    if (!was && reader_.ready()) {
      changed_ = true;
      if (waiting_) message_.clear(), waiting_ = false, behindKept_ = false;
    }
    if (!was && !reader_.ready() && message_.empty() && host_.now() - wantedAt_ > 1000) {
      message_ = "One moment…";
      waiting_ = changed_ = true;
    }
    if (reader_.ready()) {
      const std::string problem = reader_.takeProblem();
      if (!problem.empty()) say(problem);
    }
    if (more) return true;
    if (picturesDue_ && s_ == Screen::kReading && !changed_) {
      const Picture drawn = reader_.drawPictures(c_, host_.pressWaiting);
      if (drawn == Picture::kStopped) return true;
      picturesDue_ = false;
      picturesAdded_ = marks_ = true;
      return true;
    }
    if (placeMoved_ && host_.now() - movedAt_ > 1500) {
      keepPlace();
      return true;
    }
    return placeMoved_;
  }
  return learnBooks();
}

// Titles and covers, one book at a time, with the page that is showing first.
bool App::learnBooks() {
  if (!library_.loaded()) return false;
  int next = -1;
  bool showing = false;
  const auto want = [&](int i, bool on) {
    if (next < 0 && i >= 0 && library_.books[size_t(i)].state == BookRecord::kNew) next = i, showing = on;
  };
  want(current_, true);
  if (s_ == Screen::kLibrary) {
    const int from = page_ * perPage();
    for (int i = from; i < std::min(count(), from + perPage()); ++i) want(shelf_[size_t(i)], true);
  }
  for (int i = 0; i < library_.count() && next < 0; ++i) want(i, false);
  if (next < 0) return false;
  if (!library_.learn(library_.books[size_t(next)], host_.pressWaiting)) return true;
  bool left = false, leftHere = false;
  const int from = page_ * perPage();
  for (size_t i = 0; i < shelf_.size(); ++i) {
    if (library_.books[size_t(shelf_[i])].state != BookRecord::kNew) continue;
    left = true;
    if (int(i) >= from && int(i) < from + perPage()) leftHere = true;
  }
  // Show a page once all of it is known, and put the books in order once they all are.
  if (s_ == Screen::kLibrary && ((showing && !leftHere) || !left)) {
    if (!left && chosen_ < 0) sortLibrary();
    changed_ = true;
    onlyRing_ = false;
  }
  if (!left || showing || next % 8 == 0) library_.save();
  return true;
}

// ---- Drawing ----

void App::ring(int at, bool draw) {
  if (at == kCog) ui::cogRing(c_, draw);
  else if (at == kNow) ui::readingNowRing(c_, draw);
  else if (at >= 0) ui::shelfRing(c_, at - page_ * perPage(), draw);
}

void App::drawScreen() {
  if (onlyRing_) {
    onlyRing_ = false;
    if (s_ == Screen::kLibrary && covers_ && message_.empty()) {
      ring(ringAt_, false);
      ring(chosen_, true);
      ui::controlBar(c_, firstMark(), secondMark(), true, goLast_);
      marks_ = true;
      return;
    }
  }
  const bool drawer = isList() && s_ != Screen::kLibrary;
  if (!drawer || !behindKept_) {
    c_.clear();
    if (overBook()) {
      const bool pictures = reader_.drawText(c_);
      picturesDue_ = pictures && s_ == Screen::kReading;
    } else {
      if (current_ >= 0) {
        ui::readingNow(c_, library_.books[size_t(current_)]);
        marks_ = true;
      } else {
        ui::text(c_, ui::bold(), "Library", 48, ui::kDrawerTop + 22);
      }
      ui::battery(c_, host_.battery());
      ui::cog(c_);
      if (s_ == Screen::kLibrary && chosen_ < 0) ring(chosen_, true);
    }
    if (drawer) ui::dimAbove(c_);
  }
  behindKept_ = drawer;
  if (drawer) {
    ui::drawerFrame(c_);
    ui::title(c_, heading());
  }
  if (isList()) ui::pageBar(c_, pages(), page_, label());
  const int from = page_ * perPage(), chosen = chosen_ < 0 ? -1 : chosen_ - from;
  if (s_ == Screen::kLibrary) {
    std::vector<const BookRecord*> on;
    for (int i = from; i < std::min(count(), from + perPage()); ++i) on.push_back(&library_.books[size_t(shelf_[size_t(i)])]);
    if (covers_) ui::shelf(c_, on, chosen);
    else ui::bookRows(c_, on, chosen);
    marks_ = marks_ || (covers_ && !on.empty());
  } else if (isList()) {
    std::vector<ui::Row> on;
    for (int i = from; i < std::min(count(), from + perPage()); ++i) on.push_back(row(i));
    ui::rows(c_, on, chosen);
  }
  if (s_ == Screen::kBook || s_ == Screen::kThisBook) {  // under the rows, what Cover changes
    BookRecord b;
    if (s_ == Screen::kBook) b = library_.books[size_t(book_)];
    else b.id = reader_.id(), b.title = reader_.title(), b.author = reader_.author(), b.hasCover = reader_.hasCover();
    ui::cover(c_, b, kShelfCover, (Canvas::kWidth - kShelfCover.w) / 2, 498);
    marks_ = true;
  }
  if (s_ == Screen::kLibrary && !library_.count()) {
    ui::wrapped(c_, ui::font(), card::ready() ? "No books yet. Copy EPUB files onto the memory card, then press the power button twice."
                                              : "The memory card is missing, or it can’t be read.", 48, 240, 432, 4);
  }
  if (s_ == Screen::kPicker) ui::fontPicker(c_, chosen_);
  if (s_ != Screen::kReading) ui::controlBar(c_, firstMark(), secondMark(), count() > 0 || s_ == Screen::kLibrary, goLast_);
  if (!message_.empty()) {
    ui::message(c_, message_);
    behindKept_ = false;
  }
}

Refresh App::draw() {
  if (picturesAdded_ && !changed_) {
    picturesAdded_ = false;
    ++fast_;
    return Refresh::kFast;
  }
  // The old page stays up until the new one is ready.
  if (!changed_ || (overBook() && !reader_.ready() && message_.empty())) return Refresh::kNone;
  const bool hadMarks = marks_;
  marks_ = picturesAdded_ = false;
  if (overBook() && !reader_.ready()) ui::message(c_, message_);  // over the old page
  else drawScreen();
  changed_ = false;
  // Clean when a page of the book follows pictures, or after many fast changes.
  if (s_ == Screen::kReading && message_.empty() && (hadMarks || fast_ >= kFastBeforeClean)) {
    fast_ = 0;
    return Refresh::kClean;
  }
  marks_ = marks_ || hadMarks;
  ++fast_;
  return Refresh::kFast;
}

void App::sleep() {
  if (s_ == Screen::kPicker) style_.family = familyBefore_, show(Screen::kText);
  saveSettings();
  if (reader_.isOpen()) keepPlace();
  else if (library_.loaded()) library_.save();
  c_.clear();
  Picture drawn = Picture::kNone;
  BookRecord book;  // what our own lettering says
  if (reader_.isOpen()) {
    const int here = reader_.contentsHere();
    book.permille = reader_.permille();
    book.chapter = here >= 0 ? reader_.contentsTitle(here) : "";
  } else if (current_ >= 0) {
    book = library_.books[size_t(current_)];
  }
  if (!reader_.isOpen() && !path_.empty()) {
    library_.unload();
    current_ = -1;
    reader_.open(path_, style_);
  }
  if (reader_.isOpen()) {
    book.title = reader_.title();
    book.author = reader_.author();
    if (!lettered(reader_.id())) drawn = reader_.drawCover(c_);
  }
  if (drawn == Picture::kDrawn) return;
  c_.clear();
  if (book.title.empty()) book.title = "Asleep";
  ui::letteredPage(c_, book);
}

void App::tryBooks(const std::function<void(const std::string&)>& line, int only) {
  int good = 0, all = 0;
  for (int i = std::max(only, 0); i == std::max(only, 0) || (only < 0 && i < all); ++i) {
    openLibrary();  // each time, since this is what leaves memory in pieces
    library_.sort(Order::kTitle);
    all = library_.count();
    if (i >= all) break;
    const std::string path = library_.books[size_t(i)].path;
    library_.unload();
    const uint32_t start = host_.now();
    std::string problem = reader_.open(path, style_), pictures;
    const uint32_t opened = host_.now();
    uint32_t slowest = 0;
    if (problem.empty()) {
      const int spines = reader_.chapterCount();
      for (int k = 0; k < 4 && problem.empty(); ++k) {
        const uint32_t from = host_.now();
        reader_.goTo(Place{spines * k / 4, 0});
        while (!reader_.ready() && reader_.work()) {}
        slowest = std::max(slowest, host_.now() - from);
        for (int turns = 0; turns < 3 && reader_.ready(); ++turns) {
          c_.clear();
          if (reader_.drawText(c_)) {
            while (reader_.busy() && reader_.work()) {}
            static const char* const kHow[] = {" drawn", " stopped", " none", " no memory", " bad"};
            const uint32_t began = host_.now();
            pictures += kHow[int(reader_.drawPictures(c_, nullptr))];
            pictures += " in " + std::to_string(host_.now() - began);
          }
          reader_.turn(1);
          while (!reader_.ready() && reader_.work()) {}
        }
        problem = reader_.takeProblem();
      }
    }
    good += problem.empty();
    line("book " + std::to_string(i) + ": " + (problem.empty() ? "good" : problem) + " opened in " +
         std::to_string(opened - start) + " ms, slowest jump " + std::to_string(slowest) + " ms" +
         (pictures.empty() ? "" : ", pictures:" + pictures) + reader_.takeNote());
    reader_.close();
  }
  line(std::to_string(good) + " of " + std::to_string(all) + " good");
  openLibrary();
}

std::string App::about() const {
  static const char* const kNames[] = {"library", "library menu", "device", "book", "reading",
                                       "menu", "contents", "text", "picker", "this book"};
  std::string s = std::string("screen ") + kNames[int(s_)] + ", page " + std::to_string(page_ + 1) + " of " +
                  std::to_string(pages()) + ", chosen " + std::to_string(chosen_);
  s += std::string(", font ") + ui::familyName(style_.family);
  if (library_.loaded()) s += ", " + std::to_string(library_.count()) + " books, " + (current_ >= 0 ? "reading one" : "reading none");
  if (!message_.empty()) s += ", message";
  if (reader_.isOpen()) {
    s += ", chapter " + std::to_string(reader_.place().spine) + " at " + std::to_string(reader_.place().at) + ", " +
         std::to_string(reader_.permille()) + " of 1000" + (reader_.busy() ? ", laying out" : "") +
         (reader_.ready() ? "" : ", page not ready");
  }
  return s;
}
