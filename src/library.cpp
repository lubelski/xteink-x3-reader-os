#include "library.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>

#include "card.h"
#include "memory.h"

using namespace freeink::book;

namespace {

// Goes up when the way covers are drawn changes.
// Always even. It is kept with 1 added when there is a cover.
constexpr int kCoverMade = 4;

std::string file() { return std::string(card::kFolder) + "/library.txt"; }

// Text from a book, on one line and no longer than it needs to be.
std::string tidy(const char* s, size_t most) {
  std::string out;
  for (; s && *s; ++s) {
    const bool space = uint8_t(*s) <= ' ';
    if (space && (out.empty() || out.back() == ' ')) continue;
    out += space ? ' ' : *s;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (out.size() > most) {
    while (most && (uint8_t(out[most]) & 0xC0) == 0x80) --most;
    out.resize(most);
  }
  return out;
}

std::string nameOf(const std::string& path) {
  const size_t from = path.rfind('/') + 1;
  return path.substr(from, path.size() - from - 5);
}

const char* sortName(const std::string& s) {
  const char* at = s.c_str();
  if (strncasecmp(at, "the ", 4) == 0) return at + 4;
  if (strncasecmp(at, "a ", 2) == 0) return at + 2;
  if (strncasecmp(at, "an ", 3) == 0) return at + 3;
  return at;
}

bool isBook(const std::string& name) {
  return name.size() > 5 && strcasecmp(name.c_str() + name.size() - 5, ".epub") == 0;
}

}  // namespace

std::string bookId(const std::string& path, uint32_t size) {
  uint32_t h = 2166136261u;
  for (const char ch : path) h = (h ^ uint8_t(ch)) * 16777619u;
  for (int i = 0; i < 4; ++i) h = (h ^ (size >> (8 * i) & 0xFF)) * 16777619u;
  char out[9];
  snprintf(out, sizeof out, "%08x", unsigned(h));
  return out;
}

void Library::load() {
  books.clear();
  look("", 3);
  std::sort(books.begin(), books.end(), [](const BookRecord& a, const BookRecord& b) { return a.path < b.path; });
  // One book to a line, its parts between tabs. Only a line at a time is in memory.
  card::File f;
  if (f.open(file())) {
    std::string line;
    char piece[512];
    uint32_t at = 0;
    for (int got; (got = f.read(at, piece, sizeof piece)) > 0; at += uint32_t(got)) {
      for (int i = 0; i < got; ++i) {
        if (piece[i] != '\n') line += piece[i];
        else remember(line), line.clear();
      }
    }
  }
  loaded_ = true;
}

void Library::remember(const std::string& line) {
  size_t from[10] = {0};
  int n = 1;
  for (size_t i = 0; i < line.size() && n < 9; ++i)
    if (line[i] == '\t') from[n++] = i + 1;
  if (n < 9) return;
  from[9] = line.size() + 1;
  const auto part = [&](int i) { return line.substr(from[i], from[i + 1] - from[i] - 1); };
  const std::string path = part(0);
  const auto b = std::lower_bound(books.begin(), books.end(), path,
                                  [](const BookRecord& a, const std::string& p) { return a.path < p; });
  if (b == books.end() || b->path != path) return;  // it is no longer on the card
  b->size = uint32_t(strtoul(part(1).c_str(), nullptr, 10));
  b->id = bookId(path, b->size);
  b->state = BookRecord::State(std::clamp(atoi(part(2).c_str()), 0, 2));
  b->hasCover = atoi(part(3).c_str()) % 2;
  // An older cover shows until it is drawn again.
  if (b->state == BookRecord::kKnown && atoi(part(3).c_str()) < kCoverMade) b->state = BookRecord::kNew;
  b->lastRead = uint32_t(strtoul(part(4).c_str(), nullptr, 10));
  b->permille = atoi(part(5).c_str());
  b->title = part(6);
  b->author = part(7);
  b->chapter = part(8);
}

void Library::look(const std::string& folder, int depth) {
  std::vector<std::string> folders;
  card::list(folder.empty() ? "/" : folder, [&](const std::string& name, bool isFolder) {
    if (name[0] == '.') return;
    if (isFolder) {
      if (depth > 0 && name != "System Volume Information") folders.push_back(folder + "/" + name);
    } else if (isBook(name) && count() < kMostBooks) {
      BookRecord b;
      b.path = folder + "/" + name;
      b.title = nameOf(b.path);
      books.push_back(std::move(b));
    }
  });
  for (const std::string& f : folders) look(f, depth - 1);
}

void Library::unload() {
  std::deque<BookRecord>().swap(books);
  loaded_ = false;
}

bool Library::save() {
  card::File f;
  if (!f.create(file() + ".new")) return false;
  bool ok = true;
  for (const BookRecord& b : books) {
    if (b.state == BookRecord::kNew && !b.lastRead && !b.hasCover) continue;
    char numbers[64];
    const int cover = (b.state == BookRecord::kNew ? 0 : kCoverMade) + (b.hasCover ? 1 : 0);
    snprintf(numbers, sizeof numbers, "\t%u\t%d\t%d\t%u\t%d\t", unsigned(b.size), int(b.state), cover,
             unsigned(b.lastRead), b.permille);
    const std::string line = b.path + numbers + b.title + "\t" + b.author + "\t" + b.chapter + "\n";
    ok = ok && f.append(line.data(), uint32_t(line.size()));
  }
  return f.close() && ok && card::rename(file() + ".new", file());
}

void Library::sort(Order order) {
  std::stable_sort(books.begin(), books.end(), [order](const BookRecord& a, const BookRecord& b) {
    if (order == Order::kRecent && a.lastRead != b.lastRead) return a.lastRead > b.lastRead;
    if (order == Order::kAuthor) {
      if (a.author.empty() != b.author.empty()) return b.author.empty();
      if (const int c = strcasecmp(a.author.c_str(), b.author.c_str())) return c < 0;
    }
    return strcasecmp(sortName(a.title), sortName(b.title)) < 0;
  });
}

int Library::find(const std::string& path) const {
  for (size_t i = 0; i < books.size(); ++i)
    if (books[i].path == path) return int(i);
  return -1;
}

bool Library::learn(BookRecord& b, const Stop& stop) {
  card::Book source;
  if (!source.open(b.path)) {
    b.state = BookRecord::kFailed;
    return true;
  }
  b.size = uint32_t(source.size());
  b.id = bookId(b.path, b.size);
  Memory index;
  auto book = std::make_unique<Book>();
  BookStatus status = BookStatus::OutOfMemory;
  for (const int kb : {44, 60}) {
    Memory scratch;
    // A book with a long index needs some of the heap as well.
    if (!(kb == 44 ? index.takeWorkspace(size_t(kb) * 1024) : index.take(size_t(kb) * 1024)) ||
        !scratch.takeWorkspace(64 * 1024)) {
      break;
    }
    status = book->open(source, index.arena, scratch.arena);
    if (status != BookStatus::OutOfMemory) break;
  }
  b.state = status == BookStatus::Ok ? BookRecord::kKnown : BookRecord::kFailed;
  if (status != BookStatus::Ok) return true;
  const std::string title = tidy(book->metadata().title, 90), author = tidy(book->metadata().author, 60);
  if (!title.empty()) b.title = title;
  b.author = author;
  if (!index.trim()) return b.state = BookRecord::kFailed, true;
  const Picture made = saveCovers(source, *book, b.id, stop);
  if (made == Picture::kStopped) return b.state = BookRecord::kNew, false;
  b.hasCover = made == Picture::kDrawn;
  return true;
}

void Library::remove(int index) {
  const BookRecord& b = books[size_t(index)];
  card::remove(b.path);
  if (!b.id.empty()) {
    removeCovers(b.id);
    card::remove(std::string(card::kFolder) + "/places/" + b.id);
    std::vector<std::string> pages;
    const std::string folder = std::string(card::kFolder) + "/pages";
    card::list(folder, [&](const std::string& name, bool) {
      if (name.compare(0, b.id.size(), b.id) == 0) pages.push_back(folder + "/" + name);
    });
    for (const std::string& p : pages) card::remove(p);
  }
  books.erase(books.begin() + index);
  save();
}
