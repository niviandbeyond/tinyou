#include "Diary.h"
#include <string.h>
#include <time.h>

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
    for (int k = 0; k < count_ && count_ == KEEP; k++) if (next(entry_[k], today) < 0 && !due_[k]) remove(k);
    if (count_ == KEEP) return false;
    i = count_++;
  }
  entry_[i] = e;
  due_[i] = false;
  again_[i] = 0;
  return true;
}

void Diary::remove(int i) {
  if (i < 0 || i >= count_) return;
  int rest = --count_ - i;
  memmove(entry_ + i, entry_ + i + 1, rest * sizeof *entry_);
  memmove(again_ + i, again_ + i + 1, rest * sizeof *again_);
  memmove(due_ + i, due_ + i + 1, rest * sizeof *due_);
}

void Diary::minute(int64_t local) {
  int64_t m = local / 60;
  for (int i = 0; i < count_; i++) {
    if ((again_[i] && again_[i] <= m) || (entry_[i].minute == m % 1440 && on(entry_[i], m / 1440))) { due_[i] = true; again_[i] = 0; }
  }
}

int Diary::waiting() const {
  for (int i = 0; i < count_; i++) if (due_[i]) return i;
  return -1;
}

void Diary::done(int i, int32_t today) {
  if (i < 0 || i >= count_) return;
  due_[i] = false;
  if (entry_[i].repeat == Once && entry_[i].day <= today) remove(i);
}

bool Diary::load(const void* data, size_t size) {
  if (size % sizeof(Entry) || size > sizeof entry_) return false;
  const Entry* e = (const Entry*)data;
  for (size_t i = 0; i < size / sizeof(Entry); i++) if (!valid(e[i])) return false;
  if (size) memcpy(entry_, data, size);
  count_ = size / sizeof(Entry);
  memset(due_, 0, sizeof due_);
  memset(again_, 0, sizeof again_);
  return true;
}
