// The editing panel, after src/editor: the controls along the top, the picture with its crop frame, quarter turns, the
// markup toolbar with its nine tools, popovers, the ruler, and strokes laid the way each tool lays them. Sizes and
// colors are those of include/sstk/config (layout.h, colors.h, markup.h), in the dark theme.
const EDK = { open: [0.5, 0.88], land: [0.42, 0.9], fade: [0.16, 1], rise: [0.34, 0.8], refit: [0.46, 0.86], turn: [0.52, 0.78],
  lift: [0.30, 0.72], pop: [0.26, 0.7], crop: [0.08, 1], ruler: [0.3, 0.86] };
const ED = { margin: 16, button: 40, gap: 10, top: 78, side: 40, barW: 621, barH: 106, barX: 330, barY: 678, space: [40, 78, 1240, 656] };
const TOOL_KINDS = ['pen', 'monoline', 'highlighter', 'pencil', 'crayon', 'brush', 'eraser', 'lasso', 'ruler'];
const INKS = {
  pen: { widths: [2.0, 3.2, 5.0, 8.0, 12.0], width: 1, color: 0xFF453A, opacity: 1 },
  monoline: { widths: [2.0, 3.5, 6.0, 10.0, 15.0], width: 1, color: 0x0A84FF, opacity: 1 },
  highlighter: { widths: [8, 13, 19, 26, 36], width: 2, color: 0xFFD60A, opacity: 0.8 },
  pencil: { widths: [2.2, 4.0, 7.0, 12.0, 18.0], width: 1, color: 0x000000, opacity: 1 },
  crayon: { widths: [4, 7, 11, 16, 24], width: 1, color: 0xFF453A, opacity: 1 },
  brush: { widths: [8, 14, 22, 34, 48], width: 1, color: 0x0A84FF, opacity: 1 },
  eraser: { widths: [6, 12, 20, 32, 50], width: 2 },
};
const INK_COLORS = [0x000000, 0x0A84FF, 0x30D158, 0xFFD60A, 0xFF453A];
const hexc = (c, a = 1) => `rgba(${(c >> 16) & 255},${(c >> 8) & 255},${c & 255},${a})`;
const PANEL = 0x1D1E22;
const DPR = 2;

// Grain the pencil and crayon take from the paper, fixed to the picture.
function grainCanvas(cell, contrast, seed, floor) {
  const size = 256;
  const c = document.createElement('canvas');
  c.width = c.height = size;
  const ctx = c.getContext('2d');
  const img = ctx.createImageData(size, size);
  const noise = valueNoise(seed);
  for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
    const n = fbm(noise, x / cell, y / cell, 3, 256 / cell);
    const a = floor + (1 - floor) * clamp(0.5 + (n - 0.5) * contrast * 2, 0, 1);
    const i = (y * size + x) * 4;
    img.data[i] = img.data[i + 1] = img.data[i + 2] = 0;
    img.data[i + 3] = a * 255;
  }
  ctx.putImageData(img, 0, 0);
  return c;
}

class Stroke {
  constructor(tool, ink, width) {
    this.tool = tool; this.color = ink.color; this.opacity = ink.opacity ?? 1; this.width = width;
    this.pts = []; this.dx = 0; this.dy = 0; this.hidden = false; this.cache = null; this.selected = false;
  }
  add(x, y, t) {
    const last = this.pts[this.pts.length - 1];
    if (last && Math.hypot(x - last[0], y - last[1]) < 0.35) return;
    this.pts.push([x, y, t]);
    this.cache = null;
  }
  // Points along a smooth path through the input, every `step` pixels, with direction, speed, and distance.
  samples(step) {
    const p = this.pts;
    if (p.length < 2) return p.length ? [{ x: p[0][0], y: p[0][1], a: 0, v: 0, s: 0 }] : [];
    const out = [];
    let s = 0, lx = p[0][0], ly = p[0][1];
    const at = (i) => p[Math.min(Math.max(i, 0), p.length - 1)];
    for (let i = 0; i < p.length - 1; i++) {
      const p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
      const seg = Math.hypot(p2[0] - p1[0], p2[1] - p1[1]);
      const n = Math.max(Math.ceil(seg / (step * 0.5)), 1);
      const v = seg / Math.max(p2[2] - p1[2], 1e-3);
      for (let k = 0; k < n; k++) {
        const t = k / n, t2 = t * t, t3 = t2 * t;
        const x = 0.5 * (2 * p1[0] + (-p0[0] + p2[0]) * t + (2 * p0[0] - 5 * p1[0] + 4 * p2[0] - p3[0]) * t2 + (-p0[0] + 3 * p1[0] - 3 * p2[0] + p3[0]) * t3);
        const y = 0.5 * (2 * p1[1] + (-p0[1] + p2[1]) * t + (2 * p0[1] - 5 * p1[1] + 4 * p2[1] - p3[1]) * t2 + (-p0[1] + 3 * p1[1] - 3 * p2[1] + p3[1]) * t3);
        const d = Math.hypot(x - lx, y - ly);
        if (out.length && d < step) continue;
        s += d;
        out.push({ x, y, a: Math.atan2(y - ly, x - lx), v, s });
        lx = x; ly = y;
      }
    }
    const end = p[p.length - 1];
    s += Math.hypot(end[0] - lx, end[1] - ly);
    out.push({ x: end[0], y: end[1], a: out.length ? out[out.length - 1].a : 0, v: 0, s });
    return out;
  }
  bounds() {
    let l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    for (const [x, y] of this.pts) { l = Math.min(l, x); t = Math.min(t, y); r = Math.max(r, x); b = Math.max(b, y); }
    const pad = this.width * 1.6 + 6;
    return [l - pad, t - pad, r + pad, b + pad];
  }
}

