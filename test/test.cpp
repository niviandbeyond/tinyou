#include <map>
// Desktop test of the parts that do not need the board.   sh test/run.sh FRAMES_DIR
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <set>
#include <string>
#include <vector>
#include "../board/Tinyou/assets.h"
#include "../board/Tinyou/config.h"
#include "../board/Tinyou/src/tinypeople/Diary.h"
#include "../board/Tinyou/src/tinypeople/Message.h"
#include "../board/Tinyou/src/tinypeople/Plan.h"
#include "../board/Tinyou/festivals.h"
#include "../board/Tinyou/src/tinypeople/Player.h"
#include "../board/Tinyou/src/tinypeople/TouchMap.h"
#include "../board/Tinyou/font.h"
#include "../board/Tinyou/src/tinypeople/Menu.h"

static int bad = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { bad++; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

struct Panel : RowSink {
  uint16_t px[240][320] = {};
  int x = 0, y = 0, end = 0, rows = 0, worst = 0, sent = 0;
  bool ok = true;
  void window(int x_, int y_, int w, int h) override { ok &= y == end && x_ >= 0 && y_ >= 0 && x_ + w <= 320 && y_ + h <= 240; x = x_; y = y_; end = y_ + h; sent = w * h; if (sent > worst) worst = sent; }
  void row(const uint16_t* p, int w) override { if (y < 240) memcpy(&px[y][x], p, w * 2); else ok = false; y++; }
};

static std::vector<uint8_t> load(const std::string& f) {
  std::vector<uint8_t> v(320 * 240 * 3); FILE* h = fopen(f.c_str(), "rb");
  if (!h || fread(v.data(), 1, v.size(), h) != v.size()) { printf("cannot read %s\n", f.c_str()); exit(2); }
  fclose(h); return v;
}

static void pictures(const std::string& dir) {  // what the board draws, against what was rendered
  static Panel panel; Player player(CHARACTER); double worst = 99; std::string at;
  for (int c = 0; c < CHARACTER.clipCount; c++) {
    if (!strncmp(CHARACTER.clips[c].name, "card-", 5)) { CHECK(player.show(c, 0, panel)); continue; }
    for (int f = 0; f < CHARACTER.clips[c].count; f++) {
      CHECK(player.show(c, f, panel)); CHECK(panel.ok && panel.y == panel.end);
      if (CHARACTER.clips[c].sign >= 0 && f != 8) continue;          // a sign has one rendered picture, when it is fully open
      char n[64]; snprintf(n, sizeof n, "/%s_%03d.rgb", CHARACTER.clips[c].name, f); auto want = load(dir + n); double e = 0;
      const TpFrame& fr = CHARACTER.frames[CHARACTER.clips[c].first + f]; bool icon = !strncmp(CHARACTER.clips[c].name, "icon-", 5);      // icons are drawn on a card, not in the room
      for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) {
        if (icon && (x < fr.x || x >= fr.x + fr.w || y < fr.y || y >= fr.y + fr.h || (panel.px[y][x] == CHARACTER.background[y * 320 + x]))) continue;
        int p = panel.px[y][x], got[3] = { (p >> 11) * 255 / 31, (p >> 5 & 63) * 255 / 63, (p & 31) * 255 / 31 };
        for (int i = 0; i < 3; i++) { double d = got[i] - want[(y * 320 + x) * 3 + i]; e += d * d; }
      }
      double psnr = 10 * log10(255 * 255 / (e / (320 * 240 * 3) + 1e-9)); if (psnr < worst) { worst = psnr; at = n; }
    }
  }
  printf("pictures: worst likeness %.1f dB at %s, largest update %d pixels\n", worst, at.c_str(), panel.worst);
  CHECK(worst > 30);
}

struct Sim {
  Brain b; uint32_t t; std::string seen;
  Sim(uint32_t t0 = 5000) : b(CHARACTER, ACTIONS, sizeof ACTIONS / sizeof ACTIONS[0]), t(t0) { b.begin(t); }
  const char* now() { return CHARACTER.clips[b.clip()].name; }
  void run(int ms) { std::string last; for (int i = 0; i < ms; i += 7) { t += 7; b.update(t); CHECK(b.frame() >= 0 && b.frame() < CHARACTER.clips[b.clip()].count); if (last != now()) { last = now(); seen += last + " "; } } }
  bool until(const char* c, int ms) { for (int i = 0; i < ms; i += 7) { if (!strcmp(now(), c)) return true; t += 7; b.update(t); } return false; }
};

