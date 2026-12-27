// Tinyou: a tiny figure who lives in a little room on your desk.
// Board: see BOARD in config.h. Needs only the ESP32 Arduino core 3.x, no other libraries.
#include <memory>
#include <Preferences.h>
#include <WiFi.h>
#include "qrcode.h"
#include "addons.h"
#include "assets.h"
#include "config.h"
#include "festivals.h"
#include "font.h"
#include "page.h"
#include "src/tinypeople/Away.h"
#include "src/tinypeople/Diary.h"
#include "src/tinypeople/Home.h"
#include "src/tinypeople/Log.h"
#include "src/tinypeople/Menu.h"
#include "src/tinypeople/Meter.h"
#include "src/tinypeople/Phones.h"
#include "src/tinypeople/Plan.h"
#include "src/tinypeople/Player.h"
#include "src/tinypeople/Screen.h"
#include "src/tinypeople/Talk.h"
#include "src/tinypeople/Touch.h"
#include "src/tinypeople/TouchMap.h"

enum class View { People, Pages, Setup, Aim, Join, Open, Added, Forgotten };

static const uint32_t CARD_MS = 180000;        // an unused pairing card closes by itself

static Screen screen(BOARD);
static Player player(CHARACTER), badge(CHARACTER);
static Brain brain(CHARACTER, ACTIONS, sizeof ACTIONS / sizeof ACTIONS[0]);
static Touch touch(BOARD);
static Talk talk(TALK);
static TouchMap touchMap;
static int hour = -1;                          // of the day, -1 = not known
static uint32_t clockNow = 0;                 // local seconds, 0 = not known
static Preferences store;
static Plan plan(FESTIVALS, sizeof FESTIVALS / sizeof FESTIVALS[0]);
static Log history;
static Diary diary;
static const MenuLists LISTS = { TALK_HER, ACTIONS, sizeof ACTIONS / sizeof ACTIONS[0], TALK };
static Menu* menu;                             // too big for the ESP32's fixed memory
static uint16_t ticked = 0;                    // reminders done today
static View view = View::People;
static uint32_t viewAt = 0;
static int phonesAtStart = 0, light = 0;
static bool tapped = false;

static void card(const char* name) {
  int clip = CHARACTER.find(name);
  if (clip < 0) return;
  player.redrawAll();
  player.show(clip, 0, screen);
  screen.flush();
  player.redrawAll();
}

static const int AIM[3][2] = { { 30, 208 }, { 290, 208 }, { 290, 32 } };

static void aim(int target) {                         // card-aim with a target in one corner
  Player::Top t = { CHARACTER.find("say-aim"), AIM[target][0], AIM[target][1] };
  player.setTop(&t, 1);
  card("card-aim");
  player.setTop(nullptr, 0);
}

static int qrLeft, qrTop, qrRoom;
static void drawQr(esp_qrcode_handle_t qr) {          // on a white square
  int n = esp_qrcode_get_size(qr), dot = qrRoom / (n + 4), start = (qrRoom - n * dot) / 2;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++)
      if (esp_qrcode_get_module(qr, x, y)) screen.fill(qrLeft + start + x * dot, qrTop + start + y * dot, dot, dot, 0);
}

static void qr(const String& text, int left = 132, int top = 32, int room = 176) {        // at first the place on the join and open cards
  qrLeft = left;
  qrTop = top;
  qrRoom = room;
  esp_qrcode_config_t c = ESP_QRCODE_CONFIG_DEFAULT();
  c.display_func = drawQr;
  esp_qrcode_generate(&c, text.c_str());
}

static bool cameNew = false;                           // she sent something while another page was open
static void go(View v, uint32_t now) {
  cameNew = false;
  if (view == View::Open && v != View::Open) Phones::closePairing();
  view = v;
  player.setTop(nullptr, 0);
  viewAt = now;
  if (v != View::Pages) { menu->forgetTyped(); Away::closePairing(); }
  switch (v) {
    case View::People: player.redrawAll(); break;
    case View::Pages: menu->open(now); break;
    case View::Setup: card("card-setup"); break;
    case View::Aim: aim(0); break;
    case View::Join: phonesAtStart = Phones::connected(); card("card-join"); qr(Phones::wifiCode()); break;
    case View::Open: card("card-open"); qr(Phones::openPairing()); break;
    case View::Added: card("card-added"); break;
    case View::Forgotten: card("card-forgotten"); break;
  }
}

static void forgetAll(uint32_t now) { Phones::forgetAll(); Away::leave(); go(View::Forgotten, now); }