class Editor {
  constructor(stage) {
    this.S = stage;
    this.root = el('div', 'ed', stage.fx);
    this.bodyEl = el('div', 'ed-body', this.root);
    this.space = el('div', 'ed-space', this.root);
    this.landShadow = el('div', 'ed-shadow', this.space);
    this.pic = el('div', 'ed-pic', this.space);
    this.handles = el('div', 'ed-handles', this.space);
    this.frameEl = el('div', 'ed-frame', this.handles);
    this.corners = [0, 1, 2, 3].map((i) => el('i', `ed-corner c${i}`, this.handles));
    this.edges = [0, 1, 2, 3].map((i) => el('i', `ed-edge e${i}`, this.handles));
    this.rulerEl = el('div', 'ed-ruler', this.root);
    this.chrome = el('div', 'ed-chrome', this.root);
    this.bar = el('div', 'ed-bar', this.root);
    this.pop = el('div', 'ed-pop', this.root);
    this.grid = el('div', 'ed-grid', this.root);
    this.ring = el('div', 'ed-ring', this.root);
    for (const k of ['openA', 'chromeA', 'barA', 'land', 'popA', 'gridA', 'rulerA']) this[k] = new Spring(0);
    this.C = [new Spring(640), new Spring(367)];
    this.F = [new Spring(0), new Spring(0)];
    this.k = new Spring(1);
    this.theta = new Spring(0);
    this.turns = 0;
    this.tool = 'pen';
    this.inks = JSON.parse(JSON.stringify(INKS));
    this.strokes = [];
    this.active = null;
    this.redo = [];
    this.visible = false;
    this.ruler = { x: 640, y: 380, angle: new Spring(0) };
    this.grainFine = grainCanvas(1.7, 2.2, 41, 0.42);
    this.grainCoarse = grainCanvas(3.2, 2.4, 43, 0.12);
    this.root.style.display = 'none';
    this.buildChrome();
    this.buildBar();
    this.buildRuler();
  }

  // ------------------------------------------------------------ coordinates
  get kv() { return this.k.value; }
  toScreen(x, y) {
    const k = this.k.value, th = this.theta.value * Math.PI / 180;
    const dx = (x - this.F[0].value) * k, dy = (y - this.F[1].value) * k;
    return [this.C[0].value + dx * Math.cos(th) - dy * Math.sin(th), this.C[1].value + dx * Math.sin(th) + dy * Math.cos(th)];
  }
  toPlane(sx, sy) {
    const k = this.k.value, th = -this.theta.value * Math.PI / 180;
    const dx = sx - this.C[0].value, dy = sy - this.C[1].value;
    return [this.F[0].value + (dx * Math.cos(th) - dy * Math.sin(th)) / k, this.F[1].value + (dx * Math.sin(th) + dy * Math.cos(th)) / k];
  }
  fit(crop, turns) {
    const w = crop[2] - crop[0], h = crop[3] - crop[1];
    const [sw, sh] = turns % 2 ? [h, w] : [w, h];
    const [l, t, r, b] = ED.space;
    return { k: Math.min((r - l) / sw, (b - t) / sh), c: [(l + r) / 2, (t + b) / 2], f: [(crop[0] + crop[2]) / 2, (crop[1] + crop[3]) / 2] };
  }
  aim(state, spec) {
    this.C[0].to(state.c[0], spec); this.C[1].to(state.c[1], spec);
    this.F[0].to(state.f[0], spec); this.F[1].to(state.f[1], spec);
    this.k.to(state.k, spec);
  }

  // ------------------------------------------------------------ opening and landing
  open(card) {
    this.card = card;
    this.src = card.region().rect.slice();
    this.crop = this.src.slice();
    this.cropS = this.crop.map((v) => new Spring(v));
    this.visible = true;
    this.root.style.display = 'block';
    this.pic.innerHTML = '';
    const [l, t, r, b] = this.src;
    this.srcEl = el('div', 'ed-src', this.pic);
    Object.assign(this.srcEl.style, { left: `${l}px`, top: `${t}px`, width: `${r - l}px`, height: `${b - t}px` });
    const copy = card.snapshot.cloneNode(true);
    copy.style.cssText = `position:absolute;left:${-l}px;top:${-t}px;width:1280px;height:800px`;
    this.srcEl.appendChild(copy);
    const canvas = (cls) => {
      const c = el('canvas', cls, this.srcEl);
      c.width = (r - l) * DPR; c.height = (b - t) * DPR;
      const ctx = c.getContext('2d');
      return { c, ctx };
    };
    this.hi = canvas('ed-hi');
    this.ink = canvas('ed-ink');
    this.selSvg = svgEl('svg', { class: 'ed-sel', width: r - l, height: b - t, viewBox: `${l} ${t} ${r - l} ${b - t}` }, this.srcEl);
    this.scrimEl = el('div', 'ed-scrim', this.srcEl);
    card.root.style.visibility = 'hidden';
    card.shadowEl.style.visibility = 'hidden';
    this.S.capsule.hide();
    const from = { k: (card.r.value - card.l.value) / (r - l), c: [(card.l.value + card.r.value) / 2, (card.t.value + card.b.value) / 2], f: [(l + r) / 2, (t + b) / 2] };
    this.C[0].snap(from.c[0]); this.C[1].snap(from.c[1]); this.F[0].snap(from.f[0]); this.F[1].snap(from.f[1]); this.k.snap(from.k);
    this.radiusFrom = 12 / from.k;
    this.aim(this.fit(this.crop, 0), EDK.open);
    this.openA.snap(0).to(1, EDK.open);
    this.chromeA.to(1, EDK.rise, 0.16);
    this.barA.to(1, EDK.rise, 0.22);
    this.capsule.bind(this.regions(), 3);
  }

  regions() {
    return [{ kind: 'custom', rect: this.crop.slice() }, ...WINDOWS];
  }

