// Tinyou's post office: passes locked messages between the phones and the desk board, and keeps them until they are read.
// It never has the keys to the messages. It runs twice: SIDE=phones answers HTTPS calls from anybody, SIDE=board is only called by AWS IoT.
const crypto = require('crypto');
const { DynamoDBClient } = require('@aws-sdk/client-dynamodb');
const { DynamoDBDocumentClient, GetCommand, PutCommand, DeleteCommand, QueryCommand, UpdateCommand } = require('@aws-sdk/lib-dynamodb');
const { IoTDataPlaneClient, PublishCommand } = require('@aws-sdk/client-iot-data-plane');
const { IoTClient, CreateCertificateFromCsrCommand, AttachPolicyCommand, DetachPolicyCommand, ListTargetsForPolicyCommand, UpdateCertificateCommand, DeleteCertificateCommand, DescribeEndpointCommand } = require('@aws-sdk/client-iot');
const { SSMClient, GetParameterCommand } = require('@aws-sdk/client-ssm');

const { TABLE, POLICY, PUSH_KEY, PAGE } = process.env;
const db = DynamoDBDocumentClient.from(new DynamoDBClient({})), ssm = new SSMClient({}), iot = new IoTClient({});
const DOWN = 'tinyou/desk/down', KEEP_DAYS = 14, FULL = 60, ENTRIES = 90, PAGE_OF = 2, OLD_DAYS = 30;

const sha = s => crypto.createHash('sha256').update(s).digest('base64url');
const same = (a, b) => a.length === b.length && crypto.timingSafeEqual(Buffer.from(a), Buffer.from(b));
const order = n => String(n).padStart(16, '0');
const ttl = () => Math.floor(Date.now() / 1000) + KEEP_DAYS * 86400;
const get = (pk, sk) => db.send(new GetCommand({ TableName: TABLE, Key: { pk, sk }, ConsistentRead: true })).then(r => r.Item);
const put = item => db.send(new PutCommand({ TableName: TABLE, Item: item }));
const drop = (pk, sk) => db.send(new DeleteCommand({ TableName: TABLE, Key: { pk, sk } }));
async function list(pk) {
  const all = []; let from;
  do { const r = await db.send(new QueryCommand({ TableName: TABLE, KeyConditionExpression: 'pk = :p', ExpressionAttributeValues: { ':p': pk }, ConsistentRead: true, ExclusiveStartKey: from })); all.push(...r.Items); from = r.LastEvaluatedKey; } while (from);
  return all;
}
const live = items => items.filter(i => i.ttl > Date.now() / 1000);          // DynamoDB removes old ones a little late

let endpoint, mail;
const host = async () => endpoint ??= (await iot.send(new DescribeEndpointCommand({ endpointType: 'iot:Data-ATS' }))).endpointAddress;
async function toBoard(m) {
  mail ??= new IoTDataPlaneClient({ endpoint: 'https://' + await host() });
  await mail.send(new PublishCommand({ topic: DOWN, qos: 1, payload: Buffer.from(JSON.stringify(m)) }));
}

const okId = v => typeof v === 'string' && /^[a-z2-9]{8}$/.test(v);
const okN = v => Number.isSafeInteger(v) && v > 0;
const okText = v => typeof v === 'string' && v.length <= 700 && /^[\w-]{22,}$/.test(v);

