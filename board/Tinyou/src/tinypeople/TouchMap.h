#pragma once
#include <stdint.h>

// Turns the panel's raw numbers into screen places. Every panel differs, so the person taps three targets once.
struct TouchMap {
  float a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;         // x = a*rx + b*ry + c,  y = d*rx + e*ry + f
  bool ready() const { return a || b; }
  // The three targets must be at (left, bottom), (right, bottom), (right, top). false = those taps cannot be right.
  bool learn(const int raw[3][2], const int spot[3][2]);
  void find(int rx, int ry, int& x, int& y) const;        // kept inside 320 x 240
};
