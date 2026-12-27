#include "Player.h"
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif
#include "miniz.h"          // built into the ESP32; the desktop test uses the same library

static tinfl_decompressor unpacker;
static uint8_t recent[TINFL_LZ_DICT_SIZE];
// What `unpacker` and `recent` hold now: everything of the clip starting at picture `chain` up to, not including, picture `chainNext`.
static int chain = -1, chainNext = 0;
static size_t chainAt = 0;

static int lo(int a, int b) { return a < b ? a : b; }
static int hi(int a, int b) { return a > b ? a : b; }

// Unpacks picture f after the ones before it, and gives its pixels piece by piece.
template <class Use> static bool follow(const uint8_t* pixels, const TpFrame& f, Use use) {
  const uint8_t* in = pixels + f.at;
  size_t left = f.len, total = 0, size = (size_t)f.w * f.h;
  if (f.key) { tinfl_init(&unpacker); chainAt = 0; }
  if (!left) return !size;
  for (;;) {
    size_t used = left, made = TINFL_LZ_DICT_SIZE - chainAt;
    tinfl_status s = tinfl_decompress(&unpacker, in, &used, recent, recent + chainAt, &made, TINFL_FLAG_HAS_MORE_INPUT);
    in += used;
    left -= used;
    total += made;
    if (total <= size) use(recent + chainAt, made);
    chainAt = (chainAt + made) & (TINFL_LZ_DICT_SIZE - 1);
    if (s != TINFL_STATUS_HAS_MORE_OUTPUT) return (s == TINFL_STATUS_DONE || s == TINFL_STATUS_NEEDS_MORE_INPUT) && total == size && !left;
  }
}

void Player::poke(uint8_t* p, uint8_t v) {
  volatile uint32_t* w = (volatile uint32_t*)((uintptr_t)p & ~(uintptr_t)3);
  int shift = ((uintptr_t)p & 3) * 8;
  *w = (*w & ~(0xFFu << shift)) | (uint32_t)v << shift;
}

bool Player::unpack(const Character& who, const TpFrame& f, uint8_t* to) {
  chain = -1;
  return f.key && follow(who.pixels, f, [&](const uint8_t* px, size_t n) { while (n--) poke(to++, *px++); });
}

// The ESP32 has about 36 KB left beside its fastest code. Nothing else can use it, because it takes only whole words.
// The pictures there leave the ordinary memory to the secure connection, which needs about 50 KB.
static uint8_t* take() {
#ifdef ESP_PLATFORM
  void* p = heap_caps_malloc(Player::BENCH, MALLOC_CAP_EXEC);
  if (p) return (uint8_t*)p;
#endif
  return (uint8_t*)malloc(Player::BENCH);
}

uint8_t* Player::bench(const void* who, bool& kept) {
  static uint8_t* const memory = take();                      // once, and kept
  static const void* last = nullptr;
  kept = last == who;
  last = who;
  return memory;
}

// The sign pops open, the thing bobs up and down, and both shrink away at the end.
bool Player::hang(const TpClip& c, int frame) {
  parts_ = 0;
  if (c.sign < 0) return true;
  const TpClip& s = who_.clips[c.sign];
  const TpFrame* f[2] = { &who_.frames[s.first], &who_.frames[s.first + c.words] };
  size_t n[2] = { (size_t)f[0]->w * f[0]->h, (size_t)f[1]->w * f[1]->h };
  bool kept;
  uint8_t* memory = n[0] + n[1] > BENCH ? nullptr : bench(&c, kept);
  if (!memory) return false;                                  // the clip still plays, without its sign
  if (!kept) {
    tops_ = 0;
    for (int i = 0; i < 2; i++) if (!unpack(who_, *f[i], memory + i * n[0])) { bench(nullptr, kept); return false; }
  }
  static const int OPEN[] = { 115, 218, 287 }, BOB[] = { 0, -2, 0, 2 };
  int step = frame / 2, left = (c.count - 1) / 2 - step;
  int size = step < 3 ? OPEN[step] : left < 2 ? (left ? 205 : 102) : 256;
  for (int i = 0; i < 2; i++) {
    int w = f[i]->w * size / 256, h = f[i]->h * size / 256, x = f[i]->x + (f[i]->w - w) / 2, y = f[i]->y + (f[i]->h - h) / 2 + (i ? 0 : BOB[step % 4]);
    part_[i] = { f[i], memory + i * n[0], who_.palettes + s.palette, { x, y, x + w, y + h }, size };
  }
  parts_ = 2;
  return true;
}

void Player::lay(uint16_t* line, int x0, int w, int y) {
  for (int i = 0; i < parts_; i++) lay(part_[i], line, x0, w, y);
  for (int i = 0; i < tops_; i++) lay(top_[i], line, x0, w, y);
}