// BOOT: short press = play BOOT_ACTION, 1 s = add a phone, 4 s = screen setup, 10 s = asks whether to erase everything.
// On the setup screen: short press = next colour option, 1 s = turn the picture over.
static void bootButton(uint32_t now) {
  static bool was = false;
  static uint32_t at = 0;
  bool is = digitalRead(BOARD.button) == LOW;
  if (view == View::Forgotten) { was = is; return; }                   // it starts again by itself
  if (is && !was) at = now;
  if (!is && was && now - at > 30) {
    uint32_t held = now - at;
    if (held > 10000) {
      if (view == View::Pages && menu->page() == Menu::Erase) return forgetAll(now);      // a second long hold, for a screen that takes no taps
      go(View::Pages, now);
      menu->open(now, Menu::Erase);
    } else if (view == View::Setup) {
      int look = screen.look();
      screen.setLook(held > 1000 ? look ^ 8 : (look & 8) | ((look + 1) & 7));
      go(View::Setup, now);
    } else if (held > 4000) {
      go(View::Setup, now);
    } else if (view != View::People) {
      go(View::People, now);
    } else if (held > 1000) {
      go(View::Join, now);
    } else {
      brain.actNow(BOOT_ACTION, now);
    }
  }
  was = is;
}

static void cards(uint32_t now) {
  bool late = now - viewAt > CARD_MS;
  switch (view) {
    case View::Setup:
      if (tapped) { store.putInt("look", screen.look()); go(View::Aim, now); }
      break;
    case View::Aim: {
      static int raw[3][2], done = 0;
      static uint32_t began = 0;
      if (began != viewAt) { began = viewAt; done = 0; }
      if (late) { go(View::People, now); break; }            // tried again at the next start
      if (!tapped && !touch.let()) break;
      raw[done][0] = touch.rawX();
      raw[done][1] = touch.rawY();
      if (++done < 3) { aim(done); break; }
      done = 0;
      if (!touchMap.learn(raw, AIM)) { Serial.println("Those three taps do not fit, once more"); aim(0); break; }
      store.putBytes("touch", &touchMap, sizeof touchMap);
      brain.begin(now);
      light = 0;
      screen.light(0);
      go(View::People, now);
      break;
    }
    case View::Join:
      if (tapped || Phones::connected() > phonesAtStart) go(View::Open, now);
      else if (late) go(View::People, now);
      break;
    case View::Open:
      if (Phones::takePaired()) { Phones::closePairing(); go(View::Added, now); }
      else if (tapped || late) go(View::People, now);
      break;
    case View::Added:
      if (now - viewAt > 2500) { brain.act("wave", now); go(View::People, now); }
      break;
    case View::Forgotten:
      if (now - viewAt > (Away::joined() ? 30000 : 3000)) ESP.restart();      // the line to AWS can take a while to stop, and only then its key goes
      break;
    case View::People: case View::Pages: break;
  }
  delay(2);
}

static void loadPlan() {
  String s = store.getString("plan", "");
  if (!plan.read(s.c_str())) plan.read(FIRST_PLAN);
  std::unique_ptr<char[]> text(new char[Plan::TEXT]);
  if (plan.write(text.get(), Plan::TEXT)) Phones::showPlan(text.get());
}

static void showFestivals(int64_t local) {
  static const int ROOM = 3000;
  std::unique_ptr<char[]> text(new char[ROOM]);
  if (plan.festivals(local, text.get(), ROOM)) Phones::showFestivals(text.get());
}

static uint32_t tickedDay = 0;                         // the day that `ticked` belongs to, 0 = not known yet
static void tick(uint16_t done) {
  ticked = done;
  store.putUShort("ticks", done);
  store.putUInt("tickday", tickedDay);
}

// Local time comes from the internet over the home Wi-Fi. Without that it comes from a phone, and runs on the board's own clock until the power goes off.
static void followDay(uint32_t now) {
  static uint32_t waitingAt = 0, checked = 0;
  static int64_t base = 0;                             // local seconds when the board started, 0 = not known
  static int64_t lastMinute = -1;
  static char waiting[16] = "";
  uint32_t t;
  int64_t up = esp_timer_get_time() / 1000000;
  if (Phones::takeClock(t)) { base = (int64_t)t - up; }
  String changed;
  if (Phones::takePlan(changed) && plan.read(changed.c_str())) { store.putString("plan", changed); loadPlan(); tick(0); if (clockNow) showFestivals(clockNow); }
  if (now - checked < 500) return;
  checked = now;
  int64_t local;
  if (!Home::localTime(local)) { if (!base) return; local = base + up; }
  int64_t minute = local / 60;
  hour = minute / 60 % 24;
  clockNow = local;
  brain.setDay(plan.dayAt(local), now);
  if (local / 86400 != tickedDay) { showFestivals(local); tickedDay = local / 86400; if (store.getUInt("tickday", 0) == tickedDay) ticked = store.getUShort("ticks", 0); else tick(0); }
  if (minute != lastMinute) {
    if (minute == lastMinute + 1) {
      diary.minute(local);
      for (int i = 0; i < diary.count(); i++) if (diary.rang(i)) Away::said("due", diary.entry(i).text);       // the phones ring too
    }
    const char* due = minute == lastMinute + 1 ? plan.dueAt(local, ticked) : nullptr;     // not after the clock was set
    if (due) { strlcpy(waiting, due, sizeof waiting); waitingAt = now; }
    lastMinute = minute;
  }
  if (view == View::People && *waiting && (brain.remind(waiting, now) || now - waitingAt > 300000)) *waiting = 0;       // tries for 5 minutes
}