// ---- notifications (Web Push: RFC 8291 for the content, RFC 8292 to say who sends it) ----
const PUSH_HOSTS = /^(web\.push\.apple\.com|[\w-]+\.push\.apple\.com|fcm\.googleapis\.com|updates\.push\.services\.mozilla\.com|[\w-]+\.notify\.windows\.com)$/;
const okSub = s => { try { const u = new URL(s.endpoint); return u.protocol === 'https:' && !u.port && PUSH_HOSTS.test(u.hostname) && s.endpoint.length < 1000 && Buffer.from(s.p256dh, 'base64url').length === 65 && Buffer.from(s.auth, 'base64url').length === 16; } catch { return false; } };
function sealPush(sub, text, me, salt = crypto.randomBytes(16)) {                       // me and salt are given only by the test
  if (!me) { me = crypto.createECDH('prime256v1'); me.generateKeys(); }
  const theirs = Buffer.from(sub.p256dh, 'base64url'), mine = me.getPublicKey(), hk = (ikm, s, info, n) => Buffer.from(crypto.hkdfSync('sha256', ikm, s, info, n));
  const ikm = hk(me.computeSecret(theirs), Buffer.from(sub.auth, 'base64url'), Buffer.concat([Buffer.from('WebPush: info\0'), theirs, mine]), 32);
  const c = crypto.createCipheriv('aes-128-gcm', hk(ikm, salt, 'Content-Encoding: aes128gcm\0', 16), hk(ikm, salt, 'Content-Encoding: nonce\0', 12));
  const size = Buffer.alloc(5); size.writeUInt32BE(4096); size[4] = mine.length;
  return Buffer.concat([salt, size, mine, c.update(text), c.update(Buffer.from([2])), c.final(), c.getAuthTag()]);
}
let pushKey;
async function push(phone, m) {
  if (!phone.sub) return;
  pushKey ??= JSON.parse((await ssm.send(new GetParameterCommand({ Name: PUSH_KEY, WithDecryption: true }))).Parameter.Value);
  const b = o => Buffer.from(JSON.stringify(o)).toString('base64url'), what = b({ typ: 'JWT', alg: 'ES256' }) + '.' + b({ aud: new URL(phone.sub.endpoint).origin, exp: Math.floor(Date.now() / 1000) + 43200, sub: PAGE });
  const sign = crypto.sign('sha256', Buffer.from(what), { key: crypto.createPrivateKey({ key: pushKey, format: 'jwk' }), dsaEncoding: 'ieee-p1363' }).toString('base64url');
  const pub = Buffer.concat([Buffer.from([4]), Buffer.from(pushKey.x, 'base64url'), Buffer.from(pushKey.y, 'base64url')]).toString('base64url');
  const r = await fetch(phone.sub.endpoint, { method: 'POST', redirect: 'manual', signal: AbortSignal.timeout(5000), headers: { TTL: String(KEEP_DAYS * 86400), Urgency: 'high', 'Content-Encoding': 'aes128gcm', 'Content-Type': 'application/octet-stream', Authorization: `vapid t=${what}.${sign}, k=${pub}` }, body: sealPush(phone.sub, JSON.stringify(m)) });
  if (r.status === 404 || r.status === 410) await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'phone', sk: phone.sk }, UpdateExpression: 'REMOVE #s', ExpressionAttributeNames: { '#s': 'sub' } }));
  else if (r.status >= 300) console.warn('push answered', r.status);
}

// ---- the calendar: entries that everybody who was added may read. Here they are locked too. The highest version wins ----
const okEntry = e => e && okId(e.id) && okN(e.v) && okText(e.c) && e.v < Date.now() + 86400000;       // a clock that is far ahead would win for ever
const calendar = async () => (await list('cal')).filter(i => !i.ttl || i.ttl > Date.now() / 1000);
async function keepEntry({ id, v, c, old }, board) {                                         // gives what is there now, and whether it is this one
  const item = { pk: 'cal', sk: id, v, s: Date.now(), c, ...(old && { ttl: Math.floor(Date.now() / 1000) + OLD_DAYS * 86400 }) };
  if (!board && !old && !await get('cal', id) && (await calendar()).filter(i => !i.ttl && !i.sk.startsWith('coming')).length >= ENTRIES) return [null, false];      // taking something off always works
  try { await db.send(new PutCommand({ TableName: TABLE, Item: item, ConditionExpression: 'attribute_not_exists(v) OR v < :v', ExpressionAttributeValues: { ':v': v } })); return [item, true]; }
  catch (x) { if (x.name !== 'ConditionalCheckFailedException') throw x; return [await get('cal', id), false]; }
}
const entry = i => ({ t: 'cal', id: i.sk, v: i.v, s: 0, c: i.c });             // as it happens. s = how far the board has read, so only the answers to cal? move it

