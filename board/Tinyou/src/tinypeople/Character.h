#pragma once
#include <stdint.h>
#include <string.h>

// A character pack: every picture of one figure in one room, made by render/pack.py.
// Nothing else in the library knows who the character is.
// Where a picture is on the screen, and its packed pixels. key = it can be unpacked by itself; the others need the pictures
// before them, back to the last key.
struct TpFrame { uint32_t at, len : 31, key : 1; uint16_t x, y, w, h; };
// A clip can have a sign laid over it: picture 0 (a thing) and picture `words` of clip `sign`. So many greetings share one animation.
struct TpClip { const char* name; uint16_t first, count, palette; int16_t sign; uint16_t words; };
struct Character {
  const char* name;
  uint8_t fps;
  uint16_t clipCount;
  const struct TpClip* clips;
  const struct TpFrame* frames;
  const uint16_t* palettes;
  const uint16_t* background;                                         // 320 x 240, 5-6-5 colour
  const uint8_t* pixels;

#ifdef __cplusplus
  int find(const char* clip) const {                                   // -1 when the pack has no such clip
    for (int i = 0; i < clipCount; i++) if (!strcmp(clips[i].name, clip)) return i;
    return -1;
  }
#endif
};
