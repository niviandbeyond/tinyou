// Shows a notification when something comes from the desk. It is unlocked here, on the phone.
importScripts('keys.js', 'words.js');
self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(clients.claim()));
self.addEventListener('push', e => e.waitUntil((async () => {
  let title = 'Tinyou', body = 'Something is waiting for you', tag = 'tinyou';
  try {
    const m = e.data.json(), me = await getMe();
    if (me && m.id === me.id) {
      const got = await receive(me, m), now = await getMe();
      const w = got && WORDS.say[got.say]; tag = 'd' + m.n;
      if (now.him) title = now.him;
      if (got && NEWS[got.say]) { title = 'Tinyou'; body = got.say === 'due' ? '⏰ ' + got.t : got.t; }
      else if (w) body = got.t || w[0] + ' ' + w[1];
      else if (got && got.say === 'hello') body = 'You two are connected';
    }
  } catch { }
  await self.registration.showNotification(title, { body, tag, icon: 'icon-192.png', data: 1 });      // iOS expects one for every push
  for (const c of await clients.matchAll({ type: 'window' })) c.postMessage('look');
})()));
self.addEventListener('notificationclick', e => { e.notification.close(); e.waitUntil((async () => { const [c] = await clients.matchAll({ type: 'window' }); return c ? c.focus() : clients.openWindow('./'); })()); });
