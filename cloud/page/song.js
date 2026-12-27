// Her music, for the desk screen: she signs in at Spotify, here on her phone, and sees and ends it here.
// The sign-in is locked with a new key before it leaves the phone. The key goes to the desk screen, the locked sign-in to the post office; neither can use it alone.
const SONG_DAYS = 180, SONG_TRY = 15 * 6e4, home = location.origin + '/', random = n => to64(crypto.getRandomValues(new Uint8Array(n)));
let songState = 0, sharing = false, songNote = '', songBusy = false, lost = '';                              // lost = the sign-in came back to a browser that is not the app
const getSong = () => ask('me', 'readonly', s => s.get('song')), putSong = x => ask('me', 'readwrite', s => s.put(x, 'song'));      // { v, state, at } while signing in, { on } = since when
let mySong = {};

function drawSong() {
  const can = !!SPOTIFY && (me?.who === 'her' || (!!me && sharing)), trying = !!mySong.state && Date.now() - mySong.at < SONG_TRY, left = mySong.on ? Math.ceil(SONG_DAYS - (Date.now() - mySong.on) / DAY) : 0, him = me?.him || 'the desk screen';
  $('song').hidden = !can; $('tune').hidden = !(can && sharing);
  $('ms').textContent = songNote || (sharing ? `On. ${him} sees the title and who sings while you play something.` + (songState === 3 && Date.now() - mySong.on > 12e4 ? ' The desk screen has not asked for it yet. If it is awake, stop and share once more.' : '') + (left < 14 ? ` Spotify asks you to sign in again in ${Math.max(left, 0)} days.` : '')
    : songState === 2 ? 'Spotify refused. Your Spotify account has to be on the list of the app that this uses. Then share once more.' : (mySong.on ? 'It stopped. Turn it on again if you like. ' : '') + `Show ${him} what you are listening to on Spotify: only the song that plays now, and only while you want it.`);
  $('mg').textContent = sharing ? 'Stop sharing' : 'Share my music'; $('mg').disabled = songBusy; $('mp').hidden = sharing || !trying; $('ml').hidden = !sharing;
}

async function songStart() {
  const v = random(48), state = random(16); mySong = { ...mySong, v, state, at: Date.now() }; await putSong(mySong);
  location.href = 'https://accounts.spotify.com/authorize?' + new URLSearchParams({ client_id: SPOTIFY, response_type: 'code', redirect_uri: home, state, scope: 'user-read-currently-playing', code_challenge_method: 'S256', code_challenge: to64(await crypto.subtle.digest('SHA-256', text(v))) });
}

async function songStop() {
  const r = await call('song', { off: 1 }); if (!r.ok) throw 0;
  sharing = false; songState = 0; mySong = {}; await putSong(mySong); await send('song', 'your music', undefined, '-');
}

// What Spotify sent back, as an address. true = it was one of ours.
async function songFrom(address) {
  let q; try { q = new URL(address).searchParams; } catch { return false; }
  if (!mySong.state || Date.now() - mySong.at > SONG_TRY || q.get('state') !== mySong.state) return false;
  const { v } = mySong; mySong = { on: mySong.on }; await putSong(mySong);                    // a sign-in counts once
  if (!q.get('code')) { songNote = 'You did not allow it, so nothing is shared.'; return true; }
  try {
    const r = await fetch('https://accounts.spotify.com/api/token', { method: 'POST', body: new URLSearchParams({ grant_type: 'authorization_code', code: q.get('code'), redirect_uri: home, client_id: SPOTIFY, code_verifier: v }), signal: AbortSignal.timeout(12000) });
    if (!r.ok) throw 0;
    const t = await r.json(), key = random(32), at = Date.now(), k = await calKey(key);
    const c = await lockDay(k, me.id, at, new URLSearchParams({ i: SPOTIFY, r: t.refresh_token, a: t.access_token, x: at + t.expires_in * 1000 }).toString());
    if (!(await call('song', { v: at, c })).ok) throw 0;
    if (!await send('song', 'your music', undefined, key)) { await call('song', { off: 1 }); throw 0; }
    sharing = true; songState = 3; mySong = { on: at }; await putSong(mySong); songNote = '';
  } catch { songNote = 'That did not work. Please try once more.'; }
  return true;
}

async function songBack() {                                                                  // when the page opens
  mySong = await getSong() || {}; sharing = !!mySong.on;                                     // until the post office says otherwise
  const q = new URLSearchParams(location.search); if (!q.has('state') || !(q.has('code') || q.has('error'))) return;
  const address = location.href; history.replaceState(null, '', home); if (me && mySong.state) { steps(); $('s').textContent = 'Turning on your music...'; }
  if (me && await songFrom(address)) { $('more').setAttribute('aria-expanded', true); return; }
  if (!me && q.has('code')) lost = address;
}

$('mg').addEventListener('click', async () => {
  if (songBusy) return; songBusy = true; songNote = ''; drawSong();
  try { if (sharing) await songStop(); else await songStart(); } catch { songNote = 'That did not go. Is this phone online?'; } finally { songBusy = false; drawSong(); }
});
$('mp').addEventListener('click', async () => { let t = ''; try { t = await navigator.clipboard.readText(); } catch { } if (!await songFrom(t.trim())) songNote = 'There is no sign-in to paste. Tap Share my music and try once more.'; else navigator.clipboard.writeText('').catch(() => { }); drawSong(); });
$('copy').addEventListener('click', async () => { try { await navigator.clipboard.writeText(lost); $('copy').textContent = 'Copied. Now open Tinyou'; } catch { $('copy').textContent = 'That did not work'; } });
