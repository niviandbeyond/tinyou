#pragma once
#include <stddef.h>
#include <stdint.h>
#include "Brain.h"

// The day and the year: work hours, bedtime, reminders and important dates. No Arduino code, so it is tested on a desktop.
// As text:  work=0900-1700&days=12345&night=2200-0700&wish=1&r=0800breakfast&d=0314birthday~Name
//  - days: 0 is Sunday. The same start and end means never. r and d may repeat.
//  - The name after ~ is only for the phone page: letters, digits and - . _ %, so it can hold any URL-encoded text.
//  - wish=0 turns the festival wishes off. off=0 means that public holidays are workdays like any other.
//  - f=diwali~20291105 moves a festival or holiday in that year, f=diwali~0 leaves it out. f may repeat.
//  - Fields this version does not know are skipped.

// A festival or public holiday, and the rule for its day. The list comes from pictures/festivals.json.
struct Festival {
  enum When : uint8_t { Date, Weekday, Easter, List };
  const char* id;                                       // also the clip for the day, if there is a wish
  const char* eve;                                      // the clip for the evening before; nullptr = no wish, it only stands in the calendar
  const char* icon;
  const char* name;
  When when;
  uint8_t month, day;                                   // Date: every year on this day. Weekday: day is 0 for Sunday
  uint8_t nth;                                          // Weekday: 1 is the first in the month, 5 the last
  int8_t shift;                                         // days added to what the rule gives, such as -2 for Good Friday
  bool off;                                             // a public holiday
  uint8_t extra;                                        // on a weekend there is one more day off: 1 = the Monday after, 2 = two days later
  uint16_t from;                                        // List: the first year, then month * 100 + day for each year
  uint8_t years;
  const uint16_t* list;
};

class Plan {
 public:
  static const int REMINDERS = 12, DATES = 16, NAME = 72, MOVES = 24, TEXT = 3000;
  struct Reminder { uint16_t minute; char action[16]; };
  struct Date { uint8_t month, day; char action[16]; char name[NAME + 1]; };
  struct Move { char id[16]; uint16_t year; uint8_t month, day; };     // year 0 = left out in every year

  Plan(const Festival* festivals = nullptr, int count = 0) : festivals_(festivals), festivalCount_(count) {}
  bool read(const char* text);                          // false = not valid, and nothing changes
  size_t write(char* out, size_t room) const;           // 0 = did not fit
  Day dayAt(int64_t local) const;                       // local = seconds since 1970 in local time
  // What to play in this minute, or nullptr. Dates come at five past every hour, all day,
  // and a festival is also announced at 18:05 and 20:05 the evening before.
  // On a public holiday that would have been a workday "dayoff" comes once, and "dayoff-eve" the evening before.
  // done = reminders already ticked off today, bit 0 is the first; they stay quiet.
  const char* dueAt(int64_t local, uint16_t done = 0) const;
  int reminders() const { return reminders_; }
  const Reminder& reminder(int i) const { return reminder_[i]; }
  // Dates and festivals in the year ahead, the nearest first. festival is null for an important date, whose name is still URL-encoded.
  // extra = the day off that is given because the holiday itself is on a weekend.
  struct Coming { uint16_t days; const char* action; const char* name; const Festival* festival; bool extra; };
  int coming(int64_t local, Coming* out, int room) const;
  // The list for the phone page: [["diwali","🪔 Diwali","2027-10-29",1],...] with the next day, or "" when that is not known.
  // The number adds up: 1 = has a wish, 2 = public holiday, 4 = moved, 8 = left out. 0 = did not fit.
  size_t festivals(int64_t local, char* out, size_t room) const;

 private:
  static int32_t dayOf(const Festival& f, int year);    // days since 1970, or -1
  int32_t main(const Festival& f, int year) const;      // the same after moves
  int32_t extra(const Festival& f, int year) const;
  const Move* move(const Festival& f, int year) const;  // year 0 = the one that leaves it out
  bool offDay(int32_t day) const;
  const Festival* festivals_;
  int festivalCount_;
  bool wishes_ = true, offs_ = true;
  uint16_t workFrom_ = 0, workTo_ = 0, nightFrom_ = 0, nightTo_ = 0;   // minutes after midnight
  uint8_t workDays_ = 0;                                               // bit 0 is Sunday
  int reminders_ = 0, dates_ = 0, moves_ = 0;
  Reminder reminder_[REMINDERS];
  Date date_[DATES];
  Move move_[MOVES];
};
