// The whole way on one computer: the board's real code (desk/), the real post office and the real page in Chromium, with AWS itself played by this file.
//   PAGE=/tmp/page DESK=/tmp/desk node test/post.test.js          first: ADDONS=test/addons.json PAGE=/tmp/page python3 build.py /tmp/out.yaml, and sh test/desk/build.sh /tmp/desk
const crypto = require('crypto'), http = require('http'), fs = require('fs'), path = require('path'), Module = require('module'), { spawn, execFileSync } = require('child_process'), readline = require('readline');
const { PAGE, DESK, SHOTS } = process.env;
const WORDS = new Function(fs.readFileSync(path.join(PAGE, 'words.js'), 'utf8') + 'return WORDS')();
let bad = 0, checks = 0;
const ok = (x, what) => { checks++; if (!x) { bad++; console.log('FAILED ' + what); } };
const wait = async (f, what, ms = 9000) => { for (const end = Date.now() + ms; Date.now() < end;) { const v = await f(); if (v) { checks++; return v; } await new Promise(r => setTimeout(r, 40)); } ok(false, 'timed out: ' + what); };

// ---- AWS, as little as is needed ----
const rows = new Map(), key = k => k.pk + '\n' + k.sk, named = n => Object.assign(new Error(n), { name: n }), certs = new Map();
let toDesk = () => { }, attached = [], pushes = [], pushStatus = 201, pushKey = JSON.stringify(crypto.generateKeyPairSync('ec', { namedCurve: 'P-256' }).privateKey.export({ format: 'jwk' }));
const AWS = {
  Get: i => ({ Item: structuredClone(rows.get(key(i.Key))) }), Put: i => { const c = i.ConditionExpression, r = rows.get(key(i.Item)); if (c) { if (c !== 'attribute_not_exists(v) OR v < :v') throw new Error('unknown ' + c); if (r && !(r.v < i.ExpressionAttributeValues[':v'])) throw named('ConditionalCheckFailedException'); } rows.set(key(i.Item), structuredClone(i.Item)); return {}; }, Delete: i => { const c = i.ConditionExpression; if (c && !(c === 'v = :v' && rows.get(key(i.Key))?.v === i.ExpressionAttributeValues[':v'])) throw named('ConditionalCheckFailedException'); rows.delete(key(i.Key)); return {}; },
  Query: i => ({ Items: [...rows.values()].filter(r => r.pk === i.ExpressionAttributeValues[':p']).sort((a, b) => a.sk < b.sk ? -1 : 1).map(r => structuredClone(r)) }),
  Update: i => {
    const v = i.ExpressionAttributeValues || {}, n = i.ExpressionAttributeNames || {}, r = rows.get(key(i.Key)), c = i.ConditionExpression;
    if (c && !(c.startsWith('attribute_not_exists(#a)') ? !(r?.at >= v[':a']) : c.startsWith('attribute_not_exists(used)') ? r && !r.used && r.hash === v[':h'] : c === 'attribute_exists(pk)' ? !!r : c === '#v = :v' ? r?.v === v[':v'] : c === '#v = :v AND (attribute_not_exists(#l) OR #l < :n)' ? r?.v === v[':v'] && !(r.busy >= v[':n']) : (() => { throw new Error('unknown ' + c); })())) throw named('ConditionalCheckFailedException');
    const x = r || { ...i.Key }; let m;
    if ((m = /^SET (\S+) = (\S+)( REMOVE #c)?$/.exec(i.UpdateExpression))) { x[n[m[1]] || m[1]] = v[m[2]]; if (m[3]) delete x.c; } else if (i.UpdateExpression === 'SET #c = :c, #v = :w REMOVE #l') { x.c = v[':c']; x.v = v[':w']; delete x.busy; } else if ((m = /^REMOVE (\S+)$/.exec(i.UpdateExpression))) delete x[n[m[1]]]; else if ((m = /^ADD (\S+) (\S+)$/.exec(i.UpdateExpression))) x[m[1]] = (x[m[1]] || 0) + v[m[2]]; else throw new Error(i.UpdateExpression);
    rows.set(key(i.Key), x); return {};
  },
  Publish: i => { ok(i.topic === 'tinyou/desk/down' && i.payload.length < 1400, 'topic and size'); toDesk(i.payload.toString()); return {}; },
  DescribeEndpoint: () => ({ endpointAddress: 'test-ats.iot.eu-west-1.amazonaws.com' }), GetParameter: () => ({ Parameter: { Value: pushKey } }),
  CreateCertificateFromCsr: i => {
    fs.writeFileSync('/tmp/t.csr', i.certificateSigningRequest); execFileSync('openssl', ['req', '-in', '/tmp/t.csr', '-noout', '-verify'], { stdio: 'pipe' });
    const certificateArn = 'arn:aws:iot:x:1:cert/' + crypto.randomBytes(8).toString('hex'); certs.set(certificateArn, 1); return { certificateArn, certificatePem: '-----BEGIN CERTIFICATE-----\n' + 'A'.repeat(1100) + '\n-----END CERTIFICATE-----\n' };
  },
  ListTargetsForPolicy: () => ({ targets: [...attached] }), AttachPolicy: i => { attached.push(i.target); return {}; }, DetachPolicy: i => { attached = attached.filter(a => a !== i.target); return {}; },
  UpdateCertificate: () => ({}), DeleteCertificate: i => { for (const a of certs.keys()) if (a.endsWith(i.certificateId)) certs.delete(a); return {}; },
};
const client = { send: async c => AWS[c.what](c.input) }, sdk = new Proxy({}, { get: (_, n) => n === 'DynamoDBDocumentClient' ? { from: () => client } : n.endsWith('Command') ? class { constructor(i) { this.what = n.slice(0, -7); this.input = i; } } : class { constructor() { return client; } } });
const load = Module._load; Module._load = (n, ...a) => n.startsWith('@aws-sdk/') ? sdk : load(n, ...a);
Object.assign(process.env, { TABLE: 't', POLICY: 'p', PUSH_KEY: 'k', PAGE: 'https://main.example.amplifyapp.com' });
const post = require(path.resolve(PAGE, '_post.js')), realFetch = fetch;
const board = async m => { process.env.SIDE = 'board'; const r = post.handler(m); process.env.SIDE = 'phones'; return r; };      // which side is read before the first wait
global.fetch = async (u, o) => { if (String(u).startsWith('http://127')) return realFetch(u, o); if (String(u).startsWith('https://i.scdn.co/')) { S.covers++; const b = S.cover || fs.readFileSync(path.join(__dirname, 'cover.jpg')); return { status: 200, arrayBuffer: async () => b.buffer.slice(b.byteOffset, b.byteOffset + b.length) }; } if (/^https:\/\/(api|accounts)\.spotify\.com\//.test(u)) return spotify(String(u), o); pushes.push({ u, o }); return { status: pushStatus }; };

// ---- Spotify, as little as is needed: each sign-in can be renewed once, as with the real one ----
const S = { good: 'refresh0', access: 'access0', n: 0, covers: 0, asked: 0, renewed: 0, plays: null, status: 0 };
async function spotify(u, o) {
  await new Promise(r => setTimeout(r, 5));                 // no two answers in one millisecond
  const json = (status, x) => ({ status, ok: status < 300, json: async () => x });
  if (u === 'https://accounts.spotify.com/api/token') { const q = new URLSearchParams(o.body); if (q.get('client_id') !== S.app || q.get('grant_type') !== 'refresh_token' || q.get('refresh_token') !== S.good) return json(400, { error: 'invalid_grant' }); S.renewed++; S.n++; S.good = 'refresh' + S.n; S.access = 'access' + S.n; return json(200, { access_token: S.access, refresh_token: S.good, expires_in: 3600 }); }
  S.asked++; if (S.status) return json(S.status, {}); if (o.headers.authorization !== 'Bearer ' + S.access) return json(401, {}); return S.plays ? json(200, S.plays) : json(204);
}

// ---- one browser, one board ----
const TYPES = { html: 'text/html', js: 'text/javascript', css: 'text/css', png: 'image/png', webmanifest: 'application/manifest+json' };
const csp = /value: "(default-src[^\n]*)"\n/.exec(fs.readFileSync(path.join(__dirname, '../stack.yaml'), 'utf8'))[1];
let pageUrl, apiUrl;
const api = http.createServer((q, r) => {
  let b = ''; q.on('data', d => b += d).on('end', async () => {
    const h = { 'access-control-allow-origin': pageUrl, 'access-control-allow-headers': 'content-type,x-id,x-token', 'access-control-allow-methods': 'POST' };
    if (q.method === 'OPTIONS') { r.writeHead(204, h); return r.end(); }
    const a = await post.handler({ requestContext: { http: { method: q.method } }, rawPath: q.url, headers: q.headers, body: b }); r.writeHead(a.statusCode, { ...h, ...a.headers }); r.end(a.body);
  });
});
const site = http.createServer((q, r) => {
  const n = q.url.slice(1).split('?')[0] || 'index.html', pub = JSON.parse(pushKey);
  if (n === 'config.js') { r.writeHead(200, { 'content-type': 'text/javascript' }); return r.end('self.TINYOU=' + JSON.stringify({ api: apiUrl, push: Buffer.concat([Buffer.from([4]), Buffer.from(pub.x, 'base64url'), Buffer.from(pub.y, 'base64url')]).toString('base64url') })); }
  if (!fs.existsSync(path.join(PAGE, n))) { r.writeHead(404); return r.end(); }
  r.writeHead(200, { 'content-type': TYPES[n.split('.').pop()], 'content-security-policy': csp.replace('${Api} @MUSIC@', apiUrl + ' https://accounts.spotify.com') }); r.end(fs.readFileSync(path.join(PAGE, n)));
});
const open = s => new Promise(ok => s.listen(0, '127.0.0.1', () => ok('http://127.0.0.1:' + s.address().port)));

class Desk {
  constructor() {
    this.p = spawn(DESK); this.p.stderr.on('data', d => process.stderr.write(d)); this.asks = []; this.mqtt = ''; this.lines = [];
    readline.createInterface({ input: this.p.stdout }).on('line', async l => {
      this.lines.push(l);
      if (l.startsWith('UP ')) { const [, id] = l.split(' '), m = JSON.parse(l.slice(4 + id.length)); if (!this.deaf) { await board(m); this.in('got ' + id); } }
      else if (l.startsWith('JOIN ')) { const [, u] = l.split(' '); this.url = u; const r = await post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: new URL(u).pathname, headers: {}, body: l.slice(6 + u.length) }); this.in('answer ' + r.statusCode + ' ' + r.body); }
      else if (l.startsWith('MQTT ')) this.mqtt = l; else if (l === 'SUBSCRIBED') this.on = true; else this.asks.shift()?.(l);
    });
    this.p.on('exit', c => { if (!this.done) ok(false, 'the board stopped: ' + c); });
  }
  in(s) { this.p.stdin.write(s + '\n'); }
  ask(s) { return new Promise(r => { this.asks.push(r); this.in(s); }); }
  async take() { const l = await this.ask('take'); return l === 'NONE' ? null : l.split(' '); }
  async state() { const [, s, n, p] = (await this.ask('state')).split(' '); return { s: +s, n: +n, paired: p === '1' }; }
}

(async () => {
  // Notifications: the example in RFC 8291, appendix A
  const me = crypto.createECDH('prime256v1'); me.setPrivateKey(Buffer.from('yfWPiYE-n46HLnH0KqZOF1fJJU3MYrct3AELtAQ-oRw', 'base64url'));
  ok(post.sealPush({ p256dh: 'BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4', auth: 'BTBZMqHH6r4Tts7J_aSIgg' }, 'When I grow up, I want to be a watermelon', me, Buffer.from('DGv6ra1nlYgDCS1FRnbzlw', 'base64url')).toString('base64url')
    === 'DGv6ra1nlYgDCS1FRnbzlwAAEABBBP4z9KsN6nGRTbVYI_c7VJSPQTBtkgcy27mlmlMoZIIgDll6e3vCYLocInmYWAmS6TlzAC8wEqKK6PBru3jl7A_yl95bQpu6cVPTpK4Mqgkf1CXztLVBSt2Ks3oZwbuwXPXLWyouBWLVWGNWQexSgSxsj_Qulcy4a-fN', 'RFC 8291 example');

  [pageUrl, apiUrl] = [await open(site), await open(api) + '/'];
  const { chromium } = require('playwright'), dir = fs.mkdtempSync('/tmp/tinyou-test-');
  const start = args => chromium.launchPersistentContext(path.join(dir, 'p' + Math.random()), { channel: 'chromium', args, viewport: { width: 393, height: 780 }, permissions: ['notifications', 'camera'] });
  const desk = new Desk(), deliver = m => desk.in('down ' + m); toDesk = deliver;

  // The board joins: a wrong code, the right one while AWS has trouble, and the right one again
  const secret = 'abcdefghjkmnpqrstuvw', line = 'a1b2c3d4e5f6g7h8i9j0k1l2m3n4o5p6.eu-west-1.';
  rows.set('meta\ncode', { pk: 'meta', sk: 'code', hash: crypto.createHash('sha256').update(secret).digest('base64url')});
  for (const s of ['', 'x', line, line + 'short', line + 'ABCDEFGHJKMNPQRSTUVW', 'evil.com/x.eu-west-1.' + secret]) ok(await desk.ask('join ' + s) === 'no', 'not a code: ' + s);
  ok(await desk.ask('join ' + line + 'zbcdefghjkmnpqrstuvw') === 'ok', 'takes it'); await wait(async () => (await desk.state()).s === 5, 'wrong code is told'); { const n = rows.size, was = JSON.stringify([...rows]); for (let i = 0; i < 40; i++) await post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/join', headers: {}, body: JSON.stringify({ code: 'x'.repeat(20), csr: 'x' }) }); ok(rows.size === n && JSON.stringify([...rows]) === was, 'wrong tries write nothing'); await post.handler({ t: 'hi', at: 1, phones: { abcdefgh: 'x'.repeat(43) } }); ok(rows.size === n, 'nobody can speak for the board on the public side'); } ok(!certs.size, 'a wrong try makes nothing');
  { const was = AWS.AttachPolicy; AWS.AttachPolicy = () => { throw named('ThrottlingException'); }; await desk.ask('join ' + line + secret); await wait(async () => (await desk.state()).s === 6, 'AWS had trouble'); AWS.AttachPolicy = was; ok(!certs.size && !attached.length && !rows.get('meta\ncode').used, 'then nothing is left over, and the code still works'); }
  await desk.ask('join ' + line + secret); await wait(async () => (await desk.state()).s === 4, 'the board is connected');
  ok(desk.url === 'https://a1b2c3d4e5f6g7h8i9j0k1l2m3n4o5p6.lambda-url.eu-west-1.on.aws/join', 'address ' + desk.url); ok(/^MQTT mqtts:\/\/test-ats\.iot\.eu-west-1\.amazonaws\.com:8883 11\d\d 2\d\d$/.test(desk.mqtt), desk.mqtt); ok(attached.length === 1 && certs.size === 1, 'one certificate');
  ok((await post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/join', headers: {}, body: JSON.stringify({ code: secret, csr: 'x' }) })).statusCode === 403, 'a code works once');

  // The code on the screen goes in through the camera
  const code = (await desk.ask('pair')).slice(5); ok(/^tinyou:[a-z2-9]{8}\.[\w-]{43}$/.test(code), 'code');
  const qr = (await import('qr')).default, dots = qr(code, 'raw', { border: 2 }), N = dots.length, W = 640, H = 480, D = Math.floor(300 / N), Y = Buffer.alloc(W * H, 200);
  for (let y = 0; y < N * D; y++) for (let x = 0; x < N * D; x++) Y[(y + 90) * W + x + 170] = dots[Math.floor(y / D)][Math.floor(x / D)] ? 25 : 235;
  const frame = Buffer.concat([Buffer.from('FRAME\n'), Y, Buffer.alloc(W * H / 2, 128)]); fs.writeFileSync(dir + '/c.y4m', Buffer.concat([Buffer.from(`YUV4MPEG2 W${W} H${H} F10:1 Ip A1:1 C420jpeg\n`), frame, frame]));
  const b = await start(['--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--use-file-for-fake-video-capture=' + dir + '/c.y4m']), page = b.pages()[0], errors = [];
  page.on('console', m => { if (process.env.LOUD) console.log(m.text()); if (m.type() === 'error' && !/401|429|Failed to load/.test(m.text())) errors.push(m.text()); }); page.on('pageerror', e => errors.push(String(e)));
  const shot = n => SHOTS && page.screenshot({ path: path.join(SHOTS, n + '.png') }), says = () => page.textContent('#s'), log = () => page.$$eval('#log p', p => p.map(x => x.textContent));
  await page.goto(pageUrl); await page.waitForSelector('#pair', { state: 'visible' }); ok(await page.isVisible('#pair') && !await page.isVisible('#talk'), 'first the code'); await shot('1-pair');
  await page.click('#scan'); await wait(async () => (await desk.state()).paired, 'the phone is added', 20000); ok((await desk.state()).n === 1, 'one phone');
  await wait(async () => await page.textContent('#t') === 'Little Alex', 'the names came, locked'); ok(!(await page.isVisible('#pair')) && await page.isVisible('#who') && !await page.isVisible('#talk'), 'it asks who holds the phone'); ok((await page.textContent('#wher')).startsWith('Alex') && (await page.textContent('#whim')).startsWith('Sam'), 'with both names'); await shot('1b-who'); await page.click('#wher'); await wait(async () => await page.isVisible('#talk') && await page.isVisible('#tabs'), 'now they can talk'); ok(await desk.take() === null, 'hello is not a message');

  // There and back
  const press = t => page.click(`#b button:has-text("${t}")`);
  await press('Hug'); const hug = await wait(() => desk.take(), 'a hug arrives'); ok(hug[1] === 'hug' && Math.abs(hug[2] - Date.now() / 1000) < 5, 'hug ' + hug);
  await wait(async () => /everything has arrived/i.test(await page.evaluate(() => { note = 0; return look().then(() => document.getElementById('s').textContent); })), 'it says so');
  await desk.ask('say heart'); await wait(async () => (await log()).some(x => /Thinking of you/.test(x)), 'the reply shows'); await shot('2-talk');

  // Typed messages, both ways
  const type = async t => { await page.fill('#note input', t); return { hint: await page.textContent('#note p'), can: await page.isEnabled('#note button') }; };
  ok(!(await type('   ')).can, 'nothing to send'); const plain = await type('Can’t wait… café “at 6”? 100% & a+b=c 😊❤️'); ok(plain.can && plain.hint === '', 'all of it has a place on the screen: ' + plain.hint); await shot('2b-note');
  await page.press('#note input', 'Enter'); await wait(async () => (await page.inputValue('#note input')) === '', 'sent and cleared'); const gotText = await wait(async () => { const g = await desk.ask('take'); return g !== 'NONE' && g; }, 'the words arrive'); ok(/^GOT text \d+ Can't wait\.\.\. cafe "at 6"\? 100% & a\+b=c 😊❤$/u.test(gotText), 'word for word: ' + gotText);
  ok((await log()).some(x => x.replace(/\uFE0F/g, '') === 'Can\'t wait... cafe "at 6"? 100% & a+b=c 😊❤'), 'and stand in her list');
  const odd = await type('A 🦄 and Ελλάδα'); ok(odd.can && /🦄/u.test(odd.hint) && /empty box/.test(odd.hint), 'it warns: ' + odd.hint); await shot('2c-warning');
  ok(!(await type('x'.repeat(161))).can && /Too long/.test(await page.textContent('#note p')), '161 letters are too many'); const longest = '😊'.repeat(40); ok((await type(longest)).can, '40 emoji are the most'); await page.press('#note input', 'Enter');
  const big = await wait(async () => { const g = await desk.ask('take'); return g !== 'NONE' && g; }, 'the longest arrives'); ok(big.endsWith(' ' + longest), 'whole');
  await desk.ask('say text Back at 7 & hungry <b>100%</b> [ok] "yes"'); await wait(async () => (await log()).includes('Back at 7 & hungry <b>100%</b> [ok] "yes"'), 'his words show as they are'); ok(await page.$$eval('#ans button', b => b.length === 3), 'with three quick answers');
  await desk.ask('say text ' + '&'.repeat(100)); await wait(async () => (await log()).includes('&'.repeat(100)), '100 signs that need coding');
  ok((await page.$$('#ans button')).length > 0, 'and offers answers'); await page.evaluate(() => look()); ok(![...rows.keys()].some(k => k.startsWith('down#')), 'read replies leave the mailbox'); ok(![...rows.keys()].some(k => k.startsWith('up')), 'and so do messages');
  ok(!JSON.stringify([...rows]).match(/hug|heart|Sam|Alex/) && !JSON.stringify([...rows]).includes(code.slice(16)), 'the post office knows no words, names or keys');

  // Shared reminders, both ways
  const turns = async (f, what) => { let l; await wait(async () => { l = await desk.ask('days'); return f(l); }, what); return l; }, plans = () => page.$$eval('#list > div', d => d.map(x => (x.className === 'did' ? '✓ ' : '') + x.querySelector('.say').innerText.replace(/\n+/g, ' | '))), sync = () => page.evaluate(() => syncDays());
  await page.click('#t2'); ok(await page.isVisible('#days') && !await page.isVisible('#talk'), 'the plans page'); ok(await page.evaluate(() => !!me.cal && !me.cal.extractable), 'the calendar key came and cannot be read out');
  await desk.ask('add 1 600 0 💊 Medicine'); await turns(l => /1\/600\/0\/💊 Medicine\/0/u.test(l), 'the board’s reminder is stored'); await sync(); await wait(async () => (await plans()).some(x => /Medicine \| Tomorrow, 10:00/.test(x)), 'and shows on the phone: ' + await plans());
  await page.click('#new'); await shot('4b-form'); await page.click('#ec'); ok(await page.isVisible('#days'), 'back without a change');
  const plan = async (t, days, time, r = 0) => { await page.click('#new'); await page.fill('#ex', t); await page.fill('#ed', new Date(Date.now() + days * 864e5).toISOString().slice(0, 10)); await page.fill('#em', time); await page.selectOption('#er', String(r)); await page.click('#edit .go'); };
  await plan('😊'.repeat(15), 1, '09:00'); ok(/Too long/.test(await page.textContent('#ee')), '60 bytes are too many'); await page.fill('#ex', 'x'); await page.fill('#ed', '2020-01-01'); await page.click('#edit .go'); ok(/over/.test(await page.textContent('#ee')), 'not in the past'); await page.click('#ec');
  await plan('Buy “flowers” & café 100%', 2, '18:30'); await turns(l => l.includes('2/1110/0/Buy "flowers" & cafe 100%/0'), 'the phone’s reminder is on the board'); await plan('Gym', 0, '00:00', 1); await turns(l => l.includes('0/0/1/Gym/0'), 'a weekly one');
  ok((await plans()).filter(x => /Gym/.test(x)).length === 3, 'and it repeats in the list'); await shot('4-plans');
  await page.click('#list .say:has-text("flowers")'); await page.fill('#em', '19:00'); await shot('4c-change'); await page.click('#edit .go'); await turns(l => l.includes('2/1140/0/Buy "flowers"') && !l.includes('1110'), 'a change moves it');
  // finished on the phone: the board hears who; finished on the board: the phone hears
  await page.click('#list div:has-text("Medicine") .tick'); let l1 = await turns(l => l.includes('FINISHED'), 'the board is told'); ok(/FINISHED Alex~[a-z2-9]{8}: 💊 Medicine/u.test(l1) && !/1\/600/.test(l1), 'by whom, and it is gone: ' + l1); ok((await plans()).some(x => /^✓ .*Medicine.*finished by Alex/.test(x)), 'ticked on the phone');
  await new Promise(r => setTimeout(r, 300)); await page.evaluate(() => look()); ok(!(await log()).some(x => /Medicine/.test(x)), 'who did it is not told about it');
  await desk.ask('finish 1'); await desk.ask('days'); await wait(async () => { await page.evaluate(() => look()); return (await log()).some(x => /Gym/.test(x)); }, 'the phone is told'); await turns(l => /0\/0\/1\/done\/Gym\/0/.test(l), 'settled'); await sync(); await wait(async () => (await plans()).filter(x => /^✓ .*Gym/.test(x)).length === 1, 'only today is finished');
  await page.click('#list .say:has-text("flowers")'); await page.click('#ek'); await page.click('#ek'); await turns(l => !l.includes('flowers'), 'removed on both'); ok(!(await plans()).some(x => /flowers/.test(x)), 'gone here');
  // changed on both sides while the phone is offline: the later one wins everywhere
  await desk.ask('add 3 500 0 Dentist'); await turns(l => /Dentist\/0/.test(l), 'one more'); await sync(); await wait(async () => (await plans()).some(x => /Dentist/.test(x)), 'known'); await b.setOffline(true); await plan('Offline', 4, '08:00'); await wait(async () => /Not sent yet/.test(await page.textContent('#ds')), 'it says so'); ok((await plans()).some(x => /Offline/.test(x)), 'kept here'); await page.click('#list .say:has-text("Dentist")'); await page.fill('#em', '11:00'); await page.click('#edit .go'); await b.setOffline(false); await sync(); await turns(l => /4\/480\/0\/Offline\/0/.test(l) && /3\/660\/0\/Dentist\/0/.test(l), 'sent later');
  // the board was away and has missed some
  toDesk = () => { }; await plan('While away', 5, '07:00'); await wait(() => [...rows.values()].filter(r => r.pk === 'cal').length >= 6, 'stored'); await new Promise(r => setTimeout(r, 200)); ok(!(await desk.ask('days')).includes('While away'), 'not there yet'); toDesk = deliver; await desk.ask('askall'); await turns(l => l.includes('While away'), 'it catches up');
  // a tick by mistake can be taken back, and a full list still lets things go
  await page.click('#list div:has-text("While away") .tick'); await turns(l => !l.includes('While away'), 'finished'); await page.click('#list .did:has-text("While away") .tick'); await turns(l => l.includes('5/420/0/While away/0'), 'and not finished after all');
  for (let i = 0; i < 90; i++) rows.set('cal\nfull' + String.fromCharCode(97 + i / 26, 97 + i % 26) + 'zz', { pk: 'cal', sk: 'full' + String.fromCharCode(97 + i / 26, 97 + i % 26) + 'zz', v: 1, s: 1, c: 'A'.repeat(40) });
  await plan('One too many', 6, '08:00'); await wait(async () => /full/.test(await page.textContent('#ds')), 'it says that the list is full'); await page.click('#list .say:has-text("While away")'); await page.click('#ek'); ok(/again/.test(await page.textContent('#ek')), 'it asks once more'); await page.click('#ek'); await turns(l => !l.includes('While away'), 'something can still be removed'); for (const k of [...rows.keys()]) if (k.startsWith('cal\nfull')) rows.delete(k); await sync(); await turns(l => l.includes('One too many'), 'then the new one goes');
  // many changes while the board was away, and live ones in the middle of catching up
  toDesk = () => { }; for (let i = 0; i < 7; i++) await plan('Missed ' + i, 7, '0' + i + ':10'); await wait(() => page.evaluate(() => !days.some(e => e.wait)), 'all stored'); toDesk = deliver; await desk.ask('askall'); await new Promise(r => setTimeout(r, 1300)); await desk.ask('days'); await plan('In between', 8, '05:00'); await desk.ask('add 9 60 0 Mine'); await turns(l => [0, 1, 2, 3, 4, 5, 6].every(i => l.includes('Missed ' + i)) && l.includes('In between') && /Mine\/0/.test(l), 'nothing is skipped');
  const cals = [...rows.values()].filter(r => r.pk === 'cal'); ok(!/Medicine|Dentist|Offline|Gym|Alex|Sam/.test(JSON.stringify(cals)), 'AWS cannot read any of it');
  await page.evaluate(() => { month = 1; drawDays(); }); ok(await page.$$eval('#grid button', x => x.length >= 28 && x.length <= 42 && x.length % 7 === 0), 'whole weeks'); await page.evaluate(() => { month = 0; drawDays(); });
  await page.click('#t1'); ok(await page.isVisible('#talk'), 'back to the messages');

  // Her music
  { const auth = []; let answer = q => '?code=c1&state=' + q.get('state'), verifier; S.app = await page.evaluate(() => SPOTIFY); ok(/^[0-9a-f]{32}$/.test(S.app), 'the name of the app');
    await b.route('https://accounts.spotify.com/**', async r => {
      const u = new URL(r.request().url()), h = { 'access-control-allow-origin': '*' };
      if (u.pathname === '/authorize') { auth.push(u.searchParams); return r.fulfill({ status: 200, contentType: 'text/html', body: '<script>location.href=' + JSON.stringify(u.searchParams.get('redirect_uri') + answer(u.searchParams)) + '</script>' }); }
      const q = new URLSearchParams(r.request().postData()); verifier = q.get('code_verifier'); if (q.get('code') !== 'c1' || crypto.createHash('sha256').update(verifier).digest('base64url') !== auth.at(-1).get('code_challenge')) return r.fulfill({ status: 400, headers: h, body: '{}' });
      return r.fulfill({ status: 200, headers: h, contentType: 'application/json', body: JSON.stringify({ access_token: S.access, refresh_token: S.good, expires_in: 3600 }) });
    });
    const heard = async (f, what) => { let l; await wait(async () => { const x = await desk.ask('song'); if (x !== 'SAME') l = x; return l !== undefined && f(l); }, what + ': ' + l); return l; }, open = async () => { if (!await page.isVisible('#set')) await page.click('#more'); }, row = () => rows.get('meta\nsong'), again = async () => { await desk.ask('wifi 0'); await desk.ask('wifi 1'); };
    await open(); ok(await page.isVisible('#song') && /Share/.test(await page.textContent('#mg')) && /Sam/.test(await page.textContent('#ms')) && !await page.isVisible('#tune'), 'it is off, and says what it does'); await shot('5-song-off');
    answer = q => '?error=access_denied&state=' + q.get('state'); await page.click('#mg'); await page.waitForURL(pageUrl + '/'); await wait(async () => /did not allow/.test(await page.textContent('#ms')), 'she said no'); ok(!row(), 'then nothing is kept');
    answer = () => '?code=c1&state=evil'; await page.click('#mg'); await wait(async () => page.url() === pageUrl + '/' && await page.isVisible('#more'), 'back'); await new Promise(r => setTimeout(r, 200)); ok(!row(), 'an answer to somebody else’s question counts for nothing');
    S.plays = { is_playing: true, progress_ms: 10000, item: { type: 'track', id: '4cOdK2wGLETKBW3PvgPWqT', name: 'Déjà Vu “Live” (Ελλάδα) & more', duration_ms: 200000, artists: [{ name: 'Beyoncé' }, { name: 'B|C' }], album: { images: [{ url: 'https://i.scdn.co/image/' + 'ab'.repeat(20), width: 640 }, { url: 'https://i.scdn.co/image/' + 'cd'.repeat(20), width: 64 }, { url: 'https://evil.com/x', width: 50 }] } } };
    answer = q => '?code=c1&state=' + q.get('state'); await open(); await page.click('#mg'); await wait(async () => await page.isVisible('#tune'), 'she sees that it is on'); ok(page.url() === pageUrl + '/' && /^On\. Sam sees/.test(await page.textContent('#ms')) && /Stop/.test(await page.textContent('#mg')), 'with a way to stop'); await shot('5b-song-on');
    ok(auth.at(-1).get('scope') === 'user-read-currently-playing' && auth.at(-1).get('redirect_uri') === pageUrl + '/' && auth.at(-1).get('code_challenge_method') === 'S256', 'only the song that plays now');
    const first = await heard(l => l.startsWith('SONG D'), 'the song is on the desk screen'); ok(first === 'SONG Deja Vu "Live" & more|Beyonce, B|C|track/4cOdK2wGLETKBW3PvgPWqT cover', first); { const c = Buffer.from((await desk.ask('cover')).slice(6), 'hex'); ok(c.length === 832 && new Set([...c.subarray(32)].flatMap(x => [x >> 4, x & 15])).size > 9, 'its cover came whole'); if (SHOTS) fs.writeFileSync(path.join(SHOTS, 'cover.bin'), c); }
    ok(!/access0|refresh0|Deja|Beyonce/.test(JSON.stringify([...rows])) && row().c.length > 60, 'AWS holds only the locked sign-in'); ok(!(await log()).some(x => /music/.test(x)), 'it is no message'); ok(await desk.take() === null, 'on the desk neither');
    // the access runs out: it is renewed once, also when two questions come together
    const k = JSON.parse(desk.lines.filter(l => /"song\?"/.test(l)).at(-1).replace(/^UP \d+ /, '')); S.access = 'gone'; const was = row().v; await Promise.all([board(k), board(k), board(k)]); ok(S.renewed === 1 && row().v > was && S.good === 'refresh1' && !row().busy, 'renewed once, not ' + S.renewed);
    { const a = JSON.parse(desk.lines.filter(l => /"song\?"/.test(l)).at(-1).replace(/^UP \d+ /, '')); S.covers = 0; await board({ ...k, a: 'cd'.repeat(6) }); ok(S.covers === 0, 'it comes only once'); S.cover = Buffer.from('not a picture'); await board({ ...k, a: '' }); S.cover = null; ok(!/cover/.test(await heard(l => /Deja/.test(l), 'a cover that cannot be read')), 'then the song comes without one'); void a; }
    S.plays.item = { type: 'episode', id: 'x'.repeat(22), name: 'Ελλάδα', duration_ms: 5000, show: { name: 'A show' } }; await board(k); ok(await heard(l => /show/.test(l), 'a podcast') === 'SONG A podcast|A show|episode/' + 'x'.repeat(22), 'a name that the screen has no letters for');
    S.plays.item = { type: 'track', id: '4cOdK2wGLETKBW3PvgPWqT', name: '&'.repeat(40) + 'x' + '&'.repeat(200), duration_ms: 9e9, artists: Array(30).fill({ name: 'a&b' }) }; await board(k); const long = await heard(l => /&&&/.test(l), 'the longest names'); ok(long.length < 200 && /\.\.\./.test(long), long);
    S.plays.is_playing = false; await board(k); await heard(l => l === 'SONG ||', 'paused'); S.plays = null; await board(k); await new Promise(r => setTimeout(r, 100)); ok(await desk.ask('song') === 'SONG ||', 'nothing plays'); const n0 = desk.lines.length; for (const s of [429, 500]) { S.status = s; await board(k); } S.status = 0; await new Promise(r => setTimeout(r, 100)); ok(await desk.ask('song') === 'SAME' && row(), 'trouble at Spotify changes nothing');
    { const a = S.asked; await board({ ...k, k: 'A'.repeat(43) }); ok(S.asked === a && row(), 'a wrong key opens nothing'); await board({ ...k, id: 'aaaaaaaa' }); ok(S.asked === a && row(), 'nor does another phone'); }
    // she stops it here
    S.plays = { is_playing: true, progress_ms: 0, item: { type: 'track', id: '1'.repeat(22), name: 'One', duration_ms: 9000, artists: [{ name: 'Two' }] } }; await board(k); await heard(l => /One/.test(l), 'plays again'); await open(); await page.click('#mg'); await wait(async () => !await page.isVisible('#tune'), 'she sees that it is off'); await heard(l => l === 'SONG ||', 'and the desk forgets it'); ok(!row(), 'and so does AWS'); { const a = S.asked; await board(k); ok(S.asked === a, 'nobody asks Spotify any more'); }
    // she ends it at Spotify
    await page.click('#mg'); await wait(async () => await page.isVisible('#tune') && row(), 'on once more'); await heard(l => /One/.test(l), 'and heard'); const k2 = JSON.parse(desk.lines.filter(l => /"song\?"/.test(l)).at(-1).replace(/^UP \d+ /, '')); ok(k2.k !== k.k, 'with a new key'); await board(k); ok(row(), 'the old key does no harm'); S.access = S.good = 'none'; await board(k2); ok(!row(), 'ended there, ended here'); await heard(l => l === 'SONG ||', 'and on the desk'); await page.evaluate(() => look()); ok(/It stopped/.test(await page.textContent('#ms')), 'her phone says so');
    // the sign-in came back to Safari
    S.good = 'refresh8'; S.access = 'access8'; await page.evaluate(() => { mySong = { v: 'v'.repeat(64), state: 'st', at: Date.now() }; return putSong(mySong); }); const other = await chromium.launch({ channel: 'chromium' }), p2 = await other.newPage(); await p2.goto(pageUrl + '/?code=c1&state=st'); await p2.waitForSelector('#away', { state: 'visible' }); ok(p2.url() === pageUrl + '/' && !await p2.isVisible('#pair') && await p2.evaluate(() => lost.endsWith('code=c1&state=st')), 'it offers to copy it'); await p2.setViewportSize({ width: 393, height: 780 }); if (SHOTS) await p2.screenshot({ path: path.join(SHOTS, '5c-safari.png') }); await other.close();
    auth.push(new URLSearchParams({ code_challenge: crypto.createHash('sha256').update('v'.repeat(64)).digest('base64url') })); await page.evaluate(() => drawSong()); ok(await page.isVisible('#mp'), 'and here it can be pasted'); ok(await page.evaluate(u => songFrom(u), pageUrl + '/?code=c1&state=st') && row(), 'that works too'); await page.evaluate(() => drawSong());
    { const w = { requestContext: { http: { method: 'POST' } }, rawPath: '/song', headers: { 'x-id': k.id, 'x-token': await page.evaluate(() => me.token) } }, ask = x => post.handler({ ...w, body: JSON.stringify(x) }).then(r => r.statusCode); for (const x of [{}, { v: 1 }, { v: 1, c: 'x' }, { v: -1, c: 'A'.repeat(50) }, { v: Date.now() + 2 * 864e5, c: 'A'.repeat(50) }, { v: 1, c: 'A'.repeat(3001) }]) ok(await ask(x) === 400, 'odd'); ok(row(), 'and it is still on'); }
    await page.evaluate(() => songStop()); await page.click('#back'); await b.unroute('https://accounts.spotify.com/**'); ok(!errors.length, 'no errors: ' + errors.join());
    // not on the list; and a screen that never got the key
    await b.route('https://accounts.spotify.com/**', r => r.abort()); const put = () => post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/song', headers: { 'x-id': k.id, 'x-token': pass2 }, body: JSON.stringify({ v: Date.now(), c: 'A'.repeat(60) }) }), pass2 = await page.evaluate(() => me.token);
    await put(); await page.evaluate(async () => { mySong = { on: Date.now() - 3e5 }; await look(); }); ok(/has not asked/.test(await page.textContent('#ms')) && await page.evaluate(() => sharing), 'it says that the screen has not asked'); await page.evaluate(() => { me.who = ''; drawSong(); }); ok(await page.evaluate(() => !$('song').hidden), 'it can be stopped by whoever holds the phone'); await page.evaluate(() => { me.who = 'her'; drawSong(); });
    const K = crypto.randomBytes(32), iv = crypto.randomBytes(12), v = Date.now(), c = crypto.createCipheriv('aes-256-gcm', K, iv); c.setAAD(Buffer.from(`tinyou|cal|${k.id}|${v}`)); const all = Buffer.concat([iv, c.update('i=x&r=y&a=' + S.access + '&x=' + (v + 9e5)), c.final(), c.getAuthTag()]); rows.set('meta\nsong', { pk: 'meta', sk: 'song', id: k.id, v, c: all.toString('base64url') });
    const q = { t: 'song?', id: k.id, k: K.toString('base64url') }; S.status = 204; await board(q); ok(row().asked, 'asked'); await page.evaluate(() => look()); ok(!/has not asked/.test(await page.textContent('#ms')), 'and her phone knows'); S.status = 403; await board(q); S.status = 0; ok(row().no && !row().c, 'refused: the sign-in is gone'); await page.evaluate(() => look()); ok(/refused/.test(await page.textContent('#ms')) && !await page.evaluate(() => sharing), 'and she reads why'); await page.evaluate(() => { mySong = {}; return call('song', { off: 1 }); }); ok(!row(), 'cleared'); await page.evaluate(() => look()); await b.unroute('https://accounts.spotify.com/**'); }

  // The board is away; more waits than it can hold at once
  await desk.ask('wifi 0'); toDesk = () => { };
  for (let i = 0; i < 30; i++) await page.evaluate(i => send(['hug', 'kiss', 'wave'][i % 3], 'x'), i);
  await wait(async () => /back online/i.test(await page.evaluate(() => { note = 0; return look().then(() => document.getElementById('s').textContent); })), 'it says they are kept');
  await desk.ask('say bighug'); toDesk = deliver; await desk.ask('wifi 1');
  const got = []; await wait(async () => { const m = await desk.take(); if (m) got.push(m[1]); return got.length === 30; }, 'all thirty arrive', 30000); ok(got.every((x, i) => x === ['hug', 'kiss', 'wave'][i % 3]), 'in order ' + got.join()); await new Promise(r => setTimeout(r, 800)); ok(await desk.take() === null, 'and only once');
  await wait(async () => (await log()).filter(x => WORDS.say.bighug && x.includes(WORDS.say.bighug[1])).length, 'the reply made while away');
  await wait(() => ![...rows.keys()].some(k => k.startsWith('up')), 'nothing left waiting');

  // Attacks
  const id = code.slice(7, 15), before = [...rows].length, ask = (w, body, h = {}) => post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/' + w, headers: h, body: JSON.stringify(body) }).then(r => r.statusCode);
  const pass = await page.evaluate(() => me.token), who = { 'x-id': id, 'x-token': pass };
  ok(await ask('inbox', {}, { 'x-id': id, 'x-token': pass.slice(0, -1) + (pass.endsWith('A') ? 'B' : 'A') }) === 401 && await ask('inbox', {}) === 401 && await ask('send', {}, { 'x-id': '__proto__', 'x-token': 'x' }) === 401, 'strangers stay out'); ok(await ask('constructor', {}, who) === 404, 'no such door');
  ok(await ask('send', { n: 5, c: 'x' }, who) === 400 && await ask('send', { n: -1, c: 'A'.repeat(40) }, who) === 400 && await ask('send', { n: 1, c: 'A'.repeat(800) }, who) === 400 && await ask('inbox', { got: 'x' }, who) === 400, 'odd requests');
  for (const e of ['http://web.push.apple.com/x', 'https://169.254.169.254/', 'https://web.push.apple.com.evil.com/x', 'https://web.push.apple.com:444/']) ok(await ask('push', { sub: { endpoint: e, p256dh: crypto.randomBytes(65).toString('base64url'), auth: crypto.randomBytes(16).toString('base64url') } }, who) === 400, 'push only to push services: ' + e);
  ok([...rows].length === before, 'nothing was written');
  { const e = { id: 'abcdefgh', v: 5, c: 'A'.repeat(40) }, n = [...rows].length; for (const x of ['x', [{ ...e, id: '../x' }], [{ ...e, v: -1 }], [{ ...e, v: Date.now() + 2 * 864e5 }], [{ ...e, c: 'x' }], Array(6).fill(e)]) ok(await ask('cal', { put: x }, who) === 400, 'odd entries'); ok(await ask('cal', {}) === 401 && [...rows].length === n, 'strangers do not see the calendar'); await ask('cal', { put: [e] }, who); await new Promise(r => setTimeout(r, 200)); ok(!/undefined|A{9}/.test(await desk.ask('days')), 'one that does not open is left out'); await sync(); ok((await plans()).length > 0, 'also on the phone'); rows.delete('cal\nabcdefgh'); }
  const seal = await page.evaluate(async () => { const n = await nextNumber(); return { n, c: await lock(me, n, 'v=1&do=hug') }; });
  await ask('send', { n: seal.n + 1, c: seal.c }, who); await ask('send', { n: seal.n + 2, c: (seal.c[0] === 'A' ? 'B' : 'A') + seal.c.slice(1) }, who); await wait(() => ![...rows.keys()].some(k => k.startsWith('up')), 'changed ones are thrown away'); ok(await desk.take() === null, 'and never play');
  await ask('send', seal, who); ok(await wait(() => desk.take(), 'the true one plays'), 'true one'); await ask('send', seal, who); await new Promise(r => setTimeout(r, 300)); ok(await desk.take() === null, 'but not twice');

  // A notification, opened by the worker on the phone
  const sub = crypto.createECDH('prime256v1'); sub.generateKeys(); const auth = crypto.randomBytes(16);
  ok(await ask('push', { sub: { endpoint: 'https://web.push.apple.com/abc', p256dh: sub.getPublicKey('base64url'), auth: auth.toString('base64url') } }, who) === 200, 'push saved');
  await page.evaluate(() => { document.body.dataset.x = 1; busy = true; }); await desk.ask('say kissback'); const p = await wait(() => pushes[0], 'a push goes out'), body = Buffer.from(p.o.body), [, jwt, k] = /^vapid t=(\S+), k=(\S+)$/.exec(p.o.headers.Authorization), [h, c, s] = jwt.split('.');
  const pub = JSON.parse(pushKey); ok(crypto.verify('sha256', Buffer.from(h + '.' + c), { key: crypto.createPublicKey({ key: { kty: 'EC', crv: 'P-256', x: pub.x, y: pub.y }, format: 'jwk' }), dsaEncoding: 'ieee-p1363' }, Buffer.from(s, 'base64url')) && JSON.parse(Buffer.from(c, 'base64url')).aud === 'https://web.push.apple.com', 'VAPID');
  const salt = body.subarray(0, 16), theirs = body.subarray(21, 86), hk = (a, b, i, n) => Buffer.from(crypto.hkdfSync('sha256', a, b, i, n)), ikm = hk(sub.computeSecret(theirs), auth, Buffer.concat([Buffer.from('WebPush: info\0'), sub.getPublicKey(), theirs]), 32);
  const d = crypto.createDecipheriv('aes-128-gcm', hk(ikm, salt, 'Content-Encoding: aes128gcm\0', 16), hk(ikm, salt, 'Content-Encoding: nonce\0', 12)); d.setAuthTag(body.subarray(-16)); const text = Buffer.concat([d.update(body.subarray(86, -16)), d.final()]).toString().slice(0, -1); ok(JSON.parse(text).id === id && !/kiss/.test(text), 'the push is locked too'); ok(body.length < 4000, 'size');
  const cdp = await b.newCDPSession(page); let reg; cdp.on('ServiceWorker.workerRegistrationUpdated', e => reg = e.registrations[0]?.registrationId || reg); await cdp.send('ServiceWorker.enable'); await wait(() => reg, 'worker'); await wait(() => b.serviceWorkers().length, 'worker runs');
  const notes = () => page.evaluate(async () => (await (await navigator.serviceWorker.ready).getNotifications()).map(n => [n.title, n.body]));
  await cdp.send('ServiceWorker.deliverPushMessage', { origin: pageUrl, registrationId: reg, data: text }); const n1 = await wait(async () => (await notes())[0], 'a notification'); ok(n1[0] === 'Sam' && n1[1].includes(WORDS.say.kissback[1]), 'it says ' + n1);
  await page.evaluate(() => { busy = false; }); await wait(async () => { await page.evaluate(() => look()); return (await log()).some(x => x.includes(WORDS.say.kissback[1])); }, 'the page shows it too'); ok((await log()).filter(x => x.includes(WORDS.say.kissback[1])).length === 1, 'once');
  pushStatus = 410; await desk.ask('say kissback'); await wait(() => !rows.get('phone\n' + id)?.sub, 'a dead address is forgotten');

  // Pairing ends by itself or when the page is left; phones can be removed on both sides
  const second = (await desk.ask('pair')).slice(5); await wait(() => rows.get('phone\n' + second.slice(7, 15)), 'known while the code shows'); await desk.ask('unpair'); await wait(() => !rows.get('phone\n' + second.slice(7, 15)), 'unknown after');
  await shot('3-later'); await page.reload(); await wait(async () => (await log()).length > 10, 'it is all there after a restart');
  await page.click('#more'); await page.click('#swap'); await new Promise(r => setTimeout(r, 6000)); ok(await page.isVisible('#who'), 'it asks again who holds the phone, and waits'); await page.click('#wher'); await page.waitForSelector('#talk', { state: 'visible' });
  await page.click('#more'); await page.click('#out'); await page.click('#out'); await wait(async () => (await desk.state()).n === 0, 'the phone leaves the board'); await wait(() => page.isVisible('#pair'), 'and starts over'); ok(!rows.get('phone\n' + id), 'and the post office');
  const third = (await desk.ask('pair')).slice(5); await page.evaluate(c => pairWith(c), third); await wait(async () => (await desk.state()).n === 1, 'a new code works'); await desk.ask('remove 0'); await wait(() => !rows.get('phone\n' + third.slice(7, 15)), 'removed on the board');
  await page.evaluate(() => { me.since = 0; return look(); }); ok(/removed/.test(await page.textContent('#pe')), 'the phone is told'); ok(await page.evaluate(() => getMe().then(x => x === undefined)), 'and forgets its keys');

  // The Pi: Discord, the bot's own code (addons/discord/), the post office and the board. PY = a Python that has discord.py and cryptography
  if (process.env.PY) {
    const nurse = c => { const p = spawn(process.env.PY, [path.join(__dirname, '../../addons/discord/test/drive.py'), JSON.stringify({ page: pageUrl, code: c }), dir]), all = []; p.stderr.on('data', d => process.stderr.write(d)); readline.createInterface({ input: p.stdout }).on('line', l => { if (process.env.LOUD) console.log(l); all.push(l[0] === '{' ? JSON.parse(l) : { what: 'print', text: l }); }); return { p, all, in: o => p.stdin.write(JSON.stringify(o) + '\n') }; };
    const now = t => new Promise(r => setTimeout(r, t)), next = (x, what, f = () => true) => wait(() => { const i = x.all.findIndex(m => m.what === what && f(m)); return i >= 0 && x.all.splice(i, 1)[0]; }, 'the bot: ' + what + ' ' + f);
    await desk.ask('mood 1'); const c4 = (await desk.ask('pair')).slice(5); await page.evaluate(c => pairWith(c), c4); await wait(async () => (await desk.state()).n === 1, 'her phone is there too');
    const hc = (await desk.ask('pair helper')).slice(5); await desk.ask('unpair'); let pi = nurse(hc); await wait(async () => (await desk.state()).n === 2, 'the Pi is added, though a page was left meanwhile'); await next(pi, 'print', m => m.text === 'tinyou is linked');
    pi.in({ do: 'send', text: 'bighug' }); ok(/setup/.test((await next(pi, 'reply')).text), 'first a channel'); pi.in({ do: 'setup', who: 2 }); ok(/owner/.test((await next(pi, 'reply')).text), 'only the owner makes it');
    pi.in({ do: 'setup' }); const made = await next(pi, 'room'); ok(made.name === 'tinyou' && made.sees.join() === '1,9' && made.hidden.join() === '0', 'the owner and the bot see it'); const first = await next(pi, 'posted'), can = Object.keys(WORDS.say).filter(k => k !== 'text'); ok(first.buttons.length === Math.min(25, can.length) && first.room === 77, 'with a button for each'); await next(pi, 'reply', m => /Done/.test(m.text));
    pi.in({ do: 'choose', typed: 'big' }); ok((await next(pi, 'choices')).list.join() === 'bighug', 'choices');
    pi.in({ do: 'send', who: 2, text: 'bighug' }); ok((await next(pi, 'reply', m => /only for the owner/.test(m.text))).private, 'everybody else stays out'); pi.in({ do: 'press', who: 2, act: 'bighug' }); await next(pi, 'reply', m => /only for the owner/.test(m.text)); pi.in({ do: 'send', room: 5, text: 'bighug' }); await next(pi, 'reply', m => /Use this in/.test(m.text)); ok(await desk.take() === null, 'and nothing went');
    const hers = async () => { await page.evaluate(() => look()); return (await log()).map(x => x.replaceAll('\ufe0f', '')); }, seen = async w => (await hers()).filter(x => x.includes(w.replaceAll('\ufe0f', ''))).length;
    const n0 = await seen(WORDS.say.bighug[1]); pi.in({ do: 'send', text: 'bighug' }); await next(pi, 'reply', m => m.text.includes(WORDS.say.bighug[1])); const h2 = await wait(() => desk.take(), 'the board writes it down'); ok(h2[0] === 'MINE' && h2[1] === 'bighug', 'as his own: ' + h2); await wait(async () => await seen(WORDS.say.bighug[1]) === n0 + 1, 'her phone has it, once');
    pi.in({ do: 'send', text: 'see you soon' }); ok(/^MINE text \d+ see you soon$/.test(await wait(async () => { const g = await desk.ask('take'); return g !== 'NONE' && g; }, 'own words')), 'own words go as a note');
    pi.in({ do: 'note', text: 'Home by “six” & café 😊' }); const n4 = await wait(async () => { const g = await desk.ask('take'); return g !== 'NONE' && g; }, 'a note'); ok(/^MINE text \d+ Home by "six" & cafe 😊$/u.test(n4), n4); await wait(() => seen('Home by "six" & cafe 😊'), 'her phone has the note'); pi.in({ do: 'note', text: '😊'.repeat(26) }); await next(pi, 'reply', m => /too long/.test(m.text)); pi.in({ do: 'note', text: '😊'.repeat(25) }); await wait(() => desk.take(), 'the longest one'); await wait(() => seen('😊'.repeat(25)), 'comes whole');
    const taps = (act, t) => page.evaluate(async ([a, w]) => { const n = await nextNumber(); return { n, c: await lock(me, n, 'v=1&do=' + a + (w ? '&t=' + encodeURIComponent(w) : '')) }; }, [act, t]).then(async e => post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/send', headers: { 'x-id': await page.evaluate(() => me.id), 'x-token': await page.evaluate(() => me.token) }, body: JSON.stringify(e) }));
    pi.all.length = 0; await taps('ate'); ok((await wait(() => desk.take(), 'she taps'))[0] === 'GOT', 'it plays on the desk'); const back = await next(pi, 'posted'); ok(back.text === `<@1> **Alex** sent: ${WORDS.act.ate[0]} ${WORDS.act.ate[1]}` && back.pings.join() === '1' && back.buttons.join() === WORDS.after.ate.join(), 'and he hears it in Discord: ' + back.text);
    pi.in({ do: 'press', act: back.buttons[0] }); ok((await wait(() => desk.take(), 'a button answers'))[1] === back.buttons[0], 'the right one');
    await taps('rough'); await desk.take(); const low = await next(pi, 'posted'); ok(low.text === '<@1> **Alex** sent you something. It is on the desk screen.', 'a hard moment stays between them: ' + low.text);
    await taps('text', 'SECRET words'); await wait(() => desk.take(), 'her note'); const only = await next(pi, 'posted'); ok(/wrote you a note/.test(only.text) && only.buttons.length === 3, 'a typed note is only announced'); await desk.ask('say heart'); await desk.ask('say text SECRET answer'); await wait(() => seen('SECRET answer'), 'her phone has the answer'); await now(700); while (await desk.take());
    ok(!pi.all.some(m => m.what === 'posted') && !JSON.stringify(pi.all).includes('SECRET'), 'what he says on the desk never goes to Discord');
    pi.in({ do: 'ping' }); await now(900); pi.in({ do: 'facts' }); let f = await next(pi, 'facts'); ok(f.online && f.awake === true && !f.waiting, 'online and awake ' + JSON.stringify(f)); const st = JSON.parse(fs.readFileSync(dir + '/status.json')); ok(Object.keys(st).join() === 'seen,awake,last' && Math.abs(st.seen - Date.now() / 1000) < 5 && st.awake, 'the Pi page knows');
    await desk.ask('mood 0'); await wait(async () => { pi.in({ do: 'facts' }); return (await next(pi, 'facts')).awake === false; }, 'the Pi hears by itself that she sleeps'); await desk.ask('wifi 0'); toDesk = () => { }; pi.in({ do: 'send', text: 'kissback' }); await wait(async () => { pi.in({ do: 'facts' }); return (await next(pi, 'facts')).waiting === 1; }, 'it waits'); for (let i = 0; i < 3; i++) { pi.in({ do: 'ping' }); await now(300); } ok([...rows.keys()].filter(k => k.startsWith('up')).length === 1, 'and is not buried in questions'); await wait(async () => { pi.in({ do: 'facts' }); return !(await next(pi, 'facts')).online; }, 'it counts as offline'); pi.in({ do: 'status' }); await next(pi, 'reply', m => /offline/.test(m.text) && /Waiting for it: 1/.test(m.text)); await now(700); ok(JSON.parse(fs.readFileSync(dir + '/status.json')).seen < Date.now() / 1000 - 200, 'the Pi page says offline');
    pi.p.stdin.end(); await now(300); pi.all.length = 0; pi = nurse(hc); toDesk = deliver; await desk.ask('wifi 1'); ok((await wait(() => desk.take(), 'after a restart of both'))[1] === 'kissback', 'kept'); await now(900); pi.in({ do: 'ping' }); await now(900); pi.in({ do: 'facts' }); f = await next(pi, 'facts'); ok(f.linked && f.online && f.awake === false, 'back, asleep ' + JSON.stringify(f)); ok(!pi.all.some(m => m.what === 'posted'), 'nothing is shown twice');
    await desk.ask('add 1 545 1 *Bins* @everyone'); await wait(async () => /Bins\S* \S+\/0;/.test(await desk.ask('days')), 'a new reminder is stored'); pi.in({ do: 'calendar' }); const cal = (await next(pi, 'reply')).text; ok(/\*\*Tomorrow\*\*\n▫️ 9:05 am {2}\\\*Bins\\\* @\u200beveryone, every week/u.test(cal) && /Dentist/.test(cal) && /✅ 10:00 am {2}💊 Medicine, finished by Alex/u.test(cal), 'Discord shows the calendar: ' + cal);
    await desk.ask('say due 💊 Pills'); ok((await next(pi, 'posted')).text === '⏰ **Reminder:** 💊 Pills', 'and rings'); await desk.ask('say done ✅ Sam finished: Bins'); ok((await next(pi, 'posted')).text === '✅ Sam finished: Bins', 'and tells what is finished');
    const kept = JSON.stringify([...rows]) + fs.readFileSync(dir + '/tinyou.json') + fs.readFileSync(dir + '/status.json'); ok(!kept.includes(hc.slice(16)) && !/SECRET|cafe|Sam|Bins|Dentist/.test(kept) && fs.readFileSync(dir + '/tinyou.json').length < 1000, 'no key or words are kept');
    const again = (await desk.ask('pair helper')).slice(5); const pi2 = nurse(again); await next(pi, 'posted', m => /removed this link/.test(m.text)); ok((await desk.state()).n === 2, 'a new link takes the place of the old one');
    pi2.in({ do: 'unlink', who: 2 }); await next(pi2, 'reply', m => /owner/.test(m.text)); pi2.in({ do: 'unlink' }); await next(pi2, 'reply', m => /Done/.test(m.text)); await wait(async () => (await desk.state()).n === 1, 'unlinked on the board too'); pi.p.stdin.end(); pi2.p.stdin.end();
  } else console.log('(the Pi was not tested: set PY)');

  await desk.ask('leave'); await wait(async () => (await desk.state()).s === 0, 'AWS is forgotten');
  ok(!errors.length, 'page errors: ' + errors.join(' | ')); desk.done = true; desk.p.stdin.end(); await b.close(); fs.rmSync(dir, { recursive: true }); console.log(`${checks} checks, ${bad} failed`); process.exit(bad ? 1 : 0);
})().catch(e => { console.log('FAILED', e); process.exit(1); });
