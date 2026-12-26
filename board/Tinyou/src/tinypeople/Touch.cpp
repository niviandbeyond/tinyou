#include "Touch.h"
#include <SPI.h>

static SPIClass bus(VSPI);
static const uint32_t RUB_AFTER_MS = 350;

static int ask(uint8_t command) {
  bus.transfer(command);
  return bus.transfer16(0) >> 3;
}

static int middle(const int* v) { return max(min(v[0], v[1]), min(max(v[0], v[1]), v[2])); }

void Touch::begin() {
  pinMode(pin_.cs, OUTPUT);
  digitalWrite(pin_.cs, HIGH);
  bus.begin(pin_.sck, pin_.miso, pin_.mosi, -1);
}

bool Touch::tapped(uint32_t now) {
  let_ = false;
  bus.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pin_.cs, LOW);
  int z1 = ask(0xB1), z2 = ask(0xC1);
  int xs[3] = {}, ys[3] = {};
  bool pressed = z1 > 100 && z1 + 4095 - z2 > 400;
  if (pressed) {
    ask(0x91);                           // the first reading after pressure is not steady
    for (int i = 0; i < 3; i++) { ys[i] = ask(0x91); xs[i] = ask(0xD1); }
  }
  ask(0xD0);                             // power down between readings
  digitalWrite(pin_.cs, HIGH);
  bus.endTransaction();

  if (pressed) {
    seen_ = now;
    if (!down_) { down_ = true; downAt_ = now; reads_ = 0; }
    if (reads_ < 8) {                    // the mean of the first readings, without the very first
      int x = middle(xs), y = middle(ys);
      if (reads_ < 2) { x_ = x; y_ = y; } else { x_ += (x - x_) / reads_; y_ += (y - y_) / reads_; }
      reads_++;
    }
    rubbing_ = now - downAt_ > RUB_AFTER_MS;
    return false;
  }
  if (!down_ || now - seen_ < 60) return false;   // ride over contact bounce
  down_ = false;
  bool tap = !rubbing_;
  let_ = rubbing_;
  rubbing_ = false;
  return tap;
}
