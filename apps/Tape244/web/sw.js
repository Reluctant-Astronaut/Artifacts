// Tape-244 works without a connection: everything it is made of is kept on the phone.
// The page and its code are fetched fresh when there is a connection (so updates arrive), the pictures are kept.
const CACHE = 'tape244-BUILD_STAMP';
self.addEventListener('install', (e) => { self.skipWaiting(); });
self.addEventListener('activate', (e) => {
  e.waitUntil(caches.keys().then((ks) => Promise.all(ks.filter((k) => k !== CACHE).map((k) => caches.delete(k)))).then(() => self.clients.claim()));
});
self.addEventListener('fetch', (e) => {
  const url = new URL(e.request.url);
  if (e.request.method !== 'GET' || url.origin !== location.origin) return;
  if (url.pathname.endsWith('.mp4')) return;   // (Safari plays video by ranges: straight from the network)
  const isAsset = url.pathname.includes('/assets/');
  e.respondWith((async () => {
    const cache = await caches.open(CACHE);
    if (isAsset) {
      const hit = await cache.match(e.request);
      if (hit) return hit;
    }
    // the network first (so updates arrive), but not for long: a slow or half-there connection (a ferry, a forest)
    // would leave the screen black. After three seconds what is kept on the phone is used, and the network's
    // answer, when it comes, is kept for next time
    const net = fetch(e.request).then((r) => { if (r.ok) cache.put(e.request, r.clone()); return r; });
    const kept = () => cache.match(e.request, { ignoreSearch: !isAsset });
    try {
      const r = await Promise.race([net, new Promise((res) => setTimeout(() => res(null), isAsset ? 8000 : 3000))]);
      if (r) return r;
      const hit = await kept();
      if (hit) { e.waitUntil(net.catch(() => {})); return hit; }
      return await net;
    } catch (err) {
      const hit = await kept();
      if (hit) return hit;
      throw err;
    }
  })());
});
