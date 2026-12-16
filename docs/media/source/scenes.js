// The demos. Each returns a pointer path, cursor changes, timed events, and optional per-step logic. The README's cut
// (?cut=readme) also says what is happening in words; the website's cut shows the keys alone.
const R = {
  full: { kind: 'full', rect: [0, 0, 1280, 800] },
  notb: { kind: 'notb', rect: [0, 0, 1280, 752] },
  browser: { kind: 'app', rect: WIN.browser },
  scroll: { kind: 'scroll', rect: [VIEW_LEFT, VIEW_TOP, WIN.browser[2] - 10, WIN.browser[3]] },
  long: { kind: 'long', rect: [VIEW_LEFT, VIEW_TOP, WIN.browser[2] - 10, WIN.browser[3]] },
};
const WINDOWS = [R.full, R.notb, R.browser];
// How much of the desktop's width a cut shows, from the left: the README's scrolling demo keeps to the browser.
const FRAME_W = Number(new URLSearchParams(location.search).get('frame') || 1280);
const OVER_CHAT = (p) => p.x > WIN.chat[0] + 58 && p.y > 104 && p.y < WIN.chat[3] - 100;
const say = (S, text) => S.hud.say(text);

function bursts(list) {
  return (t) => {
    let y = list.length ? list[0][2] : 0;
    for (const [a, b, from, to] of list) {
      if (t < a) return y;
      if (t <= b) return from + (to - from) * (1 - Math.pow(1 - (t - a) / (b - a), 3));
      y = to;
    }
    return y;
  };
}

function scenario() {
  const events = [];
  return { events, at: (t, fn) => events.push({ t, fn }) };
}

// Picking a thumbnail up, carrying it, and letting go over a window or the rubbish bin.
function drag(S) {
  const card = S.front();
  S.removeCard(card);
  card.remove();
  const sprite = new Sprite(S, card, S.pointer);
  sprite.card = card;
  S.sprite = sprite;
  S.layout(K.reflow);
  S.capsule.hide();
  S.bin.show();
}

function carry(S, accepts) {
  const sprite = S.sprite;
  if (!sprite || sprite.released) return;
  const p = S.pointer;
  const engaged = S.bin.track(p.x, p.y);
  S.bin.aim(sprite.ax.value, sprite.ay.value);
  if (engaged !== sprite.inBin) {
    sprite.inBin = engaged;
    S.bin.squash.kick(engaged ? 2.2 : -1.6);
  }
  if (engaged) sprite.pull.to(1, K.binPull);
  else {
    const c = S.bin.closeness;
    const target = c > 0.35 ? 0.14 * (c - 0.35) / 0.65 : 0;
    if (Math.abs(sprite.pull.target - target) > 1e-4) sprite.pull.to(target, K.binPull);
  }
  const accepting = !engaged && accepts(p);
  sprite.setAccepting(accepting);
  if (S.drop.target !== (accepting ? 1 : 0)) S.drop.to(accepting ? 1 : 0, K.fade);
}

function release(S, onDrop) {
  const sprite = S.sprite;
  sprite.released = true;
  S.drop.to(0, K.fade);
  if (sprite.inBin) {
    sprite.pull.to(1, K.binSwallow);
    S.bin.gulp();
  } else {
    sprite.vanish(S.pointerVelocity);
    S.bin.hide();
    onDrop?.(sprite);
  }
  later(0.6, () => { sprite.remove(); if (S.sprite === sprite) S.sprite = null; });
  later(0.35, () => { if (S.cards.length) S.capsule.bind(S.front().regions, S.front().sel); });
}

function exit(S, card, opacity) {
  S.removeCard(card);
  S.exiting.push(card);
  card.slide.to(-(card.r.target + 48), K.exit);
  card.opacity.to(opacity, K.fade);
  later(0.7, () => { card.remove(); S.exiting = S.exiting.filter((c) => c !== card); });
  if (S.cards.length) { S.layout(K.reflow); S.capsule.bind(S.front().regions, S.front().sel); } else S.capsule.hide();
}

