#include "Diary.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "Message.h"

static struct tm split(int32_t day) { time_t t = (time_t)day * 86400; struct tm d; gmtime_r(&t, &d); return d; }

bool Diary::on(const Entry& e, int32_t day) {
  if (day < e.day) return false;
  if (e.repeat == Weekly) return (day - e.day) % 7 == 0;
  if (e.repeat == Once || day == e.day) return day == e.day;
  struct tm a = split(e.day), b = split(day);
  if (a.tm_mon == 1 && a.tm_mday == 29 && b.tm_year % 4) a.tm_mday = 28;      // 29 February is kept on the 28th in other years
  return a.tm_mon == b.tm_mon && a.tm_mday == b.tm_mday;
}

int Diary::next(const Entry& e, int32_t today) {
  if (today <= e.day) return e.day - today;
  if (e.repeat == Weekly) return (7 - (today - e.day) % 7) % 7;
  if (e.repeat == Yearly) for (int i = 0; i < 367; i++) if (on(e, today + i)) return i;
  return -1;
}

bool Diary::valid(const Entry& e) { return e.minute < 1440 && e.repeat <= Yearly && e.text[0] && !e.text[TEXT]; }

bool Diary::set(int i, const Entry& e, int32_t today) {
  if (!valid(e) || i >= count_) return false;
  if (i < 0) {
    for (int k = 0; k < count_ && count_ == KEEP; k++) if (next(entry_[k], today) < 0 && !due_[k]) drop(k);
    if (count_ == KEEP) return false;
    i = count_++;
    share_.tag[i] = {};
  }
  entry_[i] = e;
  due_[i] = false;
  again_[i] = 0;
  share_.tag[i].send = 2;
  share_.tag[i].done = 0;
  return true;
}

void Diary::remove(int i) {
  if (i < 0 || i >= count_) return;
  leave(i, true);
  drop(i);
}

// What nobody else has heard of needs no goodbye.
void Diary::leave(int i, bool gone) {
  if (!share_.tag[i].id[0]) return;
  int k = 0;
  while (k < LEAVE - 1 && share_.out[k].tag.id[0]) k++;
  if (share_.out[k].tag.id[0]) { memmove(share_.out, share_.out + 1, (LEAVE - 1) * sizeof(Leaving)); k = LEAVE - 1; }
  share_.out[k] = { share_.tag[i], entry_[i], gone };
  share_.out[k].tag.send = 2;
}

void Diary::drop(int i) {
  int rest = --count_ - i;
  memmove(entry_ + i, entry_ + i + 1, rest * sizeof *entry_);
  memmove(again_ + i, again_ + i + 1, rest * sizeof *again_);
  memmove(due_ + i, due_ + i + 1, rest * sizeof *due_);
  memmove(share_.tag + i, share_.tag + i + 1, rest * sizeof *share_.tag);
}

void Diary::minute(int64_t local) {
  int64_t m = local / 60;
  for (int i = 0; i < count_; i++) {
    rang_[i] = false;
    if ((again_[i] && again_[i] <= m) || (entry_[i].minute == m % 1440 && on(entry_[i], m / 1440) && share_.tag[i].done != m / 1440)) { rang_[i] = !again_[i]; due_[i] = true; again_[i] = 0; }
  }
}

int Diary::waiting() const {
  for (int i = 0; i < count_; i++) if (due_[i]) return i;
  return -1;
}

void Diary::done(int i, int32_t today) {
  if (i < 0 || i >= count_) return;
  due_[i] = false;
  again_[i] = 0;
  share_.tag[i].done = today;
  share_.tag[i].send = 2;
  if (entry_[i].repeat == Once) { leave(i, false); drop(i); }
}

bool Diary::load(const void* data, size_t size) {
  if (size % sizeof(Entry) || size > sizeof entry_) return false;
  const Entry* e = (const Entry*)data;
  for (size_t i = 0; i < size / sizeof(Entry); i++) if (!valid(e[i])) return false;
  if (size) memcpy(entry_, data, size);
  count_ = size / sizeof(Entry);
  memset(due_, 0, sizeof due_);
  memset(again_, 0, sizeof again_);
  share_ = {};
  tellAll();
  return true;
}

void Diary::tellAll() { for (int i = 0; i < count_; i++) share_.tag[i].send = 2; }

bool Diary::loadShare(const void* data, size_t size) {
  if (size != sizeof share_) return false;
  const Share* s = (const Share*)data;
  for (auto& t : s->tag) if (t.id[8] || t.send > 2) return false;
  for (auto& o : s->out) if (o.tag.id[8] || (o.tag.id[0] && !valid(o.e))) return false;
  memcpy(&share_, data, size);
  return true;
}