// Missed messages and the history survive a power cut. Writing stops both processors for a moment, so it waits until she stands still.
static uint32_t newsAt = 0;                            // when something changed that is not written down yet, 0 = nothing
static bool typedNew = false;                          // and there are typed words among it
static void keepLater(uint32_t now) {
  if (!newsAt || (now - newsAt < 5000 && !(view == View::People && brain.resting() && now - newsAt > 300))) return;
  newsAt = 0;
  char s[128] = "";
  for (int i = 0; i < brain.missed(); i++) { strlcat(s, brain.missedId(i), sizeof s); strlcat(s, ",", sizeof s); }
  store.putString("missed", s);
  store.putBytes("history", history.data(), history.size());
  if (typedNew) { typedNew = false; store.putBytes("typed", history.typed(), Log::TYPED); }
}

static void loadMissed() {
  String s = store.getString("missed", "");
  for (int at = 0, end; (end = s.indexOf(',', at)) >= 0; at = end + 1) brain.keep(s.substring(at, end).c_str());
}

// The heart in the corner. It shows only while nothing else moves there.
static void showBadge(bool fresh) {
  static int shown = 0, clip = CHARACTER.find("badge");
  int want = brain.resting() ? min(brain.missed(), CHARACTER.clips[clip].count + 0) : 0;
  if (clip < 0 || !want || (want == shown && !fresh)) { if (!want) shown = 0; return; }
  shown = want;
  badge.leaveAlone();
  badge.show(clip, want - 1, screen);
}

static void note(const char* id, bool mine, uint32_t at, const char* text = nullptr) {
  history.add(id, at, mine, text);
  newsAt = millis() | 1;
  typedNew |= text && *text;
}

// Says one of the ready lines to her. acted = the figure shows it too.
static void say(const TalkReply& r, uint32_t now, bool acted = true) {
  Phones::said(r.id, clockNow);
  Away::said(r.id);
  note(r.id, true, clockNow);
  brain.setLow(false, now);
  if (acted) brain.react(r.does, now);
}

// Typed words just open, without anybody waving first. They count as missed until somebody touches them.
static bool noteCame = false;
static void letter(const char* words, uint32_t at, uint32_t now) {
  brain.keep("text");
  brain.setLow(false, now);
  note("text", false, at, words);
  noteCame = cameNew = true;
}
static void openNote(uint32_t now) {
  noteCame = false;
  if (!brain.missed("text")) brain.keep("text");
  go(View::Pages, now);
  menu->openNewest(now, "text", brain.missed("text"));
}

// What she listens to, as a round button with the cover, and the title on a strip at her feet. A tap on either opens the page with the song.
static Away::Song song;
static uint32_t songAt = 0;                            // when it was last heard of
static bool songShown = false;                         // the button is on the screen
static const int SONG_X = 30, SONG_Y = 154;            // its middle, above the heart
static int stripWide = 0;                              // the strip between the two buttons, 0 = none
enum Cut : uint8_t { Fine, PageOpen, NoWifi, NoLine };
static Cut cut = Fine;                                 // why nothing comes from AWS, which the strip says
static const int STRIP_Y = 213, STRIP_H = 24;
static bool hearSong(uint32_t now) {                   // true = it is another one than before
  static Away::Song s;
  if (Away::song(s)) {
    songAt = now;
    if (!memcmp(&s, &song, sizeof s)) return false;
    song = s;
    return true;
  }
  if (!song.title[0] || now - songAt < 300000) return false;      // no news for five minutes
  song = {};
  return true;
}

