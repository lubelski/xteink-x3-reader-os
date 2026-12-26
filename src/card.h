// The memory card. On a computer the card is a folder, so the whole app runs there too.
#pragma once
#include <BookStorage.h>
#include <stdint.h>

#ifdef ARDUINO
#include <SDCardManager.h>
#else
#include <stdio.h>
#endif

#include <functional>
#include <string>

namespace card {

extern const char* const kFolder;  // ours: "/.xteink-x3-reader-os"
#ifndef ARDUINO
extern std::string root;  // the folder that stands in for the card
#endif

bool ready();
bool exists(const std::string& path);
bool remove(const std::string& path);
bool rename(const std::string& from, const std::string& to);  // replaces `to`
void makeFolder(const std::string& path);  // one level, if it is not there
void makeFolders();  // ours
// Every file and folder in one folder, hidden ones included.
void list(const std::string& folder, const std::function<void(const std::string& name, bool isFolder)>& each);

class File {
 public:
  File() = default;
  ~File() { close(); }
  File(const File&) = delete;
  File& operator=(const File&) = delete;
  bool open(const std::string& path);
  bool create(const std::string& path);  // empty, to read and write
  int read(uint32_t at, void* dst, uint32_t len);
  bool append(const void* data, uint32_t len);
  uint32_t size();
  bool close();
  bool isOpen() const { return open_; }

 private:
#ifdef ARDUINO
  FsFile file_;
#else
  FILE* file_ = nullptr;
#endif
  bool open_ = false;
};

// A small file, whole. Writing goes through a second file, so a power cut keeps the old one.
bool readText(const std::string& path, std::string& out);
bool writeText(const std::string& path, const std::string& text);

// A book, as the book engine reads it.
class Book : public freeink::book::BookSource {
 public:
  bool open(const std::string& path) { return file_.open(path); }
  void close() { file_.close(); }
  int32_t readAt(uint64_t at, void* dst, uint32_t len) override { return file_.read(uint32_t(at), dst, len); }
  uint64_t size() const override { return const_cast<File&>(file_).size(); }

 private:
  File file_;
};

// Laid-out pages, as the book engine saves them.
class Pages : public freeink::book::CacheStorage {
 public:
  bool exists(const char* n) override { return card::exists(path(n)); }
  bool remove(const char* n) override;
  int64_t fileSize(const char* n) override { return openRead(n) ? int64_t(read_.size()) : -1; }
  int32_t readAt(const char* n, uint32_t at, void* dst, uint32_t len) override {
    return openRead(n) ? read_.read(at, dst, len) : -1;
  }
  bool beginWrite(const char* n) override;
  bool write(const void* data, uint32_t len) override { return write_.append(data, len); }
  bool endWrite() override;
  int32_t readBackAt(uint32_t at, void* dst, uint32_t len) override { return write_.read(at, dst, len); }
  void abandonWrite();
  void closeRead() { read_.close(), open_.clear(); }

 private:
  static std::string path(const char* n) { return std::string(kFolder) + "/pages/" + n; }
  bool openRead(const char* n);
  File read_, write_;
  std::string name_, open_;
};

}  // namespace card