  // A crop edge (0 left, 1 top, 2 right, 3 bottom) follows the pointer while held; let go, the crop settles to fill the
  // space a moment later, and the selector says Custom.
  edgeAt(i) {
    const c = this.crop;
    const mid = [[c[0], (c[1] + c[3]) / 2], [(c[0] + c[2]) / 2, c[1]], [c[2], (c[1] + c[3]) / 2], [(c[0] + c[2]) / 2, c[3]]][i];
    return this.toScreen(mid[0], mid[1]);
  }
  dragEdge(i, sx, sy) {
    const [x, y] = this.toPlane(sx, sy);
    const v = i % 2 ? y : x;
    const lo = i === 2 ? this.crop[0] + 40 : i === 3 ? this.crop[1] + 40 : this.src[i];
    const hi = i === 0 ? this.crop[2] - 40 : i === 1 ? this.crop[3] - 40 : this.src[i];
    this.crop[i] = clamp(v, lo, hi);
    this.cropS[i].snap(this.crop[i]);
    this.dragging = true;
  }
  releaseCrop() {
    this.dragging = false;
    this.crop = this.crop.map(Math.round);
    this.cropS.forEach((q, i) => q.snap(this.crop[i]));
    this.capsule.bind(this.regions(), 0);
    later(0.22, () => this.aim(this.fit(this.crop, this.turns), EDK.refit));
  }

  turn(dir) {
    this.turns += dir;
    this.theta.to(this.theta.target + 90 * dir, EDK.turn);
    const state = this.fit(this.crop, ((this.turns % 4) + 4) % 4);
    this.k.to(state.k, EDK.turn);
  }

  done() {
    const crop = this.crop;
    const [w, h] = thumbSize([0, 0, crop[2] - crop[0], crop[3] - crop[1]]);
    const rect = rectForSize([w, h]);
    this.landing = true;
    this.aim({ k: w / (crop[2] - crop[0]), c: [(rect.l + rect.r) / 2, (rect.t + rect.b) / 2], f: [(crop[0] + crop[2]) / 2, (crop[1] + crop[3]) / 2] }, EDK.land);
    this.land.to(1, EDK.land);
    this.chromeA.to(0, EDK.fade);
    this.barA.to(0, EDK.fade);
    this.rulerA.to(0, EDK.fade);
    this.ringShown = false;
  }

  // ------------------------------------------------------------ the controls along the top
  buildChrome() {
    const button = (x, w, cls) => {
      const b = el('div', `ed-btn ${cls || ''}`, this.chrome);
      Object.assign(b.style, { left: `${x}px`, top: `${ED.margin}px`, width: `${w}px` });
      return b;
    };
    const iconIn = (parent, name, color, x) => {
      const c = ART.icon(name, 40, color);
      c.className = 'ed-icon';
      c.style.left = `${x + 10}px`;
      parent.appendChild(c);
      return c;
    };
    this.buttons = {};
    const close = button(16, 40);
    this.buttons.close = { el: close, x: 16, w: 40 };
    iconIn(close, 'close', 0xF3F2EF, 0);
    const history = button(66, 120);
    this.buttons.reset = { el: history, x: 66, w: 40, icon: iconIn(history, 'reset', 0xF3F2EF, 0) };
    this.buttons.undo = { el: history, x: 106, w: 40, icon: iconIn(history, 'undo', 0xF3F2EF, 40) };
    this.buttons.redo = { el: history, x: 146, w: 40, icon: iconIn(history, 'redo', 0xF3F2EF, 80) };
    const turns = button(1134, 80);
    this.buttons.rotateRight = { el: turns, x: 1134, w: 40, icon: iconIn(turns, 'rotateRight', 0xF3F2EF, 0) };
    this.buttons.rotateLeft = { el: turns, x: 1174, w: 40, icon: iconIn(turns, 'rotateLeft', 0xF3F2EF, 40) };
    const done = button(1224, 40, 'done');
    this.buttons.done = { el: done, x: 1224, w: 40 };
    iconIn(done, 'done', 0xFFFFFF, 0);
    for (const b of Object.values(this.buttons)) {
      b.veil = el('i', 'ed-veil', b.el);
      Object.assign(b.veil.style, { left: `${b.x - parseFloat(b.el.style.left)}px`, width: `${b.w}px` });
      b.hover = new Spring(0);
    }
    this.capsuleHost = el('div', 'ed-capsule', this.chrome);
    this.capsule = new Capsule({ fx: this.capsuleHost });
    this.capsule.moveTo(0, 0);
  }

  buttonAt(name) { const b = this.buttons[name]; return [b.x + b.w / 2, ED.margin + ED.button / 2]; }

  // ------------------------------------------------------------ the markup toolbar
  buildBar() {
    Object.assign(this.bar.style, { left: `${ED.barX}px`, top: `${ED.barY}px`, width: `${ED.barW}px`, height: `${ED.barH}px` });
    el('div', 'ed-bar-shadow', this.bar);
    const panel = el('div', 'ed-bar-panel', this.bar);
    el('i', 'ed-grip', panel);
    this.slots = TOOL_KINDS.map((kind, i) => {
      const holder = el('div', 'ed-tool', panel);
      holder.style.left = `${20 + 44 * i + 7}px`;
      const slot = { kind, holder, raise: new Spring(kind === this.tool ? 15 : 0), x: ED.barX + 20 + 44 * i + 22 };
      this.paintTool(slot);
      return slot;
    });
    this.swatches = [...INK_COLORS, 'hue'].map((color, i) => {
      const c = document.createElement('canvas');
      c.className = 'ed-swatch';
      const x = 438 + (i % 3) * 39, y = 19 + Math.floor(i / 3) * 39;
      Object.assign(c.style, { left: `${x}px`, top: `${y}px` });
      panel.appendChild(c);
      return { color, c, x: ED.barX + x + 14.5, y: ED.barY + y + 14.5 };
    });
    const fold = el('div', 'ed-fold', panel);
    const fi = ART.icon('fold', 40, 0xF3F2EF);
    fi.className = 'ed-icon';
    fold.appendChild(fi);
    this.custom = null;
    this.paintSwatches();
  }

  paintTool(slot) {
    const ink = this.inks[slot.kind];
    const look = { barrel: 0x34353B, shade: 0x1B1C1F, edge: 0x4A4B52, ink: ink?.color ?? 0x4A4B52, percent: -1 };
    if (ink && ink.opacity !== undefined) { const p = Math.round(ink.opacity * 100); if (p < 100) look.percent = p; }
    const art = ART.tool(slot.kind, 60, 212, 2, look);
    slot.holder.innerHTML = '';
    slot.holder.appendChild(art);
  }