// A touch goes to the buttons first, then to the figure.
static void touched(uint32_t now) {
  int x = 0, y = 0;
  if (touchMap.ready()) touchMap.find(touch.rawX(), touch.rawY(), x, y);
  if (touchMap.ready() && tapped && talk.onMenu(x, y)) return go(View::Pages, now);
  if (touchMap.ready() && tapped && songShown && brain.resting() && x < SONG_X + 32 && y > SONG_Y - 32 && y < SONG_Y + 27) { go(View::Pages, now); return menu->open(now, Menu::Listening); }
  if (touchMap.ready() && tapped && stripWide && brain.resting() && abs(x - 160) <= min(stripWide / 2 + 6, 88) && y > STRIP_Y - 14) { if (cut == PageOpen) return Phones::close(); go(View::Pages, now); return menu->open(now, cut == NoWifi ? Menu::Wifi : cut ? Menu::Phones : Menu::Listening); }
  bool button = touchMap.ready() && talk.over(x, y);
  brain.rub(touch.rubbing() && !button, now);
  if (!(tapped || (button && touch.let()))) return;
  if (!button) {
    if (brain.skip(now)) return;                       // nobody has to wait for the end of it
    if (brain.missed("text") && !brain.knocking()) { openNote(now); brain.forget("text"); return; }
    int notes = brain.missed("text");                 // the knock is answered; the notes still wait
    brain.forget("text");
    brain.tap(now);
    while (notes-- > 0) brain.keep("text");
    return;
  }
  if (talk.answering()) brain.answered(now, talk.about());
  if (talk.onWrite(x, y)) { talk.close(); go(View::Pages, now); return menu->write(now); }
  const TalkReply* sent;
  talk.tap(x, y, now, sent);
  if (sent) say(*sent, now);
}

// Shows the buttons that fit now. true = they changed, so everything is drawn again.
static bool buttons(uint32_t now) {
  static uint32_t heard = 0, look = 0, since = ~0u;      // since = the visit to the room these buttons were made for
  if (brain.shown() != heard) {
    heard = brain.shown();
    if (brain.speaking()) { const TalkAfter* a = talk.heard(brain.speaking(), now); brain.setLow(a && a->low, now); }
  }
  talk.update(now, touchMap.ready() && brain.resting() && !brain.asleep(), hour);
  static uint32_t joinedAt = 0, onAt = 0;                // a short break is not worth a word
  if (Home::state() == Home::Joined) joinedAt = now;
  if (Home::state() != Home::Joined || Phones::open() || Away::state() == Away::On) onAt = now;
  Cut c = !Away::joined() ? Fine : Phones::open() ? PageOpen : now - joinedAt > 45000 ? NoWifi : now - onAt > 60000 ? NoLine : Fine;
  bool other = hearSong(now);
  other |= c != cut;
  cut = c;
  if (talk.look() == look && since == viewAt && !other) return false;
  since = viewAt;
  look = talk.look();
  Talk::Piece p[Talk::PIECES];
  Player::Top top[Talk::PIECES];
  int n = talk.pieces(p);
  for (int i = 0; i < n; i++) { char name[24]; snprintf(name, sizeof name, "say-%s", p[i].clip); top[i] = { CHARACTER.find(name), p[i].x, p[i].y }; }
  if (!player.setTop(top, n)) Serial.println("No room for the buttons");
  songShown = false;
  stripWide = 0;
  if (n == 3 && !cut && song.title[0]) {
    uint8_t art[Away::COVER];
    bool have = Away::cover(art, song.cover);
    uint8_t* to = player.addTop(SONG_X - Menu::DISC / 2, SONG_Y - Menu::DISC / 2, Menu::DISC, Menu::DISC, Menu::discColors(have ? art : nullptr));
    if (to) { Menu::disc(to, have ? art + 32 : nullptr); songShown = true; }
  }
  if (n == 3 && (cut || song.title[0])) {
    const char* say = cut == PageOpen ? "Tap to go online" : cut == NoWifi ? "No Wi-Fi. Tap here" : cut ? "Wi-Fi is on, no internet" : nullptr;
    int w = menu->ribbon(nullptr, 0, 0, say);
    uint8_t* to = player.addTop(160 - w / 2, STRIP_Y, w, STRIP_H, Menu::ribbonColors());
    if (to) { menu->ribbon(to, w, STRIP_H, say); stripWide = w; }
  }
  player.redrawAll();
  return true;
}

static bool receive(uint32_t now) {                    // an unknown action does nothing
  static Message m;
  static uint32_t at = 0;
  static bool mine = false;
  static bool holding = false;                         // one that waits because she still has three to play
  bool any = false;
  for (;;) {
    int64_t sent;
    if (!holding) {
      mine = false;
      if (Phones::take(m)) at = clockNow;
      else if (Away::take(m, sent, mine)) at = clockNow ? sent + (clockNow - time(nullptr)) : 0;
      else return any;
    }
    if (mine) { Phones::said(m.action, at, m.text); note(m.action, true, at, m.text); continue; }       // he said it himself, in Discord
    if (!strcmp(m.action, "text")) { letter(m.text, at, now); any = true; continue; }
    Brain::Answer a = brain.act(m.action, now);
    holding = a == Brain::Busy;
    if (holding) return any;
    if (a == Brain::Ok) {
      note(m.action, false, at);
      cameNew = any = true;
    }
  }
}

// Typed words go to her phones, on the hotspot and anywhere.
static void write(const char* words, uint32_t now) {
  Phones::said("text", clockNow, words);
  Away::said("text", words);
  note("text", true, clockNow, words);
  brain.setLow(false, now);
}

