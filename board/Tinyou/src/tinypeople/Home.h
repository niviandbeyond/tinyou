#pragma once
#include <Arduino.h>

// The board as a guest on the home Wi-Fi, beside its own hotspot. For now it only fetches the time.
// Nothing is offered to the home network: the phone page answers on the hotspot alone.
// The network name and password are kept in the board's memory once they have worked, and are never sent back to a phone.
namespace Home {
enum State { Off, Joining, Joined, WrongPassword, NotFound, Failed, NoAddress, Weak, Unsupported };

void begin(const char* timezone);                       // POSIX text, for example "CET-1CEST,M3.5.0,M10.5.0/3". Used until a phone has told its own
void zone(const String& timezone);                      // from now on, also after a new start. Anything that cannot be one changes nothing
// Every call may come from any task.
void tick();                                            // call often
bool join(const String& name, const String& password);  // false = cannot be a network; the old one stays until the new one works
void leave(bool all = false);                           // forgets the network; all = the time zone too
State state();
int signal();                                           // dBm when it was last heard, 0 = not heard
int reason();                                           // why it was last refused: a number from WiFiType.h, 0 = no refusal
String name();                                          // the network it is on or trying
String nearby();                                        // JSON list of network names, "null" while it is still looking
int nearby(char (*names)[33], int room);                 // the same for the board's own screen: how many, -1 = still looking
bool localTime(int64_t& seconds);                       // local seconds since 1970; false until the time has been fetched
}
