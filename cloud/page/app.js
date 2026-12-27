const pause = ms => new Promise(r => setTimeout(r, ms));
let me, tab = 1, got = [], note = 0, busy = false, shown = '', loud = false, ringing = false, daysAt = 0;
const brief = s => { $('s').textContent = s; note = Date.now() + 3000; };
const heart = () => { const h = $('h'); h.classList.remove('go2'); void h.offsetWidth; h.classList.add('go2'); };
const call = (what, body) => fetch(TINYOU.api + what, { method: 'POST', headers: { 'content-type': 'application/json', 'x-id': me.id, 'x-token': me.token }, body: JSON.stringify(body), signal: AbortSignal.timeout(12000) });
const onHome = matchMedia('(display-mode: standalone)').matches || navigator.standalone, apple = /iPhone|iPad/.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);

function steps() {                                          // which parts to show
  const can = 'PushManager' in window && Notification.permission !== 'granted', later = localStorage.getItem('later'), set = !!me && $('more').getAttribute('aria-expanded') === 'true';
  if (!me && lost) { for (const i of ['add', 'pair']) $(i).hidden = true; $('away').hidden = false; $('m').classList.add('setup'); return; }
  $('add').hidden = onHome || !apple || !!me;
  $('pair').hidden = !!me || !$('add').hidden;
  $('bell').hidden = !me || !can || !!later || set;
  $('set').hidden = !set;
  const ready = !!me && !set && $('bell').hidden, who = ready && !!me.her && !me.who; if (!$('edit').hidden && !ready) $('edit').hidden = true;
  $('who').hidden = !who; $('tabs').hidden = !ready || who || me.who === 'him' || !$('edit').hidden;
  $('talk').hidden = !ready || who || tab === 2 || me.who === 'him' || !$('edit').hidden; $('days').hidden = !ready || who || !(tab === 2 || me.who === 'him') || !$('edit').hidden;
  for (const [i, n] of [['t1', 1], ['t2', 2]]) if (tab === n) $(i).setAttribute('aria-current', 'page'); else $(i).removeAttribute('aria-current');
  for (const [i, a, b, w] of [['wher', me?.her, me?.him, 'I send messages to the desk screen, where ' + me?.him + ' answers.'], ['whim', me?.him, me?.her, 'The desk screen is mine. This phone shows our plans and tells me when something is finished.']]) { $(i).textContent = a || ''; const s = document.createElement('span'); s.textContent = w; $(i).append(s); }
  $('iam').textContent = me?.who ? 'This is ' + me[me.who] + '’s phone.' : ''; $('swap').hidden = !me?.who;
  $('more').hidden = !me; drawSong();
  $('m').classList.toggle('setup', !me || !$('bell').hidden || !$('who').hidden);
  $('on2').hidden = !can;
  $('ring').textContent = can ? 'Notifications are off.' : 'PushManager' in window ? 'Notifications are on.' : '';
  $('t').textContent = me?.her ? 'Little ' + me.her : 'Tinyou';
}

async function send(id, label, t, coded) {
  try {
    const n = await nextNumber(), r = await call('send', { n, c: await lock(me, n, 'v=1&do=' + id + (coded ? '&t=' + coded : '')) });
    if (r.status === 429) return brief('A lot is waiting already. Please try later.');
    if (!r.ok) throw 0;
    if (id !== 'hello' && id !== 'song') { await ask('log', 'readwrite', s => s.put({ key: 'u' + n, n, act: id, ...(t && { t }) })); brief('Sent: ' + label); await draw(); }
    return true;
  } catch { brief('That did not go. Is this phone online?'); }
}