static void tell() {
  static int missed = brain.missed();
  if (missed != brain.missed()) { missed = brain.missed(); newsAt = millis() | 1; }
  Phones::publish({ brain.asleep(), brain.knocking(), brain.taps(), brain.answers(), brain.missed(), brain.working() });
}

static void keepDiary() {
  size_t n = sizeof(Diary::Share) + diary.size();            // in one piece: a power cut must not pair a list with older names
  std::unique_ptr<uint8_t[]> b(new (std::nothrow) uint8_t[n]);
  if (b) {
    memcpy(b.get(), &diary.share(), sizeof(Diary::Share));
    memcpy(b.get() + sizeof(Diary::Share), diary.data(), diary.size());
  }
  if (!b || store.putBytes("plans", b.get(), n) != n) return (void)Serial.println("The reminders could not be saved");
  if (store.isKey("diary")) store.remove("diary");           // how they were kept before
}

// Festivals and dates of the year ahead, for the phones. The board knows the rules, so it sends the days: one entry each, when they change.
static const int SHOW = 10;
static uint32_t told[SHOW] = {};                          // what the calendar has of them
static int nextDay = 0;                                 // which of them is looked at next
static void tellDays() { memset(told, 0, sizeof told); nextDay = 0; }
static bool upcoming(Diary::Row& r) {
  int& at = nextDay;
  static Plan::Coming list[SHOW];
  if (at == 0) memset(list, 0, sizeof list);
  static int n = 0;
  if (at == 0) n = plan.coming(clockNow, list, SHOW);
  int i = at;
  at = (at + 1) % SHOW;
  char t[120] = "";
  if (i < n) menu->dated(list[i], t, sizeof t);
  r = {};
  int k = i < n ? snprintf(r.words, sizeof r.words, "v=1&d=%d&o=%d&t=", (int)(clockNow / 86400) + list[i].days, (list[i].festival && list[i].festival->off) || list[i].extra) : 0;
  if (i >= n || !writeWords(t, r.words + k, sizeof r.words - k)) strcpy(r.words, "v=1&x=1");
  uint32_t sum = 2166136261u;
  for (const char* c = r.words; *c; c++) sum = (sum ^ (uint8_t)*c) * 16777619u;
  if (sum == told[i]) return false;
  snprintf(r.id, sizeof r.id, "coming%c%c", 'a', 'a' + i);
  r.v = (uint64_t)time(nullptr) * 1000;
  if (!Away::share(r)) { at = i; return false; }
  told[i] = sum;
  return true;
}

// Reminders go to the phones and come from them. The calendar in AWS is the one that counts; this board keeps the nearest ones.
static void sharing(uint32_t now) {
  static uint32_t at = 0, sentAt = 0;
  static int32_t askedDay = 0;
  static int from = -1;
  static Diary::Row r;
  if (now - at < 400 || !clockNow || time(nullptr) < 1780000000 || (view == View::Pages && menu->busy())) return;      // not while a reminder is being written here
  at = now;
  if (Away::freshCalendar()) { diary.tellAll(); tellDays(); }
  if (diary.stamp((uint64_t)time(nullptr) * 1000, esp_random)) { keepDiary(); sentAt = now - 20000; from = -1; }      // also without a line: the time of the change decides who wins
  if (Away::state() != Away::On) return;
  if (askedDay != clockNow / 86400) { if (askedDay) { Away::askAll(); tellDays(); } askedDay = clockNow / 86400; }
  bool changed = false;
  char by[Diary::BY], text[Diary::TEXT + 1];
  while (Away::shared(r)) {
    Diary::Heard h = diary.heard(r.id, r.v, r.words, clockNow / 86400, by, text, r.live);
    changed |= h != Diary::Nothing;
    if (h != Diary::Finished) continue;
    char* phone = strchr(by, '~');
    if (phone) *phone++ = 0;
    char s[Log::TEXT + 1];
    snprintf(s, sizeof s, "\xE2\x9C\x85 %s finished: %s", *by ? by : TALK_HER, text);
    Away::said("done", s, phone ? phone : "");
    letter(s, clockNow, now);
  }
  if (changed && view == View::Pages) { if (menu->page() == Menu::Due) go(View::People, now); else { menu->changed(); menu->draw(screen); screen.flush(); } }      // drawn at once: a tap must never meet an old list
  if (changed) keepDiary();
  if (now - sentAt < (from == -1 ? 20000 : 700) && !changed) return;
  sentAt = now;
  int i = diary.unsent(max(from, -1), TALK_HIM, r);
  if (i >= 0) { if (Away::share(r)) from = i; }
  else from = upcoming(r) ? -2 : -1;
}

