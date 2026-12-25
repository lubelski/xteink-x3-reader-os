// Blocks of working memory for the book engine, given back when they go away.
//
// The X3 has about 180 KB left once the screen and the system have theirs, and laying out a
// chapter needs 108 KB of it. Small things left lying about would split that up, so one large
// workspace is set aside at the start, and the big, short jobs share it: laying out,
// decoding pictures, reading a book's index. What lasts goes on the heap.
#pragma once
#include <BookArena.h>
#include <stdlib.h>

class Memory {
 public:
  static constexpr size_t kWorkspace = 110 * 1024;
  static bool reserveWorkspace();
  static size_t workspaceLeft();

  Memory() = default;
  ~Memory() { give(); }
  Memory(const Memory&) = delete;
  Memory& operator=(const Memory&) = delete;
  bool take(size_t bytes);          // from the heap
  bool takeWorkspace(size_t bytes); // after whatever is in the workspace now
  void give();
  bool taken() const { return at_; }
  // Give back what the arena never used. False if the block moved, which leaves what is in
  // it unusable: a block made smaller stays where it is, so that is not expected.
  bool trim();
  freeink::book::Arena arena;

 private:
  uint8_t* at_ = nullptr;
  int slot_ = -1;  // in the workspace, or -1
};
