"""Animates one still picture of a person as a paper puppet, in front of a room picture.
python3 puppet.py OUT_DIR ROOM.png [clip:frame ...]     no frames listed = draw everything
The picture is cut into head, waving forearm and body; eyes, brows and mouth are painted over. The cuts are in RIG."""
import json, math, os, re, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from own import own
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy import ndimage
HERE = os.path.dirname(os.path.abspath(__file__))
W, H, S, K, PAD, FPS = 320, 240, 3, 4, 34, 15           # screen, screen supersampling, picture supersampling
RIG = json.load(open(own('character/rig.json', 'sample/rig.json')))   # in pixels of the picture

def load():
    im = Image.open(own('character/picture.png', 'sample/picture.png')).convert('RGBA'); a = np.array(im).astype(np.float32); al = a[..., 3]
    # clean the coloured rim left by the cut-out: borrow colour from just inside, except on thin parts such as fingers
    pale = (a[..., :3].min(2) > 120) & (np.arange(a.shape[0])[:, None] < 16) & (ndimage.distance_transform_edt(al > 40) < 3.5); al = np.where(pale, 0, al)   # white specks around the hair
    d = ndimage.distance_transform_edt(al > 200); core = d > 2.2
    i = ndimage.distance_transform_edt(~core, return_distances=False, return_indices=True); far = ndimage.distance_transform_edt(~core)
    fix = (~core) & (far < 3.2); fix[26:66, 60:] = False
    a[fix, :3] = a[i[0][fix], i[1][fix], :3]
    pre = np.dstack([a[..., :3] * al[..., None] / 255, al]); big = np.zeros((a.shape[0], a.shape[1] + 2 * PAD, 4), np.float32); big[:, PAD:-PAD] = pre
    up = np.dstack([np.array(Image.fromarray(big[..., c]).resize((big.shape[1] * K, big.shape[0] * K), Image.BICUBIC)) for c in range(4)])
    A = np.clip(up[..., 3:], 0, 255); rgb = np.where(A > 1, up[..., :3] * 255 / np.maximum(A, 1), 0)
    return Image.fromarray(np.clip(np.dstack([rgb, A]), 0, 255).astype(np.uint8), 'RGBA')

