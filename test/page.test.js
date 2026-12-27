// The page on the desk screen's own Wi-Fi, in a real browser with an imitated board.   NODE_PATH=$(npm root -g) node page.test.js [SCREENSHOT.png]
const fs = require('fs'), zlib = require('zlib'), http = require('http'), { chromium } = require('playwright');
const html = zlib.gunzipSync(Buffer.from(fs.readFileSync(__dirname + '/../board/Tinyou/page.h', 'utf8').split('{')[1].split('}')[0].match(/\d+/g).map(Number))).toString();
let odd = 0, bad = 0, checks = 0;
let zone = '';
const got = [], state = { asleep: false, knocking: false, working: false, taps: 0, answers: 0, missed: 0, actions: [['hug', '🤗', 'Hug'], ['kiss', '😘', 'Kiss'], ['love', '😍', 'I love you']], said: [] };
const year = new Date().getFullYear() + 1, saved = [], days = [['lights', '🪔 Lights', `${year}-11-05`, 5], ['fair', '🎡 Fair', `${year}-11-02`, 2], ['gone', '🎨 Gone', '', 9], ['spring', '🥭 Spring', '', 1]];
const ok = (x, what) => { checks++; if (!x) { bad++; console.log('FAILED', what); } };
const board = http.createServer((q, r) => {
  if (q.url === '/') { r.setHeader('content-type', 'text/html; charset=utf-8'); return r.end(html); }
  if (q.url === '/state' && odd > 0) { odd--; r.statusCode = 401; return r.end(); }
  if (q.url === '/state') return r.end(JSON.stringify(state));
  if (q.url === '/do') got.push(q.headers['x-message']);
  if (q.url === '/clock') zone = q.headers['x-zone'];
  if (q.url === '/plan' && q.method === 'POST') { let t = ''; q.on('data', d => t += d); return q.on('end', () => { saved.push(t); r.end('ok'); }); }
  if (q.url === '/festivals') return r.end(JSON.stringify(days));
  r.end(q.url === '/plan' ? `work=0900-1700&days=12345&night=2200-0700&wish=1&f=lights~${year}1105&f=old~20210101&f=gone~0` : '');
});

(async () => {
  await new Promise(f => board.listen(0, '127.0.0.1', f));
  const b = await chromium.launch(), p = await b.newPage({ viewport: { width: 390, height: 900 }, timezoneId: 'America/New_York' }), errors = [];
  p.on('pageerror', e => errors.push(String(e)));
  const until = async (f, what) => { for (let i = 0; i < 90; i++) { if (await f()) return ok(true); await new Promise(f => setTimeout(f, 100)); } ok(false, what); };
  await p.goto(`http://127.0.0.1:${board.address().port}/`);
  await until(() => p.isVisible('#note'), 'the box shows');
  await until(() => zone, 'it tells the time zone'); ok(zone === '<-05>05<-04>04,M3.2.0/2,M11.1.0/2', zone);

  await p.fill('#note input', 'It’s café time 😊 🦄 & more');
  ok(/🦄/u.test(await p.textContent('#note p')), 'it warns');
  await p.press('#note input', 'Enter');
  await until(() => got.length, 'it goes');
  ok(decodeURIComponent(got[0]) === "v=1&do=text&t=It's cafe time 😊 🦄 & more" && /^[!-~]+$/.test(got[0]), got[0]);
  await until(async () => await p.inputValue('#note input') === '', 'and the box is empty');

  const words = 'Back at 7 "ok" [yes] <b>';
  state.said = [[5, 1798309800, 'text', words]];
  await until(async () => (await p.textContent('#cb')).includes(words), 'his words show as they are');
  ok((await p.$$('#ca button')).length === 3, 'three quick answers');
  if (process.argv[2]) await p.screenshot({ path: process.argv[2] });

  await p.click('#g'); await p.click('summary');
  await until(async () => (await p.$$('.fd')).length === 4, 'four festivals');
  ok(/Fair is in \d+ days · 🪔 Lights/.test(await p.textContent('#nf2')) && !/Gone|Spring/.test(await p.textContent('#nf2')), 'the next ones');
  odd = 2; await new Promise(f => setTimeout(f, 3000)); ok(odd === 0 && await p.isVisible('#s'), 'the settings stay open after an odd answer');
  const row = n => p.locator('.fd').nth(n);
  await row(1).locator('input').fill(`${year}-11-09`); await row(3).locator('input').fill(`${year}-03-28`); await row(0).locator('button').click(); await row(2).locator('button').click(); await p.click('#oi');
  if (process.argv[3]) await p.screenshot({ path: process.argv[3], fullPage: true });
  await p.click('#v'); await until(() => saved.length, 'it saves');
  const part = saved[0].split('&');
  ok(part.includes('off=0') && part.filter(x => x[0] === 'f').sort().join() === [`f=fair~${year}1109`, `f=lights~${year}1105`, 'f=lights~0', `f=spring~${year}0328`].sort().join(), saved[0]);
  odd = 99; await until(async () => !await p.isVisible('#s'), 'a removed phone is told'); ok(/not added/.test(await p.textContent('#t')), 'and why');
  ok(!errors.length, errors.join());
  await b.close();
  board.close();
  console.log(`${checks} checks, ${bad} failed`);
  process.exit(bad ? 1 : 0);
})();
