#include "Log.h"
#include <string.h>

void Log::drop(int i) { memmove(entry_ + i, entry_ + i + 1, (--count_ - i) * sizeof(Entry)); }

void Log::add(const char* id, uint32_t at, bool mine, const char* text) {
  int slot = 0;
  if (text && *text) {
    bool used[TEXTS + 1] = {};
    for (int i = 0; i < count_; i++) used[entry_[i].text] = true;
    for (int i = 1; i <= TEXTS && !slot; i++) if (!used[i]) slot = i;
    if (!slot) { int i = 0; while (!entry_[i].text) i++; slot = entry_[i].text; drop(i); }
    strncpy(text_[slot - 1], text, TEXT);
    text_[slot - 1][TEXT] = 0;
  }
  if (count_ == KEEP) drop(0);
  Entry& e = entry_[count_++];
  e = {};
  strncpy(e.id, id, sizeof e.id - 1);
  e.at = at;
  e.mine = mine;
  e.text = slot;
}

bool Log::load(const void* data, size_t size, const void* typed) {
  if (size % sizeof(Entry) || size > sizeof entry_) return false;
  const Entry* e = (const Entry*)data;
  bool used[TEXTS + 1] = {};
  for (size_t i = 0; i < size / sizeof(Entry); i++) {
    if (!e[i].id[0] || e[i].id[sizeof e[i].id - 1] || e[i].mine > 1 || e[i].text > TEXTS || (e[i].text && (used[e[i].text] || !typed))) return false;
    used[e[i].text] = true;
  }
  for (int i = 0; typed && i < TEXTS; i++) if (((const char*)typed)[i * (TEXT + 1) + TEXT]) return false;
  if (size) memcpy(entry_, data, size);
  if (typed) memcpy(text_, typed, sizeof text_);
  count_ = size / sizeof(Entry);
  return true;
}
