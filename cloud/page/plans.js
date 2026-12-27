// Plans: the reminders that the phones and the desk screen share, and the festivals and dates that the desk screen knows.
// One entry as text, the same as in board/Tinyou/src/tinypeople/Diary.h:  v=1&d=20814&m=600&r=0&k=0&by=Name&t=Buy%20milk
const $ = i => document.getElementById(i), DAY = 864e5, today = () => { const d = new Date(); return Math.floor(Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()) / DAY); };
const show = (d, how) => new Date(d * DAY).toLocaleDateString([], { timeZone: 'UTC', ...how }), clock = m => new Date(m * 6e4).toLocaleTimeString([], { timeZone: 'UTC', hour: 'numeric', minute: '2-digit' });
const SOON = 14, WORDS_MOST = 58, QUICK = [['💊 Medicine', 0], ['💧 Drink water', 0], ['🍱 Lunch', 0], ['🛒 Shopping', 0], ['📞 Call home', 0], ['💐 Date night', 0], ['🎂 Birthday', 2], ['💍 Anniversary', 2]];

function readDay({ id, v }, words) {
  const f = new URLSearchParams(words), n = k => +f.get(k) || 0, t = f.get('t');
  return { id, v, d: n('d'), m: n('m'), r: n('r'), k: n('k'), off: n('o'), by: (f.get('by') || '').split('~')[0], t: t || '', gone: f.get('x') === '1' || !t };
}
const writeDay = e => e.gone ? 'v=1&x=1' : `v=1&d=${e.d}&m=${e.m}&r=${e.r}&k=${e.k}&by=${encodeURIComponent(e.by.slice(0, 7) + '~' + me.id)}&t=${encodeURIComponent(e.t)}`;
const fixed = e => e.id.startsWith('coming');                 // from the desk screen's own settings
function isOn(e, day) {
  if (day < e.d) return false;
  if (e.r === 1) return (day - e.d) % 7 === 0;
  if (!e.r || day === e.d) return day === e.d;
  const a = new Date(e.d * DAY), b = new Date(day * DAY), leap = new Date(Date.UTC(b.getUTCFullYear(), 1, 29)).getUTCMonth() === 1;
  return a.getUTCMonth() === b.getUTCMonth() && (a.getUTCMonth() === 1 && a.getUTCDate() === 29 && !leap ? 28 : a.getUTCDate()) === b.getUTCDate();
}

let days = [], month = 0, chosen = 0, editing = null, syncing = false, askedKey = false, seen = '';
const getDays = () => ask('me', 'readonly', s => s.get('days')).then(d => d || []), putDays = () => ask('me', 'readwrite', s => s.put(days, 'days'));

// What changed here goes first, then the whole calendar comes back. A change waits here while the phone is offline.
async function syncDays() {
  if (!me || !me.last || syncing) return;
  if (!me.cal) { $('ds').textContent = 'Waiting for the desk screen. Until then, reminders stay on this phone.'; if (!askedKey) { askedKey = true; await send('hello'); } return; }      // added before the calendar was shared: the board says hello again, with the key
  syncing = true; let full = false, late = false;
  try {
    for (let wait = days.filter(e => e.wait); ; wait = wait.slice(5)) {
      const put = await Promise.all(wait.slice(0, 5).map(async e => ({ id: e.id, v: e.v, c: await lockDay(me.cal, e.id, e.v, writeDay(e)), ...((e.gone || (!e.r && e.k)) && { old: 1 }) }))), r = await call('cal', { put });
      if (r.status === 400 && put.length && !late && wait.some(e => e.v > Date.now() + DAY * .9)) { late = true; for (const e of days) if (e.wait && e.v > Date.now() + DAY * .9) e.v = Date.now(); await putDays(); wait = [...Array(5), ...days.filter(e => e.wait)]; continue; }      // made while this phone's clock was far ahead
      if (r.status === 400 && put.length) { $('ds').textContent = 'Not sent. Are the date and time on this phone right?'; return; }
      if (!r.ok) throw 0;
      const all = await r.json(); full ||= !!all.full;
      if (wait.length > 5) continue;
      const got = []; let odd = false;
      for (const x of all.cal) try { got.push(readDay(x, await unlockDay(me.cal, x.id, x.v, x.c))); } catch { odd = true; }
      if (odd && !got.length && !askedKey) { askedKey = true; await send('hello'); }                // the board has a new key
      const mine = days.filter(e => e.wait && !got.some(g => g.id === e.id && g.v >= e.v));      // changed again while this was on its way
      days = [...got.filter(g => !mine.some(e => e.id === g.id)), ...mine]; await putDays(); $('ds').textContent = full ? 'The list is full. Remove something first.' : ''; drawDays();
      return;
    }
  } catch { $('ds').textContent = days.some(e => e.wait) ? 'Not sent yet. It goes when this phone is online.' : 'No answer. Check the internet'; } finally { syncing = false; }
}
async function change(e) { e.v = Math.max(Date.now(), (e.v || 0) + 1); e.wait = true; e.by = (me.who === 'him' ? me.him : me.her) || ''; days = [...days.filter(x => x.id !== e.id), e]; await putDays(); drawDays(true); await syncDays(); }

