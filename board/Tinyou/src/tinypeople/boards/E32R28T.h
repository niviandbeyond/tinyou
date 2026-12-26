#pragma once
#include "../Board.h"
// LCDWiki 2.8" ESP32-32E display, resistive touch (E32R28T)
// Pins: https://www.lcdwiki.com/res/E32R28T-1/E32R28T-1_E32N28T-1_Specification_V1.0.pdf
static const Board E32R28T = {
  { 15, 2, 14, 13, 12, 21, 40000000 },
  { 33, 25, 32, 39 },
  0,
  { 22, 16, 17, 4 },
};
