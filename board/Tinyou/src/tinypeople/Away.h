#pragma once
#include <Arduino.h>
#include "Message.h"

// Messages from anywhere, over AWS IoT. The post office in between (cloud/post.js) sees only locked text; see Lock.h.
// The board joins once with a one-time code. It makes its own key for AWS, which never leaves it.
namespace Away {
enum State { Off, NoWifi, Joining, Connecting, On, WrongCode, Failed };

void begin(const char* him, const char* her);            // the two names, told only to the phones, locked
bool join(const String& code);                           // the line from the setup page; false = it cannot be one
void leave();                                            // forgets AWS and every phone added for it
State state();
bool joined();                                           // AWS knows the board; also true while there is no line to it
void pause(bool yes);                                    // closes the line for a while. The board has no memory for it and the hotspot together
bool resting();                                          // paused, and the line is closed
String page();                                           // the address of the phone page, "" before joining
bool take(Message& m, int64_t& sent, bool& helper);      // the next message; sent = seconds since 1970, UTC; helper = it came from the helper
static const int TEXT = 100;                             // letters in a typed reply
void said(const char* id, const char* text = "", bool helper = false);      // a reply, to every phone; text for the id "text". Waits here when there is no internet
                                                         // helper = the helper may know too, because it asked. Of typed words it learns only that there are some
String openPairing(bool helper = false);                 // text for the code on the screen; one phone, three minutes. A new helper takes the place of the old one
void closePairing();                                     // only a phone's: no page on the screen belongs to a helper
bool takePaired();                                       // true once after a phone was added
int count();                                             // phones added
void remove(int i);                                      // 0 = the first one added
int helper();                                            // which of them is the helper, -1 = none
void mood(bool awake);                                   // told to the helper when it asks how the board is
}