// What she does for a reminder: the clip with the same picture, else a wave.
// The cover of the song, square, on its page.
static void coverAt(int x, int y) {
  uint8_t art[Away::COVER];
  if (!Away::cover(art, song.cover)) return;
  const int N = Player::COVER;
  uint16_t line[N];
  screen.window(x, y, N, N);
  for (int r = 0; r < N; r++) {
    for (int i = 0; i < N; i++) { int c = art[32 + (r * N + i) / 2] >> (i & 1 ? 0 : 4) & 15; line[i] = art[2 * c] << 8 | art[2 * c + 1]; }
    screen.row(line, N);
  }
}

static const char* greeting(const char* words) {
  for (auto& a : ACTIONS) if (!strncmp(a.emoji, words, strcspn(words, " "))) return a.id;
  return "wave";
}

// The menu. She waits behind it, and comes back for a new message unless something is being typed.
static void pages(uint32_t now) {
  Menu::Facts& f = menu->facts;
  static String keyCode;
  if (keyCode.length() && menu->page() != Menu::KeyCode) { keyCode = ""; Away::closePairing(); }
  if (Away::takePaired()) return go(View::Added, now);
  receive(now);
  if (cameNew && menu->untouched(now, 15000)) return go(View::People, now);      // it does not interrupt; the page has to be left alone for a while
  if (menu->idle(now)) return go(View::People, now);
  followDay(now);
  tell();
  if (hearSong(now) && menu->page() == Menu::Listening) menu->changed();
  static uint32_t checked = 0;
  if (now - checked > 300 || viewAt == now) {
    checked = now;
    Menu::Net net = (Menu::Net)Home::state();
    String name = Home::name();
    bool other = f.now / 60 != clockNow / 60 || f.fresh != brain.missed() || f.phones != Phones::count() || f.done != ticked || f.net != net || name != f.netName || f.away != (Menu::Reach)Away::state() || f.awayPhones != Away::count() || f.helper != Away::helper();
    f.now = clockNow;
    f.fresh = brain.missed();
    f.phones = Phones::count();
    f.done = ticked;
    f.net = net;
    f.netReason = Home::reason();
    f.netSignal = Home::signal();
    f.away = (Menu::Reach)Away::state();
    f.awayPhones = Away::count();
    f.helper = Away::helper();
    strlcpy(f.netName, name.c_str(), sizeof f.netName);
    if (menu->page() == Menu::Wifi && f.near < 0) { f.near = Home::nearby(f.nearName, Menu::NEAR); other |= f.near >= 0; }
    if (other && !menu->typing() && menu->page() != Menu::PageCode && menu->page() != Menu::KeyCode) menu->changed();
  }
  if (tapped || touch.let()) {
    int x, y;
    if (tapped && menu->page() == Menu::Message1 && !menu->mine()) brain.answered(now, menu->about());
    if (tapped && (menu->page() == Menu::Messages || (menu->page() == Menu::Message1 && !menu->mine() && !strcmp(menu->about(), "text")))) brain.forget("text");
    touchMap.find(touch.rawX(), touch.rawY(), x, y);
    menu->tap(x, y, now);
  }
  Menu::Wish w = menu->take();
  switch (w.what) {
    case Menu::Close: return go(View::People, now);
    case Menu::Say: go(View::People, now); if (!brain.resting() || brain.asleep()) brain.react("idle", now); talk.offer(now); return;
    case Menu::Play: go(View::People, now); brain.actNow(w.id, now); return;
    case Menu::Reply:
      for (auto& r : TALK_REPLIES) if (!strcmp(r.id, w.id)) {
        bool acted = strcmp(r.does, "forme");              // a kiss is worth seeing; for the rest it is enough to know that it went
        talk.close();
        say(r, now, acted);
        if (acted) break;
        return menu->sent(now, r.icon, r.text);
      }
      return go(View::People, now);
    case Menu::Send: write(menu->words(), now); return menu->sent(now, "", menu->words());
    case Menu::Keep: {
      bool ok = diary.set(w.number, menu->entry(), clockNow / 86400);
      if (ok) keepDiary();
      menu->saved(ok);
      break;
    }
    case Menu::Drop: diary.remove(w.number); keepDiary(); menu->changed(); break;
    case Menu::Done: {
      char s[Log::TEXT + 1];
      snprintf(s, sizeof s, "\xE2\x9C\x85 " TALK_HIM " finished: %s", diary.entry(w.number).text);
      Away::said("done", s);
      diary.done(w.number, clockNow / 86400);
      keepDiary();
      return go(View::People, now);
    }
    case Menu::Later: diary.later(w.number, clockNow, 10); return go(View::People, now);
    case Menu::Tick: tick(ticked ^ 1 << w.number); f.done = ticked; menu->changed(); break;
    case Menu::Join: Home::join(menu->network(), menu->password()); menu->open(now, Menu::Wifi); viewAt = now; break;
    case Menu::Leave: Home::leave(); break;
    case Menu::EraseAll: return forgetAll(now);
    case Menu::Look: f.near = -1; break;
    case Menu::AddPhone: return go(View::Join, now);
    case Menu::Aim: return go(View::Aim, now);
    case Menu::NewKey: keyCode = Away::openPairing(); break;
    case Menu::DropPhone: Away::remove(w.number); break;
    case Menu::Nothing: break;
  }
  uint32_t began = micros();
  screen.wireUs();
  if (menu->draw(screen)) {
    screen.flush();
    Meter::picture(micros() - began, screen.wireUs(), 0);
    if (menu->page() == Menu::PageCode || menu->page() == Menu::KeyCode) qr(menu->page() == Menu::KeyCode ? keyCode : Away::page(), Menu::CODE_X, Menu::CODE_Y, Menu::CODE);
    if (menu->page() == Menu::Listening && song.link[0]) qr(String("https://open.spotify.com/") + song.link, Menu::SONG_X, Menu::SONG_Y, Menu::SONG);
    if (menu->page() == Menu::Listening) coverAt(272, 4);
    if (!menu->fits()) Serial.println("This page is too full");
  }
  delay(2);
}