def at(p): return ((p[0] + PAD) * K, p[1] * K)
def cut(im, poly, blur=2):
    m = Image.new('L', im.size, 0); ImageDraw.Draw(m).polygon([at(p) for p in poly], fill=255); m = m.filter(ImageFilter.GaussianBlur(blur))
    return Image.fromarray(np.dstack([np.array(im)[..., :3], np.array(im)[..., 3].astype(np.uint16) * np.array(m) // 255]).astype(np.uint8), 'RGBA'), m
FULL = load()
HEAD, _ = cut(FULL, RIG['head']); ARM, armM = cut(FULL, RIG['arm'])
b = np.array(FULL); b[..., 3] = (b[..., 3].astype(np.uint16) * (255 - np.array(armM)) // 255)
yy, xx = np.mgrid[:b.shape[0], :b.shape[1]] / K; xx -= PAD
b[..., 3] = np.where(yy < 38, 0, np.where((yy < 58) & ((xx < 21) & (yy < 44) | (xx > 56)  & (yy < 47)), 0, b[..., 3])); BODY = Image.fromarray(b, 'RGBA')
SKIN = [tuple(int(v) for v in np.array(FULL)[int(p[1] * K) - 3:int(p[1] * K) + 4, int((p[0] + PAD) * K) - 3:int((p[0] + PAD) * K) + 4, :3].mean((0, 1))) for p in RIG['skin']]
INK, LIP, DEEP, TONGUE = (52, 26, 20), (196, 78, 74), (104, 26, 28), (232, 120, 122)

def ell(d, c, rx, ry, fill): x, y = at(c); d.ellipse([x - rx * K, y - ry * K, x + rx * K, y + ry * K], fill=fill)
def curve(d, c, half, sag, width, fill, tilt=0):
    pts = [at((c[0] + half * u, c[1] + sag * (1 - u * u) + tilt * u)) for u in np.linspace(-1, 1, 15)]
    d.line(pts, fill=fill, width=int(width * K), joint='curve')
    for q in (pts[0], pts[-1]): r = width * K / 2; d.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=fill)

def face(p):
    h = HEAD.copy(); soft = Image.new('RGBA', h.size, (238, 84, 96, 0)); d = ImageDraw.Draw(soft)
    if p['blush'] > .02:
        for c in RIG['cheeks']: ell(d, c, 3.4, 2.1, (238, 84, 96, int(150 * p['blush'])))
        soft = soft.filter(ImageFilter.GaussianBlur(5)); h.alpha_composite(soft)
    lid = Image.new('RGBA', h.size, SKIN[0] + (0,)); d = ImageDraw.Draw(lid); rx, ry = RIG['eye']
    if p['open'] < .75:
        for c, s in zip(RIG['eyes'], SKIN): ell(d, (c[0], c[1] + .3), rx, ry * (1 if p['open'] < .4 else .62), s + (255,))
    if p['brow']:
        for c, s in zip(RIG['eyes'], SKIN): ell(d, (c[0], c[1] - 3.4), 4.6, 1.7, s + (255,))
    if p['mouth']: ell(d, RIG['mouth'], 5.6, 2.9, SKIN[0] + (255,))
    h.alpha_composite(lid.filter(ImageFilter.GaussianBlur(2.2))); d = ImageDraw.Draw(h)
    if p['open'] < .75:
        for c, s in zip(RIG['eyes'], (-1, 1)):
            if p['open'] < .4: curve(d, (c[0], c[1] + (.5 if p['happy'] < .5 else 1.6)), 2.9, 1.3 if p['happy'] < .5 else -1.7, .75, INK)
            else: curve(d, (c[0], c[1] - .4), 3.4, -.3, .8, INK)
    if p['brow']:
        for c, s in zip(RIG['eyes'], (-1, 1)): curve(d, (c[0] + .3 * s, c[1] - 3.6), 3.7, -.4, 1.15, INK, -1.5 * s * p['brow'])
    m, x = p['mouth'], RIG['mouth']
    if m == 'laugh':
        g = 1.2 + 2.2 * p['wide']; pts = [at((x[0] - 4.3, x[1] - .9))] + [at((x[0] + 4.3 * math.cos(t), x[1] - .9 + g * math.sin(t))) for t in np.linspace(math.pi, 0, 17)]
        d.polygon(pts, fill=DEEP); d.line([at((x[0] - 3.4, x[1] - .6)), at((x[0] + 3.4, x[1] - .6))], fill=(255, 250, 244), width=int(.9 * K))
        ell(d, (x[0], x[1] + g * .55), 2, g * .28, TONGUE); d.line(pts + pts[:1], fill=LIP, width=int(.55 * K), joint='curve')
    elif m == 'oh': ell(d, x, 1.7 + .6 * p['wide'], 1.2 + 1.9 * p['wide'], LIP); ell(d, x, 1.1 + .6 * p['wide'], .6 + 1.8 * p['wide'], DEEP)
    elif m == 'kiss': ell(d, (x[0], x[1] - .55), 1.5, .95, LIP); ell(d, (x[0], x[1] + .6), 1.35, .95, LIP); d.line([at((x[0] - .9, x[1])), at((x[0] + .9, x[1]))], fill=DEEP, width=2)
    elif m == 'sad': curve(d, (x[0], x[1] + .7), 3, -1.5, .8, LIP)
    return h

def turn(im, pivot, deg, grow=1.0, dx=0.0, dy=0.0):
    if abs(deg) < .05 and grow == 1 and not dx and not dy: return im
    px, py = at(pivot); a = math.radians(deg); c, s = math.cos(a) / grow, math.sin(a) / grow; ox, oy = px + dx * K, py + dy * K
    return im.transform(im.size, Image.AFFINE, (c, s, px - c * ox - s * oy, -s, c, py + s * ox - c * oy), Image.BICUBIC)

REST = dict(x=0, y=0, rot=0, size=1, sx=1, sy=1, lean=0, head=0, hx=0, hy=0, arm=0, reach=1, open=1, mouth=None, wide=0, happy=0, brow=0, blush=0, shade=1, bed=0, fx=[], back=[], heart=0, close=None, badge=None, only=None, sit=False, pivot=None)
def heart(r): return [(r * .92 * math.sin(t) ** 3, -r * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) / 16) for t in np.linspace(0, 2 * math.pi, 40)]
def star(r): return [(r * (1 if i % 2 == 0 else .46) * math.sin(i * math.pi / 5), -r * (1 if i % 2 == 0 else .46) * math.cos(i * math.pi / 5)) for i in range(10)]
ZED = [(-.7, -.8), (.7, -.8), (.7, -.42), (-.12, .42), (.7, .42), (.7, .8), (-.7, .8), (-.7, .42), (.12, -.42), (-.7, -.42)]
LIPS = ([(-1, 0), (-.6, -.34), (-.26, -.56), (0, -.4), (.26, -.56), (.6, -.34), (1, 0), (.4, -.07), (0, -.02), (-.4, -.07)], [(-.92, .1), (-.4, .06), (0, .12), (.4, .06), (.92, .1), (.5, .5), (0, .64), (-.5, .5)])
font = lambda size: ImageFont.truetype(os.path.join(HERE, 'fredoka-600.ttf'), int(size * S))
FESTIVALS = json.load(open(own('festivals.json'), encoding='utf-8'))
script = lambda size: ImageFont.truetype(own(FESTIVALS['font']), int(size * S), layout_engine=ImageFont.Layout.RAQM)   # for the second line of a wish, in another script; some need their letters joined
def say(im, words, x, y, u, side):                       # a speech bubble that pops open; side = where the speaker is, -1 left or 1 right
    if u < .05: return
    layer = Image.new('RGBA', im.size, (0, 0, 0, 0)); d = ImageDraw.Draw(layer); lines = words.split('\n')
    f = [script(16.5 * u) if any(ord(c) > 0x24f and c.isalpha() for c in l) and FESTIVALS.get('font') else font(17 * u) for l in lines]
    w = max(d.textlength(l, font=g) for l, g in zip(lines, f)) / S / 2 + 10 * u; h = (10 * len(lines) + 7) * u; ink = (108, 62, 44)
    if len(lines) > 2: y = h + 5
    x = min(x, W - 5 - w)
    tail = [(x + side * (w - 16 * u), y + h - 3), (x + side * (w + 7 * u), y + h + 11 * u), (x + side * (w - 4 * u), y + h - 12 * u)]
    for grow, c in ((1.6, ink), (0, (255, 255, 255))):
        d.rounded_rectangle([(x - w - grow) * S, (y - h - grow) * S, (x + w + grow) * S, (y + h + grow) * S], (13 * u + grow) * S, fill=c)
        d.polygon([(a * S, b * S) for a, b in tail], fill=c)
        if grow: d.line([(a * S, b * S) for a, b in tail + tail[:2]], fill=c, width=int(2 * grow * S), joint='curve')
    for i, (l, g) in enumerate(zip(lines, f)): te = g.getname()[0] != font(9).getname()[0]; d.text((x * S, (y + (i - (len(lines) - 1) / 2) * 20 * u + (8 if te else 0)) * S), l, font=g, fill=(201, 64, 44) if te else (59, 36, 23), anchor='mm')
    im.paste(layer, (0, 0), layer)
def office(im, x):                                       # a small tower standing on the floor
    if x < -60 or x > W + 60: return
    d = ImageDraw.Draw(im); r = lambda x0, y0, x1, y1, c, q=3: d.rounded_rectangle([(x + x0) * S, y0 * S, (x + x1) * S, y1 * S], q * S, fill=c)
    r(-44, 34, 44, 200, (76, 96, 140), 6); r(-40, 38, 40, 200, (104, 130, 182), 4); r(-47, 194, 47, 203, (70, 76, 104))
    r(-34, 45, 34, 65, (255, 247, 230), 4); d.text((x * S, 55 * S), 'OFFICE', font=font(14), fill=(201, 64, 44), anchor='mm')
    for i in range(3):
        for j in range(3): r(-31 + 23 * i, 74 + 27 * j, -15 + 23 * i, 92 + 27 * j, (255, 222, 128) if (i + j) % 3 else (190, 224, 244), 2)
    r(-15, 157, 15, 194, (64, 52, 60)); r(-12, 160, -1, 194, (150, 206, 226), 1); r(1, 160, 12, 194, (150, 206, 226), 1)
def sun(im, x, y, r, rot):
    if r < 1: return
    d = ImageDraw.Draw(im)
    for i in range(10):
        a = math.radians(rot) + i * math.pi / 5; p = [(x + k * r * math.cos(a + o), y + k * r * math.sin(a + o)) for k, o in ((1.12, -.17), (1.5, 0), (1.12, .17))]; d.polygon([(u * S, v * S) for u, v in p], fill=(255, 168, 48))
    d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=(255, 206, 66))
    for k in (-1, 1): d.arc([(x + k * r * .36 - r * .15) * S, (y - r * .24) * S, (x + k * r * .36 + r * .15) * S, (y + r * .08) * S], 180, 360, fill=(130, 68, 20), width=int(1.6 * S))
    d.arc([(x - r * .36) * S, (y - r * .16) * S, (x + r * .36) * S, (y + r * .48) * S], 20, 160, fill=(130, 68, 20), width=int(1.8 * S))

def meal(im, kind, x, y, u, step):                       # what she reminds you of; u = size, step 0 to 3 moves the steam
    if u < .05: return
    if kind.startswith('emoji:'): return emoji(im, kind[6:], x, y, 76 * u)
    d = ImageDraw.Draw(im); X = lambda v: (x + v * u) * S; Y = lambda v: (y + v * u) * S
    r = lambda a, b, c, e, col, q=4: d.rounded_rectangle([X(a), Y(b), X(c), Y(e)], q * u * S, fill=col)
    o = lambda a, b, c, e, col: d.ellipse([X(a), Y(b), X(c), Y(e)], fill=col)
    p = lambda pts, col: d.polygon([(X(a), Y(b)) for a, b in pts], fill=col)
    if kind == 'cake':
        o(-46, 22, 46, 46, (214, 196, 180)); o(-46, 17, 46, 41, (255, 255, 255))
        r(-34, -2, 34, 32, (255, 176, 200), 6); r(-34, 12, 34, 18, (255, 255, 255), 1); r(-23, -24, 23, 2, (255, 214, 226), 6)
        for a in (-26, -9, 9, 26): o(a - 7, -6, a + 7, 6, (255, 255, 255))
        for a in (-13, 0, 13):
            r(a - 2.5, -42, a + 2.5, -22, (92, 170, 236), 1); k = (1, -1, -1, 1)[step] * (1 if a else -1); o(a - 4 + k, -55, a + 4 + k, -42, (255, 176, 40)); o(a - 2 + k, -50, a + 2 + k, -43, (255, 240, 160))
    elif kind == 'rings':
        g = (0, 1.5, 3, 1.5)[step]; p([(a, b - 6) for a, b in heart(44 + g)], (255, 62, 104))
        for a in (-11, 11): d.ellipse([X(a - 17), Y(-12), X(a + 17), Y(22)], outline=(196, 138, 22), width=int(7 * u * S)); d.ellipse([X(a - 16), Y(-11), X(a + 16), Y(21)], outline=(255, 208, 72), width=int(4.5 * u * S))
        p([(-18, -20), (-11, -10), (-4, -20), (-7, -25), (-15, -25)], (196, 240, 255))
    elif kind == 'gift':
        g = (0, -3, 0, -3)[step]; r(-30, -8, 30, 38, (120, 92, 208), 4); r(-35, -20 + g, 35, -4 + g, (146, 116, 232), 4); r(-6, -20 + g, 6, 38, (255, 208, 72), 1)
        for k in (-1, 1): p([(0, -20 + g), (22 * k, -40 + g), (27 * k, -24 + g)], (255, 208, 72)); p([(4 * k, -23 + g), (18 * k, -34 + g), (21 * k, -26 + g)], (214, 158, 30))
    elif kind == 'water':
        p([(-27, -42), (27, -42), (21, 42), (-21, 42)], (255, 255, 255)); top = -22 + (0, 2, 0, -2)[step]
        p([(-22.5, top), (22.5, -22 - (top + 22)), (17, 37), (-17, 37)], (72, 172, 236)); p([(-22.5, top), (22.5, -22 - (top + 22)), (22, -14), (-22, -14)], (140, 208, 250))
        for a, b in ((-9, 8), (7, 20), (3, -4)): o(a - 3, b - 3 - 3 * step, a + 3, b + 3 - 3 * step, (200, 234, 255))
        p([(8, -40), (13, -60), (17, -59), (12, -38)], (238, 84, 112))
    elif kind in FESTIVE: FESTIVE[kind](d, X, Y, r, o, p, u)
    else:
        o(-46, 12, 46, 40, (214, 196, 180)); o(-46, 7, 46, 35, (255, 255, 255)); o(-35, 11, 35, 30, (240, 232, 226))
        if kind == 'breakfast':
            r(-32, -20, 8, 22, (190, 120, 58), 9); r(-28, -16, 4, 18, (246, 206, 134), 7)
            o(-6, 0, 36, 27, (255, 255, 255)); o(6, 5, 24, 20, (255, 184, 40)); o(10, 7, 16, 11, (255, 226, 140))
        else:
            p([(-34, -8), (34, -8), (22, 24), (-22, 24)], (222, 70, 70)); o(-34, -17, 34, 1, (176, 44, 48)); o(-30, -20, 30, -3, (255, 246, 226))
            o(-20, -22, 0, -9, (84, 172, 84)); o(-2, -21, 20, -8, (246, 150, 66)); o(-9, -16, 9, -5, (255, 208, 84))
        for a in (-14, 4, 20): d.line([(X(a + 3.5 * math.sin(v * .5 + step * math.pi / 2)), Y(-26 - v * 2)) for v in range(10)], fill=(255, 255, 255), width=int(3 * u * S), joint='curve')

# One small picture for each festival, about 100 points wide round (0, 0). Colours: gold, red, leaf green, brown.
GOLD, GOLD2, RED2, LEAF, WOOD = (255, 200, 60), (214, 150, 28), (214, 44, 60), (70, 160, 80), (134, 84, 50)
def flame(p, x, y, h, w=None):
    w = w or h * .42; q = lambda k: [(x + k * w * a, y - k * h * b) for a, b in ((0, 1), (.45, .62), (.85, .34), (.8, .08), (.4, -.08), (-.4, -.08), (-.8, .08), (-.85, .34), (-.35, .6))]
    p(q(1), (255, 112, 36)); p(q(.7), (255, 178, 44)); p(q(.38), (255, 240, 170))
def petals(o, x, y, r, n, a, b):                         # a round flower
    for k in range(n): t = TAU * k / n; o(x + r * .62 * math.cos(t) - r * .42, y + r * .62 * math.sin(t) - r * .42, x + r * .62 * math.cos(t) + r * .42, y + r * .62 * math.sin(t) + r * .42, a)
    o(x - r * .5, y - r * .5, x + r * .5, y + r * .5, b)
def leaf(p, x, y, l, deg, c=LEAF):
    a = math.radians(deg); q = [(t * l, k * l * .17 * math.sin(math.pi * t ** .8)) for k in (1, -1) for t in (np.linspace(0, 1, 9) if k > 0 else np.linspace(1, 0, 9))]
    p([(x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)) for u, v in q], c)