// Shots taken while reading, the region chosen afterwards, one dragged into the chat, one into the bin, one swiped.
SCENES.capture = () => {
  const { events, at } = scenario();
  at(0.3, (S) => { S.hud.show(['PrtSc']); say(S, 'Press *PrtSc*'); });
  at(0.68, (S) => S.hud.down('PrtSc'));
  at(0.7, (S) => S.capture(WINDOWS, 0));
  at(0.82, (S) => S.hud.up('PrtSc'));
  at(1.25, (S) => { S.hud.keysOff(); say(S, 'Already *saved* and *copied*'); });
  at(1.3, (S) => { S.typing = [1.3, 4.3]; });
  at(2.35, (S) => say(S, 'Nothing on screen *stops*'));
  at(3.35, (S) => { S.hud.show(['PrtSc']); say(S, '*Every press* is its own shot'); });
  at(3.58, (S) => S.hud.tap('PrtSc', 0.1));
  at(3.6, (S) => S.capture(WINDOWS, 0));
  at(4.12, (S) => S.hud.tap('PrtSc', 0.1));
  at(4.14, (S) => S.capture(WINDOWS, 0));
  at(4.35, (S) => S.incoming.to(1, K.chat));
  at(5.05, (S) => { S.hud.show(['Win', 'Shift', 'Right']); say(S, 'Choose the *region* afterwards'); });
  at(5.25, (S) => S.hud.down('Win'));
  at(5.33, (S) => S.hud.down('Shift'));
  at(5.55, (S) => { S.hud.tap('Right'); S.select(1); });
  at(6.05, (S) => { S.hud.tap('Right'); S.select(2); });
  at(6.4, (S) => S.hud.up('Win', 'Shift'));
  at(7.0, (S) => { S.hud.show(['Left Click']); say(S, '*Drag* it into the chat'); });
  at(7.55, (S) => S.hud.down('Left Click'));
  at(7.62, (S) => drag(S));
  at(8.95, (S) => {
    S.hud.up('Left Click');
    release(S, (sprite) => {
      const shot = S.parts.shot;
      const copy = sprite.card.snapshot.cloneNode(true);
      const k = 228 / (WIN.browser[2] - WIN.browser[0]);
      copy.style.transform = `scale(${k}) translate(${-WIN.browser[0]}px, ${-WIN.browser[1]}px)`;
      copy.style.transformOrigin = '0 0';
      shot.innerHTML = '';
      shot.appendChild(copy);
      S.chat.to(1, K.chat, 0.14);
    });
  });
  at(9.7, (S) => say(S, 'Drop on the bin to *delete*'));
  at(10.15, (S) => S.hud.down('Left Click'));
  at(10.22, (S) => drag(S));
  at(11.3, (S) => { S.hud.up('Left Click'); release(S); });
  let swipe = null;
  at(11.85, (S) => say(S, '*Swipe* one away'));
  at(12.3, (S) => { S.hud.down('Left Click'); swipe = { card: S.front(), x: S.pointer.x }; });
  at(12.58, (S) => { S.hud.up('Left Click'); const card = swipe.card; swipe = null; exit(S, card, 0.9); });
  at(13.4, (S) => { say(S, ''); S.hud.hide(); });
  return {
    events,
    path: [
      { t: 0, x: 452, y: 452 },
      { t: 6.6, x: 452, y: 452 },
      { t: 7.45, x: 98, y: 664, arc: -40 },
      { t: 7.55, x: 98, y: 664 },
      { t: 7.62, x: 104, y: 657, ease: 'linear' },
      { t: 8.75, x: 1012, y: 430, arc: 80 },
      { t: 8.95, x: 1018, y: 426, ease: 'out' },
      { t: 9.4, x: 1018, y: 426 },
      { t: 10.05, x: 112, y: 662, arc: 40 },
      { t: 10.15, x: 112, y: 662 },
      { t: 10.22, x: 118, y: 656, ease: 'linear' },
      { t: 11.1, x: 638, y: 716, arc: -40 },
      { t: 11.35, x: 640, y: 717 },
      { t: 12.15, x: 120, y: 664, arc: 50 },
      { t: 12.3, x: 120, y: 664 },
      { t: 12.52, x: 20, y: 668, ease: 'linear' },
      { t: 12.65, x: 14, y: 668, ease: 'out' },
      { t: 13.5, x: 470, y: 420, arc: -30 },
    ],
    cursors: [[0, 'text'], [6.9, 'arrow'], [13.3, 'text']],
    scroll: bursts([[1.75, 2.35, 0, 230], [3.8, 4.05, 230, 380]]),
    hud: [640, 22],
    tick: (S) => {
      carry(S, OVER_CHAT);
      if (swipe) swipe.card.slide.snap(Math.min(S.pointer.x - swipe.x, 0));
    },
  };
};

// Where things are on the article, in its own pixels from its top.
function pageY(S, selector, share = 0) {
  const page = S.desk.querySelector('.viewport > .page');
  const r = S.desk.querySelector(`.viewport > .page ${selector}`).getBoundingClientRect();
  return r.top - page.getBoundingClientRect().top + r.height * share;
}