// ---- her music, an add-on: build.py sets MUSIC. Her phone signs in to Spotify and leaves that here, locked with a key that only the board has. It comes with each question, opens the sign-in for that moment, and is never stored or logged ----
const NOW = { pk: 'meta', sk: 'song' }, song = () => get(NOW.pk, NOW.sk);
const okSong = v => typeof v === 'string' && v.length <= 3000 && /^[\w-]{40,}$/.test(v), with_ = (id, v) => Buffer.from(`tinyou|cal|${id}|${v}`);      // the same lock as the calendar, with another key
function lockWith(k, id, v, words) { const iv = crypto.randomBytes(12), c = crypto.createCipheriv('aes-256-gcm', k, iv); c.setAAD(with_(id, v)); return Buffer.concat([iv, c.update(words), c.final(), c.getAuthTag()]).toString('base64url'); }
function openWith(k, id, v, text) { const b = Buffer.from(text, 'base64url'), d = crypto.createDecipheriv('aes-256-gcm', k, b.subarray(0, 12)); d.setAAD(with_(id, v)); d.setAuthTag(b.subarray(-16)); return Buffer.concat([d.update(b.subarray(12, -16)), d.final()]).toString(); }
const update = (set, when, names, values) => db.send(new UpdateCommand({ TableName: TABLE, Key: NOW, UpdateExpression: set, ConditionExpression: when, ExpressionAttributeNames: names, ExpressionAttributeValues: values })).then(() => true, x => { if (x.name === 'ConditionalCheckFailedException') return false; throw x; });
const noSong = v => db.send(new DeleteCommand({ TableName: TABLE, Key: NOW, ConditionExpression: 'v = :v', ExpressionAttributeValues: { ':v': v } })).catch(x => { if (x.name !== 'ConditionalCheckFailedException') throw x; });
const web = (u, o) => fetch(u, { redirect: 'manual', signal: AbortSignal.timeout(4000), ...o });      // the answer with a new sign-in gets longer: when it is lost, so is the sign-in
// The screen has English letters only.
const plain = (s, most) => { let t = String(s || '').normalize('NFKD').replace(/[\u2018\u2019]/g, "'").replace(/[\u201C\u201D]/g, '"').replace(/[\u2010-\u2015]/g, '-').replace(/[^ -~]/g, '').replace(/\(\s*\)|\[\s*\]/g, '').replace(/\s+/g, ' ').trim(); if (!/[A-Za-z0-9]/.test(t)) t = ''; return t.length > most ? t.slice(0, most - 3).trim() + '...' : t; };
// The cover goes ahead, once for each: only when the board has another one. Gives its name, or nothing.
async function sendCover(e, k, item) {
  const all = (item.album || item).images || [], u = all.filter(i => /^https:\/\/i\.scdn\.co\/image\/[0-9a-f]{20,60}$/.test(i?.url) && !(i.width > 0 && i.width < 40)).sort((a, b) => (a.width || 999) - (b.width || 999))[0]?.url;
  if (!u || typeof e.a !== 'string' || typeof jpeg === 'undefined') return;
  const name = u.slice(-12); if (e.a === name) return name;
  const r = await web(u, { signal: AbortSignal.timeout(1500) }), b = r.status === 200 && Buffer.from(await r.arrayBuffer()); if (!b || b.length > 300000) return;
  const at = Date.now(); await toBoard({ t: 'art', id: e.id, v: at, c: lockWith(k, e.id + '-art', at, Buffer.concat([Buffer.from(name), smallCover(b, jpeg.default)])) });
  return name;
}
async function playing(e) {
  const end = () => toBoard({ t: 'song', id: e.id, off: 1 }), row = await song();
  if (!row || row.id !== e.id || row.no) return end();
  const k = Buffer.from(e.k, 'base64url'); let f, v = row.v;
  try { f = new URLSearchParams(openWith(k, row.id, v, row.c)); } catch { return; }              // she has just turned it on again, and the new key is on its way
  if (!(row.asked > Date.now() - 300000)) await update('SET #a = :a', '#v = :v', { '#a': 'asked', '#v': 'v' }, { ':a': Date.now(), ':v': v });      // her phone can tell that the screen has the key
  const renew = async () => {                                                             // gives false when there is nothing to go on with
    const now = Date.now();
    if (!await update('SET #l = :l', '#v = :v AND (attribute_not_exists(#l) OR #l < :n)', { '#l': 'busy', '#v': 'v' }, { ':v': v, ':l': now + 12000, ':n': now })) return false;      // two at once would end the sign-in
    const r = await web('https://accounts.spotify.com/api/token', { method: 'POST', signal: AbortSignal.timeout(9000), headers: { 'content-type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams({ grant_type: 'refresh_token', refresh_token: f.get('r'), client_id: f.get('i') }).toString() });
    if (r.status === 400 && (await r.json()).error === 'invalid_grant') { await noSong(v); await end(); return false; }      // it ended, or she took it back
    if (r.status !== 200) { console.warn('spotify sign-in answered', r.status); await toBoard({ t: 'song', id: e.id, e: r.status }); return false; }
    const t = await r.json(), next = Math.max(now, v + 1);
    f.set('a', t.access_token); f.set('x', now + t.expires_in * 1000); if (t.refresh_token) f.set('r', t.refresh_token);
    if (!await update('SET #c = :c, #v = :w REMOVE #l', '#v = :v', { '#c': 'c', '#v': 'v', '#l': 'busy' }, { ':v': v, ':c': lockWith(k, row.id, next, f.toString()), ':w': next })) return false;
    v = next; return true;
  };
  if (!(+f.get('x') > Date.now() + 30000) && !await renew()) return;
  const look = () => web('https://api.spotify.com/v1/me/player/currently-playing?additional_types=episode', { headers: { authorization: 'Bearer ' + f.get('a') } });
  let r = await look(); if (r.status === 401) { if (!await renew()) return; r = await look(); }
  if (r.status === 403) { await update('SET #n = :n REMOVE #c', '#v = :v', { '#n': 'no', '#c': 'c', '#v': 'v' }, { ':n': 1, ':v': v }); return end(); }      // most likely she is not on the app's list. Her phone says so
  if (r.status !== 200 && r.status !== 204) { console.warn('spotify answered', r.status); return toBoard({ t: 'song', id: e.id, e: r.status }); }
  const p = r.status === 200 ? await r.json() : {}, i = p.is_playing && p.item, words = ['v=1'];
  if (i) {
    const by = plain(i.artists ? i.artists.map(a => a.name).join(', ') : i.show?.name, 60), kind = i.type === 'episode' ? 'episode' : 'track';
    words.push('t=' + encodeURIComponent(plain(i.name, 80) || (kind === 'track' ? 'A song' : 'A podcast')), 'left=' + Math.min(9999, Math.max(0, Math.round((i.duration_ms - p.progress_ms) / 1000) || 0)));
    if (by) words.push('by=' + encodeURIComponent(by)); if (/^[A-Za-z0-9]{10,30}$/.test(i.id || '')) words.push(`u=${kind}/${i.id}`);
    const a = await sendCover(e, k, i).catch(x => console.warn('cover', x.name)); if (a) words.push('a=' + a);
  }
  else words.push('w=' + (r.status === 204 ? 'nothing' : p.item ? 'paused' : 'unknown'));                  // why it is quiet, for the board's cable
  if ((await song())?.id !== e.id) return end();                                           // she turned it off meanwhile
  const at = Date.now() + 1; await toBoard({ t: 'song', id: e.id, v: at, c: lockWith(k, e.id, at, words.join('&')) });
}

// ---- what the board says ----
async function fromBoard(e) {
  if (e.t === 'hi' && okN(e.at) && e.phones && typeof e.phones === 'object') {       // it has just connected, or its list of phones changed
    try {
      await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'meta', sk: 'board' }, UpdateExpression: 'SET #a = :a', ConditionExpression: 'attribute_not_exists(#a) OR #a < :a', ExpressionAttributeNames: { '#a': 'at' }, ExpressionAttributeValues: { ':a': e.at } }));
    } catch (x) { if (x.name === 'ConditionalCheckFailedException') return; throw x; }   // an older list that came late
    const now = await list('phone'), want = Object.entries(e.phones).filter(([id, a]) => okId(id) && /^[\w-]{43}$/.test(a)).slice(0, 9);                       // eight, and one whose code is on the screen
    for (const l of await list('left')) { const i = want.findIndex(([id]) => id === l.sk); if (i >= 0) { want.splice(i, 1); await toBoard({ t: 'gone', id: l.sk }); } }      // it removed itself while the board was away
    const s = await song(); if (s && (!MUSIC || !want.some(([id]) => id === s.id))) await noSong(s.v);
    for (const p of now) if (!want.some(([id]) => id === p.sk)) { await drop('phone', p.sk); for (const m of await list('down#' + p.sk)) await drop(m.pk, m.sk); }
    for (const [id, auth] of want) { const had = now.find(p => p.sk === id); if (had?.auth !== auth) await put({ pk: 'phone', sk: id, auth }); }
    for (const m of live(await list('up'))) if (want.some(([id]) => id === m.id)) await toBoard({ t: 'msg', id: m.id, n: m.n, c: m.c }); else await drop('up', m.sk);
  } else if (e.t === 'ok' && okId(e.id) && okN(e.n)) {
    await drop('up', order(e.n) + '#' + e.id);
  } else if (MUSIC && e.t === 'song?' && okId(e.id) && /^[\w-]{43}$/.test(e.k)) {
    await playing(e).catch(x => console.warn('song', x.name));                 // never its message: it can hold part of an answer
  } else if (e.t === 'cal' && okEntry(e)) {
    const [now] = await keepEntry(e, true);
    await toBoard(entry(now));                                                // also when somebody else was later: then the board gets theirs
  } else if (e.t === 'cal?' && Number.isSafeInteger(e.at)) {
    const all = (await calendar()).filter(i => i.s > e.at).sort((a, b) => a.s - b.s);
    let n = Math.min(PAGE_OF, all.length); while (n < all.length && all[n].s === all[n - 1].s) n++;      // the board asks on from the last moment it has seen
    for (let i = 0; i < n; i++) await toBoard({ ...entry(all[i]), s: all[i].s, ...(i === n - 1 && n < all.length && { m: 1 }) });
  } else if (e.t === 'say' && okId(e.id) && okN(e.n) && okText(e.c)) {
    const phone = await get('phone', e.id);
    if (!phone) return;
    await put({ pk: 'down#' + e.id, sk: order(e.n), n: e.n, c: e.c, ttl: ttl() });
    try { await push(phone, { id: e.id, n: e.n, c: e.c }); } catch (x) { console.warn('push failed', x.name); }     // it still waits in the mailbox
  }
}