def line(d, X, Y, pts, c, w, u): d.line([(X(a), Y(b)) for a, b in pts], fill=c, width=max(1, int(w * u * S)), joint='curve')
def fNewyear(d, X, Y, r, o, p, u):
    for x, y, l, c in ((-14, -18, 34, (255, 92, 128)), (24, 8, 26, (255, 208, 72)), (-24, 30, 20, (92, 170, 236))):
        for k in range(12):
            t = TAU * k / 12; line(d, X, Y, [(x + l * .3 * math.cos(t), y + l * .3 * math.sin(t)), (x + l * .82 * math.cos(t), y + l * .82 * math.sin(t))], c, 3.4, u); o(x + l * math.cos(t) - 2.6, y + l * math.sin(t) - 2.6, x + l * math.cos(t) + 2.6, y + l * math.sin(t) + 2.6, (255, 255, 255))
        p([(x + a, y + b) for a, b in star(l * .28)], c)
def fValentine(d, X, Y, r, o, p, u):
    line(d, X, Y, [(6, -8), (4, 16), (-4, 50)], (52, 130, 66), 5, u); leaf(p, 2, 24, 30, 205); leaf(p, 1, 32, 30, -30)
    o(-22, -50, 34, 4, (186, 24, 58)); o(-17, -46, 24, -4, (226, 44, 84)); o(-8, -42, 28, -10, (200, 30, 68)); o(-3, -38, 17, -16, (240, 84, 116)); o(3, -33, 12, -23, (186, 24, 58))
    for x, y, q in ((-36, -20, 13), (38, 22, 11), (-34, 24, 9)): p([(x + a, y + b) for a, b in heart(q)], (255, 92, 128))
def fDiwali(d, X, Y, r, o, p, u):
    o(-26, -62, 26, 0, (255, 226, 140)); flame(p, 0, 2, 52)
    d.pieslice([X(-46), Y(-42), X(46), Y(42)], 0, 180, fill=(188, 84, 44)); o(-46, -10, 46, 12, (218, 112, 62)); o(-37, -6, 37, 8, (120, 54, 30)); o(-30, -2, 30, 7, (246, 190, 70)); r(-18, 38, 18, 46, (160, 66, 34), 3); flame(p, 0, 2, 46)
    for x in (-28, -14, 0, 14, 28): y = 25 - abs(x) * .3; p([(x, y - 6), (x + 5, y), (x, y + 6), (x - 5, y)], GOLD)
def fChristmas(d, X, Y, r, o, p, u):
    r(-7, 32, 7, 48, WOOD, 2)
    for y, w, c in ((36, 42, (38, 124, 70)), (12, 33, (48, 142, 80)), (-12, 24, (60, 160, 92))): p([(0, y - 38), (w, y), (w * .5, y + 4), (0, y), (-w * .5, y + 4), (-w, y)], c)
    for x, y, c in ((-20, 30, RED2), (4, 26, GOLD), (24, 31, (92, 170, 236)), (-9, 6, (92, 170, 236)), (14, 8, RED2), (-3, -16, GOLD), (8, -22, RED2)): o(x - 4.6, y - 4.6, x + 4.6, y + 4.6, c)
    p([(a, b - 50) for a, b in star(12)], GOLD)
