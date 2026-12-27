#include "Menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static constexpr uint16_t WALL = Paper::rgb(255, 236, 212), CARD = Paper::rgb(255, 250, 240), EDGE = Paper::rgb(226, 188, 150), INK = Paper::rgb(59, 36, 23), SOFT = Paper::rgb(142, 104, 78),
                          RED = Paper::rgb(201, 64, 44), PINK = Paper::rgb(255, 222, 214), GREEN = Paper::rgb(58, 146, 104), WHITE = Paper::rgb(255, 255, 255), KEY = Paper::rgb(246, 220, 190), PAST = Paper::rgb(196, 164, 136);
enum { SMALL, PLAIN, BIG };
enum Id { BACK = 1, CLOSE, UP, DOWN, MORE, PLAY, MONTH, PREV, NEXT, LEAVE, WIPE, LOOK, ADD, AIM, SHIFT, ERASE, SYMBOLS, SPACE, JOIN, HOME_ONLY, SOME, ONWARD, WRITE, SEND, NEW, SAVE, DROP, WORDS, LIKE, EARLIER, LATER, LESS, FURTHER, OFTEN, DONE = OFTEN + 3, SNOOZE, ROW = 100, TILE = 200, KEYS = 300, DAY = 500, READY = 600 };
static const int LIST = 4, ROW_Y = 46, ROW_STEP = 48, ROW_H = 44;
static const struct { const char* words; Diary::Repeat repeat; } READYMADE[] = { { "🎂 Birthday", Diary::Yearly }, { "💍 Anniversary", Diary::Yearly }, { "💧 Drink water", Diary::Once }, { "🍱 Lunch", Diary::Once },
  { "💊 Medicine", Diary::Once }, { "📞 Call home", Diary::Once }, { "🛒 Shopping", Diary::Once }, { "💐 Date night", Diary::Once } };