// ---- the board joins once, with the code from the setup page. Its own key never leaves it: it sends only a request for a certificate ----
async function join({ code, csr }) {
  if (typeof code !== 'string' || typeof csr !== 'string' || csr.length > 2000) return [400];
  const c = await get('meta', 'code');
  if (!c || c.used || !same(sha(code), c.hash)) return [403];                          // 99 bits: no need to count wrong ones, and a counter would let strangers use it up
  const made = await iot.send(new CreateCertificateFromCsrCommand({ certificateSigningRequest: csr, setAsActive: true }));
  try { await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'meta', sk: 'code' }, UpdateExpression: 'SET used = :y', ConditionExpression: 'attribute_not_exists(used) AND #h = :h', ExpressionAttributeNames: { '#h': 'hash' }, ExpressionAttributeValues: { ':y': true, ':h': c.hash } })); }
  catch (x) { await remove(made.certificateArn); if (x.name === 'ConditionalCheckFailedException') return [403]; throw x; }
  const answer = { cert: made.certificatePem, page: PAGE };
  let before;
  try {
    answer.host = await host();
    before = (await iot.send(new ListTargetsForPolicyCommand({ policyName: POLICY }))).targets || [];
    await iot.send(new AttachPolicyCommand({ policyName: POLICY, target: made.certificateArn }));
  } catch (x) {                                                                        // the code can be used again
    await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'meta', sk: 'code' }, UpdateExpression: 'REMOVE #u', ExpressionAttributeNames: { '#u': 'used' } }));
    await remove(made.certificateArn);
    throw x;
  }
  const tidy = f => f().catch(x => console.error('tidying after a new board', x.name)), end = Date.now() + 8000;      // the new board is in, whatever goes wrong with the old one's things
  for (const old of before) await tidy(() => remove(old));                             // one board at a time
  await tidy(() => drop('meta', 'board')); await tidy(() => drop('meta', 'song'));
  await tidy(async () => { for (const i of await list('cal')) if (Date.now() < end) await drop('cal', i.sk); });      // locked with the old board's key, so nobody can read it any more
  return [200, answer];
}
async function remove(arn) {
  const certificateId = arn.split('/').pop();
  await iot.send(new UpdateCertificateCommand({ certificateId, newStatus: 'INACTIVE' }));
  try { await iot.send(new DetachPolicyCommand({ policyName: POLICY, target: arn })); } catch (x) { console.warn('detach', x.name); }      // it may never have had one
  await iot.send(new DeleteCertificateCommand({ certificateId, forceDelete: true }));
}

