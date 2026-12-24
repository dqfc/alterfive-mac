// GitHub Pages cannot send the headers that shared memory (the game's threads) needs, so this service worker adds them. It also
// keeps what was loaded: songs are not fetched twice, and the game starts without a connection. BUILD is filled in by build-web.sh.
const BUILD = 'dfe3ffa57a0e', CORE = 'af-core-' + BUILD, MUSIC = 'af-music';
self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil((async () => {
  for (const k of await caches.keys()) if (k.startsWith('af-core-') && k !== CORE) await caches.delete(k);
  await self.clients.claim();
})()));
function isolated(r) {
  if (!r || r.status === 0) return r;
  const h = new Headers(r.headers);
  h.set('Cross-Origin-Opener-Policy', 'same-origin'); h.set('Cross-Origin-Embedder-Policy', 'require-corp'); h.set('Cross-Origin-Resource-Policy', 'same-origin');
  return new Response(r.body, { status: r.status, statusText: r.statusText, headers: h });
}
self.addEventListener('fetch', e => {
  const q = e.request, u = new URL(q.url);
  if (q.method !== 'GET' || u.origin !== location.origin || !q.url.startsWith(self.registration.scope)) return;
  const music = u.pathname.includes('/music/'), fresh = u.pathname.endsWith('/latest.txt');
  e.respondWith((async () => {
    const c = await caches.open(music ? MUSIC : CORE);
    if (music) { const hit = await c.match(q.url); if (hit) return isolated(hit); }
    try {
      const r = await fetch(q.url, { cache: fresh ? 'no-store' : 'no-cache', credentials: 'same-origin' });
      if (r.status === 200 && !fresh) { try { await c.put(q.url.split('#')[0], r.clone()); } catch { /* full: play on without */ } }
      return isolated(r);
    } catch (x) { const hit = await c.match(q.url, { ignoreSearch: true }); if (hit) return isolated(hit); throw x; }
  })());
});
