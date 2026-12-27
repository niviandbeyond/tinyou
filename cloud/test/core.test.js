// Without add-ons: the post office knows nothing of Spotify, and forgets a sign-in that is still there.
//   PAGE=/tmp/core node test/core.test.js /tmp/core.yaml          first: PAGE=/tmp/core SAMPLE=1 python3 build.py /tmp/core.yaml
const crypto = require('crypto'), { PAGE } = process.env, fs = require('fs'), path = require('path'), Module = require('module');
let bad = 0, checks = 0; const ok = (x, what) => { checks++; if (!x) { bad++; console.log('FAILED ' + what); } };
const rows = new Map(), key = k => k.pk + '\n' + k.sk, out = [];
const DO = { Get: i => ({ Item: rows.get(key(i.Key)) }), Put: i => { rows.set(key(i.Item), i.Item); return {}; }, Delete: i => { rows.delete(key(i.Key)); return {}; }, Update: () => ({}), Query: i => ({ Items: [...rows.values()].filter(r => r.pk === i.ExpressionAttributeValues[':p']) }), Publish: i => { out.push(JSON.parse(i.payload.toString())); return {}; }, DescribeEndpoint: () => ({ endpointAddress: 'x' }) };
const client = { send: async c => DO[c.what](c.input) }, sdk = new Proxy({}, { get: (_, n) => n === 'DynamoDBDocumentClient' ? { from: () => client } : n.endsWith('Command') ? class { constructor(i) { this.what = n.slice(0, -7); this.input = i; } } : class { constructor() { return client; } } });
const load = Module._load; Module._load = (n, ...a) => n.startsWith('@aws-sdk/') ? sdk : load(n, ...a);
Object.assign(process.env, { TABLE: 't', POLICY: 'p', PUSH_KEY: 'k', PAGE: 'https://main.example.amplifyapp.com' });
let asked = 0; global.fetch = async () => { asked++; return { status: 500 }; };
(async () => {
  const post = require(path.resolve(PAGE, '_post.js')), id = 'abcdefgh', token = 'T'.repeat(43), auth = crypto.createHash('sha256').update(token).digest('base64url');
  rows.set('phone\n' + id, { pk: 'phone', sk: id, auth });
  const phone = async body => (await post.handler({ requestContext: { http: { method: 'POST' } }, rawPath: '/song', headers: { 'x-id': id, 'x-token': token }, body: JSON.stringify(body) })).statusCode;
  ok(await phone({ v: Date.now(), c: 'c'.repeat(60) }) === 404, 'no sign-in is taken'); ok(![...rows.keys()].some(k => /song/.test(k)), 'or kept'); ok(await phone({ off: 1 }) === 200, 'ending one always works');
  rows.set('meta\nsong', { pk: 'meta', sk: 'song', id, v: 1, c: 'old' });
  process.env.SIDE = 'board';
  await post.handler({ t: 'song?', id, k: 'k'.repeat(43) }); ok(!asked && !out.length, 'the board gets no answer, and Spotify is not asked');
  await post.handler({ t: 'hi', at: Date.now(), phones: { [id]: auth } }); ok(!rows.has('meta\nsong') && rows.has('phone\n' + id), 'an old sign-in goes, the phone stays');
  const yaml = fs.readFileSync(process.argv[2], 'utf8'), policy = yaml.match(/connect-src[^;]*/)[0]; ok(!/spotify|MUSIC/.test(policy) && /\$\{Api\}$/.test(policy), policy); ok(!/smallCover\(jpg/.test(yaml), 'no code for covers');
  console.log(`${checks} checks, ${bad} failed`); process.exit(bad ? 1 : 0);
})().catch(e => { console.log('FAILED', e); process.exit(1); });
