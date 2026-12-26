"""Turns rendered frames into a character pack, board/Tinyou/assets.c and assets.h.
python3 pack.py FRAMES_DIR CARDS_DIR OUT_DIR"""
import hashlib, json, pickle, sys, os, zlib, struct
import numpy as np
try: import zopfli.zlib as zopfli                          # optional, packs a little tighter
except ImportError: zopfli = None
from concurrent.futures import ProcessPoolExecutor
W, H = 320, 240
COLORS = int(os.environ.get("COLORS", 46))      # per clip; fewer = smaller
FINE = {'love': 64}                               # a close-up of a face needs more colours
src, cards, out = sys.argv[1:4]
if os.environ.get('CACHE'): os.makedirs(os.environ['CACHE'], exist_ok=True)      # keeps finished clips for the next time

def load(p): return np.frombuffer(open(p, 'rb').read(), np.uint8).reshape(H, W, 3)
def to565(a):
    a = a.astype(np.uint32)
    r, g, b = [(a[..., i] * m + 127) // 255 for i, m in ((0, 31), (1, 63), (2, 31))]
    return (r << 11 | g << 5 | b).astype(np.uint16)
def rgb(p): return np.stack([(p >> 11 & 31) * 255 / 31, (p >> 5 & 63) * 255 / 63, (p & 31) * 255 / 31], -1).astype(np.float32)

def quant(px, k):
    """Weighted k-means on the 5-6-5 colours actually used, so nothing finer than the panel is stored."""
    u, n = np.unique(px, return_counts=True)
    if len(u) <= k: return u
    c, w = rgb(u), np.sqrt(n).astype(np.float32)
    boxes = [np.arange(len(u))]
    while len(boxes) < k:                                   # median cut start
        i = max(range(len(boxes)), key=lambda j: (np.ptp(c[boxes[j]], 0).max() * w[boxes[j]].sum() ** .5) if len(boxes[j]) > 1 else -1)
        b = boxes.pop(i); ax = np.ptp(c[b], 0).argmax(); b = b[c[b, ax].argsort()]
        s = min(max(np.searchsorted(w[b].cumsum(), w[b].sum() / 2), 1), len(b) - 1); boxes += [b[:s], b[s:]]
    m = np.stack([np.average(c[b], 0, w[b]) for b in boxes])
    for _ in range(12):
        lab = ((c[:, None] - m[None]) ** 2).sum(-1).argmin(1)
        for j in range(k):
            s = lab == j
            if s.any(): m[j] = np.average(c[s], 0, w[s])
    return np.unique(to565(np.clip(np.rint(m), 0, 255)))

def squeeze(raw):
    if zopfli: return zopfli.compress(raw, numiterations=5)[2:-4]
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9); return c.compress(raw) + c.flush()

CREAM = (255, 250, 240)                                  # icons are drawn on the menu's cards, not in the room
EVERY = 12                                               # a chained clip can be picked up at every so many pictures

def deflate(co, raw): return co.compress(raw) + co.flush(zlib.Z_SYNC_FLUSH)
def chain(raws):                                         # pictures that remember the ones before them: one run of data, cut up at each picture
    out = []
    for i, d in enumerate(raws):
        if i % EVERY == 0: co = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
        out.append(deflate(co, d))
    return out

def clip(job):
    name, files, bg = job
    if name.startswith('icon-'): bg = to565(np.full((H, W, 3), CREAM, np.uint8))
    fr = [to565(load(f)) for f in files]
    b = rgb(bg)
    masks = [np.abs(rgb(f) - b).max(-1) > 9 for f in fr]     # ignore shading too faint to see
    pal = quant(np.concatenate([f[m] for f, m in zip(fr, masks)]), max(COLORS, FINE.get(name, 0)) if not name.startswith('icon-') or name == 'icon-face' else 24)
    lut = np.zeros(65536, np.uint8); u = np.unique(np.concatenate([f[m] for f, m in zip(fr, masks)]))
    lut[u] = ((rgb(u)[:, None] - rgb(pal)[None]) ** 2).sum(-1).argmin(1) + 1
    boxes, raws = [], []
    for f, m in zip(fr, masks):
        idx = np.where(m, lut[f], 0).astype(np.uint8)
        ys, xs = np.where(m.any(1))[0], np.where(m.any(0))[0]
        if not len(ys): boxes.append((0, 0, 0, 0)); raws.append(b''); continue
        y, x, h, w = ys[0], xs[0], ys[-1] - ys[0] + 1, xs[-1] - xs[0] + 1
        boxes.append((int(x), int(y), int(w), int(h))); raws.append(idx[y:y+h, x:x+w].tobytes())
    alone = {d: squeeze(d) if d else b'' for d in raws}      # either each picture by itself, and equal ones once, or chained: whichever is smaller
    linked = chain(raws) if len(raws) > 10 else None            # signs and badges are picked one by one
    if linked and sum(map(len, linked)) < sum(map(len, alone.values())): return name, pal, [b + (d, int(i % EVERY == 0)) for i, (b, d) in enumerate(zip(boxes, linked))]
    return name, pal, [b + (alone[d], 1) for b, d in zip(boxes, raws)]