bool Diary::stamp(uint64_t now, uint32_t (*random)()) {
  bool any = false;
  auto one = [&](Tag& t) {
    if (t.send != 2) return;
    if (!t.id[0]) for (int k = 0; k < 8; k++) t.id[k] = "abcdefghijklmnopqrstuvwxyz234567"[random() & 31];
    t.v = now > t.v ? now : t.v + 1;
    t.send = 1;
    any = true;
  };
  for (int i = 0; i < count_; i++) one(share_.tag[i]);
  for (auto& o : share_.out) if (o.tag.id[0]) one(o.tag);
  return any;
}

int Diary::unsent(int from, const char* by, Row& out) const {
  for (int i = from + 1; i < count_ + LEAVE; i++) {
    const Leaving* o = i < count_ ? nullptr : &share_.out[i - count_];
    const Tag& t = o ? o->tag : share_.tag[i];
    if (t.send != 1 || !t.id[0]) continue;
    const Entry& e = o ? o->e : entry_[i];
    out = {};
    strcpy(out.id, t.id);
    out.v = t.v;
    out.old = o;
    if (o && o->gone) { strcpy(out.words, "v=1&x=1"); return i; }
    int n = snprintf(out.words, sizeof out.words, "v=1&d=%d&m=%d&r=%d&k=%d&by=%.20s&t=", e.day, e.minute, e.repeat, t.done, by);
    if (writeWords(e.text, out.words + n, sizeof out.words - n)) return i;
  }
  return -1;
}

Diary::Heard Diary::heard(const char* id, uint64_t v, const char* words, int32_t today, char by[BY], char text[TEXT + 1], bool live) {
  by[0] = text[0] = 0;
  if (strlen(id) != 8) return Nothing;
  for (auto& o : share_.out) if (!strcmp(o.tag.id, id)) {
    bool told = v == o.tag.v && o.tag.send == 1;                           // 2: ours is newer still, only without its version yet
    if (v <= o.tag.v && !told) return Nothing;
    o = {};
    if (told) return Changed;                                              // else somebody changed it later
  }
  int i = 0;
  while (i < count_ && strcmp(share_.tag[i].id, id)) i++;
  bool have = i < count_;
  if (have && v <= share_.tag[i].v) {
    if (v == share_.tag[i].v && share_.tag[i].send == 1) { share_.tag[i].send = 0; return Changed; }
    return Nothing;
  }
  if (!strcmp(words, "v=1&x=1")) { if (have) drop(i); return have ? Changed : Nothing; }
  Entry e = {};
  char t[161];
  if (!readField(words, "t", t, sizeof t) || strlen(t) > TEXT || !readField(words, "by", by, BY)) return Nothing;
  strcpy(e.text, t);
  char num[8];
  auto number = [&](const char* name, int most) { return readField(words, name, num, sizeof num) && atoi(num) >= 0 && atoi(num) <= most ? atoi(num) : -1; };
  int d = number("d", 65535), m = number("m", 1439), r = number("r", Yearly), k = number("k", 65535);
  if (d < 0 || m < 0 || r < 0 || k < 0) return Nothing;
  e.day = d;
  e.minute = m;
  e.repeat = r;
  if (!valid(e)) return Nothing;
  bool did = have ? k && k != share_.tag[i].done : live && k == today && strchr(by, '~');
  strcpy(text, e.text);
  if (r == Once && (k || d < today)) { if (have) drop(i); return did ? Finished : have ? Changed : Nothing; }
  if (!have) {
    if (count_ == KEEP) {                                                  // the nearest ones stay; the others are still in the database
      int far = 0;
      auto away = [&](const Entry& x) { int n = next(x, today); return n < 0 ? 1 << 30 : n * 1440 + x.minute; };
      for (int j = 1; j < count_; j++) if (away(entry_[j]) > away(entry_[far])) far = j;
      if (away(e) >= away(entry_[far]) || share_.tag[far].send) return Nothing;
      drop(far);
    }
    i = count_++;
    due_[i] = false;
    again_[i] = 0;
    share_.tag[i] = {};
    strcpy(share_.tag[i].id, id);
  }
  bool moved = e.day != entry_[i].day || e.minute != entry_[i].minute || e.repeat != entry_[i].repeat;
  entry_[i] = e;
  if (moved || k) due_[i] = false, again_[i] = 0;
  share_.tag[i].v = v;
  share_.tag[i].done = k;
  share_.tag[i].send = 0;
  return did ? Finished : Changed;
}
