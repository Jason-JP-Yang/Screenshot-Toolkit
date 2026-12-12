// Drives the overlay replica from docs/media/source inside this frame. The host page either scrubs it to a time
// (scroll-linked) or lets it loop in real time; `freeze` renders one exact frame and stops, which is how a copy of
// the page shows the same picture.
(() => {
  const q = new URLSearchParams(location.search);
  const id = q.get('id');
  const mode = q.get('mode') || 'scrub';
  const duration = Number(q.get('duration') || 9);
  const freeze = q.has('freeze') ? Number(q.get('freeze')) : null;
  const root = document.getElementById('root');
  const LOOP_FADE = 0.4;
  let target = 0, playing = false, last = 0, lastReset = -1e9;

  const post = (msg) => parent.postMessage({ sstk: 'player', id, ...msg }, '*');

  addEventListener('message', (e) => {
    const d = e.data;
    if (!d || d.sstk !== 'host') return;
    if (typeof d.t === 'number') target = Math.max(d.t, 0);
    if (typeof d.playing === 'boolean') playing = d.playing;
  });

  function tick(now) {
    requestAnimationFrame(tick);
    const dt = Math.min((now - (last || now)) / 1000, 0.1);
    last = now;
    if (mode === 'loop') {
      if (!playing) return;
      target += dt;
      if (target > duration) target = 0;
      root.style.opacity = Math.min(1, target / LOOP_FADE, (duration - target) / LOOP_FADE);
    }
    if (Math.abs(target - clock.now) < 1e-6) return;
    if (target < clock.now) {
      if (now - lastReset < 90) return;
      lastReset = now;
    }
    window.frame(target);
    if (mode === 'loop') post({ t: clock.now });
  }

  window.ready.then(() => {
    if (freeze != null) {
      window.frame(freeze);
      return;
    }
    post({ ready: true });
    requestAnimationFrame(tick);
  });
})();
