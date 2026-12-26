#pragma once
#include <stddef.h>
#include <stdint.h>

// Reminders written on the board: a day, a time and a few words. They stay on the board. No Arduino code: the sketch saves data() and gives it back to load().
class Diary {
 public:
  static const int KEEP = 20, TEXT = 58;
  enum Repeat : uint8_t { Once, Weekly, Yearly };
  // day = days since 1 January 1970; for Weekly and Yearly the first time. The words may start with an emoji.
  struct Entry { uint16_t day, minute; uint8_t repeat; char text[TEXT + 1]; };

  int count() const { return count_; }
  const Entry& entry(int i) const { return entry_[i]; }
  static bool on(const Entry& e, int32_t day);
  static int next(const Entry& e, int32_t today);          // days until then, 0 = today, -1 = never again
  // Puts e in place i, or adds it when i is -1. Old ones make room. false = full, or not valid.
  bool set(int i, const Entry& e, int32_t today);
  void remove(int i);

  // Call once in every minute. What is due waits until done() or later().
  void minute(int64_t local);
  int waiting() const;                                     // the first one that waits, or -1
  void done(int i, int32_t today);                         // one that never comes again is taken off the list
  void later(int i, int64_t local, int minutes) { due_[i] = false; again_[i] = local / 60 + minutes; }

  const void* data() const { return entry_; }
  size_t size() const { return count_ * sizeof(Entry); }
  bool load(const void* data, size_t size);                // false = damaged, and nothing changes

 private:
  static bool valid(const Entry& e);
  Entry entry_[KEEP] = {};
  int64_t again_[KEEP] = {};                               // the minute to come back, 0 = none
  bool due_[KEEP] = {};
  int count_ = 0;
};
