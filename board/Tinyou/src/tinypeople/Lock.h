#pragma once
#include <stddef.h>
#include <stdint.h>

// End-to-end locks between this board and each phone. Everything in between sees only locked text.
// The same rules are in cloud/page/keys.js. No Arduino code; uses mbedtls, which the ESP32 has built in.
namespace Lock {
struct Phone {
  char id[9];                     // public name, small letters and digits
  uint8_t ready;                  // it has said hello
  uint8_t key[32];                // shared only through the code on the screen
  uint8_t helper;                 // 1 = not somebody's phone but a program (the Discord bot). It never gets typed words. Stands in a gap, so older saved phones still fit
  uint64_t seen[8];               // the newest numbers from this phone, so nothing plays twice
  uint64_t last;                  // the newest number used for it
};
static const int CODE = 64, BADGE = 44, WORDS = 500, LOCKED = 700;

void make(Phone& p, const uint8_t random[40]);
void code(const Phone& p, char out[CODE]);               // for the code on the screen
bool badge(const Phone& p, char out[BADGE]);             // what the post office may know: a fingerprint of the phone's pass
bool seal(const Phone& p, uint64_t n, const char* words, char* out, size_t room);
bool open(const Phone& p, uint64_t n, const char* locked, char* words, size_t room);     // false = not from this phone, or changed on the way
bool fresh(const Phone& p, uint64_t n);                  // not seen before
void mark(Phone& p, uint64_t n);
// What everybody who was added may read: the calendar. One key for all, which the board makes and gives to each of them, locked.
void keyText(const uint8_t key[32], char out[BADGE]);
bool keyFrom(const char* text, uint8_t key[32]);         // the way back; false = that is no key
bool sealShared(const uint8_t key[32], const char* id, uint64_t v, const uint8_t nonce[12], const char* words, char* out, size_t room);
bool openShared(const uint8_t key[32], const char* id, uint64_t v, const char* locked, char* words, size_t room);
bool openInPlace(const uint8_t key[32], const char* id, uint64_t v, char* locked, size_t& len);      // for something bigger: the content takes the place of the locked text, which needs two more letters of room
uint64_t next(Phone& p, uint64_t now);                   // a number that was never used
}