  paintSwatches() {
    const ink = this.inks[this.tool];
    const current = ink?.color;
    for (const s of this.swatches) {
      const chosen = s.color === 'hue' ? this.custom != null && current === this.custom : current === s.color && this.custom !== current;
      const art = s.color === 'hue' ? ART.hueSwatch(58, this.custom ?? 0, this.custom != null, chosen, PANEL) : ART.swatch(58, s.color, chosen, PANEL);
      const ctx = s.c.getContext('2d');
      s.c.width = s.c.height = 58;
      ctx.drawImage(art, 0, 0);
    }
  }

  toolAt(kind) { const s = this.slots[TOOL_KINDS.indexOf(kind)]; return [s.x, ED.barY + 46]; }
  swatchAt(i) { return [this.swatches[i].x, this.swatches[i].y]; }

  choose(kind) {
    if (kind === 'ruler') { this.rulerOn = !this.rulerOn; this.rulerA.to(this.rulerOn ? 1 : 0, EDK.ruler); return; }
    if (this.tool === kind) { this.togglePopover(); return; }
    this.closePopovers();
    this.tool = kind;
    for (const s of this.slots) s.raise.to(s.kind === kind || (s.kind === 'ruler' && this.rulerOn) ? 15 : 0, EDK.lift);
    this.paintSwatches();
    if (kind !== 'lasso') this.clearSelection();
  }

  // ------------------------------------------------------------ popovers
  togglePopover() {
    if (this.popA.target > 0.5) { this.closePopovers(); return; }
    const ink = this.inks[this.tool];
    if (!ink) return;
    const slot = this.slots[TOOL_KINDS.indexOf(this.tool)];
    this.pop.innerHTML = '';
    const w = 12 * 2 + 46 * 5, h = 12 + 46 + 10 + 28 + 12;
    const x = clamp(slot.x - w / 2, 12, 1280 - w - 12);
    Object.assign(this.pop.style, { left: `${x}px`, top: `${ED.barY - 10 - h}px`, width: `${w}px`, height: `${h}px`, transformOrigin: `${slot.x - x}px ${h + 10}px` });
    this.popGeo = { x, y: ED.barY - 10 - h, w, h };
    this.widthCells = [0, 1, 2, 3, 4].map((j) => {
      const cell = el('div', 'ed-wcell', this.pop);
      cell.style.left = `${12 + 46 * j}px`;
      const dot = el('i', '', cell);
      const d = [5, 9, 13, 18, 24][j];
      Object.assign(dot.style, { width: `${d}px`, height: `${d}px` });
      return cell;
    });
    this.track = document.createElement('canvas');
    this.track.className = 'ed-track';
    this.track.width = 460; this.track.height = 56;
    this.pop.appendChild(this.track);
    this.knob = el('div', 'ed-knob', this.pop);
    this.paintPopover();
    this.popA.snap(0).to(1, EDK.pop);
  }

  paintPopover() {
    const ink = this.inks[this.tool];
    if (!ink || !this.widthCells) return;
    this.widthCells.forEach((c, j) => c.classList.toggle('on', j === ink.width));
    const ctx = this.track.getContext('2d');
    const W = 460, H = 56;
    ctx.clearRect(0, 0, W, H);
    ctx.save();
    ctx.beginPath();
    ctx.roundRect(0, 0, W, H, H / 2);
    ctx.clip();
    for (let y = 0; y < H; y += 10) for (let x = 0; x < W; x += 10) { ctx.fillStyle = ((x + y) / 10) % 2 ? '#d5d5d5' : '#ffffff'; ctx.fillRect(x, y, 10, 10); }
    const g = ctx.createLinearGradient(H / 2, 0, W - H / 2, 0);
    g.addColorStop(0, hexc(ink.color, 0)); g.addColorStop(1, hexc(ink.color, 1));
    ctx.fillStyle = g;
    ctx.fillRect(0, 0, W, H);
    ctx.restore();
    this.knobAt(ink.opacity);
  }

  knobAt(opacity) {
    const ink = this.inks[this.tool];
    const x = 12 + 14 + opacity * (230 - 28) - 13, y = 12 + 46 + 10 + 1;
    Object.assign(this.knob.style, { left: `${x}px`, top: `${y}px`, background: `linear-gradient(${hexc(ink.color, opacity)}, ${hexc(ink.color, opacity)}), #fff` });
    this.knobPos = [this.popGeo.x + x + 13, this.popGeo.y + y + 13];
  }

  widthCellAt(j) { return [this.popGeo.x + 12 + 46 * j + 23, this.popGeo.y + 12 + 23]; }
  knobScreen() { return this.knobPos; }
  opacityAtX(sx) { return clamp((sx - this.popGeo.x - 12 - 14) / (230 - 28), 0, 1); }

  setWidth(j) { this.inks[this.tool].width = j; this.paintPopover(); }
  setOpacity(o) {
    const ink = this.inks[this.tool];
    ink.opacity = Math.round(o * 100) / 100;
    this.knobAt(ink.opacity);
    this.paintTool(this.slots[TOOL_KINDS.indexOf(this.tool)]);
  }

  openGrid() {
    this.closePopovers();
    this.grid.innerHTML = '';
    const w = 12 * 2 + 20 * 12, h = 12 * 2 + 20 * 10;
    const sw = this.swatches[5];
    const x = clamp(sw.x - w / 2, 12, 1280 - w - 12), y = ED.barY - 10 - h;
    Object.assign(this.grid.style, { left: `${x}px`, top: `${y}px`, width: `${w}px`, height: `${h}px`, transformOrigin: `${sw.x - x}px ${h + 10}px` });
    const c = document.createElement('canvas');
    c.width = 480; c.height = 400;
    const ctx = c.getContext('2d');
    ctx.beginPath(); ctx.roundRect(0, 0, 480, 400, 16); ctx.clip();
    for (let r = 0; r < 10; r++) for (let q = 0; q < 12; q++) { ctx.fillStyle = hexc(ART.gridColor(q, r)); ctx.fillRect(q * 40, r * 40, 40, 40); }
    this.grid.appendChild(c);
    this.gridSel = el('i', 'ed-gsel', this.grid);
    this.gridGeo = { x: x + 12, y: y + 12 };
    this.gridA.snap(0).to(1, EDK.pop);
  }
  gridCellAt(q, r) { return [this.gridGeo.x + q * 20 + 10, this.gridGeo.y + r * 20 + 10]; }
  pickGrid(q, r) {
    Object.assign(this.gridSel.style, { left: `${12 + q * 20}px`, top: `${12 + r * 20}px` });
    this.gridSel.style.opacity = 1;
    later(0.18, () => this.pickColor(ART.gridColor(q, r), true));
  }

