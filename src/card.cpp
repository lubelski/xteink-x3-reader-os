#include "card.h"

#ifndef ARDUINO
#include <dirent.h>
#include <sys/stat.h>
#endif

#include <vector>

namespace card {

const char* const kFolder = "/.xteink-x3-reader-os";

#ifdef ARDUINO

bool ready() { return SdMan.ready(); }
bool exists(const std::string& p) { return SdMan.exists(p.c_str()); }
bool remove(const std::string& p) { return SdMan.remove(p.c_str()); }
bool rename(const std::string& from, const std::string& to) {
  SdMan.remove(to.c_str());
  return SdMan.rename(from.c_str(), to.c_str());
}
static void makeFolder(const std::string& p) { SdMan.ensureDirectoryExists(p.c_str()); }

void list(const std::string& folder, const std::function<void(const std::string&, bool)>& each) {
  FsFile dir = SdMan.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return;
  FsFile f;
  char name[256];
  while (f.openNext(&dir, O_RDONLY)) {
    f.getName(name, sizeof name);
    const bool isFolder = f.isDirectory();
    f.close();
    each(name, isFolder);
  }
}

bool File::open(const std::string& p) {
  close();
  file_ = SdMan.open(p.c_str());
  return open_ = bool(file_);
}
bool File::create(const std::string& p) {
  close();
  file_ = SdMan.open(p.c_str(), O_RDWR | O_CREAT | O_TRUNC);
  return open_ = bool(file_);
}
int File::read(uint32_t at, void* dst, uint32_t len) {
  return open_ && file_.seekSet(at) ? file_.read(dst, len) : -1;
}
bool File::append(const void* data, uint32_t len) {
  return open_ && file_.seekEnd() && file_.write(data, len) == len;
}
uint32_t File::size() { return open_ ? uint32_t(file_.fileSize()) : 0; }
bool File::close() {
  if (!open_) return true;
  open_ = false;
  return file_.close();
}

#else

std::string root = ".";
static std::string full(const std::string& p) { return root + p; }

bool ready() { return exists("/"); }
bool exists(const std::string& p) {
  struct stat s;
  return stat(full(p).c_str(), &s) == 0;
}
bool remove(const std::string& p) { return ::remove(full(p).c_str()) == 0; }
bool rename(const std::string& from, const std::string& to) {
  return ::rename(full(from).c_str(), full(to).c_str()) == 0;
}
static void makeFolder(const std::string& p) { mkdir(full(p).c_str(), 0755); }

void list(const std::string& folder, const std::function<void(const std::string&, bool)>& each) {
  DIR* dir = opendir(full(folder).c_str());
  if (!dir) return;
  while (dirent* e = readdir(dir)) {
    const std::string name = e->d_name;
    if (name != "." && name != "..") each(name, e->d_type == DT_DIR);
  }
  closedir(dir);
}

bool File::open(const std::string& p) {
  close();
  file_ = fopen(full(p).c_str(), "rb");
  return open_ = file_ != nullptr;
}
bool File::create(const std::string& p) {
  close();
  file_ = fopen(full(p).c_str(), "w+b");
  return open_ = file_ != nullptr;
}
int File::read(uint32_t at, void* dst, uint32_t len) {
  return open_ && fseek(file_, long(at), SEEK_SET) == 0 ? int(fread(dst, 1, len, file_)) : -1;
}
bool File::append(const void* data, uint32_t len) {
  return open_ && fseek(file_, 0, SEEK_END) == 0 && fwrite(data, 1, len, file_) == len;
}
uint32_t File::size() {
  if (!open_) return 0;
  fseek(file_, 0, SEEK_END);
  return uint32_t(ftell(file_));
}
bool File::close() {
  if (!open_) return true;
  open_ = false;
  return fclose(file_) == 0;
}

#endif

void makeFolders() {
  for (const char* sub : {"", "/pages", "/covers", "/places"}) makeFolder(std::string(kFolder) + sub);
}

bool readText(const std::string& path, std::string& out) {
  File f;
  if (!f.open(path)) return false;
  out.resize(f.size());
  return f.read(0, out.data(), uint32_t(out.size())) == int(out.size());
}

bool writeText(const std::string& path, const std::string& text) {
  File f;
  if (!f.create(path + ".new")) return false;
  const bool wrote = f.append(text.data(), uint32_t(text.size()));
  return f.close() && wrote && rename(path + ".new", path);
}

bool Pages::remove(const char* n) {
  if (open_ == n) closeRead();
  return card::remove(path(n));
}

bool Pages::beginWrite(const char* n) {
  if (open_ == n) closeRead();
  name_ = path(n);
  return write_.create(name_ + ".new");
}

bool Pages::endWrite() { return write_.close() && card::rename(name_ + ".new", name_); }

void Pages::abandonWrite() {
  if (!write_.isOpen()) return;
  write_.close();
  card::remove(name_ + ".new");
}

bool Pages::openRead(const char* n) {
  if (read_.isOpen() && open_ == n) return true;
  closeRead();
  if (!read_.open(path(n))) return false;
  open_ = n;
  return true;
}

}  // namespace card
