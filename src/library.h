// The books on the card: what is known about each, kept in one file.
#pragma once
#include <deque>
#include <string>
#include <vector>

#include "pictures.h"

struct BookRecord {
  std::string path, id, title, author, chapter;
  uint32_t size = 0;
  uint32_t lastRead = 0;  // higher is later, 0 is never
  int permille = -1;      // how far in, -1 before it is opened
  enum State : uint8_t { kNew, kKnown, kFailed } state = kNew;
  bool hasCover = false;
};

constexpr int kMostBooks = 160;  // what there is memory for

enum class Order : uint8_t { kRecent, kTitle, kAuthor, kCount };

class Library {
 public:
  void load();    // read the file, then look at what is on the card now
  void unload();  // the memory is needed for reading
  bool loaded() const { return loaded_; }
  bool save();
  void sort(Order order);
  int count() const { return int(books.size()); }
  int find(const std::string& path) const;
  // Reads one book's title, author and cover. False if a button stopped it.
  bool learn(BookRecord& book, const Stop& stop);
  void remove(int index);  // the book itself, and all that was kept about it
  std::deque<BookRecord> books;  // in small blocks: a long list would not fit in one

 private:
  void remember(const std::string& line);
  void look(const std::string& folder, int depth);
  bool loaded_ = false;
};

std::string bookId(const std::string& path, uint32_t size);
