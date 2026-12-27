#include "Paper.h"
#include <math.h>
#include <string.h>

static uint16_t mix(uint16_t a, uint16_t b, int k) {                     // k = 0 (a) to 32 (b)
  uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81F, y = (b | (uint32_t)b << 16) & 0x07E0F81F;
  uint32_t m = (x + (((y - x) * k) >> 5)) & 0x07E0F81F;
  return m | m >> 16;
}

void Paper::clear(uint16_t color) { bool kept; pixels_ = Player::bench(this, kept); back_ = color; items_ = hots_ = wordsUsed_ = pixelsUsed_ = 0; full_ = false; }

Paper::Item* Paper::add(Kind k, int x, int y, int w, int h, uint16_t color) {
  if (items_ == ITEMS) { full_ = true; return nullptr; }
  Item& i = item_[items_++];
  i = { k, 0, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, color, 0 };
  return &i;
}

void Paper::box(int x, int y, int w, int h, int round, uint16_t color) { if (Item* i = add(Box, x, y, w, h, color)) i->a = round; }
void Paper::line(int x0, int y0, int x1, int y1, uint16_t color) { add(Line, x0, y0, x1, y1, color); }
void Paper::hot(int id, int x, int y, int w, int h) { if (hots_ == HOTS) full_ = true; else hot_[hots_++] = { (int16_t)id, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h }; }

int Paper::at(int x, int y) const {
  for (int i = hots_ - 1; i >= 0; i--) if (x >= hot_[i].x && x < hot_[i].x + hot_[i].w && y >= hot_[i].y && y < hot_[i].y + hot_[i].h) return hot_[i].id;
  return -1;
}

// ASCII, and the few other signs that the font has. Anything else becomes an empty box.
const Glyph& Paper::glyph(int font, const char*& s) const {
  uint8_t c = *s++;
  int n = 99;
  if (c >= 32 && c < 127) n = c - 32;
  else if (c >= 0xC0) {
    if (c == 0xE2 && (uint8_t)s[0] == 0x80 && (uint8_t)s[1] == 0x99) n = 95;
    else if (c == 0xE2 && (uint8_t)s[0] == 0x80 && (uint8_t)s[1] == 0xA6) n = 96;
    else if (c == 0xC2 && (uint8_t)s[0] == 0xB7) n = 98;
    while (((uint8_t)*s & 0xC0) == 0x80) s++;
  }
  return fonts_[font].glyphs[n];
}

int Paper::width(int font, const char* s, int n) const {
  int w = 0;
  for (const char* end = s + strnlen(s, n); s < end;) w += glyph(font, s).step;
  return (w + 3) / 4;
}

size_t Paper::fit(int font, const char* s, int room, bool& cut) const {
  size_t n = strlen(s);
  cut = width(font, s) > room;
  if (cut) {
    int more = width(font, "\xE2\x80\xA6");
    while (n && ((s[n] & 0xC0) == 0x80 || width(font, s, n) + more > room)) n--;
    while (n && s[n - 1] == ' ') n--;
  }
  return n;
}

int Paper::stamp(int font, const char* s, int room, uint8_t* to, int w, int h, int x) const {
  bool cut;
  const char* end = s + fit(font, s, room, cut);
  int at = 0;
  auto put = [&](const char*& c) {
    const Glyph& g = glyph(font, c);
    for (int gy = 0; to && gy < g.h; gy++) for (int gx = 0; gx < g.w; gx++) {
      int p = gy * g.w + gx, b = fonts_[font].pixels[g.at + p / 2], px = x + at / 4 + g.x + gx, py = (h - fonts_[font].line) / 2 + g.y + gy;
      b = p & 1 ? b & 15 : b >> 4;
      if (b && px >= 0 && px < w && py >= 0 && py < h) Player::poke(to + py * w + px, 1 + b);
    }
    at += g.step;
  };
  while (s < end) put(s);
  const char* dots = "\xE2\x80\xA6";
  if (cut) put(dots);
  return (at + 3) / 4;
}

