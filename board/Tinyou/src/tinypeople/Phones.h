#pragma once
#include <Arduino.h>
#include "Brain.h"
#include "Message.h"

// The private Wi-Fi hotspot, the phone page, and the list of phones that may use it.
//  - The hotspot has its own random password, made on first start and shown only as a code on the screen.
//  - A phone must also scan a one-time code from the screen before its buttons work.
//  - Only a fingerprint of each phone's key is stored, so reading the board does not reveal the keys.
namespace Phones {
struct State { bool asleep, knocking; uint32_t taps, answers; int missed; bool working; };
struct Setup {
  const char* wifiName;                // a random ending is added
  const uint8_t* page;                 // the web page the phones see, packed with gzip
  size_t pageSize;
  const Action* actions;
  int actionCount;
  const char* timezone;                // for the time from the internet, see Home.h
  int maxPhones = 8;                   // up to 16; adding one more removes the oldest
  uint32_t pairMs = 180000;            // how long the pairing code stays valid
};

void begin(const Setup& s);            // call Away::begin first: once the board has joined AWS, the hotspot opens only when asked
void publish(const State& s);          // what the phones are told
bool takeClock(uint32_t& seconds);     // true once when a phone sent its local time, in seconds since 1970
void showPlan(const char* text);        // the settings the phones see
void showFestivals(const char* json);   // and the festivals and holidays, see Plan::festivals
bool takePlan(String& text);            // true once when a phone changed them; already checked with Plan::read
void said(const char* id, uint32_t at, const char* text = ""); // a reply from the desk screen. The phones see the newest few, also after a power cut; at = local seconds, 0 = not known
bool take(Message& m);                 // the next message from a phone, false when there is none
bool open();                           // somebody asked for the hotspot, and it is still there
void close();
String wifiCode();                     // opens the hotspot, if it is not open. Text for the "join" QR code
String openPairing();                  // new one-time code, returns the text for the "open" QR code
void closePairing();
bool takePaired();                     // true once after a phone was added
int  connected();                      // phones on the hotspot now
int  count();                          // phones allowed
void forgetAll();                      // removes every phone, leaves the home Wi-Fi and changes the Wi-Fi password at next start
}
