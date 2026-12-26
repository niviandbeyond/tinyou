#include "Screen.h"

static SPIClass lcd(HSPI);
static const SPISettings SLOW(4000000, MSBFIRST, SPI_MODE0);

void Screen::cmd(uint8_t c, const uint8_t* data, int n) {
  lcd.beginTransaction(fast_);
  digitalWrite(pin_.cs, LOW);
  digitalWrite(pin_.dc, LOW);
  lcd.write(c);
  digitalWrite(pin_.dc, HIGH);
  for (int i = 0; i < n; i++) lcd.write(data[i]);
  digitalWrite(pin_.cs, HIGH);
  lcd.endTransaction();
}

void Screen::readReg(uint8_t c, uint8_t* out, int n) {
  lcd.beginTransaction(SLOW);
  digitalWrite(pin_.cs, LOW);
  digitalWrite(pin_.dc, LOW);
  lcd.write(c);
  digitalWrite(pin_.dc, HIGH);
  for (int i = 0; i < n; i++) out[i] = lcd.transfer(0);
  digitalWrite(pin_.cs, HIGH);
  lcd.endTransaction();
}

void Screen::begin(int savedLook) {
  ledcAttach(pin_.light, 5000, 8);
  light(0);
  pinMode(pin_.cs, OUTPUT);
  digitalWrite(pin_.cs, HIGH);
  pinMode(pin_.dc, OUTPUT);
  lcd.begin(pin_.sck, pin_.miso, pin_.mosi, -1);

  cmd(0x01);                       // software reset
  delay(150);
  uint8_t id[4];
  int def = 2;                     // ILI9341: BGR
  readReg(0xD3, id, 4);
  bool ili = id[2] == 0x93 && id[3] == 0x41;
  if (ili) {
    chip_ = "ILI9341";
  } else {
    readReg(0x04, id, 4);          // the ST7789 reply is shifted by one dummy clock
    uint32_t v = ((uint32_t)id[0] << 24 | id[1] << 16 | id[2] << 8 | id[3]);
    if (((v << 1) >> 8) == 0x858552 || (v >> 8) == 0x858552 || (v & 0xFFFFFF) == 0x858552) {
      chip_ = "ST7789";
      def = 4;                     // RGB order, columns run the other way
    }
  }
  if (ili) {
    static const uint8_t pw1[] = { 0x23 }, pw2[] = { 0x10 }, vc1[] = { 0x3E, 0x28 }, vc2[] = { 0x86 };
    static const uint8_t gp[] = { 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00 };
    static const uint8_t gn[] = { 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F };
    cmd(0xC0, pw1, 1); cmd(0xC1, pw2, 1); cmd(0xC5, vc1, 2); cmd(0xC7, vc2, 1);
    cmd(0xE0, gp, 15); cmd(0xE1, gn, 15);
  }
  static const uint8_t rgb565[] = { 0x55 };
  cmd(0x3A, rgb565, 1);
  cmd(0x11);                       // wake
  delay(120);
  setLook(savedLook >= 0 ? savedLook : def);
  cmd(0x29);                       // display on
}

void Screen::setLook(int look) {
  look_ = look & 15;
  uint8_t mad = 0x20;                             // landscape
  if (look_ & 2) mad |= 0x08;                     // BGR
  if (look_ & 4) mad ^= 0x40;                     // mirror
  if (look_ & 8) mad ^= 0xC0;                     // turn 180 degrees
  cmd(0x36, &mad, 1);
  cmd(look_ & 1 ? 0x21 : 0x20);
}

void Screen::window(int x, int y, int w, int h) {
  flush();
  int x1 = x + w - 1, y1 = y + h - 1;
  uint8_t col[] = { (uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1 };
  uint8_t rows[] = { (uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1 };
  cmd(0x2A, col, 4);
  cmd(0x2B, rows, 4);
  lcd.beginTransaction(fast_);
  digitalWrite(pin_.cs, LOW);
  digitalWrite(pin_.dc, LOW);
  lcd.write(0x2C);
  digitalWrite(pin_.dc, HIGH);
  open_ = true;
}

void Screen::push() {
  uint32_t t = micros();
  lcd.writePixels(buf_, held_ * 2);
  held_ = 0;
  wire_ += micros() - t;
}

void Screen::row(const uint16_t* px, int w) {
  if (held_ + w > (int)(sizeof buf_ / 2)) push();
  memcpy(buf_ + held_, px, w * 2);
  held_ += w;
}

void Screen::flush() {
  if (!open_) return;
  if (held_) push();
  digitalWrite(pin_.cs, HIGH);
  lcd.endTransaction();
  open_ = false;
}

void Screen::fill(int x, int y, int w, int h, uint16_t color) {
  uint16_t line[320];
  for (int i = 0; i < w; i++) line[i] = color;
  window(x, y, w, h);
  for (int i = 0; i < h; i++) row(line, w);
  flush();
}

void Screen::light(uint8_t level) { ledcWrite(pin_.light, level); }
