const CACHE_VERSION = 'chrono-v1.5.0';
const ASSETS = [
  './',
  'index.html',
  'manifest.webmanifest',
  'icons/icon-192.png',
  'icons/icon-512.png',
  'flash.html',
  'vendor/esptool-js-0.7.1.bundle.js',
];

self.addEventListener('install', (e) => {
  e.waitUntil((async () => {
    const c = await caches.open(CACHE_VERSION);
    await c.addAll(ASSETS.map(u => new Request(u, { cache: 'reload' })));
  })());
});

self.addEventListener('activate', (e) => {
  e.waitUntil((async () => {
    const names = await caches.keys();
    await Promise.all(names.filter(n => n !== CACHE_VERSION).map(n => caches.delete(n)));
    await self.clients.claim();
  })());
});

self.addEventListener('message', (e) => {
  if (e.data && e.data.type === 'SKIP_WAITING') self.skipWaiting();
});

self.addEventListener('fetch', (e) => {
  const req = e.request;
  if (req.method !== 'GET') return;
  const url = new URL(req.url);
  if (url.origin !== location.origin) return;

  e.respondWith((async () => {
    const cache = await caches.open(CACHE_VERSION);

    if (url.pathname.includes('/fw/')) {
      const init = url.pathname.endsWith('.json') ? { cache: 'no-store' } : undefined;
      try {
        const res = await fetch(req, init);
        if (res && res.ok) cache.put(req, res.clone()).catch(() => {});
        return res;
      } catch (_) {
        const off = await cache.match(req, { ignoreSearch: true });
        return off || new Response('offline', { status: 503, statusText: 'offline' });
      }
    }

    const hit = await cache.match(req, { ignoreSearch: true });
    const fetchAndUpdate = fetch(req).then(res => {
      if (res && res.ok) cache.put(req, res.clone()).catch(() => {});
      return res;
    }).catch(() => null);

    if (hit) { fetchAndUpdate; return hit; }
    const net = await fetchAndUpdate;
    if (net) return net;
    const fallback = await cache.match('index.html');
    return fallback || new Response('offline', { status: 503, statusText: 'offline' });
  })());
});
