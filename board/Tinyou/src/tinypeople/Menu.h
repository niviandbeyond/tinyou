#pragma once
#include <stdint.h>
#include "Brain.h"
#include "Diary.h"
#include "Log.h"
#include "Paper.h"
#include "Plan.h"
#include "Talk.h"

// The pages behind the menu button: messages, calendar, reminders, home Wi-Fi and phones.
// No Arduino code. It only draws and decides; the sketch carries out what take() returns.
struct MenuLists {
  const char* her;                      // who the messages come from
  const Action* actions; int actionCount;
  const TalkLists& talk;
};

class Menu {
 public:
  enum Page : uint8_t { Start, Messages, Message1, Replies, Calendar, Month, Reminders, Wifi, Keys, Phones, PageCode, KeyCode, Remove, Write, OneDay, Pick, Form, Due, Listening };
  enum What : uint8_t { Nothing, Close, Say, Play, Reply, Tick, Join, Leave, Look, AddPhone, Aim, NewKey, DropPhone, Send, Keep, Drop, Done, Later };
  struct Wish { What what = Nothing; const char* id = nullptr; int number = 0; };    // id: for Play and Reply; number: for Tick and DropPhone, and the place in the diary for Keep (-1 = new), Drop, Done and Later. For Send 1 = it answers a message
  enum Net : uint8_t { Off, Joining, Joined, WrongPassword, NotFound, Failed, NoAddress, Weak, Unsupported };       // the same order as Home::State
  enum Reach : uint8_t { AwayOff, AwayNoWifi, AwayJoining, AwayConnecting, AwayOn, AwayWrongCode, AwayFailed };     // the same order as Away::State
  static const int NEAR = 12;
  static const int CODE_X = 10, CODE_Y = 50, CODE = 180;                              // where the sketch draws the code on PageCode and KeyCode

  // What the pages show. The sketch keeps it up to date and calls changed() when something is different.
  struct Facts {
    int64_t now = 0;                    // local seconds, 0 = not known
    int fresh = 0, phones = 0;          // messages not seen yet; phones added
    uint16_t done = 0;                  // reminders ticked off today
    Net net = Off;
    int netReason = 0, netSignal = 0;   // for the small print when joining failed
    char netName[33] = "";
    Reach away = AwayOff;               // messages from anywhere
    int awayPhones = 0;
    int helper = -1;                    // which of them is the Discord bot
    int near = -1;                      // networks found, -1 = still looking
    char nearName[NEAR][33];
    const char *song = "", *singer = "", *songLink = "";     // what she plays now, "" = nothing
  } facts;

  Menu(const Character& who, const Font* fonts, const MenuLists& lists, const Plan& plan, const Log& log, const Diary& diary) : paper_(who, fonts), l_(lists), plan_(plan), log_(log), diary_(diary) {}
  void open(uint32_t now, Page p = Start);
  void changed() { top_ = 0; low_ = Paper::H; }
  void tap(int x, int y, uint32_t now);
  bool idle(uint32_t now) const { return page_ != Due && now - touched_ > (busy() || page_ == PageCode || page_ == KeyCode ? 180000u : 60000u); }     // nobody is using it
  bool typing() const { return page_ == Keys || page_ == Write; }
  bool busy() const { return typing() || page_ == Pick || page_ == Form; }        // something half finished would be lost
  void openDue(uint32_t now, int i) { open(now, Due); editing_ = i; }
  void saved(bool ok);                                   // after Keep: false = there was no room
  const Paper& paper() const { return paper_; }
  static const int SONG_X = 180, SONG_Y = 54, SONG = 120;                              // the sketch draws the code to the song here
  static const int RIBBON = 200;                         // the widest it gets
  int ribbon(uint8_t* to, int w = 0, int h = 0) const;   // the strip in the room: what she plays. Gives the width it needs; `to` null = only measure
  static const uint16_t* ribbonColors();
  const Diary::Entry& entry() const { return draft_; }   // for Keep
  void openNewest(uint32_t now, const char* id);         // the newest message of this kind from her
  Page page() const { return page_; }
  bool draw(RowSink& out);              // draws what changed; false = nothing did
  bool fits() const { return !paper_.full(); }
  Wish take() { Wish w = wish_; wish_ = {}; return w; }
  const char* network() const { return pick_; }          // for Join
  const char* password() const { return typed_; }
  const char* words() const { return typed_; }           // for Send
  void forgetTyped();
  void dated(const Plan::Coming& e, char* out, size_t room) const;      // "🎂 Birthday: Name"

 private:
  static const int LETTERS = 100;       // in a typed reply; a Wi-Fi password stops at 63
  struct Face { const char* icon; const char* text; };
  Paper paper_;
  const MenuLists& l_;
  const Plan& plan_;
  const Log& log_;
  const Diary& diary_;
  Diary::Entry draft_ = {};             // the reminder being made or changed
  int editing_ = -1;                    // its place in the diary, -1 = a new one
  int32_t day_ = 0;                     // the day that OneDay shows
  const char* hint_ = nullptr;          // why Save did not work
  bool noting() const { return page_ == Write && from_ == Pick; }
  int limit() const { return noting() ? 40 : page_ == Write ? LETTERS : 63; }
  int32_t today() const { return facts.now / 86400; }
  void add(int32_t day);
  void edit(int i);
  void step(int minutes);
  struct Row { int days, minute, i; };  // i = place in coming_, or -1 - place in the diary
  int shown_[4] = {};                   // what the rows on the page stand for
  void row(int y, int wide, const char* words, const char* small, bool strong = true, uint16_t back = 0);
  Page page_ = Start, from_ = Messages, home_ = OneDay;      // from_ = where Write was opened; home_ = where a reminder was opened
  Wish wish_;
  uint32_t touched_ = 0;
  int first_ = 0, chosen_ = 0, turn_ = 0, month_ = 0, keys_ = 0, top_ = 0, low_ = Paper::H;
  char pick_[33] = "", typed_[LETTERS + 1] = "", said_[Log::TEXT + 1] = "";
  Log::Entry open_ = {};                // the message on its own page; a new one may push the list along
  void go(Page p);
  void ask(What w, const char* id = nullptr, int number = 0) { wish_ = { w, id, number }; }
  void show(const Log::Entry& e);
  Face look(const char* id, bool mine) const;
  void icon(const char* emoji, int x, int y);
  void head(const char* title);
  void corner(int id, const char* words);
  const char* emojiIn(const char* s) const;               // the first one that has a picture, or nullptr
  int flow(const char* s, int font, int x, int y, int w, int step, bool draw);      // words over several lines, with emoji between them; gives the number of lines
  void rows(int count);                 // the arrows beside a list of four
  int here(int i) const { return first_ + i; }
  void empty(const char* a, const char* b, const char* c = "");
  void button(int id, int x, int y, int w, const char* words, bool strong = true);
  void start(); void messages(); void message(); void replies(); void calendar(); void month(); void reminders(); void wifi(); void keys(); void phones(); void codes(); void remove(); void oneDay(); void pick(); void form(); void due(); void listening();
};