// The scroll the demo makes: three pushes of the wheel. The second seam a frame-by-frame stitcher would leave runs
// through the carousel, and the page comes to rest with the pointer over a card.
function scrollPlan(S) {
  const pointer = 470 - VIEW_TOP;
  const s3 = Math.round(pageY(S, '.gear .g-card', 0.5) - pointer);
  const s2 = Math.round(pageY(S, '[data-carousel] .c-view', 0.58) - VIEW_H);
  const s1 = Math.round(s2 * 0.5);
  return [[3.55, 4.4, 0, s1], [4.75, 5.6, s1, s2], [6.15, 7.05, s2, s3]];
}

// A scrolling screenshot of the article: a fixed pattern behind it, a see-through header, a share bar, two floating
// buttons, a carousel that keeps turning, and cards that light up under the resting pointer.
SCENES.scrolling = () => {
  const { events, at } = scenario();
  const plan = scrollPlan(stage);
  const scroll = bursts(plan);
  const stops = [0, ...plan.map((p) => p[3])];
  const slide = 0;
  let recording = false;
  let lastRead = 0;
  at(0.35, (S) => { S.hud.show(['PrtSc']); say(S, 'A page longer than the screen'); });
  at(0.64, (S) => S.hud.down('PrtSc'));
  at(0.66, (S) => S.capture(WINDOWS, 0));
  at(0.78, (S) => S.hud.up('PrtSc'));
  at(1.25, (S) => { const c = S.front(); c.regions = [...WINDOWS, R.scroll]; S.capsule.bind(c.regions, c.sel); });
  at(1.6, (S) => { S.hud.show(['Win', 'Shift', 'Left']); say(S, 'Choose *Scrolling Screenshot*'); });
  at(1.78, (S) => S.hud.down('Win'));
  at(1.86, (S) => S.hud.down('Shift'));
  at(2.05, (S) => { S.hud.tap('Left'); S.select(3); });
  at(2.4, (S) => S.hud.up('Win', 'Shift'));
  at(2.6, (S) => { S.hud.show(['Win', 'Enter']); say(S, '*Win Enter* starts it'); });
  at(2.75, (S) => S.hud.down('Win'));
  at(2.85, (S) => {
    S.hud.tap('Enter');
    S.front().beginLong(R.scroll.rect, { slide });
    S.capsule.showRecording(false);
    recording = true;
  });
  at(3.1, (S) => S.hud.up('Win'));
  at(3.35, (S) => { S.hud.show(['Scroll']); say(S, 'Scroll *as you normally would*'); });
  for (const [a, b] of plan) {
    at(a, (S) => S.hud.down('Scroll'));
    at(b - 0.25, (S) => S.hud.up('Scroll'));
  }
  at(plan[0][0] + 0.05, (S) => S.capsule.showRecording(true));
  at(7.35, (S) => { S.hud.show(['Win', 'Enter']); say(S, 'Press again to *finish*'); });
  at(7.5, (S) => S.hud.down('Win'));
  at(7.6, (S) => { S.hud.tap('Enter'); recording = false; S.capsule.showOutcome('ok'); });
  at(7.85, (S) => S.hud.up('Win'));
  at(8.5, (S) => { if (!CAPTIONS) S.hud.hide(); });
  at(9.1, (S) => { const c = S.front(); c.regions = [...WINDOWS, R.long]; S.capsule.bind(c.regions, 3); });
  if (CAPTIONS) at(8.6, (S) => reveal(S, stops, slide));
  return {
    events,
    path: [
      { t: 0, x: 452, y: 470 },
      { t: 9.4, x: 452, y: 470 },
    ],
    cursors: [[0, 'arrow']],
    scroll,
    hud: [FRAME_W / 2, 22],
    tick: (S) => {
      S.reveal?.tick();
      if (!recording) return;
      const moving = Math.abs(scroll(clock.now) - scroll(clock.now - 0.03)) > 0.5;
      if (clock.now - lastRead < (moving ? 0.025 : 0.09)) return;
      lastRead = clock.now;
      const card = S.front();
      const rows = VIEW_H + Math.floor(S.scrollY / 24) * 24;
      if (rows !== card.long.rows) { card.long.rows = rows; S.layout(K.follow); }
    },
  };
};

