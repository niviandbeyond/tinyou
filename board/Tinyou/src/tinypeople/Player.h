#pragma once
#include <stdint.h>
#include "Character.h"

// Unpacks one picture of a clip and sends only the part of the screen that changes.
class RowSink {
 public:
  virtual void window(int x, int y, int w, int h) = 0;
  virtual void row(const uint16_t* px, int w) = 0;
};

class Player {
 public:
  static const int W = 320, H = 240;
  explicit Player(const Character& c) : who_(c) {}
  // Up to 5 small pictures that stay on top of every clip. x and y are their middles. Call redrawAll() and show() afterwards.
  struct Top { int clip; int x, y; };
  static const int BENCH = 26000;
  static const int COVER = 40;                           // a song's cover is this wide and high, with 16 colours
  // One piece of memory for unpacked pictures: a sign, or the buttons, or the menu's icons. They are never on the screen together,
  // so whoever starts takes it over. `kept` = nobody else had it since `who` last did. Null = no memory.
  // On the ESP32 it lies in memory that can only be read and written in whole words (see Player.cpp), so always use peek().
  static uint8_t* bench(const void* who, bool& kept);
  static uint8_t peek(const uint8_t* p) { return *(const volatile uint32_t*)((uintptr_t)p & ~(uintptr_t)3) >> ((uintptr_t)p & 3) * 8; }
  bool setTop(const Top* tops, int count);          // false = damaged, or no memory for them
  // One more on top, made by the caller, at most two: w * h palette places, 0 = see-through. After setTop(). Fill it with poke(). Null = no memory.
  uint8_t* addTop(int x, int y, int w, int h, const uint16_t* palette);
  static void poke(uint8_t* p, uint8_t v);
  bool show(int clip, int frame, RowSink& out);    // false = damaged picture data
  static bool unpack(const Character& who, const TpFrame& f, uint8_t* to);   // one picture by itself onto the bench, w * h palette places; 0 = nothing there
  void leaveAlone() { x0_ = y0_ = x1_ = y1_ = 0; }  // the next picture touches only its own rectangle
  void redrawAll() { x0_ = y0_ = 0; x1_ = W; y1_ = H; }

 private:
  struct Box { int x0, y0, x1, y1; };
  struct Part { const TpFrame* f; const uint8_t* px; const uint16_t* pal; Box at; int size; };   // size: 256 = as drawn
  Part part_[2], top_[5];
  TpFrame own_[2] = {};
  int owns_ = 0;
  int parts_ = 0, tops_ = 0, used_ = 0;                 // used_ = bytes of the bench under the tops
  void lay(const Part& p, uint16_t* line, int x0, int w, int y);
  bool hang(const TpClip& c, int frame);            // unpacks the sign and works out where it is in this picture
  void lay(uint16_t* line, int x0, int w, int y);   // draws one row of it
  const Character& who_;
  int x0_ = 0, y0_ = 0, x1_ = W, y1_ = H;          // what the last picture covered
};