FESTIVE = dict(newyear=fNewyear, valentine=fValentine, diwali=fDiwali, christmas=fChristmas)   # a festival without a drawing shows its emoji
if os.path.exists(own('festivals.py')): exec(compile(open(own('festivals.py'), encoding='utf-8').read(), 'festivals.py', 'exec'))     # your own drawings: mine/festivals.py adds to FESTIVE

def chair(im):                                           # an office chair, seen from the front
    d = ImageDraw.Draw(im); r = lambda a, b, c, e, col, q=4: d.rounded_rectangle([a * S, b * S, c * S, e * S], q * S, fill=col)
    r(154, 186, 166, 214, (74, 80, 98), 2); d.line([(122 * S, 218 * S), (160 * S, 208 * S), (198 * S, 218 * S)], fill=(74, 80, 98), width=6 * S, joint='curve')
    for x in (122, 198): d.ellipse([(x - 5) * S, 215 * S, (x + 5) * S, 225 * S], fill=(48, 52, 66))
    r(112, 74, 208, 170, (62, 70, 94), 18); r(117, 79, 203, 166, (88, 100, 134), 14)
    for x in (99, 207): r(x, 124, x + 14, 131, (62, 70, 94), 3); r(x + 4, 128, x + 9, 156, (62, 70, 94), 2)
def desk(im, step):                                      # stands in front of her: a desk, the back of a laptop, a mug and a sign
    d = ImageDraw.Draw(im); r = lambda a, b, c, e, col, q=4: d.rounded_rectangle([a * S, b * S, c * S, e * S], q * S, fill=col)
    for x in (68, 244): r(x, 150, x + 12, 224, (150, 98, 60), 2)
    r(74, 152, 250, 178, (172, 116, 72), 3); r(60, 142, 264, 156, (206, 148, 96), 5)
    for a, b in ((140, 122), (182, 202)):                # sleeves
        d.line([(a * S, 104 * S), (b * S, 124 * S), (b * S, 133 * S)], fill=tuple(RIG['sleeve'][0]), width=13 * S, joint='curve'); d.line([(a * S, 104 * S), (b * S, 124 * S), (b * S, 133 * S)], fill=tuple(RIG['sleeve'][1]), width=10 * S, joint='curve')
    for x, k in ((121, 0), (203, 1)):                    # her hands, typing
        y = 139 - 3 * ((step + k) % 2); d.ellipse([(x - 9) * S, (y - 5) * S, (x + 9) * S, (y + 5) * S], fill=tuple(RIG['hand'][0])); d.arc([(x - 9) * S, (y - 5) * S, (x + 9) * S, (y + 5) * S], 180, 360, fill=tuple(RIG['hand'][1]), width=S)
    r(130, 107, 194, 142, (112, 120, 136), 5); r(132, 109, 192, 140, (188, 196, 210), 4); r(122, 139, 202, 145, (138, 146, 162), 3)
    d.polygon([((162 + a) * S, (124 + b) * S) for a, b in heart(6)], fill=(255, 92, 128))
    r(224, 122, 244, 143, (255, 255, 255), 4); d.arc([238 * S, 126 * S, 252 * S, 138 * S], -90, 90, fill=(255, 255, 255), width=3 * S)
    for a in (230, 238): d.line([((a + 2.5 * math.sin(v * .6 + step * math.pi / 2)) * S, (118 - v * 1.6) * S) for v in range(9)], fill=(255, 255, 255), width=2 * S, joint='curve')
    r(68, 120, 108, 143, (70, 96, 148), 3); d.text((88 * S, 131.5 * S), 'WORK', font=font(12), fill=(255, 255, 255), anchor='mm')

def confetti(im, step):                                  # falls a quarter of its spacing at each step, so four steps repeat
    d = ImageDraw.Draw(im); colours = ((255, 92, 128), (255, 208, 72), (92, 170, 236), (120, 204, 120), (255, 255, 255))
    for i in range(14):
        x = 10 + 23 * i
        for j in range(-1, 4):
            y = (i * 37) % 64 + 64 * j + 16 * step
            if y > 232 or y < 2: continue
            a = i + step * math.pi / 2; w, h = 3.4 * math.cos(a) + 1, 5; d.polygon([((x + u * w + v * 1.5) * S, (y + v * h - u * 1.5) * S) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], fill=colours[(i * 2) % 5])

def draw_fx(im, f):
    if f[0] in ('confetti', 'say', 'office', 'sun', 'meal', 'desk', 'tile', 'spot', 'pill', 'icon', 'portrait'): return globals()[f[0]](im, *f[1:])
    kind, x, y, r, rot = f
    if r < 1: return
    layer = Image.new('RGBA', im.size, (0, 0, 0, 0)); d = ImageDraw.Draw(layer); a = math.radians(rot)
    if kind == 'lips':
        for shape in LIPS: d.polygon([((x + r * (u * math.cos(a) - v * math.sin(a))) * S, (y + r * (u * math.sin(a) + v * math.cos(a))) * S) for u, v in shape], fill=(206, 24, 72))
    elif kind == 'puff': d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=(255, 255, 255, 235))
    else:
        base = {'heart': heart(r), 'star': star(r), 'z': [(u * r, v * r) for u, v in ZED]}[kind]
        fill, edge = {'heart': ((255, 62, 104), (186, 20, 62)), 'star': ((255, 208, 64), (206, 134, 20)), 'z': ((255, 255, 255), (108, 128, 160))}[kind]
        q = [((x + u * math.cos(a) - v * math.sin(a)) * S, (y + u * math.sin(a) + v * math.cos(a)) * S) for u, v in base]
        d.polygon(q, fill=fill); d.line(q + q[:2], fill=edge, width=max(2, int(r * .13 * S)), joint='curve')
        if kind == 'heart': d.ellipse([(x - r * .55) * S, (y - r * .6) * S, (x - r * .2) * S, (y - r * .28) * S], fill=(255, 190, 206))
    im.paste(layer, (0, 0), layer)