def cached(job):                                         # CACHE=folder keeps finished clips, so only changed ones are packed again
    if not os.environ.get('CACHE'): return clip(job)
    h = hashlib.sha1(open(__file__, 'rb').read() + str(COLORS).encode() + job[0].encode() + job[2].tobytes() + b''.join(open(f, 'rb').read() for f in job[1])).hexdigest(); p = os.path.join(os.environ['CACHE'], h)
    if os.path.exists(p): return pickle.load(open(p, 'rb'))
    r = clip(job); pickle.dump(r, open(p, 'wb')); return r

def main():
    counts = json.load(open(f'{src}/clips.json')); bg = to565(load(f'{src}/bg.rgb'))
    jobs = [(n, [f'{src}/{n}_{i:03d}.rgb' for i in range(c)], bg) for n, c in counts.items()]
    if os.path.isdir(cards): jobs += [('card-' + f[:-4], [f'{cards}/{f}'], bg) for f in sorted(os.listdir(cards)) if f.endswith('.rgb')]
    with ProcessPoolExecutor() as ex: res = list(ex.map(cached, jobs))
    blob, frames, clips, pals = bytearray(), [], [], []
    for n, pal, fs in res:
        clips.append((n, len(frames), len(fs), len(pals))); pals += [0] + list(map(int, pal))
        start, put = len(blob), {}                           # a picture that is held is stored once
        for x, y, w, h, d, k in fs:
            if d not in put or not k: put[d] = len(blob); blob += d
            frames.append((put[d], len(d), k, x, y, w, h))
        print(f'{n:14s} {len(fs):3d} frames {len(put):3d} different {(len(blob)-start)//1024:5d} KB{"" if all(f[5] for f in fs) else "  chained"}')
    # signs: a thing and words that the board lays over a shared clip. name = over the clip, with words 1; name-eve = with words 2
    at = {c[0]: i for i, c in enumerate(clips)}; clips = [c + (-1, 0) for c in clips]
    for n, base in json.load(open(f'{src}/signs.json')).items():
        s = at['sign-' + n]
        for k in range(1, clips[s][2]): clips.append((n + ('' if k == 1 else '-eve'),) + clips[at[base]][1:4] + (s, k))
    used = [f for c in clips if c[0].startswith('sign-') for f in [frames[c[1]:c[1] + c[2]]]]
    room = max(f[0][5] * f[0][6] + max(w[5] * w[6] for w in f[1:]) for f in used) if used else 1
    print(f'signs need {room} bytes of memory')
    print(f'total {len(blob)//1024} KB in {len(frames)} frames')
    blob += b'\0' * (-len(blob) % 4)
    os.makedirs(out, exist_ok=True)
    def words(fmt, seq, per=16):
        s = [fmt % v for v in seq]; return ',\n'.join(','.join(s[i:i+per]) for i in range(0, len(s), per))
    with open(f'{out}/assets.h', 'w') as f:
        f.write('#pragma once\n// Made by pictures/pack.py. Do not edit.\n#include "src/tinypeople/Character.h"\nextern "C" const Character CHARACTER;\n')
    with open(f'{out}/assets.c', 'w') as f:
        f.write('// Made by pictures/pack.py. Do not edit.\n#include "src/tinypeople/Character.h"\nstatic const uint16_t BACKGROUND[320 * 240] = {\n' + words('%d', bg.ravel().tolist(), 32))
        f.write('};\nstatic const uint16_t PALETTES[] = {\n' + words('%d', pals, 32) + '};\nstatic const struct TpFrame FRAMES[] = {\n' + ',\n'.join('{%d,%d,%d,%d,%d,%d,%d}' % t for t in frames))
        f.write('};\nstatic const struct TpClip CLIPS[] = {\n' + ',\n'.join('{"%s",%d,%d,%d,%d,%d}' % t for t in clips) + '};\nstatic const uint32_t PIXELS[] = {\n')
        f.write(words('0x%x', struct.unpack(f'<{len(blob)//4}I', blob), 16) + '};\nconst struct Character CHARACTER = { "%s", 15, %d, CLIPS, FRAMES, PALETTES, BACKGROUND, (const uint8_t*)PIXELS };\n' % (os.environ.get('CHARACTER', 'sample'), len(clips)))
if __name__ == '__main__': main()