void Paper::text(int x, int y, int font, const char* s, uint16_t color, Align align, int room) {
  bool cut;
  size_t n = fit(font, s, room, cut);
  if (wordsUsed_ + n + 4 > WORDS) { full_ = true; return; }
  char* to = words_ + wordsUsed_;
  memcpy(to, s, n);
  strcpy(to + n, cut ? "\xE2\x80\xA6" : "");
  int w = width(font, to);
  if (Item* i = add(Text, align == Left ? x : align == Middle ? x - w / 2 : x - w, y - fonts_[font].line / 2, w, fonts_[font].line, color)) {
    i->a = font;
    i->at = wordsUsed_;
    wordsUsed_ += strlen(to) + 1;
  }
}

void Paper::tail(int x, int y, int font, const char* s, uint16_t color, int room) {
  while (*s && width(font, s) > room) s++;
  text(x, y, font, s, color, Left, room);
}

void Paper::icon(const char* clip, int x, int y) {
  int c = who_.find(clip);
  if (c < 0) return;
  const TpFrame& f = who_.frames[who_.clips[c].first];
  size_t n = (size_t)f.w * f.h;
  if (!pixels_ || pixelsUsed_ + n > Player::BENCH || !Player::unpack(who_, f, pixels_ + pixelsUsed_)) { full_ = true; return; }
  if (Item* i = add(Icon, x - f.w / 2, y - f.h / 2, f.w, f.h, who_.clips[c].palette)) { i->at = pixelsUsed_; pixelsUsed_ += n; }
}

bool Paper::draw(RowSink& out, int y0, int y1) {
  uint16_t row[W];
  auto put = [&](int x, uint16_t color, int k) { if (x >= 0 && x < W && k > 0) row[x] = k >= 32 ? color : mix(row[x], color, k); };
  out.window(0, y0, W, y1 - y0);
  for (int y = y0; y < y1; y++) {
    for (auto& p : row) p = back_;
    for (int n = 0; n < items_; n++) {
      const Item& i = item_[n];
      if (i.kind == Line) {                                                // how far each pixel is from the stroke
        const float half = 1.6f;
        int top = i.y < i.h ? i.y : i.h, low = i.y < i.h ? i.h : i.y, from = i.x < i.w ? i.x : i.w, to = i.x < i.w ? i.w : i.x;
        if (y < top - 3 || y > low + 3) continue;
        float dx = i.w - i.x, dy = i.h - i.y, len = dx * dx + dy * dy;
        for (int x = from - 3; x <= to + 3; x++) {
          float u = len > 0 ? ((x - i.x) * dx + (y - i.y) * dy) / len : 0;
          u = u < 0 ? 0 : u > 1 ? 1 : u;
          float ex = x - i.x - u * dx, ey = y - i.y - u * dy;
          put(x, i.color, (int)((half + .5f - sqrtf(ex * ex + ey * ey)) * 32));
        }
        continue;
      }
      int v = y - i.y;
      if (v < 0 || v >= i.h) continue;
      if (i.kind == Box) {
        int r = i.a, in = v < r ? r - v : v >= i.h - r ? r - (i.h - 1 - v) : 0;                       // rows of the round corners
        int edge = 0;
        if (in > 0) {
          float d = in - .5f;
          for (int x = 0; x < r; x++) {
            float e = r - x - .5f;
            int k = (int)((r + .5f - sqrtf(e * e + d * d)) * 32);
            put(i.x + x, i.color, k);
            put(i.x + i.w - 1 - x, i.color, k);
          }
          edge = r;
        }
        for (int x = i.x + edge < 0 ? 0 : i.x + edge; x < i.x + i.w - edge && x < W; x++) row[x] = i.color;
      } else if (i.kind == Icon) {
        const uint8_t* px = pixels_ + i.at + v * i.w;
        const uint16_t* pal = who_.palettes + i.color;
        for (int x = 0; x < i.w; x++) if (uint8_t c = Player::peek(px + x)) put(i.x + x, pal[c], 32);
      } else {
        const char* s = words_ + i.at;
        int at = i.x * 4;
        while (*s) {
          const Glyph& g = glyph(i.a, s);
          int gy = v - g.y;
          if (gy >= 0 && gy < g.h)
            for (int x = 0; x < g.w; x++) {
              int p = gy * g.w + x, b = fonts_[i.a].pixels[g.at + p / 2];
              b = p & 1 ? b & 15 : b >> 4;
              if (b) put(at / 4 + g.x + x, i.color, b * 32 / 15);
            }
          at += g.step;
        }
      }
    }
    out.row(row, W);
  }
  return !full_;
}