const say = id => WORDS.say[id] || NEWS[id], act = id => ACTIONS_ALL[id], ACTIONS_ALL = Object.fromEntries([...WORDS.actions, ...Object.entries(WORDS.act).map(([k, v]) => [k, ...v])].map(([k, e, l]) => [k, [e, l]]));
async function draw() {
  const log = (await getLog()).filter(m => m.act ? act(m.act) : say(m.say)).slice(-30), sum = log.map(m => m.key).join() + me.him;
  if (sum === shown) return;
  shown = sum; $('log').textContent = $('ans').textContent = '';
  let day = 0;
  for (const m of log) {
    if (m.n - day > 36e5) { const t = document.createElement('time'), d = new Date(m.n); t.textContent = d.toLocaleString([], { weekday: new Date().toDateString() === d.toDateString() ? undefined : 'short', hour: 'numeric', minute: '2-digit' }); $('log').append(t); }
    day = m.n;
    const p = document.createElement('p'), [e, w] = m.act ? act(m.act) : say(m.say); p.className = m.act ? 'u' : 'd'; p.textContent = m.t ? (m.say === 'due' ? e + ' ' : '') + inColour(m.t) : e + ' ' + w; $('log').append(p);
  }
  const last = log[log.length - 1];
  if (last && !last.act) for (const a of say(last.say)[2] || []) if (act(a)) { const b = document.createElement('button'), [e, l] = act(a); b.textContent = e + ' ' + l; b.addEventListener('click', () => send(a, l)); $('ans').append(b); }
  $('log').scrollTop = 1e6;                                 // after the answers, which take some of its height
}

async function look() {
  if (!me || busy) return;
  busy = true;
  try {
    const r = await call('inbox', { got });
    if (r.status === 401) {                                 // removed on the desk screen, or not known there yet
      if (Date.now() - (me.since || 0) > 240000) { await forget(); me = null; days = []; sharing = false; mySong = {}; shown = ''; $('more').setAttribute('aria-expanded', false); steps(); $('s').textContent = $('pe').textContent = 'This phone was removed on the desk screen. Scan a new code to add it again.'; } else $('s').textContent = 'Waiting for the desk screen...';
      return;
    }
    if (!r.ok) throw 0;
    const s = await r.json(), done = []; let fresh = false;
    for (const m of s.said) { try { const x = await receive(me, m); fresh ||= !!x && x.say !== 'hello'; } catch (x) { if (x.name !== 'OperationError') continue; } done.push(m.n); }        // one that does not open is thrown away
    got = done; me = await getMe(); if ('song' in s) { sharing = s.song === 1 || s.song === 3; songState = s.song; } steps(); await draw();
    if (fresh && loud) heart(); loud = true; if (fresh || Date.now() - daysAt > 30000) { daysAt = Date.now(); syncDays(); }
    if (Date.now() > note) $('s').textContent = s.waiting ? 'Kept until the desk screen is back online' : 'Everything has arrived';
    if (!s.push && 'PushManager' in window && Notification.permission === 'granted' && !ringing) { ringing = true; bell().catch(() => { }).finally(() => { ringing = false; }); }          // never holds up the messages
  } catch { $('s').textContent = navigator.onLine ? 'No answer. Check the internet' : 'This phone is offline'; } finally { busy = false; }
}

async function bell() {
  const w = await navigator.serviceWorker.ready, sub = (await w.pushManager.getSubscription() || await w.pushManager.subscribe({ userVisibleOnly: true, applicationServerKey: TINYOU.push })).toJSON();
  await call('push', { sub: { endpoint: sub.endpoint, ...sub.keys } });
}
for (const [i, w] of [['wher', 'her'], ['whim', 'him']]) $(i).addEventListener('click', async () => { await ask('me', 'readwrite', s => { const r = s.get('me'); r.onsuccess = () => s.put({ ...r.result, who: w }, 'me'); }); me = await getMe(); steps(); drawDays(true); $('log').scrollTop = 1e6; });
$('swap').addEventListener('click', async () => { await ask('me', 'readwrite', s => { const r = s.get('me'); r.onsuccess = () => s.put({ ...r.result, who: '' }, 'me'); }); me = await getMe(); $('more').setAttribute('aria-expanded', false); steps(); });
for (const [i, n] of [['t1', 1], ['t2', 2]]) $(i).addEventListener('click', () => { tab = n; steps(); if (n === 2) { drawDays(true); syncDays(); } $('log').scrollTop = 1e6; });
$('skip').addEventListener('click', () => { localStorage.setItem('later', '1'); steps(); $('log').scrollTop = 1e6; });
for (const i of ['more', 'back']) $(i).addEventListener('click', () => { $('more').setAttribute('aria-expanded', $('set').hidden); steps(); $('log').scrollTop = 1e6; });
for (const [i, e] of [['on', 'be'], ['on2', 'ring']]) $(i).addEventListener('click', async () => { try { if (await Notification.requestPermission() !== 'granted') { $(e).textContent = 'Notifications are off. You can allow them in Settings, under Notifications, Tinyou.'; return; } await bell(); steps(); } catch { $(e).textContent = 'That did not work. Please try again.'; } });

