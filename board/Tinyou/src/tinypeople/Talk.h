#pragma once
#include <stdint.h>

// The conversation on the desk screen: which replies to offer, and what a tap on them means.
// No Arduino code, no words and no names: the sketch gives the lists (see talk.h, made from render/talk.json).
struct TalkReply { const char* id; const char* does; const char* icon; const char* text; };   // does = the clip that plays here once it is sent
struct TalkAfter { const char* action; bool low; const char* reply[3]; };  // what fits after this message; low = a hard moment
struct TalkTime { uint8_t hour; const char* reply[3]; };                // what fits from this hour on
struct TalkMore { const char* reply[3]; };
struct TalkLists {
  const TalkReply* replies; int replyCount;
  const TalkAfter* after; int afterCount;
  const TalkTime* times; int timeCount;
  const TalkMore* more; int moreCount;
};

class Talk {
 public:
  struct Piece { const char* clip; int16_t x, y; };                     // a button and its middle
  static const int PIECES = 5;
  // Page `page` of the replies that fit `after` (may be nullptr) at this hour, always three. Pages start again after the last.
  static const char* const* fitting(const TalkLists& l, const TalkAfter* after, int page, int hour);
  static const TalkAfter* after(const TalkLists& l, const char* action);
  explicit Talk(const TalkLists& l) : l_(l) {}

  const TalkAfter* heard(const char* action, uint32_t now);             // a message starts to play; its replies come when it ends
  void update(uint32_t now, bool resting, int hour);                    // hour -1 = not known
  bool tap(int x, int y, uint32_t now, const TalkReply*& sent);         // false = the tap is for the figure
  bool over(int x, int y) const;                                        // would tap() take it?
  bool onMenu(int x, int y) const { return resting_ && !open_ && x > 262 && y < 56; }   // the button in the top corner
  bool onWrite(int x, int y) const { return resting_ && open_ && x < 95 && y > 122 && y < 166; }  // the keyboard, instead of a ready answer
  const char* about() const { return last_ ? last_->action : ""; }       // the message that the replies belong to
  void offer(uint32_t now);                                             // opens the replies, as the speech bubble does
  void close();
  int pieces(Piece* out) const;                                         // what to draw now, 0 while the figure is busy
  uint32_t look() const { return look_; }                               // changes when pieces() does
  bool offering() const { return open_; }
  bool answering() const { return open_ && last_; }                     // the replies belong to a message

 private:
  static const uint32_t OPEN_MS = 45000, FRESH_MS = 3 * 3600000;        // replies close by themselves; a message can be answered for 3 hours
  const TalkLists& l_;
  const TalkAfter* last_ = nullptr;
  uint32_t lastAt_ = 0, openAt_ = 0, look_ = 1;
  bool due_ = false, open_ = false, resting_ = false;
  int page_ = 0, hour_ = -1;
  const char* const* choices() const { return fitting(l_, last_, page_, hour_); }
  int pages() const { return 1 + l_.moreCount + (last_ ? 1 : 0); }
};