  pickColor(color, custom = false) {
    if (custom) this.custom = color;
    const selected = this.strokes.filter((s) => s.selected && !s.hidden);
    if (selected.length) for (const s of selected) { s.color = color; s.cache = null; }
    else if (this.inks[this.tool]) { this.inks[this.tool].color = color; this.paintTool(this.slots[TOOL_KINDS.indexOf(this.tool)]); }
    if (selected.length) this.selColor = color;
    this.paintSwatches();
    this.closePopovers();
    this.dirty = true;
  }

  closePopovers() { this.popA.to(0, EDK.fade); this.gridA.to(0, EDK.fade); }

  // ------------------------------------------------------------ the ruler
  buildRuler() {
    const L = 2600, T = 80;
    const c = document.createElement('canvas');
    c.width = L * DPR; c.height = T * DPR;
    const ctx = c.getContext('2d');
    ctx.scale(DPR, DPR);
    ctx.fillStyle = 'rgba(42,43,48,.84)';
    ctx.beginPath(); ctx.roundRect(0, 0, L, T, 3); ctx.fill();
    ctx.fillStyle = 'rgba(243,242,239,.85)';
    for (let i = -Math.floor(L / 8); i <= Math.floor(L / 8); i++) {
      const x = L / 2 + i * 4, k = Math.abs(i) % 10;
      const reach = k === 0 ? 16 : k === 5 ? 11 : 6;
      ctx.fillRect(x - 0.5, 0, 1, reach);
      ctx.fillRect(x - 0.5, T - reach, 1, reach);
    }
    c.className = 'ed-ruler-body';
    this.rulerEl.appendChild(c);
    this.pivotEl = el('i', 'ed-pivot', this.rulerEl);
    this.angleEl = el('span', 'ed-angle', this.rulerEl);
  }
  // The edge strokes run along: the ruler's upper long edge.
  rulerEdge() {
    const a = this.ruler.angle.value * Math.PI / 180;
    const nx = Math.sin(a), ny = -Math.cos(a);
    return { p: [this.ruler.x + nx * 40, this.ruler.y + ny * 40], d: [Math.cos(a), Math.sin(a)] };
  }

  // ------------------------------------------------------------ strokes
  begin(t) {
    const kind = this.tool;
    const ink = this.inks[kind];
    if (kind === 'lasso') { this.lasso = { pts: [], t0: t }; this.clearSelection(); return; }
    this.active = new Stroke(kind, ink ?? { color: 0 }, ink.widths[ink.width]);
    this.strokes.push(this.active);
    this.redo = [];
  }
  extend(sx, sy, t) {
    let [x, y] = this.toPlane(sx, sy);
    if (this.lasso) { this.lasso.pts.push([x, y]); this.drawLasso(); return; }
    if (!this.active) return;
    if (this.rulerOn && this.rulerA.value > 0.5 && this.active.tool !== 'eraser') {
      const e = this.rulerEdge();
      const dist = (sx - e.p[0]) * -e.d[1] + (sy - e.p[1]) * e.d[0];
      if (Math.abs(dist) < 26 || this.active.snapped) {
        this.active.snapped = true;
        const along = (sx - e.p[0]) * e.d[0] + (sy - e.p[1]) * e.d[1];
        const off = (this.active.width * this.kv) / 2 + 1;
        [x, y] = this.toPlane(e.p[0] + e.d[0] * along + e.d[1] * off, e.p[1] + e.d[1] * along - e.d[0] * off);
      }
    }
    this.active.add(x, y, t);
    this.dirty = true;
  }
  end() {
    if (this.lasso) { this.finishLasso(); return; }
    this.active = null;
    this.dirty = true;
  }

  undo() { const s = [...this.strokes].reverse().find((q) => !q.hidden); if (s) { s.hidden = true; this.redo.push(s); this.dirty = true; } }
  redoStep() { const s = this.redo.pop(); if (s) { s.hidden = false; this.dirty = true; } }