async function pairWith(code) {
  const k = await keysFrom(code);
  if (!k) return false;
  me = { ...k, since: Date.now() }; await setMe(me); steps(); $('s').textContent = 'Connecting...';
  for (let i = 0; i < 20 && !(await send('hello')); i++) { $('s').textContent = 'Waiting for the desk screen...'; await pause(1500); }
  note = 0; navigator.storage?.persist?.(); await look();
  return true;
}
$('scan').addEventListener('click', async () => {
  $('pe').textContent = ''; let cam;
  try { cam = await navigator.mediaDevices.getUserMedia({ video: { facingMode: 'environment', width: { ideal: 1280 } } }); } catch { $('pe').textContent = 'Tinyou needs the camera for this. Please allow it and try again.'; return; }
  const v = $('v'), c = document.createElement('canvas'), g = c.getContext('2d', { willReadFrequently: true }); v.srcObject = cam; $('eye').hidden = false; $('m').classList.add('scan'); $('scan').hidden = true; await v.play().catch(() => { });
  for (const end = Date.now() + 120000; Date.now() < end && !me;) {
    if (v.videoWidth) { const k = Math.min(1, 720 / Math.min(v.videoWidth, v.videoHeight)); c.width = v.videoWidth * k; c.height = v.videoHeight * k; g.drawImage(v, 0, 0, c.width, c.height); let t = null; try { t = readQr(g.getImageData(0, 0, c.width, c.height)); } catch { }
      if (t && t.startsWith('tinyou:')) { cam.getTracks().forEach(x => x.stop()); await pairWith(t); } else if (t) $('pe').textContent = t.startsWith('https:') ? 'That is the first code. Tap Next on the desk screen, and scan the one after it.' : 'The desk screen is not connected to AWS yet, so it cannot add this phone.'; }
    await pause(150);
  }
  cam.getTracks().forEach(x => x.stop()); $('eye').hidden = true; $('m').classList.remove('scan'); $('scan').hidden = false;
});
// The keyboard covers the page on an iPhone, so the page takes the height that is left.
const fit = () => { const v = visualViewport, up = innerHeight - v.height > 120; $('m').style.height = up ? v.height + 'px' : ''; $('m').classList.toggle('keys', up); if (up) { scrollTo(0, 0); $('log').scrollTop = 1e6; } };
visualViewport?.addEventListener('resize', fit);
$('out').addEventListener('click', async () => { const b = $('out'); if (!b.dataset.sure) { b.dataset.sure = 1; b.textContent = 'Tap again to remove this phone'; setTimeout(() => { delete b.dataset.sure; b.textContent = 'Remove this phone'; }, 4000); return; } const gone = await call('leave', {}).then(r => r.ok, () => false); if (!gone && sharing) { b.textContent = 'Not removed. Is this phone online?'; return; } await forget(); me = null; sharing = false; mySong = {}; days = []; shown = ''; $('more').setAttribute('aria-expanded', false); steps(); $('s').textContent = ''; });

noteForm($('note'), (t, coded) => send('text', 'your message', t, coded));

(async () => {
  for (const [id, e, l] of WORDS.actions) { const b = document.createElement('button'), s = document.createElement('span'); s.textContent = e; b.append(s, l); b.addEventListener('click', () => { b.classList.add('sent'); setTimeout(() => b.classList.remove('sent'), 500); send(id, l); }); $('b').append(b); }
  if ('serviceWorker' in navigator) { navigator.serviceWorker.register('sw.js'); navigator.serviceWorker.addEventListener('message', () => look()); }
  me = await getMe(); days = await getDays(); await songBack(); steps(); if (me) { await draw(); drawDays(true); }
  document.addEventListener('visibilitychange', () => { if (!document.hidden) { daysAt = 0; look(); } });
  for (; ;) { if (!document.hidden) await look(); await pause(5000); }
})();
