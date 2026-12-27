#pragma once
#include <stddef.h>
#include <stdint.h>

// One message, the same whatever carries it (home Wi-Fi now; a relay or Discord later).
// As text:  v=1&do=hug   or   v=1&do=text&t=Home%20by%206
//  - v is the version. Newer versions are still read, because fields are only ever added.
//  - Fields this version does not know are skipped. Unknown actions are the receiver's to ignore.
struct Message {
  static const int VERSION = 1;
  int version = 0;
  static const int TEXT = 160;
  char action[16] = "";                 // small letters, digits and - only
  char text[TEXT + 1] = "";             // typed words, only with the action "text"
};
bool readMessage(const char* text, Message& out);                     // false = not a valid message
bool readField(const char* text, const char* name, char* out, size_t room);      // the words after name=, as they were before writeWords. false = none, or not valid
size_t writeWords(const char* words, char* out, size_t room);         // words as they stand after t=; 0 = nothing, or did not fit
size_t writeMessage(const Message& m, char* out, size_t room);        // 0 = did not fit
