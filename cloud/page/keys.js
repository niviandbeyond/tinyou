// The phone's side of the locks. Used by the page and by the notification worker. The same rules are in board/Tinyou/src/tinypeople/Lock.cpp.
//   code on the board's screen:  tinyou:<id>.<32 random bytes>
//   from those bytes (HKDF-SHA256): "tinyou up" locks what the phone sends, "tinyou down" what the board sends, "tinyou auth" shows the post office who asks
//   AES-256-GCM; nonce = 4 zero bytes + the message number as 8 bytes; the id, number and direction are locked in as well
const text = s => new TextEncoder().encode(s), to64 = b => btoa(String.fromCharCode(...new Uint8Array(b))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=/g, ''),
  from64 = s => Uint8Array.from(atob(s.replace(/-/g, '+').replace(/_/g, '/')), c => c.charCodeAt(0));

const NEWS = { due: ['⏰', 'Reminder'], done: ['✅', 'Finished'] };           // what the board tells about the calendar

async function keysFrom(code) {
  const m = /^tinyou:([a-z2-9]{8})\.([\w-]{43})$/.exec(code);
  if (!m) return null;
  const root = await crypto.subtle.importKey('raw', from64(m[2]), 'HKDF', false, ['deriveKey', 'deriveBits']), rule = info => ({ name: 'HKDF', hash: 'SHA-256', salt: new Uint8Array(0), info: text(info) }), aes = { name: 'AES-GCM', length: 256 };
  return {
    id: m[1], up: await crypto.subtle.deriveKey(rule('tinyou up'), root, aes, false, ['encrypt']), down: await crypto.subtle.deriveKey(rule('tinyou down'), root, aes, false, ['decrypt']),
    token: to64(await crypto.subtle.deriveBits(rule('tinyou auth'), root, 256)), last: 0, him: '', her: '',
  };
}
function how(id, n, way) { const iv = new Uint8Array(12); new DataView(iv.buffer).setBigUint64(4, BigInt(n)); return { name: 'AES-GCM', iv, additionalData: text(`tinyou|${id}|${n}|${way}`) }; }
const lock = async (me, n, words) => to64(await crypto.subtle.encrypt(how(me.id, n, 'up'), me.up, text(words)));
const unlock = async (me, n, c) => new TextDecoder().decode(await crypto.subtle.decrypt(how(me.id, n, 'down'), me.down, from64(c)));

// The calendar has one key for everybody who was added. It comes from the board, locked, with its hello.
const calKey = k => crypto.subtle.importKey('raw', from64(k), 'AES-GCM', false, ['encrypt', 'decrypt']), calWith = (id, v) => text(`tinyou|cal|${id}|${v}`);
const lockDay = async (key, id, v, words) => { const iv = crypto.getRandomValues(new Uint8Array(12)), b = new Uint8Array(await crypto.subtle.encrypt({ name: 'AES-GCM', iv, additionalData: calWith(id, v) }, key, text(words))), all = new Uint8Array(12 + b.length); all.set(iv); all.set(b, 12); return to64(all); };
const unlockDay = async (key, id, v, c) => { const b = from64(c); return new TextDecoder().decode(await crypto.subtle.decrypt({ name: 'AES-GCM', iv: b.subarray(0, 12), additionalData: calWith(id, v) }, key, b.subarray(12))); };

// What the phone keeps: `me` (its keys, which can be used but not read out) and `log` (the conversation).
const store = new Promise((ok, no) => { const r = indexedDB.open('tinyou', 1); r.onupgradeneeded = () => { r.result.createObjectStore('me'); r.result.createObjectStore('log', { keyPath: 'key' }); }; r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); });
const ask = async (where, mode, f) => { const t = (await store).transaction(where, mode), r = f(t.objectStore(where)); return new Promise((ok, no) => { t.oncomplete = () => ok(r?.result); t.onerror = t.onabort = () => no(t.error); }); };
const getMe = () => ask('me', 'readonly', s => s.get('me')), setMe = me => ask('me', 'readwrite', s => s.put(me, 'me'));
const getLog = () => ask('log', 'readonly', s => s.getAll()).then(l => l.sort((a, b) => a.n - b.n));
const forget = async () => { await ask('me', 'readwrite', s => s.clear()); await ask('log', 'readwrite', s => s.clear()); };

// A number for the next message: always higher than the last one, so no two messages are ever locked alike.
async function nextNumber() { let n; await ask('me', 'readwrite', s => { const r = s.get('me'); r.onsuccess = () => { const me = r.result; n = me.last = Math.max(me.last + 1, Date.now()); s.put(me, 'me'); }; }); return n; }

// Opens a message from the board and writes it down once. Returns it, or null when it was already there.
async function receive(me, { n, c }) {
  const f = new URLSearchParams(await unlock(me, n, c)), m = { key: 'd' + n, n, say: f.get('say') || '', ...(f.get('t') && { t: f.get('t').slice(0, 300) }) };
  if (f.get('k')) { const cal = await calKey(f.get('k')); await ask('me', 'readwrite', s => { const r = s.get('me'); r.onsuccess = () => r.result && s.put({ ...r.result, cal }, 'me'); }); }
  if (f.get('by') && (f.get('by') !== me.him || f.get('her') !== me.her)) await ask('me', 'readwrite', s => { const r = s.get('me'); r.onsuccess = () => s.put({ ...r.result, him: f.get('by').slice(0, 20), her: (f.get('her') || '').slice(0, 20) }, 'me'); });
  let fresh = true;
  await ask('log', 'readwrite', s => { const r = s.get(m.key); r.onsuccess = () => { if (r.result) fresh = false; else s.put(m); }; });
  return fresh ? { ...m, by: f.get('by') || '' } : null;
}
