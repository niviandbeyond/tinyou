#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "Board.h"
#include "Player.h"

// Driver for the 240x320 panel. The maker has shipped its boards with two different panel
// chips (ILI9341 and ST7789), so the chip is detected. The setup screen lets the person step
// through the remaining colour and mirror options.
class Screen : public RowSink {
 public:
  explicit Screen(const Board& b) : pin_(b.lcd), fast_(b.lcd.hz, MSBFIRST, SPI_MODE0) {}
  void begin(int savedLook);    // -1 = use the detected default
  void setLook(int look);       // bit0 invert, bit1 BGR, bit2 mirror, bit3 upside down
  int look() const { return look_; }
  const char* chip() const { return chip_; }
  void window(int x, int y, int w, int h) override;
  void row(const uint16_t* px, int w) override;
  void flush();                 // call after the last row
  void fill(int x, int y, int w, int h, uint16_t color);
  void light(uint8_t level);
  uint32_t wireUs() { uint32_t t = wire_; wire_ = 0; return t; }      // time spent sending since the last question

 private:
  const decltype(Board::lcd)& pin_;
  SPISettings fast_;
  int look_ = 0, held_ = 0;
  bool open_ = false;
  const char* chip_ = "unknown";
  uint16_t buf_[320 * 8];
  uint32_t wire_ = 0;
  void push();
  void cmd(uint8_t c, const uint8_t* data = nullptr, int n = 0);
  void readReg(uint8_t c, uint8_t* out, int n);
};
