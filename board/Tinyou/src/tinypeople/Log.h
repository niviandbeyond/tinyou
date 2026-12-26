#pragma once
#include <stddef.h>
#include <stdint.h>

// The newest messages, both ways, kept on the board. No Arduino code: the sketch saves data() and typed(), and gives them back to load().
class Log {
 public:
  static const int KEEP = 40, TEXTS = 12, TEXT = 160;
  // at = local seconds, 0 = not known; mine = sent from this desk; text = for the id "text": where its words are, from 1
  struct Entry { uint32_t at; char id[16]; uint8_t mine, text, spare[2]; };
  void add(const char* id, uint32_t at, bool mine, const char* text = nullptr);      // the 13th typed message pushes out the oldest typed one
  int count() const { return count_; }
  const Entry& newest(int i) const { return entry_[count_ - 1 - i]; }                 // 0 = the newest
  const char* words(const Entry& e) const { return e.text ? text_[e.text - 1] : ""; }
  const void* data() const { return entry_; }
  size_t size() const { return count_ * sizeof(Entry); }
  const void* typed() const { return text_; }
  static const size_t TYPED = TEXTS * (TEXT + 1);
  bool load(const void* data, size_t size, const void* typed = nullptr);              // false = damaged, and nothing changes; typed has TYPED bytes

 private:
  Entry entry_[KEEP] = {};                                                            // oldest first
  char text_[TEXTS][TEXT + 1] = {};
  int count_ = 0;
  void drop(int i);
};
