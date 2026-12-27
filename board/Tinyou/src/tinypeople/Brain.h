#pragma once
#include <stdint.h>
#include <string.h>
#include "Character.h"

// Decides which clip plays: what a tap, a rub or an action does, when to sulk, when to sleep.
// No Arduino code, so the desktop test runs the same rules.

// One thing a phone can ask for. The sketch owns the list; add a line to add an action.
struct Action { const char* id; const char* emoji; const char* label; const char* clip; bool listed = true; };   // listed = false: only offered as an answer

struct Rules {
  uint32_t sleepAfterMs = 600000;    // falls asleep when nobody plays for this long
  int knocks = 10;                   // how often it knocks before giving up
  int annoyTaps = 3;                 // this many taps ...
  uint32_t annoyMs = 12000;          // ... within this time makes it sulk
  uint32_t backToWorkMs = 20000;     // after play, so long until it sits at the desk again
  uint32_t backToBedMs = 60000;      // the same at night
  uint32_t lowMs = 6 * 3600000;      // a hard moment passes by itself after this long
};

// What part of the day it is. The sketch decides; without a clock it is always Free.
enum class Day { Free, Work, Night };

class Brain {
 public:
  Brain(const Character& who, const Action* actions, int count, Rules rules = Rules());
  bool ready() const { return ready_; }  // false = the character pack lacks a clip the rules need
  void begin(uint32_t now);
  void update(uint32_t now);             // call every loop
  void setDay(Day d, uint32_t now);
  bool remind(const char* id, uint32_t now);       // plays once when nothing else is going on; never counted as missed
  bool working() const { return day_ == Day::Work; }
  void tap(uint32_t now);
  void rub(bool on, uint32_t now);

  // Messages wait until somebody touches the screen, so nothing is lost while nobody is looking.
  static const int KEEP = 10;                      // when full, the oldest is dropped
  int missed() const { return missed_; }
  const char* missedId(int i) const { return actions_[kept_[i]].id; }
  bool keep(const char* id);                       // also used to put back what was saved
  // The message that is playing now, or nullptr. shown() counts them, so a new one is noticed.
  const char* speaking() const { return says_ < 0 ? nullptr : actions_[says_].id; }
  uint32_t shown() const { return shown_; }
  void answered(uint32_t now, const char* id);     // somebody replied to the newest message of this kind, so it was seen
  void forget(const char* id);                     // all of this kind were seen
  int missed(const char* id) const { int n = 0; for (int i = 0; i < missed_; i++) n += !strcmp(missedId(i), id); return n; }
  bool skip(uint32_t now);                         // ends a message, or what was played for one done here, before its time. false = nothing of that kind is playing
  bool react(const char* clip, uint32_t now);      // plays a clip for something done here
  void setLow(bool low, uint32_t now);             // a hard moment: looks down instead of standing about
  bool low() const { return isLow_; }
  bool resting() const { return clip_ == low_ || clip_ == idle_ || clip_ == sleep_ || clip_ == work_; }

  enum Answer { Ok, Busy, Unknown };
  Answer act(const char* id, uint32_t now);
  bool actNow(const char* id, uint32_t now);       // drops everything else and plays it at once
  void play(int clip, uint32_t now);

  int clip() const { return clip_; }
  int frame() const { return frame_; }
  bool arriving() const { return clip_ == arrive_; }
  bool asleep() const { return clip_ == sleep_ || clip_ == sleepIn_; }
  bool knocking() const { return knocks_ > 0; }
  uint32_t taps() const { return taps_; }          // phones watch these two counters
  uint32_t answers() const { return answers_; }    // knocks answered by a tap
  const Action* actions() const { return actions_; }
  int actionCount() const { return count_; }

 private:
  const Character& who_;
  const Action* actions_;
  int count_;
  Rules rules_;
  int arrive_, idle_, fall_, giggle_, sulk_, knock_, hug_, sleepIn_, sleep_, wake_, work_, low_;
  bool ready_;
  int clip_ = 0, frame_ = 0, knocks_ = 0, waiting_ = 0;
  uint8_t queue_[3], from_[3], kept_[KEEP], replay_[KEEP];   // from_, kept_ and replay_ hold places in actions_, from_ 255 = none
  int missed_ = 0, replaying_ = 0;
  Day day_ = Day::Free;
  int says_ = -1;
  uint32_t shown_ = 0, lowAt_ = 0;
  bool isLow_ = false;
  void say(int action) { says_ = action; shown_++; }
  bool cut_ = false;                  // the clip playing now is only an answer to something done here
  bool live_ = false;                 // the clip playing now is a message that just came in
  bool rubbing_ = false, waking_ = false, annoyed_ = false;
  uint32_t start_ = 0, active_ = 0, taps_ = 0, answers_ = 0, tapAt_[8] = {};
  void next(uint32_t now);
  void skipTo(int ms, uint32_t now);
  bool restful() const;
  int placeOf(const char* id) const;
  int clipOf(const char* id) const;
};