  drawLasso() {
    this.selSvg.innerHTML = '';
    const d = this.lasso.pts.map(([x, y], i) => `${i ? 'L' : 'M'}${x.toFixed(1)} ${y.toFixed(1)}`).join('');
    svgEl('path', { d, fill: 'rgba(61,90,255,.08)', stroke: '#fff', 'stroke-width': 2.2 / this.kv, 'stroke-dasharray': `${6 / this.kv} ${5 / this.kv}`, 'stroke-dashoffset': -clock.now * 30 / this.kv }, this.selSvg);
    svgEl('path', { d, fill: 'none', stroke: '#16171a', 'stroke-opacity': 0.6, 'stroke-width': 1 / this.kv }, this.selSvg);
  }
  finishLasso() {
    const poly = this.lasso.pts;
    const inside = (x, y) => {
      let c = false;
      for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
        const [xi, yi] = poly[i], [xj, yj] = poly[j];
        if ((yi > y) !== (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) c = !c;
      }
      return c;
    };
    for (const s of this.strokes) {
      if (s.hidden || s.tool === 'eraser') continue;
      const n = s.pts.filter(([x, y]) => inside(x + s.dx, y + s.dy)).length;
      s.selected = n >= s.pts.length * 0.5;
    }
    this.lasso = null;
    this.drawSelection();
  }
  clearSelection() { for (const s of this.strokes) s.selected = false; if (this.selSvg) this.selSvg.innerHTML = ''; }
  drawSelection() {
    this.selSvg.innerHTML = '';
    const sel = this.strokes.filter((s) => s.selected && !s.hidden);
    if (!sel.length) return;
    let l = 1e9, t = 1e9, r = -1e9, b = -1e9;
    for (const s of sel) { const q = s.bounds(); const p = s.width * 1.6 + 6 - 8; l = Math.min(l, q[0] + s.dx + p); t = Math.min(t, q[1] + s.dy + p); r = Math.max(r, q[2] + s.dx - p); b = Math.max(b, q[3] + s.dy - p); }
    svgEl('rect', { x: l, y: t, width: r - l, height: b - t, rx: 6 / this.kv, fill: 'rgba(61,90,255,.06)', stroke: '#fff', 'stroke-width': 2 / this.kv, 'stroke-dasharray': `${6 / this.kv} ${5 / this.kv}` }, this.selSvg);
    svgEl('rect', { x: l, y: t, width: r - l, height: b - t, rx: 6 / this.kv, fill: 'none', stroke: '#3d5aff', 'stroke-width': 1 / this.kv }, this.selSvg);
    this.selBox = [l, t, r, b];
  }
  selectionCenter() { const [l, t, r, b] = this.selBox; return this.toScreen((l + r) / 2, (t + b) / 2); }
  moveSelection(dx, dy) {
    for (const s of this.strokes) if (s.selected) { s.dx += dx; s.dy += dy; }
    this.drawSelection();
    this.dirty = true;
  }

  // One stroke, laid the way its tool lays it, onto a canvas the size of its bounds.
  paint(s) {
    const [l, t, r, b] = s.bounds();
    const c = document.createElement('canvas');
    c.width = Math.max(Math.ceil((r - l) * DPR), 1); c.height = Math.max(Math.ceil((b - t) * DPR), 1);
    const ctx = c.getContext('2d');
    ctx.setTransform(DPR, 0, 0, DPR, -l * DPR, -t * DPR);
    const w = s.width, color = hexc(s.color);
    const rand = seeded(Math.round(s.pts[0][0] * 31 + s.pts[0][1] * 17));
    const samples = s.samples(Math.max(w * (s.tool === 'highlighter' ? 0.07 : 0.1), 0.25));
    const L = samples.length ? samples[samples.length - 1].s : 0;
    const stamp = (fn) => { for (const p of samples) fn(p); };
    if (s.tool === 'monoline' || s.tool === 'eraser') {
      ctx.lineCap = ctx.lineJoin = 'round';
      ctx.lineWidth = w;
      ctx.strokeStyle = s.tool === 'eraser' ? '#000' : color;
      ctx.beginPath();
      samples.forEach((p, i) => (i ? ctx.lineTo(p.x, p.y) : ctx.moveTo(p.x, p.y)));
      if (samples.length === 1) ctx.lineTo(samples[0].x + 0.01, samples[0].y);
      ctx.stroke();
    } else if (s.tool === 'pen') {
      ctx.fillStyle = color;
      let f = 1;
      stamp((p) => {
        f += (clamp(1 - 0.00026 * p.v * 1.2, 0.74, 1) - f) * 0.08;
        const end = Math.min(p.s, L - p.s) / (w * 1.6);
        const tip = end < 1 && p.v > 350 ? 0.35 + 0.65 * end : 1;
        const rad = (w / 2) * f * tip;
        ctx.beginPath();
        ctx.ellipse(p.x, p.y, rad, rad * 0.72, -38 * Math.PI / 180, 0, Math.PI * 2);
        ctx.fill();
      });
    } else if (s.tool === 'highlighter') {
      ctx.fillStyle = color;
      const a = 78 * Math.PI / 180, hw = w / 2, hh = (w * 0.3) / 2;
      stamp((p) => {
        ctx.save(); ctx.translate(p.x, p.y); ctx.rotate(a);
        ctx.beginPath(); ctx.roundRect(-hw, -hh, w, hh * 2, Math.min(hh, 1.2) * 0.8); ctx.fill();
        ctx.restore();
      });
    } else if (s.tool === 'pencil' || s.tool === 'crayon') {
      const crayon = s.tool === 'crayon';
      const jitter = crayon ? 0.14 : 0.10;
      ctx.fillStyle = color;
      stamp((p) => {
        const r0 = (w / 2) * (1 + (rand() - 0.5) * jitter * 2);
        ctx.beginPath();
        ctx.arc(p.x + (rand() - 0.5) * w * jitter, p.y + (rand() - 0.5) * w * jitter, r0, 0, Math.PI * 2);
        ctx.fill();
      });
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.globalCompositeOperation = 'destination-in';
      const pattern = ctx.createPattern(crayon ? this.grainCoarse : this.grainFine, 'repeat');
      pattern.setTransform(new DOMMatrix().translate(-l * DPR, -t * DPR).scale(DPR / 2));
      ctx.fillStyle = pattern;
      ctx.fillRect(0, 0, c.width, c.height);
      ctx.globalCompositeOperation = 'source-over';
    } else if (s.tool === 'brush') {
      // Full at first, it bleeds and dries darker at its edges; running out, it breaks into dry streaks.
      const body = document.createElement('canvas');
      body.width = c.width; body.height = c.height;
      const bc = body.getContext('2d');
      bc.setTransform(DPR, 0, 0, DPR, -l * DPR, -t * DPR);
      bc.fillStyle = '#000';
      const bristles = Array.from({ length: 11 }, (_, i) => ({ o: (i / 10) * 2 - 1, cut: 0.35 + rand() * 0.65, last: null }));
      bc.lineCap = 'round';
      bc.strokeStyle = '#000';
      let f = 1;
      stamp((p) => {
        const u = L > 0 ? p.s / L : 0;
        f += (clamp(1 - 0.00045 * p.v, 0.55, 1) - f) * 0.06;
        const start = clamp(p.s / (w * 1.2), 0, 1);
        const finish = clamp((L - p.s) / (w * 0.8), 0, 1);
        const rad = (w / 2) * f * (0.35 + 0.65 * Math.min(start, finish));
        const dry = clamp((u - 0.76) / 0.24, 0, 1);
        if (dry < 0.25) { bc.beginPath(); bc.arc(p.x, p.y, rad, 0, Math.PI * 2); bc.fill(); }
        if (dry <= 0) return;
        // Running dry, the mark breaks into the streaks its bristles leave, fewer and thinner as it goes.
        const nx = -Math.sin(p.a), ny = Math.cos(p.a);
        for (const br of bristles) {
          const at = [p.x + nx * br.o * rad * 0.9, p.y + ny * br.o * rad * 0.9];
          if (br.cut > dry && br.last) {
            bc.lineWidth = rad * (0.34 - 0.16 * dry);
            bc.beginPath(); bc.moveTo(br.last[0], br.last[1]); bc.lineTo(at[0], at[1]); bc.stroke();
          }
          br.last = at;
        }
      });
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.fillStyle = hexc(toward(s.color, 0x000000, 0.32));
      ctx.fillRect(0, 0, c.width, c.height);
      ctx.globalCompositeOperation = 'destination-in';
      ctx.drawImage(body, 0, 0);
      const soft = document.createElement('canvas');
      soft.width = c.width; soft.height = c.height;
      const sc = soft.getContext('2d');
      sc.filter = `blur(${(w * 0.22 * DPR).toFixed(1)}px)`;
      sc.drawImage(body, 0, 0);
      sc.filter = 'none';
      sc.globalCompositeOperation = 'source-in';
      sc.fillStyle = color;
      sc.fillRect(0, 0, soft.width, soft.height);
      ctx.globalCompositeOperation = 'source-atop';
      ctx.drawImage(soft, 0, 0);
      ctx.globalCompositeOperation = 'source-over';
    }
    s.cache = { c, l, t };
  }