function drawDays(force) {
  const now = today(), sum = JSON.stringify([days, month, chosen, now]);
  if (sum === seen && !force) return;
  seen = sum;
  const d = new Date(), first = Math.floor(Date.UTC(d.getFullYear(), d.getMonth() + month, 1) / DAY), start = first - (new Date(first * DAY).getUTCDay() + 6) % 7, own = days.filter(e => !e.gone);
  $('mn').textContent = show(first, { month: 'long', year: 'numeric' }); $('grid').textContent = '';
  for (let i = 0; i < 7; i++) { const s = document.createElement('span'); s.textContent = show(start + i, { weekday: 'short' }); $('grid').append(s); }
  for (let i = start; i < first + 31 && (i < first + 28 || new Date(i * DAY).getUTCMonth() === new Date(first * DAY).getUTCMonth() || (i - start) % 7); i++) {
    const b = document.createElement('button'), at = new Date(i * DAY), what = own.filter(e => isOn(e, i));
    b.textContent = at.getUTCDate(); b.className = [i < first || at.getUTCMonth() !== new Date(first * DAY).getUTCMonth() ? 'off' : '', i === now ? 'now' : '', what.length ? 'dot' : ''].join(' '); b.setAttribute('aria-pressed', i === chosen);
    b.setAttribute('aria-label', show(i, { weekday: 'long', day: 'numeric', month: 'long' }) + (what.length ? ', ' + what.length + ' planned' : '')); b.addEventListener('click', () => { chosen = chosen === i ? 0 : i; drawDays(); }); $('grid').append(b);
  }
  const rows = [];
  for (let i = chosen || now; i <= (chosen || now + SOON); i++) for (const e of own) if (isOn(e, i)) rows.push([i, e]);
  if (!chosen) for (const e of own) if (!e.r && !e.k && !fixed(e) && e.d < now) rows.push([e.d, e]);      // not finished in time
  rows.sort((a, b) => a[0] - b[0] || (fixed(a[1]) ? -1 : a[1].m) - (fixed(b[1]) ? -1 : b[1].m));
  $('lt').textContent = chosen ? show(chosen, { weekday: 'long', day: 'numeric', month: 'long' }) : 'The next two weeks'; $('list').textContent = '';
  for (const [i, e] of rows) {
    const p = document.createElement('div'), s = document.createElement(fixed(e) ? 'div' : 'button'), b = document.createElement('b'), w = document.createElement('small'), did = !!e.k && (!e.r || e.k >= i);
    s.className = 'say'; b.textContent = inColour(e.t); w.textContent = [chosen ? '' : i === now ? 'Today' : i === now + 1 ? 'Tomorrow' : i < now ? 'Late, ' + show(i, { day: 'numeric', month: 'short' }) : show(i, { weekday: 'short', day: 'numeric', month: 'short' }), fixed(e) ? e.off ? 'Public holiday' : '' : clock(e.m), ['', 'every week', 'every year'][e.r], did && e.by ? 'finished by ' + e.by : ''].filter(Boolean).join(', '); s.append(b, w);
    if (!fixed(e)) {
      const t = document.createElement('button'); t.className = 'tick'; t.setAttribute('aria-label', (did ? 'Not finished after all: ' : 'Finish: ') + e.t); t.disabled = e.r && i > now && !did; if (did) p.className = 'did';
      t.addEventListener('click', () => { if (!did) heart(); change({ ...e, k: did ? 0 : now }); }); s.addEventListener('click', () => openDay(e)); p.append(t);
    }
    p.append(s); $('list').append(p);
  }
  if (!rows.length) { const p = document.createElement('p'); p.textContent = 'Nothing planned.'; $('list').append(p); }
}