FLOOR = 222                                              # where her feet stand
def frame(room, pose):
    p = {**REST, **pose}; im = room.copy()
    if p['only']: draw_fx(im, p['only']); return im.resize((W, H), Image.BOX)
    if p['badge']:
        draw_fx(im, ('heart', 26, 25, 21, 0)); ImageDraw.Draw(im).text((26 * S, 23 * S), p['badge'], font=font(17), fill=(255, 255, 255), anchor='mm'); return im.resize((W, H), Image.BOX)
    if p['heart'] > 5: return closeup(p['close']).resize((W, H), Image.BOX)
    for f in p['back']: draw_fx(im, f)
    pup = BODY.copy(); pup.alpha_composite(turn(face(p), RIG['neck'], p['head'], 1, p['hx'], p['hy']))
    if p['bed'] < .95: pup.alpha_composite(turn(ARM, RIG['elbow'], p['arm'], p['reach']))
    cx, cy = W / 2 + p['x'], FLOOR + p['y']; g = p['size'] * S / K
    lift = min(1, max(0, -p['y'] / 70)); w = (30 + 62 * abs(math.sin(math.radians(p['rot'])))) * p['size'] * (1 - .45 * lift)
    if p['shade'] > 0:
        sh = Image.new('L', im.size, 0); off = 60 * math.sin(math.radians(p['rot'])); ImageDraw.Draw(sh).ellipse([(cx + off - w) * S, (FLOOR - 7 * p['size']) * S, (cx + off + w) * S, (FLOOR + 6 * p['size']) * S], fill=int(105 * p['shade'] * (1 - .6 * lift)))
        im.paste((70, 26, 14), (0, 0), sh.filter(ImageFilter.GaussianBlur(7)))
    if p['bed'] > 0: bed(im, p['bed'], False)
    # feet stay put: scale, lean and turn about them
    a = math.radians(p['rot']); fx, fy = at(p['pivot'] or RIG['feet']); M = np.array([[math.cos(a), -math.sin(a)], [math.sin(a), math.cos(a)]]) @ np.array([[1, -p['lean'] / 200], [0, 1]]) @ np.diag([g * p['sx'], g * p['sy']])
    N = np.linalg.inv(M); t = np.array([fx, fy]) - N @ np.array([cx * S, cy * S])
    out = pup.transform(im.size, Image.AFFINE, (N[0, 0], N[0, 1], t[0], N[1, 0], N[1, 1], t[1]), Image.BICUBIC)
    if p['sit']:                                         # upper body behind the desk, lower legs under it
        chair(im); legs = pup.transform(im.size, Image.AFFINE, (K / S, 0, fx - K / S * (cx + 1) * S, 0, K / S, fy - K / S * FLOOR * S), Image.BICUBIC)
        out.paste((0, 0, 0, 0), (0, 150 * S, W * S, H * S)); legs.paste((0, 0, 0, 0), (0, 0, W * S, 170 * S)); im.paste(legs, (0, 0), legs)
    if p['bed'] > .9: out.paste((0, 0, 0, 0), (0, 222 * S, W * S, H * S))   # nothing hangs out under the blanket
    im.paste(out, (0, 0), out)
    if p['bed'] > 0: bed(im, p['bed'], True)
    for f in p['fx']: draw_fx(im, f)
    if p['heart']:                                       # a growing heart opens the close-up
        m = Image.new('L', im.size, 0); ImageDraw.Draw(m).polygon([((W / 2 + u * p['heart']) * S, (112 + v * p['heart']) * S) for u, v in heart(160)], fill=255); im.paste(closeup(p['close']), (0, 0), m)
    return im.resize((W, H), Image.BOX)

PINK, RED = (255, 208, 222), (222, 24, 78)
MARKS = [((28, 46), (26, 108)), ((206, 38), (288, 34)), ((272, 206), (206, 196))]   # where each kiss leaves a heart and a pair of lips
def closeup(p):
    p = {**REST, 'rise': 0, 'grow': 1, 'marks': 0, 'words': 0, 'pulse': 0, **p}; im = Image.new('RGB', (W * S, H * S), PINK)
    pup = BODY.copy(); pup.alpha_composite(turn(face(p), RIG['neck'], p['head']))
    c = np.array(pup); c[:int(62.5 * K), int((61 + PAD) * K):, 3] = 0          # no arm here, and round the picture's square edges
    c[..., 3] = np.clip((np.array(Image.fromarray(c[..., 3]).filter(ImageFilter.GaussianBlur(4))).astype(np.float32) - 105) * 3.2, 0, 255); pup = Image.fromarray(c, 'RGBA')
    z = K / (3.05 * p['grow'] * S); nx, ny = at(RIG['neck']); X, Y = 104 * S, (170 + 190 * p['rise']) * S
    out = pup.transform(im.size, Image.AFFINE, (z, 0, nx - z * X, 0, z, ny - z * Y), Image.BICUBIC); im.paste(out, (0, 0), out)
    for i, (h, l) in enumerate(MARKS):
        u = min(1, max(0, p['marks'] - i))
        if u: draw_fx(im, ('heart', 104 + (h[0] - 104) * u, 128 + (h[1] - 128) * u, 22 * u * (1.1 if p['pulse'] else 1), -10 + 10 * i))
        if u == 1: draw_fx(im, ('lips', *l, 18, -14 + 14 * i))
    if p['words']:
        d = ImageDraw.Draw(im)
        for y, w in ((96, 'LOVE'), (142, 'YOU')): d.text((242 * S, (119 + (y - 119) * p['words']) * S), w, font=font((47 if p['pulse'] else 45) * p['words']), fill=RED, anchor='mm', stroke_width=3 * S, stroke_fill=(255, 255, 255))
    return im
def bed(im, u, front):                                   # a mattress and pillow slide in, then a blanket is pulled up
    layer = Image.new('RGBA', im.size, (0, 0, 0, 0)); d = ImageDraw.Draw(layer); r = lambda x0, y0, x1, y1, c, q: d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], q * S, fill=c)
    if not front:
        dx = -330 * (1 - ease(clamp(u * 2)))
        r(46 + dx, 206, 302 + dx, 232, (142, 92, 56), 6); r(50 + dx, 194, 298 + dx, 222, (250, 243, 230), 9); r(224 + dx, 174, 294 + dx, 214, (255, 255, 255), 13); r(230 + dx, 179, 288 + dx, 209, (243, 236, 246), 9)
    elif u > .5:
        v = ease(clamp(u * 2 - 1)); right = 60 + 172 * v
        r(52, 160, right, 224, (238, 86, 128), 14); r(max(52, right - 17), 159, right + 2, 225, (255, 214, 226), 8)
        for i in range(6):
            x = 72 + 24 * i
            if x < right - 24: d.polygon([((x + a) * S, (180 + 18 * (i % 2) + b) * S) for a, b in heart(5)], fill=(255, 170, 194))
    im.paste(layer, (0, 0), layer)

ease = lambda u: u * u * (3 - 2 * u)
clamp = lambda v, a=0, b=1: min(b, max(a, v))
def key(t, *k):
    if t <= k[0][0]: return k[0][1]
    for (a, u), (b, v) in zip(k, k[1:]):
        if t <= b: return u + (v - u) * ease((t - a) / (b - a))
    return k[-1][1]
on = lambda t, a, b, f=.2: key(t, (a - f, 0), (a, 1), (b, 1), (b + f, 0))
blink = lambda t, *at_: 0 if any(abs(t - a) < .075 for a in at_) else 1
s, TAU = math.sin, 2 * math.pi
def talk(m, v): return dict(mouth=m if v > .12 else None, wide=v)
def burst(t, t0, n, kinds, y=70, spread=128, r=9, life=1.0):
    o = []
    for i in range(n):
        u = (t - t0 - .03 * i) / life; d = -1 + 2 * i / (n - 1)
        if 0 < u < 1: o.append((kinds[i % len(kinds)], 160 + d * spread * (.35 + .65 * math.sqrt(u)), y - (46 - 18 * abs(d)) * math.sqrt(u) + 34 * u * u, r * clamp(u * 6) * clamp((1 - u) * 4), 24 * d + 40 * d * u))
    return o

LIE = dict(rot=90, x=-98, y=-26, head=4, shade=0)
def idle(t): return dict(sy=1 + .006 * s(TAU * t / 2), lean=2.2 * s(TAU * t / 4), head=1.6 * s(TAU * t / 4 + .5) + 3 * on(t, 1.6, 2.4, .3), arm=3 * s(TAU * t / 2) , open=blink(t, .8, 2.9, 3.12))
def arrive(t):
    pk = on(t, .95, 1.7, .3); h = clamp((t - 2.3) / 1.35); n = min(2.999, h * 3); leg = s(math.pi * (n % 1)); walk = 2.25 < t < 3.7; j = clamp((t - 3.95) / .5); ta = on(t, 4.1, 4.95, .2)
    land = on(t, 3.72, 3.76, .1) + .8 * on(t, 4.5, 4.52, .1)
    return dict(x=(205 - 72 * pk) if t < 2.2 else 205 * (1 - .35 * ease(h) - .65 * h), y=-(26 * leg if walk else 0) - 34 * 4 * j * (1 - j), rot=-17 * pk if t < 2.2 else (-5 + 8 * (int(n) % 2)) * leg * walk, pivot=None,
        sy=1 - .09 * land + (.05 * leg if walk else 0) + .05 * on(t, 4.1, 4.2, .12), sx=1 + .07 * land - (.03 * leg if walk else 0), head=6 * pk - 5 * ta, arm=14 * s(TAU * t * 1.9) * (pk + ta) + 8 * leg * walk,
        open=blink(t, 1.35, 3.75) * (0 if 4.15 < t < 4.85 else 1), happy=ta, blush=.8 * ta, **talk('laugh', ta), fx=burst(t, 4.1, 6, ('heart', 'star'), y=52))
