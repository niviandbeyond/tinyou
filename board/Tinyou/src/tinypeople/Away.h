#pragma once
#include <Arduino.h>
#include "Diary.h"
#include "Message.h"

// Messages from anywhere, over AWS IoT. The post office in between (cloud/post.js) sees only locked text; see Lock.h.
// The board joins once with a one-time code. It makes its own key for AWS, which never leaves it.
namespace Away {
enum State { Off, NoWifi, Joining, Connecting, On, WrongCode, Failed };

enum Music { NoMusic, Titles, Covers };                  // what the board may ask of Spotify
void begin(const char* him, const char* her, Music music);      // the two names, told only to the phones, locked
bool join(const String& code);                           // the line from the setup page; false = it cannot be one
void leave();                                            // forgets AWS and every phone added for it
State state();
bool stuck();                                            // no line for half an hour though there is Wi-Fi, and the memory is in small pieces. Only once per start
bool joined();                                           // AWS knows the board; also true while there is no line to it
void pause(bool yes);                                    // closes the line for a while. The board has no memory for it and the hotspot together
bool resting();                                          // paused, and the line is closed
String page();                                           // the address of the phone page, "" before joining
bool take(Message& m, int64_t& sent, bool& helper);      // the next message; sent = seconds since 1970, UTC; helper = it came from the helper
static const int TEXT = 100;                             // letters in a typed reply
void said(const char* id, const char* text = "", bool helper = false, const char* but = "");      // a reply, to every phone; text for the id "text". Waits here when there is no internet
                                                         // but = the phone that knows already. "due" and "done" are about the calendar and go to the helper too
                                                         // helper = the helper may know too, because it asked. Of typed words it learns only that there are some
String openPairing(bool helper = false);                 // text for the code on the screen; one phone, three minutes. A new helper takes the place of the old one
void closePairing();                                     // only a phone's: no page on the screen belongs to a helper
bool takePaired();                                       // true once after a phone was added
int count();                                             // phones added
void remove(int i);                                      // 0 = the first one added
int helper();                                            // which of them is the helper, -1 = none
// The calendar that everybody shares. AWS keeps it, locked; the board asks for it when it connects and once a day.
bool share(const Diary::Row& r);                         // false = the last one is not on its way yet, or there is no line: try again later
bool shared(Diary::Row& r);                              // the next one that came, also the answer to one of ours
bool freshCalendar();                                    // true once when the calendar in AWS is a new, empty one
void askAll();                                           // send everything again
// What she is listening to. Her phone gives the board a key; with it the post office may ask Spotify, only while the board asks.
struct Song { char title[81], by[61], link[40], cover[13]; };          // link = what comes after open.spotify.com/; title "" = nothing plays
static const int COVER = 32 + 800;                       // 16 colours, then 40 x 40 places of half a byte
bool cover(uint8_t to[COVER], const char* name);         // name = Song::cover; false when that one is not here
bool song(Song& s);                                      // true when something new is known
void mood(bool awake);                                   // told to the helper when it asks how the board is
}