// The README's ending: the long image a frame-by-frame stitcher would make beside the one Screenshot Toolkit makes,
// and down the middle, what each got wrong or right.
function reveal(S, stops, slide) {
  const rows = VIEW_H + stops[stops.length - 1];
  const s = (800 - 120) / rows;
  const width = (R.long.rect[2] - R.long.rect[0]);
  const layer = el('div', 'reveal', S.fx);
  const veil = el('div', 'veil', layer);
  const mid = FRAME_W / 2;
  const strips = [['naive', 'Frame by frame', mid - 257], ['ours', 'Screenshot Toolkit', mid + 257]].map(([kind, title, cx]) => {
    const box = el('div', `strip ${kind}`, layer);
    Object.assign(box.style, { left: `${cx - width * s / 2}px`, top: '76px', width: `${width * s}px`, height: `${rows * s}px` });
    const inner = el('div', 'inner', box);
    inner.style.cssText = `width:${width}px;height:${rows}px;transform:scale(${s});transform-origin:0 0`;
    const long = kind === 'naive' ? buildNaive(stops, [452 - VIEW_LEFT, 470 - VIEW_TOP]) : buildLongPage({ slide });
    inner.appendChild(long.el);
    long.setRows?.(rows);
    long.settle?.();
    const head = el('div', `strip-title ${kind}`, layer);
    head.innerHTML = kind === 'ours' ? `<i></i>${title}` : title;
    head.style.left = `${cx}px`;
    return { kind, box, head, long, cx, x0: cx - width * s / 2 };
  });
  const svgLayer = svgEl('svg', { class: 'marks', width: 1280, height: 800 }, layer);
  const y = (row) => 76 + row * s;
  const [naive, ours] = strips;
  const marks = naive.long.marks;
  const chunks = stops.slice(1).map((stop) => stop + VIEW_H);
  const items = [
    { name: 'Fixed buttons', bad: 'repeated', good: 'once',
      left: marks.fixed.map((r) => r), right: ours.long.fixedRects() },
    { name: 'Background', bad: 'seams', good: 'rebuilt',
      left: chunks.slice(0, -1).map((row) => ({ seam: row })), right: chunks.slice(0, -1).map((row) => ({ x: 4, y: row - 80, w: 116, h: 160 })) },
    { name: 'Carousel', bad: 'torn', good: 'whole', left: [marks.carousel], right: [ours.long.rectOf('[data-carousel] .c-view')] },
    { name: 'Hover', bad: 'kept', good: 'left out', left: marks.hover, right: marks.hover.map((r) => ({ ...r })) },
  ];
  const rowsY = [252, 352, 452, 552];
  const legend = items.map((item, i) => {
    const row = el('div', 'legend', layer);
    row.innerHTML = `<span class="bad"><b>✕</b>${item.bad}</span><span class="name">${item.name}</span><span class="good">${item.good}<b>✓</b></span>`;
    row.style.top = `${rowsY[i]}px`;
    row.style.left = `${mid}px`;
    return row;
  });
  const lines = items.map((item, i) => {
    const g = svgEl('g', {}, svgLayer);
    const bad = legend[i].querySelector('.bad').getBoundingClientRect(), good = legend[i].querySelector('.good').getBoundingClientRect();
    const ly = (bad.top + bad.bottom) / 2;
    const fromL = bad.left - 8, fromR = good.right + 8;
    const drawn = [];
    const box = (strip, r, color, dashed) => {
      if (r.seam != null) {
        drawn.push(svgEl('line', { x1: strip.x0 - 6, x2: strip.x0 + width * s + 6, y1: y(r.seam), y2: y(r.seam), stroke: color, 'stroke-width': 2, 'stroke-dasharray': '5 4', pathLength: 1 }, g));
        return [strip.x0 + width * s + 6, y(r.seam)];
      }
      const rx = strip.x0 + r.x * s - 4, ry = y(r.y) - 4, rw = r.w * s + 8, rh = r.h * s + 8;
      drawn.push(svgEl('rect', { x: rx, y: ry, width: rw, height: rh, rx: 5, fill: 'none', stroke: color, 'stroke-width': 2, 'stroke-dasharray': dashed ? '4 3' : 'none' }, g));
      return [strip === naive ? rx + rw : rx, ry + rh / 2];
    };
    // Every place is marked; the one nearest the label is joined to it.
    const nearest = (ends) => ends.filter(Boolean).sort((a, b) => Math.abs(a[1] - ly) - Math.abs(b[1] - ly))[0];
    const l = nearest(item.left.map((r) => box(naive, r, '#ff5b52', true)));
    if (l) drawn.push(svgEl('path', { d: `M${l[0]} ${l[1]}C${l[0] + 46} ${l[1]} ${fromL - 46} ${ly} ${fromL} ${ly}`, fill: 'none', stroke: '#ff5b52', 'stroke-opacity': 0.6, 'stroke-width': 1.3 }, g));
    const r = nearest(item.right.map((q) => box(ours, q, '#3d5aff', false)));
    if (r) drawn.push(svgEl('path', { d: `M${fromR} ${ly}C${fromR + 46} ${ly} ${r[0] - 46} ${r[1]} ${r[0]} ${r[1]}`, fill: 'none', stroke: '#5b74ff', 'stroke-opacity': 0.8, 'stroke-width': 1.3 }, g));
    return { g, drawn };
  });
  const t0 = clock.now;
  say(S, '');
  S.hud.hide();
  const beats = [1.6, 3.0, 4.4, 5.8];
  const captions = ['Fixed parts appear *once*', 'The fixed background is *rebuilt*', 'Moving parts stay *whole*', 'Hover effects are *left out*'];
  later(0.5, () => {
    S.hud.root.style.top = '134px';
    if (FRAME_W < 1000) S.hud.size = 0.84;
    S.hud.keysOff();
    say(S, 'The *long image*, side by side');
  });
  beats.forEach((b, i) => later(b, () => say(S, captions[i])));
  later(7.6, () => { say(S, ''); S.hud.hide(); });
  S.reveal = {
    tick() {
      const t = clock.now - t0;
      // A quick cut to the dark, then each strip is unrolled from the top, which keeps most of the picture still.
      veil.style.opacity = ease(clamp(t / 0.25, 0, 1));
      strips.forEach((st, i) => {
        const u = ease(clamp((t - 0.3 - i * 0.15) / 0.8, 0, 1));
        st.box.style.opacity = u > 0 ? 1 : 0;
        st.box.style.clipPath = `inset(0 0 ${((1 - u) * 100).toFixed(2)}% 0 round 6px)`;
        st.head.style.opacity = ease(clamp((t - 0.5 - i * 0.15) / 0.4, 0, 1));
      });
      items.forEach((_, i) => {
        const u = ease(clamp((t - beats[i] - 0.1) / 0.55, 0, 1));
        legend[i].style.opacity = u;
        legend[i].style.transform = `translate(-50%, ${(1 - u) * 14}px)`;
        const d = ease(clamp((t - beats[i] - 0.25) / 0.7, 0, 1));
        for (const p of lines[i].drawn) p.style.opacity = d;
      });
    },
  };
}