static void rules() {
  { Sim s; CHECK(s.b.ready()); CHECK(s.b.arriving()); s.b.tap(s.t); CHECK(s.b.arriving()); CHECK(s.until("idle", 6000)); }
  { Sim s; s.until("idle", 6000); s.b.tap(s.t); CHECK(!strcmp(s.now(), "fall")); CHECK(s.until("idle", 5000)); }
  { Sim s; s.until("idle", 6000); for (int i = 0; i < 3; i++) { s.b.tap(s.t); s.run(700); } CHECK(s.until("sulk", 5000)); CHECK(s.until("idle", 6000)); }
  { Sim s; s.until("idle", 6000); s.b.rub(true, s.t); s.run(3000); CHECK(!strcmp(s.now(), "giggle")); s.b.rub(false, s.t); CHECK(s.until("idle", 4000)); }
  { Sim s; s.until("idle", 6000); for (int i = 0; i < 3; i++) { s.b.tap(s.t); s.run(50); } s.until("sulk", 6000); s.run(500); s.b.rub(true, s.t); CHECK(!strcmp(s.now(), "giggle")); }
  for (auto& a : ACTIONS) { Sim s; s.until("idle", 6000); CHECK(s.b.act(a.id, s.t) == Brain::Ok); CHECK(s.until(a.clip, 5000)); }
  { Sim s; CHECK(s.b.act("nonsense", s.t) == Brain::Unknown); CHECK(s.b.act("", s.t) == Brain::Unknown); for (int i = 0; i < 3; i++) CHECK(s.b.act("wave", s.t) == Brain::Ok); CHECK(s.b.act("wave", s.t) == Brain::Busy); }
  { Sim s; s.until("idle", 6000); s.b.act("knock", s.t); s.until("knock", 3000); CHECK(s.b.knocking()); s.run(4000); CHECK(s.b.knocking()); s.b.tap(s.t); CHECK(s.b.answers() == 1 && !s.b.knocking()); CHECK(s.until("hug", 4000)); }
  { Sim s; s.until("idle", 6000); s.b.act("knock", s.t); s.until("knock", 3000); s.run(40000); CHECK(!s.b.knocking() && !strcmp(s.now(), "idle") && s.b.answers() == 0); }
  { Sim s; CHECK(!s.until("sleepIn", 590000)); CHECK(s.until("sleep", 30000)); CHECK(s.b.asleep()); s.run(20000); CHECK(s.b.asleep()); s.b.tap(s.t); CHECK(!strcmp(s.now(), "wake")); CHECK(s.until("idle", 4000)); }
  { Sim s; s.until("idle", 6000); s.b.act("sleep", s.t); s.until("sleep", 6000); s.b.act("kiss", s.t); CHECK(s.until("wake", 5000)); CHECK(s.until("kiss", 5000)); }
  { Sim s(0xFFFFFFFFu - 9000); s.run(30000); CHECK(!strcmp(s.now(), "idle")); s.b.tap(s.t); CHECK(!strcmp(s.now(), "fall")); }   // the clock wraps after 49 days
  { Sim s; s.run(1000); CHECK(s.b.actNow(BOOT_ACTION, s.t) && !strcmp(s.now(), "love")); s.run(3000); CHECK(s.b.actNow(BOOT_ACTION, s.t) && s.b.frame() == 0); CHECK(s.until("idle", 7000)); CHECK(!s.b.actNow("nonsense", s.t)); }
  { Sim s; s.until("idle", 6000); s.b.act("sleep", s.t); s.until("sleep", 6000); s.b.actNow("love", s.t); CHECK(!s.b.asleep()); CHECK(s.until("idle", 7000)); s.b.act("knock", s.t); s.until("knock", 3000); s.b.act("kiss", s.t); s.b.actNow("love", s.t); CHECK(!s.b.knocking() && s.until("idle", 7000)); }
  { Sim s; s.until("idle", 6000); for (auto a : { "wave", "sleep", "kiss" }) { s.b.act(a, s.t); s.run(8000); } s.run(60000);                     // nobody looks
    CHECK(s.b.missed() == 3 && !strcmp(s.b.missedId(0), "wave")); s.seen = ""; s.b.tap(s.t); CHECK(s.b.missed() == 0); s.run(30000);
    CHECK(s.seen.find("wave ") < s.seen.find("sleepIn ") && s.seen.find("sleepIn ") < s.seen.find("wake ") && s.seen.find("wake ") < s.seen.find("kiss ") && s.seen.find("fall") == std::string::npos); CHECK(!strcmp(s.now(), "idle")); }
  { Sim s; s.until("idle", 6000); s.b.act("love", s.t); s.until("love", 3000); s.run(500); s.b.tap(s.t); s.seen = ""; s.run(20000); CHECK(s.b.missed() == 0 && s.seen == "love idle "); }   // watched live, not repeated
  { Sim s; s.until("idle", 6000); s.b.act("wave", s.t); s.run(9000); s.b.act("love", s.t); s.until("love", 3000); s.b.tap(s.t); s.seen = ""; s.run(20000); CHECK(s.seen == "love wave idle "); }
  { Sim s; s.until("idle", 6000); for (int i = 0; i < 14; i++) { s.b.act(i < 4 ? "wave" : "water", s.t); s.run(9000); } CHECK(s.b.missed() == 10 && !strcmp(s.b.missedId(0), "water")); }
  { Sim s; CHECK(s.b.keep("hug") && !s.b.keep("gone") && s.b.missed() == 1); s.until("idle", 6000); s.b.tap(s.t); CHECK(!strcmp(s.now(), "hug")); }
  { Sim s; s.until("idle", 6000); s.b.act("knock", s.t); s.until("knock", 3000); s.run(40000); CHECK(s.b.missed() == 1); s.b.tap(s.t); s.seen = ""; s.run(10000); CHECK(s.seen == "knock idle "); }
  { Sim s; s.until("idle", 6000); s.b.setDay(Day::Work, s.t); CHECK(s.until("work", 30000)); s.run(700000); CHECK(!strcmp(s.now(), "work"));      // never dozes off at work
    CHECK(s.b.remind("lunch", s.t)); CHECK(!strcmp(s.now(), "lunch")); CHECK(!s.b.remind("water", s.t)); CHECK(s.until("work", 9000)); CHECK(s.b.missed() == 0);
    s.b.act("kiss", s.t); s.run(100); CHECK(!strcmp(s.now(), "kiss")); s.run(60000); CHECK(!strcmp(s.now(), "work") && s.b.missed() == 1); s.b.tap(s.t); CHECK(!strcmp(s.now(), "kiss"));
    CHECK(s.until("work", 40000)); s.b.tap(s.t); CHECK(!strcmp(s.now(), "fall")); CHECK(s.until("work", 40000)); s.b.setDay(Day::Free, s.t); CHECK(!strcmp(s.now(), "idle"));
    s.b.setDay(Day::Night, s.t); CHECK(s.until("sleep", 80000)); CHECK(!s.b.remind("water", s.t)); s.b.act("love", s.t); CHECK(s.until("love", 9000)); s.run(90000); CHECK(!strcmp(s.now(), "sleep") && s.b.missed() == 1);
    s.b.setDay(Day::Free, s.t); CHECK(s.until("wake", 5000)); CHECK(s.until("idle", 5000)); s.run(60000); CHECK(!strcmp(s.now(), "idle")); }
  { Sim s; s.until("idle", 6000); CHECK(s.b.remind("birthday", s.t) && !strcmp(s.now(), "birthday")); CHECK(s.until("idle", 5000)); CHECK(!s.b.remind("nonsense", s.t)); }
  srand(7); Sim s; std::set<std::string> all;                    // three hours of random play must never get stuck
  for (int i = 0; i < 40000; i++) { if (i % 400 < 150) { s.t += 270; s.b.update(s.t); all.insert(s.now()); continue; } int r = rand() % 60; if (r < 3) s.b.tap(s.t); else if (r == 4) s.b.rub(rand() % 2, s.t); else if (r == 9 && !(i % 50)) s.b.setDay((Day)(rand() % 3), s.t); else if (r < 8) s.b.act(ACTIONS[rand() % (sizeof ACTIONS / sizeof ACTIONS[0])].id, s.t); s.t += rand() % 540; s.b.update(s.t); CHECK(s.b.frame() < CHARACTER.clips[s.b.clip()].count); all.insert(s.now()); }
  CHECK(all.size() == 20 + TALK_ANSWERS);
}

static void messages() {
  Message m; char b[40];
  CHECK(readMessage("v=1&do=hug", m) && m.version == 1 && !strcmp(m.action, "hug"));
  CHECK(readMessage("v=2&new=thing&do=kiss", m) && m.version == 2 && !strcmp(m.action, "kiss"));
  for (const char* x : { "", "hug", "v=1", "do=hug", "v=0&do=hug", "v=&do=hug", "v=1x&do=hug", "v=1&do=", "v=1&do=Hug", "v=1&do=a b", "v=1&do=../x", "v=1&do=<b>", "v=1&do=aaaaaaaaaaaaaaaa", "v=9999&do=hug" }) CHECK(!readMessage(x, m));
  CHECK(!readMessage(nullptr, m)); CHECK(!readMessage(std::string(5000, 'a').c_str(), m));
  readMessage("v=1&do=hug", m); CHECK(writeMessage(m, b, sizeof b) == 10 && !strcmp(b, "v=1&do=hug")); CHECK(writeMessage(m, b, 5) == 0);
  CHECK(readMessage("v=1&do=text&t=Home%20by%206%3F%20%F0%9F%98%98", m) && !strcmp(m.action, "text") && !strcmp(m.text, "Home by 6? \xF0\x9F\x98\x98")); CHECK(readMessage("v=1&t=x&do=hug", m) && !m.text[0]);
  for (const char* x : { "v=1&do=text", "v=1&do=text&t=", "v=1&do=text&t=%20%20", "v=1&do=text&t=a%0Ab", "v=1&do=text&t=%00", "v=1&do=text&t=%C0%80", "v=1&do=text&t=%F0%9F%98", "v=1&do=text&t=%E0%80", "v=1&do=text&t=%98", "v=1&do=text&t=%4", "v=1&do=text&t=%zz", "v=1&do=text&t=%FF" }) CHECK(!readMessage(x, m) && !m.text[0]);
  CHECK(readMessage(("v=1&do=text&t=" + std::string(160, 'a')).c_str(), m) && strlen(m.text) == 160); CHECK(!readMessage(("v=1&do=text&t=" + std::string(161, 'a')).c_str(), m));
  { char o[600]; std::string all; for (int c = 32; c < 127; c++) all += (char)c; CHECK(writeWords(all.c_str(), o, sizeof o) == strlen(o) && !strpbrk(o, "&= \"'<")); CHECK(readMessage((std::string("v=1&do=text&t=") + o).c_str(), m) && all == m.text); CHECK(!writeWords(all.c_str(), o, 50) && !*o); }
  srand(3); for (int i = 0; i < 200000; i++) { char r[48]; int n = rand() % 47; for (int k = 0; k < n; k++) r[k] = "v=1&do-hug09\xff%"[rand() % 15]; r[n] = 0; if (readMessage(r, m)) CHECK(strlen(m.action) > 0 && strlen(m.action) < 16); }
}

static int64_t at(int y, int m, int d, int h, int min) { struct tm t = {}; t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = min; return timegm(&t); }

static std::string three(const char* const* r) { return std::string(r[0]) + " " + r[1] + " " + r[2] + " more write "; }
static const uint16_t MOON[] = { 408, 327 };
static const Festival DATES[] = {
  { "newyear", "newyear-eve", "", "", Festival::Date, 1, 1, 0, 0, true, 1, 0, 0, nullptr }, { "moon", "moon-eve", "", "", Festival::List, 0, 0, 0, 0, false, 0, 2027, 2, MOON },
  { "first", "first-eve", "", "", Festival::Date, 1, 14, 0, 0, false, 0, 0, 0, nullptr }, { "second", "second-eve", "", "", Festival::Date, 1, 15, 0, 0, false, 0, 0, 0, nullptr },
  { "friday", nullptr, "", "", Festival::Easter, 0, 0, 0, -2, true, 0, 0, 0, nullptr }, { "labour", nullptr, "", "", Festival::Weekday, 9, 1, 1, 0, true, 0, 0, 0, nullptr },
  { "bridge", nullptr, "", "", Festival::Weekday, 5, 1, 5, -3, true, 0, 0, 0, nullptr }, { "christmas", "christmas-eve", "", "", Festival::Date, 12, 25, 0, 0, true, 2, 0, 0, nullptr }, { "boxing", nullptr, "", "", Festival::Date, 12, 26, 0, 0, true, 2, 0, 0, nullptr } };
