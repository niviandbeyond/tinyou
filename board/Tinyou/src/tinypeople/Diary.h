#pragma once
#include <stddef.h>
#include <stdint.h>

// Reminders: a day, a time and a few words. The board and the phones share them, see Share below.
// No Arduino code: the sketch saves data() and share(), and gives them back to load() and loadShare().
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
  bool rang(int i) const { return rang_[i]; }              // it became due in this minute
  int waiting() const;                                     // the first one that waits, or -1
  void done(int i, int32_t today);                         // one that never comes again is taken off the list
  void later(int i, int64_t local, int minutes) { due_[i] = false; again_[i] = local / 60 + minutes; }

  const void* data() const { return entry_; }
  size_t size() const { return count_ * sizeof(Entry); }
  bool load(const void* data, size_t size);                // false = damaged, and nothing changes

  // ---- sharing ----
  // Each reminder has a name and a version: the time of its last change, in ms since 1970. The higher version wins everywhere.
  // As text:  v=1&d=20814&m=600&r=0&k=0&by=Name&t=Buy%20milk     d = day, m = minute, r = repeat, k = the day it was last finished
  //           v=1&x=1                                            taken off the list
  struct Tag { char id[9]; uint8_t send; uint16_t done; uint64_t v; };     // send: 2 = changed, 1 = waits for an answer, 0 = settled
  struct Leaving { Tag tag; Entry e; uint8_t gone; };                      // finished or removed here, and not told yet
  static const int LEAVE = 8, WORDS = 320, BY = 32;       // by = a name, and from a phone also ~ and its id
  struct Share { Tag tag[KEEP]; Leaving out[LEAVE]; };
  struct Row { char id[9]; bool old, live; uint64_t v; char words[WORDS]; };     // old = nobody needs it any more after a while; live = it happened just now
  // Names and versions for what changed. random gives any number. true = something changed, so save share().
  bool stamp(uint64_t now, uint32_t (*random)());
  // The next one to send, starting after place from; -1 = no more. Send it again now and then until heard() has seen the answer.
  int unsent(int from, const char* by, Row& out) const;    // by = who sits here
  enum Heard { Nothing, Changed, Finished };                               // Finished: somebody else did it just now
  Heard heard(const char* id, uint64_t v, const char* words, int32_t today, char by[BY], char text[TEXT + 1], bool live = false);      // live: then a phone's Finished counts even when it was not on this list
  void tellAll();                                                          // everything is new to the other side
  const Share& share() const { return share_; }
  bool loadShare(const void* data, size_t size);                           // after load()
  bool finished(int i, int32_t day) const { return day && share_.tag[i].done == day; }

 private:
  static bool valid(const Entry& e);
  void drop(int i);
  void leave(int i, bool gone);
  Share share_ = {};
  Entry entry_[KEEP] = {};
  int64_t again_[KEEP] = {};                               // the minute to come back, 0 = none
  bool due_[KEEP] = {}, rang_[KEEP] = {};
  int count_ = 0;
};