static void people(uint32_t now) {
  static int shownClip = -1, shownFrame = -1, shownMissed = 0;
  touched(now);
  if (view != View::People) return;
  if (Away::takePaired()) return go(View::Added, now);     // the helper, over the cable
  receive(now);
  followDay(now);
  brain.update(now);
  if (noteCame && brain.resting() && !talk.offering()) return openNote(now);
  static int told = -1;                                // the reminder that she waved for; its page opens when she is done
  int due = diary.waiting();
  if (due < 0) told = -1;
  else if (told == due && (brain.resting() || now - viewAt > 8000)) { told = -1; go(View::Pages, now); menu->openDue(now, due); return; }
  else if (told != due && brain.shown() && (brain.resting() || brain.asleep())) { told = due; brain.actNow(greeting(diary.entry(due).text), now); viewAt = now; }
  bool changed = buttons(now);
  tell();
  if (brain.clip() == shownClip && brain.missed() == shownMissed && brain.frame() == shownFrame && !changed) { delay(2); return; }
  bool fresh = brain.clip() != shownClip || changed;
  int skipped = fresh ? 0 : max(brain.frame() - shownFrame - 1, 0);
  uint32_t began = micros();
  screen.wireUs();
  if (fresh && shownMissed) player.redrawAll();        // takes the heart away
  shownMissed = brain.missed();
  shownClip = brain.clip();
  shownFrame = brain.frame();
  if (!player.show(shownClip, shownFrame, screen)) Serial.printf("picture %d/%d is damaged\n", shownClip, shownFrame);
  showBadge(fresh);
  screen.flush();
  Meter::picture(micros() - began, screen.wireUs(), skipped);
}

static void backlight(uint32_t now) {
  static uint32_t at = 0;
  if (now - at < 12) return;
  at = now;
  Away::mood(!brain.asleep());
  int want = view == View::People && brain.asleep() ? BRIGHT_ASLEEP : BRIGHT_AWAKE;
  if (light == want) return;
  light += constrain(want - light, -3, view == View::People && brain.arriving() ? 2 : 12);
  screen.light(light);
}