static const char* const DAY = "work=0900-1700&days=12345&night=2200-0700&wish=1&r=0800breakfast&r=1030water&r=1230lunch&r=1500water&r=1730water";

static void plans() {
  static Plan p(DATES, sizeof DATES / sizeof DATES[0]); static char b[Plan::TEXT]; auto due = [&](int64_t t) { const char* s = p.dueAt(t); return std::string(s ? s : "-"); };
  CHECK(p.read(FIRST_PLAN)); CHECK(p.read(DAY)); CHECK(p.write(b, sizeof b) && !strcmp(b, DAY)); CHECK(!p.write(b, 40));
  CHECK(p.dayAt(at(2026, 12, 29, 9, 0)) == Day::Work && p.dayAt(at(2026, 12, 29, 8, 59)) == Day::Free && p.dayAt(at(2026, 12, 29, 17, 0)) == Day::Free);
  CHECK(p.dayAt(at(2026, 12, 27, 12, 0)) == Day::Free && p.dayAt(at(2027, 1, 1, 16, 59)) == Day::Free && p.dayAt(at(2027, 1, 4, 16, 59)) == Day::Work && p.dayAt(at(2027, 1, 2, 12, 0)) == Day::Free);
  CHECK(p.dayAt(at(2026, 12, 27, 22, 0)) == Day::Night && p.dayAt(at(2026, 12, 28, 6, 59)) == Day::Night && p.dayAt(at(2026, 12, 28, 7, 0)) == Day::Free && p.dayAt(at(2026, 12, 27, 21, 59)) == Day::Free);
  CHECK(due(at(2026, 12, 28, 12, 30)) == "lunch" && due(at(2026, 12, 28, 12, 31)) == "-" && due(at(2026, 12, 28, 12, 5)) == "-");
  CHECK(p.read("work=0900-0900&days=&night=0000-0000&d=0314birthday~A%20B&d=0314special~&d=0229anniversary~x&later=1"));
  CHECK(p.dayAt(at(2026, 12, 28, 9, 0)) == Day::Free && p.dayAt(at(2026, 12, 28, 0, 0)) == Day::Free);
  CHECK(due(at(2027, 3, 14, 8, 5)) == "birthday" && due(at(2027, 3, 14, 9, 5)) == "special" && due(at(2027, 3, 14, 9, 6)) == "-" && due(at(2027, 3, 15, 8, 5)) == "-");
  CHECK(due(at(2027, 2, 28, 8, 5)) == "anniversary" && due(at(2028, 2, 28, 8, 5)) == "-" && due(at(2028, 2, 29, 8, 5)) == "anniversary");
  CHECK(p.read(DAY)); CHECK(due(at(2026, 12, 31, 18, 5)) == "newyear-eve" && due(at(2026, 12, 31, 17, 5)) == "-" && due(at(2027, 1, 1, 9, 5)) == "newyear" && due(at(2031, 1, 1, 9, 5)) == "newyear");
  CHECK(due(at(2027, 4, 8, 9, 5)) == "moon" && due(at(2027, 4, 7, 9, 5)) == "-" && due(at(2027, 4, 7, 20, 5)) == "moon-eve" && due(at(2028, 3, 27, 9, 5)) == "moon" && due(at(2028, 4, 8, 9, 5)) == "-" && due(at(2029, 4, 8, 9, 5)) == "-");
  CHECK(due(at(2027, 1, 14, 9, 5)) == "first" && due(at(2027, 1, 14, 18, 5)) == "second-eve" && due(at(2027, 12, 25, 8, 5)) == "christmas");
  CHECK(p.read("wish=0")); CHECK(due(at(2027, 4, 8, 9, 5)) == "-" && due(at(2027, 4, 7, 20, 5)) == "-"); CHECK(!p.read("wish=2") && !p.read("wish="));
  CHECK(p.read("d=0101special~")); { std::set<std::string> seen; for (int h = 0; h < 24; h++) seen.insert(due(at(2027, 1, 1, h, 5))); CHECK(seen.count("special") && seen.count("newyear")); }
  for (auto& f : FESTIVALS) { CHECK(strlen(f.id) < 12); if (f.eve) CHECK(CHARACTER.find(f.id) >= 0 && CHARACTER.find(f.eve) >= 0); } CHECK(CHARACTER.find("dayoff") >= 0 && CHARACTER.find("dayoff-eve") >= 0);
  std::string before = (p.write(b, sizeof b), b), many = "days=1"; for (int i = 0; i < 17; i++) many += "&d=0101special~";
  for (const char* x : { "", "work", "work=9-17", "work=2400-0100", "work=0960-1700", "days=7", "r=0800", "r=0800BAD", "r=800water", "d=0230special~", "d=1301special~", "d=0100special~", "d=0101special~<b>", "d=0101~x", "d=01", many.c_str() }) CHECK(!p.read(x));
  CHECK(!p.read(std::string(5000, 'd').c_str())); CHECK(!p.read(("d=0101special~" + std::string(73, 'a')).c_str())); p.write(b, sizeof b); CHECK(before == b);       // a bad plan changes nothing
  many = "work=0900-1700&days=0123456&night=2200-0700&wish=1"; for (int i = 0; i < 12; i++) many += "&r=0800anniversary"; for (int i = 0; i < 16; i++) many += "&d=1231anniversary~" + std::string(72, 'z'); for (int i = 0; i < 24; i++) many += "&f=abcdefghijklmno~20271231";
  CHECK(p.read(many.c_str()) && p.write(b, sizeof b) == many.size());
  srand(5); for (int i = 0; i < 200000; i++) { std::string r = FIRST_PLAN; for (int k = rand() % 4; k >= 0; k--) r[rand() % r.size()] = "0~&=-dr9%\xff"[rand() % 10]; p.read(r.substr(0, rand() % (r.size() + 1)).c_str()); }
}