  composite() {
    const [l, t] = this.src;
    for (const layer of [this.ink, this.hi]) {
      layer.ctx.setTransform(1, 0, 0, 1, 0, 0);
      layer.ctx.clearRect(0, 0, layer.c.width, layer.c.height);
      layer.ctx.setTransform(DPR, 0, 0, DPR, -l * DPR, -t * DPR);
    }
    for (const s of this.strokes) {
      if (s.hidden || s.pts.length < 1) continue;
      if (!s.cache) this.paint(s);
      const { c, l: cl, t: ct } = s.cache;
      const w = c.width / DPR, h = c.height / DPR;
      if (s.tool === 'eraser') {
        for (const layer of [this.ink, this.hi]) {
          layer.ctx.globalCompositeOperation = 'destination-out';
          layer.ctx.drawImage(c, cl + s.dx, ct + s.dy, w, h);
          layer.ctx.globalCompositeOperation = 'source-over';
        }
        continue;
      }
      const layer = s.tool === 'highlighter' ? this.hi : this.ink;
      layer.ctx.globalAlpha = s.opacity;
      layer.ctx.drawImage(c, cl + s.dx, ct + s.dy, w, h);
      layer.ctx.globalAlpha = 1;
    }
  }

  // ------------------------------------------------------------ every step of the clock
  // What the pointer is over moves springs, so it is looked at on every step rather than only on the frames drawn:
  // any frame then comes out the same, however it is reached.
  overBar(p) { return p.x >= ED.barX && p.x < ED.barX + ED.barW && p.y >= ED.barY && p.y < ED.barY + ED.barH; }
  step() {
    if (!this.visible) return;
    const p = this.S.pointer, ca = this.chromeA.value;
    for (const b of Object.values(this.buttons)) {
      const over = p.x >= b.x && p.x < b.x + b.w && p.y >= ED.margin && p.y < ED.margin + ED.button;
      b.hover.to(over && ca > 0.9 ? 1 : 0, EDK.fade);
    }
    const overBar = this.overBar(p);
    for (const s of this.slots) {
      const chosen = s.kind === this.tool || (s.kind === 'ruler' && this.rulerOn);
      const hover = overBar && Math.abs(p.x - s.x) < 22 && p.x < ED.barX + 20 + 44 * 9;
      s.raise.to(chosen ? 15 : hover ? 3.5 : 0, EDK.lift);
    }
  }