// A pointer that moves between targets that may themselves be moving, and draws along paths given in the picture's
// own pixels, which the editor maps to the screen as the picture stands at that moment.
function program(start) {
  const segs = [];
  const endOf = (seg, S) => (seg.kind === 'move' ? seg.to(S) : seg.path(1, S));
  return {
    move(t0, t1, to, arc = 0) { segs.push({ kind: 'move', t0, t1, to: typeof to === 'function' ? to : () => to, arc }); },
    draw(t0, t1, path) { segs.push({ kind: 'draw', t0, t1, path }); },
    at(t, S) {
      let i = -1;
      for (let k = 0; k < segs.length; k++) if (segs[k].t0 <= t) i = k;
      if (i < 0) return { x: start[0], y: start[1] };
      const seg = segs[i];
      if (t >= seg.t1) { const [x, y] = seg.done || (seg.done = endOf(seg, S)); return { x, y }; }
      const u = (t - seg.t0) / (seg.t1 - seg.t0);
      if (seg.kind === 'draw') { const [x, y] = seg.path(smooth(u) * 0.35 + u * 0.65, S); return { x, y }; }
      if (!seg.from) seg.from = i ? (segs[i - 1].done || endOf(segs[i - 1], S)) : start;
      const to = seg.to(S), e = ease(u);
      const dx = to[0] - seg.from[0], dy = to[1] - seg.from[1], len = Math.hypot(dx, dy) || 1, a = seg.arc * Math.sin(Math.PI * e);
      return { x: seg.from[0] + dx * e - (dy / len) * a, y: seg.from[1] + dy * e + (dx / len) * a };
    },
  };
}

