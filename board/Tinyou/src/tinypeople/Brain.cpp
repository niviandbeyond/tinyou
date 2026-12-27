#include "Brain.h"
#include <initializer_list>
#include <string.h>

Brain::Brain(const Character& who, const Action* actions, int count, Rules rules)
    : who_(who), actions_(actions), count_(count), rules_(rules) {
  arrive_ = who.find("arrive"); idle_ = who.find("idle"); fall_ = who.find("fall"); giggle_ = who.find("giggle");
  sulk_ = who.find("sulk"); knock_ = who.find("knock"); hug_ = who.find("hug");
  sleepIn_ = who.find("sleepIn"); sleep_ = who.find("sleep"); wake_ = who.find("wake");
  low_ = who.find("low");              // may be missing too
  work_ = who.find("work");            // may be missing: then it just stays idle
  ready_ = true;
  for (int c : { arrive_, idle_, fall_, giggle_, sulk_, knock_, hug_, sleepIn_, sleep_, wake_ }) if (c < 0) ready_ = false;
  for (int i = 0; i < count; i++) if (who.find(actions[i].clip) < 0) ready_ = false;
}

void Brain::begin(uint32_t now) {
  active_ = now;
  play(arrive_, now);
}

void Brain::play(int clip, uint32_t now) {
  if (clip == knock_ && !knocks_) knocks_ = rules_.knocks;
  clip_ = clip;
  says_ = -1;
  cut_ = false;
  frame_ = 0;
  start_ = now;
}

void Brain::skipTo(int ms, uint32_t now) {
  if ((int)(now - start_) < ms) start_ = now - ms;
}

// Idle can be cut short except while the head is turned, so nothing jumps.
bool Brain::restful() const { return clip_ == work_ || clip_ == low_ || (clip_ == idle_ && (frame_ < 1.3f * who_.fps || frame_ > 2.75f * who_.fps)); }

void Brain::next(uint32_t now) {
  if (clip_ == knock_ && knocks_ && --knocks_) { int s = says_; play(knock_, now); says_ = s; return; }
  live_ = false;
  if (clip_ == sleepIn_) { play(sleep_, now); if (!waking_ && !replaying_) return; }
  if (clip_ == sleep_) {
    play(waking_ || replaying_ ? wake_ : sleep_, now);
    waking_ = false;
    return;
  }
  if (annoyed_) { annoyed_ = false; play(sulk_, now); return; }
  if (rubbing_) { play(giggle_, now); return; }
  if (waiting_) {
    int c = queue_[0], from = from_[0];
    waiting_--;
    memmove(queue_, queue_ + 1, waiting_);
    memmove(from_, from_ + 1, waiting_);
    play(c, now);
    if (from != 255) say(from);
    live_ = true;
    return;
  }
  if (replaying_) {
    int i = replay_[0];
    memmove(replay_, replay_ + 1, --replaying_);
    active_ = now;
    play(who_.find(actions_[i].clip), now);
    say(i);
    if (clip_ == knock_) knocks_ = 1;               // an old knock is shown once
    return;
  }
  uint32_t quiet = now - active_;
  if (isLow_ && now - lowAt_ > rules_.lowMs) isLow_ = false;
  if (isLow_ && low_ >= 0 && day_ != Day::Night) { play(low_, now); return; }
  if (day_ == Day::Work && work_ >= 0) play(quiet > rules_.backToWorkMs ? work_ : idle_, now);
  else play(quiet > (day_ == Day::Night ? rules_.backToBedMs : rules_.sleepAfterMs) ? sleepIn_ : idle_, now);
}

void Brain::update(uint32_t now) {
  if (rubbing_) active_ = now;
  if (restful() && (waiting_ || rubbing_)) next(now);
  frame_ = (now - start_) * who_.fps / 1000;
  if (frame_ >= who_.clips[clip_].count) next(now);
}

void Brain::setDay(Day d, uint32_t now) {
  if (d == day_) return;
  day_ = d;
  if (d == Day::Free) active_ = now;                // a fresh start, so it does not fall asleep at once
  if (d != Day::Night && asleep()) waking_ = true;
  if (clip_ == work_ && work_ >= 0) next(now);
}

bool Brain::remind(const char* id, uint32_t now) {
  int c = clipOf(id);
  if (c < 0) c = who_.find(id);                     // celebrations have no button
  if (c < 0 || asleep() || !resting() || waiting_) return false;
  live_ = false;
  play(c, now);
  return true;
}

int Brain::placeOf(const char* id) const {
  for (int i = 0; i < count_; i++) if (!strcmp(actions_[i].id, id)) return i;
  return -1;
}

