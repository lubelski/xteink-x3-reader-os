// The whole reader: which screen is showing, and what each button does there. It knows
// nothing of the device, so it runs on a computer too (test/run_app.cpp).
#pragma once
#include <string>
#include <vector>

#include "canvas.h"
#include "library.h"
#include "reader.h"
#include "ui.h"

// The front buttons from the left, then the sides, then the top.
enum class Button { kFirst, kSecond, kUp, kDown, kLeftSide, kRightSide, kPower };

// How the screen has to change. A clean change flashes, and clears the marks fast ones leave.
enum class Refresh { kNone, kFast, kClean };

class App {
 public:
  struct Host {
    std::function<int()> battery;        // in percent, -1 if not known
    std::function<uint32_t()> now;       // milliseconds
    std::function<bool()> pressWaiting;  // a button was pressed and is not handled yet
  };
  App(Canvas canvas, Host host) : c_(canvas), host_(std::move(host)) {}

  // After a crash, not resuming keeps a book that caused it from doing so again.
  void start(bool resume = true);
  void press(Button b);
  // Which button does a job on this screen, the jobs being named for where they used to be:
  // kSecond is go, and kUp and kDown move the selection.
  Button buttonFor(Button job) const;
  bool work();       // a little of what is left to do. False when there is nothing.
  Refresh draw();    // brings the frame up to date
  void sleep();      // saves, and draws what stays on the screen
  void saveScreen(); // as a PNG on the card, and says where
  int sleepMinutes() const { return kSleepMinutes[sleepAfter_]; }
  std::string about() const;  // one line, for the log
  // Opens every book, lays out some of it and draws its pictures, and tells `line` how each
  // went. No title is told, and no place or order changes.
  void tryBooks(const std::function<void(const std::string&)>& line, int only = -1);

 private:
  enum class Screen { kLibrary, kLibraryMenu, kDevice, kBook, kReading, kMenu, kContents, kText, kPicker, kThisBook };
  static constexpr int kSleepMinutes[] = {5, 10, 30, 60};

  void show(Screen s, int page = 0, int chosen = -1);
  bool overBook() const { return s_ >= Screen::kReading; }
  bool isList() const { return s_ != Screen::kReading && s_ != Screen::kPicker; }
  int count() const;
  int perPage() const {
    return s_ != Screen::kLibrary ? ui::kRowsPerPage : covers_ ? ui::kCoversPerPage : ui::kBooksPerPage;
  }
  int pages() const { return std::max(1, (count() + perPage() - 1) / perPage()); }
  ui::Row row(int index) const;
  std::string heading() const;
  const char* label() const;
  const char* firstMark() const;
  const char* secondMark() const;
  int atHand() const;  // the book the Library's two buttons are about, or -1
  void move(int by);
  int moved(int by) const;
  bool barShows() const { return s_ != Screen::kReading; }
  void turnPage(int by);
  void onlyRingMoves(int was);
  void first();
  void second();

  void ring(int at, bool draw);
  void backToLibrary();
  void openLibrary();
  void sortLibrary();
  void openBook(std::string path);
  void keepPlace();   // on the card
  BookRecord readPlace(const std::string& id) const;
  void loadSettings();
  void saveSettings();
  bool learnBooks();
  void say(const std::string& s);
  void drawScreen();

  Canvas c_;
  Host host_;
  Library library_;
  Reader reader_;
  std::vector<int> shelf_;  // the books in order, without the one being read
  int current_ = -1;        // that one

  Screen s_ = Screen::kLibrary;
  // What is selected: a place in the list, nothing, or above the Library, the cog or the
  // book being read.
  static constexpr int kNothing = -1, kCog = -2, kNow = -3;
  int page_ = 0, chosen_ = kNothing;
  int libraryPage_ = 0;       // to go back to
  int book_ = -1;             // the one About is open for
  bool sure_ = false;         // Delete was pressed once
  std::string message_;
  bool waiting_ = false;      // the message says to wait, and goes by itself

  // Settings, on the card.
  PageStyle style_;
  uint8_t familyBefore_ = 0;
  Order order_ = Order::kRecent;
  bool covers_ = true;
  int sleepAfter_ = 1;
  bool goLast_ = false;       // back, up, down, go, in place of back, go, up, down
  std::string path_;          // the last book opened
  bool wasReading_ = false;

  bool changed_ = true, picturesDue_ = false, picturesAdded_ = false;
  bool behindKept_ = false;   // what is over the drawer is still in the frame
  bool marks_ = false;        // pictures were showing, which leave marks
  int ringAt_ = kNothing;     // what has the ring, when that is all that moves
  bool onlyRing_ = false;
  int fast_ = 0;              // fast changes since a clean one
  bool placeMoved_ = false;
  uint32_t movedAt_ = 0, wantedAt_ = 0;
};
