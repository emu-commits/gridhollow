// Gridhollow service worker: keeps the whole game on the device, so it starts
// from the home screen with no connection.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//
// tools/finish_web.py fills in VERSION (a hash of the build) and FILES. All
// files of one version are fetched together and served together, so a page never
// mixes an old script with a new game. A new version waits until the page asks
// for it (web/shell.html).
const VERSION = '@VERSION@';
const FILES = ['@FILES@'];
const CACHE = 'gridhollow-' + VERSION;

self.addEventListener('install', (e) => {
  e.waitUntil(caches.open(CACHE).then((c) => c.addAll(FILES.map((f) => new Request(f, { cache: 'reload' })))));
});

self.addEventListener('activate', (e) => {
  e.waitUntil(caches.keys()
    .then((keys) => Promise.all(keys.filter((k) => k.startsWith('gridhollow-') && k !== CACHE).map((k) => caches.delete(k))))
    .then(() => self.clients.claim()));
});

self.addEventListener('message', (e) => { if (e.data === 'load') self.skipWaiting(); });

self.addEventListener('fetch', (e) => {
  const url = new URL(e.request.url);
  if (e.request.method !== 'GET' || url.origin !== location.origin) return;
  e.respondWith(caches.open(CACHE)
    .then((c) => c.match(e.request.mode === 'navigate' ? './' : e.request, { ignoreSearch: true }))
    .then((hit) => hit || fetch(e.request)));
});
