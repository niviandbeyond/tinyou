#pragma once
#include <stdint.h>

// Everything that differs between boards. To support another board, add one file in boards/.
struct Board {
  struct { int8_t cs, dc, sck, mosi, miso, light; uint32_t hz; } lcd;  // ILI9341 or ST7789, 240 x 320, found by itself
  struct { int8_t cs, sck, mosi, miso; } touch;                        // XPT2046 on its own wires
  int8_t button;                                                       // low when pressed
  int8_t keepHigh[4];                                                  // set high at start (LEDs and amplifier off), -1 = none
};