int Brain::clipOf(const char* id) const {
  int i = placeOf(id);
  return i < 0 ? -1 : who_.find(actions_[i].clip);
}

bool Brain::keep(const char* id) {
  int i = placeOf(id);
  if (i < 0) return false;
  if (missed_ == KEEP) memmove(kept_, kept_ + 1, --missed_);
  kept_[missed_++] = i;
  return true;
}

bool Brain::actNow(const char* id, uint32_t now) {
  int c = clipOf(id);
  if (c < 0) return false;
  active_ = now;
  waiting_ = knocks_ = replaying_ = 0;
  waking_ = annoyed_ = live_ = false;
  play(c, now);
  return true;
}

Brain::Answer Brain::act(const char* id, uint32_t now) {
  int c = clipOf(id);
  if (c < 0) return Unknown;
  if (waiting_ >= (int)sizeof queue_) return Busy;
  keep(id);
  if (c == sleepIn_ && asleep()) return Ok;
  active_ = now;
  if (asleep()) waking_ = true;
  if (knocks_) knocks_ = 1;             // a new wish ends the knocking after this round
  from_[waiting_] = placeOf(id);
  queue_[waiting_++] = c;
  return Ok;
}

void Brain::answered(uint32_t now, const char* id) {      // the others stay until somebody looks at them
  active_ = now;
  for (int i = missed_; i--;) if (!strcmp(missedId(i), id)) { memmove(kept_ + i, kept_ + i + 1, --missed_ - i); return; }
}

void Brain::forget(const char* id) {
  int n = 0;
  for (int i = 0; i < missed_; i++) if (strcmp(missedId(i), id)) kept_[n++] = kept_[i];
  missed_ = n;
}

bool Brain::skip(uint32_t now) {
  if (knocks_ || resting() || (says_ < 0 && !cut_) || now - start_ < 500) return false;
  if (says_ >= 0) { taps_++; if (live_) answered(now, actions_[says_].id); }
  active_ = now;
  next(now);
  return true;
}

bool Brain::react(const char* clip, uint32_t now) {
  int c = who_.find(clip);
  if (c < 0) return false;
  active_ = now;
  live_ = false;
  play(c, now);
  cut_ = true;
  return true;
}

void Brain::setLow(bool low, uint32_t now) {
  isLow_ = low;
  lowAt_ = now;
  if (!low && clip_ == low_ && low_ >= 0) next(now);
}

void Brain::tap(uint32_t now) {
  active_ = now;
  if (missed_) {                        // somebody is here now: show what they missed, oldest first
    int fresh = waiting_ + live_;       // these are playing now or about to, so they are not missed
    replaying_ = missed_ > fresh ? missed_ - fresh : 0;
    memcpy(replay_, kept_, replaying_);
    missed_ = 0;
    if (resting() && replaying_) {
      taps_++;
      if (clip_ == sleep_) { waking_ = false; play(wake_, now); } else next(now);
      return;
    }
  }
  tapAt_[taps_++ % 8] = now;
  if (clip_ == sleep_) { waking_ = false; play(wake_, now); return; }
  if (clip_ == sleepIn_) { waking_ = true; return; }
  if (knocks_) {                        // the knock is answered
    knocks_ = 0;
    answers_++;
    if (waiting_ < (int)sizeof queue_) { memmove(queue_ + 1, queue_, waiting_); memmove(from_ + 1, from_, waiting_); queue_[0] = hug_; from_[0] = 255; waiting_++; }
    if (clip_ == knock_) skipTo(2200, now);
    return;
  }
  if (clip_ == sulk_ || clip_ == giggle_ || clip_ == wake_ || clip_ == arrive_) return;
  int recent = 0;
  for (uint32_t i = 0; i < 8 && i < taps_; i++) recent += now - tapAt_[i] < rules_.annoyMs;
  if (recent >= rules_.annoyTaps) { annoyed_ = true; if (resting()) next(now); return; }
  if (resting()) play(fall_, now);
}

void Brain::rub(bool on, uint32_t now) {
  if (on && !rubbing_) {
    annoyed_ = false;
    memset(tapAt_, 0, sizeof tapAt_);
    for (auto& t : tapAt_) t = now - rules_.annoyMs;
    if (clip_ == sulk_) {                           // a rub makes up for the poking
      if (now - start_ < 1300) play(giggle_, now);  // still standing there
      else if (now - start_ > 2000) skipTo(2900, now);
    }
  }
  rubbing_ = on;
}