// Opening a shot of the article in the editing panel to review it: crop away the browser, turn, then every tool on the
// markup toolbar used for what it is for, with a width popover, a swatch, the color grid, undo and redo, and Done.
SCENES.editing = () => {
  const { events, at } = scenario();
  const SCROLL = 60;
  setScroll(stage.desk, SCROLL, 0, null);
  const q = (sel) => rectIn(stage.desk, stage.desk.querySelector(`.viewport > .page ${sel}`));
  // The ink of a line of text, not the box around it.
  const inked = (node) => {
    const range = document.createRange();
    range.selectNodeContents(node);
    const o = stage.desk.getBoundingClientRect(), r = range.getBoundingClientRect(), k = o.width / 1280;
    return { x: (r.left - o.left) / k, y: (r.top - o.top) / k, w: r.width / k, h: r.height / k };
  };
  // Each line a run of text takes.
  const lines = (node) => {
    const range = document.createRange();
    range.selectNodeContents(node);
    const o = stage.desk.getBoundingClientRect(), k = o.width / 1280;
    return [...range.getClientRects()].filter((r) => r.width > 2).map((r) => ({ x: (r.left - o.left) / k, y: (r.top - o.top) / k, w: r.width / k, h: r.height / k }));
  };
  const h1 = inked(stage.desk.querySelector('.viewport > .page .hl-body h1')), hero = q('.hl-hero img'), credit = q('.hl-hero .credit'), card = q('.hl-card');
  const dek = lines(stage.desk.querySelector('.viewport > .page .dek'));
  const stats = [...stage.desk.querySelectorAll('.viewport > .page .stats b')].map(inked);
  const P = program([620, 430]);
  const E = (S) => S.editor;
  const plane = (pts) => (u, S) => {
    const n = pts.length - 1, f = clamp(u, 0, 1) * n, i = Math.min(Math.floor(f), n - 1), w = f - i;
    const p0 = pts[Math.max(i - 1, 0)], p1 = pts[i], p2 = pts[i + 1], p3 = pts[Math.min(i + 2, n)];
    const cr = (a, b, c, d) => 0.5 * (2 * b + (-a + c) * w + (2 * a - 5 * b + 4 * c - d) * w * w + (-a + 3 * b - 3 * c + d) * w * w * w);
    return E(S).toScreen(cr(p0[0], p1[0], p2[0], p3[0]), cr(p0[1], p1[1], p2[1], p3[1]));
  };
  const ellipse = (cx, cy, rx, ry, from, turns, n = 28) => Array.from({ length: n + 1 }, (_, i) => {
    const a = from + (i / n) * turns * Math.PI * 2, wob = 1 + 0.03 * Math.sin(i * 1.7);
    return [cx + Math.cos(a) * rx * wob, cy + Math.sin(a) * ry * wob];
  });
  let drawing = null;
  const stroke = (t0, t1, pts) => {
    P.draw(t0, t1, plane(pts));
    at(t0, (S) => { S.editor.begin(t0); drawing = true; S.hud.down('Left Click'); });
    at(t1, (S) => { S.editor.end(); drawing = false; S.hud.up('Left Click'); });
  };
  const click = (t, fn) => at(t, (S) => { S.hud.tap('Left Click', 0.12); fn(S); });
  const tool = (t0, kind) => { P.move(t0, t0 + 0.35, (S) => E(S).toolAt(kind), -18); click(t0 + 0.4, (S) => E(S).choose(kind)); };

  at(0.1, (S) => { S.capture(WINDOWS, 0); S.select(2); });
  at(0.12, (S) => { S.editor = new Editor(S); S.hud.size = 0.84; });
  at(1.45, (S) => { S.hud.show(['Left Click']); say(S, 'Click a thumbnail to *edit* it'); });
  P.move(1.45, 2.05, [100, 650], -30);
  click(2.15, (S) => S.editor.open(S.front()));

  at(2.9, (S) => { S.hud.hide(); say(S, ''); });
  at(3.05, (S) => { S.hud.root.style.top = '588px'; S.hud.show(['Left Click']); say(S, 'Drag an edge to *crop*'); });
  P.move(3.0, 3.45, (S) => E(S).edgeAt(1), 20);
  let cropTo = null, cropping = false;
  at(3.55, (S) => { S.hud.down('Left Click'); cropping = true; });
  P.move(3.6, 4.25, (S) => { const e = E(S); if (!cropTo) cropTo = e.toScreen((e.src[0] + e.src[2]) / 2, VIEW_TOP); return cropTo; });
  at(4.35, (S) => { S.hud.up('Left Click'); cropping = false; S.editor.releaseCrop(); });
  at(4.75, (S) => { S.hud.hide(); say(S, ''); });

  at(4.95, (S) => { S.hud.root.style.top = '66px'; S.hud.show(['Left Click']); say(S, '*Turn* it a quarter at a time'); });
  P.move(4.9, 5.35, (S) => E(S).buttonAt('rotateRight'), -30);
  click(5.45, (S) => S.editor.turn(1));
  P.move(5.9, 6.1, (S) => E(S).buttonAt('rotateLeft'));
  click(6.25, (S) => S.editor.turn(-1));

  // A review of the page for the team, each mark doing a job: the rough photo caption circled, the line to keep
  // highlighted, a phrase struck and its overshoot trimmed, the figures checked, the photo's crop pointed at and that
  // arrow set right, a block bracketed, and the headline underlined straight.
  at(6.9, (S) => { S.editor.markupMode = true; say(S, 'Circle what needs work with the *ink pen*'); });
  const pen = ellipse(credit.x + credit.w / 2, credit.y + credit.h / 2, credit.w / 2 + 14, credit.h / 2 + 10, -2.6, 1.08);
  P.move(6.9, 7.3, plane(pen).bind(null, 0), 30);
  stroke(7.35, 8.1, pen);

  at(8.3, (S) => say(S, 'Widen the *highlighter* to cover a line'));
  tool(8.3, 'highlighter');
  click(8.95, (S) => S.editor.choose('highlighter'));
  P.move(9.05, 9.3, (S) => E(S).widthCellAt(3));
  click(9.35, (S) => S.editor.setWidth(3));
  P.move(9.45, 9.65, (S) => E(S).toolAt('highlighter'));
  click(9.7, (S) => S.editor.choose('highlighter'));
  const l1 = dek[0], l2 = dek[1];
  const hl = [[l1.x - 2, l1.y + l1.h / 2 + 0.5], [l1.x + l1.w * 0.4, l1.y + l1.h / 2], [l1.x + l1.w + 3, l1.y + l1.h / 2 + 0.5]];
  P.move(9.8, 10.1, plane(hl).bind(null, 0));
  stroke(10.15, 10.65, hl);

  at(10.85, (S) => say(S, 'Strike a phrase with the *pencil*'));
  tool(10.85, 'pencil');
  const sy = l2.y + l2.h * 0.55, end = l2.x + l2.w;
  const strike = [[l2.x - 3, sy + 1], [l2.x + l2.w * 0.5, sy - 0.5], [end + 36, sy - 1.5]];
  P.move(11.35, 11.65, plane(strike).bind(null, 0));
  stroke(11.7, 12.15, strike);

  at(12.35, (S) => say(S, 'and trim it with the *eraser*'));
  tool(12.35, 'eraser');
  const trim = [[end + 12, sy - 10], [end + 20, sy + 9], [end + 29, sy - 10], [end + 38, sy + 9], [end + 46, sy - 8]];
  P.move(12.85, 13.1, plane(trim).bind(null, 0));
  stroke(13.15, 13.55, trim);

  at(13.75, (S) => say(S, 'Tick the figures with a *crayon*, in green'));
  tool(13.75, 'crayon');
  P.move(14.25, 14.5, (S) => E(S).swatchAt(2));
  click(14.55, (S) => S.editor.pickColor(0x30D158));
  const ck = [stats[0].x + stats[0].w + 10, stats[0].y + stats[0].h / 2];
  const check = [[ck[0], ck[1]], [ck[0] + 6, ck[1] + 8], [ck[0] + 20, ck[1] - 12]];
  P.move(14.65, 14.95, plane(check).bind(null, 0));
  stroke(15.0, 15.35, check);

  at(15.55, (S) => say(S, 'Point at the crop with the *monoline* pen'));
  tool(15.55, 'monoline');
  const peak = [hero.x + hero.w * 0.62, hero.y + 82];
  const tip = [peak[0] - 16, peak[1] + 40];
  const shaft = [[hero.x + hero.w + 50, hero.y + 214], [hero.x + hero.w + 26, hero.y + 150], [tip[0] + 86, tip[1] + 2], tip];
  const headPts = [[tip[0] + 16, tip[1] - 12], tip, [tip[0] + 18, tip[1] + 13]];
  P.move(16.05, 16.35, plane(shaft).bind(null, 0));
  stroke(16.4, 16.9, shaft);
  P.move(16.95, 17.1, plane(headPts).bind(null, 0));
  stroke(17.15, 17.4, headPts);

  at(17.6, (S) => say(S, 'Brace a block with the *ink brush*'));
  tool(17.6, 'brush');
  const bx = card.x + card.w + 20, top = stats[0].y - 14, bottom = Math.min(stats[0].y + 118, WIN.browser[3] - 10), mid = (top + bottom) / 2;
  const bracket = [[bx - 18, top], [bx - 2, top + 14], [bx, mid - 16], [bx + 15, mid], [bx, mid + 16], [bx - 2, bottom - 14], [bx - 18, bottom]];
  P.move(18.1, 18.4, plane(bracket).bind(null, 0), 20);
  stroke(18.45, 19.1, bracket);

  at(19.3, (S) => say(S, 'Move the arrow with the *lasso*'));
  tool(19.3, 'lasso');
  const loop = ellipse((tip[0] + shaft[0][0]) / 2 + 4, (shaft[0][1] + tip[1]) / 2 - 6, (shaft[0][0] - tip[0]) / 2 + 30, (shaft[0][1] - tip[1]) / 2 + 40, -1.2, 1.04, 30);
  P.move(19.8, 20.1, plane(loop).bind(null, 0), 20);
  stroke(20.15, 20.85, loop);
  let moving = null, grabbed = null;
  P.move(20.95, 21.15, (S) => (grabbed = grabbed || E(S).selectionCenter()));
  at(21.2, (S) => { S.hud.down('Left Click'); moving = S.editor.toPlane(S.pointer.x, S.pointer.y); S.editor.dragging = true; });
  P.move(21.25, 21.65, (S) => [grabbed[0] + 24 * E(S).kv, grabbed[1] - 36 * E(S).kv]);
  at(21.7, (S) => { S.hud.up('Left Click'); moving = null; S.editor.dragging = false; });
  at(21.85, (S) => say(S, 'and give it *another color*'));
  P.move(21.85, 22.15, (S) => E(S).swatchAt(5), -20);
  click(22.2, (S) => S.editor.openGrid());
  P.move(22.35, 22.6, (S) => E(S).gridCellAt(6, 5));
  click(22.65, (S) => S.editor.pickGrid(6, 5));

  // The ruler comes out tilted from its last use; the wheel levels it under the headline, and the line snaps to it.
  at(23.0, (S) => say(S, 'Level the *ruler*, then draw straight'));
  tool(23.0, 'ruler');
  at(23.4, (S) => {
    const e = S.editor;
    e.ruler.x = e.toScreen(h1.x + h1.w / 2, 0)[0];
    e.ruler.y = e.toScreen(0, h1.y + h1.h + 4)[1] + 42.6;
    e.ruler.angle.snap(-8);
  });
  P.move(23.5, 23.8, (S) => [E(S).ruler.x + 170, E(S).ruler.y + 14]);
  at(23.85, (S) => S.hud.show(['Scroll']));
  for (let i = 0; i < 4; i++) at(23.9 + i * 0.12, (S) => { S.hud.tap('Scroll', 0.06); S.editor.ruler.angle.to(-8 + 2 * (i + 1), EDK.ruler); });
  at(24.45, (S) => S.hud.show(['Left Click']));
  tool(24.45, 'monoline');
  // Just outside the ruler's upper edge, where a stroke snaps to it.
  const along = (from, to) => (u, S) => {
    const e = E(S).rulerEdge(), half = (h1.w / 2 + 6) * E(S).kv, s = (from + (to - from) * u) * half;
    return [e.p[0] + e.d[0] * s + e.d[1] * 7, e.p[1] + e.d[1] * s - e.d[0] * 7];
  };
  P.move(24.95, 25.2, (S) => along(-1, -1)(0, S));
  P.draw(25.25, 25.75, along(-1, 1));
  at(25.25, (S) => { S.editor.begin(25.25); drawing = true; S.hud.down('Left Click'); });
  at(25.75, (S) => { S.editor.end(); drawing = false; S.hud.up('Left Click'); });

  at(26.0, (S) => { S.hud.show(['Ctrl', 'Z']); say(S, '*Undo* and *redo* every step'); });
  at(26.15, (S) => S.hud.down('Ctrl'));
  at(26.27, (S) => { S.hud.tap('Z'); S.editor.undo(); });
  at(26.6, (S) => S.hud.up('Ctrl'));
  at(26.8, (S) => S.hud.show(['Ctrl', 'Y']));
  at(26.9, (S) => S.hud.down('Ctrl'));
  at(27.02, (S) => { S.hud.tap('Y'); S.editor.redoStep(); });
  at(27.25, (S) => S.hud.up('Ctrl'));

  at(27.55, (S) => { S.hud.show(['Left Click']); say(S, '*Done*. Saved and copied again'); });
  P.move(27.5, 27.95, (S) => E(S).buttonAt('done'), -24);
  click(28.05, (S) => S.editor.done());
  P.move(28.55, 29.15, [560, 420], 30);
  at(29.15, (S) => { say(S, ''); S.hud.hide(); });

  return {
    events,
    pointerAt: (t, S) => (S.editor && t > 0.15 ? P.at(t, S) : { x: 620, y: 430 }),
    cursors: [[0, 'arrow']],
    scroll: () => SCROLL,
    hud: [640, 66],
    tick: (S) => {
      const e = S.editor;
      if (!e) return;
      const p = S.pointer;
      if (cropping) e.dragEdge(1, p.x, p.y);
      if (drawing) e.extend(p.x, p.y, clock.now);
      if (moving) {
        const now = e.toPlane(p.x, p.y);
        e.moveSelection(now[0] - moving[0], now[1] - moving[1]);
        moving = now;
      }
    },
  };
};

// Still frames for the banner.
SCENES.still = () => {
  const { events, at } = scenario();
  const q = new URLSearchParams(location.search);
  const deck = Number(q.get('deck') || 1);
  const regions = q.get('named') ? [...WINDOWS, R.scroll] : WINDOWS;
  for (let i = 0; i < deck; i++) at(0.1 + i * 0.3, (S) => S.capture(regions, 0));
  return {
    events,
    path: [{ t: 0, x: 1400, y: 900, hidden: true }],
    scroll: () => Number(q.get('scroll') || 0),
    setup: (S) => { if (q.get('named')) S.capsule.named.add('scroll'); },
  };
};