function openDay(e) {
  editing = e || null; const at = new Date(), soon = Math.ceil((at.getHours() * 60 + at.getMinutes() + 30) / 30) * 30, t = e || { t: '', d: chosen >= today() ? chosen : today() + (soon > 1410 ? 1 : 0), m: soon > 1410 ? 540 : soon, r: 0 };
  $('et').textContent = e ? 'Change reminder' : 'New reminder'; $('ex').value = t.t; $('ed').value = new Date(t.d * DAY).toISOString().slice(0, 10); $('em').value = String(Math.floor(t.m / 60)).padStart(2, '0') + ':' + String(t.m % 60).padStart(2, '0'); $('er').value = t.r; $('ee').textContent = ''; $('ek').hidden = !e; delete $('ek').dataset.sure; $('ek').textContent = 'Remove this reminder'; $('quick').hidden = !!e;
  $('days').hidden = true; $('edit').hidden = false; $('tabs').hidden = true;
}
const closeDay = () => { editing = null; $('edit').hidden = true; steps(); };
$('edit').addEventListener('submit', async ev => {
  ev.preventDefault(); const { words, odd } = tidy($('ex').value), d = Date.parse($('ed').value + 'T00:00Z') / DAY, [h, m] = $('em').value.split(':').map(Number), r = +$('er').value, at = new Date();
  $('ee').textContent = !words ? 'Write what it is for.' : new TextEncoder().encode(words).length > WORDS_MOST ? 'Too long for the desk screen. Please make it a bit shorter.' : !(d > 0 && d < 65536) || !(h * 60 + m < 1440) ? 'Choose a day and a time.' : !r && !(editing && d === editing.d && h * 60 + m === editing.m) && (d < today() || (d === today() && h * 60 + m <= at.getHours() * 60 + at.getMinutes())) ? 'That time is over.' : '';
  if ($('ee').textContent) return;
  const e = { id: editing?.id || [...crypto.getRandomValues(new Uint8Array(8))].map(x => 'abcdefghijklmnopqrstuvwxyz234567'[x & 31]).join(''), v: editing?.v, d, m: h * 60 + m, r, k: 0, t: words };
  closeDay(); chosen = 0; await change(e); if (odd.length) $('ds').textContent = 'The desk screen cannot show ' + odd.slice(0, 6).join(' ') + ' and puts an empty box there.';
});
$('ec').addEventListener('click', closeDay);
$('ek').addEventListener('click', () => { const b = $('ek'); if (!b.dataset.sure) { b.dataset.sure = 1; b.textContent = 'Tap again to remove it for both of you'; return; } const e = editing; closeDay(); change({ ...e, gone: true }); });
$('new').addEventListener('click', () => openDay());
$('mb').addEventListener('click', () => { month--; drawDays(); }); $('ma').addEventListener('click', () => { month++; drawDays(); });
for (const [t, r] of QUICK) { const b = document.createElement('button'); b.type = 'button'; b.textContent = t; b.addEventListener('click', () => { $('ex').value = t; $('er').value = r; }); $('quick').append(b); }