static const char* const OFTEN_[] = { "Once", "Every week", "Every year" };
static const char* const DAYS[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char* const MONTHS[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };

static const int AHEAD = 48;
static Plan::Coming coming_[AHEAD];                                     // shared by the pages; only one is drawn at a time

static struct tm split(int64_t local) { time_t t = local; struct tm d; gmtime_r(&t, &d); return d; }

static void clock(char* out, size_t room, int minute) {
  int h = minute / 60;
  snprintf(out, room, "%d:%02d %s", h % 12 ? h % 12 : 12, minute % 60, h < 12 ? "am" : "pm");
}

static void when(char* out, size_t room, int64_t at, int64_t now) {
  if (!at) { snprintf(out, room, "Earlier"); return; }
  char c[12];
  clock(c, sizeof c, at / 60 % 1440);
  int64_t ago = now / 86400 - at / 86400;
  struct tm d = split(at);
  if (ago == 0) snprintf(out, room, "Today, %s", c);
  else if (ago == 1) snprintf(out, room, "Yesterday, %s", c);
  else snprintf(out, room, "%.3s %d %.3s, %s", DAYS[d.tm_wday], d.tm_mday, MONTHS[d.tm_mon], c);
}

static void decode(char* out, size_t room, const char* s) {             // %20 and friends
  auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
  size_t n = 0;
  for (; *s && n + 1 < room; s++) {
    if (*s == '%' && hex(s[1]) >= 0 && hex(s[2]) >= 0) { char c = hex(s[1]) * 16 + hex(s[2]); s += 2; if (c) out[n++] = c; }
    else out[n++] = *s;
  }
  out[n] = 0;
}

void Menu::open(uint32_t now, Page p) { touched_ = now; wish_ = {}; go(p); }
void Menu::forgetTyped() { memset(typed_, 0, sizeof typed_); }

void Menu::go(Page p) {
  if (typing() && p != page_) forgetTyped();
  page_ = p;
  first_ = turn_ = month_ = keys_ = chosen_ = 0;
  changed();
  if (p == Wifi) ask(Look);
  if (p == KeyCode) ask(NewKey);
}

void Menu::show(const Log::Entry& e, int fresh) {                       // a copy, because newer messages may push it out
  open_ = e;
  fresh_ = fresh;
  strncpy(said_, log_.words(e), sizeof said_ - 1);
}

void Menu::write(uint32_t now) { open(now, Write); from_ = Messages; keys_ = 1; }

void Menu::sent(uint32_t now, const char* icon, const char* words) {
  sentIcon_ = icon;
  snprintf(said_, sizeof said_, "%s", words);                            // before the typed words are forgotten
  open(now, Sent);
}

void Menu::openNewest(uint32_t now, const char* id, int fresh) {
  for (int i = 0; i < log_.count(); i++) if (!log_.newest(i).mine && !strcmp(log_.newest(i).id, id)) { open(now, Message1); show(log_.newest(i), fresh); return; }
  open(now, Messages);
}

Menu::Face Menu::look(const char* id, bool mine) const {
  if (mine) for (int i = 0; i < l_.talk.replyCount; i++) if (!strcmp(l_.talk.replies[i].id, id)) return { l_.talk.replies[i].icon, l_.talk.replies[i].text };
  for (int i = 0; i < l_.actionCount; i++) if (!strcmp(l_.actions[i].id, id)) return { l_.actions[i].emoji, l_.actions[i].label };
  static const struct { const char* id; Face look; } DATES[] = { { "birthday", { "🎂", "Birthday" } }, { "anniversary", { "💍", "Anniversary" } }, { "special", { "🎁", "Special day" } } };
  for (auto& d : DATES) if (!strcmp(d.id, id)) return d.look;
  return { "💌", id };
}

static int name(char out[20], const char* emoji) {                      // the clip is named after the first sign of the emoji; gives how long that is
  const uint8_t* s = (const uint8_t*)emoji;
  uint32_t c = s[0] < 0x80 ? s[0] : s[0] < 0xE0 ? (s[0] & 31) << 6 | (s[1] & 63) : s[0] < 0xF0 ? (s[0] & 15) << 12 | (s[1] & 63) << 6 | (s[2] & 63) : (uint32_t)(s[0] & 7) << 18 | (s[1] & 63) << 12 | (s[2] & 63) << 6 | (s[3] & 63);
  snprintf(out, 20, "icon-%x", (unsigned)c);
  return s[0] < 0x80 ? 1 : s[0] < 0xE0 ? 2 : s[0] < 0xF0 ? 3 : 4;
}

void Menu::icon(const char* emoji, int x, int y) { char n[20]; name(n, emoji); paper_.icon(n, x, y); }

const char* Menu::emojiIn(const char* s) const {
  char n[20];
  for (; *s; s++) if ((uint8_t)*s >= 0xC0) { name(n, s); if (paper_.has(n)) return s; }
  return nullptr;
}

int Menu::flow(const char* s, int font, int x, int y, int w, int step, bool draw) {
  static const int EMOJI = 30;
  auto length = [](const char* c) { char n[20]; return (uint8_t)*c < 0x80 ? 1 : name(n, c); };
  auto pictured = [&](const char* c) { char n[20]; if ((uint8_t)*c < 0x80) return false; name(n, c); return paper_.has(n); };
  auto line = [&](const char* from, const char* to, int at, bool put) {   // letters in one go, so the gaps between words stay even; gives its width
    int wide = 0;
    while (from < to) {
      char run[Log::TEXT + 1];
      int k = 0;
      while (from + k < to && !pictured(from + k)) k += length(from + k);
      if (k) {
        memcpy(run, from, k);
        run[k] = 0;
        if (put) paper_.text(x + wide, at, font, run, INK, Paper::Left, Paper::W);
        wide += paper_.width(font, run);
        from += k;
      } else {
        if (put) icon(from, x + wide + EMOJI / 2, at);
        wide += EMOJI;
        from += length(from);
      }
    }
    return wide;
  };
  int lines = 0;
  for (;;) {
    while (*s == ' ') s++;
    if (!*s) return lines;
    const char* end = s;                                                  // as many whole words as fit
    for (const char* c = s; *c;) {
      while (*c == ' ') c++;
      while (*c && *c != ' ') c += length(c);
      if (line(s, c, 0, false) > w) break;
      end = c;
    }
    if (end == s) for (const char* c = s; *c && line(s, c + length(c), 0, false) <= w; end = c) c += length(c);     // one word longer than a line: cut it
    if (end == s) end += length(s);
    if (draw) line(s, end, y + lines * step, true);
    lines++;
    s = end;
  }
}

void Menu::head(const char* title) {
  paper_.box(6, 5, 42, 34, 12, CARD);
  paper_.line(30, 14, 22, 22, RED);
  paper_.line(22, 22, 30, 30, RED);
  paper_.hot(BACK, 0, 0, 60, 44);
  paper_.text(58, 22, BIG, title, INK, Paper::Left, 200);
}

void Menu::corner(int id, const char* words) {
  paper_.box(240, 5, 74, 34, 12, CARD);
  paper_.text(277, 22, PLAIN, words, RED, Paper::Middle);
  paper_.hot(id, 234, 0, 86, 44);
}

void Menu::rows(int count) {
  if (count <= LIST) return;
  bool up = first_ > 0, down = first_ + LIST < count;
  for (int i = 0; i < 2; i++) {
    int y = i ? 188 : 46;
    uint16_t c = (i ? down : up) ? RED : EDGE;
    paper_.box(280, y, 34, 44, 12, CARD);
    paper_.line(290, y + (i ? 18 : 26), 297, y + (i ? 26 : 18), c);
    paper_.line(297, y + (i ? 26 : 18), 304, y + (i ? 18 : 26), c);
    if (i ? down : up) paper_.hot(i ? DOWN : UP, 274, i ? 140 : 44, 46, 98);
  }
  char s[28];
  snprintf(s, sizeof s, "%d of %d", first_ / LIST + 1, (count + LIST - 1) / LIST);
  paper_.text(297, 139, SMALL, s, SOFT, Paper::Middle);
}

void Menu::empty(const char* a, const char* b, const char* c) {
  paper_.box(12, 70, 296, 110, 16, CARD);
  paper_.text(160, *c ? 98 : 108, BIG, a, INK, Paper::Middle, 280);
  paper_.text(160, *c ? 128 : 140, PLAIN, b, SOFT, Paper::Middle, 284);
  paper_.text(160, 150, PLAIN, c, SOFT, Paper::Middle, 284);
}

void Menu::button(int id, int x, int y, int w, const char* words, bool strong) {
  if (!strong) paper_.box(x, y + 2, w, 42, 14, EDGE);
  paper_.box(x, y, w, 42, 14, strong ? RED : CARD);
  paper_.text(x + w / 2, y + 21, PLAIN, words, strong ? WHITE : INK, Paper::Middle, w - 12);
  paper_.hot(id, x - 3, y - 3, w + 6, 50);
}

void Menu::start() {
  paper_.box(0, 0, 320, 58, 0, CARD);
  paper_.icon("icon-face", 32, 29);
  char s[48] = "Time not known yet", c[32] = "Join your Wi-Fi to set it";
  if (facts.now) {
    struct tm d = split(facts.now);
    snprintf(s, sizeof s, "%s %d %s", DAYS[d.tm_wday], d.tm_mday, MONTHS[d.tm_mon]);
    clock(c, sizeof c, facts.now / 60 % 1440);
  }
  paper_.text(64, 19, PLAIN, s, INK, Paper::Left, 210);
  paper_.text(64, 40, PLAIN, c, SOFT, Paper::Left, 210);
  paper_.line(291, 22, 303, 34, RED);
  paper_.line(303, 22, 291, 34, RED);
  paper_.hot(CLOSE, 268, 0, 52, 58);
  static const Face TILES[] = { { "💌", "Messages" }, { "💬", "Say something" }, { "📅", "Calendar" }, { "⏰", "Reminders" }, { "📶", "Wi-Fi" }, { "📱", "Phones" } };
  for (int i = 0; i < 6; i++) {
    int x = 7 + i % 3 * 104, y = 66 + i / 3 * 87;
    paper_.box(x, y + 3, 98, 79, 14, EDGE);
    paper_.box(x, y, 98, 79, 14, CARD);
    icon(TILES[i].icon, x + 49, y + 30);
    paper_.text(x + 49, y + 61, i == 1 ? SMALL : PLAIN, TILES[i].text, INK, Paper::Middle, 94);
    paper_.hot(TILE + i, x - 3, y - 3, 104, 87);
  }
  if (facts.fresh) {
    char n[4];
    snprintf(n, sizeof n, facts.fresh > 9 ? "9+" : "%d", facts.fresh);
    paper_.box(68, 70, 26, 26, 13, RED);
    paper_.text(81, 83, SMALL, n, WHITE, Paper::Middle);
  }
}

void Menu::messages() {
  head("Messages");
  corner(WRITE, "Write");
  if (!log_.count()) { char s[48]; snprintf(s, sizeof s, "What %s sends shows up here", l_.her); return empty("Nothing yet", s); }
  int wide = log_.count() > LIST ? 268 : 308;
  for (int i = 0; i < LIST && here(i) < log_.count(); i++) {
    const Log::Entry& e = log_.newest(here(i));
    Face k = look(e.id, e.mine);
    int y = ROW_Y + i * ROW_STEP;
    char s[80], t[40], plain[60];
    if (e.text) {                                                        // the start of a typed message; its first emoji goes in front
      const char* f = emojiIn(log_.words(e));
      size_t n = 0;
      for (const char* c = log_.words(e); *c && n + 4 < sizeof plain; c++) {
        char i[20];
        if ((uint8_t)*c < 0x80) { if (*c != ' ' || (n && plain[n - 1] != ' ')) plain[n++] = *c; continue; }
        int len = name(i, c);
        if (!paper_.has(i)) { memcpy(plain + n, c, len); n += len; }      // shows as an empty box
        c += len - 1;
      }
      plain[n] = 0;
      k = { f ? f : "💬", n ? plain : "Emoji" };
    }
    snprintf(s, sizeof s, e.mine ? "You: %s" : "%s", k.text);
    when(t, sizeof t, e.at, facts.now);
    paper_.box(6, y, wide, ROW_H, 12, CARD);
    icon(k.icon, 28, y + 22);
    paper_.text(52, y + 14, PLAIN, s, e.mine ? SOFT : INK, Paper::Left, wide - 56);
    paper_.text(52, y + 32, SMALL, t, SOFT, Paper::Left, wide - 56);
    paper_.hot(ROW + i, 0, y - 2, wide + 6, ROW_STEP);
  }
  rows(log_.count());
}

// One message. What fits as an answer is right under it, so one tap sends it.
void Menu::message() {
  char t[40], who[48];
  snprintf(who, sizeof who, fresh_ > 1 ? "%s, %d new" : "%s", l_.her, fresh_);
  head(open_.mine ? "You said" : who);
  corner(CLOSE, "Close");
  Face k = look(open_.id, open_.mine);
  when(t, sizeof t, open_.at, facts.now);
  int h = open_.mine ? 128 : 84;
  paper_.box(8, 46, 304, h, 16, CARD);
  if (open_.text) {                                                      // as large as fits
    static const int STEP[] = { 17, 21, 30 };
    int f = BIG, lines;
    while ((lines = flow(said_, f, 0, 0, 288, STEP[f], false)) * (f < BIG && emojiIn(said_) ? 30 : STEP[f]) > h - 8 && f > SMALL) f--;
    int step = emojiIn(said_) ? 30 : STEP[f];
    if (lines * step > h - 4) step = (h - 4) / lines;
    flow(said_, f, 16, 46 + h / 2 - (lines - 1) * step / 2, 288, step, true);
  } else {
    icon(k.icon, 160, 46 + h / 2 - 18);
    paper_.text(160, 46 + h / 2 + 18, BIG, k.text, INK, Paper::Middle, 288);
    if (!open_.mine) paper_.hot(PLAY, 8, 46, 304, h);                    // she does it again
  }
  if (!open_.mine) return answers(t);
  paper_.text(16, 209, SMALL, t, SOFT, Paper::Left, 140);
  button(WRITE, 166, 188, 142, "Write");
}

void Menu::answers(const char* time) {
  auto small = [&](int id, int x, const char* words) { paper_.box(x, 136, 72, 28, 14, CARD); paper_.text(x + 36, 150, PLAIN, words, RED, Paper::Middle, 66); paper_.hot(id, x ? x - 8 : 0, 131, 88, 36); };
  small(WRITE, 8, "Write");
  small(MORE, 240, "More");
  paper_.text(160, 150, SMALL, time, SOFT, Paper::Middle, 150);
  const char* const* r = Talk::fitting(l_.talk, Talk::after(l_.talk, open_.id), turn_, facts.now ? facts.now / 3600 % 24 : -1);
  for (int i = 0; i < 3; i++) {
    int x = 6 + i * 104;
    Face k = look(r[i], true);
    paper_.box(x, 173, 100, 64, 14, EDGE);
    paper_.box(x, 171, 100, 63, 14, CARD);
    icon(k.icon, x + 50, 187);
    char a[48];
    snprintf(a, sizeof a, "%s", k.text);
    char* cut = nullptr;                                                 // two lines, as even as the words allow
    if (paper_.width(SMALL, a) > 94) for (char* c = a; (c = strchr(c, ' ')); c++) if (!cut || abs((int)strlen(c) * 2 - (int)strlen(a)) < abs((int)strlen(cut) * 2 - (int)strlen(a))) cut = c;
    if (cut) *cut = 0;
    paper_.text(x + 50, cut ? 209 : 215, SMALL, a, INK, Paper::Middle, 96);
    if (cut) paper_.text(x + 50, 223, SMALL, cut + 1, INK, Paper::Middle, 96);
    paper_.hot(ROW + i, x - 2, 168, 104, 72);
  }
}

void Menu::sentPage() {
  bool on = facts.away == AwayOn || facts.phones > facts.awayPhones;
  char s[48];
  snprintf(s, sizeof s, on ? "Sent to %s" : "Goes to %s when online", l_.her);
  paper_.box(12, 62, 296, 116, 16, CARD);
  icon(!on ? "\xE2\x8F\xB3" : *sentIcon_ ? sentIcon_ : "\xE2\x9C\x85", 160, 90);
  paper_.text(160, 122, PLAIN, s, INK, Paper::Middle, 280);
  paper_.text(160, 152, SMALL, said_, SOFT, Paper::Middle, 280);
  paper_.hot(CLOSE, 0, 0, 320, 240);
}

// The icon comes from the words when they start with one that has a picture.
void Menu::row(int y, int wide, const char* words, const char* small, bool strong, uint16_t back) {
  const char* first = emojiIn(words);
  char plain[Diary::TEXT * 2 + 1];
  size_t n = 0;
  for (const char* c = words; *c && n + 1 < sizeof plain; c++) { if (c == first) { while ((c[1] & 0xC0) == 0x80 || !strncmp(c + 1, "\xEF\xB8\x8F", 3)) c++; if (c[1] == ' ') c++; continue; } plain[n++] = *c; }
  plain[n] = 0;
  paper_.box(6, y, wide, ROW_H, 12, back ? back : CARD);
  if (back == PINK) paper_.box(10, y + 4, 36, 36, 10, CARD);
  if (first) icon(first, 28, y + 22); else icon("⏰", 28, y + 22);
  paper_.text(52, y + 14, PLAIN, plain, INK, Paper::Left, wide - 56);
  paper_.text(52, y + 32, SMALL, small, strong ? RED : SOFT, Paper::Left, wide - 56);
}

void Menu::dated(const Plan::Coming& e, char* out, size_t room) const {   // an important date or a festival
  Face k = e.festival ? Face{ e.festival->icon, e.festival->name } : look(e.action, false);
  char name[Plan::NAME + 1];
  decode(name, sizeof name, e.name);
  if (e.extra) snprintf(out, room, "%s Day off for %s", k.icon, k.text);
  else snprintf(out, room, *name ? "%s %s: %s" : "%s %s", k.icon, k.text, name);
}

void Menu::oneDay() {
  struct tm d = split(day_ * 86400LL);
  char s[128], t[48];
  snprintf(s, sizeof s, "%.3s %d %s", DAYS[d.tm_wday], d.tm_mday, MONTHS[d.tm_mon]);
  head(s);
  corner(NEW, "Add");
  Row list[AHEAD + Diary::KEEP];
  int n = 0, dates = plan_.coming(facts.now, coming_, AHEAD), away = day_ - today();
  auto put = [&](Row r) { int k = n++; while (k && list[k - 1].minute > r.minute) { list[k] = list[k - 1]; k--; } list[k] = r; };
  for (int i = 0; i < dates; i++) if (coming_[i].days == away) put({ away, -1, i });
  for (int i = 0; i < diary_.count(); i++) if (Diary::on(diary_.entry(i), day_)) put({ away, diary_.entry(i).minute, -1 - i });
  if (!n) return empty("Nothing on this day", "Tap Add to write something");
  int wide = n > LIST ? 268 : 308;
  for (int i = 0; i < LIST && here(i) < n; i++) {
    const Row& e = list[here(i)];
    int y = ROW_Y + i * ROW_STEP;
    if (e.i < 0) {
      const Diary::Entry& x = diary_.entry(-1 - e.i);
      char c[12];
      clock(c, sizeof c, x.minute);
      snprintf(s, sizeof s, "%s", x.text);
      snprintf(t, sizeof t, x.repeat == Diary::Weekly ? "%s, every week" : x.repeat ? "%s, every year" : "%s", c);
    } else { dated(coming_[e.i], s, sizeof s); snprintf(t, sizeof t, "All day. Change it on the phone"); if (coming_[e.i].festival) snprintf(t, sizeof t, coming_[e.i].festival->off ? "Public holiday" : "All day"); }
    row(y, wide, s, t, false);
    paper_.hot(ROW + i, 0, y - 2, wide + 6, ROW_STEP);
    shown_[i] = e.i < 0 ? -1 - e.i : -1;
  }
  rows(n);
}

void Menu::add(int32_t day) {
  home_ = page_;
  editing_ = -1;
  hint_ = nullptr;
  int hour = facts.now / 3600 % 24 + 1;
  draft_ = {};
  draft_.day = day;
  draft_.minute = (day == today() ? hour < 24 ? hour : 23 : 9) * 60;
  go(Pick);
}

void Menu::edit(int i) {
  home_ = page_;
  editing_ = i;
  hint_ = nullptr;
  draft_ = diary_.entry(i);
  go(Form);
}

void Menu::saved(bool ok) {
  if (ok) { if (home_ == OneDay) day_ = draft_.day; go(home_); } else { hint_ = "The list is full"; changed(); }
}

void Menu::pick() {
  head("What is it?");
  for (int i = 0; i < 8; i++) {
    int x = 6 + i % 2 * 156, y = 46 + i / 2 * 37;
    paper_.box(x, y, 152, 34, 11, CARD);
    icon(READYMADE[i].words, x + 20, y + 17);
    paper_.text(x + 40, y + 17, PLAIN, strchr(READYMADE[i].words, ' ') + 1, INK, Paper::Left, 108);
    paper_.hot(READY + i, x - 2, y - 1, 156, 37);
  }
  button(WORDS, 12, 195, 296, "Type my own");
}

void Menu::form() {
  struct tm d = split(draft_.day * 86400LL);
  char s[48];
  snprintf(s, sizeof s, "%.3s %d %s", DAYS[d.tm_wday], d.tm_mday, MONTHS[d.tm_mon]);
  head(s);
  paper_.box(12, 46, 296, 40, 12, CARD);
  char fit[Diary::TEXT + 1];
  strcpy(fit, draft_.text);
  flow(fit, paper_.width(PLAIN, fit) < 230 ? PLAIN : SMALL, 24, paper_.width(PLAIN, fit) < 230 || paper_.width(SMALL, fit) < 220 ? 66 : 58, 236, 17, true);
  paper_.text(300, 66, SMALL, "Edit", RED, Paper::Right);
  paper_.hot(WORDS, 6, 44, 308, 44);
  char h[8], m[8];
  int hour = draft_.minute / 60;
  snprintf(h, sizeof h, "%d %s", hour % 12 ? hour % 12 : 12, hour < 12 ? "am" : "pm");
  snprintf(m, sizeof m, ":%02d", draft_.minute % 60);
  for (int i = 0; i < 2; i++) {
    int x = 12 + i * 154;
    paper_.box(x, 94, 142, 42, 12, CARD);
    paper_.text(x + 71, 115, BIG, i ? m : h, INK, Paper::Middle);
    paper_.line(x + 14, 115, x + 28, 115, RED);
    paper_.line(x + 114, 115, x + 128, 115, RED);
    paper_.line(x + 121, 108, x + 121, 122, RED);
    paper_.hot(i ? EARLIER : LESS, x - 4, 90, 72, 50);
    paper_.hot(i ? LATER : FURTHER, x + 71, 90, 76, 50);
  }
  for (int i = 0; i < 3; i++) {
    bool on = draft_.repeat == i;
    paper_.box(12 + i * 100, 144, 96, 36, 12, on ? GREEN : CARD);
    paper_.text(60 + i * 100, 162, PLAIN, OFTEN_[i], on ? WHITE : INK, Paper::Middle, 92);
    paper_.hot(OFTEN + i, 10 + i * 100, 141, 100, 42);
  }
  if (editing_ >= 0) button(DROP, 12, 188, 142, chosen_ ? "Tap to delete" : "Delete", false);
  else paper_.text(83, 209, SMALL, hint_ ? hint_ : "", RED, Paper::Middle, 150);
  if (editing_ >= 0 && hint_) paper_.text(312, 22, SMALL, hint_, RED, Paper::Right, 130);
  button(SAVE, 166, 188, 142, "Save");
}

void Menu::due() {
  if (editing_ < 0 || editing_ >= diary_.count()) return empty("All done", "");
  const Diary::Entry& e = diary_.entry(editing_);
  char t[12];
  clock(t, sizeof t, e.minute);
  paper_.box(0, 0, 320, 50, 0, RED);
  icon("⏰", 32, 25);
  paper_.text(60, 25, BIG, "Reminder", WHITE);
  paper_.text(308, 25, PLAIN, t, WHITE, Paper::Right);
  paper_.box(12, 60, 296, 118, 16, CARD);
  int lines = flow(e.text, BIG, 0, 0, 272, 32, false), f = lines > 3 ? PLAIN : BIG;
  if (f == PLAIN) lines = flow(e.text, PLAIN, 0, 0, 272, 28, false);
  flow(e.text, f, 24, 119 - (lines - 1) * (f == BIG ? 16 : 14), 272, f == BIG ? 32 : 28, true);
  button(SNOOZE, 12, 188, 142, "In 10 minutes", false);
  button(DONE, 166, 188, 142, "Done");
}

void Menu::erase() {                                                      // BOOT was held for long: nothing goes without two taps here
  paper_.box(0, 0, 320, 50, 0, RED);
  paper_.text(160, 25, BIG, "Erase everything?", WHITE, Paper::Middle, 304);
  paper_.text(160, 76, PLAIN, "Wi-Fi, all phones, Discord", INK, Paper::Middle, 304);
  paper_.text(160, 98, PLAIN, "and the link to AWS go away.", INK, Paper::Middle, 304);
  paper_.text(160, 122, SMALL, "Then it needs a new board code.", SOFT, Paper::Middle, 304);
  button(CLOSE, 12, 140, 296, "Keep everything");
  button(WIPE, 12, 190, 296, chosen_ ? "Tap again to erase" : "Erase", false);
}

void Menu::step(int by) {                                                 // around the clock, on the same day
  draft_.minute = (draft_.minute + by + 1440) % 1440;
  hint_ = nullptr;
  chosen_ = 0;
  changed();
}

void Menu::calendar() {
  head("Coming up");
  if (!facts.now) return empty("Time not known yet", "Join your Wi-Fi, or open the", "page on the phone once");
  corner(MONTH, "Month");
  Row list[AHEAD + Diary::KEEP];
  int n = 0, dates = plan_.coming(facts.now, coming_, AHEAD);
  auto put = [&](Row r) { int k = n++; while (k && (list[k - 1].days > r.days || (list[k - 1].days == r.days && list[k - 1].minute > r.minute))) { list[k] = list[k - 1]; k--; } list[k] = r; };
  for (int i = 0; i < dates; i++) put({ coming_[i].days, -1, i });
  for (int i = 0; i < diary_.count(); i++) { int d = Diary::next(diary_.entry(i), today()); if (d >= 0) put({ d, diary_.entry(i).minute, -1 - i }); }
  if (!n) return empty("Nothing yet", "Tap Month, then a day,", "to add something");
  int wide = n > LIST ? 268 : 308;
  for (int i = 0; i < LIST && here(i) < n; i++) {
    const Row& e = list[here(i)];
    char s[128], t[64], c[16] = "";
    if (e.i < 0) { snprintf(s, sizeof s, "%s", diary_.entry(-1 - e.i).text); char m[12]; clock(m, sizeof m, e.minute); snprintf(c, sizeof c, ", %s", m); }
    else dated(coming_[e.i], s, sizeof s);
    struct tm d = split(facts.now + e.days * 86400LL);
    if (e.days < 2) snprintf(t, sizeof t, "%s, %.3s %d %.3s%s", e.days ? "Tomorrow" : "Today", DAYS[d.tm_wday], d.tm_mday, MONTHS[d.tm_mon], c);
    else snprintf(t, sizeof t, "In %d days, %.3s %d %.3s%s", e.days, DAYS[d.tm_wday], d.tm_mday, MONTHS[d.tm_mon], c);
    int y = ROW_Y + i * ROW_STEP;
    row(y, wide, s, t, e.days < 2, e.days ? CARD : PINK);
    paper_.hot(ROW + i, 0, y - 2, wide + 6, ROW_STEP);
    shown_[i] = e.i < 0 ? -1 - e.i : -1;
  }
  rows(n);
}

void Menu::month() {
  struct tm today = split(facts.now);
  int m = today.tm_mon + month_, year = today.tm_year + 1900 + m / 12;
  m %= 12;
  static const uint8_t LENGTH[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  int days = LENGTH[m] + (m == 1 && year % 4 == 0);
  int64_t first = facts.now / 86400 - (today.tm_mday - 1);                // the 1st of this month, then on to the one shown
  for (int i = 0; i < month_; i++) { int k = (today.tm_mon + i) % 12, y = today.tm_year + 1900 + (today.tm_mon + i) / 12; first += LENGTH[k] + (k == 1 && y % 4 == 0); }
  char s[32];
  snprintf(s, sizeof s, "%s %d", MONTHS[m], year);
  head(s);
  for (int i = 0; i < 2; i++) {
    int x = i ? 278 : 236;
    bool can = i ? month_ < 11 : month_ > 0;
    paper_.box(x, 5, 36, 34, 12, CARD);
    paper_.line(x + (i ? 15 : 21), 14, x + (i ? 22 : 14), 22, can ? RED : EDGE);
    paper_.line(x + (i ? 22 : 14), 22, x + (i ? 15 : 21), 30, can ? RED : EDGE);
    if (can) paper_.hot(i ? NEXT : PREV, x - 3, 0, 42, 44);
  }
  Plan::Coming* c = coming_;
  int n = plan_.coming(facts.now, c, AHEAD), start = (first + 3) % 7;        // weeks start on Monday
  paper_.box(5, 46, 310, 190, 14, CARD);
  for (int i = 0; i < 7; i++) { char d[4]; snprintf(d, sizeof d, "%.3s", DAYS[(i + 1) % 7]); paper_.text(28 + i * 44, 58, SMALL, d, SOFT, Paper::Middle); }
  for (int i = 0; i < days; i++) {
    int at = start + i, x = 28 + at % 7 * 44, y = 82 + at / 7 * 28;
    int64_t away = first + i - facts.now / 86400;
    bool mark = false;
    for (int k = 0; k < n; k++) mark |= c[k].days == away;
    if (away >= 0) for (int k = 0; k < diary_.count(); k++) mark |= Diary::on(diary_.entry(k), first + i);
    if (!away) paper_.box(x - 17, y - 13, 34, 26, 13, RED); else if (mark) paper_.box(x - 17, y - 13, 34, 26, 13, PINK);
    char d[12];
    snprintf(d, sizeof d, "%d", i + 1);
    if (away >= 0) paper_.hot(DAY + i, x - 22, y - 14, 44, 28);
    paper_.text(x, y, PLAIN, d, !away ? WHITE : mark ? RED : away < 0 ? PAST : INK, Paper::Middle);
    if (!away && mark) paper_.box(x - 2, y + 9, 4, 4, 2, WHITE);
  }
}

void Menu::reminders() {
  head("Today");
  if (facts.now) corner(NEW, "Add");
  Row list[Plan::REMINDERS + Diary::KEEP];                              // by time of day; i = place in the plan, or -1 - place in the diary
  int n = 0;
  auto put = [&](Row r) { int k = n++; while (k && list[k - 1].minute > r.minute) { list[k] = list[k - 1]; k--; } list[k] = r; };
  for (int i = 0; i < plan_.reminders(); i++) put({ 0, plan_.reminder(i).minute, i });
  if (facts.now) for (int i = 0; i < diary_.count(); i++) if (Diary::on(diary_.entry(i), today())) put({ 0, diary_.entry(i).minute, -1 - i });
  if (!n) return facts.now ? empty("Nothing today", "Tap Add to write something") : empty("No reminders", "Add them on the phone,", "under Settings");
  int wide = n > LIST ? 268 : 308;
  for (int i = 0; i < LIST && here(i) < n; i++) {
    int r = list[here(i)].i, y = ROW_Y + i * ROW_STEP;
    char t[40];
    clock(t, sizeof t, list[here(i)].minute);
    paper_.hot(ROW + i, 0, y - 2, wide + 6, ROW_STEP);
    shown_[i] = r;
    if (r < 0) { row(y, wide, diary_.entry(-1 - r).text, t, false); continue; }
    bool done = facts.done >> r & 1;
    Face k = look(plan_.reminder(r).action, false);
    paper_.box(6, y, wide, ROW_H, 12, CARD);
    icon(k.icon, 28, y + 22);
    paper_.text(52, y + 14, PLAIN, k.text, done ? SOFT : INK, Paper::Left, wide - 100);
    paper_.text(52, y + 32, SMALL, t, SOFT);
    int x = wide - 34;
    paper_.box(x, y + 7, 30, 30, 15, done ? GREEN : EDGE);
    if (done) { paper_.line(x + 9, y + 22, x + 13, y + 27, WHITE); paper_.line(x + 13, y + 27, x + 21, y + 17, WHITE); }
    else paper_.box(x + 3, y + 10, 24, 24, 12, CARD);
  }
  rows(n);
}

void Menu::wifi() {
  head("Wi-Fi");
  static const char* const SAYS[] = { "Not connected", "Connecting to %s", "Connected to %s", "Wrong password for %s", "%s was not found", "%s did not answer", "%s gave no address", "%s is too weak here", "%s cannot be used" };
  char s[64];
  snprintf(s, sizeof s, SAYS[facts.net], facts.netName);
  bool in = facts.net == Joined;
  paper_.box(6, 46, 308, 40, 12, in ? GREEN : facts.net >= WrongPassword ? PINK : CARD);
  paper_.text(18, 66, PLAIN, s, in ? WHITE : INK, Paper::Left, *facts.netName && facts.net != Joining ? 210 : 284);
  if (*facts.netName && facts.net != Joining) { paper_.box(236, 51, 72, 30, 10, CARD); paper_.text(272, 66, SMALL, chosen_ ? "Sure?" : "Leave", RED, Paper::Middle); paper_.hot(LEAVE, 230, 44, 90, 44); }
  if (facts.near < 0) { paper_.text(160, 150, PLAIN, "Looking for networks\xE2\x80\xA6", SOFT, Paper::Middle); return; }
  if (!facts.near) paper_.text(160, 140, PLAIN, "No networks found", SOFT, Paper::Middle);
  const int SHOW = 3;
  int wide = facts.near > SHOW ? 268 : 308;
  for (int i = 0; i < SHOW && here(i) < facts.near; i++) {
    int y = 92 + i * 37;
    paper_.box(6, y, wide, 34, 11, CARD);
    paper_.text(18, y + 17, PLAIN, facts.nearName[here(i)], INK, Paper::Left, wide - 28);
    paper_.hot(ROW + i, 0, y - 1, wide + 6, 37);
  }
  if (facts.near > SHOW)
    for (int i = 0; i < 2; i++) {
      int y = i ? 148 : 92;
      bool can = i ? first_ + SHOW < facts.near : first_ > 0;
      paper_.box(280, y, 34, 52, 12, CARD);
      paper_.line(290, y + (i ? 22 : 30), 297, y + (i ? 30 : 22), can ? RED : EDGE);
      paper_.line(297, y + (i ? 30 : 22), 304, y + (i ? 22 : 30), can ? RED : EDGE);
      if (can) paper_.hot(i ? DOWN : UP, 274, y - 2, 46, 56);
    }
  paper_.box(6, 206, 100, 30, 10, CARD);
  paper_.text(56, 221, SMALL, "Look again", RED, Paper::Middle);
  paper_.hot(LOOK, 0, 203, 112, 37);
  static const char* const HELP[] = { "Only 2.4 GHz networks show", "This can take 45 seconds", "Only 2.4 GHz networks show", "Capitals matter. Try again", "Is it a 5 GHz network?", "", "Restart the router", "Move closer to the router", "It needs WPA2 or WPA3" };
  char h[48];
  snprintf(h, sizeof h, "Trying again. Code %d, signal %d", facts.netReason, facts.netSignal);
  paper_.text(314, 221, SMALL, facts.net == Failed ? h : HELP[facts.net], SOFT, Paper::Right, 200);
}

// Four sets of keys. Each row is what its keys type; the last row is made of wide keys.
static const char* const KEYBOARD[4][3] = {
  { "qwertyuiop", "asdfghjkl", "zxcvbnm" }, { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" },
  { "1234567890", "@#$%&*-+=", "!?.,:;/" }, { "()[]{}<>|\\", "_~^`'\"-+=", "!?.,:;/" } };

void Menu::keys() {
  bool note = page_ == Write;
  paper_.box(6, 5, 42, 34, 12, CARD);
  paper_.line(30, 14, 22, 22, RED);
  paper_.line(22, 22, 30, 30, RED);
  paper_.hot(BACK, 0, 0, 52, 46);
  paper_.box(54, 5, 260, 44, 10, CARD);
  char s[64];
  size_t n = strlen(typed_);
  if (noting()) snprintf(s, sizeof s, "What should she tell you? %d left", (int)(limit() - n));
  else if (note) snprintf(s, sizeof s, n > LETTERS - 30 ? "To %s, %d letters left" : "To %s", l_.her, (int)(LETTERS - n));
  else snprintf(s, sizeof s, n && n < 8 ? "%s (8 letters or more)" : "Password for %s", pick_);
  paper_.text(64, 16, SMALL, s, SOFT, Paper::Left, 244);
  if (n) paper_.tail(64, 34, PLAIN, typed_, INK, 244); else paper_.text(64, 34, PLAIN, noting() ? "Buy flowers" : note ? "Type your message" : "Leave empty if it has none", EDGE);
  for (int r = 0; r < 3; r++) {
    const char* k = KEYBOARD[keys_][r];
    int count = strlen(k), x0 = r == 0 ? 0 : r == 1 ? 16 : 48, y = 54 + r * 46;
    for (int i = 0; i < count; i++) {
      char c[2] = { k[i], 0 };
      paper_.box(x0 + i * 32 + 2, y, 28, 42, 7, CARD);
      paper_.text(x0 + i * 32 + 16, y + 20, BIG, c, INK, Paper::Middle);
      paper_.hot(KEYS + (uint8_t)k[i], x0 + i * 32, y - 2, 32, 46);
    }
  }
  auto wide = [&](int id, int x, int y, int w, const char* words, uint16_t back, uint16_t ink) {
    paper_.box(x + 2, y, w - 4, 42, 7, back);
    paper_.text(x + w / 2, y + 21, PLAIN, words, ink, Paper::Middle, w - 4);
    paper_.hot(id, x, y - 2, w, 48);
  };
  if (keys_ < 2) {                                                        // an arrow up for capitals
    paper_.box(2, 146, 44, 42, 7, keys_ ? RED : KEY);
    uint16_t c = keys_ ? WHITE : INK;
    paper_.line(24, 157, 24, 177, c); paper_.line(24, 157, 16, 165, c); paper_.line(24, 157, 32, 165, c);
    paper_.hot(SHIFT, 0, 144, 48, 46);
  } else wide(SHIFT, 0, 146, 48, keys_ == 2 ? "( )" : "1 2", KEY, INK);
  paper_.box(274, 146, 44, 42, 7, KEY);                                   // an arrow back to erase
  paper_.line(284, 167, 308, 167, INK); paper_.line(284, 167, 292, 159, INK); paper_.line(284, 167, 292, 175, INK);
  paper_.hot(ERASE, 272, 144, 48, 46);
  wide(SYMBOLS, 0, 192, 72, keys_ < 2 ? "123 #" : "abc", KEY, INK);
  wide(SPACE, 72, 192, 148, "space", CARD, SOFT);
  bool ready = note ? strspn(typed_, " ") < n : !n || n >= 8;
  wide(note ? SEND : JOIN, 220, 192, 100, noting() ? "Next" : note ? "Send" : "Join", ready ? RED : EDGE, WHITE);
}

void Menu::phones() {
  head("Phones");
  static const char* const SAYS[] = { "Works at home only", "Waiting for Wi-Fi", "Setting up\xE2\x80\xA6", "Trying to reach AWS\xE2\x80\xA6", "Works from anywhere", "That code did not work", "Setting up did not work" };
  bool bot = facts.helper >= 0;
  int all = facts.phones + facts.awayPhones - bot;
  char s[48];
  snprintf(s, sizeof s, bot ? all == 1 ? "1 phone and Discord" : all ? "%d phones and Discord" : "Discord added" : all == 1 ? "1 phone added" : "%d phones added", all);
  paper_.box(12, 46, 296, 56, 16, CARD);
  icon("📱", 40, 74);
  paper_.text(66, 64, PLAIN, all || bot ? s : "No phone added yet", INK, Paper::Left, 232);
  paper_.text(66, 85, SMALL, SAYS[facts.away], facts.away == AwayOn ? GREEN : facts.away >= AwayWrongCode ? RED : SOFT, Paper::Left, 232);
  button(ADD, 12, 110, 296, "Add a phone");
  if (facts.away) button(HOME_ONLY, 12, 160, 142, "Settings page", false);
  if (facts.awayPhones) button(SOME, 166, 160, 142, "Remove", false);
  paper_.text(160, 223, SMALL, "Taps land in the wrong place?", RED, Paper::Middle);
  paper_.hot(AIM, 40, 207, 240, 33);
}

void Menu::codes() {
  bool first = page_ == PageCode;
  head(first ? "1. Open the page" : "2. Connect");
  paper_.box(CODE_X, CODE_Y, CODE, CODE, 10, WHITE);
  static const char* const TELL[2][6] = { { "Scan it with", "the camera.", "Then Share,", "Add to Home", "Screen, and", "open it there." }, { "In Tinyou on", "the phone, tap", "Scan the code.", "It works once,", "for 3 minutes.", "" } };
  for (int i = 0; i < 6; i++) paper_.text(200, 62 + i * 20, PLAIN, TELL[!first][i], INK, Paper::Left, 118);
  if (first) button(ONWARD, 200, 188, 110, "Next");
}

void Menu::remove() {
  head("Remove a phone");
  for (int i = 0; i < LIST && here(i) < facts.awayPhones; i++) {
    int y = ROW_Y + i * ROW_STEP;
    char s[32];
    snprintf(s, sizeof s, chosen_ == here(i) + 1 ? "Tap again to remove" : here(i) == facts.helper ? "Discord" : "Phone %d", here(i) + 1);
    paper_.box(6, y, facts.awayPhones > LIST ? 268 : 308, ROW_H, 12, chosen_ == here(i) + 1 ? PINK : CARD);
    icon("📱", 28, y + 22);
    paper_.text(52, y + 22, PLAIN, s, chosen_ == here(i) + 1 ? RED : INK);
    paper_.hot(ROW + i, 0, y - 2, 274, ROW_STEP);
  }
  rows(facts.awayPhones);
}

void Menu::listening() {
  head("Now playing");
  if (!*facts.song) return empty("It is quiet now", "The music stopped");
  paper_.box(12, 48, 296, 132, 16, CARD);
  if (*facts.songLink) paper_.box(SONG_X, SONG_Y, SONG, SONG, 10, WHITE);
  int wide = *facts.songLink ? 150 : 276, f = BIG;
  static const int STEP[] = { 17, 20, 25 }, MOST[] = { 4, 4, 2 };
  char t[96];
  snprintf(t, sizeof t, "%s", facts.song);
  while (f > SMALL && flow(t, f, 0, 0, wide, STEP[f], false) > MOST[f]) f--;
  for (size_t n = strlen(t); n > 4 && flow(t, f, 0, 0, wide, STEP[f], false) > MOST[f];) strcpy(t + --n - 3, "...");
  int lines = flow(t, f, 22, 68, wide, STEP[f], true);
  paper_.text(22, 72 + lines * STEP[f], SMALL, facts.singer, SOFT, Paper::Left, wide);
  paper_.text(22, 166, SMALL, *facts.songLink ? "Scan: open in Spotify" : "On Spotify", GREEN, Paper::Left, wide);
  char s[48];
  snprintf(s, sizeof s, "Tell %s you like it", l_.her);
  button(LIKE, 12, 188, 296, s);
}

static const char* const NOTE[] = { "...####", "...####", "...#..#", "...#..#", "...#...", "...#...", ".###...", "####...", "####...", ".##...." };

int Menu::ribbon(uint8_t* to, int w, int h, const char* say) const {                       // a note, then the title and who sings
  char s[160];
  snprintf(s, sizeof s, !say && *facts.singer ? "%s \xC2\xB7 %s" : "%s", say ? say : facts.song, facts.singer);
  if (!to) return 26 + paper_.stamp(SMALL, s, RIBBON - 36) + 10;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {               // round ends
    int r = h / 2, dx = x < r ? r - x : x >= w - r ? x - (w - r - 1) : 0, dy = y < r ? r - y : y - r + 1;
    Player::poke(to + y * w + x, dx && dx * dx + dy * dy > r * r + r ? 0 : 1);
  }
  if (!say) for (int y = 0; y < 10; y++) for (int x = 0; x < 7; x++) if (NOTE[y][x] == '#') Player::poke(to + (y + (h - 10) / 2) * w + x + 11, 17);
  return 26 + paper_.stamp(SMALL, s, RIBBON - 36, to, w, h, 26) + 10;
}

const uint16_t* Menu::ribbonColors() {                                    // see Paper::stamp()
  static uint16_t c[18];
  for (int i = 1; i < 17; i++) c[i] = Paper::rgb(255 + (59 - 255) * (i - 1) / 15, 250 + (36 - 250) * (i - 1) / 15, 240 + (23 - 240) * (i - 1) / 15);
  c[17] = RED;
  return c;
}

void Menu::disc(uint8_t* to, const uint8_t* cover) {                      // a light ring with the cover in it, or a note
  const int C = Player::COVER, EDGE_ = (DISC - C) / 2;
  for (int y = 0; y < DISC; y++) for (int x = 0; x < DISC; x++) {
    int dx = 2 * x - DISC + 1, dy = 2 * y - DISC + 1, far = dx * dx + dy * dy, cx = x - EDGE_, cy = y - EDGE_, v = far > DISC * DISC ? 0 : 17;
    if (v && cover && far <= C * C) v = 1 + (cover[(cy * C + cx) / 2] >> (cx & 1 ? 0 : 4) & 15);
    int nx = x - (DISC - 14) / 2, ny = y - (DISC - 20) / 2;
    if (!cover && nx >= 0 && nx < 14 && ny >= 0 && ny < 20 && NOTE[ny / 2][nx / 2] == '#') v = 1;
    Player::poke(to + y * DISC + x, v);
  }
}

const uint16_t* Menu::discColors(const uint8_t* colors) {                 // 16 of them, two bytes each; or none for the note
  static uint16_t c[18];
  for (int i = 0; i < 16; i++) c[i + 1] = colors ? colors[2 * i] << 8 | colors[2 * i + 1] : RED;
  c[17] = CARD;
  return c;
}

bool Menu::draw(RowSink& out) {
  if (top_ >= low_) return false;
  paper_.clear(WALL);
  switch (page_) {
    case Start: start(); break;
    case Messages: messages(); break;
    case Message1: message(); break;
    case Sent: sentPage(); break;
    case Calendar: calendar(); break;
    case Month: month(); break;
    case Reminders: reminders(); break;
    case Wifi: wifi(); break;
    case Keys: case Write: keys(); break;
    case Phones: phones(); break;
    case PageCode: case KeyCode: codes(); break;
    case Remove: remove(); break;
    case OneDay: oneDay(); break;
    case Pick: pick(); break;
    case Form: form(); break;
    case Due: due(); break;
    case Erase: erase(); break;
    case Listening: listening(); break;
  }
  paper_.draw(out, top_, low_);
  top_ = low_ = 0;
  return true;
}

void Menu::tap(int x, int y, uint32_t now) {
  touched_ = now;
  int id = paper_.at(x, y);
  if (id < 0) return;
  if (id >= READY) { strcpy(draft_.text, READYMADE[id - READY].words); if (editing_ < 0) draft_.repeat = READYMADE[id - READY].repeat; go(Form); return; }
  if (id >= DAY) {
    struct tm d = split(facts.now);
    int32_t first = today() - (d.tm_mday - 1);
    for (int i = 0; i < month_; i++) { struct tm f = split(first * 86400LL); int k = f.tm_mon; first += 28; while (split(first * 86400LL).tm_mon == k) first++; }
    day_ = first + id - DAY;
    go(OneDay);
    return;
  }
  if (id >= KEYS) {
    size_t n = strlen(typed_);
    if (n < (size_t)limit()) { typed_[n] = id - KEYS; typed_[n + 1] = 0; }
    if (keys_ == 1) { keys_ = 0; changed(); } else { top_ = 0; low_ = n + 1 == 8 || !n || typed_[0] == ' ' ? Paper::H : 50; }     // one capital, then small letters again
    return;
  }
  if (id >= TILE) {
    static const Page TO[] = { Messages, Start, Calendar, Reminders, Wifi, Phones };
    if (id == TILE + 1) ask(Say); else go(TO[id - TILE]);
    return;
  }
  if (id >= ROW) {
    int i = id - ROW;
    if (page_ == Messages) { if (here(i) < log_.count()) { show(log_.newest(here(i))); go(Message1); } }
    else if (page_ == Message1) ask(Reply, Talk::fitting(l_.talk, Talk::after(l_.talk, open_.id), turn_, facts.now ? facts.now / 3600 % 24 : -1)[i]);
    else if (page_ == Reminders) { if (shown_[i] < 0) edit(-1 - shown_[i]); else ask(Tick, nullptr, shown_[i]); }
    else if (page_ == Calendar || page_ == OneDay) { if (shown_[i] >= 0) edit(shown_[i]); }
    else if (page_ == Remove) { if (chosen_ == here(i) + 1) { int which = here(i); go(Phones); ask(DropPhone, nullptr, which); } else { chosen_ = here(i) + 1; changed(); } }
    else if (page_ == Wifi && here(i) < facts.near) { strcpy(pick_, facts.nearName[here(i)]); go(Keys); }
    return;
  }
  size_t n = strlen(typed_);
  switch (id) {
    case BACK:
      if (page_ == OneDay) {                                              // to the month of that day
        struct tm a = split(facts.now), b = split(day_ * 86400LL);
        go(Month);
        month_ = (b.tm_year - a.tm_year) * 12 + b.tm_mon - a.tm_mon;
        if (month_ < 0 || month_ > 11) month_ = 0;
        break;
      }
      go(page_ == Pick ? draft_.text[0] ? Form : home_ : page_ == Form ? home_ : page_ == Write ? from_ : page_ == Message1 ? Messages : page_ == Month ? Calendar : page_ == Keys ? Wifi : page_ == PageCode || page_ == Remove ? Phones : page_ == KeyCode ? PageCode : Start); break;
    case CLOSE: ask(Close); break;
    case UP: first_ -= page_ == Wifi ? 3 : LIST; changed(); break;
    case DOWN: first_ += page_ == Wifi ? 3 : LIST; changed(); break;
    case MORE: turn_++; changed(); break;
    case PLAY: ask(Play, open_.id); break;
    case MONTH: go(Month); break;
    case PREV: month_--; changed(); break;
    case NEXT: month_++; changed(); break;
    case LEAVE: if (chosen_) { chosen_ = 0; ask(Leave); } else chosen_ = 1; changed(); break;
    case WIPE: if (chosen_) ask(EraseAll); else { chosen_ = 1; changed(); } break;
    case LOOK: facts.near = -1; first_ = 0; ask(Look); changed(); break;
    case ADD: if (facts.away == AwayOn) go(PageCode); else ask(AddPhone); break;
    case HOME_ONLY: ask(AddPhone); break;
    case SOME: go(Remove); break;
    case ONWARD: go(KeyCode); break;
    case AIM: ask(Aim); break;
    case SHIFT: keys_ ^= 1; changed(); break;
    case SYMBOLS: keys_ = keys_ < 2 ? 2 : 0; changed(); break;
    case SPACE: if (n < (size_t)limit()) { typed_[n] = ' '; typed_[n + 1] = 0; } changed(); break;
    case ERASE: if (n) typed_[n - 1] = 0; if (page_ == Write && n > 1) { top_ = 0; low_ = 50; } else changed(); break;
    case WRITE: from_ = page_; go(Write); keys_ = 1; break;
    case SEND:
      if (strspn(typed_, " ") == n) break;
      if (noting()) { strcpy(draft_.text, typed_ + strspn(typed_, " ")); go(Form); } else ask(Send, nullptr, from_ == Message1);
      break;
    case LIKE: {
      if (!*facts.song) break;
      int k = snprintf(typed_, sizeof typed_, "\xE2\x9D\xA4 I like this song: %s", facts.song);
      if (k > LETTERS) { k = LETTERS; while (k && (typed_[k - 1] & 0xC0) == 0x80) k--; if (k && (uint8_t)typed_[k - 1] >= 0xC0) k--; typed_[k] = 0; }
      ask(Send);
      break;
    }
    case NEW: add(page_ == OneDay ? day_ : today()); break;
    case WORDS:
      if (page_ == Form) { go(Pick); break; }
      from_ = Pick;
      go(Write);
      keys_ = 1;
      break;
    case LESS: step(-60); break;
    case FURTHER: step(60); break;
    case EARLIER: step(draft_.minute % 60 ? -5 : 55); break;              // the minutes go round without touching the hour
    case LATER: step(draft_.minute % 60 < 55 ? 5 : -55); break;
    case OFTEN: case OFTEN + 1: case OFTEN + 2: draft_.repeat = id - OFTEN; step(0); break;
    case SAVE:
      if (draft_.repeat == Diary::Once && draft_.day * 1440LL + draft_.minute <= facts.now / 60) { hint_ = "That time is over"; changed(); } else ask(Keep, nullptr, editing_);
      break;
    case DROP: if (chosen_) { int i = editing_; go(home_); ask(Drop, nullptr, i); } else { chosen_ = 1; changed(); } break;
    case DONE: case SNOOZE: ask(id == DONE ? Done : Later, nullptr, editing_); break;
    case JOIN: if (!n || n >= 8) ask(Join); break;
  }
}
