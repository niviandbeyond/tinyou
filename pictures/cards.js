// node cards.js OUTDIR   draws the information cards shown on the 320x240 screen, and the phone page's picture
const fs = require('fs'), path = require('path'), { chromium } = require('playwright');
const out = process.argv[2], frames = process.argv[3];
const font = (w) => `@font-face{font-family:F;font-weight:${w};src:url(data:font/woff2;base64,${fs.readFileSync(path.join(__dirname, `fredoka-latin-${w}-normal.woff2`)).toString('base64')})}`;
const css = `${font(500)}${font(600)}*{box-sizing:border-box;margin:0}body{width:320px;height:240px;font:500 17px/1.25 F;color:#3b2417;background:#fff3df;overflow:hidden;position:relative}
.side{position:absolute;left:14px;top:32px;width:108px}h1{font:600 24px/1.1 F;color:#c9402c;margin-bottom:8px}.n{width:34px;height:34px;border-radius:50%;background:#e8604c;color:#fff;font:600 22px/34px F;text-align:center;margin-bottom:8px}
.qr{position:absolute;left:132px;top:32px;width:176px;height:176px;background:#fff}.c{text-align:center;padding:0 18px}p+p{margin-top:8px}.sw{display:flex;gap:10px;justify-content:center;margin:12px 0 10px}.sw div{width:84px;height:62px;border-radius:12px;color:#fff;font:600 21px/62px F}`;
const cards = {
  setup: `<div class=c><h1 style="margin-top:12px">Check the colours</h1><p>Each box must match its name.</p><div class=sw><div style="background:#f00">Red</div><div style="background:#0a0">Green</div><div style="background:#00f">Blue</div></div><p><b>Wrong or backwards?</b> Press BOOT until it is right.</p><p><b>All good?</b> Tap the screen.</p></div>`,
  join: `<div class=side><div class=n>1</div><h1>Join</h1><p>Scan with your phone camera.</p></div><div class=qr></div>`,
  open: `<div class=side><div class=n>2</div><h1>Open</h1><p>Scan again to get your buttons.</p></div><div class=qr></div>`,
  added: `<div class=c style="padding-top:78px"><h1 style="font-size:34px">Phone added</h1><p style="font-size:20px">Say hello!</p></div>`,
  aim: `<div class=c style="padding-top:84px"><h1 style="font-size:26px">Tap the target</h1><p style="font-size:18px">Right in the middle, three times.<br>Then the screen knows where you touch.</p></div>`,
  forgotten: `<div class=c style="padding-top:66px"><h1 style="font-size:30px">All phones removed</h1><p style="font-size:19px">Restarting with a new Wi-Fi password.</p></div>`,
};
(async () => {
  fs.mkdirSync(out, { recursive: true });
  const b = await chromium.launch(), p = await b.newPage({ viewport: { width: 320, height: 240 } });
  for (const [k, h] of Object.entries(cards)) { await p.setContent(`<style>${css}</style><body>${h}`); await p.evaluate(() => document.fonts.ready); fs.writeFileSync(`${out}/${k}.png`, await p.screenshot()); }
  await b.close();
})();
