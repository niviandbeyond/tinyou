#include "Plan.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static bool digits(const char* s, int n, int& v) {
  v = 0;
  for (int i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
    v = v * 10 + s[i] - '0';
  }
  return true;
}

static bool clock(const char* s, uint16_t& minute) {
  int v;
  if (!digits(s, 4, v) || v / 100 > 23 || v % 100 > 59) return false;
  minute = v / 100 * 60 + v % 100;
  return true;
}

static bool span(const char* s, size_t n, uint16_t& from, uint16_t& to) { return n == 9 && s[4] == '-' && clock(s, from) && clock(s + 5, to); }

static bool word(const char* s, size_t n, char* out) {              // the name of an action
  if (n < 1 || n > 15) return false;
  for (size_t i = 0; i < n; i++) if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '-')) return false;
  memcpy(out, s, n);
  out[n] = 0;
  return true;
}

static bool name(const char* s, size_t n, char* out) {
  if (n > Plan::NAME) return false;
  for (size_t i = 0; i < n; i++) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._%", c))) return false;
  }
  memcpy(out, s, n);
  out[n] = 0;
  return true;
}

static const uint8_t LAST[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static int32_t dayNumber(int year, int month, int day) {            // days since 1 January 1970
  int m = month < 3 ? month + 9 : month - 3, y = month < 3 ? year - 1 : year;
  return 365 * y + y / 4 - y / 100 + y / 400 + (153 * m + 2) / 5 + day - 1 - 719468;
}

static int weekday(int32_t day) { return (day + 4) % 7; }           // 0 = Sunday

static bool leapYear(int y) { return y % 4 == 0 && (y % 100 || y % 400 == 0); }

static int32_t easter(int y) {                                      // Easter Sunday, by the method of Meeus, Jones and Butcher
  int a = y % 19, b = y / 100, c = y % 100, h = (19 * a + b - b / 4 - (b - (b + 8) / 25 + 1) / 3 + 15) % 30, l = (32 + 2 * (b % 4) + 2 * (c / 4) - h - c % 4) % 7, m = (a + 11 * h + 22 * l) / 451;
  return dayNumber(y, (h + l - 7 * m + 114) / 31, (h + l - 7 * m + 114) % 31 + 1);
}

static bool within(int m, int from, int to) { return from < to ? m >= from && m < to : from > to && (m >= from || m < to); }

bool Plan::read(const char* text) {
  if (!text || !*text || strlen(text) >= TEXT) return false;
  Plan p(festivals_, festivalCount_);
  while (*text) {
    size_t n = strcspn(text, "&");
    const char* eq = (const char*)memchr(text, '=', n);
    if (!eq) return false;
    size_t key = eq - text, len = n - key - 1;
    const char* v = eq + 1;
    if (key == 4 && !memcmp(text, "work", 4)) {
      if (!span(v, len, p.workFrom_, p.workTo_)) return false;
    } else if (key == 5 && !memcmp(text, "night", 5)) {
      if (!span(v, len, p.nightFrom_, p.nightTo_)) return false;
    } else if (key == 4 && !memcmp(text, "days", 4)) {
      for (size_t i = 0; i < len; i++) { if (v[i] < '0' || v[i] > '6') return false; p.workDays_ |= 1 << (v[i] - '0'); }
    } else if (key == 4 && !memcmp(text, "wish", 4)) {
      if (len != 1 || (*v != '0' && *v != '1')) return false;
      p.wishes_ = *v == '1';
    } else if (key == 3 && !memcmp(text, "off", 3)) {
      if (len != 1 || (*v != '0' && *v != '1')) return false;
      p.offs_ = *v == '1';
    } else if (key == 1 && *text == 'f') {
      const char* tilde = (const char*)memchr(v, '~', len);
      if (p.moves_ == MOVES || !tilde || !word(v, tilde - v, p.move_[p.moves_].id)) return false;
      Move& m = p.move_[p.moves_];
      size_t left = v + len - tilde - 1;
      int year = 0, md = 0;
      if (left == 8) {
        if (!digits(tilde + 1, 4, year) || !digits(tilde + 5, 4, md) || year < 2020 || year > 2099 || md / 100 < 1 || md / 100 > 12 || md % 100 < 1 || md % 100 > LAST[md / 100 - 1] || (md == 229 && !leapYear(year))) return false;
      } else if (left != 1 || tilde[1] != '0') return false;
      m.year = year;
      m.month = md / 100;
      m.day = md % 100;
      p.moves_++;
    } else if (key == 1 && *text == 'r') {
      if (p.reminders_ == REMINDERS || len < 5 || !clock(v, p.reminder_[p.reminders_].minute) || !word(v + 4, len - 4, p.reminder_[p.reminders_].action)) return false;
      p.reminders_++;
    } else if (key == 1 && *text == 'd') {
      int md;
      if (p.dates_ == DATES || len < 5 || !digits(v, 4, md) || md / 100 < 1 || md / 100 > 12 || md % 100 < 1 || md % 100 > LAST[md / 100 - 1]) return false;
      Date& d = p.date_[p.dates_];
      const char* tilde = (const char*)memchr(v, '~', len);
      size_t action = (tilde ? tilde - v : len) - 4;
      if (!word(v + 4, action, d.action) || !name(tilde ? tilde + 1 : v, tilde ? len - 5 - action : 0, d.name)) return false;
      d.month = md / 100;
      d.day = md % 100;
      p.dates_++;
    }
    text += n + (text[n] == '&');
  }
  *this = p;
  return true;
}

size_t Plan::write(char* out, size_t room) const {
  size_t at = 0;
  auto fits = [&](int n) { if (n < 0 || at + n >= room) return false; at += n; return true; };
  char days[8] = "";
  for (int i = 0, n = 0; i < 7; i++) if (workDays_ >> i & 1) { days[n++] = '0' + i; days[n] = 0; }
  if (!fits(snprintf(out, room, "work=%02d%02d-%02d%02d&days=%s&night=%02d%02d-%02d%02d&wish=%d%s", workFrom_ / 60, workFrom_ % 60, workTo_ / 60, workTo_ % 60, days,
                     nightFrom_ / 60, nightFrom_ % 60, nightTo_ / 60, nightTo_ % 60, wishes_, offs_ ? "" : "&off=0"))) return 0;
  for (int i = 0; i < reminders_; i++)
    if (!fits(snprintf(out + at, room - at, "&r=%02d%02d%s", reminder_[i].minute / 60, reminder_[i].minute % 60, reminder_[i].action))) return 0;
  for (int i = 0; i < dates_; i++)
    if (!fits(snprintf(out + at, room - at, "&d=%02d%02d%s~%s", date_[i].month, date_[i].day, date_[i].action, date_[i].name))) return 0;
  for (int i = 0; i < moves_; i++) {
    const Move& m = move_[i];
    if (!fits(m.year ? snprintf(out + at, room - at, "&f=%s~%04d%02d%02d", m.id, m.year, m.month, m.day) : snprintf(out + at, room - at, "&f=%s~0", m.id))) return 0;
  }
  return at;
}

int32_t Plan::dayOf(const Festival& f, int year) {
  int32_t d = -1;
  switch (f.when) {
    case Festival::Date: d = dayNumber(year, f.month, f.day); break;
    case Festival::Easter: d = easter(year); break;
    case Festival::List: if (year >= f.from && year < f.from + f.years) d = dayNumber(year, f.list[year - f.from] / 100, f.list[year - f.from] % 100); break;
    case Festival::Weekday:
      if (f.nth < 5) { d = dayNumber(year, f.month, 1); d += (f.day - weekday(d) + 7) % 7 + 7 * (f.nth - 1); }
      else { d = dayNumber(f.month == 12 ? year + 1 : year, f.month % 12 + 1, 1) - 1; d -= (weekday(d) - f.day + 7) % 7; }
  }
  return d < 0 ? -1 : d + f.shift;
}

const Plan::Move* Plan::move(const Festival& f, int year) const {
  for (int i = 0; i < moves_; i++) if (move_[i].year == year && !strcmp(move_[i].id, f.id)) return &move_[i];
  return nullptr;
}

int32_t Plan::main(const Festival& f, int year) const {
  if (move(f, 0)) return -1;
  const Move* m = move(f, year);
  return m ? dayNumber(year, m->month, m->day) : dayOf(f, year);
}

int32_t Plan::extra(const Festival& f, int year) const {
  int32_t d = f.off && f.extra && !move(f, year) ? main(f, year) : -1;
  int w = weekday(d);
  if (d < 0 || (w && w != 6)) return -1;
  return f.extra == 1 && !w ? d + 1 : d + 2;
}

static int yearOf(int32_t day) {
  time_t t = (time_t)day * 86400;
  struct tm d;
  gmtime_r(&t, &d);
  return d.tm_year + 1900;
}

bool Plan::offDay(int32_t day) const {
  if (!offs_) return false;
  int year = yearOf(day);
  for (int i = 0; i < festivalCount_; i++) {
    const Festival& f = festivals_[i];
    if (f.off && (main(f, year) == day || extra(f, year) == day || extra(f, year - 1) == day)) return true;      // one at the end of December can give a day off in January
  }
  return false;
}

Day Plan::dayAt(int64_t local) const {
  int minute = local / 60 % 1440;
  int32_t today = local / 86400;
  if (within(minute, nightFrom_, nightTo_)) return Day::Night;
  return (workDays_ >> weekday(today) & 1) && within(minute, workFrom_, workTo_) && !offDay(today) ? Day::Work : Day::Free;
}

const char* Plan::dueAt(int64_t local, uint16_t done) const {
  int minute = local / 60 % 1440, hour = minute / 60;
  for (int i = 0; i < reminders_; i++) if (reminder_[i].minute == minute && !(done >> i & 1)) return reminder_[i].action;
  if (minute % 60 != 5) return nullptr;
  int32_t today = local / 86400, tomorrow = today + 1;
  auto freed = [&](int32_t day) { return (workDays_ >> weekday(day) & 1) && offDay(day); };
  if (hour == 18 || hour == 20) {
    if (wishes_) for (int i = 0; i < festivalCount_; i++) if (festivals_[i].eve && main(festivals_[i], yearOf(tomorrow)) == tomorrow) return festivals_[i].eve;
    if (hour == 20 && freed(tomorrow)) return "dayoff-eve";
  }
  int year = yearOf(today);
  const char* due[DATES + 4];
  int n = 0;
  for (int i = 0; i < dates_; i++) {                    // 29 February is kept on the 28th in other years
    int day = date_[i].month == 2 && date_[i].day == 29 && !leapYear(year) ? 28 : date_[i].day;
    if (dayNumber(year, date_[i].month, day) == today) due[n++] = date_[i].action;
  }
  if (wishes_) for (int i = 0; i < festivalCount_ && n < DATES + 4; i++) if (festivals_[i].eve && main(festivals_[i], year) == today) due[n++] = festivals_[i].id;
  if (n) return due[hour % n];                          // several on one day take turns
  return hour == 9 && freed(today) ? "dayoff" : nullptr;
}

int Plan::coming(int64_t local, Coming* out, int room) const {
  int n = 0;
  int32_t today = local / 86400;
  int year = yearOf(today);
  auto put = [&](int32_t day, const char* action, const char* name, const Festival* f, bool extra) {
    if (day < today || day - today > 365) return;
    int at = n, days = day - today;
    while (at && out[at - 1].days > days) at--;
    if (at >= room) return;
    if (n == room) n--;
    memmove(out + at + 1, out + at, (n - at) * sizeof *out);
    out[at] = { (uint16_t)days, action, name, f, extra };
    n++;
  };
  for (int i = 0; i < festivalCount_; i++) if (offs_) put(extra(festivals_[i], year - 1), festivals_[i].id, "", &festivals_[i], true);
  for (int y = year; y <= year + 1; y++) {
    for (int i = 0; i < dates_; i++) put(dayNumber(y, date_[i].month, date_[i].month == 2 && date_[i].day == 29 && !leapYear(y) ? 28 : date_[i].day), date_[i].action, date_[i].name, nullptr, false);
    for (int i = 0; i < festivalCount_; i++) {
      const Festival& f = festivals_[i];
      if (!(wishes_ && f.eve) && !(offs_ && f.off)) continue;
      put(main(f, y), f.id, "", &f, false);
      if (offs_) put(extra(f, y), f.id, "", &f, true);
    }
  }
  return n;
}

size_t Plan::festivals(int64_t local, char* out, size_t room) const {
  size_t at = 0;
  auto fits = [&](int n) { if (n < 0 || at + n >= room) return false; at += n; return true; };
  int32_t today = local / 86400;
  int year = yearOf(today);
  if (!fits(snprintf(out, room, "["))) return 0;
  for (int i = 0; i < festivalCount_; i++) {
    const Festival& f = festivals_[i];
    int32_t day = main(f, year);
    int y = year;
    if (day < today) day = main(f, ++y);
    char when[12] = "";
    if (day >= today) { time_t t = (time_t)day * 86400; struct tm d; gmtime_r(&t, &d); strftime(when, sizeof when, "%Y-%m-%d", &d); }
    int flags = (f.eve ? 1 : 0) + (f.off ? 2 : 0) + (*when && move(f, y) ? 4 : 0) + (move(f, 0) ? 8 : 0);
    if (!fits(snprintf(out + at, room - at, "%s[\"%s\",\"%s %s\",\"%s\",%d]", i ? "," : "", f.id, f.icon, f.name, when, flags))) return 0;
  }
  return fits(snprintf(out + at, room - at, "]")) ? at : 0;
}