  // ------------------------------------------------------------ every frame drawn
  render() {
    if (!this.visible) return;
    const S = this.S;
    const o = clamp(this.openA.value, 0, 1), land = clamp(this.land.value, 0, 1);
    this.bodyEl.style.opacity = (Math.min(o * 1.4, 1) * (1 - land)).toFixed(3);
    const th = this.theta.value, k = this.k.value;
    this.space.style.transform = `translate(${this.C[0].value}px, ${this.C[1].value}px) rotate(${th}deg)`;
    this.pic.style.transform = `scale(${k}) translate(${-this.F[0].value}px, ${-this.F[1].value}px)`;
    const crop = this.cropS.map((q) => q.value);
    const [l, t] = this.src;
    const radius = this.landing ? (12 / k) * land : this.radiusFrom * (1 - o);
    if (this.landing) {
      this.srcEl.style.clipPath = `inset(${crop[1] - t}px ${this.src[2] - crop[2]}px ${this.src[3] - crop[3]}px ${crop[0] - l}px round ${radius}px)`;
      this.srcEl.style.boxShadow = 'none';
      this.ringEl = this.ringEl || el('div', 'ed-landring', this.srcEl);
      Object.assign(this.ringEl.style, { left: `${crop[0] - l}px`, top: `${crop[1] - t}px`, width: `${crop[2] - crop[0]}px`, height: `${crop[3] - crop[1]}px`,
        borderRadius: `${radius}px`, boxShadow: `inset 0 0 0 ${2 / k}px rgba(255,255,255,${land})` });
    } else this.srcEl.style.borderRadius = `${radius}px`;
    Object.assign(this.scrimEl.style, { left: `${crop[0] - l}px`, top: `${crop[1] - t}px`, width: `${crop[2] - crop[0]}px`, height: `${crop[3] - crop[1]}px`,
      boxShadow: `0 0 0 4000px rgba(0,0,0,${(0.66 * Math.min(o * 1.5, 1) * (1 - land)).toFixed(3)})` });
    // The frame and its handles, drawn in screen pixels on the picture as it stands.
    const fx = (crop[0] - this.F[0].value) * k, fy = (crop[1] - this.F[1].value) * k, fw = (crop[2] - crop[0]) * k, fh = (crop[3] - crop[1]) * k;
    this.handles.style.opacity = (clamp((o - 0.6) / 0.4, 0, 1) * (1 - land)).toFixed(3);
    const sh = this.landShadow;
    Object.assign(sh.style, { left: `${fx}px`, top: `${fy}px`, width: `${fw}px`, height: `${fh}px`, borderRadius: `${radius * k}px`,
      boxShadow: `0 5px 18px rgba(0,0,0,${0.26 * land}), 0 1px 3px rgba(0,0,0,${0.14 * land})` });
    Object.assign(this.frameEl.style, { left: `${fx}px`, top: `${fy}px`, width: `${fw}px`, height: `${fh}px` });
    const cs = [[fx, fy], [fx + fw, fy], [fx + fw, fy + fh], [fx, fy + fh]];
    this.corners.forEach((c, i) => { c.style.transform = `translate(${cs[i][0]}px, ${cs[i][1]}px)`; });
    const es = [[fx + fw / 2, fy], [fx + fw, fy + fh / 2], [fx + fw / 2, fy + fh], [fx, fy + fh / 2]];
    this.edges.forEach((e, i) => { e.style.transform = `translate(${es[i][0]}px, ${es[i][1]}px)`; });
    // Controls.
    const ca = clamp(this.chromeA.value, 0, 1);
    this.chrome.style.opacity = ca;
    this.chrome.style.transform = `translateY(${(1 - ca) * -10}px)`;
    const ba = clamp(this.barA.value, 0, 1);
    this.bar.style.opacity = ba;
    this.bar.style.transform = `translateY(${(1 - ba) * 14}px)`;
    this.capsule.render();
    this.capsule.root.style.transform = `translate(${640 - this.capsule.width.value / 2}px, 19px)`;
    this.capsule.root.style.opacity = 1;
    const p = S.pointer;
    for (const [name, b] of Object.entries(this.buttons)) {
      b.veil.style.opacity = (clamp(b.hover.value, 0, 1) * (name === 'done' ? 0.12 : 0.08)).toFixed(3);
    }
    const nothing = !this.strokes.some((s) => !s.hidden) && this.crop.join() === this.src.join() && this.turns === 0;
    this.buttons.undo.icon.style.opacity = nothing ? 0.3 : 1;
    this.buttons.reset.icon.style.opacity = nothing ? 0.3 : 1;
    this.buttons.redo.icon.style.opacity = this.redo.length ? 1 : 0.3;
    const overBar = this.overBar(p);
    for (const s of this.slots) s.holder.style.transform = `translateY(${-s.raise.value}px)`;
    const pa = clamp(this.popA.value, 0, 1.2), ga = clamp(this.gridA.value, 0, 1.2);
    this.pop.style.opacity = clamp(pa, 0, 1);
    this.pop.style.transform = `scale(${0.92 + 0.08 * pa})`;
    this.pop.style.display = this.popA.value > 0.01 || this.popA.target > 0 ? 'block' : 'none';
    this.grid.style.opacity = clamp(ga, 0, 1);
    this.grid.style.transform = `scale(${0.92 + 0.08 * ga})`;
    this.grid.style.display = this.gridA.value > 0.01 || this.gridA.target > 0 ? 'block' : 'none';
    // Ruler.
    const ra = clamp(this.rulerA.value, 0, 1);
    this.rulerEl.style.opacity = ra;
    this.rulerEl.style.display = ra > 0.005 ? 'block' : 'none';
    const ang = this.ruler.angle.value;
    this.rulerEl.style.transform = `translate(${this.ruler.x}px, ${this.ruler.y}px) rotate(${ang}deg) scale(${0.96 + 0.04 * ra})`;
    this.angleEl.textContent = `${Math.abs(ang).toFixed(1)}°`;
    // Strokes.
    if (this.dirty) { this.composite(); this.dirty = false; }
    if (this.lasso) this.drawLasso();
    // The brush's preview ring, over the picture while a tool that draws is chosen.
    const [px, py] = this.toPlane(p.x, p.y);
    const inBox = (g, w, h) => g && p.x >= g.x - 12 && p.x < g.x + w + 12 && p.y >= g.y - 12 && p.y < g.y + h + 12;
    const overPop = (this.popA.target > 0.5 && inBox(this.popGeo, this.popGeo?.w, this.popGeo?.h)) || (this.gridA.target > 0.5 && inBox(this.gridGeo, 240, 200));
    const overPic = px >= crop[0] && px <= crop[2] && py >= crop[1] && py <= crop[3] && !overBar && !overPop && p.y > 60;
    const ink = this.inks[this.tool];
    const ringOn = this.markupMode && overPic && ink && ink.widths && this.tool !== 'lasso' && !this.landing && !this.dragging;
    this.ring.style.opacity = ringOn ? 1 : 0;
    if (ringOn) {
      let d = Math.max(ink.widths[ink.width] * k, 6);
      if (this.tool === 'eraser' && this.active) d *= 1.35;
      const hl = this.tool === 'highlighter';
      Object.assign(this.ring.style, { width: `${d}px`, height: `${hl ? d * 0.3 : this.tool === 'pen' ? d * 0.72 : d}px`, borderRadius: hl ? '2px' : '50%',
        transform: `translate(${p.x}px, ${p.y}px) translate(-50%, -50%) rotate(${hl ? 78 : this.tool === 'pen' ? -38 : 0}deg)` });
      this.ring.classList.toggle('dot', d / 2 >= 6);
    }
    S.cursorKind = ringOn ? 'none' : (this.landing && land > 0.5 ? 'arrow' : 'arrow');
  }
}