def wave(t):
    a = on(t, .3, 2.3, .3); return dict(arm=-6 * a + 20 * s(TAU * (t - .3) * 1.8) * a, lean=-5 * a, head=-6 * a + 1.5 * s(TAU * t * 1.8) * a, y=-7 * abs(s(TAU * t * .9)) * a, open=blink(t, .2, 1.5, 2.5), blush=.5 * a, **talk('laugh', .8 * a))
def kiss(t):
    to = on(t, .6, 1.15, .4); out = on(t, 1.45, 2.3, .28); fx = []
    for t0, dx, dy, r in ((1.3, 52, -26, 26), (1.55, 92, -78, 17), (1.8, -96, -62, 19)):
        u = (t - t0) / 1.45
        if 0 < u < 1: fx.append(('heart', 178 + dx * u + 7 * s(u * 9), 68 + dy * u * .6, r * (.3 + .7 * u) * clamp(u * 6) * clamp((1 - u) * 6), 14 * s(u * 7 + dx)))
    return dict(arm=-50 * to - 6 * out, reach=1 + .3 * to + .25 * out, head=5 * to - 6 * out, hy=1.5 * to, lean=4 * out, open=0 if .55 < t < 1.3 or abs(t - 3) < .075 else 1, mouth='kiss' if .5 < t < 1.42 else ('laugh' if out > .3 else None), wide=.45 * out, blush=on(t, .7, 2.8, .4), fx=fx)
def hug(t):
    a = on(t, .65, 2.15, .45); fx = burst(t, 1.0, 5, ('heart',), y=92, spread=138, r=12, life=1.5)
    return dict(size=1 + .42 * a, y=62 * a, head=-9 * a + 2 * s(TAU * t * .8) * a, rot=3 * s(TAU * t * .8) * a, arm=(-34 + 5 * s(TAU * t * .8)) * a, reach=1 + .12 * a, open=0 if .7 < t < 2.2 else 1, happy=1, blush=a, mouth=None, shade=1 - .6 * a, fx=fx)
def knock(t):
    a = on(t, .6, 2.2, .4); k = max(0, s(TAU * (t - .75) * 2.6)) * on(t, .8, 1.9, .08)
    return dict(size=1 + .4 * a + .012 * k, y=60 * a, arm=(-16 + 9 * k) * a, reach=1 + .12 * a + .3 * k, head=5 * a - 9 * on(t, 1.5, 1.95, .2), hy=-1 * a, rot=-3 * a, open=blink(t, .3, 1.35, 2.3), brow=0, shade=1 - .6 * a, **talk('oh', .55 * on(t, 1.0, 1.95)))
def fall(t):
    dn = key(t, (.3, 0), (.42, -.05), (.82, 1), (.94, .93), (1.06, 1), (2.05, 1), (2.75, 0)); wob = s(TAU * t * 5) * on(t, .08, .3, .08); st = on(t, 1.05, 1.95, .18)
    fx = [('star', 254 + 26 * math.cos(TAU * (t * .7 + i / 4)), 158 + 7 * s(TAU * (t * .7 + i / 4)), 9 * st, 60 * i + 90 * t) for i in range(4)] if st > .05 else []
    la = on(t, 2.8, 3.4, .2)
    return dict(rot=88 * dn + 3 * wob, x=-100 * dn, y=-24 * dn - 12 * on(t, 2.4, 2.45, .3), arm=24 * on(t, .2, .85, .15) * s(TAU * t * 3) + 14 * dn, head=5 * dn - 5 * la, sy=1 + .015 * s(TAU * t * 4) * la, open=(0 if .9 < t < 2.0 else blink(t, 2.4)) * (0 if la > .5 else 1), happy=la,
        blush=.9 * la, mouth='oh' if .15 < t < .95 else ('laugh' if la > .15 else ('sad' if .95 <= t < 2 else None)), wide=.8 if t < 1 else la, fx=fx)
def giggle(t):
    a = on(t, .28, 2.0, .25); w = s(TAU * t * 3.6) * a
    return dict(sy=1 + .018 * w, sx=1 - .01 * w, lean=9 * s(TAU * t * 1.8) * a, head=7 * s(TAU * t * 1.8 + .6) * a, arm=(-30 + 6 * w) * a, y=-3 * max(0, w), open=0 if .25 < t < 2.0 else 1, happy=1, blush=a, **talk('laugh', a))
def sulk(t):
    c = on(t, .3, 3.9, .25); gone = key(t, (1.35, 0), (2.0, 1), (2.7, 1), (3.1, .62), (3.5, .62), (4.0, 0)); st = abs(s(TAU * t * 2.2)) * (on(t, 1.45, 1.95, .1) + on(t, 3.6, 3.95, .1)); fx = []
    for d in (-1, 1):
        u = (t - .5) / .6
        if 0 < u < 1: fx.append(('puff', 160 + d * (34 + 26 * u), 34 - 18 * u, 8 * s(math.pi * u), 0))
    return dict(x=205 * gone, y=-9 * st, rot=-9 * on(t, 3.05, 3.5, .15), head=6 * c - 4 * on(t, .5, .65, .12), hy=1.2 * c, arm=-9 * c, sy=1 - .03 * (on(t, .45, .6, .1)), brow=c if c > .3 and t < 3.0 else 0, mouth='sad' if c > .3 and t < 3.05 else None, open=.6 if c > .4 and t < 3 else blink(t, 3.3), blush=.9 * c, fx=fx)
def mix(a, b, u): return {k: (a.get(k, REST[k]) + (b.get(k, REST[k]) - a.get(k, REST[k])) * u) for k in ('rot', 'x', 'y', 'head', 'shade')}
def sleepIn(t):
    yw = on(t, .4, .85, .25); u = key(t, (1.15, 0), (1.7, 1)); p = mix({}, LIE, u); p['y'] -= 26 * 4 * u * (1 - u) * .5
    return {**p, 'bed': clamp((t - .75) / 1.55), 'open': 0 if yw > .4 or t > 1.6 else (.6 if t > 1.1 else 1), 'head': p['head'] - 6 * yw, 'arm': -34 * yw * (1 - u) - 70 * u, **talk('oh', yw)}
def sleep(t):
    b = s(TAU * t / 3.2); fx = []
    for i in range(2):
        u = (t / 3.2 + i / 2) % 1; fx.append(('z', 268 + 22 * u + 3 * s(u * 9), 148 - 58 * u, (7 + 7 * u) * clamp(u * 6) * clamp((1 - u) * 5), 12 * s(u * 6)))
    return dict(LIE, bed=1, open=0, arm=-70, y=LIE['y'] - .8 * b, sx=1 + .012 * b, mouth='oh', wide=.12 + .08 * b, fx=fx)
