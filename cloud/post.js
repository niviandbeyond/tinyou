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
const DOWN = 'tinyou/desk/down', KEEP_DAYS = 14, FULL = 60;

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

// ---- what the board says ----
async function fromBoard(e) {
  if (e.t === 'hi' && okN(e.at) && e.phones && typeof e.phones === 'object') {       // it has just connected, or its list of phones changed
    try {
      await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'meta', sk: 'board' }, UpdateExpression: 'SET #a = :a', ConditionExpression: 'attribute_not_exists(#a) OR #a < :a', ExpressionAttributeNames: { '#a': 'at' }, ExpressionAttributeValues: { ':a': e.at } }));
    } catch (x) { if (x.name === 'ConditionalCheckFailedException') return; throw x; }   // an older list that came late
    const now = await list('phone'), want = Object.entries(e.phones).filter(([id, a]) => okId(id) && /^[\w-]{43}$/.test(a)).slice(0, 8);
    for (const p of now) if (!want.some(([id]) => id === p.sk)) { await drop('phone', p.sk); for (const m of await list('down#' + p.sk)) await drop(m.pk, m.sk); }
    for (const [id, auth] of want) { const had = now.find(p => p.sk === id); if (had?.auth !== auth) await put({ pk: 'phone', sk: id, auth }); }
    for (const m of live(await list('up'))) if (want.some(([id]) => id === m.id)) await toBoard({ t: 'msg', id: m.id, n: m.n, c: m.c }); else await drop('up', m.sk);
  } else if (e.t === 'ok' && okId(e.id) && okN(e.n)) {
    await drop('up', order(e.n) + '#' + e.id);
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
  const before = (await iot.send(new ListTargetsForPolicyCommand({ policyName: POLICY }))).targets || [];
  await iot.send(new AttachPolicyCommand({ policyName: POLICY, target: made.certificateArn }));
  for (const old of before) await remove(old);                                        // one board at a time
  await drop('meta', 'board');
  return [200, { cert: made.certificatePem, host: await host(), page: PAGE }];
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
    return [200, { said: all.filter(m => !got.includes(m.n)).slice(0, 50).map(({ n, c }) => ({ n, c })), waiting: live(await list('up')).filter(m => m.id === phone.sk).length, push: !!phone.sub }];
  },
  async push(phone, { sub }) {                                                        // where its notifications go
    if (!okSub(sub)) return [400];
    await db.send(new UpdateCommand({ TableName: TABLE, Key: { pk: 'phone', sk: phone.sk }, UpdateExpression: 'SET #s = :s', ConditionExpression: 'attribute_exists(pk)', ExpressionAttributeNames: { '#s': 'sub' }, ExpressionAttributeValues: { ':s': { endpoint: sub.endpoint, p256dh: sub.p256dh, auth: sub.auth } } }));
    return [200, {}];
  },
  async leave(phone) {                                                                 // this phone removes itself
    await drop('phone', phone.sk);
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