static void holidays() {                                    // the rules, against calendars
  static Plan p(DATES, sizeof DATES / sizeof DATES[0]); static char b[4096]; static Plan::Coming c[48]; auto due = [&](int64_t t) { const char* s = p.dueAt(t); return std::string(s ? s : "-"); };
  auto off = [&](int y, int m, int d) { return p.dayAt(at(y, m, d, 12, 0)) == Day::Free; };
  CHECK(p.read("work=0900-1700&days=0123456&night=2200-0700"));
  std::set<int> all; for (int64_t d = at(2027, 1, 1, 12, 0); d < at(2028, 1, 1, 0, 0); d += 86400) if (p.dayAt(d) == Day::Free) { time_t t = d; struct tm x; gmtime_r(&t, &x); all.insert((x.tm_mon + 1) * 100 + x.tm_mday); }
  CHECK((all == std::set<int>{ 101, 326, 528, 906, 1225, 1226, 1227, 1228 }));
  CHECK(off(2028, 1, 1) && off(2028, 1, 3) && !off(2028, 1, 2) && !off(2028, 1, 4) && off(2028, 9, 4) && off(2028, 4, 14) && off(2028, 5, 26) && !off(2028, 12, 27)); CHECK(off(2026, 12, 28) && !off(2026, 12, 27) && !off(2026, 12, 29));
  CHECK(off(2023, 1, 2) && off(2022, 12, 27) && off(2022, 12, 26) && off(2023, 5, 26) && off(2024, 5, 24) && off(2022, 5, 27) && off(2026, 5, 22));
  const int easter[][3] = { { 2024, 3, 29 }, { 2025, 4, 18 }, { 2026, 4, 3 }, { 2029, 3, 30 }, { 2030, 4, 19 }, { 2035, 3, 23 }, { 2038, 4, 23 } }; for (auto& e : easter) CHECK(off(e[0], e[1], e[2]) && !off(e[0], e[1], e[2] + 1));
  CHECK(p.read(DAY)); CHECK(due(at(2026, 12, 27, 20, 5)) == "dayoff-eve" && due(at(2026, 12, 28, 9, 5)) == "dayoff" && due(at(2026, 12, 28, 10, 5)) == "-" && due(at(2026, 12, 27, 9, 5)) == "-" && due(at(2027, 1, 3, 20, 5)) == "-");
  // moved, left out and turned off
  CHECK(p.read("days=0123456&work=0900-1700&off=0") && !off(2027, 1, 1)); CHECK(p.write(b, sizeof b) && strstr(b, "&off=0"));
  CHECK(p.read("days=0123456&work=0900-1700&wish=1&f=bridge~20270517&f=moon~20290415&f=first~0&f=christmas~20271220")); CHECK(p.write(b, sizeof b) && strstr(b, "&f=bridge~20270517&f=moon~20290415&f=first~0&f=christmas~20271220") && !strstr(b, "off="));
  CHECK(off(2027, 5, 17) && !off(2027, 5, 28) && off(2028, 5, 26)); CHECK(off(2027, 12, 20) && !off(2027, 12, 25) && !off(2027, 12, 27) && off(2027, 12, 28) && off(2028, 12, 25)); CHECK(due(at(2029, 4, 15, 9, 5)) == "moon" && due(at(2030, 4, 15, 9, 5)) == "-" && due(at(2027, 1, 14, 9, 5)) == "-");
  CHECK(p.festivals(at(2027, 1, 2, 0, 0), b, sizeof b) == strlen(b)); CHECK(strstr(b, "[\"newyear\",\" \",\"2028-01-01\",3]") && strstr(b, "[\"first\",\" \",\"\",9]") && strstr(b, "[\"bridge\",\" \",\"2027-05-17\",6]") && strstr(b, "[\"friday\",\" \",\"2027-03-26\",2]")); CHECK(!p.festivals(at(2027, 1, 2, 0, 0), b, 100));
  CHECK(p.festivals(at(2028, 6, 1, 0, 0), b, sizeof b) && strstr(b, "[\"moon\",\" \",\"2029-04-15\",5]"));
  CHECK(p.read("days=1")); int n = p.coming(at(2027, 12, 1, 0, 0), c, 48); int extras = 0; for (int i = 0; i < n; i++) extras += c[i].extra; CHECK(extras == 3);      // for New Year's Day, Christmas and Boxing Day
  for (const char* x : { "off=2", "f=", "f=moon", "f=moon~", "f=moon~1", "f=~0", "f=moon~20270230", "f=moon~20270229", "f=moon~2027040", "f=MOON~0", "f=moon~19990101" }) CHECK(!p.read(x)); CHECK(p.read("f=moon~20280229"));
  std::string many = "days=1"; for (int i = 0; i < 24; i++) many += "&f=midsummerday~20271231"; CHECK(p.read(many.c_str())); CHECK(!p.read((many + "&f=moon~0").c_str()));
  static Plan real(FESTIVALS, sizeof FESTIVALS / sizeof FESTIVALS[0]); real.read(DAY); size_t most = 0; for (int d = 0; d < 366 * 12; d += 5) { size_t s = real.festivals(at(2026, 12, 27, 0, 0) + d * 86400LL, b, sizeof b); CHECK(s); most = std::max(most, s); } printf("festivals: %d, the list takes %d bytes at most\n", (int)(sizeof FESTIVALS / sizeof FESTIVALS[0]), (int)most);
}

static std::string shown(const Talk& t) { Talk::Piece p[Talk::PIECES]; int n = t.pieces(p); std::string s; for (int i = 0; i < n; i++) s += std::string(p[i].clip) + " "; return s; }

static void talking() {
  const TalkReply* sent; uint32_t t = 1000;
  for (auto& r : TALK_REPLIES) { CHECK(CHARACTER.find((std::string("say-") + r.id).c_str()) >= 0); CHECK(CHARACTER.find(r.does) >= 0); }
  for (auto& a : TALK_AFTER) { bool known = false; for (auto& x : ACTIONS) known |= !strcmp(x.id, a.action); CHECK(known); }
  for (auto& x : ACTIONS) { bool known = false; for (auto& a : TALK_AFTER) known |= !strcmp(x.id, a.action); CHECK(known && strlen(x.id) < 16); }
  Talk k(TALK); k.update(t, false, 12); CHECK(shown(k) == "" && !k.tap(30, 210, t, sent)); k.update(t, true, 12); CHECK(shown(k) == "heart talk menu ");
  CHECK(!k.tap(160, 120, t, sent)); CHECK(!k.tap(160, 220, t, sent)); CHECK(k.tap(30, 208, t, sent) && sent && !strcmp(sent->id, "heart"));                  // the middle is for her
  CHECK(k.tap(290, 208, t, sent) && !sent); CHECK(shown(k) == three(TALK_TIMES[1].reply)); CHECK(!k.answering());
  CHECK(k.tap(276, 150, t, sent) && !sent && shown(k) == "needhug sorry love more write "); k.tap(276, 150, t, sent); CHECK(shown(k) == "miss callu dinner more write "); k.tap(276, 150, t, sent); CHECK(shown(k) == three(TALK_TIMES[1].reply));
  CHECK(k.tap(100, 60, t, sent) && !sent && shown(k) == "heart talk menu ");
  CHECK(k.heard("left", t)); CHECK(!k.heard("nonsense", t)); k.update(t, false, 17); CHECK(shown(k) == ""); k.update(t += 3000, true, 17); CHECK(shown(k) == three(TALK_AFTER[2].reply) && k.answering());
  k.tap(276, 150, t, sent); CHECK(shown(k) == "homewhen shop tea more write "); k.tap(276, 150, t, sent); k.tap(276, 150, t, sent); k.tap(276, 150, t, sent); CHECK(shown(k) == three(TALK_AFTER[2].reply));
  CHECK(k.tap(160, 200, t, sent) && sent && !strcmp(sent->id, "shop")); CHECK(shown(k) == "heart talk menu " && !k.answering()); k.tap(290, 208, t, sent); CHECK(shown(k) == "homewhen shop tea more write "); k.close();
  k.heard("rough", t); k.update(t, true, 2); k.update(t += 46000, true, 2); CHECK(shown(k) == "heart talk menu "); k.tap(290, 208, t, sent); CHECK(shown(k) == "bighug callu cook "  "more write "); k.close();       // closed by itself, still there to answer
  k.update(t += 3 * 3600000 + 1, true, 2); k.tap(290, 208, t, sent); CHECK(shown(k) == "gn miss love more write "); k.close(); k.update(t, true, -1); k.tap(290, 208, t, sent); CHECK(shown(k) == three(TALK_TIMES[1].reply));
  srand(9); for (int i = 0; i < 200000; i++) { int r = rand() % 10; t += rand() % 9000; if (r < 5) { int x = rand() % 320, y = rand() % 240; bool o = k.over(x, y); CHECK(k.tap(x, y, t, sent) == o); } else if (r == 5) k.heard(TALK_AFTER[rand() % TALK.afterCount].action, t); else k.update(t, rand() % 4, rand() % 25 - 1); Talk::Piece p[Talk::PIECES]; int n = k.pieces(p); CHECK(n == 0 || n == 3 || n == 5); }
  // every set of buttons is drawn whole and in memory
  static Panel panel; Player player(CHARACTER);
  for (auto& a : TALK_AFTER) { Player::Top top[3]; for (int i = 0; i < 3; i++) top[i] = { CHARACTER.find((std::string("say-") + a.reply[i]).c_str()), 55 + 105 * i, 202 }; Player::Top all[5] = { top[0], top[1], top[2], { CHARACTER.find("say-more"), 276, 150 }, { CHARACTER.find("say-write"), 44, 150 } };
    CHECK(player.setTop(all, 5)); player.redrawAll(); for (int f = 0; f < 60; f += 7) { CHECK(player.show(CHARACTER.find("idle"), f, panel) && panel.ok && panel.y == panel.end); int left = 0; for (int x = 20; x < 68; x++) left += (panel.px[140][x] >> 11) == 31 && (panel.px[140][x] & 31) > 26; CHECK(left > 30); int cream = 0; for (int x = 10; x < 310; x++) cream += (panel.px[178][x] >> 11) == 31 && (panel.px[178][x] & 31) > 26; CHECK(cream > 200); } }
}