def wake(t):
    u = key(t, (.55, 0), (1.1, 1)); p = mix(LIE, {}, u); p['y'] -= 13 * 4 * u * (1 - u); st = on(t, 1.35, 1.6, .2)
    return {**p, 'bed': clamp(1 - (t - .25) / 1.1), 'open': 0 if t < .15 or st > .5 else blink(t, .4), 'happy': st, 'arm': -70 * (1 - u) + 10 * st, 'sy': 1 + .03 * st, 'head': p['head'] - 5 * st, **talk('laugh', .7 * st)}
pop = lambda t, a, b: key(t, (a, 0), (a + .18, 1.12), (a + .3, 1), (b, 1), (b + .15, 0))
def stroll(t, a, b):                                     # walks on the spot
    v = on(t, a, b, .15); n = t * 3.4; up = abs(s(math.pi * n)); return dict(y=-8 * up * v, rot=(4 if int(n) % 2 else -4) * up * v, lean=5 * v, sy=1 + .02 * up * v, arm=9 * s(math.pi * n) * v)
def morning(t):
    yw = on(t, .3, .85, .25); hi = on(t, 1.3, 2.75, .25); up = key(t, (.5, 0), (1.35, 1), (2.8, 1), (3.15, 0))
    return dict(back=[('sun', 66, 78, 34 * up, 30 * t)], arm=-20 * yw + 18 * s(TAU * (t - 1.2) * 1.8) * hi, head=-6 * yw - 5 * hi, sy=1 + .035 * yw, lean=-4 * hi, y=-5 * abs(s(TAU * t * .9)) * hi, open=0 if .15 < t < 1.05 else blink(t, 2.1),
        blush=.6 * hi, **(talk('oh', yw) if t < 1.15 else talk('laugh', .9 * hi)), fx=[('say', 'Good\nmorning!', 256, 34, pop(t, 1.2, 2.8), -1)])
def leaving(t):
    w = stroll(t, .75, 2.35); g = on(t, .35, 2.6, .2)
    return {**w, 'back': [('office', key(t, (0, -62), (.45, 58), (.8, 58), (2.4, -62)))], 'open': blink(t, .5, 1.9), 'blush': .4 * g, **talk('laugh', .7 * g), 'fx': [('say', 'I left\nthe office!', 258, 32, pop(t, .4, 2.7), -1)]}
def arrived(t):
    w = stroll(t, .15, 1.3); j = clamp((t - 1.55) / .45); g = on(t, 1.5, 2.6, .2)
    return {**w, 'y': w['y'] - 26 * 4 * j * (1 - j), 'back': [('office', key(t, (0, 382), (1.4, 262), (2.6, 262), (3.0, 382)))], 'open': 0 if 1.6 < t < 2.4 else blink(t, .6), 'happy': 1, 'blush': .7 * g, 'head': -5 * g, 'arm': w['arm'] + 14 * s(TAU * t * 1.9) * g, **talk('laugh', g), 'fx': [('say', "I'm at\nthe office!", 62, 34, pop(t, 1.45, 2.7), 1)]}
