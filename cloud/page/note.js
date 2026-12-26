// Typed messages, for the page from anywhere and the one on the desk screen's own Wi-Fi.
// The screen knows English letters and the emoji in PICTURES. The rest is sent too, but shows as an empty box there, and this says so before sending.
const NOTE_BYTES = 160;
function tidy(s) {
  s = s.normalize('NFKD').replace(/([A-Za-z])\p{M}+/gu, '$1').replace(/[\u2018\u2019\u201A\u2032]/g, "'").replace(/[\u201C\u201D\u201E\u2033]/g, '"').replace(/[\u2010-\u2015\u2212]/g, '-').replace(/\u2022/g, '*')
    .replace(/(\p{Extended_Pictographic}\uFE0F?\p{Emoji_Modifier}?)(\u200D\p{Extended_Pictographic}\uFE0F?\p{Emoji_Modifier}?|\u200D[\u2640\u2642]\uFE0F?)+/gu, '$1').replace(/[\uFE0E\uFE0F\u200B-\u200F\u2060-\u206F]|\p{Emoji_Modifier}/gu, '').replace(/[\s\p{Cc}]+/gu, ' ').trim();
  return { words: s, odd: [...new Set([...s].filter(c => (c < ' ' || c > '~') && !PICTURES.includes(c)))], over: new TextEncoder().encode(s).length - NOTE_BYTES };
}
const inColour = s => s.replace(/(\p{Extended_Pictographic})(?!\uFE0F)/gu, '$1\uFE0F');      // else a phone may draw a black heart
// send(words, coded) gives true when it went.
function noteForm(form, send) {
  const box = form.querySelector('input'), go = form.querySelector('button'), hint = form.querySelector('p');
  const see = () => { const t = tidy(box.value); go.disabled = !t.words || t.over > 0; hint.textContent = t.over > 0 ? 'Too long for the desk screen. Please make it a bit shorter.' : t.odd.length ? 'The desk screen cannot show ' + t.odd.slice(0, 6).join(' ') + ' and puts an empty box there.' : ''; return t; };
  box.addEventListener('input', see); see();
  form.addEventListener('submit', async e => { e.preventDefault(); const was = box.value, t = see(); if (go.disabled) return; go.disabled = true; if (await send(t.words, encodeURIComponent(t.words)) && box.value === was) box.value = ''; see(); });
}
