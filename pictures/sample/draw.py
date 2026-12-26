"""Draws the sample figure, a small robot that is nobody in particular.   python3 draw.py     makes picture.png and him.png beside this file"""
import os
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__)); Z = 8
BODY, DARK, FACE, TRIM, INK, WHITE = (62, 146, 178), (40, 98, 124), (255, 236, 214), (255, 190, 72), (40, 34, 44), (255, 255, 255)

def robot():                                             # places are those of rig.json
    im = Image.new('RGBA', (80 * Z, 208 * Z), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    r = lambda a, b, c, e, col, q: d.rounded_rectangle([a * Z, b * Z, c * Z, e * Z], q * Z, fill=col)
    o = lambda x, y, s, col, t=None: d.ellipse([(x - s) * Z, (y - (t or s)) * Z, (x + s) * Z, (y + (t or s)) * Z], fill=col)
    line = lambda pts, w, col: ([d.line([(x * Z, y * Z) for x, y in pts], fill=col, width=int(w * Z), joint='curve')], [o(x, y, w / 2, col) for x, y in pts])
    for x in (24, 48): r(x - 8, 128, x + 8, 200, DARK, 6); r(x - 12, 194, x + 11, 206, TRIM, 6)      # legs and shoes
    line([(17, 72), (12, 96), (16, 116)], 10, DARK); o(16, 120, 6.5, TRIM)                             # the arm that hangs down
    r(13, 58, 61, 146, BODY, 15); r(22, 74, 52, 104, WHITE, 7); o(32, 85, 5.2, (226, 74, 92)); o(42, 85, 5.2, (226, 74, 92)); d.polygon([(27.6 * Z, 87.8 * Z), (46.4 * Z, 87.8 * Z), (37 * Z, 98 * Z)], fill=(226, 74, 92))
    line([(57, 68), (66, 64), (71, 46)], 9, DARK); o(72, 37, 7.5, TRIM)                                # the arm that waves
    r(31, 48, 44, 62, DARK, 3)
    line([(37, 6), (37, 2.5)], 1.6, DARK); o(37, 2.6, 2.4, TRIM); r(15, 5, 60, 51, BODY, 14); r(20, 10, 55, 45, FACE, 11)
    for x, y in ((31.7, 19.6), (43.6, 20.6)): o(x, y, 3.1, INK, 3.5); o(x + 1, y - 1.3, 1, WHITE)
    d.arc([31.6 * Z, 25.4 * Z, 40.8 * Z, 32.4 * Z], 20, 160, fill=INK, width=int(1.2 * Z))
    return im.resize((80, 208), Image.LANCZOS)

def him():                                               # the one with the desk screen, on the phone page
    im = Image.new('RGBA', (160 * 4, 200 * 4), (0, 0, 0, 0)); d = ImageDraw.Draw(im); f = lambda *a: [v * 4 for v in a]
    d.rounded_rectangle(f(24, 118, 136, 230), 160, fill=(226, 110, 84)); d.rounded_rectangle(f(24, 16, 136, 124), 130, fill=(226, 110, 84)); d.rounded_rectangle(f(38, 30, 122, 108), 90, fill=FACE)
    for x in (62, 98): d.ellipse(f(x - 7, 54, x + 7, 71), fill=INK); d.ellipse(f(x + 1, 57, x + 5, 61), fill=WHITE)
    d.arc(f(66, 70, 94, 92), 20, 160, fill=INK, width=14); return im.resize((160, 200), Image.LANCZOS)

if __name__ == '__main__':
    robot().save(os.path.join(HERE, 'picture.png')); him().save(os.path.join(HERE, 'him.png'))