static void touching() {
  const int spot[3][2] = { { 30, 208 }, { 290, 208 }, { 290, 32 } }; srand(4); int wrong = 0;
  for (int turn = 0; turn < 8; turn++) for (int n = 0; n < 200; n++) {                 // every way the panel can be fixed to the screen
    auto raw = [&](int x, int y, int* r) { float u = x / 320.f, v = y / 240.f; if (turn & 1) u = 1 - u; if (turn & 2) v = 1 - v; if (turn & 4) std::swap(u, v); r[0] = 260 + u * 3500 + rand() % 40; r[1] = 300 + v * 3400 + rand() % 40; };
    int r[3][2], q[2], x, y; TouchMap m; CHECK(!m.ready()); for (int i = 0; i < 3; i++) raw(spot[i][0], spot[i][1], r[i]); CHECK(m.learn(r, spot) && m.ready());
    int wx = rand() % 320, wy = rand() % 240; raw(wx, wy, q); m.find(q[0], q[1], x, y); wrong += abs(x - wx) > 8 || abs(y - wy) > 8;
    int same[3][2] = { { r[0][0], r[0][1] }, { r[0][0] + 20, r[0][1] }, { r[2][0], r[2][1] } }; CHECK(!m.learn(same, spot)); int back[3][2] = { { r[0][0], r[0][1] }, { r[1][0], r[1][1] }, { r[0][0], r[0][1] } }; CHECK(!m.learn(back, spot));
  }
  CHECK(wrong == 0);
}

static void feelings() {
  { Sim s; s.until("idle", 6000); uint32_t n = s.b.shown(); s.b.act("rough", s.t); CHECK(s.until("rough", 3000)); CHECK(s.b.shown() == n + 1 && !strcmp(s.b.speaking(), "rough")); s.b.setLow(true, s.t); CHECK(s.until("low", 6000)); CHECK(!s.b.speaking() && s.b.resting());
    s.run(60000); CHECK(!strcmp(s.now(), "low")); s.b.answered(s.t, "rough"); CHECK(s.b.missed() == 0); s.b.setLow(false, s.t); s.b.react("hug", s.t); CHECK(!strcmp(s.now(), "hug")); CHECK(s.until("idle", 6000)); }
  { Sim s; s.until("idle", 6000); s.b.setLow(true, s.t); CHECK(s.until("low", 6000)); s.b.setDay(Day::Work, s.t); s.run(60000); CHECK(!strcmp(s.now(), "low")); s.b.tap(s.t); CHECK(!strcmp(s.now(), "fall")); CHECK(s.until("low", 6000)); s.run(6 * 3600000 + 5000); CHECK(!strcmp(s.now(), "work")); }
  { Sim s; s.until("idle", 6000); s.b.setLow(true, s.t); s.b.setDay(Day::Night, s.t); CHECK(s.until("sleep", 90000)); }
  { Sim s; s.until("idle", 6000); s.b.act("knock", s.t); s.until("knock", 3000); CHECK(!strcmp(s.b.speaking(), "knock")); s.run(5000); CHECK(!strcmp(s.b.speaking(), "knock")); s.b.tap(s.t); CHECK(s.until("hug", 5000)); CHECK(!s.b.speaking()); }
  { Sim s; s.until("idle", 6000); s.b.act("wave", s.t); s.b.act("kiss", s.t); s.run(15000); CHECK(s.b.missed() == 2 && s.b.shown() == 2); s.b.answered(s.t, "love"); CHECK(s.b.missed() == 2); s.b.answered(s.t, "kiss"); CHECK(s.b.missed() == 1 && !strcmp(s.b.missedId(0), "wave")); s.b.tap(s.t); CHECK(!strcmp(s.now(), "wave") && !strcmp(s.b.speaking(), "wave") && s.b.shown() == 3); }
  // nobody has to wait for the end: a tap goes on to the next one, and what was seen is not missed
  { Sim s; s.until("idle", 6000); CHECK(!s.b.skip(s.t)); s.b.act("wave", s.t); s.b.act("kiss", s.t); s.b.keep("text"); s.b.keep("text"); CHECK(s.until("wave", 3000)); CHECK(!s.b.skip(s.t)); s.run(600); CHECK(s.b.skip(s.t) && !strcmp(s.now(), "kiss") && s.b.missed() == 3); s.run(600); CHECK(s.b.skip(s.t) && s.b.resting() && s.b.missed() == 2 && s.b.missed("text") == 2); s.b.forget("text"); CHECK(!s.b.missed());
    s.b.react("forme", s.t); s.run(600); CHECK(s.b.skip(s.t) && s.b.resting() && !s.b.skip(s.t)); s.b.act("knock", s.t); s.until("knock", 3000); s.run(600); CHECK(!s.b.skip(s.t)); }
  { Sim s; s.until("idle", 6000); CHECK(!s.b.react("nonsense", s.t)); s.b.react("sleepIn", s.t); CHECK(s.until("sleep", 5000)); }
}

static void history() {
  static Log g; CHECK(g.count() == 0 && g.load(nullptr, 0)); for (int i = 0; i < 55; i++) g.add(i % 2 ? "love" : "a-very-long-name-indeed", 1000 + i, i % 2);
  CHECK(g.count() == Log::KEEP && g.newest(0).at == 1054 && g.newest(Log::KEEP - 1).at == 1015 && !strcmp(g.newest(1).id, "love") && strlen(g.newest(0).id) == 15 && g.newest(1).mine && !g.newest(0).mine);
  static Log h; CHECK(h.load(g.data(), g.size()) && h.count() == g.count() && !memcmp(h.data(), g.data(), g.size())); CHECK(!h.load(g.data(), g.size() - 1)); std::vector<uint8_t> d((const uint8_t*)g.data(), (const uint8_t*)g.data() + g.size());
  d[24 + 19] = 'x'; CHECK(!h.load(d.data(), d.size())); CHECK(!h.load(std::vector<uint8_t>(24 * 41, 65).data(), 24 * 41)); CHECK(h.count() == Log::KEEP);
  static Log k; for (int i = 0; i < 30; i++) { char w[20]; snprintf(w, 20, "note %d", i); k.add("text", i + 1, i % 2, w); k.add("love", 1000 + i, false); }      // the newest twelve notes stay, whole
  { int typed = 0; for (int i = 0; i < k.count(); i++) { auto& e = k.newest(i); if (e.text) { char w[20]; snprintf(w, 20, "note %d", (int)e.at - 1); CHECK(!strcmp(k.words(e), w) && e.at > 18); typed++; } else CHECK(!*k.words(e) && !strcmp(e.id, "love")); } CHECK(typed == Log::TEXTS); }
  CHECK(!h.load(k.data(), k.size())); CHECK(h.load(k.data(), k.size(), k.typed())); CHECK(!strcmp(h.words(h.newest(1)), "note 29")); k.add("text", 5, false, std::string(400, 'x').c_str()); CHECK(strlen(k.words(k.newest(0))) == Log::TEXT);
}

static void ahead() {                                       // the year ahead, against going through it day by day
  static Plan p(FESTIVALS, sizeof FESTIVALS / sizeof FESTIVALS[0]); static Plan::Coming c[64]; srand(6);
  CHECK(p.read("wish=1&d=0314birthday~A%20B&d=0229anniversary~&d=1231special~&d=0101special~"));
  for (int n = 0; n < 1500; n++) {
    int64_t t = at(2026, 12, 1, 0, 0) + (rand() % 900) * 86400LL + rand() % 86400; int k = p.coming(t, c, 64), found = 0; CHECK(k > 0 && k < 48);
    for (int i = 1; i < k; i++) CHECK(c[i].days >= c[i - 1].days);
    if (n % 10) continue;
    for (int d = 0; d < 365; d++) { std::set<std::string> want, got; int64_t day = (t / 86400 + d) * 86400; for (int h = 0; h < 24; h++) if (const char* s = p.dueAt(day + h * 3600 + 300)) if (!strstr(s, "-eve") && strcmp(s, "dayoff")) want.insert(s); for (int i = 0; i < k; i++) if (c[i].days == d) { found++; if (!c[i].extra && (!c[i].festival || c[i].festival->eve)) got.insert(c[i].action); } CHECK(want == got); }
    CHECK(found == k || (found == k - 1 && c[k - 1].days == 365)); int few = p.coming(t, c, 3); CHECK(few == 3);
  }
  CHECK(p.read("r=0800breakfast&r=0900water")); CHECK(p.dueAt(at(2027, 1, 4, 8, 0)) && !p.dueAt(at(2027, 1, 4, 8, 0), 1) && p.dueAt(at(2027, 1, 4, 9, 0), 1) && !p.dueAt(at(2027, 1, 4, 9, 0), 2));
}

