#pragma once
#include <stdint.h>
#include "Character.h"
#include "Player.h"

// A page of boxes, words and small pictures. The board has no memory for a whole screen, so the page is
// kept as a list and drawn row by row. Fill and draw it in one go: the icons lie on the bench that others use too. No Arduino code.
struct Glyph { uint32_t at; uint8_t w, h; int8_t x, y; uint8_t step; };   // step = how far to move on, in quarter pixels
struct Font { const uint8_t* pixels; const Glyph* glyphs; uint8_t up, line; };

class Paper {
 public:
  static const int W = 320, H = 240;
  enum Align { Left, Middle, Right };
  static constexpr uint16_t rgb(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }

  Paper(const Character& who, const Font* fonts) : who_(who), fonts_(fonts) {}
  void clear(uint16_t color);
  void box(int x, int y, int w, int h, int round, uint16_t color);
  // y is the middle of the line. Longer than `room` pixels = cut off with an ellipsis.
  void text(int x, int y, int font, const char* s, uint16_t color, Align align = Left, int room = W);
  void tail(int x, int y, int font, const char* s, uint16_t color, int room);        // keeps the end instead, for typing
  void icon(const char* clip, int x, int y);                                         // x and y are its middle
  void line(int x0, int y0, int x1, int y1, uint16_t color);                         // a stroke with round ends, for arrows and ticks
  void hot(int id, int x, int y, int w, int h);                                      // a place that can be tapped
  int at(int x, int y) const;                                                        // its id, or -1
  bool has(const char* clip) const { return who_.find(clip) >= 0; }
  // The letters alone, for a strip on top of the room: each place gets 1 (nothing) to 16 (ink). Gives the width; `to` null = only measure.
  int stamp(int font, const char* s, int room, uint8_t* to = nullptr, int w = 0, int h = 0, int x = 0) const;
  int width(int font, const char* s, int n = 9999) const;
  bool draw(RowSink& out, int y0 = 0, int y1 = H);                                   // false = something did not fit on the page
  bool full() const { return full_; }

 private:
  enum Kind : uint8_t { Box, Text, Icon, Line };
  struct Item { Kind kind; uint8_t a; int16_t x, y, w, h; uint16_t color, at; };
  struct Hot { int16_t id, x, y, w, h; };
  static const int ITEMS = 130, HOTS = 52, WORDS = 1600;
  const Character& who_;
  const Font* fonts_;
  Item item_[ITEMS];
  Hot hot_[HOTS];
  char words_[WORDS];
  uint8_t* pixels_ = nullptr;                                                        // the icons, on the player's bench
  int items_ = 0, hots_ = 0, wordsUsed_ = 0, pixelsUsed_ = 0;
  bool full_ = false;
  uint16_t back_ = 0;
  Item* add(Kind k, int x, int y, int w, int h, uint16_t color);
  size_t fit(int font, const char* s, int room, bool& cut) const;                     // how many letters fit
  const Glyph& glyph(int font, const char*& s) const;
};
