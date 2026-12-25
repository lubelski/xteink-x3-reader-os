#include "memory.h"

namespace {
constexpr int kSlots = 6;
uint8_t* workspace = nullptr;
size_t slotEnd[kSlots] = {};  // 0 when free
size_t top() {
  size_t end = 0;
  for (const size_t e : slotEnd) end = e > end ? e : end;
  return end;
}
}  // namespace

bool Memory::reserveWorkspace() {
  if (!workspace) workspace = static_cast<uint8_t*>(malloc(kWorkspace));
  return workspace;
}

size_t Memory::workspaceLeft() { return workspace ? kWorkspace - top() : 0; }

bool Memory::take(size_t bytes) {
  give();
  at_ = static_cast<uint8_t*>(malloc(bytes));
  if (at_) arena.init(at_, bytes);
  return at_;
}

bool Memory::takeWorkspace(size_t bytes) {
  give();
  if (!reserveWorkspace()) return false;
  bytes = (bytes + 15) & ~size_t(15);
  const size_t from = top();
  if (!bytes || from + bytes > kWorkspace) return false;
  for (int i = 0; i < kSlots; ++i) {
    if (slotEnd[i]) continue;
    slot_ = i;
    slotEnd[i] = from + bytes;
    at_ = workspace + from;
    arena.init(at_, bytes);
    return true;
  }
  return false;
}

void Memory::give() {
  if (slot_ >= 0) slotEnd[slot_] = 0;
  else free(at_);
  slot_ = -1;
  at_ = nullptr;
  arena.init(nullptr, 0);
}

bool Memory::trim() {
  const size_t used = (arena.highWater() + 31) & ~size_t(15);
  if (slot_ >= 0) {
    const size_t end = size_t(at_ - workspace) + used;
    if (end < slotEnd[slot_] && slotEnd[slot_] == top()) slotEnd[slot_] = end;
    return true;
  }
#ifdef ARDUINO
  void* was = at_;
  void* now = realloc(at_, used);
  if (!now) return true;
  at_ = static_cast<uint8_t*>(now);
  return now == was;
#else
  return true;  // a computer may move it, and has no need
#endif
}
