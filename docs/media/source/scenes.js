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

// A pointer that moves between targets that may themselves be moving, and draws along timed paths given in the
// picture's own pixels, which the editor maps to the screen as the picture stands at that moment.
function program(start) {
  const segs = [];
  const endOf = (seg, S) => (seg.kind === 'move' ? seg.to(S) : seg.path(1, S));
  return {
    move(t0, t1, to, arc = 0) { segs.push({ kind: 'move', t0, t1, to: typeof to === 'function' ? to : () => to, arc }); },
    draw(t0, t1, path) { segs.push({ kind: 'draw', t0, t1, path }); },
    at(t, S) {
      let i = -1;
      for (let k = 0; k < segs.length && segs[k].t0 <= t; k++) i = k;
      if (i < 0) return { x: start[0], y: start[1] };
      const seg = segs[i];
      if (t >= seg.t1) { const [x, y] = seg.done || (seg.done = endOf(seg, S)); return { x, y }; }
      const u = (t - seg.t0) / (seg.t1 - seg.t0);
      if (seg.kind === 'draw') { const [x, y] = seg.path(u, S); return { x, y }; }
      if (!seg.from) seg.from = i ? (segs[i - 1].done || endOf(segs[i - 1], S)) : start;
      const to = seg.to(S), e = ease(u);
      const dx = to[0] - seg.from[0], dy = to[1] - seg.from[1], len = Math.hypot(dx, dy) || 1, a = seg.arc * Math.sin(Math.PI * e);
      return { x: seg.from[0] + dx * e - (dy / len) * a, y: seg.from[1] + dy * e + (dx / len) * a };
    },
  };
}

// Where the far right ridge of the article's photograph meets the sky, for each picture pixel across a run of it: the
// first row down whose color departs from the sky above it.
function ridgeOf(box, from, to) {
  const c = photoCanvas(box[2] - box[0], box[3] - box[1]);
  const px = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  const rows = [];
  for (let x = from; x <= to; x++) {
    const cx = Math.round((x + 0.5) * MARK);
    let ref = null, found = 100;
    for (let y = 20 * MARK; y < 100 * MARK; y++) {
      const i = (y * c.width + cx) * 4;
      if (!ref) { ref = [px[i], px[i + 1], px[i + 2]]; continue; }
      if (Math.abs(px[i] - ref[0]) + Math.abs(px[i + 1] - ref[1]) + Math.abs(px[i + 2] - ref[2]) > 30) { found = y / MARK; break; }
      for (let k = 0; k < 3; k++) ref[k] += (px[i + k] - ref[k]) * 0.2;
    }
    rows.push(found);
  }
  return rows.map((_, i) => {
    let sum = 0, n = 0;
    for (let k = -2; k <= 2; k++) if (rows[i + k] !== undefined) { sum += rows[i + k]; n++; }
    return sum / n;
  });
}

