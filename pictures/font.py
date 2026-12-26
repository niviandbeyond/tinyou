"""Makes board/Tinyou/font.h: the menu's letters in three sizes, 16 shades each.   python3 font.py FONT.ttf font.h"""
import sys
from PIL import Image, ImageDraw, ImageFont
CHARS = [chr(c) for c in range(32, 127)] + list("\u2019\u2026\u2022\u00b7\u25a1")          # the last one stands for every sign the font does not have
data, glyphs, fonts = [], [], []
for size in (13, 16, 21):
    f = ImageFont.truetype(sys.argv[1], size); up, down = f.getmetrics(); fonts.append((len(glyphs), up, up + down))
    for c in CHARS:
        if c == '\u25a1':
            n = size * 5 // 8; glyphs.append((len(data), n, n, 1, up - n, (n + 3) * 4)); px = [15 if x in (0, n - 1) or y in (0, n - 1) else 0 for y in range(n) for x in range(n)] + [0] * (n % 2)
            data += [px[i] << 4 | px[i + 1] for i in range(0, len(px), 2)]; continue
        x0, y0, x1, y1 = f.getbbox(c); w, h = max(0, x1 - x0), max(0, y1 - y0); im = Image.new('L', (max(w, 1), max(h, 1)), 0); ImageDraw.Draw(im).text((-x0, -y0), c, font=f, fill=255)
        px = [round(v / 17) for v in im.tobytes()] if w and h else []; glyphs.append((len(data), w, h, x0, y0, round(f.getlength(c) * 4) + (4 if c == " " else 0)))
        px += [0] * (len(px) % 2); data += [px[i] << 4 | px[i + 1] for i in range(0, len(px), 2)]
open(sys.argv[2], 'w').write('#pragma once\n// Made by pictures/font.py from Fredoka (SIL Open Font License). Do not edit.\n#include "src/tinypeople/Paper.h"\nstatic const uint8_t FONT_PIXELS[] = {' + ','.join(map(str, data)) + '};\nstatic const Glyph FONT_GLYPHS[] = {\n'
    + ',\n'.join('{%d,%d,%d,%d,%d,%d}' % g for g in glyphs) + '};\nstatic const Font FONTS[] = {\n' + ',\n'.join('  { FONT_PIXELS, FONT_GLYPHS + %d, %d, %d }' % x for x in fonts) + '\n};\n')
print(len(data) + len(glyphs) * 12, 'bytes')
