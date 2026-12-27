#include "Talk.h"
#include <string.h>

static const int TILE_X[3] = { 55, 160, 265 }, TILE_Y = 202, TILE_TOP = 166, MORE_X = 276, WRITE_X = 44, MORE_Y = 150, SPOT_X = 30, SPOT_Y = 208, MENU_X = 296, MENU_Y = 24;

const TalkAfter* Talk::heard(const char* action, uint32_t now) {
  const TalkAfter* a = after(l_, action);
  if (!a) return nullptr;
  last_ = a;
  lastAt_ = now;
  due_ = true;
  if (open_) { open_ = false; look_++; }
  return last_;
}

const TalkAfter* Talk::after(const TalkLists& l, const char* action) {
  for (int i = 0; i < l.afterCount; i++) if (!strcmp(l.after[i].action, action)) return &l.after[i];
  return nullptr;
}

void Talk::update(uint32_t now, bool resting, int hour) {
  hour_ = hour;
  if (last_ && now - lastAt_ > FRESH_MS) { last_ = nullptr; if (open_) { open_ = false; look_++; } }
  if (resting != resting_) { resting_ = resting; look_++; }
  if (due_ && resting) { due_ = false; open_ = true; page_ = 0; openAt_ = now; look_++; }
  if (open_ && now - openAt_ > OPEN_MS) { open_ = false; look_++; }
}

void Talk::offer(uint32_t now) { open_ = true; page_ = 0; openAt_ = now; look_++; }

void Talk::close() { due_ = false; if (open_) { open_ = false; look_++; } }

// Page 0 fits the message, if there is one; then what fits the hour; then the rest.
const char* const* Talk::fitting(const TalkLists& l, const TalkAfter* after, int page, int hour) {
  int p = page % (1 + l.moreCount + (after ? 1 : 0));
  if (after && p-- == 0) return after->reply;
  if (p == 0) {
    int t = l.timeCount - 1;                              // before the first hour of the list it is still last night
    if (hour < 0) t = l.timeCount > 1 ? 1 : 0;
    else for (int i = 0; i < l.timeCount; i++) if (hour >= l.times[i].hour) t = i;
    return l.times[t].reply;
  }
  return l.more[p - 1].reply;
}

int Talk::pieces(Piece* out) const {
  if (!resting_) return 0;
  if (!open_) { out[0] = { "heart", (int16_t)SPOT_X, SPOT_Y }; out[1] = { "talk", 320 - SPOT_X, SPOT_Y }; out[2] = { "menu", MENU_X, MENU_Y }; return 3; }
  const char* const* c = choices();
  for (int i = 0; i < 3; i++) out[i] = { c[i], (int16_t)TILE_X[i], TILE_Y };
  out[3] = { "more", MORE_X, MORE_Y };
  out[4] = { "write", WRITE_X, MORE_Y };
  return 5;
}

bool Talk::over(int x, int y) const { return resting_ && (open_ || (y > 165 && (x < 72 || x > 248))); }

bool Talk::tap(int x, int y, uint32_t now, const TalkReply*& sent) {
  sent = nullptr;
  if (!resting_) return false;
  const char* id = nullptr;
  if (open_) {
    openAt_ = now;
    if (y >= TILE_TOP) id = choices()[x < 107 ? 0 : x < 213 ? 1 : 2];
    else if (x > 225 && y > 122) { page_ = (page_ + 1) % pages(); look_++; return true; }
    else { close(); return true; }                        // a tap beside the buttons puts them away
  } else if (y > 165 && x < 72) {
    id = "heart";
  } else if (y > 165 && x > 248) {
    open_ = true;
    page_ = 0;
    openAt_ = now;
    look_++;
    return true;
  } else {
    return false;
  }
  for (int i = 0; i < l_.replyCount; i++) if (!strcmp(l_.replies[i].id, id)) sent = &l_.replies[i];
  if (open_) last_ = nullptr;                             // answered
  close();
  return true;
}