void Player::lay(const Part& p, uint16_t* line, int x0, int w, int y) {
  if (y < p.at.y0 || y >= p.at.y1) return;
  const uint8_t* row = p.px + lo((y - p.at.y0) * 256 / p.size, p.f->h - 1) * p.f->w;
  for (int x = hi(p.at.x0, x0); x < lo(p.at.x1, x0 + w); x++) {
    uint8_t v = peek(row + lo((x - p.at.x0) * 256 / p.size, p.f->w - 1));
    if (v) line[x - x0] = p.pal[v];
  }
}

bool Player::setTop(const Top* t, int count) {
  size_t at = 0;
  tops_ = used_ = 0;
  if (!count) return true;
  bool kept;
  uint8_t* memory = bench(this, kept);
  if (!memory) return false;
  for (int i = 0; i < count && i < 5; i++) {
    if (t[i].clip < 0) return false;
    const TpClip& c = who_.clips[t[i].clip];
    const TpFrame& f = who_.frames[c.first];
    size_t n = (size_t)f.w * f.h;
    if (at + n > BENCH || !unpack(who_, f, memory + at)) return false;
    int x = t[i].x - f.w / 2, y = t[i].y - f.h / 2;
    top_[tops_++] = { &f, memory + at, who_.palettes + c.palette, { x, y, x + f.w, y + f.h }, 256 };
    at += n;
  }
  used_ = at;
  return true;
}

uint8_t* Player::addTop(int x, int y, int w, int h, const uint16_t* palette) {
  bool kept;
  uint8_t* memory = bench(this, kept);
  if (!kept) tops_ = used_ = 0;
  if (!memory || tops_ == 5 || used_ + w * h > BENCH) return nullptr;
  TpFrame& own = own_[owns_++ & 1];                    // two at a time: the cover and the title
  own = {};
  own.w = w;
  own.h = h;
  top_[tops_++] = { &own, memory + used_, palette, { x, y, x + w, y + h }, 256 };
  uint8_t* to = memory + used_;
  used_ += w * h;
  return to;
}

bool Player::show(int clip, int frame, RowSink& out) {
  const TpClip& c = who_.clips[clip];
  const TpFrame& f = who_.frames[c.first + frame];
  const uint16_t* pal = who_.palettes + c.palette;
  bool good = hang(c, frame);
  int fy1 = f.y + f.h;
  Box now = { f.x, f.y, f.x + f.w, fy1 };
  auto add = [](Box& a, const Box& b) {
    if (b.x1 <= b.x0) return;
    if (a.x1 <= a.x0) a = b;
    else a = { lo(a.x0, b.x0), lo(a.y0, b.y0), hi(a.x1, b.x1), hi(a.y1, b.y1) };
  };
  for (int i = 0; i < parts_; i++) add(now, { hi(part_[i].at.x0, 0), hi(part_[i].at.y0, 0), lo(part_[i].at.x1, W), lo(part_[i].at.y1, H) });
  Box all = { x0_, y0_, x1_, y1_ };                      // what the last picture covered is drawn again too
  add(all, now);
  x0_ = now.x0; y0_ = now.y0; x1_ = now.x1; y1_ = now.y1;
  if (now.x1 <= now.x0) x0_ = y0_ = x1_ = y1_ = 0;
  int x0 = all.x0, y1 = all.y1, w = all.x1 - x0;
  if (w <= 0) return good;
  out.window(x0, all.y0, w, y1 - all.y0);

  uint16_t line[W];
  int y = all.y0, col = 0;
  auto start = [&]() { memcpy(line, who_.background + y * W + x0, w * 2); };
  auto finish = [&]() { lay(line, x0, w, y); out.row(line, w); y++; col = 0; };
  while (y < y1 && (y < f.y || !f.w)) { start(); finish(); }

  int from = frame;
  while (from && !who_.frames[c.first + from].key) from--;
  if (chain == c.first && chainNext > from && chainNext <= frame) from = chainNext;      // the usual case: the next picture
  for (; from < frame; from++) good &= follow(who_.pixels, who_.frames[c.first + from], [](const uint8_t*, size_t) {});
  if (f.w) start();
  good &= follow(who_.pixels, f, [&](const uint8_t* px, size_t n) {
    for (size_t i = 0; i < n; i++) {
      if (px[i]) line[f.x - x0 + col] = pal[px[i]];
      if (++col == f.w) { finish(); if (y < fy1) start(); }
    }
  });
  good &= !f.w || y == fy1;
  chain = good ? c.first : -1;
  chainNext = frame + 1;
  while (y < y1) { start(); finish(); }
  return good;
}