// A postcard made of the article's photograph: cropped to it, the toolbar moved to the side, and each tool drawing on it
// by hand, zooming in where the work is fine; then the toolbar folded away and Done.
SCENES.editing = () => {
  const { events, at } = scenario();
  setScroll(stage.desk, 0, 0, null);
  const hr = rectIn(stage.desk, stage.desk.querySelector('.viewport > .page .hl-hero img'));
  const PH = [hr.x, hr.y, hr.x + hr.w, hr.y + hr.h];
  const E = (S) => S.editor, TB = (S) => S.editor.toolbar;
  const scr = (x, y) => (S) => E(S).toScreen(PH[0] + x, PH[1] + y);
  const P = program([620, 430]);
  // Chapters and a log of what happens when, in seconds of the rendered demos, which start 1.3 seconds in.
  const marks = {}, logs = [];
  let T = 0, held = false, zoom = 2, last = null;
  const now = () => Math.round((T - 1.3) * 100) / 100;
  const mark = (name) => { marks[name] = now(); };
  const log = (what, detail) => logs.push([now(), what, detail]);

  // The key overlay: where it stands, the keys it shows, and in the README's cut a line beside them.
  const HUD_AT = { desk: [640, 66], low: [640, 690], top: [640, 6], band: [588, 712] };
  let place = 'desk', shown = '';
  const hud = (keys, text, where = place) => {
    if (where !== place) { at(T, (S) => { S.hud.hide(); say(S, ''); }); T += 0.24; place = where; shown = ''; }
    const [x, y] = HUD_AT[where], k = keys ? keys.join() : shown, fresh = k !== shown;
    shown = k;
    at(T, (S) => {
      Object.assign(S.hud.root.style, { left: `${x}px`, top: `${y}px` });
      if (keys && fresh) S.hud.show(keys);
      if (text != null) say(S, text);
    });
  };
  const down = (t) => at(t, (S) => { S.hud.down('Left Click'); E(S).press(S.pointer, clock.now); held = true; });
  const up = (t) => at(t, (S) => { E(S).release(S.pointer, clock.now); held = false; S.hud.up('Left Click'); });
  const go = (to, d = 0.3, arc = 0) => { P.move(T, T + d, to, arc); T += d; };
  const click = (to, d = 0.3, arc = 0) => { go(to, d, arc); T += 0.04; down(T); T += 0.08; up(T); T += 0.05; };
  const drag = (from, to, d, arc = 0) => { go(from, 0.36, 16); T += 0.05; down(T); T += 0.07; go(to, d, arc); T += 0.05; up(T); T += 0.1; };
  const tool = (kind) => click((S) => TB(S).toolAt(kind), 0.25, -12);
  const swatch = (i) => click((S) => TB(S).swatchAt(i), 0.21, 10);
  const pop = (what, ...args) => click((S) => TB(S)[what](...args), 0.23);
  const spin = (n, gap = 0.085) => {
    for (let i = 0; i < Math.abs(n); i++) { at(T, (S) => { S.hud.tap('Scroll', 0.05); E(S).wheel(S.pointer, Math.sign(n)); }); T += gap; }
  };
  const chord = (mod, key, action) => {
    T += 0.1; at(T, (S) => S.hud.down(mod));
    T += 0.1; at(T, (S) => { S.hud.tap(key, 0.1); action(S); });
    T += 0.26; at(T, (S) => S.hud.up(mod));
    T += 0.18;
  };
  // A stroke along points of the photograph, timed as HAND.timed takes it, reached from where the pointer was.
  const draw = (pts, timing, lead = null) => {
    const times = HAND.timed(pts, timing), dur = times[times.length - 1];
    const dist = last ? Math.hypot(pts[0][0] - last[0], pts[0][1] - last[1]) * zoom : 600;
    go(scr(pts[0][0], pts[0][1]), lead ?? clamp(0.04 + dist / 1700, 0.05, 0.3), dist > 160 ? 18 : 0);
    T += 0.015;
    down(T);
    const t0 = T;
    P.draw(t0, t0 + dur, (u, S) => {
      const tt = u * dur;
      let lo = 0, hi = times.length - 1;
      while (hi - lo > 1) { const m = (lo + hi) >> 1; if (times[m] <= tt) lo = m; else hi = m; }
      const f = clamp((tt - times[lo]) / Math.max(times[hi] - times[lo], 1e-9), 0, 1);
      return E(S).toScreen(PH[0] + pts[lo][0] + (pts[hi][0] - pts[lo][0]) * f, PH[1] + pts[lo][1] + (pts[hi][1] - pts[lo][1]) * f);
    });
    T += dur;
    up(T);
    T += 0.02;
    last = pts[pts.length - 1];
  };

  // What gets drawn, in the photograph's own pixels: 500 across, 286 down.
  const BRUSH = { speed: 320, rise: 0.9, fall: 0.6, turn: 0.22, ease: 4 };
  const PEN = { speed: 210, rise: 0.4, fall: 0.85, turn: 0.35, ease: 2 };
  const EVEN = (speed) => ({ speed, rise: 0, fall: 1, turn: 0.1, ease: 1 });
  const title = HAND.place(HAND.TITLE, { origin: [14, 94], size: 20.5, angle: -3, slant: 0.18, seed: 3, wobble: 0.012, step: 0.06 });
  const tilt = (-3 * Math.PI) / 180;
  const below = (u, b) => [14 + u * Math.cos(tilt) - b * Math.sin(tilt), 94 + u * Math.sin(tilt) + b * Math.cos(tilt)];
  const underline = HAND.spline([below(2, 8), below(107, 8), below(212, 8)], 1);
  const sun = HAND.spline(Array.from({ length: 49 }, (_, i) => {
    const f = i / 48, a = Math.PI * (1.15 + 4.8 * f), r = 15 - 12.5 * f;
    return [458 + r * Math.cos(a), 50 + r * Math.sin(a)];
  }), 0.8);
  const rays = [140, 167, 193, 220, 247, 273, 300].map((deg) => {
    const c = Math.cos((deg * Math.PI) / 180), s = Math.sin((deg * Math.PI) / 180);
    return HAND.spline([21, 25, 29.5].map((r) => [458 + r * c, 50 + r * s]), 0.5);
  });
  // The rubbing out runs a radius below the ridge, so the eraser's edge follows the rock.
  const ridge = ridgeOf(PH, 430, 486);
  const ridgeAt = (x) => ridge[clamp(Math.round(x) - 430, 0, ridge.length - 1)];
  const rub = [];
  for (let x = 434; x <= 482; x += 2) {
    const m = (ridgeAt(x + 3) - ridgeAt(x - 3)) / 6, len = Math.hypot(1, m);
    rub.push([x - (m / len) * 16.2, ridgeAt(x) + 16.2 / len]);
  }
  const BIRD = [[-1, 0.15], [-0.62, 0.45], [-0.25, 0.38], [0, 0.02], [0.28, 0.42], [0.62, 0.52], [1.02, 0.22]];
  const birds = [[360, 44, 10, -4], [382, 32, 8, 6], [400, 48, 7.5, -8], [372, 72, 13, 3]]
    .map(([x, y, size, a], i) => HAND.place([BIRD], { origin: [x, y], size, angle: a, seed: 11 + i, wobble: 0.03 })[0]);
  const label = HAND.place(HAND.text('Tre Cime'), { origin: [248, 45], size: 8.2, angle: -1.5, slant: 0.08, seed: 5, wobble: 0.02 });
  const heightText = HAND.place(HAND.text('2,999 m'), { origin: [258, 62], size: 7.5, angle: -1, slant: 0.08, seed: 9, wobble: 0.02 });
  const trail = HAND.spline([[102, 159], [128, 160], [160, 157], [196, 152], [228, 144], [254, 134], [276, 123], [293, 111], [302, 99], [309, 87], [314, 78]], 0.5);
  const dashes = [];
  {
    const at0 = [0];
    for (let i = 1; i < trail.length; i++) at0.push(at0[i - 1] + Math.hypot(trail[i][0] - trail[i - 1][0], trail[i][1] - trail[i - 1][1]));
    const point = (s) => {
      let i = 1;
      while (i < trail.length - 1 && at0[i] < s) i++;
      const f = clamp((s - at0[i - 1]) / Math.max(at0[i] - at0[i - 1], 1e-6), 0, 1);
      return [trail[i - 1][0] + (trail[i][0] - trail[i - 1][0]) * f, trail[i - 1][1] + (trail[i][1] - trail[i - 1][1]) * f];
    };
    for (let s = 0; s + 8 <= at0[at0.length - 1]; s += 13) dashes.push([0, 0.25, 0.5, 0.75, 1].map((f) => point(s + 8 * f)));
  }
  const pole = HAND.spline([[316.4, 72.6], [316.3, 64.0], [316.1, 55.8]], 0.5);
  const pennant = HAND.spline([[316.7, 56.4], [327.4, 59.6], [316.9, 62.6], [316.9, 58.2], [324.2, 59.6], [317.4, 61.0]], 0.5);
  const highlight = HAND.spline([[255, 57.2], [268, 56.6], [284, 57.1], [301, 56.6]], 0.5);
  const mist = HAND.spline([[4, 186], [70, 182], [150, 187], [240, 182.5], [330, 187], [420, 183], [496, 186]], 1);
  const group = [...title.flat(), ...underline];
  const gx = [Math.min(...group.map((q) => q[0])) - 12, Math.max(...group.map((q) => q[0])) + 6];
  const gy = [Math.min(...group.map((q) => q[1])) - 10, Math.max(...group.map((q) => q[1])) + 10];
  const gc = [(gx[0] + gx[1]) / 2, (gy[0] + gy[1]) / 2];
  const sp = (v, e) => Math.sign(v) * Math.pow(Math.abs(v), e);
  const loop = HAND.spline(Array.from({ length: 33 }, (_, i) => {
    const a = -Math.PI * 0.85 + (i / 32) * Math.PI * 2.08;
    return [gc[0] + ((gx[1] - gx[0]) / 2) * sp(Math.cos(a), 0.55), gc[1] + ((gy[1] - gy[0]) / 2) * sp(Math.sin(a), 0.55)];
  }), 1);
  // The ruler's middle line, a ruler's half width and the stroke's offset below the line to rule.
  const ruled = below(107, 8);
  const rulerAt = (S) => {
    const e = E(S), [mx, my] = e.toScreen(PH[0] + ruled[0], PH[1] + ruled[1]), off = 40 + 3.5 * e.view.s * 0.5 + 1.5;
    return [mx - Math.sin(tilt) * off, my + Math.cos(tilt) * off];
  };

  // Open.
  at(0.1, (S) => { S.capture(WINDOWS, 0); S.select(2); });
  at(0.12, (S) => { S.editor = new Editor(S); S.hud.size = 0.84; });
  T = 1.45;
  hud(['Left Click'], 'Click a thumbnail to *edit* it', 'desk');
  go([100, 650], 0.6, -30);
  T += 0.05;
  at(T, (S) => S.hud.down('Left Click'));
  T += 0.08;
  at(T, (S) => { S.hud.up('Left Click'); S.editor.open(S.front(), PH); });
  log('Open', 'Editing panel, Window');
  T += 0.75;

  // Crop to the photograph by two corners.
  mark('crop');
  hud(['Left Click'], 'Drag the corners to *crop*', 'low');
  drag((S) => [E(S).frame[0], E(S).frame[1]], scr(0, 0), 0.55);
  T += 0.36;
  drag((S) => [E(S).frame[2], E(S).frame[3]], scr(500, 286), 0.55);
  log('Crop', `Custom, ${PH[2] - PH[0]} × ${PH[3] - PH[1]}`);
  T += 0.32;

  // The toolbar by its grip to the right side, where it stands up with its tools pointing in.
  mark('toolbar');
  hud(['Left Click'], 'Drag the toolbar by its *grip*', 'top');
  drag((S) => TB(S).gripAt(), [1190, 383], 0.75, -60);
  log('Toolbar', 'Standing along the right edge');
  T += 0.4;

  // A title in ink brush script.
  mark('draw');
  hud(['Left Click'], 'Letter a title with the *ink brush*', 'band');
  tool('brush');
  for (const s of title) draw(s, BRUSH);
  log('Ink brush', 'Alta Via 1');
  T += 0.1;

  // A crayon sun, then zoomed in, the part over the rock rubbed out, so it rises behind the ridge.
  hud(null, 'A sun in yellow *crayon*');
  tool('crayon');
  swatch(3);
  draw(sun, { speed: 280, rise: 0, fall: 1, turn: 0.1, ease: 3 });
  for (const r of rays) draw(r, EVEN(140));
  log('Crayon', 'A yellow sun');
  T += 0.06;
  mark('erase');
  hud(null, 'Zoom in and *erase* along the ridge');
  tool('eraser');
  tool('eraser');
  pop('cellAt', 3);
  tool('eraser');
  go(scr(458, 50), 0.3);
  hud(['Scroll'], null);
  spin(4);
  zoom = 2 * 1.2 ** 4;
  log('Zoom', `${Math.round(zoom * 100)}%`);
  T += 0.22;
  hud(['Left Click'], null);
  draw(HAND.spline(rub, 0.6), EVEN(60), 0.26);
  log('Eraser', `Along the ridge, ${ERASER_WIDTHS[3]} px`);
  T += 0.1;
  hud(['Scroll'], null);
  spin(-4);
  zoom = 2;
  T += 0.28;

  // Birds in a finer pencil; the one too large taken whole by the object eraser.
  hud(['Left Click'], 'Birds in a fine *pencil*');
  tool('pencil');
  tool('pencil');
  pop('cellAt', 0);
  tool('pencil');
  for (const b of birds) draw(b, { speed: 170, rise: 0.5, fall: 0.8, turn: 0.4, ease: 2 });
  log('Pencil', `${birds.length} birds, ${INKS.pencil.widths[0]} px`);
  T += 0.08;
  mark('object');
  hud(null, 'The *object eraser* takes a whole stroke');
  tool('eraser');
  tool('eraser');
  pop('modeAt', 1);
  tool('eraser');
  click(scr(...birds[3][Math.floor(birds[3].length / 2)]), 0.3);
  log('Object eraser', 'One bird removed whole');
  T += 0.15;

  // The peaks named with the ink pen, the trail dashed with the monoline pen.
  mark('label');
  hud(null, 'Label the peaks with the *ink pen*');
  tool('pen');
  swatch(0);
  for (const s of label) draw(s, PEN);
  log('Ink pen', 'Tre Cime');
  T += 0.06;
  hud(null, 'Dash the trail with the *monoline* pen');
  tool('monoline');
  swatch(4);
  for (const d of dashes) draw(d, EVEN(190), 0.04);
  log('Monoline', `The trail, ${dashes.length} dashes`);
  T += 0.08;

  // Zoomed in on the summit: a flag, the height, and the height highlighted; then Ctrl 0 fits the picture again.
  mark('zoom');
  hud(['Scroll'], 'Zoom in for the *flag* and the height');
  go(scr(316, 70), 0.28);
  spin(4);
  zoom = 2 * 1.2 ** 4;
  log('Zoom', `${Math.round(zoom * 100)}%`);
  T += 0.22;
  hud(['Left Click'], null);
  draw(pole, EVEN(60));
  draw(pennant, EVEN(80));
  log('Monoline', 'A flag on the summit');
  tool('pen');
  for (const s of heightText) draw(s, { ...PEN, speed: 85 });
  log('Ink pen', '2,999 m');
  T += 0.05;
  hud(null, '*Highlight* the height');
  tool('highlighter');
  draw(highlight, EVEN(85));
  log('Highlighter', `The height, ${Math.round(INKS.highlighter.opacity * 100)}%`);
  T += 0.1;
  hud(['Ctrl', '0'], '*Ctrl 0* fits the picture again');
  chord('Ctrl', '0', (S) => E(S).key('fit'));
  log('Fit', 'Ctrl 0, 200%');
  zoom = 2;
  T += 0.12;

  // Mist over the water: the brush wider, its opacity lowered, its color white from the grid.
  mark('mist');
  hud(['Left Click'], 'Mist in white at a lower *opacity*');
  tool('brush');
  tool('brush');
  pop('cellAt', 3);
  go((S) => TB(S).knobAt(), 0.26);
  T += 0.04; down(T); T += 0.07;
  go((S) => TB(S).trackAt(0.45), 0.4);
  T += 0.05; up(T);
  log('Ink brush', `${INKS.brush.widths[3]} px, 45%`);
  T += 0.08;
  swatch(5);
  pop('gridAt', 0, 0);
  log('Color', 'White, from the grid');
  swatch(5);
  draw(mist, { speed: 480, rise: 0, fall: 1, turn: 0.1, ease: 8 });
  log('Ink brush', 'Mist over the water');
  T += 0.1;

  // A line ruled under the title, the ruler turned with the wheel to the title's slant.
  mark('ruler');
  hud(null, 'Draw straight along the *ruler*');
  tool('monoline');
  tool('ruler');
  log('Ruler', 'On, level');
  drag([588, 400], (S) => { const q = rulerAt(S); return [q[0] + 60, q[1]]; }, 0.5);
  go(rulerAt, 0.22);
  hud(['Scroll'], null);
  spin(3, 0.16);
  log('Ruler', 'Turned to 3.0°');
  T += 0.25;
  hud(['Left Click'], null);
  draw(underline, EVEN(300), 0.28);
  log('Monoline', 'Along the ruler');
  T += 0.06;
  tool('ruler');

  // The title and its line lassoed, moved up clear of the mountains, and recolored from the grid.
  mark('lasso');
  hud(null, '*Lasso* the title to move and recolor it');
  tool('lasso');
  draw(loop, { speed: 600, rise: 0, fall: 1, turn: 0.05, ease: 8 });
  log('Lasso', `${title.length + 1} strokes selected`);
  drag(scr(gc[0], gc[1]), scr(gc[0] + 10, gc[1] - 24), 0.5, -10);
  log('Move', 'Up, clear of the mountains');
  swatch(5);
  pop('gridAt', 6, 5);
  log('Color', 'Orange, from the grid');
  swatch(5);
  T += 0.12;

  mark('undo');
  hud(['Ctrl', 'Z'], '*Undo* and *redo* to compare');
  chord('Ctrl', 'Z', (S) => E(S).key('undo'));
  log('Undo', 'The new color');
  T += 0.15;
  hud(['Ctrl', 'Y'], null);
  chord('Ctrl', 'Y', (S) => E(S).key('redo'));
  log('Redo', 'The new color');
  T += 0.12;

  // The toolbar folded into its round button, and Done.
  mark('done');
  hud(['Left Click'], '*Fold* the toolbar away');
  click((S) => TB(S).foldAt(), 0.4, 20);
  log('Fold', 'The toolbar into its button');
  T += 0.65;
  hud(null, '*Done* saves and copies it again');
  click((S) => E(S).buttonAt('done'), 0.5, -24);
  log('Done', 'Saved and copied');
  T += 0.2;
  go([560, 420], 0.55, 30);
  at(T, (S) => { say(S, ''); S.hud.hide(); });
  T += 0.5;
  marks.end = now();
  window.EDIT_MARKS = { marks, logs };

  return {
    events,
    pointerAt: (t, S) => (S.editor && t > 0.15 ? P.at(t, S) : { x: 620, y: 430 }),
    cursors: [[0, 'arrow']],
    scroll: () => 0,
    hud: [640, 66],
    tick: (S) => { if (held && S.editor?.visible) S.editor.move(S.pointer, clock.now); },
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