// ---- what a phone asks ----
const ASK = {
  async send(phone, { n, c }) {
    if (!okN(n) || !okText(c)) return [400];
    if (live(await list('up')).length >= FULL) return [429];
    await put({ pk: 'up', sk: order(n) + '#' + phone.sk, id: phone.sk, n, c, ttl: ttl() });
    await toBoard({ t: 'msg', id: phone.sk, n, c });
    return [200, {}];
  },
  async inbox(phone, { got = [] }) {                                                  // got = what this phone has opened; it goes away here
    if (!Array.isArray(got) || got.length > 100 || !got.every(okN)) return [400];
    const mine = 'down#' + phone.sk, all = live(await list(mine));
    for (const m of all) if (got.includes(m.n)) await drop(mine, m.sk);
    const s = await song();
    return [200, { said: all.filter(m => !got.includes(m.n)).slice(0, 50).map(({ n, c }) => ({ n, c })), waiting: live(await list('up')).filter(m => m.id === phone.sk).length, push: !!phone.sub, song: s?.id === phone.sk ? s.no ? 2 : s.asked ? 1 : 3 : 0 }];                                // 1 = on, 2 = Spotify refused, 3 = on, but the screen has not asked yet
  },
  async push(phone, { sub }) {                                                        // where its notifications go
    if (!okSub(sub)) return [400];
    await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'phone', sk: phone.sk }, UpdateExpression: 'SET #s = :s', ConditionExpression: 'attribute_exists(pk)', ExpressionAttributeNames: { '#s': 'sub' }, ExpressionAttributeValues: { ':s': { endpoint: sub.endpoint, p256dh: sub.p256dh, auth: sub.auth } } }));
    return [200, {}];
  },
  async cal(phone, { put: puts = [] }) {                                               // the whole calendar; first what this phone changed
    if (!Array.isArray(puts) || puts.length > 5 || !puts.every(okEntry)) return [400];
    let full;
    for (const e of puts) { const [now, mine] = await keepEntry(e); if (!now) full = true; if (mine) await toBoard(entry(now)); }
    return [200, { full, cal: (await calendar()).map(i => ({ id: i.sk, v: i.v, c: i.c })) }];
  },
  async song(phone, { v, c, off }) {                                                    // what she listens to: on or off
    const s = await song();
    if (off) { if (s?.id === phone.sk) await drop(NOW.pk, NOW.sk); return [200, {}]; }
    if (!MUSIC) return [404];
    if (!okN(v) || !okSong(c) || v > Date.now() + 86400000) return [400];
    await put({ ...NOW, id: phone.sk, v, c, ttl: Math.floor(Date.now() / 1000) + 190 * 86400 });      // Spotify ends a sign-in after 180 days
    return [200, {}];
  },
  async leave(phone) {                                                                 // this phone removes itself
    await put({ pk: 'left', sk: phone.sk, ttl: Math.floor(Date.now() / 1000) + 365 * 86400 });
    await drop('phone', phone.sk);
    if ((await song())?.id === phone.sk) await drop(NOW.pk, NOW.sk);
    await toBoard({ t: 'gone', id: phone.sk });
    return [200, {}];
  },
};

exports.handler = async event => {
  if (process.env.SIDE === 'board') return fromBoard(event);
  if (!event.requestContext?.http) return;                                             // the public side never speaks for the board
  const answer = ([code, body = {}]) => ({ statusCode: code, headers: { 'content-type': 'application/json', 'cache-control': 'no-store' }, body: JSON.stringify(body) });
  try {
    if (event.requestContext.http.method !== 'POST') return answer([405]);
    const what = event.rawPath.slice(1), text = event.isBase64Encoded ? Buffer.from(event.body || '', 'base64').toString() : event.body || '';
    if (text.length > 4000) return answer([413]);
    let body; try { body = JSON.parse(text); } catch { } if (!body || typeof body !== 'object') return answer([400]);
    if (what === 'join') return answer(await join(body));
    const ask = Object.hasOwn(ASK, what) && ASK[what], id = event.headers['x-id'], token = event.headers['x-token'];
    if (!ask) return answer([404]);
    const phone = okId(id) && typeof token === 'string' ? await get('phone', id) : null;
    if (!phone || !same(sha(token), phone.auth)) return answer([401]);
    return answer(await ask(phone, body));
  } catch (x) { console.error(x.name, x.message); return answer([500]); }
};
exports.sealPush = sealPush;