static void diary() {
  int32_t today = at(2027, 1, 4, 0, 0) / 86400; Diary d; auto e = [](int32_t day, int minute, int repeat, const char* t) { Diary::Entry x = {}; x.day = day; x.minute = minute; x.repeat = repeat; strcpy(x.text, t); return x; };
  auto go = [&](int from, int n) { std::vector<std::pair<int, std::string>> all; for (int i = 0; i < n * 1440; i++) { d.minute((int64_t)(from * 1440LL + i) * 60 + 30); for (int w; (w = d.waiting()) >= 0;) { all.push_back({ from + i / 1440, d.entry(w).text }); d.done(w, from + i / 1440); } } return all; };
  CHECK(d.waiting() == -1 && d.set(-1, e(today, 600, Diary::Once, "one"), today) && d.set(-1, e(today + 1, 0, Diary::Weekly, "week"), today) && d.set(-1, e(today + 2, 1439, Diary::Yearly, "year"), today));
  auto all = go(today, 400); int one = 0, week = 0, year = 0; for (auto& a : all) { if (a.second == "one") { one++; CHECK(a.first == today); } if (a.second == "week") { week++; CHECK((a.first - today - 1) % 7 == 0); } if (a.second == "year") { year++; CHECK(a.first == today + 2 || a.first == today + 367); } } CHECK(one == 1 && week == 57 && year == 2 && d.count() == 2);
  auto leap = e(at(2028, 2, 29, 0, 0) / 86400, 0, Diary::Yearly, "x"); CHECK(Diary::on(leap, at(2028, 2, 29, 0, 0) / 86400) && Diary::on(leap, at(2029, 2, 28, 0, 0) / 86400) && !Diary::on(leap, at(2032, 2, 28, 0, 0) / 86400) && Diary::on(leap, at(2032, 2, 29, 0, 0) / 86400) && !Diary::on(leap, at(2027, 2, 28, 0, 0) / 86400));
  for (int k = 0; k < 800; k++) for (auto& x : { leap, e(today, 0, 1, "x"), e(today, 0, 0, "x"), e(today + 9, 0, 2, "x") }) { int n = Diary::next(x, today + k); if (n < 0) CHECK(!x.repeat && x.day < today + k); else { CHECK(Diary::on(x, today + k + n)); for (int i = 0; i < n && i < 40; i++) CHECK(!Diary::on(x, today + k + i)); } }
  Diary s; s.set(-1, e(today, 600, 0, "later"), today); int64_t t = (today * 1440LL + 600) * 60; s.minute(t); CHECK(s.waiting() == 0); s.later(0, t, 10); CHECK(s.waiting() < 0); s.minute(t + 540); CHECK(s.waiting() < 0); s.minute(t + 600); CHECK(s.waiting() == 0); s.done(0, today); CHECK(!s.count() && s.waiting() < 0);
  for (int i = 0; i < 30; i++) { char w[9]; snprintf(w, 9, "n%d", i); CHECK(s.set(-1, e(today + i, 1, 0, w), today) == (i < 20)); } CHECK(s.set(-1, e(today + 40, 1, 0, "new"), today + 5) && s.count() == 20); CHECK(!s.set(3, e(today, 1440, 0, "x"), today) && !s.set(3, e(today, 1, 3, "x"), today) && !s.set(3, e(today, 1, 0, ""), today) && !s.set(99, e(today, 1, 0, "x"), today));
  Diary c; CHECK(c.load(s.data(), s.size()) && c.count() == s.count() && !strcmp(c.entry(19).text, "new")); CHECK(!c.load(s.data(), s.size() - 1)); std::vector<uint8_t> no(s.size(), 0xFF); CHECK(!c.load(no.data(), no.size()) && c.count() == 20); CHECK(sizeof(Diary::Entry) == 64);
  { // Shared: two boards' worth of lists that talk through a third place where the highest version wins, in random order and with losses
    static uint32_t seed; seed = 7; auto rnd = []() -> uint32_t { return seed = seed * 1664525u + 1013904223u, seed ^ seed >> 15; };
    struct Kept { uint64_t v; std::string words; }; std::map<std::string, Kept> store; Diary a, b; uint64_t now = today * 86400000ULL; char by[Diary::BY], text[Diary::TEXT + 1]; static Diary::Row r;
    auto talk = [&](Diary& d, const char* who, bool lose) { now += 1000; d.stamp(now, rnd); for (int f = -1; (f = d.unsent(f, who, r)) >= 0;) { if (lose && rnd() % 3 == 0) continue; auto& k = store[r.id]; if (r.v > k.v) k = { r.v, r.words }; if (lose && rnd() % 3 == 0) continue; d.heard(r.id, k.v, k.words.c_str(), today, by, text); } for (auto& k : store) d.heard(k.first.c_str(), k.second.v, k.second.words.c_str(), today, by, text); };
    auto list = [](const Diary& d) { std::multiset<std::string> s; for (int i = 0; i < d.count(); i++) { auto& x = d.entry(i); s.insert(std::to_string(x.day) + "/" + std::to_string(x.minute) + "/" + std::to_string(x.repeat) + "/" + std::to_string(d.share().tag[i].done) + x.text); } return s; };
    for (int k = 0; k < 6000; k++) { Diary& d = rnd() % 2 ? a : b; int i = d.count() ? rnd() % d.count() : -1; switch (rnd() % 6) { case 0: case 1: if (d.count() < 8) { auto x = e(today + rnd() % 5, rnd() % 1440, rnd() % 3, ("n" + std::to_string(k)).c_str()); d.set(-1, x, today); } break; case 2: if (i >= 0) { auto x = d.entry(i); x.minute = rnd() % 1440; d.set(i, x, today); } break; case 3: if (i >= 0) d.done(i, today); break; case 4: if (i >= 0) d.remove(i); break; default: talk(a, "A", true); talk(b, "B", true); }
      if (k % 50 == 49) { for (int n = 0; n < 4; n++) { talk(a, "A", false); talk(b, "B", false); } CHECK(list(a) == list(b)); for (int i = 0; i < a.count(); i++) CHECK(a.share().tag[i].send == 0); CHECK(a.unsent(-1, "A", r) == -1); } }
    Diary c1; c1.load(a.data(), a.size()); Diary::Share keep = a.share(); CHECK(c1.loadShare(&keep, sizeof keep) && !c1.loadShare(&keep, sizeof keep - 1)); memset(&keep, 0xFF, sizeof keep); CHECK(!c1.loadShare(&keep, sizeof keep) && list(c1) == list(a));
    Diary g; CHECK(g.set(-1, e(today, 60, Diary::Weekly, "\xF0\x9F\x92\x8A pill"), today)); g.stamp(now, rnd); CHECK(g.unsent(-1, "Sam", r) == 0 && strlen(r.id) == 8); CHECK(g.heard(r.id, r.v, r.words, today, by, text) == Diary::Changed); uint64_t v = r.v; char w[Diary::WORDS]; auto say = [&](uint64_t v, const char* more) { snprintf(w, sizeof w, "v=1&d=%d&m=60&r=1%s", today, more); return g.heard(r.id, v, w, today, by, text); };
    CHECK(say(v - 1, "&k=0&by=Al&t=old") == Diary::Nothing && say(v, "&k=0&by=Al&t=same") == Diary::Nothing); char did[80]; snprintf(did, sizeof did, "&k=%d&by=Al~abcdefgh&t=pill", today); CHECK(say(v + 1, did) == Diary::Finished && !strcmp(by, "Al~abcdefgh") && !strcmp(text, "pill") && g.finished(0, today) && !g.finished(0, today + 7)); CHECK(say(v + 2, did) == Diary::Changed);
    g.minute((today * 1440LL + 60) * 60); CHECK(g.waiting() < 0); g.minute(((today + 7) * 1440LL + 60) * 60); CHECK(g.waiting() == 0);
    { Diary q; q.set(-1, e(today, 60, 0, "once"), today); q.stamp(now, rnd); q.unsent(-1, "Sam", r); Diary::Row was = r; q.heard(r.id, r.v, r.words, today, by, text); q.done(0, today); CHECK(q.heard(was.id, was.v, was.words, today, by, text) == Diary::Nothing && !q.count()); q.stamp(now + 5, rnd); CHECK(q.unsent(-1, "Sam", r) >= 0 && r.old && r.v == now + 5);      // an old echo does not undo it
      snprintf(w, sizeof w, "v=1&d=%d&m=60&r=0&k=%d&by=Al~abcdefgh&t=far", today, today); Diary n; CHECK(n.heard("zzzzzzzz", 9, w, today, by, text) == Diary::Nothing && n.heard("zzzzzzzz", 9, w, today, by, text, true) == Diary::Finished && n.heard("zzzzzzzz", 9, w, today + 1, by, text, true) == Diary::Nothing); }
    for (const char* x : { "", "&k=0&t=x", "&k=0&by=Al", "&k=0&by=Al&t=", "&k=-1&by=Al&t=x", "&k=99999&by=Al&t=x", "&k=0&by=Al&t=%0A" }) CHECK(say(v + 9, x) == Diary::Nothing); std::string big = "&k=0&by=Al&t=" + std::string(59, 'x'); CHECK(say(v + 9, big.c_str()) == Diary::Nothing && g.count() == 1 && !strcmp(g.entry(0).text, "pill"));
    Diary f; for (int i = 0; i < 40; i++) { char id[9]; snprintf(id, 9, "aaaaaa%c%c", 'a' + i / 26, 'a' + i % 26); snprintf(w, sizeof w, "v=1&d=%d&m=5&r=0&k=0&by=Al&t=n", today + 60 - i); f.heard(id, 5, w, today, by, text); } CHECK(f.count() == 20); for (int i = 0; i < 20; i++) CHECK(f.entry(i).day <= today + 40);
  }
}

