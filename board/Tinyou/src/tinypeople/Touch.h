#pragma once
#include <Arduino.h>
#include "Board.h"

// Pressure-type touch panel. A short press is a tap, a hold or a stroke is a rub.
class Touch {
 public:
  explicit Touch(const Board& b) : pin_(b.touch) {}
  void begin();
  bool tapped(uint32_t now);             // true once per tap
  int rawX() const { return x_; }        // where the last touch began, in the panel's own numbers (see TouchMap.h)
  int rawY() const { return y_; }
  bool let() const { return let_; }      // true in the same loop when a rub ended
  bool rubbing() const { return rubbing_; }

 private:
  const decltype(Board::touch)& pin_;
  bool down_ = false, rubbing_ = false, let_ = false;
  int x_ = 0, y_ = 0, reads_ = 0;
  uint32_t downAt_ = 0, seen_ = 0;
};
