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
    spans: () => plan.map(([a, b]) => [a, b]),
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
    spans: () => segs.map((s) => [s.t0, s.t1]),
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

// Win Shift S straight into the editing panel, asked for in the chat: the top of the article chosen there, the toolbar
// moved to the side, the photograph zoomed in on and drawn on by hand with a quick and slow hand, the text under it
// highlighted, and the result dropped into the chat and sent.
SCENES.editing = () => {
  const { events, at } = scenario();
  setScroll(stage.desk, 0, 0, null);
  const desk = stage.desk, o = desk.getBoundingClientRect(), k = o.width / desk.offsetWidth || 1;
  const box = (r) => [(r.left - o.left) / k, (r.top - o.top) / k, (r.right - o.left) / k, (r.bottom - o.top) / k];
  const part = (selector) => desk.querySelector(`.viewport > .page ${selector}`);
  const PH = box(part('.hl-hero img').getBoundingClientRect());
  const CARD = box(part('.hl-card').getBoundingClientRect()), DEK = box(part('.dek').getBoundingClientRect());
  const CROP = [Math.round(CARD[0]) - 6, Math.round(CARD[1]) - 6, Math.round(CARD[2]) + 6, Math.round(DEK[3]) + 14];
  const PAPER = [CARD[0], PH[3], CARD[2], CROP[3]];
  // A run of words, line by line, in the photograph's pixels.
  const words = (selector, text) => {
    const node = part(selector).firstChild, i = node.data.indexOf(text), range = document.createRange();
    range.setStart(node, i); range.setEnd(node, i + text.length);
    const lines = [];
    for (const r of range.getClientRects()) {
      const b = box(r), line = lines.find((q) => Math.abs(q[1] - b[1]) < 4);
      if (line) { line[0] = Math.min(line[0], b[0]); line[2] = Math.max(line[2], b[2]); } else lines.push(b);
    }
    return lines.map(([l, t, r, b]) => [l - PH[0], t - PH[1], r - PH[0], b - PH[1]]);
  };
  const E = (S) => S.editor, TB = (S) => S.editor.toolbar;
  const scr = (x, y) => (S) => E(S).toScreen(PH[0] + x, PH[1] + y);
  const P = program([470, 430]);
  // Chapters and a log of what happens when, in seconds of the demo.
  const marks = {}, logs = [], draft = new Spring(0), reply = new Spring(0);
  let T = 0, held = false, zoom = 1, last = null, typedFrom = null, ui = null;
  const now = () => Math.round(T * 100) / 100;
  const mark = (name) => { marks[name] = now(); };
  const log = (what, detail) => { const t = now(); at(T, (S) => logs.push([t, what, typeof detail === 'function' ? detail(S) : detail])); };

  // The key overlay: where it stands, the keys it shows, and in the README's cut a line beside them.
  const HUD_AT = { desk: [640, 22], low: [640, 734], top: [640, 6], band: [588, 734] };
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
  const click = (to, d = 0.26, arc = 0) => { go(to, d, arc); T += 0.035; down(T); T += 0.07; up(T); T += 0.04; };
  const dragTo = (from, to, d, arc = 0) => { go(from, 0.32, 16); T += 0.04; down(T); T += 0.06; go(to, d, arc); T += 0.04; up(T); T += 0.08; };
  const tool = (kind, d = 0.24) => click((S) => TB(S).toolAt(kind), d, -12);
  const swatch = (i, d = 0.18) => click((S) => TB(S).swatchAt(i), d, 10);
  const pop = (what, ...args) => click((S) => TB(S)[what](...args), 0.19);
  const spin = (n, gap = 0.075) => {
    for (let i = 0; i < Math.abs(n); i++) { at(T, (S) => { S.hud.tap('Scroll', 0.05); E(S).wheel(S.pointer, Math.sign(n)); }); T += gap; }
  };
  const chord = (mod, key, action) => {
    T += 0.08; at(T, (S) => S.hud.down(mod));
    T += 0.09; at(T, (S) => { S.hud.tap(key, 0.1); action(S); });
    T += 0.22; at(T, (S) => S.hud.up(mod));
    T += 0.12;
  };
  // A stroke along points of the photograph, timed by HAND.rhythm, reached from where the pointer was: a short hop
  // between the strokes of a word, a longer one to the next thing drawn.
  const draw = (pts, rhythm, { lead = null, pause = 0 } = {}) => {
    const times = HAND.rhythm(pts, rhythm), dur = times[times.length - 1];
    const dist = last ? Math.hypot(pts[0][0] - last[0], pts[0][1] - last[1]) * zoom : 600;
    T += pause;
    go(scr(pts[0][0], pts[0][1]), lead ?? clamp(0.03 + dist / 2600, 0.04, 0.3), dist > 160 ? 18 : 0);
    T += 0.012;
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
    T += 0.012;
    last = pts[pts.length - 1];
  };
  // Handwriting: each letter at a speed of its own, the strokes of a word joined by quick lifts of the pen, a breath
  // between words, and dots and short strokes tapped in.
  const hand = seeded(41);
  const write = (strokes, speed, size) => {
    let end = null;
    for (const s of strokes) {
      let length = 0;
      for (let i = 1; i < s.length; i++) length += Math.hypot(s[i][0] - s[i - 1][0], s[i][1] - s[i - 1][1]);
      const word = end && Math.hypot(s[0][0] - end[0], s[0][1] - end[1]) > size * 0.9;
      const pace = speed * (0.8 + 0.4 * hand());
      draw(s, length < size * 0.45 ? QUICK(pace * 0.7) : PEN(pace), { pause: word ? 0.05 + 0.07 * hand() : 0, lead: end && !word ? 0.025 + 0.025 * hand() : null });
      end = s[s.length - 1];
    }
  };

  // How each kind of mark is moved, in picture pixels a second: the brush quick up and slow down, the pen and pencil
  // quick on the straight and flicked off, washes scribbled loosely, ruled and highlighted lines even.
  const BRUSH = { speed: 300, unit: 8, slow: 0.4, fast: 2.3, rise: 0.45, lead: 5, tail: 6, flick: true };
  const PEN = (speed) => ({ speed, unit: 3, slow: 0.35, fast: 2.6, rise: 0.3, lead: 1.5, tail: 2, flick: true });
  const OUTLINE = { speed: 170, unit: 6, slow: 0.35, fast: 2.6, rise: 0.2, lead: 3, tail: 3, flick: true };
  const WASH = { speed: 280, unit: 4, slow: 0.45, fast: 1.8, rise: 0, lead: 2, tail: 3 };
  const SPIRAL = { speed: 260, unit: 10, slow: 0.55, fast: 1.6, rise: 0, lead: 8, tail: 12 };
  const LOOP = { speed: 760, unit: 25, slow: 0.6, fast: 1.3, rise: 0, lead: 25, tail: 25 };
  const EVEN = (speed, ends = 3) => ({ speed, unit: 1, slow: 1, fast: 1, rise: 0, lead: ends, tail: ends });
  const QUICK = (speed) => ({ ...EVEN(speed, 0.01), flick: true });

  // What gets drawn, in the photograph's own pixels: 500 across, 286 down, and the text below it further down.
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
  // Notes: where the walk starts, the ducks on the lake, the length of the walk under the title, and on the page, the
  // day it goes out; each with an arrow or a swoop of the pen.
  const note = (text, origin, size, angle, seed) => HAND.place(HAND.text(text), { origin, size, angle, slant: 0.12, seed, wobble: 0.025 });
  const arrow = (from, mid, to, head) => {
    const a = Math.atan2(to[1] - mid[1], to[0] - mid[0]), wing = (turn) => [to[0] - head * Math.cos(a + turn), to[1] - head * Math.sin(a + turn)];
    return [HAND.spline([from, mid, to], 0.4), HAND.spline([wing(0.5), to, wing(-0.5)], 0.3)];
  };
  const start = [...note('start', [48, 193], 7.4, -2, 21), ...arrow([76, 181], [80, 174], [82, 166.5], 3.6)];
  const ducks = [...note('ducks!', [234, 266], 7.4, -2, 23), ...arrow([238, 253], [230.5, 246], [223, 241.5], 3.6)];
  const heart = HAND.spline([[281, 254], [277.5, 250.4], [278.6, 247.6], [281.2, 248.6], [281.6, 250.8], [282.6, 248.2], [285.4, 247.8], [285.8, 250.8], [281.2, 254.6]], 0.3);
  const wind = [[[331, 55.4], [335, 54.6], [338.6, 55.8]], [[332, 60.4], [336.6, 59.8], [340, 61.2]]].map((c) => HAND.spline(c, 0.3));
  const days = note('3 days · 38 km', [40, 96], 7, -3, 25);
  const friday = [...note('Friday!', [318, 330], 8.6, -5, 27), HAND.spline([[312, 336.5], [340, 334.6], [372, 330.4]], 0.5)];
  const cloud = HAND.spline([[384, 22], [386, 16], [392, 14], [396, 9], [404, 8], [409, 12], [415, 10], [421, 14], [422, 20], [416, 23], [400, 23.6], [385, 22.4]], 0.5);
  // A sailboat on the water inked in outline, then washed loosely with color.
  const boat = [
    [[145, 223.5], [149, 229.5], [156, 233], [170, 233.6], [182, 231], [190, 226.5], [194, 221.5], [184, 223.6], [170, 224.6], [156, 224.4], [145.5, 223.2]],
    [[168.5, 224], [168.8, 202], [169.2, 179]],
    [[167.6, 182.5], [162, 193], [155, 206], [149.5, 218.5], [158, 219.2], [166.8, 219.4]],
    [[170.2, 185], [176, 196], [183, 208], [188.5, 219], [179, 219.6], [170.4, 219.8]],
    [[138, 238.5], [146, 236.8], [154, 238.8], [162, 237], [170, 239], [178, 237.2], [186, 239.2], [196, 237.4], [202, 238.6]],
  ].map((c) => HAND.spline(c, 0.5));
  const sails = [
    [[166.5, 186], [163.5, 193], [166.5, 195], [158.5, 203], [166.5, 204], [154.5, 211], [166, 211.5], [151.5, 217], [165, 217.5]],
    [[171.5, 190], [172.5, 197], [176.5, 199], [172, 205], [180.5, 207.5], [172, 212], [185, 215.5], [172, 217.5]],
  ].map((c) => HAND.spline(c, 0.5));
  const hull = HAND.spline([[148, 228], [158, 229.8], [170, 230.2], [182, 228.6], [189, 225.5]], 0.5);
  const mist = HAND.spline([[4, 186], [70, 182], [150, 187], [240, 182.5], [330, 187], [420, 183], [496, 186]], 1);
  // The trail from the hotel up to the summit, and the boat's way across the water to the house below it.
  const dashed = (ctrl, dash = 8, period = 13) => {
    const path = HAND.spline(ctrl, 0.5), along = [0];
    for (let i = 1; i < path.length; i++) along.push(along[i - 1] + Math.hypot(path[i][0] - path[i - 1][0], path[i][1] - path[i - 1][1]));
    const point = (s) => {
      let i = 1;
      while (i < path.length - 1 && along[i] < s) i++;
      const f = clamp((s - along[i - 1]) / Math.max(along[i] - along[i - 1], 1e-6), 0, 1);
      return [path[i - 1][0] + (path[i][0] - path[i - 1][0]) * f, path[i - 1][1] + (path[i][1] - path[i - 1][1]) * f];
    };
    const out = [];
    for (let s = 0; s + dash <= along[along.length - 1]; s += period) out.push([0, 0.25, 0.5, 0.75, 1].map((f) => point(s + dash * f)));
    return out;
  };
  const trail = dashed([[102, 159], [128, 160], [160, 157], [196, 152], [228, 144], [254, 134], [276, 123], [293, 111], [302, 99], [309, 87], [314, 78]]);
  const crossing = dashed([[197, 219], [201.5, 205], [204, 191], [205.5, 178], [206, 167]], 7, 11);
  const pole = HAND.spline([[316.4, 72.6], [316.3, 64.0], [316.1, 55.8]], 0.5);
  const pennant = HAND.spline([[316.7, 56.4], [327.4, 59.6], [316.9, 62.6], [316.9, 58.2], [324.2, 59.6], [317.4, 61.0]], 0.5);
  const highlight = HAND.spline([[255, 57.2], [268, 56.6], [284, 57.1], [301, 56.6]], 0.5);
  // A swipe of the highlighter along each line of a run of words.
  const swipes = (lines) => lines.map(([l, t, r, b]) => {
    const y = t + (b - t) * 0.56;
    return HAND.spline([[l - 3, y + 0.6], [(l + r) / 2, y - 0.4], [r + 3, y + 0.3]], 1);
  });
  const highlights = [...swipes(words('h1', 'Alta Via 1')), ...swipes(words('.dek', 'Lago di Braies to Passo Giau'))];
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

  const percent = (S) => `${Math.round(E(S).view.s * 100)}%`;
  const sc = (x, y) => (S) => E(S).toScreen(x, y);

  // The request comes in, and Win Shift S takes the screen straight into the editing panel.
  at(0.3, (S) => S.incoming.to(1, K.chat));
  T = 0.3;
  log('Chat', CHAT.incoming[4]);
  T = 0.8;
  hud(['Win', 'Shift', 'S'], 'Press *Win Shift S*', 'desk');
  T += 0.16; at(T, (S) => S.hud.down('Win'));
  T += 0.07; at(T, (S) => S.hud.down('Shift'));
  T += 0.12;
  at(T, (S) => { S.hud.down('S'); S.editor = new Editor(S); S.editor.openChoose(PH, PAPER); });
  log('Shot', 'Whole screen, into the editing panel');
  T += 0.16; at(T, (S) => S.hud.up('Win', 'Shift', 'S'));
  T += 0.3;

  // The part to keep dragged out across the screen: the photograph and the start of the article under it.
  mark('choose');
  hud(['Left Click'], '*Drag* out the part to keep', 'low');
  go(sc(CROP[0], CROP[1]), 0.4, -20);
  T += 0.03; down(T); T += 0.05;
  go(sc(CROP[2], CROP[3]), 0.6, 14);
  T += 0.04; up(T);
  log('Region', (S) => `Custom, ${E(S).crop[2] - E(S).crop[0]} × ${E(S).crop[3] - E(S).crop[1]}`);

  // The toolbar by its grip to the right side, where it stands up with its tools pointing in.
  mark('toolbar');
  hud(['Left Click'], 'Drag the toolbar by its *grip*', 'top');
  T += 0.2;
  dragTo((S) => TB(S).gripAt(), [1190, 383], 0.66, -60);
  log('Toolbar', 'Standing along the right edge');
  T += 0.3;

  // In close on the photograph, and a title in ink brush script.
  hud(['Scroll'], '*Zoom in* on the photograph', 'band');
  go(scr(250, 14), 0.3);
  spin(2, 0.09);
  zoom = 1.42 * 1.44;
  log('Zoom', percent);
  T += 0.24;
  mark('draw');
  hud(['Left Click'], 'Letter a title with the *ink brush*');
  tool('brush');
  for (const s of title) draw(s, BRUSH);
  log('Ink brush', 'Alta Via 1');
  T += 0.08;

  // A crayon sun, then zoomed in further, the part over the rock rubbed out, so it rises behind the ridge.
  hud(null, 'A sun in yellow *crayon*');
  tool('crayon');
  swatch(3);
  draw(sun, SPIRAL);
  for (const r of rays) draw(r, QUICK(240), { lead: 0.05 });
  log('Crayon', 'A yellow sun');
  T += 0.05;
  mark('erase');
  hud(null, 'Zoom in further to *erase* along the ridge');
  tool('eraser');
  tool('eraser', 0.14);
  pop('cellAt', 3);
  tool('eraser', 0.16);
  go(scr(458, 50), 0.28);
  hud(['Scroll'], null);
  spin(4);
  zoom *= 1.2 ** 4;
  log('Zoom', percent);
  T += 0.2;
  hud(['Left Click'], null);
  draw(HAND.spline(rub, 0.6), EVEN(80, 4), { lead: 0.24 });
  log('Eraser', `Along the ridge, ${ERASER_WIDTHS[3]} px`);
  T += 0.06;
  hud(['Scroll'], null);
  go(scr(458, 50), 0.16);
  spin(-4);
  zoom /= 1.2 ** 4;
  T += 0.24;

  // Birds in a finer pencil; the one too large taken whole by the object eraser.
  hud(['Left Click'], 'Birds in a fine *pencil*');
  tool('pencil');
  tool('pencil', 0.14);
  pop('cellAt', 0);
  tool('pencil', 0.16);
  for (const b of birds) draw(b, { ...PEN(150), slow: 0.4, fast: 2.4, lead: 1.5, tail: 1.5 });
  draw(cloud, { ...OUTLINE, speed: 150 });
  log('Pencil', `${birds.length} birds and a cloud, ${INKS.pencil.widths[0]} px`);
  T += 0.06;
  mark('object');
  hud(null, 'The *object eraser* takes a whole stroke');
  tool('eraser');
  tool('eraser', 0.14);
  pop('modeAt', 1);
  tool('eraser', 0.16);
  click(scr(...birds[3][Math.floor(birds[3].length / 2)]), 0.28);
  log('Object eraser', 'One bird removed whole');
  T += 0.12;

  // The peaks named with the ink pen, the trail dashed with the monoline pen.
  mark('label');
  hud(null, 'Notes by hand with the *ink pen*');
  tool('pen');
  swatch(0, 0.16);
  write(label, 250, 8.2);
  log('Ink pen', 'Tre Cime');
  write(ducks, 250, 7.4);
  log('Ink pen', 'The ducks on the lake');
  T += 0.05;
  hud(null, 'Dash the trail with the *monoline* pen');
  tool('monoline');
  swatch(4, 0.16);
  for (const d of trail) draw(d, QUICK(260), { lead: 0.035 });
  log('Monoline', `The trail, ${trail.length} dashes`);
  T += 0.06;

  // Zoomed in on the summit: a flag, the height, and the height highlighted; then back out to the photograph.
  mark('zoom');
  hud(['Scroll'], 'Zoom in for the *flag* and the height');
  go(scr(300, 66), 0.26);
  spin(3);
  zoom *= 1.2 ** 3;
  log('Zoom', percent);
  T += 0.2;
  hud(['Left Click'], null);
  draw(pole, QUICK(120), { lead: 0.22 });
  draw(pennant, { ...PEN(90), unit: 2, fast: 2 });
  for (const s of wind) draw(s, QUICK(140), { lead: 0.06 });
  log('Monoline', 'A flag on the summit');
  tool('pen');
  write(heightText, 140, 7.5);
  log('Ink pen', '2,999 m');
  T += 0.04;
  hud(null, '*Highlight* the height');
  tool('highlighter');
  draw(highlight, EVEN(110, 4));
  log('Highlighter', `The height, ${Math.round(INKS.highlighter.opacity * 100)}%`);
  T += 0.06;
  hud(['Scroll'], null);
  go(scr(300, 66), 0.2);
  spin(-3);
  zoom /= 1.2 ** 3;
  T += 0.24;

  // Mist over the water: the brush wider, its opacity lowered, its color white from the grid.
  mark('mist');
  hud(['Left Click'], 'Mist in white at a lower *opacity*');
  tool('brush');
  tool('brush', 0.14);
  pop('cellAt', 3);
  go((S) => TB(S).knobAt(), 0.22);
  T += 0.035; down(T); T += 0.06;
  go((S) => TB(S).trackAt(0.45), 0.34);
  T += 0.04; up(T);
  log('Ink brush', `${INKS.brush.widths[3]} px, 45%`);
  T += 0.05;
  swatch(5);
  pop('gridAt', 0, 0);
  log('Color', 'White, from the grid');
  swatch(5, 0.16);
  draw(mist, { ...WASH, speed: 420, unit: 40, fast: 1.5, lead: 30, tail: 30 });
  log('Ink brush', 'Mist over the water');
  T += 0.08;

  // A sailboat in the mist, inked with the pen and washed in loosely with the brush; then its way to the shore.
  mark('boat');
  hud(null, 'Mark *where it starts*');
  tool('pen');
  write(start, 250, 7.4);
  log('Ink pen', 'Where the walk starts');
  hud(null, 'Ink a *sailboat*, then wash it in');
  for (const s of boat) draw(s, OUTLINE);
  log('Ink pen', 'A sailboat on the water');
  tool('brush');
  tool('brush', 0.14);
  pop('cellAt', 0);
  swatch(3, 0.16);
  for (const s of sails) draw(s, WASH);
  swatch(4, 0.18);
  draw(hull, WASH);
  log('Ink brush', `A wash, ${INKS.brush.widths[0]} px, 45%`);
  T += 0.05;
  hud(null, 'Dash its way to the *house*');
  tool('pen');
  swatch(4, 0.16);
  for (const d of crossing) draw(d, QUICK(520), { lead: 0.04 });
  log('Ink pen', 'From the boat to the house');
  draw(heart, { ...PEN(120), unit: 2, fast: 2 });
  T += 0.06;

  // A line ruled under the title, the ruler turned with the wheel to the title's slant.
  mark('ruler');
  hud(null, 'Draw straight along the *ruler*');
  tool('monoline');
  tool('ruler', 0.16);
  log('Ruler', 'On, level');
  dragTo([588, 400], (S) => { const q = rulerAt(S); return [q[0] + 60, q[1]]; }, 0.44);
  go(rulerAt, 0.2);
  hud(['Scroll'], null);
  spin(3, 0.14);
  log('Ruler', 'Turned to 3.0°');
  T += 0.22;
  hud(['Left Click'], null);
  draw(underline, EVEN(340, 12), { lead: 0.24 });
  log('Monoline', 'Along the ruler');
  T += 0.05;
  tool('ruler', 0.3);

  // The title and its line lassoed, moved up clear of the mountains, and recolored purple from the grid.
  mark('lasso');
  hud(null, '*Lasso* the title to move and recolor it');
  tool('lasso');
  draw(loop, LOOP, { lead: 0.2 });
  log('Lasso', `${title.length + 1} strokes selected`);
  dragTo(scr(gc[0], gc[1]), scr(gc[0] + 10, gc[1] - 24), 0.44, -10);
  log('Move', 'Up, clear of the mountains');
  swatch(5);
  pop('gridAt', 3, 4);
  log('Color', 'Purple, from the grid');
  swatch(5, 0.16);
  T += 0.1;
  mark('undo');
  hud(['Ctrl', 'Z'], '*Undo* and *redo* to compare');
  chord('Ctrl', 'Z', (S) => E(S).key('undo'));
  log('Undo', 'The new color');
  T += 0.12;
  hud(['Ctrl', 'Y'], null);
  chord('Ctrl', 'Y', (S) => E(S).key('redo'));
  log('Redo', 'The new color');
  T += 0.08;
  hud(['Left Click'], 'The distance *under the title*');
  tool('pen');
  swatch(0, 0.16);
  write(days, 260, 7);
  log('Ink pen', '3 days · 38 km');
  T += 0.06;

  // The whole of it in view again, and the text under the photograph highlighted.
  hud(['Ctrl', '0'], '*Ctrl 0* fits the picture again');
  chord('Ctrl', '0', (S) => E(S).key('fit'));
  log('Fit', (S) => `Ctrl 0, ${percent(S)}`);
  zoom = 1.42;
  T += 0.22;
  mark('text');
  hud(['Left Click'], '*Highlight* the text under it');
  tool('highlighter');
  for (const s of highlights) draw(s, EVEN(380, 14));
  log('Highlighter', 'Alta Via 1, Lago di Braies to Passo Giau');
  T += 0.05;
  hud(null, 'A note on the page in *red*');
  tool('pen');
  swatch(4, 0.16);
  write(friday, 280, 8.6);
  log('Ink pen', 'Friday!');
  T += 0.08;

  // The toolbar folded into its round button, and Done: the picture lands as a thumbnail.
  mark('done');
  hud(['Left Click'], '*Fold* the toolbar away');
  click((S) => TB(S).foldAt(), 0.36, 20);
  log('Fold', 'The toolbar into its button');
  T += 0.5;
  hud(null, '*Done* saves and copies it');
  click((S) => E(S).buttonAt('done'), 0.4, -24);
  log('Done', 'Saved and copied');
  T += 0.6;
  at(T, (S) => {
    const e = S.editor, crop = e.crop.slice();
    const card = new Card(S, e.bake(), [{ kind: 'custom', rect: crop }, ...WINDOWS], 0);
    S.cards.push(card);
    S.layout(K.reflow);
    for (const s of [card.l, card.t, card.r, card.b, card.radius, card.px, card.py, card.sx, card.sy, card.ring, card.shadow, card.opacity]) s.snap(s.target);
    e.visible = false;
    e.root.style.display = 'none';
    S.capsule.bind(card.regions, 0);
  });
  T += 0.08;

  // Into the chat: dropped on the conversation it waits in the message box, a line is typed, and Enter sends it.
  mark('chat');
  hud(['Left Click'], '*Drag* it into the chat', 'desk');
  go([104, 654], 0.46, 30);
  T += 0.04;
  at(T, (S) => { S.hud.down('Left Click'); drag(S); });
  T += 0.06;
  go([1010, 430], 0.9, -70);
  T += 0.05;
  at(T, (S) => {
    S.hud.up('Left Click');
    release(S, (sprite) => {
      const crop = sprite.card.region().rect, cw = crop[2] - crop[0], ch = crop[3] - crop[1];
      const view = (w, h) => {
        const k = Math.max(w / cw, h / ch), copy = cloneDeep(sprite.card.snapshot);
        Object.assign(copy.style, { transformOrigin: '0 0', transform: `translate(${(w - cw * k) / 2}px, ${(h - ch * k) / 2}px) scale(${k}) translate(${-crop[0]}px, ${-crop[1]}px)` });
        return copy;
      };
      const chip = S.desk.querySelector('.composer .dchip'), shot = S.parts.shot, h = Math.round((228 * ch) / cw);
      chip.innerHTML = ''; chip.appendChild(view(74, 64));
      shot.style.height = `${h}px`;
      shot.innerHTML = ''; shot.appendChild(view(228, h));
      draft.to(1, K.chat, 0.08);
    });
  });
  log('Drop', 'Into the message box in Relay');
  go([1168, 600], 0.4, -20);
  mark('send');
  hud(['Enter'], 'Add a line and press *Enter*');
  T += 0.1;
  at(T, () => { typedFrom = clock.now; });
  T += CHAT.sent.length / 26 + 0.16;
  at(T, (S) => { S.hud.tap('Enter', 0.1); typedFrom = null; draft.to(0, K.chat); S.chat.to(1, K.chat, 0.04); });
  log('Send', 'Posted in #field-notes');
  T += 0.5;
  at(T, (S) => { S.typing = [clock.now, clock.now + 0.75]; });
  T += 0.75;
  at(T, () => reply.to(1, K.chat));
  log('Chat', CHAT.reply[4]);
  T += 0.9;
  at(T, (S) => { say(S, ''); S.hud.hide(); });
  T += 0.4;
  marks.end = now();
  window.EDIT_MARKS = { marks, logs };

  return {
    events,
    pointerAt: (t, S) => P.at(t, S),
    spans: P.spans,
    cursors: [[0, 'arrow']],
    scroll: () => 0,
    hud: HUD_AT.desk,
    setup: (S) => { S.hud.size = 0.84; },
    tick: (S) => {
      if (held && S.editor?.visible) S.editor.move(S.pointer, clock.now);
      carry(S, OVER_CHAT);
    },
    // The message box as the shot waits in it and the line is typed, and the reply.
    render: (S) => {
      const q = (selector) => S.desk.querySelector(selector);
      ui = ui || { composer: q('.composer'), draft: q('.composer .draft'), ph: q('.composer .ph'), typed: q('.composer .typed'), send: q('.composer .send'), msgs: q('.msgs'), reply: q('.reply') };
      const d = Math.max(draft.value, 0);
      ui.composer.style.height = `${64 + 76 * d}px`;
      ui.draft.style.height = `${76 * d}px`;
      ui.msgs.style.bottom = `${96 + 76 * d}px`;
      const n = typedFrom == null ? -1 : clamp(Math.floor((clock.now - typedFrom) * 26), 0, CHAT.sent.length);
      ui.ph.style.display = n >= 0 ? 'none' : '';
      ui.typed.style.display = n >= 0 ? 'block' : 'none';
      if (n >= 0) ui.typed.innerHTML = `${CHAT.sent.slice(0, n)}<i></i>`;
      ui.send.classList.toggle('on', n > 0);
      ui.reply.style.height = `${Math.max(reply.value, 0) * ui.reply.firstElementChild.offsetHeight}px`;
      ui.reply.style.opacity = clamp(reply.value * 1.4 - 0.2, 0, 1);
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
