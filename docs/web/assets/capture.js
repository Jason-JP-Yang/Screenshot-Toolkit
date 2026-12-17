// Screenshots of this page, taken the way Screenshot Toolkit takes them: PrtSc (or a keycap on the page) flashes the
// screen, and the screen itself shrinks into a thumbnail in the bottom-left corner. Thumbnails stack into a deck,
// the region bar picks Fullscreen, No Menu Bar, or the window under view (← and →), hovering keeps them, a swipe
// left dismisses one, and each slides away after three seconds. A thumbnail answers the pointer only once it has
// landed; clicking it doubles it in place, until three seconds pass, the page scrolls, or a click lands elsewhere. Springs, sizes, and timings are the program's own,
// from include/sstk/config and docs/media/source/engine.js.
const Capture = (() => {
  const TAU = Math.PI * 2;
  const K = {
    flashFall: [0.62, 1], flight: [0.5, 0.86], reflow: [0.42, 0.86], morph: [0.36, 0.86], exit: [0.38, 1],
    fade: [0.16, 1], quick: [0.09, 1], capEnter: [0.42, 0.78], capLeave: [0.26, 1], pillLead: [0.24, 0.8],
    pillTrail: [0.34, 0.84], capResize: [0.42, 0.74], slide: [0.34, 0.82], pillMorph: [0.4, 0.8],
  };
  const DWELL = 3, MAX_W = 340, MAX_H = 160, MARGIN = 16, ZOOM = 2, ZOOM_HOLD = 3;
  const LABEL_FONT = '"Segoe UI Variable Display", "Segoe UI", system-ui, sans-serif';
  const svgns = 'http://www.w3.org/2000/svg';
  const clamp = (v, a, b) => Math.min(Math.max(v, a), b);
  const smooth = (u) => u * u * (3 - 2 * u);

  let now = 0;
  const springs = new Set();
  let timers = [];

  function springStep(x, v, target, spec, dt) {
    const w0 = TAU / spec[0];
    const z = spec[1];
    const a = x - target;
    if (z < 1) {
      const wd = w0 * Math.sqrt(1 - z * z);
      const e = Math.exp(-z * w0 * dt);
      const c = Math.cos(wd * dt), s = Math.sin(wd * dt);
      const B = (v + z * w0 * a) / wd;
      return [target + e * (a * c + B * s), e * (-z * w0 * (a * c + B * s) + (-a * wd * s + B * wd * c))];
    }
    const e = Math.exp(-w0 * dt);
    const B = v + w0 * a;
    return [target + (a + B * dt) * e, (B - w0 * (a + B * dt)) * e];
  }

  class Spring {
    constructor(value = 0) {
      this.x = value; this.v = 0; this.target = value; this.spec = K.fade; this.queue = [];
      springs.add(this);
    }
    snap(value) { this.x = value; this.v = 0; this.target = value; this.queue = []; return this; }
    to(target, spec, delay = 0) {
      if (delay > 0) {
        this.queue.push({ at: now + delay, target, spec });
        this.queue.sort((a, b) => a.at - b.at);
      } else { this.queue = []; this.target = target; this.spec = spec; }
      return this;
    }
    step(dt) {
      while (this.queue.length && this.queue[0].at <= now) {
        const q = this.queue.shift();
        this.target = q.target; this.spec = q.spec;
      }
      if (this.x === this.target && this.v === 0) return;
      [this.x, this.v] = springStep(this.x, this.v, this.target, this.spec, dt);
      if (Math.abs(this.x - this.target) < 1e-4 && Math.abs(this.v) < 1e-3) { this.x = this.target; this.v = 0; }
    }
    get value() { return this.x; }
    get goal() { return this.queue.length ? this.queue[this.queue.length - 1].target : this.target; }
    get resting() { return this.x === this.target && this.v === 0 && !this.queue.length; }
    dispose() { springs.delete(this); }
  }

  const later = (delay, fn) => timers.push({ at: now + delay, fn });

  function el(tag, cls, parent) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (parent) parent.appendChild(e);
    return e;
  }
  function svgEl(tag, attributes, parent) {
    const e = document.createElementNS(svgns, tag);
    for (const [k, v] of Object.entries(attributes)) e.setAttribute(k, v);
    if (parent) parent.appendChild(e);
    return e;
  }

  const measureCtx = document.createElement('canvas').getContext('2d');
  function measure(text) {
    measureCtx.font = `600 13px ${LABEL_FONT}`;
    const m = measureCtx.measureText(text);
    const cap = measureCtx.measureText('H').actualBoundingBoxAscent || 9.3;
    return { left: -m.actualBoundingBoxLeft, width: m.actualBoundingBoxRight + m.actualBoundingBoxLeft, cap };
  }

  // A mini screen with the region filled in, from the shot's real geometry.
  function glyph(parent, spec, rgb, alpha) {
    const g = svgEl('g', {}, parent);
    let sw = 20, sh = sw / spec.aspect;
    if (sh > 15) { sh = 15; sw = sh * spec.aspect; }
    const ox = Math.round((38 - sw) / 2), oy = Math.round((28 - sh) / 2);
    sw = Math.round(sw); sh = Math.round(sh);
    const gutter = 2.1, ix = ox + gutter, iy = oy + gutter, iw = sw - 2 * gutter, ih = sh - 2 * gutter;
    let fl = Math.round(ix + spec.l * iw), fr = Math.round(ix + spec.r * iw), ft = Math.round(iy + spec.t * ih), fb = Math.round(iy + spec.b * ih);
    if (spec.gap === 'top') ft = Math.round(iy) + 3;
    if (fr - fl < 2.2) fr = fl + 2.2;
    if (fb - ft < 2.2) fb = ft + 2.2;
    const fill = `rgba(${rgb},${alpha})`;
    svgEl('rect', { x: ox + 0.55, y: oy + 0.55, width: sw - 1.1, height: sh - 1.1, rx: 2.25, fill: 'none', stroke: fill, 'stroke-width': 1.1 }, g);
    svgEl('rect', { x: fl, y: ft, width: fr - fl, height: fb - ft, rx: 1, fill }, g);
    return { g, inkLeft: ox, inkRight: ox + sw, inkTop: oy, inkBottom: oy + sh };
  }

  // ------------------------------------------------------------ the copy of the page
  // A demo's video is copied as the frame it shows, so the shot holds that moment.
  function frameOf(video) {
    const c = document.createElement('canvas');
    c.className = video.className;
    c.width = video.videoWidth || 1;
    c.height = video.videoHeight || 1;
    c.style.cssText = 'display:block;width:100%;height:auto';
    try { if (video.readyState >= 2) c.getContext('2d').drawImage(video, 0, 0); } catch { /* the copy stays blank */ }
    return c;
  }

  function copyOf(node, r) {
    const copy = node.cloneNode(true);
    Object.assign(copy.style, { position: 'absolute', left: `${r.left}px`, top: `${r.top}px`, width: `${r.width}px`, height: `${r.height}px`, margin: '0' });
    const pins = node.querySelectorAll('.pin'), pinCopies = copy.querySelectorAll('.pin');
    pins.forEach((pin, i) => {
      const scaled = pin.style.transform;
      pin.style.transform = 'none';
      const p = pin.getBoundingClientRect();
      pin.style.transform = scaled;
      Object.assign(pinCopies[i].style, { position: 'absolute', left: `${p.left - r.left}px`, top: `${p.top - r.top}px`, width: `${p.width}px`, height: `${p.height}px` });
    });
    const canvases = node.querySelectorAll('canvas'), canvasCopies = copy.querySelectorAll('canvas');
    canvases.forEach((canvas, i) => {
      const c = document.createElement('canvas');
      c.className = canvas.className;
      c.width = canvas.width;
      c.height = canvas.height;
      try {
        const ctx = c.getContext('2d');
        if (canvas.matches('[data-sensor]')) Sensor.paint(ctx);
        else ctx.drawImage(canvas, 0, 0);
      } catch { /* the copy stays blank */ }
      canvasCopies[i].replaceWith(c);
    });
    const videos = node.querySelectorAll('video'), videoCopies = copy.querySelectorAll('video');
    videos.forEach((video, i) => {
      if (video.classList.contains('is-off')) videoCopies[i].remove();
      else videoCopies[i].replaceWith(video.readyState >= 2 ? frameOf(video) : Object.assign(new Image(), { src: video.poster, style: 'display:block;width:100%' }));
    });
    const marks = ['id', 'data-nav', 'data-window', 'data-press', 'data-scrub', 'data-steps', 'data-pan', 'data-chapter', 'data-chapter-src', 'data-rail',
      'data-flight', 'data-split', 'data-fit', 'data-marquee', 'data-hero', 'data-menu'];
    for (const e of [copy, ...copy.querySelectorAll('*')]) for (const m of marks) e.removeAttribute(m);
    copy.setAttribute('aria-hidden', 'true');
    copy.inert = true;
    return copy;
  }

  function snapshot(W, H) {
    const snap = el('div', 'snap');
    Object.assign(snap.style, { width: `${W}px`, height: `${H}px`, background: getComputedStyle(document.body).backgroundColor });
    for (const part of document.querySelectorAll('main > section, body > footer')) {
      const r = part.getBoundingClientRect();
      if (r.bottom <= 0 || r.top >= H) continue;
      snap.appendChild(copyOf(part, r));
    }
    for (const sel of ['.frame-line', '[data-flight]', '[data-rail]', '[data-nav]']) {
      const part = document.querySelector(sel);
      if (part && getComputedStyle(part).display !== 'none') snap.appendChild(copyOf(part, part.getBoundingClientRect()));
    }
    return snap;
  }

  function regionsNow(W, H) {
    const out = [{ kind: 'full', name: 'Fullscreen', rect: [0, 0, W, H] }];
    const nav = document.querySelector('[data-nav]');
    const navBottom = nav ? Math.round(nav.getBoundingClientRect().bottom) : 0;
    if (navBottom > 0 && navBottom < H) out.push({ kind: 'nomenu', name: 'No Menu Bar', rect: [0, navBottom, W, H], gap: 'top' });
    let best = null, bestArea = 0;
    for (const w of document.querySelectorAll('[data-window]')) {
      const r = w.getBoundingClientRect();
      const l = Math.max(r.left, 0), t = Math.max(r.top, navBottom), rr = Math.min(r.right, W), b = Math.min(r.bottom, H);
      if (rr - l < 60 || b - t < 60) continue;
      const area = (rr - l) * (b - t);
      if (area < r.width * r.height * 0.5) continue;
      if (area > bestArea) { bestArea = area; best = [l, t, rr, b].map(Math.round); }
    }
    if (best) out.push({ kind: 'window', name: 'Window', rect: best });
    const seen = new Set();
    return out.filter((region) => {
      const key = region.rect.join();
      if (seen.has(key)) return false;
      seen.add(key);
      return true;
    });
  }

  // ------------------------------------------------------------ state
  let layer, shadowLayer, cardLayer, flashEl, capsule;
  let cards = [], exiting = [];
  let flashAt = -10;
  let hoverCard = null, hoverCapsule = false, gesture = null, zoomed = null, zoomUntil = 0;
  const front = () => cards[cards.length - 1];

  function thumbSize(rect) {
    const w = rect[2] - rect[0], h = rect[3] - rect[1];
    const fit = Math.min(1, MAX_W / w, MAX_H / h);
    return [Math.max(Math.round(w * fit), 1), Math.max(Math.round(h * fit), 1)];
  }

  class Card {
    constructor(snap, regions, W, H) {
      this.snap = snap; this.regions = regions; this.sel = 0; this.W = W; this.H = H;
      this.springs = [];
      const s = (v) => { const sp = new Spring(v); this.springs.push(sp); return sp; };
      this.l = s(0); this.t = s(0); this.r = s(W); this.b = s(H);
      this.radius = s(0); this.px = s(0); this.py = s(0); this.sx = s(1); this.sy = s(1);
      this.ring = s(0); this.shadow = s(0); this.opacity = s(1); this.slide = s(0);
      this.shadowEl = el('div', 'shot-shadow', shadowLayer);
      this.root = el('div', 'shot', cardLayer);
      this.clip = el('div', 'shot-clip', this.root);
      this.plane = el('div', 'shot-plane', this.clip);
      Object.assign(this.plane.style, { width: `${W}px`, height: `${H}px` });
      this.plane.appendChild(snap);
      this.ringEl = el('div', 'shot-ring', this.clip);
      this.deadline = now + DWELL;
      this.zoom = 1; this.front = false; this.landed = false;
      this.clip.style.pointerEvents = 'none';
      bindPointer(this);
    }

    source() { return this.regions[this.sel].rect; }
    displaySize() {
      const [w, h] = thumbSize(this.source());
      if (this.zoom === 1) return [w, h];
      const H = document.documentElement.clientHeight, W = document.documentElement.clientWidth;
      const z = Math.max(1, Math.min(this.zoom, (W - 2 * MARGIN) / w, (H - 2 * MARGIN - 60) / h));
      return [Math.round(w * z), Math.round(h * z)];
    }

    moveTo(rect, depth, spec, delay, inFlight) {
      const src = this.source();
      const w = rect.r - rect.l, h = rect.b - rect.t;
      const sx = w / (src[2] - src[0]), sy = h / (src[3] - src[1]);
      this.l.to(rect.l, spec, delay); this.t.to(rect.t, spec, delay); this.r.to(rect.r, spec, delay); this.b.to(rect.b, spec, delay);
      this.radius.to(12, spec, delay);
      this.px.to(rect.l - src[0] * sx, spec, delay); this.py.to(rect.t - src[1] * sy, spec, delay);
      this.sx.to(sx, spec, delay); this.sy.to(sy, spec, delay);
      const decoration = inFlight ? 0.22 : 0;
      const shown = depth <= 2;
      this.ring.to(1, K.fade, decoration);
      const slim = clamp(Math.min(w, h) / 40, 0.5, 1);
      this.shadow.to(!shown ? 0 : (depth === 0 ? 1 : 0.5) * slim, K.fade, decoration);
      this.opacity.to(shown ? 1 - depth * 0.14 : 0, K.fade);
      this.front = depth === 0;
    }

    render() {
      const l = this.l.value, t = this.t.value, r = this.r.value, b = this.b.value;
      // It takes the pointer only once it has come down into the corner, not on its way there.
      if (!this.landed && Math.abs(l - this.l.goal) + Math.abs(t - this.t.goal) + Math.abs(r - this.r.goal) + Math.abs(b - this.b.goal) < 3) this.landed = true;
      this.clip.style.pointerEvents = this.front && this.landed && cards.includes(this) ? 'auto' : 'none';
      const w = Math.max(r - l, 1), h = Math.max(b - t, 1);
      const rad = this.radius.value, op = clamp(this.opacity.value, 0, 1), slide = this.slide.value;
      this.root.style.transform = `translateX(${slide}px)`;
      this.root.style.opacity = op;
      Object.assign(this.clip.style, { left: `${l}px`, top: `${t}px`, width: `${w}px`, height: `${h}px`, borderRadius: `${rad}px` });
      this.plane.style.transform = `translate(${this.px.value - l}px, ${this.py.value - t}px) scale(${this.sx.value}, ${this.sy.value})`;
      this.ringEl.style.borderRadius = `${rad}px`;
      this.ringEl.style.boxShadow = `inset 0 0 0 2px rgba(255,255,255,${clamp(this.ring.value, 0, 1)})`;
      const sa = clamp(this.shadow.value, 0, 1) * op;
      Object.assign(this.shadowEl.style, {
        left: `${l + slide}px`, top: `${t}px`, width: `${w}px`, height: `${h}px`, borderRadius: `${rad}px`,
        boxShadow: `0 5px 18px rgba(0,0,0,${0.26 * sa}), 0 1px 3px rgba(0,0,0,${0.14 * sa})`,
      });
    }

    get moving() { return this.springs.some((s) => !s.resting); }

    dispose() {
      this.root.remove();
      this.shadowEl.remove();
      for (const s of this.springs) s.dispose();
      if (hoverCard === this) hoverCard = null;
      if (zoomed === this) zoomed = null;
    }
  }

  function bindPointer(card) {
    const clip = card.clip;
    clip.addEventListener('pointerenter', () => { hoverCard = card; });
    clip.addEventListener('pointerleave', () => { if (hoverCard === card) hoverCard = null; });
    clip.addEventListener('pointerdown', (e) => {
      if (card !== front() || e.button !== 0) return;
      e.preventDefault();
      clip.setPointerCapture(e.pointerId);
      gesture = { card, id: e.pointerId, x: e.clientX, y: e.clientY, moved: false, lastX: e.clientX, lastT: performance.now(), vx: 0 };
    });
    clip.addEventListener('pointermove', (e) => {
      if (!gesture || gesture.id !== e.pointerId) return;
      const dx = e.clientX - gesture.x;
      if (Math.abs(dx) > 5 || Math.abs(e.clientY - gesture.y) > 5) gesture.moved = true;
      const t = performance.now();
      gesture.vx = (e.clientX - gesture.lastX) / Math.max((t - gesture.lastT) / 1000, 1e-3);
      gesture.lastX = e.clientX; gesture.lastT = t;
      card.slide.snap(dx < 0 ? dx : dx * 0.12);
      wake();
    });
    const end = (e) => {
      if (!gesture || gesture.id !== e.pointerId) return;
      const g = gesture;
      gesture = null;
      const dx = e.clientX - g.x;
      if (!g.moved && e.type === 'pointerup') { card.slide.to(0, K.slide); setZoom(zoomed === card ? null : card); }
      else if (dx < -60 || g.vx < -700) exit(card, 0.9);
      else card.slide.to(0, K.slide);
      wake();
    };
    clip.addEventListener('pointerup', end);
    clip.addEventListener('pointercancel', end);
  }

  // ------------------------------------------------------------ the region bar
  class Capsule {
    constructor(parent) {
      this.x = new Spring(0); this.y = new Spring(0); this.opacity = new Spring(0); this.width = new Spring(34);
      this.pl = new Spring(3); this.pr = new Spring(41);
      this.targetX = 0; this.targetY = 0; this.placed = false; this.visible = false;
      this.segments = []; this.retiring = []; this.sel = 0;
      this.root = el('div', 'cap', parent);
      this.shadowEl = el('div', 'cap-shadow', this.root);
      this.frame = el('div', 'cap-frame', this.root);
      this.inner = el('div', 'cap-inner', this.frame);
      el('div', 'cap-glass', this.inner);
      this.light = svgEl('svg', { class: 'cap-layer', width: 700, height: 34 }, this.inner);
      this.pill = el('div', 'cap-pill', this.inner);
      this.dark = svgEl('svg', { width: 700, height: 34, style: 'position:absolute;left:0;top:0' }, this.pill);
      this.root.addEventListener('pointerenter', () => { hoverCapsule = true; });
      this.root.addEventListener('pointerleave', () => { hoverCapsule = false; });
      this.root.addEventListener('click', (e) => {
        const x = e.clientX - this.root.getBoundingClientRect().left;
        const i = this.segments.findIndex((s, k) => x >= s.x.target && x < s.x.target + this.widthOf(s, k));
        if (i >= 0) choose(i);
      });
    }

    makeSegment(region, W, H) {
      const s = { key: `${region.kind}:${region.rect.join()}`, x: new Spring(0), iconA: new Spring(1), labelA: new Spring(0), placed: false };
      const [l, t, r, b] = region.rect;
      const spec = { aspect: W / H, l: l / W, t: t / H, r: r / W, b: b / H, gap: region.gap };
      s.lightG = svgEl('g', {}, this.light);
      s.darkG = svgEl('g', {}, this.dark);
      glyph(s.lightG, spec, '255,255,255', 0.74);
      const dg = glyph(s.darkG, spec, '22,23,26', 1);
      s.darkGlyph = dg.g;
      s.labelG = svgEl('g', {}, s.darkG);
      const m = measure(region.name);
      const center = (dg.inkTop + dg.inkBottom) / 2;
      const x = dg.inkRight + 6;
      const text = svgEl('text', { x: x - m.left, y: center + m.cap / 2, fill: '#16171a', 'font-family': LABEL_FONT, 'font-weight': 600, 'font-size': 13 }, s.labelG);
      text.textContent = region.name;
      s.activeWidth = x + m.width + dg.inkLeft;
      return s;
    }

    widthOf(s, i) { return i === this.sel ? s.activeWidth : 38; }

    // The button under the point, for the page's pointer to close around: a region's icon, or the chosen one's pill.
    segmentAt(px, py) {
      const x0 = this.x.value, y0 = this.y.value, rx = px - x0;
      for (let i = 0; i < this.segments.length; i++) {
        const s = this.segments[i], w = this.widthOf(s, i), sx = s.x.value;
        if (rx >= sx && rx < sx + w) return { left: x0 + sx, top: y0 + 3, width: w, height: 28 };
      }
      return py >= y0 && py <= y0 + 34 ? { left: x0, top: y0, width: this.width.value, height: 34 } : null;
    }

    arrange(immediate) {
      let x = 3;
      this.segments.forEach((s, i) => {
        if (immediate || !s.placed) { s.x.snap(x); s.placed = true; } else s.x.to(x, K.slide);
        x += this.widthOf(s, i);
      });
      const chosen = this.segments[this.sel];
      const left = chosen.x.target, right = left + chosen.activeWidth;
      if (immediate) { this.width.snap(x + 3); this.pl.snap(left); this.pr.snap(right); }
      else {
        this.width.to(x + 3, K.capResize);
        const movingRight = right > this.pr.target;
        this.pl.to(left, movingRight ? K.pillTrail : K.pillLead);
        this.pr.to(right, movingRight ? K.pillLead : K.pillTrail);
      }
    }

    retire(s) {
      s.iconA.to(0, K.quick); s.labelA.to(0, K.quick);
      this.retiring.push(s);
      later(0.3, () => {
        s.lightG.remove(); s.darkG.remove();
        for (const sp of [s.x, s.iconA, s.labelA]) sp.dispose();
        this.retiring = this.retiring.filter((r) => r !== s);
      });
    }

    bind(regions, selected, W, H) {
      if (regions.length < 2) { this.hide(); return; }
      const wasVisible = this.visible;
      const next = [];
      for (const region of regions) {
        const key = `${region.kind}:${region.rect.join()}`;
        const i = this.segments.findIndex((s) => s && s.key === key);
        if (i >= 0) { next.push(this.segments[i]); this.segments[i] = null; }
        else { const s = this.makeSegment(region, W, H); s.iconA.snap(wasVisible ? 0 : 1); next.push(s); }
      }
      for (const s of this.segments) if (s) this.retire(s);
      this.segments = next;
      this.sel = clamp(selected, 0, next.length - 1);
      this.visible = true;
      next.forEach((s, i) => {
        const chosen = i === this.sel;
        if (wasVisible) { s.iconA.to(1, K.fade, 0.05); s.labelA.to(chosen ? 1 : 0, chosen ? K.fade : K.quick, chosen ? 0.05 : 0); }
        else { s.iconA.snap(1); s.labelA.snap(chosen ? 1 : 0); }
      });
      if (wasVisible) { this.arrange(false); this.opacity.to(1, K.fade); }
      else {
        this.arrange(true);
        this.x.snap(this.targetX); this.y.snap(this.targetY + 10); this.opacity.snap(0);
        this.opacity.to(1, K.fade, 0.14); this.y.to(this.targetY, K.capEnter, 0.14);
      }
    }

    moveTo(x, y) {
      const first = !this.placed;
      this.placed = true;
      this.targetX = x; this.targetY = y;
      if (first || !this.visible) { this.x.snap(x); this.y.snap(this.visible ? y : y + 10); return; }
      this.x.to(x, K.reflow); this.y.to(y, K.reflow);
    }

    select(index) {
      if (index === this.sel) return;
      this.segments[this.sel].labelA.to(0, K.quick);
      this.sel = index;
      this.segments[index].labelA.to(1, K.fade, 0.05);
      this.arrange(false);
    }

    hide() {
      this.visible = false;
      this.opacity.to(0, K.capLeave);
      this.y.to(this.targetY + 10, K.capLeave);
    }

    get active() { return this.visible || this.opacity.value > 0.002 || this.retiring.length > 0; }

    render() {
      const w = this.width.value;
      this.root.style.transform = `translate(${this.x.value}px, ${this.y.value}px)`;
      this.root.style.opacity = clamp(this.opacity.value, 0, 1);
      this.root.style.pointerEvents = this.visible ? 'auto' : 'none';
      this.frame.style.width = `${w}px`;
      this.inner.style.width = `${Math.max(w - 2, 0)}px`;
      this.shadowEl.style.width = `${w}px`;
      for (const s of [...this.segments, ...this.retiring]) {
        const ia = clamp(s.iconA.value, 0, 1);
        s.lightG.setAttribute('transform', `translate(${s.x.value} 3)`);
        s.lightG.setAttribute('opacity', ia);
        s.darkG.setAttribute('transform', `translate(${s.x.value} 3)`);
        s.darkGlyph.setAttribute('opacity', ia);
        s.labelG.setAttribute('opacity', clamp(s.labelA.value, 0, 1));
      }
      const pl = this.pl.value, pr = Math.max(this.pr.value, pl);
      this.pill.style.clipPath = `inset(3px ${700 - pr}px 3px ${pl}px round 14px)`;
    }
  }

  // ------------------------------------------------------------ the deck
  function ensureLayer() {
    if (layer) return;
    layer = el('div', 'shots', document.body);
    layer.setAttribute('aria-hidden', 'true');
    shadowLayer = el('div', '', layer);
    cardLayer = el('div', '', layer);
    capsule = new Capsule(layer);
    flashEl = el('div', 'flash', document.body);
  }

  function layout(spec = K.reflow, flying = null) {
    while (cards.length > 4) cards.shift().dispose();
    const n = cards.length;
    if (!n) return;
    const H = document.documentElement.clientHeight;
    const rectForSize = ([w, h]) => ({ l: MARGIN, t: H - MARGIN - h, r: MARGIN + w, b: H - MARGIN });
    const fr = rectForSize(front().displaySize());
    cards.forEach((card, i) => {
      const depth = n - 1 - i;
      let rect = fr;
      if (depth > 0) {
        const own = rectForSize(card.displaySize());
        const level = Math.min(depth, 3);
        const keep = 1 - 0.055 * level;
        const w = (own.r - own.l) * keep, h = (own.b - own.t) * keep;
        const l = own.l + ((own.r - own.l) - w) / 2;
        const t = Math.min(fr.t - 9 * level, fr.b - h - 9 * level);
        rect = { l, t, r: l + w, b: t + h };
      }
      if (card === flying) card.moveTo(rect, depth, K.flight, 0.02, true);
      else card.moveTo(rect, depth, spec, 0, false);
    });
    capsule.moveTo(fr.l, Math.round(Math.min(H - MARGIN - MAX_H, fr.t) - 9 * Math.min(n - 1, 2) - 10 - 34));
  }

  // The front thumbnail doubled where it lies, growing up and to the right from its corner, and back.
  function setZoom(card) {
    if (zoomed === card) return;
    if (zoomed) zoomed.zoom = 1;
    zoomed = card && card === front() ? card : null;
    if (zoomed) { zoomed.zoom = ZOOM; zoomUntil = now + ZOOM_HOLD; }
    else if (cards.length) front().deadline = Math.max(front().deadline, now + DWELL);
    layout(K.morph);
    wake();
  }
  addEventListener('pointerdown', (e) => {
    if (zoomed && !(e.target instanceof Element && e.target.closest('.shot-clip, .cap'))) setZoom(null);
  }, true);
  addEventListener('wheel', () => { if (zoomed) setZoom(null); }, { passive: true });
  addEventListener('scroll', () => { if (zoomed) setZoom(null); }, { passive: true });

  function exit(card, opacity) {
    if (zoomed === card) { zoomed = null; card.zoom = 1; }
    cards = cards.filter((c) => c !== card);
    exiting.push(card);
    card.slide.to(-(card.r.target + 48), K.exit);
    card.opacity.to(opacity, K.fade);
    card.clip.style.pointerEvents = 'none';
    later(0.7, () => { card.dispose(); exiting = exiting.filter((c) => c !== card); });
    if (cards.length) {
      layout(K.reflow);
      const f = front();
      capsule.bind(f.regions, f.sel, f.W, f.H);
    } else capsule.hide();
    wake();
  }

  function choose(index) {
    const card = front();
    if (!card || index === card.sel || index < 0 || index >= card.regions.length) return;
    card.sel = index;
    capsule.select(index);
    layout(K.morph);
    card.deadline = now + DWELL;
    wake();
  }

  function shoot(origin) {
    ensureLayer();
    if (zoomed) { zoomed.zoom = 1; zoomed = null; }
    const W = document.documentElement.clientWidth, H = document.documentElement.clientHeight;
    const regions = regionsNow(W, H);
    const snap = snapshot(W, H);
    flashAt = now;
    const card = new Card(snap, regions, W, H);
    cards.push(card);
    layout(K.reflow, card);
    capsule.bind(regions, 0, W, H);
    if (origin && origin.getBoundingClientRect) {
      const r = origin.getBoundingClientRect();
      Sensor.ripple(r.left + r.width / 2, r.top + r.height / 2);
    } else Sensor.ripple(W / 2, H / 2);
    wake();
    return card;
  }

  // A picture that is already on screen, covering it, taken as a shot: the page's opening uses it.
  function present(snap, dwell = DWELL) {
    ensureLayer();
    if (zoomed) { zoomed.zoom = 1; zoomed = null; }
    const W = document.documentElement.clientWidth, H = document.documentElement.clientHeight;
    snap.classList.add('snap');
    Object.assign(snap.style, { position: 'absolute', left: '0px', top: '0px', width: `${W}px`, height: `${H}px` });
    flashAt = now;
    const card = new Card(snap, [{ kind: 'full', name: 'Fullscreen', rect: [0, 0, W, H] }], W, H);
    card.deadline = now + dwell;
    cards.push(card);
    layout(K.reflow, card);
    capsule.bind(card.regions, 0, W, H);
    Sensor.ripple(W / 2, H / 2);
    wake();
    return card;
  }

  // ------------------------------------------------------------ the clock
  let running = false, lastFrame = 0;
  function wake() {
    if (running) return;
    running = true;
    lastFrame = performance.now();
    requestAnimationFrame(loop);
  }

  function loop(ts) {
    const dt = clamp((ts - lastFrame) / 1000, 0, 0.05);
    lastFrame = ts;
    now += dt;
    const due = timers.filter((t) => t.at <= now);
    timers = timers.filter((t) => t.at > now);
    for (const t of due) t.fn();
    if (zoomed && now >= zoomUntil) setZoom(null);
    const holding = hoverCard || hoverCapsule || gesture || zoomed;
    if (holding) for (const c of cards) c.deadline += dt;
    else for (const c of [...cards]) if (now >= c.deadline) exit(c, 0.86);
    for (const s of springs) s.step(dt);
    const t = now - flashAt;
    let flash = 0;
    if (t >= 0 && t < 0.06) flash = 0.26 * smooth(t / 0.06);
    else if (t >= 0.06) flash = Math.max(springStep(0.26, 0, 0, K.flashFall, t - 0.06)[0], 0);
    if (flashEl) flashEl.style.opacity = flash;
    for (const c of [...cards, ...exiting]) c.render();
    if (capsule) capsule.render();
    const busy = cards.length || exiting.length || timers.length || (capsule && capsule.active) || t < 1.5;
    if (busy) requestAnimationFrame(loop);
    else running = false;
  }

  // ------------------------------------------------------------ keys
  addEventListener('keydown', (e) => {
    if (!cards.length || !capsule.visible || e.ctrlKey || e.altKey || e.metaKey) return;
    if (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') return;
    const target = e.target;
    if (target && (target.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(target.tagName))) return;
    e.preventDefault();
    const card = front();
    const n = card.regions.length;
    choose((card.sel + (e.key === 'ArrowRight' ? 1 : -1) + n) % n);
  });

  // A shot copies the page, which takes a while, so it is taken just after the press has been drawn: the key answers
  // at once, and the flash follows a frame later.
  const afterPaint = (fn) => requestAnimationFrame(() => setTimeout(fn, 0));

  addEventListener('keyup', (e) => {
    if (e.key !== 'PrintScreen' && e.code !== 'PrintScreen') return;
    document.dispatchEvent(new CustomEvent('sstk:press'));
    afterPaint(() => shoot(null));
  });

  return {
    shoot: (origin) => afterPaint(() => shoot(origin)), present, warm: ensureLayer, hasShots: () => cards.length > 0,
    barButtonAt: (x, y) => (capsule && capsule.visible ? capsule.segmentAt(x, y) : null),
  };
})();
