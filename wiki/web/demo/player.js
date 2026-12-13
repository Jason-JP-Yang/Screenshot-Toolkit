// Drives the overlay replica from docs/media/source inside this frame, always on its own clock.
//   chase  plays toward the goal the host sets ({goal, rate}), at `rate` times real speed, and never backwards:
//          going back is a seek ({seek, epoch}), which the host marks with a new epoch.
//   loop   plays the whole scene over and over while the host says it is in view.
//   live   keeps one shot on screen and switches its region when the host asks ({select, key}).
// `freeze` renders one exact frame and stops, which is how a copy of the page shows the same picture.
(() => {
  const q = new URLSearchParams(location.search);
  const id = q.get('id');
  const mode = q.get('mode') || 'chase';
  const duration = Number(q.get('duration') || 9);
  const freeze = q.has('freeze') ? Number(q.get('freeze')) : null;
  const root = document.getElementById('root');
  const LOOP_FADE = 0.4;
  let target = 0, goal = 0, rate = 1, epoch = 0, playing = false, last = 0, ready = false;
  let hudOn = false, hudOff = 0;

  const post = (msg) => parent.postMessage({ sstk: 'player', id, ...msg }, '*');
  const rows = () => {
    const card = stage && stage.cards.length ? stage.front() : null;
    return card && card.long ? card.long.rows : 0;
  };
  const report = () => post({ t: target, epoch, rows: rows() });

  function select(index, key) {
    if (!stage || !stage.cards.length) return;
    const card = stage.front();
    if (index === card.sel || index < 0 || index >= card.regions.length) return;
    if (key) {
      if (!hudOn) {
        stage.hud.show(['Win', 'Shift', 'Left', 'Right']);
        stage.hud.down('Win');
        stage.hud.down('Shift');
        hudOn = true;
      }
      stage.hud.tap(key);
      hudOff = clock.now + 1.1;
    }
    stage.select(index);
    post({ selected: index });
  }

  addEventListener('message', (e) => {
    const d = e.data;
    if (!d || d.sstk !== 'host') return;
    if (typeof d.seek === 'number') {
      epoch = d.epoch || 0;
      target = goal = Math.max(d.seek, 0);
      if (ready) {
        window.frame(target);
        report();
      }
    }
    if (typeof d.goal === 'number') {
      goal = d.goal;
      rate = d.rate || 1;
    }
    if (typeof d.playing === 'boolean') playing = d.playing;
    if (typeof d.select === 'number' && ready) select(d.select, d.key);
  });

  function tick(now) {
    requestAnimationFrame(tick);
    const dt = Math.min((now - (last || now)) / 1000, 0.05);
    last = now;
    if (mode === 'loop') {
      if (!playing) return;
      target += dt;
      if (target > duration) target = 0;
      root.style.opacity = Math.min(1, target / LOOP_FADE, (duration - target) / LOOP_FADE);
      window.frame(target);
      post({ t: target });
    } else if (mode === 'live') {
      if (!playing) return;
      target = clock.now + dt;
      if (hudOn && clock.now > hudOff) {
        stage.hud.up('Win', 'Shift');
        stage.hud.hide();
        hudOn = false;
      }
      window.frame(target);
    } else if (target < goal - 1e-6) {
      target = Math.min(goal, target + dt * rate);
      window.frame(target);
      report();
    }
  }

  window.ready.then(() => {
    if (freeze != null) {
      window.frame(freeze);
      return;
    }
    ready = true;
    window.frame(mode === 'live' ? 0.6 : target);
    post({ ready: true });
    if (mode === 'chase' && target > 0) report();
    requestAnimationFrame(tick);
  });
})();