def love(t):                                             # a close-up on pink: three kisses, three hearts, then the words
    # few different pictures, each held for a moment, so the clip stays small
    n = int(t * FPS); f = lambda sec: round(sec * FPS)
    if n < f(.4): return dict(heart=.02 + .3 * (n // 2 + 1) ** 1.6 / 3.8, close=dict(rise=1))
    if n >= f(6.0): return dict(heart=max(.05, .75 - .25 * ((n - f(6.0)) // 2)), close=dict(rise=1))
    if n < f(.95): return dict(heart=9, close=dict(rise=(.55, .12, -.05, 0)[min(3, (n - f(.4)) // 2)]))
    k = n - f(.95); each = f(.7)
    if k < 3 * each:
        i, u = divmod(k, each); kissing = 2 <= u < 7; fly = min(1, max(0, (u - 3) // 2 + 1) / 2) if u >= 3 else 0
        return dict(heart=9, close=dict(open=0 if kissing else 1, mouth='kiss' if kissing else None, blush=.9, head=5 if kissing else 0, grow=1.05 if kissing else 1, marks=i + fly))
    k -= 3 * each; pulse = (k // 4) % 2; words = (.6, 1.12)[k // 2] if k < 4 else 1
    return dict(heart=9, close=dict(open=0, happy=1, mouth='laugh', wide=1, blush=1, head=-5 if (k // 8) % 2 else 4, marks=3, words=words, pulse=pulse))
def cheer(party):                                        # she shows something: the sign itself (thing and words) is a separate picture that the board lays over this clip
    def clip(t):                                         # eight pictures a second, and the middle repeats, to stay small
        n = int(t * FPS) // 2; c = n % 4; g = 0 if n < 2 or n > 21 else 1
        return dict(arm=(12, 0, -12, 0)[c] * g, head=(-4, -2, 0, -2)[c] * g, y=(0, -4, 0, -4)[c] * g, lean=-3 * g, blush=.5 * g, **talk('laugh', .8 * g), back=[('confetti', c)] if party and g else [])
    return clip
# name: (clip below it, the thing on the left, what she says). "-eve" uses the same thing with other words.
SIGNS = dict(breakfast=('offer', 'breakfast', 'Time for\nbreakfast!'), lunch=('offer', 'lunch', 'Time for\nlunch!'), water=('offer', 'water', 'Drink some\nwater!'),
    birthday=('party', 'cake', 'Happy\nbirthday!'), anniversary=('party', 'rings', 'Happy\nanniversary!'), special=('party', 'gift', "It's a\nspecial day!"))
for f in FESTIVALS['festivals']:
    if 'wish' in f: SIGNS[f['id']] = ('party', f['id'] if f['id'] in FESTIVE else 'emoji:' + f['icon'], f['wish'] + ('\n' + FESTIVALS['under'] if f.get('under') else ''), f.get('short', f['name']) + ' is\ntomorrow!')
SIGNS['dayoff'] = ('offer', 'emoji:🏖️', 'No work\ntoday!', 'No work\ntomorrow!')
TALK = json.load(open(own('talk.json'), encoding='utf-8'))
SIGNS['forme'] = ('offer', 'emoji:💌', 'For me?')
for k, v in TALK['answers'].items(): SIGNS[k] = ('mope' if v.get('low') else 'offer', 'emoji:' + v['icon'], v['words'])
EMOJI = ImageFont.truetype(os.environ.get('EMOJI', '/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf'), 109)
def emoji(im, c, x, y, size):
    if size < 2: return
    e = Image.new('RGBA', (160, 160), (0, 0, 0, 0)); ImageDraw.Draw(e).text((80, 80), c, font=EMOJI, embedded_color=True, anchor='mm'); e = e.crop(e.getbbox()); k = size * S / max(e.size)
    e = e.resize((max(1, int(e.width * k)), max(1, int(e.height * k))), Image.LANCZOS); im.paste(e, (int(x * S - e.width / 2), int(y * S - e.height / 2)), e)
def tile(im, icon, words):                               # one thing he can say; the board puts it where it belongs
    d = ImageDraw.Draw(im); lines = words.split('\n')
    for a, b, c in ((3, 65, (204, 156, 112)), (0, 62, (255, 250, 240))): d.rounded_rectangle([5 * S, (100 + a) * S, 105 * S, (100 + b) * S], 14 * S, fill=c)
    emoji(im, icon, 55, 116, 21); d = ImageDraw.Draw(im); size = min(14, 14 * 90 / max(d.textlength(l, font=font(14)) / S for l in lines))
    for i, l in enumerate(lines): d.text((55 * S, (100 + (43 if len(lines) == 1 else 36 + 15 * i)) * S), l, font=font(size), fill=(59, 36, 23), anchor='mm')
def spot(im, icon, r=23):                                # a round button
    d = ImageDraw.Draw(im)
    for a, c in ((3, (204, 156, 112)), (0, (255, 250, 240))): d.ellipse([(50 - r) * S, (130 - r + a) * S, (50 + r) * S, (130 + r + a) * S], fill=c)
    if icon == 'menu': [d.rounded_rectangle([(50 - 8) * S, (130 + a - 1.4) * S, (50 + 8) * S, (130 + a + 1.4) * S], 1.4 * S, fill=(176, 58, 38)) for a in (-6, 0, 6)]
    else: emoji(im, icon, 50, 130, r * 1.2)
def pill(im, words):
    d = ImageDraw.Draw(im)
    for a, c in ((2.5, (204, 156, 112)), (0, (255, 250, 240))): d.rounded_rectangle([20 * S, (100 + a) * S, 88 * S, (126 + a) * S], 13 * S, fill=c)
    d.text((54 * S, 113 * S), words, font=font(14), fill=(176, 58, 38), anchor='mm')
TILES = {'say-' + k: ('tile', v['icon'], v['say']) for k, v in TALK['replies'].items() if k != 'heart'}
TILES.update({'say-heart': ('spot', '❤️'), 'say-talk': ('spot', '💬'), 'say-more': ('pill', 'More'), 'say-write': ('pill', 'Write'), 'say-aim': ('spot', '🎯')})
def icon(im, c, size=28):                                # for the menu, on the colour of its cards (CREAM in pack.py)
    ImageDraw.Draw(im).rectangle([0, 0, W * S, H * S], fill=(255, 250, 240)); emoji(im, c, 20, 20, size)
def portrait(im):                                        # her face, in the corner of the menu
    ImageDraw.Draw(im).rectangle([0, 0, W * S, H * S], fill=(255, 250, 240)); d = 48 * S; x, y = at((11, -3)); k = 56 * K
    a = Image.new('RGBA', (d, d), (138, 199, 176, 255)); f = FULL.crop((int(x), int(y), int(x + k), int(y + k))).resize((d, d), Image.LANCZOS); a.alpha_composite(f)
    m = Image.new('L', (d, d), 0); ImageDraw.Draw(m).ellipse([0, 0, d - 1, d - 1], fill=255); im.paste(a.convert('RGB'), (6 * S, 6 * S), m)
MENU = '💌💬📅⏰📶📱🎂💍🎁🎯🔁✅'                             # pictures the menu uses besides those of messages and festivals
COMMON = '😊😅🤣😁😉😋😎🥲😭😢😡🙄🤔😮🙏👏🔥💋✨💯🌹🥳💊💐🗑'         # besides those, so that typed messages can have them
def code(c): return 'icon-%x' % ord(c[0])
ACTS = re.findall(r'\{ "\w+",\s*"([^"]+)"', open(os.path.join(HERE, '../board/Tinyou/config.h'), encoding='utf-8').read())   # the buttons on the phone
ICONS = {code(c): ('icon', c) for c in [*MENU, *COMMON, *ACTS, *(v['icon'] for v in TALK['replies'].values()), *(v['icon'] for v in TALK['answers'].values()), *(f['icon'] for f in FESTIVALS['festivals'])]}
TILES.update(ICONS); TILES['icon-face'] = ('portrait',); TILES['say-menu'] = ('spot', 'menu', 18)
def low(t):                                              # a hard day: she looks down and breathes slowly, until one of them reaches out
    b = (0, 0, 1, 1)[int(t * FPS) // 12 % 4]; return dict(head=11, hy=1.6, hx=-.6, lean=-3, arm=36, reach=.94, open=.6, mouth='sad', sy=1 - .006 * b, y=.6 * b)
def mope(t):
    n = int(t * FPS) // 2; c = n % 8 // 4; g = 0 if n < 2 or n > 21 else 1; return dict(head=10 * g + c * g, hy=1.4 * g, lean=-3 * g, arm=30 * g, reach=1 - .05 * g, open=.6 if g else 1, mouth='sad' if g else None)
def sign(name, n): return dict(only=('meal', SIGNS[name][1], 66, 118, 1, 0) if n == 0 else ('say', SIGNS[name][1 + n], 254, 34, 1, -1))
def work(t):                                             # typing at the desk, a look up now and then; the loop repeats
    n = int(t * FPS) // 3; c = n % 4; up = 12 <= n < 17
    return dict(sit=True, shade=0, y=38 - (c % 2 if not up else 0), hy=0 if up else 1.4, head=(3, 4, 3, 5)[c] if not up else -4, arm=172 + 4 * (c % 2), open=0 if n == 6 else 1, mouth='laugh' if up else None, wide=.4, blush=.4 if up else 0, fx=[('desk', c)])
def badge(t):                                            # a heart with the number of missed messages, one picture for each number
    n = round(t * FPS) + 1; return dict(badge=str(n) if n < 10 else '9+')
CLIPS = {f.__name__: (n, f) for f, n in ((arrive, 5.4), (idle, 4), (wave, 2.8), (kiss, 3.4), (hug, 2.8), (knock, 3), (fall, 3.8), (giggle, 2.4), (sulk, 4.3), (sleepIn, 2.4), (sleep, 3.2), (wake, 2), (morning, 3.2), (leaving, 3), (arrived, 3.1), (love, 6.4))}
CLIPS.update(offer=(3.0667, cheer(False)), party=(3.0667, cheer(True)), mope=(3.0667, mope), low=(48 / FPS, low), badge=(10 / FPS, badge), work=(4, work))
CLIPS.update({'sign-' + k: ((len(v) - 1) / FPS, lambda t, k=k: sign(k, round(t * FPS))) for k, v in SIGNS.items()})

def whole(name):                                         # a clip with its sign, fully open: what the desktop test compares with
    s, k = (name[:-4], 1) if name.endswith('-eve') else (name, 0); base, thing, *words = SIGNS[s]; p = CLIPS[base][1](8 / FPS)
    return {**p, 'fx': [('meal', thing, 66, 118, 1, 0), ('say', words[k], 254, 34, 1, -1)]}
CLIPS.update({k: (1 / FPS, lambda t, v=v: dict(only=v)) for k, v in TILES.items()})
def job(a):
    out, room, clip, i = a; im = Image.open(room).convert('RGB').resize((W * S, H * S), Image.BICUBIC)
    open(f'{out}/{clip}_{i:03d}.rgb', 'wb').write(frame(im, CLIPS[clip][1](i / FPS) if clip in CLIPS else whole(clip)).tobytes())
if __name__ == '__main__':
    out, room, want = sys.argv[1], sys.argv[2], sys.argv[3:]; os.makedirs(out, exist_ok=True)
    n = {c: round(l * FPS) for c, (l, _) in CLIPS.items()}; json.dump(n, open(f'{out}/clips.json', 'w')); json.dump({k: v[0] for k, v in SIGNS.items()}, open(f'{out}/signs.json', 'w'))
    # the background goes through the same resize, so an empty pixel is exactly equal
    im = Image.open(room).convert('RGB').resize((W * S, H * S), Image.BICUBIC).resize((W, H), Image.BOX); bg = im.tobytes()
    jobs = [(out, room, *((c := w.split(':'))[0], int(c[1]))) for w in want] or [(out, room, c, i) for c in n for i in range(n[c])] + [(out, room, k + e, 8) for k, v in SIGNS.items() for e in ('', '-eve')[:len(v) - 2]]
    with ProcessPoolExecutor() as ex: list(ex.map(job, jobs, chunksize=4))
    open(f'{out}/bg.rgb', 'wb').write(bg)