void setup() {
  Serial.begin(115200);
  pinMode(BOARD.button, INPUT_PULLUP);
  for (int p : BOARD.keepHigh) if (p >= 0) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  store.begin("people", false);
  menu = new Menu(CHARACTER, FONTS, LISTS, plan, history, diary);
  menu->facts.song = song.title;
  menu->facts.singer = song.by;
  menu->facts.songLink = song.link;
  auto kept = [](const char* name, size_t most, size_t exact, auto use) {      // memory only while it is read
    size_t n = store.getBytesLength(name);
    if (!n || n > most || (exact && n != exact)) return;
    void* b = malloc(n);
    if (b) { store.getBytes(name, b, n); use(b, n); }
    free(b);
  };
  if (store.isKey("plans")) kept("plans", sizeof(Diary::Share) + sizeof(Diary::Entry) * Diary::KEEP, 0, [](void* b, size_t n) {
    const size_t S = sizeof(Diary::Share);
    if (n >= S && diary.load((uint8_t*)b + S, n - S)) diary.loadShare(b, S);
  });
  else kept("diary", sizeof(Diary::Entry) * Diary::KEEP, 0, [](void* b, size_t n) { diary.load(b, n); });
  kept("history", sizeof(Log::Entry) * Log::KEEP, 0, [&](void* b, size_t n) {
    history.load(b, n);                                                        // fails when there are typed words, which come next
    kept("typed", Log::TYPED, Log::TYPED, [&](void* t, size_t) { history.load(b, n, t); });
  });
  int look = store.getInt("look", -1);
  screen.begin(look);
  touch.begin();
  if (store.getBytesLength("touch") == sizeof touchMap) store.getBytes("touch", &touchMap, sizeof touchMap);
  Phones::Setup s;
  s.wifiName = WIFI_NAME;
  s.page = PAGE;
  s.pageSize = sizeof PAGE;
  s.actions = ACTIONS;
  s.actionCount = brain.actionCount();
  s.pairMs = CARD_MS;
  s.timezone = TIMEZONE;
  Away::begin(TALK_HIM, TALK_HER, ADDON_COVER ? Away::Covers : ADDON_SPOTIFY ? Away::Titles : Away::NoMusic);
  Phones::begin(s);
  if (!brain.ready()) Serial.println("The character pack is missing a clip");
  uint32_t now = millis();
  loadMissed();
  loadPlan();
  brain.begin(now);
  go(look < 0 ? View::Setup : touchMap.ready() ? View::People : View::Aim, now);
  Serial.printf(PRODUCT_NAME " | screen %s, option %d | %d phones | free memory %u\n", screen.chip(), screen.look(), Phones::count() + Away::count(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
  vTaskPrioritySet(nullptr, 6);          // this task draws and feels, on processor 1. The internet has processor 0; its AWS task may use both, so it must rank below this one
  enableLoopWDT();                       // restarts the board if the drawing ever hangs for 5 seconds
}

// Every picture once, as fast as possible.
static void drawAll() {
  uint32_t n = 0, wire = 0, worst = 0, began = micros();
  const char* where = "";
  screen.wireUs();
  for (int c = 0; c < CHARACTER.clipCount; c++) {
    bool again = CHARACTER.clips[c].count <= 10;        // signs and cards; and clips that differ only in their sign
    for (int k = 0; k < c; k++) again |= CHARACTER.clips[k].first == CHARACTER.clips[c].first;
    if (again) continue;
    for (int f = 0; f < CHARACTER.clips[c].count; f++) {
      uint32_t t = micros();
      if (!player.show(c, f, screen)) Serial.printf("picture %d/%d is damaged\n", c, f);
      screen.flush();
      feedLoopWDT();                                   // this takes longer than the watchdog waits
      t = micros() - t;
      wire += screen.wireUs();
      n++;
      if (t > worst) { worst = t; where = CHARACTER.clips[c].name; }
    }
    Serial.printf("%s ", CHARACTER.clips[c].name);
    delay(1);
    feedLoopWDT();
  }
  Serial.printf("[meter] all %lu pictures: %.2f ms each, of which the screen wires %.2f, worst %.1f in %s\n", n, (micros() - began) / 1000.0 / n, wire / 1000.0 / n, worst / 1000.0, where);
}

// The Raspberry Pi asks for its own code over the USB cable, as a line: !helper. The answer holds a key, so it is given only when asked for.
static void helperCode() {
  String code = Away::state() == Away::On ? Away::openPairing(true) : "";
  if (code.length()) Serial.println("[helper] " + Away::page() + " " + code);
  else Serial.println(Away::state() == Away::On ? "[helper] full" : "[helper] wait");
}

// A board code from AWS can also come over the USB cable, as a line: !join CODE. Then nobody has to carry it to a phone.
// Everything from the cable is read here, so no letter of a code can go missing. Gives the last letter outside such a line, or 0.
static char cable(uint32_t now) {
  char letter = 0;
  static char line[140];
  static size_t n = 0;
  static uint32_t at = 0;
  if (n && now - at > 2000) n = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (!n && c != '!') { if (c > ' ') letter = c; continue; }
    at = now;
    if (c != '\n' && c != '\r') { if (n < sizeof line - 1) line[n++] = c; continue; }
    line[n] = 0;
    n = 0;
    if (!strncmp(line, "!join ", 6)) Serial.println(Away::join(line + 6) ? "[aws] a code came over the cable" : "[aws] that is not a board code");
    if (ADDON_DISCORD && !strcmp(line, "!helper")) helperCode();
    memset(line, 0, sizeof line);
  }
  static int told = -1;
  static const char* const WORDS[] = { "off", "waiting for Wi-Fi", "joining", "connecting", "connected", "that code did not work", "joining did not work" };
  if (Away::state() != told) { told = Away::state(); Serial.printf("[aws] %s, free memory %u, largest piece %u\n", WORDS[told], (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)); }
  return letter;
}

void loop() {
  uint32_t now = millis();
  tapped = touch.tapped(now);
  if (tapped) Meter::tapped();
  char letter = cable(now);
  Meter::round(now, letter);
  switch (letter) {
    case 'b': drawAll(); go(View::People, now); break;
    case 'w': WiFi.disconnect(); break;
  }
  bootButton(now);
  if (view == View::People) people(now); else if (view == View::Pages) pages(now); else cards(now);
  sharing(now);
  if (Away::stuck() && view == View::People && brain.resting() && diary.waiting() < 0 && !brain.missed() && !newsAt) { Serial.println("[aws] starting again, for tidy memory"); delay(100); ESP.restart(); }
  backlight(now);
  keepLater(now);
}
