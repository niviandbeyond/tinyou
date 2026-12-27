// A song's cover, made small enough for one letter to the board: 40 x 40 places with 16 colours. decode = jpeg-js.
function smallCover(jpg, decode) {
  const { width: W, height: H, data } = decode(jpg, { useTArray: true, formatAsRGBA: true, maxResolutionInMP: 1, maxMemoryUsageInMB: 40 }), N = 40, px = [];
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {                                  // each place is the middle of what lies under it
    const x0 = Math.floor(x * W / N), x1 = Math.max(x0 + 1, Math.ceil((x + 1) * W / N)), y0 = Math.floor(y * H / N), y1 = Math.max(y0 + 1, Math.ceil((y + 1) * H / N)), sum = [0, 0, 0];
    for (let j = y0; j < y1; j++) for (let i = x0; i < x1; i++) for (let k = 0; k < 3; k++) sum[k] += data[(j * W + i) * 4 + k];
    px.push(sum.map(s => s / ((x1 - x0) * (y1 - y0))));
  }
  const inside = px.filter((_, i) => (i % N - 19.5) ** 2 + ((i / N | 0) - 19.5) ** 2 <= 420), wide = b => [0, 1, 2].map(k => { let lo = 255, hi = 0; for (const p of b) { if (p[k] < lo) lo = p[k]; if (p[k] > hi) hi = p[k]; } return hi - lo; }), mid = b => [0, 1, 2].map(k => b.reduce((s, p) => s + p[k], 0) / b.length);
  let boxes = [inside];                                                                    // split where the colours differ most, 15 times
  while (boxes.length < 16) { boxes.sort((a, b) => Math.max(...wide(b)) * Math.sqrt(b.length) - Math.max(...wide(a)) * Math.sqrt(a.length)); const b = boxes.shift(), w = wide(b), k = w.indexOf(Math.max(...w)); b.sort((p, q) => p[k] - q[k]); const h = b.length >> 1; if (!h) { boxes.push(b, b); continue; } boxes.push(b.slice(0, h), b.slice(h)); }
  let colors = boxes.map(mid); const near = p => { let best = 0, d = 1e9; colors.forEach((c, i) => { const e = (c[0] - p[0]) ** 2 * 2 + (c[1] - p[1]) ** 2 * 4 + (c[2] - p[2]) ** 2 * 3; if (e < d) { d = e; best = i; } }); return best; };
  for (let t = 0; t < 6; t++) { const own = colors.map(() => []); for (const p of inside) own[near(p)].push(p); colors = own.map((o, i) => o.length ? mid(o) : colors[i]); }
  const out = Buffer.alloc(32 + N * N / 2); colors.forEach((c, i) => out.writeUInt16BE((c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3, i * 2));
  px.forEach((p, i) => { out[32 + (i >> 1)] |= near(p) << (i & 1 ? 0 : 4); });
  return out;
}
if (typeof module === 'object') module.exports.smallCover = smallCover;
