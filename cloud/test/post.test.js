// The whole way on one computer: the board's real code (desk/), the real post office and the real page in Chromium, with AWS itself played by this file.
//   PAGE=/tmp/page DESK=/tmp/desk node test/post.test.js          first: PAGE=/tmp/page python3 build.py /tmp/out.yaml, and compile desk/ (see README)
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
  Get: i => ({ Item: structuredClone(rows.get(key(i.Key))) }), Put: i => { rows.set(key(i.Item), structuredClone(i.Item)); return {}; }, Delete: i => { rows.delete(key(i.Key)); return {}; },
  Query: i => ({ Items: [...rows.values()].filter(r => r.pk === i.ExpressionAttributeValues[':p']).sort((a, b) => a.sk < b.sk ? -1 : 1).map(r => structuredClone(r)) }),
  Update: i => {
    const v = i.ExpressionAttributeValues || {}, n = i.ExpressionAttributeNames || {}, r = rows.get(key(i.Key)), c = i.ConditionExpression;
    if (c && !(c.startsWith('attribute_not_exists(#a)') ? !(r?.at >= v[':a']) : c.startsWith('attribute_not_exists(used)') ? r && !r.used && r.hash === v[':h'] : c === 'attribute_exists(pk)' ? !!r : (() => { throw new Error('unknown ' + c); })())) throw named('ConditionalCheckFailedException');
    const x = r || { ...i.Key }; let m;
    if ((m = /^SET (\S+) = (\S+)$/.exec(i.UpdateExpression))) x[n[m[1]] || m[1]] = v[m[2]]; else if ((m = /^REMOVE (\S+)$/.exec(i.UpdateExpression))) delete x[n[m[1]]]; else if ((m = /^ADD (\S+) (\S+)$/.exec(i.UpdateExpression))) x[m[1]] = (x[m[1]] || 0) + v[m[2]]; else throw new Error(i.UpdateExpression);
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
const post = require('../post.js'), realFetch = fetch;
const board = async m => { process.env.SIDE = 'board'; const r = post.handler(m); process.env.SIDE = 'phones'; return r; };      // which side is read before the first wait
global.fetch = async (u, o) => { if (String(u).startsWith('http://127')) return realFetch(u, o); pushes.push({ u, o }); return { status: pushStatus }; };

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
  const n = q.url === '/' ? 'index.html' : q.url.slice(1).split('?')[0], pub = JSON.parse(pushKey);
  if (n === 'config.js') { r.writeHead(200, { 'content-type': 'text/javascript' }); return r.end('self.TINYOU=' + JSON.stringify({ api: apiUrl, push: Buffer.concat([Buffer.from([4]), Buffer.from(pub.x, 'base64url'), Buffer.from(pub.y, 'base64url')]).toString('base64url') })); }
  if (!fs.existsSync(path.join(PAGE, n))) { r.writeHead(404); return r.end(); }
  r.writeHead(200, { 'content-type': TYPES[n.split('.').pop()], 'content-security-policy': csp.replace('${Api}', apiUrl) }); r.end(fs.readFileSync(path.join(PAGE, n)));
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

  // The board joins: a wrong code, the right one, and the right one again
  const secret = 'abcdefghjkmnpqrstuvw', line = 'a1b2c3d4e5f6g7h8i9j0k1l2m3n4o5p6.eu-west-1.';
  rows.set('meta\ncode', { pk: 'meta', sk: 'code', hash: crypto.createHash('sha256').update(secret).digest('base64url')});
  for (const s of ['', 'x', line, line + 'short', line + 'ABCDEFGHJKMNPQRSTUVW', 'evil.com/x.eu-west-1.' + secret]) ok(await desk.ask('join ' + s) === 'no', 'not a code: ' + s);
  ok(await desk.ask('join ' + line + 'zbcdefghjkmnpqrstuvw') === 'ok', 'takes it'); await wait(async () => (await desk.state()).s === 5, 'wrong code is told'); { const n = rows.size, was = JSON.stringify([...rows]); for (let i = 0; i < 40; i++) await post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/join', headers: {}, body: JSON.stringify({ code: 'x'.repeat(20), csr: 'x' }) }); ok(rows.size === n && JSON.stringify([...rows]) === was, 'wrong tries write nothing'); await post.handler({ t: 'hi', at: 1, phones: { abcdefgh: 'x'.repeat(43) } }); ok(rows.size === n, 'nobody can speak for the board on the public side'); } ok(!certs.size, 'a wrong try makes nothing');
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
  await wait(async () => await page.textContent('h1') === 'Little Alex', 'the names came, locked'); ok(!(await page.isVisible('#pair')) && await page.isVisible('#talk'), 'now they can talk'); ok(await desk.take() === null, 'hello is not a message');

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
  await page.click('#more'); await page.click('#out'); await page.click('#out'); await wait(async () => (await desk.state()).n === 0, 'the phone leaves the board'); await wait(() => page.isVisible('#pair'), 'and starts over'); ok(!rows.get('phone\n' + id), 'and the post office');
  const third = (await desk.ask('pair')).slice(5); await page.evaluate(c => pairWith(c), third); await wait(async () => (await desk.state()).n === 1, 'a new code works'); await desk.ask('remove 0'); await wait(() => !rows.get('phone\n' + third.slice(7, 15)), 'removed on the board');
  await page.evaluate(() => { me.since = 0; return look(); }); ok(/removed/.test(await page.textContent('#pe')), 'the phone is told'); ok(await page.evaluate(() => getMe().then(x => x === undefined)), 'and forgets its keys');

  // The Pi: Discord, the bot's own code (pi/), the post office and the board. PY = a Python that has discord.py and cryptography
  if (process.env.PY) {
    const nurse = c => { const p = spawn(process.env.PY, [path.join(__dirname, '../../pi/test/drive.py'), JSON.stringify({ page: pageUrl, code: c }), dir]), all = []; p.stderr.on('data', d => process.stderr.write(d)); readline.createInterface({ input: p.stdout }).on('line', l => { if (process.env.LOUD) console.log(l); all.push(l[0] === '{' ? JSON.parse(l) : { what: 'print', text: l }); }); return { p, all, in: o => p.stdin.write(JSON.stringify(o) + '\n') }; };
    const now = t => new Promise(r => setTimeout(r, t)), next = (x, what, f = () => true) => wait(() => { const i = x.all.findIndex(m => m.what === what && f(m)); return i >= 0 && x.all.splice(i, 1)[0]; }, 'the bot: ' + what + ' ' + f);
    await desk.ask('mood 1'); const c4 = (await desk.ask('pair')).slice(5); await page.evaluate(c => pairWith(c), c4); await wait(async () => (await desk.state()).n === 1, 'her phone is there too');
    const hc = (await desk.ask('pair helper')).slice(5); await desk.ask('unpair'); let pi = nurse(hc); await wait(async () => (await desk.state()).n === 2, 'the Pi is added, though a page was left meanwhile'); await next(pi, 'print', m => m.text === 'tinyou is linked');
    pi.in({ do: 'send', text: 'hug' }); ok(/setup/.test((await next(pi, 'reply')).text), 'first a channel'); pi.in({ do: 'setup', who: 2, person: 3 }); ok(/owner/.test((await next(pi, 'reply')).text), 'only the owner makes it');
    pi.in({ do: 'setup', person: 2 }); const made = await next(pi, 'room'); ok(made.name === 'tinyou' && made.sees.join() === '1,2,9' && made.hidden.join() === '0', 'the two and the bot see it'); const first = await next(pi, 'posted'); ok(first.buttons.length === WORDS.actions.length && first.room === 77, 'with all buttons');
    pi.in({ do: 'choose', typed: 'hu' }); ok((await next(pi, 'choices')).list.join() === 'hug', 'choices');
    pi.in({ do: 'send', who: 3, text: 'hug' }); ok((await next(pi, 'reply', m => /two people/.test(m.text))).private, 'strangers stay out'); pi.in({ do: 'press', who: 3, act: 'hug' }); await next(pi, 'reply', m => /two people/.test(m.text)); pi.in({ do: 'send', who: 2, room: 5, text: 'hug' }); await next(pi, 'reply', m => /Use this in/.test(m.text)); ok(await desk.take() === null, 'and nothing went');
    pi.in({ do: 'send', who: 2, text: 'hug' }); ok(/Hug/.test((await next(pi, 'reply', m => /Hug/.test(m.text))).text), 'said'); const h2 = await wait(() => desk.take(), 'the hug plays'); ok(h2[0] === 'HELPER' && h2[1] === 'hug', 'and is known to come from Discord: ' + h2);
    await desk.ask('tell heart'); const back = await next(pi, 'posted'); ok(back.text === `**Sam:** ${WORDS.say.heart[0]} ${WORDS.say.heart[1]}` && back.buttons.join() === WORDS.say.heart[2].join(), 'the answer comes back: ' + back.text);
    pi.in({ do: 'press', who: 2, act: back.buttons[0] }); ok((await wait(() => desk.take(), 'a button answers'))[1] === back.buttons[0], 'the right one');
    pi.in({ do: 'note', text: 'Home by “six” & café 😊' }); const n4 = await wait(async () => { const g = await desk.ask('take'); return g !== 'NONE' && g; }, 'a note'); ok(/^HELPER text \d+ Home by "six" & cafe 😊$/u.test(n4), n4); pi.in({ do: 'note', text: '😊'.repeat(60) }); await next(pi, 'reply', m => /too long/.test(m.text));
    await desk.ask('say heart'); await desk.ask('say text SECRET words'); await desk.ask('tell text SECRET words'); const only = await next(pi, 'posted'); ok(/typed an answer/.test(only.text), 'a typed answer is only announced'); await wait(async () => { await page.evaluate(() => look()); return (await log()).filter(x => x === 'SECRET words').length >= 2; }, 'her phone has it'); await now(700);
    ok(!pi.all.some(m => m.what === 'posted') && !JSON.stringify(pi.all).includes('SECRET'), 'what was not asked in Discord never goes there');
    pi.in({ do: 'ping' }); await now(900); pi.in({ do: 'facts' }); let f = await next(pi, 'facts'); ok(f.online && f.awake === true && !f.waiting, 'online and awake ' + JSON.stringify(f)); const st = JSON.parse(fs.readFileSync(dir + '/status.json')); ok(Object.keys(st).join() === 'seen,awake,last' && Math.abs(st.seen - Date.now() / 1000) < 5 && st.awake, 'the Pi page knows');
    await desk.ask('mood 0'); await desk.ask('wifi 0'); toDesk = () => { }; pi.in({ do: 'send', text: 'kiss' }); await wait(async () => { pi.in({ do: 'facts' }); return (await next(pi, 'facts')).waiting === 1; }, 'it waits'); for (let i = 0; i < 3; i++) { pi.in({ do: 'ping' }); await now(300); } ok([...rows.keys()].filter(k => k.startsWith('up')).length === 1, 'and is not buried in questions'); pi.in({ do: 'status' }); await next(pi, 'reply', m => /offline/.test(m.text) && /Waiting for it: 1/.test(m.text)); await now(700); ok(JSON.parse(fs.readFileSync(dir + '/status.json')).seen < Date.now() / 1000 - 200, 'the Pi page says offline');
    pi.p.stdin.end(); await now(300); pi.all.length = 0; pi = nurse(hc); toDesk = deliver; await desk.ask('wifi 1'); ok((await wait(() => desk.take(), 'after a restart of both'))[1] === 'kiss', 'kept'); await now(900); pi.in({ do: 'ping' }); await now(900); pi.in({ do: 'facts' }); f = await next(pi, 'facts'); ok(f.linked && f.online && f.awake === false, 'back, asleep ' + JSON.stringify(f)); ok(!pi.all.some(m => m.what === 'posted'), 'nothing is shown twice');
    const kept = JSON.stringify([...rows]) + fs.readFileSync(dir + '/tinyou.json') + fs.readFileSync(dir + '/status.json'); ok(!kept.includes(hc.slice(16)) && !/SECRET|cafe|Sam/.test(kept), 'no key or words are kept');
    const again = (await desk.ask('pair helper')).slice(5); const pi2 = nurse(again); await next(pi, 'posted', m => /removed this link/.test(m.text)); ok((await desk.state()).n === 2, 'a new link takes the place of the old one');
    pi2.in({ do: 'unlink', who: 2 }); await next(pi2, 'reply', m => /owner/.test(m.text)); pi2.in({ do: 'unlink' }); await next(pi2, 'reply', m => /Done/.test(m.text)); await wait(async () => (await desk.state()).n === 1, 'unlinked on the board too'); pi.p.stdin.end(); pi2.p.stdin.end();
  } else console.log('(the Pi was not tested: set PY)');

  await desk.ask('leave'); await wait(async () => (await desk.state()).s === 0, 'AWS is forgotten');
  ok(!errors.length, 'page errors: ' + errors.join(' | ')); desk.done = true; desk.p.stdin.end(); await b.close(); fs.rmSync(dir, { recursive: true }); console.log(`${checks} checks, ${bad} failed`); process.exit(bad ? 1 : 0);
})().catch(e => { console.log('FAILED', e); process.exit(1); });