static void menus() {
  static Panel panel; static Plan p(FESTIVALS, sizeof FESTIVALS / sizeof FESTIVALS[0]); static Log g; static Diary y; MenuLists l = { TALK_HER, ACTIONS, sizeof ACTIONS / sizeof ACTIONS[0], TALK }; static Menu m(CHARACTER, FONTS, l, p, g, y);
  auto icon = [&](const char* e) { const uint8_t* s = (const uint8_t*)e; unsigned c = s[0] < 0xE0 ? s[0] : s[0] < 0xF0 ? (s[0] & 15) << 12 | (s[1] & 63) << 6 | (s[2] & 63) : (s[0] & 7) << 18 | (s[1] & 63) << 12 | (s[2] & 63) << 6 | (s[3] & 63); char n[20]; snprintf(n, 20, "icon-%x", c); return CHARACTER.find(n) >= 0; };
  for (auto& a : ACTIONS) CHECK(icon(a.emoji)); for (auto& r : TALK_REPLIES) CHECK(icon(r.icon)); for (auto& f : FESTIVALS) CHECK(icon(f.icon)); for (auto e : { "💌", "💬", "📅", "⏰", "📶", "📱", "🎂", "💍", "🎁" }) CHECK(icon(e));
  auto look = [&] { panel.y = panel.end = 0; if (m.draw(panel)) { CHECK(m.fits()); CHECK(panel.ok && panel.y == panel.end); } };
  uint32_t t = 1; CHECK(p.read(FIRST_PLAN)); m.facts.now = at(2026, 12, 27, 17, 42); m.open(t); look(); CHECK(!m.draw(panel));
  auto tap = [&](int x, int y) { m.tap(x, y, t); look(); }; tap(50, 100); CHECK(m.page() == Menu::Messages); tap(20, 20); CHECK(m.page() == Menu::Start); tap(295, 25); CHECK(m.take().what == Menu::Close && m.take().what == Menu::Nothing); tap(150, 100); CHECK(m.take().what == Menu::Say);
  g.add("left", m.facts.now, false); tap(50, 100); tap(100, 60); CHECK(m.page() == Menu::Message1); tap(160, 90); auto w = m.take(); CHECK(w.what == Menu::Play && !strcmp(w.id, "left")); for (int i = 0; i < 3; i++) { tap(55 + 105 * i, 205); w = m.take(); CHECK(w.what == Menu::Reply && !strcmp(w.id, TALK_AFTER[2].reply[i])); } tap(275, 150); tap(55, 205); CHECK(strcmp(m.take().id, TALK_AFTER[2].reply[0])); tap(290, 20); CHECK(m.take().what == Menu::Close);
  // a typed note: one tap answers, one tap opens the keyboard, one tap leaves; and it goes away by itself
  { g.add("text", m.facts.now, false, "Home by 6? Shall we eat out tonight?"); auto keep = [&](const char* file) { if (!getenv("SONG")) return; m.changed(); look(); FILE* f = fopen(file, "wb"); fwrite(panel.px, 2, 320 * 240, f); fclose(f); }; m.facts.away = Menu::AwayOn; m.openNewest(t, "text"); look(); CHECK(m.page() == Menu::Message1 && !strcmp(m.about(), "text")); keep("/tmp/note.raw"); tap(55, 205); w = m.take(); CHECK(w.what == Menu::Reply && !strcmp(w.id, "love")); tap(290, 20); CHECK(m.take().what == Menu::Close); m.openNewest(t, "text", 3); keep("/tmp/note3.raw"); CHECK(!m.untouched(t + 14000, 15000) && m.untouched(t + 15001, 15000) && m.idle(t + 60001)); look(); tap(40, 150); CHECK(m.page() == Menu::Write && !m.untouched(t + 90000, 15000));
    tap(16, 70); tap(270, 210); CHECK(m.take().what == Menu::Send); m.sent(t, "", m.words()); look(); CHECK(m.page() == Menu::Sent && !m.idle(t + 1500) && m.idle(t + 1700)); m.sent(t, "👍", "Good!"); keep("/tmp/sent.raw"); look(); tap(160, 200); CHECK(m.take().what == Menu::Close); m.write(t); look(); CHECK(m.page() == Menu::Write); tap(20, 20); CHECK(m.page() == Menu::Messages); g.add("text", m.facts.now, false, std::string(160, 'n').c_str()); m.openNewest(t, "text"); look(); keep("/tmp/long.raw"); g.add("text", m.facts.now, false, "I will be a little late today because the train stopped again, so please start with dinner and keep some for me, and do not forget the medicine at eight 😘"); m.openNewest(t, "text"); look(); keep("/tmp/long2.raw"); }
  m.open(t);
  m.open(t, Menu::Reminders); look(); tap(100, 60); w = m.take(); CHECK(w.what == Menu::Tick && w.number == 0);
  m.open(t, Menu::Wifi); CHECK(m.take().what == Menu::Look); m.facts.near = 1; strcpy(m.facts.nearName[0], "Home"); m.changed(); look(); tap(60, 110); CHECK(m.page() == Menu::Keys && !strcmp(m.network(), "Home"));
  tap(270, 210); CHECK(m.take().what == Menu::Join); tap(16, 70); tap(270, 210); CHECK(m.take().what == Menu::Nothing); CHECK(!strcmp(m.password(), "q")); tap(20, 160); tap(48, 70); tap(48, 70); CHECK(!strcmp(m.password(), "qWw")); tap(300, 160); tap(30, 210); tap(16, 70); tap(120, 210); CHECK(!strcmp(m.password(), "qW1 "));
  { std::set<char> can; m.open(t, Menu::Keys); look(); for (int set = 0; set < 4; set++) { for (int y = 60; y < 236; y += 46) for (int x = 8; x < 320; x += 16) { if (y > 190 && (x < 72 || x >= 220)) continue; if (y > 140 && y < 190 && (x < 48 || x > 271)) continue; bool caps = set == 1; if (caps) { m.open(t, Menu::Keys); look(); tap(20, 160); } tap(x, y); size_t n = strlen(m.password()); if (n) can.insert(m.password()[n - 1]); if (n > 50) for (int i = 0; i < 50; i++) tap(300, 160); }
      if (set == 1) { m.open(t, Menu::Keys); look(); tap(30, 210); } if (set == 2) tap(20, 160); } for (int c = 32; c < 127; c++) if (!can.count(c)) { CHECK(!"every key can be typed"); printf("  no key for %c\n", c); } }
  m.open(t, Menu::Start); CHECK(!*m.password());                    // nothing typed is left behind
  // a reminder from the calendar, step by step
  { m.facts.now = at(2026, 12, 27, 17, 42); m.open(t, Menu::Month); look(); tap(28 + 2 * 44, 82 + 4 * 28); CHECK(m.page() == Menu::OneDay); tap(280, 20); CHECK(m.page() == Menu::Pick); tap(160, 215); CHECK(m.page() == Menu::Write); tap(16, 70); tap(48, 70); tap(270, 210); CHECK(m.page() == Menu::Form && !strcmp(m.entry().text, "Qw"));
    CHECK(m.entry().day == at(2026, 12, 30, 0, 0) / 86400 && m.entry().minute == 540); tap(140, 115); tap(300, 115); tap(300, 115); tap(140, 160); CHECK(m.entry().minute == 610 && m.entry().repeat == Diary::Weekly); tap(240, 210); auto w = m.take(); CHECK(w.what == Menu::Keep && w.number == -1); bool ok = y.set(-1, m.entry(), m.facts.now / 86400); CHECK(ok); m.saved(ok); look(); CHECK(m.page() == Menu::OneDay);
    tap(100, 60); CHECK(m.page() == Menu::Form); tap(60, 210); CHECK(m.take().what == Menu::Nothing); tap(60, 210); w = m.take(); CHECK(w.what == Menu::Drop && w.number == 0 && m.page() == Menu::OneDay); tap(20, 20); CHECK(m.page() == Menu::Month);
    m.open(t, Menu::Reminders); look(); tap(280, 20); tap(60, 60); CHECK(m.page() == Menu::Form && m.entry().repeat == Diary::Yearly && m.entry().minute == 18 * 60); tap(60, 160); for (int i = 0; i < 3; i++) tap(40, 115); tap(240, 210); CHECK(m.take().what == Menu::Nothing);      // 3 pm is over
    y.set(-1, m.entry(), 0); m.openDue(t, 0); look(); tap(240, 210); CHECK(m.take().what == Menu::Done); tap(60, 210); CHECK(m.take().what == Menu::Later); CHECK(!m.idle(t + 9000000)); y.remove(0); }
  { m.open(t, Menu::Erase); look(); tap(160, 210); CHECK(m.take().what == Menu::Nothing); look(); if (getenv("SONG")) { m.changed(); look(); FILE* f = fopen("/tmp/erase.raw", "wb"); fwrite(panel.px, 2, 320 * 240, f); fclose(f); } tap(160, 160); CHECK(m.take().what == Menu::Close); m.open(t, Menu::Erase); look(); tap(160, 210); look(); tap(160, 210); CHECK(m.take().what == Menu::EraseAll); m.open(t); }
  std::set<int> pages; srand(8); for (int i = 0; i < 60000; i++) {                          // thousands of taps anywhere, with facts that change
    int r = rand() % 40; t += 50; if (r == 0) g.add(rand() % 2 ? ACTIONS[rand() % (sizeof ACTIONS / sizeof ACTIONS[0])].id : "unknown-thing", rand() % 3 ? m.facts.now - rand() % 900000 : 0, false); if (r == 1) g.add(TALK_REPLIES[rand() % TALK.replyCount].id, m.facts.now, true);
    if (r == 2) m.facts.now = rand() % 8 ? at(2026, 12, 27, 0, 0) + rand() % 60000000 : 0; if (r == 3) m.facts.net = (Menu::Net)(rand() % 9); m.facts.netReason = 202; m.facts.netSignal = -88; if (r == 4) { m.facts.near = rand() % 14 - 1; if (m.facts.near > 12) m.facts.near = 12; for (int k = 0; k < m.facts.near; k++) snprintf(m.facts.nearName[k], 33, "%s", rand() % 2 ? "Net\xF0\x9F\x98\x80 caf\xC3\xA9" : "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"); snprintf(m.facts.netName, 33, "%s", rand() % 3 ? "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" : ""); }
    if (r == 5) m.facts.done = rand(); if (r == 6) m.facts.fresh = rand() % 12; if (r == 7) p.read(rand() % 2 ? FIRST_PLAN : rand() % 2 ? "wish=0" : "r=0800anniversary&d=0101birthday~%E0%B0%A8WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW&d=0229special~"); if (r == 8 || m.take().what == Menu::Close) m.open(t); if (r < 9) m.changed();
    static Menu::Page was; if (m.page() != was) { was = m.page(); pages.insert(was); }
    auto w = m.take(); if (w.what == Menu::Keep) m.saved(y.set(w.number, m.entry(), m.facts.now / 86400)); if (w.what == Menu::Drop) { y.remove(w.number); m.changed(); } if (w.what == Menu::Done) { y.done(w.number, m.facts.now / 86400); m.open(t); } if (w.what == Menu::Later) { y.later(w.number, m.facts.now, 10); m.open(t); } if (w.what == Menu::Send) { CHECK(*m.words()); g.add("text", m.facts.now, true, m.words()); m.sent(t, "", m.words()); } if (m.page() == Menu::Sent && m.idle(t)) m.open(t);
    if (r == 10) { g.add("text", m.facts.now, false, rand() % 2 ? "Home by 6? \xF0\x9F\x98\x98 \xF0\x9F\xA6\x84" : std::string(160, "W i"[rand() % 3]).c_str()); m.changed(); } if (r == 13) { m.facts.away = (Menu::Reach)(rand() % 7); m.facts.awayPhones = rand() % 9; m.changed(); } if (r == 11 && !(rand() % 9)) m.openNewest(t, "text"); if (r == 12 && !(rand() % 9) && y.count()) m.openDue(t, rand() % y.count());
    m.tap(rand() % 320, rand() % 240, t); look(); CHECK(strlen(m.password()) < 101);
  }
  // what she plays: the page, and the round button in the room
  { m.open(t, Menu::Listening); m.facts.song = m.facts.singer = m.facts.songLink = ""; m.changed(); look(); tap(160, 210); CHECK(m.take().what == Menu::Nothing); std::string big(80, 'W'), some = "A Song With Quite A Long Name (From Some Film) - Live At A Place Far Away From Home";
    for (auto& s : { std::string("Yes"), std::string("Deja Vu (Live)"), some.substr(0, 80), big }) for (const char* by : { "", "Beyonce, Somebody", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" }) for (const char* link : { "", "track/4cOdK2wGLETKBW3PvgPWqT" }) {
      m.facts.song = s.c_str(); m.facts.singer = by; m.facts.songLink = link; m.open(t, Menu::Listening); look(); tap(160, 210); auto w = m.take(); CHECK(w.what == Menu::Send && w.number == 0 && strstr(m.words(), s.c_str() + (s.size() > 60 ? s.size() : 0)) && strlen(m.words()) <= 100); m.forgetTyped();
      static Player player(CHARACTER); Player::Top top[3] = { { CHARACTER.find("say-heart"), 30, 208 }, { CHARACTER.find("say-talk"), 290, 208 }, { CHARACTER.find("say-menu"), 296, 24 } }; CHECK(player.setTop(top, 3)); static uint8_t art[832]; if (FILE* f = fopen("/tmp/shots/cover.bin", "rb")) { if (fread(art, 1, 832, f) != 832) art[0] = 0; fclose(f); } const uint8_t* have = *link ? art : nullptr;
      uint8_t* to = player.addTop(30 - Menu::DISC / 2, 154 - Menu::DISC / 2, Menu::DISC, Menu::DISC, Menu::discColors(have)); CHECK(to); if (to) { Menu::disc(to, have ? art + 32 : nullptr); int ring = 0; for (int i = 0; i < Menu::DISC * Menu::DISC; i++) { CHECK(Player::peek(to + i) < 18); ring += Player::peek(to + i) == 17; } CHECK(ring > 300 && !Player::peek(to)); } { int wide = m.ribbon(nullptr); CHECK(wide > 40 && wide <= Menu::RIBBON); uint8_t* st = player.addTop(160 - wide / 2, 213, wide, 24, Menu::ribbonColors()); CHECK(st); if (st) { CHECK(m.ribbon(st, wide, 24) == wide); for (int i = 0; i < wide * 24; i++) CHECK(Player::peek(st + i) < 18); } } player.redrawAll(); CHECK(player.show(CHARACTER.find("idle"), 3, panel) && panel.ok); panel.y = panel.end = 0;
      if (getenv("SONG") && s == some.substr(0, 80) && *by == 'B' && *link) { FILE* f = fopen("/tmp/room.raw", "wb"); fwrite(panel.px, 2, 320 * 240, f); fclose(f); m.changed(); look(); f = fopen("/tmp/songpage.raw", "wb"); fwrite(panel.px, 2, 320 * 240, f); fclose(f); m.forgetTyped(); } }
    m.facts.song = m.facts.singer = m.facts.songLink = ""; pages.insert(Menu::Listening); pages.insert(Menu::Sent); }
  for (int k = Menu::Start; k <= Menu::Listening; k++) CHECK(pages.count(k) || !printf("never came to page %d\n", k));
}

int main(int, char** v) { history(); ahead(); diary(); menus(); messages(); plans(); holidays(); talking(); touching(); feelings(); rules(); pictures(v[1]); printf("%d checks, %d failed\n", checks, bad); return bad != 0; }
