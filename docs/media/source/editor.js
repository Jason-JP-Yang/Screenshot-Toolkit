// The editing panel, after src/editor, in its dark theme: the controls along the top, the picture shown as
// screen = scale * picture + offset with its crop frame, the markup toolbar resting along an edge or carried by its grip,
// folded into a round button, its popovers and color grid, the ruler, the lasso, the brush's ring, and the markup itself,
// laid by ink.js exactly as src/editor/brush.cpp lays it. Sizes, springs, and colors are those of include/sstk/config.
const EDK = {
  open: [0.50, 0.90], land: [0.46, 0.92], view: [0.42, 1.0], zoom: [0.20, 1.0], fade: [0.24, 1.0], quick: [0.09, 1.0], press: [0.16, 0.90],
  toolbar: [0.40, 0.86], grip: [0.30, 0.50], lift: [0.34, 0.60], toolLift: [0.30, 0.72], pop: [0.26, 0.84],
};
const ED = {
  margin: 16, button: 40, chrome: 56, gap: 22, side: 40, ceiling: 68, length: 621, depth: 106, radius: 34, pad: 20, cell: 44, swatch: 29, swatchGap: 10,
  section: 22, fold: 34, rest: 34, grid: 96, sideReach: 48, round: 65, maxFit: 2, maxZoom: 8, zoomStep: 1.2, popGap: 10,
};
const TOOL_KINDS = ['pen', 'monoline', 'highlighter', 'pencil', 'crayon', 'brush', 'eraser', 'lasso', 'ruler'];
const INKS = {
  pen: { widths: [2.0, 3.2, 5.0, 8.0, 12.0], width: 1, color: 0xFF453A, opacity: 1 },
  monoline: { widths: [2.0, 3.5, 6.0, 10.0, 15.0], width: 1, color: 0x0A84FF, opacity: 1 },
  highlighter: { widths: [8, 13, 19, 26, 36], width: 2, color: 0xFFD60A, opacity: 0.8 },
  pencil: { widths: [2.2, 4.0, 7.0, 12.0, 18.0], width: 1, color: 0x000000, opacity: 1 },
  crayon: { widths: [4, 7, 11, 16, 24], width: 1, color: 0xFF453A, opacity: 1 },
  brush: { widths: [8, 14, 22, 34, 48], width: 1, color: 0x0A84FF, opacity: 1 },
};
const ERASER_WIDTHS = [6, 12, 20, 32, 50];
const INK_COLORS = [0x000000, 0x0A84FF, 0x30D158, 0xFFD60A, 0xFF453A];
const PAL = { panel: 0x1D1E22, control: 0x232428, ink: 0xF3F2EF, chosen: 0xF3F2EF, chosenInk: 0x16171A, barrel: 0x34353B, shade: 0x1B1C1F, edge: 0x4A4B52 };
const MARK = 3;  // Canvas pixels of the markup to a picture pixel.
const DPR = 2;   // Of the toolbar's drawn parts.
const hexc = (c, a = 1) => `rgba(${(c >> 16) & 255},${(c >> 8) & 255},${c & 255},${a})`;
const inside = (p, r) => p.x >= r[0] && p.x < r[2] && p.y >= r[1] && p.y < r[3];
const pointIn = (poly, x, y) => {
  let c = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, yi] = poly[i], [xj, yj] = poly[j];
    if ((yi > y) !== (yj > y) && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) c = !c;
  }
  return c;
};

// The article's photograph as its page shows it, covering a box, MARK canvas pixels to a picture pixel.
function photoCanvas(w, h) {
  const c = document.createElement('canvas');
  c.width = Math.round(w * MARK); c.height = Math.round(h * MARK);
  const ctx = c.getContext('2d', { willReadFrequently: true });
  const img = PHOTO_IMAGES.lake, k = Math.max(c.width / img.naturalWidth, c.height / img.naturalHeight);
  ctx.imageSmoothingQuality = 'high';
  ctx.drawImage(img, (c.width - img.naturalWidth * k) / 2, (c.height - img.naturalHeight * k) / 2, img.naturalWidth * k, img.naturalHeight * k);
  return c;
}

// The photograph with its markup, in canvas pixels MARK to a picture pixel. Strokes are laid in order over the picture
// as taken, and rubbing out brings that picture back.
class InkLayer {
  constructor(host, rect) {
    this.rect = rect;
    const c = photoCanvas(rect[2] - rect[0], rect[3] - rect[1]);
    this.W = c.width; this.H = c.height;
    c.className = 'ed-ink';
    Object.assign(c.style, { width: `${rect[2] - rect[0]}px`, height: `${rect[3] - rect[1]}px` });
    const ctx = c.getContext('2d', { willReadFrequently: true });
    this.photo = new Uint8ClampedArray(ctx.getImageData(0, 0, this.W, this.H).data);
    this.base = new Uint8ClampedArray(this.photo);
    this.out = new ImageData(this.W, this.H);
    this.out.data.set(this.base);
    ctx.putImageData(this.out, 0, 0);
    this.canvas = c; this.ctx = ctx;
    host.appendChild(c);
    this.floatEl = el('canvas', 'ed-float', host);
    this.records = [];
    this.live = null;
  }
  toCanvas(x, y) { return [(x - this.rect[0]) * MARK, (y - this.rect[1]) * MARK]; }
  toPicture(x, y) { return [x / MARK + this.rect[0], y / MARK + this.rect[1]]; }
  clip(b) { return b ? [Math.max(b[0], 0), Math.max(b[1], 0), Math.min(b[2], this.W), Math.min(b[3], this.H)] : null; }
  record(s) { return { s, ...(INK.maskOf(s, this.W, this.H) || { mask: null, area: null }) }; }

  // Shows the base, and the stroke in progress over it, within an area.
  present(area) {
    const a = this.clip(area);
    if (!a || a[0] >= a[2] || a[1] >= a[3]) return;
    const out = this.out.data, W = this.W;
    for (let y = a[1]; y < a[3]; y++) out.set(this.base.subarray((y * W + a[0]) * 4, (y * W + a[2]) * 4), (y * W + a[0]) * 4);
    const L = this.live;
    if (L && L.s.bounds) INK.blend(L.s, L.mask, [0, 0, W, this.H], out, W, this.photo, a);
    this.ctx.putImageData(this.out, 0, 0, a[0], a[1], a[2] - a[0], a[3] - a[1]);
  }
  // Lays every stroke again from the picture as taken; the pieces an eraser cut one stroke into are drawn together.
  rebuild(hidden = null) {
    this.base.set(this.photo);
    const recs = this.records;
    for (let i = 0; i < recs.length;) {
      const r = recs[i];
      let j = i + 1;
      if (r.s.family) while (j < recs.length && recs[j].s.family === r.s.family) j++;
      const group = recs.slice(i, j).filter((q) => q.mask && !(hidden && hidden.has(q)));
      i = j;
      if (!group.length) continue;
      if (group.length === 1) { INK.blend(group[0].s, group[0].mask, group[0].area, this.base, this.W, this.photo); continue; }
      let area = null;
      for (const q of group) area = INK.union(area, q.area);
      const sw = area[2] - area[0], merged = new Float32Array(sw * (area[3] - area[1]));
      for (const q of group) {
        const qw = q.area[2] - q.area[0];
        for (let y = q.area[1]; y < q.area[3]; y++) for (let x = q.area[0]; x < q.area[2]; x++) {
          const m = q.mask[(y - q.area[1]) * qw + (x - q.area[0])], at = (y - area[1]) * sw + (x - area[0]);
          if (m > merged[at]) merged[at] = m;
        }
      }
      INK.blend(group[0].s, merged, area, this.base, this.W, this.photo);
    }
    this.present([0, 0, this.W, this.H]);
  }

  begin(s) {
    this.live = { s, trail: INK.newTrail(), mask: new Float32Array(this.W * this.H), shown: null, dirty: true };
  }
  // Lays and draws what the stroke in progress has gathered since the last frame.
  update(finished = false) {
    const L = this.live;
    if (!L || (!L.dirty && !finished)) return;
    L.dirty = false;
    const s = L.s;
    const full = [0, 0, this.W, this.H];
    const before = s.stamps.length;
    INK.layStamps(s, L.trail, finished);
    let redraw = L.trail.reshaped;
    L.trail.reshaped = false;
    if (finished && s.mouse && (s.tool === 'pen' || s.tool === 'brush')) { INK.relayStamps(s); redraw = true; }
    if (redraw) { L.mask.fill(0); INK.drawStamps(s, 0, s.stamps.length, full, L.mask); }
    else INK.drawStamps(s, s.tool === 'highlighter' ? Math.max(before - 1, 0) : before, s.stamps.length, full, L.mask);
    const area = INK.union(L.shown, s.bounds || [0, 0, 0, 0]);
    L.shown = s.bounds ? s.bounds.slice() : L.shown;
    this.present(area);
  }
  // The stroke in progress becomes part of the picture; its record is returned.
  finish() {
    const L = this.live;
    this.update(true);
    this.live = null;
    if (!L.s.bounds) return null;
    const area = this.clip(L.s.bounds);
    if (area[0] >= area[2] || area[1] >= area[3]) return null;
    const sw = area[2] - area[0], mask = new Float32Array(sw * (area[3] - area[1]));
    for (let y = area[1]; y < area[3]; y++) mask.set(L.mask.subarray(y * this.W + area[0], y * this.W + area[2]), (y - area[1]) * sw);
    const rec = { s: L.s, mask, area };
    INK.blend(rec.s, mask, area, this.base, this.W, this.photo);
    this.present(area);
    return rec;
  }

  // The strokes of a selection, painted as one picture that moves until they are put down.
  lift(recs) {
    let area = null;
    for (const r of recs) if (r.area) area = INK.union(area, r.area);
    this.rebuild(new Set(recs));
    if (!area) return;
    const w = area[2] - area[0], h = area[3] - area[1];
    const acc = new Float32Array(w * h * 4);
    for (const r of recs) if (r.mask) INK.paint(r.s, r.mask, [r.area[0] - area[0], r.area[1] - area[1], r.area[2] - area[0], r.area[3] - area[1]], acc, w, h);
    const f = this.floatEl;
    f.width = w; f.height = h;
    f.getContext('2d').putImageData(INK.toImage(acc, w, h), 0, 0);
    const [x, y] = this.toPicture(area[0], area[1]);
    Object.assign(f.style, { display: 'block', left: `${x - this.rect[0]}px`, top: `${y - this.rect[1]}px`, width: `${w / MARK}px`, height: `${h / MARK}px`, transform: 'none' });
  }
  float(dx, dy) { this.floatEl.style.transform = `translate(${dx}px, ${dy}px)`; }
  drop() { this.floatEl.style.display = 'none'; }
}

// Markup on the page beside the photograph, where it is light paper and text: laid over it and multiplied with it, as
// the highlighter is over anything light.
class PaperInk {
  constructor(host, rect) {
    this.rect = rect;
    this.W = Math.round((rect[2] - rect[0]) * MARK); this.H = Math.round((rect[3] - rect[1]) * MARK);
    const c = el('canvas', 'ed-paper', host);
    c.width = this.W; c.height = this.H;
    Object.assign(c.style, { left: `${rect[0]}px`, top: `${rect[1]}px`, width: `${rect[2] - rect[0]}px`, height: `${rect[3] - rect[1]}px` });
    this.ctx = c.getContext('2d');
    this.acc = new Float32Array(this.W * this.H * 4);
    this.img = new ImageData(this.W, this.H);
    this.records = [];
    this.live = null;
  }
  contains(x, y) { return x >= this.rect[0] && x < this.rect[2] && y >= this.rect[1] && y < this.rect[3]; }
  toCanvas(x, y) { return [(x - this.rect[0]) * MARK, (y - this.rect[1]) * MARK]; }
  lay(s, mask, area, acc) { INK.paint({ ...s, tool: 'monoline' }, mask, area, acc, this.W, this.H); }
  present(area) {
    const W = this.W, a = [Math.max(area[0], 0), Math.max(area[1], 0), Math.min(area[2], W), Math.min(area[3], this.H)];
    if (a[0] >= a[2] || a[1] >= a[3]) return;
    const L = this.live, d = this.img.data, acc = this.acc;
    const op = L ? Math.min(Math.max(L.s.opacity, 0), 1) : 0, ink = L ? [(L.s.color >> 16) & 255, (L.s.color >> 8) & 255, L.s.color & 255] : null;
    for (let y = a[1]; y < a[3]; y++) for (let x = a[0]; x < a[2]; x++) {
      const i = (y * W + x) * 4;
      let r = acc[i], g = acc[i + 1], b = acc[i + 2], al = acc[i + 3];
      if (L) {
        const k = Math.min(L.mask[y * W + x], 1) * op;
        if (k > 0) { r = r * (1 - k) + ink[0] * k; g = g * (1 - k) + ink[1] * k; b = b * (1 - k) + ink[2] * k; al = al * (1 - k) + 255 * k; }
      }
      if (al <= 0) { d[i + 3] = 0; continue; }
      const u = 255 / al;
      d[i] = r * u; d[i + 1] = g * u; d[i + 2] = b * u; d[i + 3] = al;
    }
    this.ctx.putImageData(this.img, 0, 0, a[0], a[1], a[2] - a[0], a[3] - a[1]);
  }
  rebuild() {
    this.acc.fill(0);
    for (const r of this.records) if (r.mask) this.lay(r.s, r.mask, r.area, this.acc);
    this.present([0, 0, this.W, this.H]);
  }
  begin(s) { this.live = { s, trail: INK.newTrail(), mask: new Float32Array(this.W * this.H), shown: null, dirty: true }; }
  update(finished = false) {
    const L = this.live;
    if (!L || (!L.dirty && !finished)) return;
    L.dirty = false;
    const s = L.s, full = [0, 0, this.W, this.H], before = s.stamps.length;
    INK.layStamps(s, L.trail, finished);
    let redraw = L.trail.reshaped;
    L.trail.reshaped = false;
    if (finished && s.mouse && (s.tool === 'pen' || s.tool === 'brush')) { INK.relayStamps(s); redraw = true; }
    if (redraw) { L.mask.fill(0); INK.drawStamps(s, 0, s.stamps.length, full, L.mask); }
    else INK.drawStamps(s, Math.max(before - 1, 0), s.stamps.length, full, L.mask);
    const area = INK.union(L.shown, L.s.bounds || [0, 0, 0, 0]);
    L.shown = L.s.bounds ? L.s.bounds.slice() : L.shown;
    this.present(area);
  }
  finish() {
    const L = this.live;
    this.update(true);
    if (!L.s.bounds) { this.live = null; return null; }
    const area = [Math.max(L.s.bounds[0], 0), Math.max(L.s.bounds[1], 0), Math.min(L.s.bounds[2], this.W), Math.min(L.s.bounds[3], this.H)];
    this.live = null;
    if (area[0] >= area[2] || area[1] >= area[3]) return null;
    const sw = area[2] - area[0], mask = new Float32Array(sw * (area[3] - area[1]));
    for (let y = area[1]; y < area[3]; y++) mask.set(L.mask.subarray(y * this.W + area[0], y * this.W + area[2]), (y - area[1]) * sw);
    const rec = { s: L.s, mask, area };
    this.lay(rec.s, mask, area, this.acc);
    this.present(area);
    return rec;
  }
}

// The markup toolbar: the tools standing in a row with the chosen one raised, the colors, and the fold button; carried
// by its grip, it settles on an even grid over the screen, or stands along a side when let go near one, its tools
// pointing to the middle. Folded, it is a round button in the nearest corner showing the tool in hand.
class Toolbar {
  constructor(E) {
    this.E = E;
    this.root = el('div', 'tb', E.root);
    this.shapeEl = el('div', 'tb-shape', this.root);
    this.wshadow = el('div', 'tb-wshadow', this.shapeEl);
    this.rshadow = el('div', 'tb-rshadow', this.shapeEl);
    this.outer = el('div', 'tb-outer', this.shapeEl);
    this.inner = el('div', 'tb-inner', this.outer);
    this.contents = el('div', 'tb-contents', this.inner);
    this.badgeEl = el('div', 'tb-badge', this.inner);
    this.badgeLine = el('canvas', '', this.badgeEl);
    this.badgeArt = el('canvas', '', this.badgeEl);
    this.badgeVeil = el('i', '', this.badgeEl);
    this.popEl = el('div', 'tb-pop', E.root);
    this.popBody = el('canvas', '', this.popEl);
    this.knobEl = el('canvas', 'tb-knob', this.popEl);
    for (const k of ['alpha', 'slide', 'contentsA', 'badgeA', 'wsA', 'rsA', 'foldHover', 'badgeHover', 'popA']) this[k] = new Spring(0);
    for (const k of ['sx', 'sy', 'sw', 'sh', 'sr', 'gl', 'gt', 'gr', 'gb', 'gRound']) this[k] = new Spring(0);
    this.lift = new Spring(1); this.popS = new Spring(1); this.gripA = new Spring(0.26);
    this.slots = TOOL_KINDS.map((kind) => {
      const holder = el('div', 'tb-tool', this.contents);
      return { kind, holder, raise: new Spring(0), raised: 0, key: '' };
    });
    this.swatches = [...INK_COLORS, 'hue'].map((color) => ({ color, c: el('canvas', 'tb-swatch', this.contents), key: '' }));
    this.foldEl = el('div', 'tb-fold', this.contents);
    this.foldVeil = el('i', '', this.foldEl);
    const fi = ART.icon('fold', 40, PAL.ink);
    this.foldEl.appendChild(fi);
    this.gripEl = el('div', 'tb-grip', this.contents);
    this.upright = false; this.turns = 0; this.laid = -1; this.folded = false; this.shown = false;
    this.panel = this.settle([640, 731], false);
    this.turns = this.turnsAt(this.panel, false);
    this.button = this.buttonRect(this.panel);
    this.pop = null; this.hoverSlot = -1; this.overGrip = false;
    this.layout();
    this.morph(false, true);
  }

  // ------------------------------------------------------------ placing
  extent(up) { return up ? [ED.depth, ED.length] : [ED.length, ED.depth]; }
  room(up) { const [w, h] = this.extent(up); return [ED.margin, ED.ceiling, 1280 - ED.margin - w, 800 - ED.margin - h]; }
  settle(center, up) {
    const room = this.room(up), [ew, eh] = this.extent(up);
    const snap = (from, to, at) => {
      if (to <= from) return Math.floor((from + to) / 2);
      const travel = to - from, steps = Math.max(2, 2 * Math.round(travel / (ED.grid * 2))), each = travel / steps;
      return from + Math.round(each * clamp(Math.round((at - from) / each), 0, steps));
    };
    const x = up ? (center[0] * 2 < 1280 ? room[0] : room[2]) : snap(room[0], room[2], center[0] - ew / 2);
    const y = snap(room[1], room[3], center[1] - eh / 2);
    return [x, y, x + ew, y + eh];
  }
  turnsAt(r, up) { return up ? (r[0] + r[2] < 1280 ? 1 : 3) : (r[1] + r[3] < 800 ? 2 : 0); }
  buttonRect(r) {
    const left = r[0] + r[2] > 1281 ? 1280 - ED.margin - ED.round : ED.margin;
    const top = r[1] + r[3] < 800 ? ED.ceiling : 800 - ED.margin - ED.round;
    return [left, top, left + ED.round, top + ED.round];
  }
  side() {
    if (this.upright) return this.turns === 1 ? 'left' : 'right';
    const room = this.room(false);
    return this.panel[1] >= room[3] ? 'bottom' : this.panel[1] <= room[1] ? 'top' : null;
  }

  // ------------------------------------------------------------ laying out
  look(kind) {
    const t = this.E.tools;
    const look = { barrel: PAL.barrel, shade: PAL.shade, edge: PAL.edge, ink: PAL.edge, percent: -1, label: PAL.ink, labelTurns: this.turns };
    const inkSet = t.inks[kind];
    if (inkSet) {
      look.ink = inkSet.color;
      const p = Math.round(inkSet.opacity * 100);
      if (p < 100) look.percent = p;
    }
    look.cross = kind === 'eraser' && t.objectEraser;
    return look;
  }
  paintTool(slot) {
    const look = this.look(slot.kind);
    const key = JSON.stringify([look, this.turns]);
    if (key === slot.key) return;
    slot.key = key;
    const art = ART.turn(ART.tool(slot.kind, 30 * DPR, 106 * DPR, DPR, look), this.turns);
    art.style.width = `${art.width / DPR}px`;
    art.style.height = `${art.height / DPR}px`;
    slot.holder.innerHTML = '';
    slot.holder.appendChild(art);
    slot.art = art;
  }
  chosenSwatch() {
    const t = this.E.tools, color = t.inks[this.E.inkTool()].color;
    const i = INK_COLORS.indexOf(color);
    return i >= 0 ? i : t.customUsed && t.custom === color ? 5 : -1;
  }
  paintSwatches() {
    const t = this.E.tools, chosen = this.chosenSwatch();
    this.swatches.forEach((sw, i) => {
      const on = i === chosen;
      const key = `${on}${t.customUsed}${t.custom}`;
      if (key === sw.key) return;
      sw.key = key;
      const art = sw.color === 'hue' ? ART.hueSwatch(ED.swatch * DPR, t.custom, t.customUsed, on, PAL.panel) : ART.swatch(ED.swatch * DPR, sw.color, on, PAL.panel);
      sw.c.width = sw.c.height = ED.swatch * DPR;
      sw.c.getContext('2d').drawImage(art, 0, 0);
    });
  }
  refresh() {
    for (const slot of this.slots) this.paintTool(slot);
    this.paintSwatches();
    this.renderPopover();
  }
  layout() {
    const [pl, pt, pr, pb] = this.panel, pw = pr - pl, ph = pb - pt;
    const up = this.upright, turns = this.turns;
    const local = (along, across) => (up ? [across, along] : [along, across]);
    const depth = up ? pw : ph;
    const turned = turns !== this.laid;
    this.laid = turns;
    this.slots.forEach((slot, i) => {
      const along = ED.pad + ED.cell * i;
      const corner = local(along, 0);
      slot.rect = [pl + corner[0], pt + corner[1], pl + corner[0] + (up ? pw : ED.cell), pt + corner[1] + (up ? ED.cell : ph)];
      const centered = along + (ED.cell - 30) / 2;
      const at = turns === 2 ? [centered, ph - ED.rest - 106] : turns === 1 ? [pw - ED.rest - 106, centered] : turns === 3 ? [ED.rest, centered] : [centered, ED.rest];
      Object.assign(slot.holder.style, { left: `${at[0]}px`, top: `${at[1]}px` });
      if (turned) slot.raise.snap(slot.raised);
      this.paintTool(slot);
    });
    const colors = ED.pad + ED.cell * 9 + ED.section, first = Math.floor((depth - (ED.swatch * 2 + ED.swatchGap)) / 2);
    this.swatches.forEach((sw, i) => {
      const at = local(colors + (i % 3) * (ED.swatch + ED.swatchGap), first + Math.floor(i / 3) * (ED.swatch + ED.swatchGap));
      sw.rect = [pl + at[0], pt + at[1], pl + at[0] + ED.swatch, pt + at[1] + ED.swatch];
      Object.assign(sw.c.style, { left: `${at[0]}px`, top: `${at[1]}px` });
    });
    this.paintSwatches();
    const fold = local((up ? ph : pw) - ED.pad - ED.fold, Math.floor((depth - ED.fold) / 2));
    this.foldRect = [pl + fold[0], pt + fold[1], pl + fold[0] + ED.fold, pt + fold[1] + ED.fold];
    Object.assign(this.foldEl.style, { left: `${fold[0]}px`, top: `${fold[1]}px` });
    const mx = pl + Math.floor(pw / 2), my = pt + Math.floor(ph / 2), reach = 84, gd = 20, inset = 9;
    if (turns === 2) { this.grip = [pw / 2, ph - inset]; this.gripRect = [mx - reach / 2, pb - gd, mx + reach / 2, pb]; }
    else if (turns === 1) { this.grip = [pw - inset, ph / 2]; this.gripRect = [pr - gd, my - reach / 2, pr, my + reach / 2]; }
    else if (turns === 3) { this.grip = [inset, ph / 2]; this.gripRect = [pl, my - reach / 2, pl + gd, my + reach / 2]; }
    else { this.grip = [pw / 2, inset]; this.gripRect = [mx - reach / 2, pt, mx + reach / 2, pt + gd]; }
    this.placeGrip(false, true);
    Object.assign(this.wshadow.style, { width: `${pw}px`, height: `${ph}px`, borderRadius: `${ED.radius}px` });
  }
  placeGrip(held, immediate) {
    const length = held ? 48 : 36, thickness = held ? 7 : 4;
    const across = this.turns % 2 === 1;
    const hw = (across ? thickness : length) / 2, hh = (across ? length : thickness) / 2;
    const set = (s, v) => (immediate ? s.snap(v) : s.to(v, EDK.grip));
    const l = Math.round(this.grip[0] - hw), t = Math.round(this.grip[1] - hh);
    set(this.gl, l); set(this.gt, t); set(this.gr, l + hw * 2); set(this.gb, t + hh * 2); set(this.gRound, thickness / 2);
  }
  morph(fold, immediate) {
    const to = fold ? this.button : this.panel;
    const set = (s, v, spec, delay = 0) => (immediate ? s.snap(v) : s.to(v, spec, delay));
    set(this.sx, to[0], EDK.toolbar); set(this.sy, to[1], EDK.toolbar);
    set(this.sw, fold ? ED.round : this.panel[2] - this.panel[0], EDK.toolbar); set(this.sh, fold ? ED.round : this.panel[3] - this.panel[1], EDK.toolbar);
    set(this.sr, fold ? ED.round / 2 : ED.radius, EDK.toolbar);
    if (fold) { set(this.contentsA, 0, EDK.quick); set(this.wsA, 0, EDK.quick); set(this.badgeA, 1, EDK.fade, 0.16); set(this.rsA, 1, EDK.fade, 0.22); }
    else { set(this.badgeA, 0, EDK.quick); set(this.rsA, 0, EDK.quick); set(this.contentsA, 1, EDK.fade, 0.12); set(this.wsA, 1, EDK.fade, 0.22); }
  }
  land(rect, up) {
    const turns = this.turns;
    this.upright = up;
    this.panel = rect;
    this.turns = this.turnsAt(rect, up);
    this.layout();
    if (this.turns !== turns) { this.contentsA.snap(0); this.wsA.snap(0); }
    this.morph(false, false);
  }
  show(delay = 0) {
    this.shown = true;
    const r = this.folded ? this.button : this.panel;
    const away = r[1] + r[3] < 800 ? -1 : 1;
    if (this.alpha.value < 0.02) this.slide.snap(24 * away);
    this.alpha.to(1, EDK.fade, delay);
    this.slide.to(0, EDK.toolbar, delay);
  }
  hide() {
    this.shown = false;
    this.closePopover();
    const r = this.folded ? this.button : this.panel;
    this.alpha.to(0, EDK.fade);
    this.slide.to(16 * (r[1] + r[3] < 800 ? -1 : 1), EDK.fade);
  }
  fold(on) {
    if (on === this.folded) return;
    this.folded = on;
    this.closePopover();
    if (on) { this.button = this.buttonRect(this.panel); this.renderBadge(); }
    this.morph(on, false);
    this.foldHover.to(0, EDK.quick);
    this.hoverSlot = -1;
  }

  // ------------------------------------------------------------ the pointer
  contains(p) {
    if (!this.shown) return false;
    if (this.pop && inside(p, this.pop.rect)) return true;
    return inside(p, this.folded ? this.button : this.panel);
  }
  onGrip(p) { return this.shown && !this.folded && (this.gripping || inside(p, this.gripRect)); }
  press(p) {
    if (!this.shown) return null;
    const E = this.E, t = E.tools;
    if (this.pop && inside(p, this.pop.rect)) {
      const g = this.pop;
      if (g.kind === 'colors') {
        if (!inside(p, g.grid)) return null;
        const c = clamp(Math.floor((p.x - g.grid[0]) / 20), 0, 11), r = clamp(Math.floor((p.y - g.grid[1]) / 20), 0, 9);
        this.setColor(ART.gridColor(c, r), true);
        return 'color';
      }
      for (let i = 0; i < 5; i++) {
        if (!inside(p, g.cells[i])) continue;
        if (g.kind === 'eraser') t.eraserWidth = i; else t.inks[E.inkTool()].width = i;
        this.renderPopover();
        return 'ink';
      }
      if (g.kind === 'eraser') {
        for (let i = 0; i < 2; i++) {
          if (!inside(p, g.modes[i])) continue;
          t.objectEraser = i === 1;
          this.refresh();
          return 'ink';
        }
        return null;
      }
      if (inside(p, g.track)) { this.dragging = true; return this.drag(p); }
      return null;
    }
    if (!inside(p, this.folded ? this.button : this.panel)) return null;
    this.last = { x: p.x, y: p.y };
    if (this.folded) { this.pressing = true; return null; }
    if (inside(p, this.gripRect)) {
      this.closePopover();
      this.pressing = this.gripping = true;
      this.carrying = false;
      this.grab = [p.x - Math.round(this.sx.value), p.y - Math.round(this.sy.value)];
      this.hoverSlot = -1;
      this.lift.to(1.025, EDK.lift);
      this.placeGrip(true, false);
      this.gripA.to(0.62, EDK.quick);
      return null;
    }
    if (inside(p, this.foldRect)) { this.fold(true); return 'folded'; }
    for (const slot of this.slots) {
      if (!inside(p, slot.rect)) continue;
      const center = [Math.floor((slot.rect[0] + slot.rect[2]) / 2), Math.floor((slot.rect[1] + slot.rect[3]) / 2)];
      if (slot.kind === 'ruler') { this.closePopover(); E.rulerChosen = !E.rulerChosen; return 'ruler'; }
      if (slot.kind === t.tool) {
        if (INK.isInk(slot.kind)) this.openPopover('ink', center);
        if (slot.kind === 'eraser') this.openPopover('eraser', center);
        return null;
      }
      this.closePopover();
      t.tool = slot.kind;
      if (INK.isInk(slot.kind)) t.lastInk = slot.kind;
      this.paintSwatches();
      return 'tool';
    }
    for (const sw of this.swatches) {
      if (!inside(p, sw.rect)) continue;
      if (sw.color === 'hue') { this.openPopover('colors', [Math.floor((sw.rect[0] + sw.rect[2]) / 2), Math.floor((sw.rect[1] + sw.rect[3]) / 2)]); return null; }
      this.closePopover();
      this.setColor(sw.color, false);
      return 'color';
    }
    return null;
  }
  drag(p) {
    if (this.pressing && !this.dragging) {
      if (p.x === this.last.x && p.y === this.last.y) return null;
      this.last = { x: p.x, y: p.y };
      if (!this.gripping) return null;
      if (!this.carrying) { this.carrying = true; this.foldHover.to(0, EDK.quick); }
      this.sx.snap(p.x - this.grab[0]);
      this.sy.snap(p.y - this.grab[1]);
      return null;
    }
    if (!this.dragging || !this.pop || this.pop.kind !== 'ink') return null;
    const g = this.pop, tw = g.track[2] - g.track[0], th = g.track[3] - g.track[1];
    const ink = this.E.tools.inks[this.E.inkTool()];
    const opacity = Math.max(Math.round(clamp((p.x - g.track[0] - th / 2) / Math.max(tw - th, 1), 0, 1) * 100) / 100, 0.05);
    if (opacity === ink.opacity) return null;
    ink.opacity = opacity;
    this.placeKnob();
    this.paintTool(this.slots[TOOL_KINDS.indexOf(this.E.inkTool())]);
    return 'ink';
  }
  release() {
    this.dragging = false;
    const { pressing, gripping, carrying } = this;
    this.pressing = this.gripping = this.carrying = false;
    if (!pressing) return null;
    if (this.folded) {
      if (!inside(this.last, this.button)) return null;
      this.fold(false);
      return 'unfolded';
    }
    if (!gripping) return null;
    let ev = null;
    if (carrying) {
      const reach = ED.margin + ED.sideReach + ED.depth;
      const up = this.last.x < reach || this.last.x >= 1280 - reach;
      const pw = this.panel[2] - this.panel[0], ph = this.panel[3] - this.panel[1];
      const target = this.settle([this.last.x - this.grab[0] + Math.floor(pw / 2), this.last.y - this.grab[1] + Math.floor(ph / 2)], up);
      if (up !== this.upright || target.join() !== this.panel.join()) ev = 'placed';
      this.land(target, up);
    }
    this.lift.to(1, EDK.lift);
    this.placeGrip(false, false);
    this.overGrip = inside(this.last, this.gripRect);
    this.gripA.to(this.overGrip ? 0.42 : 0.26, EDK.fade);
    return ev;
  }
  hover(p) {
    if (this.gripping) return;
    const onGrip = this.shown && !this.folded && inside(p, this.gripRect);
    let over = -1;
    if (this.shown && !this.folded && !onGrip && inside(p, this.panel)) this.slots.forEach((s, i) => { if (inside(p, s.rect)) over = i; });
    this.hoverSlot = over;
    if (onGrip !== this.overGrip) { this.overGrip = onGrip; this.gripA.to(onGrip ? 0.42 : 0.26, EDK.quick); }
    const onFold = this.shown && !this.folded && inside(p, this.foldRect);
    if (this.foldHover.target !== (onFold ? 0.08 : 0)) this.foldHover.to(onFold ? 0.08 : 0, EDK.quick);
    const onButton = this.shown && this.folded && inside(p, this.button);
    if (this.badgeHover.target !== (onButton ? 0.08 : 0)) this.badgeHover.to(onButton ? 0.08 : 0, EDK.quick);
  }
  // The chosen tool, and the one under the pointer, stand out toward the edge the tools point to.
  step() {
    const t = this.E.tools;
    this.slots.forEach((slot, i) => {
      const chosen = slot.kind === 'ruler' ? this.E.rulerChosen : slot.kind === t.tool;
      const raised = chosen ? 15 : i === this.hoverSlot ? 3.5 : 0;
      if (raised !== slot.raised) { slot.raised = raised; slot.raise.to(raised, EDK.toolLift); }
    });
  }
  setColor(color, custom) {
    const t = this.E.tools;
    if (!INK.isInk(t.tool)) t.tool = t.lastInk;
    t.inks[t.tool].color = color;
    if (custom) { t.custom = color; t.customUsed = true; }
    this.refresh();
  }

  // ------------------------------------------------------------ popovers
  // A popover opens on the side of the toolbar the tools point to, beside what opened it.
  openPopover(kind, anchor) {
    if (this.pop && this.pop.kind === kind) { this.closePopover(); return; }
    let w = 12 * 2 + 46 * 5, h = 12 * 2 + 46 + ED.popGap + (kind === 'eraser' ? 32 : 28);
    if (kind === 'colors') { w = 12 * 2 + 20 * 12; h = 12 * 2 + 20 * 10; }
    const ax = clamp(Math.round(anchor[0] - w / 2), ED.margin, Math.max(1280 - ED.margin - w, ED.margin));
    const ay = clamp(Math.round(anchor[1] - h / 2), ED.margin, Math.max(800 - ED.margin - h, ED.margin));
    let x = ax, y = this.panel[1] - ED.popGap - h, cx = clamp(anchor[0] - x, 0, w), cy = h;
    if (this.turns === 2) { y = this.panel[3] + ED.popGap; cy = 0; }
    else if (this.turns === 1) { x = this.panel[2] + ED.popGap; y = ay; cx = 0; cy = clamp(anchor[1] - y, 0, h); }
    else if (this.turns === 3) { x = this.panel[0] - ED.popGap - w; y = ay; cx = w; cy = clamp(anchor[1] - y, 0, h); }
    const inner = (l, t, iw, ih) => [x + l, y + t, x + l + iw, y + t + ih];
    const row = 12 + 46 + ED.popGap;
    this.pop = {
      kind, x, y, w, h, rect: [x, y, x + w, y + h],
      cells: [0, 1, 2, 3, 4].map((i) => inner(12 + 46 * i, 12, 46, 46)),
      track: inner(12, row, 230, 28), modes: [inner(12, row, 115, 32), inner(12 + 115, row, 115, 32)], grid: inner(12, 12, 240, 200),
    };
    Object.assign(this.popEl.style, { left: `${x}px`, top: `${y}px`, width: `${w}px`, height: `${h}px`, transformOrigin: `${cx}px ${cy}px`, display: 'block' });
    this.renderPopover();
    this.popA.snap(0).to(1, EDK.fade);
    this.popS.snap(0.94).to(1, EDK.pop);
  }
  closePopover() {
    if (!this.pop) return;
    this.pop = null;
    this.dragging = false;
    this.popA.to(0, EDK.quick);
    this.popS.to(0.94, EDK.fade);
  }
  sample(tool, width, color) {
    const cell = 46 * DPR, unit = cell / 46;
    const s = { tool, color, opacity: 1, width: Math.min(width, 16) * DPR, scale: DPR, zoom: 1, tone: 1, chisel: 78, mouse: false, seed: 7, points: [], stamps: [], bounds: null };
    for (let i = 0; i <= 64; i++) {
      const t = i / 64;
      s.points.push({ x: (11 + 24 * t) * unit, y: (23 + 8 * Math.sin(Math.PI * 2 * t * 0.85 + 0.4)) * unit, pressure: 0.35 + 0.65 * Math.sin(Math.PI * t), time: t * 0.3 });
    }
    INK.layStamps(s, INK.newTrail(), true);
    const m = INK.maskOf(s, cell, cell);
    const acc = new Float32Array(cell * cell * 4);
    if (m) INK.paint(s, m.mask, m.area, acc, cell, cell);
    const c = document.createElement('canvas');
    c.width = c.height = cell;
    c.getContext('2d').putImageData(INK.toImage(acc, cell, cell), 0, 0);
    return c;
  }
  renderPopover() {
    const g = this.pop;
    if (!g) return;
    const t = this.E.tools, c = this.popBody;
    c.width = g.w * DPR; c.height = g.h * DPR;
    Object.assign(c.style, { width: `${g.w}px`, height: `${g.h}px` });
    const ctx = c.getContext('2d');
    ctx.scale(DPR, DPR);
    ctx.fillStyle = 'rgba(255,255,255,.10)';
    ctx.beginPath(); ctx.roundRect(0, 0, g.w, g.h, 20); ctx.fill();
    ctx.fillStyle = hexc(PAL.panel);
    ctx.beginPath(); ctx.roundRect(1, 1, g.w - 2, g.h - 2, 19); ctx.fill();
    this.knobEl.style.display = 'none';
    if (g.kind === 'colors') {
      const color = t.inks[this.E.inkTool()].color;
      let cc = -1, cr = -1;
      for (let r = 0; r < 10 && cc < 0; r++) for (let q = 0; q < 12; q++) if (ART.gridColor(q, r) === color) { cc = q; cr = r; break; }
      ctx.save();
      ctx.beginPath(); ctx.roundRect(12, 12, 240, 200, 8); ctx.clip();
      for (let r = 0; r < 10; r++) for (let q = 0; q < 12; q++) { ctx.fillStyle = hexc(ART.gridColor(q, r)); ctx.fillRect(12 + q * 20, 12 + r * 20, 20, 20); }
      ctx.restore();
      if (cc >= 0) {
        const x = 12 + cc * 20, y = 12 + cr * 20;
        ctx.strokeStyle = 'rgba(0,0,0,.55)'; ctx.lineWidth = 3.2;
        ctx.beginPath(); ctx.roundRect(x - 0.5, y - 0.5, 21, 21, 3); ctx.stroke();
        ctx.strokeStyle = '#fff'; ctx.lineWidth = 2;
        ctx.beginPath(); ctx.roundRect(x + 0.8, y + 0.8, 18.4, 18.4, 2.4); ctx.stroke();
      }
      return;
    }
    const eraser = g.kind === 'eraser';
    const tool = eraser ? 'eraser' : this.E.inkTool();
    const chosen = eraser ? t.eraserWidth : t.inks[tool].width;
    for (let i = 0; i < 5; i++) {
      const x = 12 + 46 * i, on = i === chosen;
      if (on) { ctx.fillStyle = hexc(PAL.chosen); ctx.beginPath(); ctx.roundRect(x, 12, 46, 46, 11); ctx.fill(); }
      const ink = on ? PAL.chosenInk : PAL.ink;
      if (eraser) {
        const d = Math.min(ERASER_WIDTHS[i] * 0.55 + 5, 34);
        ctx.strokeStyle = hexc(ink); ctx.lineWidth = 1.4;
        ctx.beginPath(); ctx.arc(x + 23, 35, d / 2 - 0.7, 0, Math.PI * 2); ctx.stroke();
      } else {
        const key = `${tool}${i}${ink}`;
        this.samples = this.samples || {};
        if (!this.samples[key]) this.samples[key] = this.sample(tool, t.inks[tool].widths[i], ink);
        ctx.drawImage(this.samples[key], x, 12, 46, 46);
      }
    }
    const row = 12 + 46 + ED.popGap;
    if (eraser) {
      ctx.fillStyle = hexc(PAL.control);
      ctx.beginPath(); ctx.roundRect(12, row, 230, 32, 16); ctx.fill();
      const pick = t.objectEraser ? 1 : 0;
      ctx.fillStyle = hexc(PAL.chosen);
      ctx.beginPath(); ctx.roundRect(12 + 115 * pick + 3, row + 3, 109, 26, 13); ctx.fill();
      ctx.font = `600 13px ${LABEL_FONT}`;
      ctx.textAlign = 'left';
      const cap = ctx.measureText('H').actualBoundingBoxAscent;
      ['Pixel Eraser', 'Object Eraser'].forEach((label, i) => {
        const m = ctx.measureText(label);
        ctx.fillStyle = hexc(i === pick ? PAL.chosenInk : PAL.ink);
        ctx.fillText(label, 12 + 115 * i + 57.5 - (m.actualBoundingBoxRight - m.actualBoundingBoxLeft) / 2, row + 16 + cap / 2);
      });
      return;
    }
    ctx.drawImage(this.trackArt(t.inks[tool].color), 12, row, 230, 28);
    this.placeKnob();
  }
  // Checks fading into the color, and the knob showing the color at its opacity over them.
  trackArt(color) {
    const w = 230 * DPR, h = 28 * DPR;
    const c = document.createElement('canvas');
    c.width = w; c.height = h;
    const ctx = c.getContext('2d'), img = ctx.createImageData(w, h);
    const col = [(color >> 16) & 255, (color >> 8) & 255, color & 255];
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const u = x + 0.5, v = y + 0.5;
      const qx = Math.abs(u - w / 2) - w / 2 + h / 2, qy = Math.abs(v - h / 2) - h / 2 + h / 2;
      const d = Math.hypot(Math.max(qx, 0), Math.max(qy, 0)) + Math.min(Math.max(qx, qy), 0) - h / 2;
      const cover = clamp(0.5 - d, 0, 1);
      if (cover <= 0) continue;
      const share = clamp((u - h / 2) / Math.max(w - h, 1), 0, 1);
      const check = (Math.floor(u / DPR / 5) + Math.floor(v / DPR / 5)) & 1 ? 0xD5 : 0xFF;
      const i = (y * w + x) * 4;
      for (let k = 0; k < 3; k++) img.data[i + k] = check + (col[k] - check) * share;
      img.data[i + 3] = cover * 255;
    }
    ctx.putImageData(img, 0, 0);
    return c;
  }
  placeKnob() {
    const g = this.pop;
    if (!g || g.kind !== 'ink') return;
    const ink = this.E.tools.inks[this.E.inkTool()];
    const size = 26 * DPR, c = this.knobEl;
    c.width = c.height = size;
    const ctx = c.getContext('2d'), img = ctx.createImageData(size, size);
    const col = [(ink.color >> 16) & 255, (ink.color >> 8) & 255, ink.color & 255];
    const center = size / 2, r = center - 0.5, ring = Math.round(3 * DPR);
    for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
      const u = x + 0.5, v = y + 0.5, d = Math.hypot(u - center, v - center);
      const outer = clamp(r - d + 0.5, 0, 1);
      if (outer <= 0) continue;
      const rim = clamp(d - (r - 1) + 0.5, 0, 1) * 0.25, inner = clamp(r - ring - d + 0.5, 0, 1);
      const check = (Math.floor(u / DPR / 5) + Math.floor(v / DPR / 5)) & 1 ? 0xD5 : 0xFF;
      const i = (y * size + x) * 4;
      for (let k = 0; k < 3; k++) {
        const within = check + (col[k] - check) * ink.opacity;
        img.data[i + k] = (255 + (within - 255) * inner) * (1 - rim);
      }
      img.data[i + 3] = outer * 255;
    }
    ctx.putImageData(img, 0, 0);
    const tw = 230, th = 28;
    const x = 12 + th / 2 + (tw - th) * ink.opacity - 13, y = 12 + 46 + ED.popGap + (th - 26) / 2;
    Object.assign(c.style, { display: 'block', left: `${Math.round(x)}px`, top: `${Math.round(y)}px`, width: '26px', height: '26px' });
    g.knob = [g.x + Math.round(x) + 13, g.y + Math.round(y) + 13];
  }

  // Folded, the button shows the tool in hand at a slant, the stroke it has just drawn trailing from its point.
  renderBadge() {
    const E = this.E, t = E.tools, tool = E.inkTool(), ink = t.inks[tool];
    const size = ED.round, unit = 30 / 26, k = 0.7, cs = -0.7071068, sn = -0.7071068;
    const look = { barrel: PAL.barrel, shade: PAL.shade, edge: PAL.edge, ink: ink.color, percent: -1, label: PAL.ink };
    const art = ART.tool(tool, 30 * DPR, 106 * DPR, DPR, look);
    this.badgeArt.width = art.width; this.badgeArt.height = art.height;
    this.badgeArt.getContext('2d').drawImage(art, 0, 0);
    const a = k * cs, b = k * sn, c = -k * sn, d = k * cs, tx = 13 * unit, ty = 3.4 * unit, toX = size * 0.36, toY = size * 0.66;
    Object.assign(this.badgeArt.style, { width: '30px', height: '106px', transform: `matrix(${a}, ${b}, ${c}, ${d}, ${toX - (tx * a + ty * c)}, ${toY - (tx * b + ty * d)})` });
    const px = size * DPR;
    const s = { tool, color: ink.color, opacity: Math.max(ink.opacity, 0.6), width: Math.min(ink.widths[ink.width], tool === 'highlighter' ? 9 : 3.2) * DPR,
      scale: DPR, zoom: 1, tone: 1, chisel: 78, mouse: false, seed: 3, points: [], stamps: [], bounds: null };
    for (let i = 0; i <= 40; i++) {
      const f = i / 40;
      s.points.push({ x: (size * 0.10 + (toX - size * 0.10) * f) * DPR, y: (toY + size * 0.07 * Math.sin(f * Math.PI * 2 * 0.9 + 0.6) * (1 - f * 0.6)) * DPR, pressure: 0.45 + 0.4 * f, time: f * 0.12 });
    }
    INK.layStamps(s, INK.newTrail(), true);
    const m = INK.maskOf(s, px, px), acc = new Float32Array(px * px * 4);
    if (m) INK.paint(s, m.mask, m.area, acc, px, px);
    this.badgeLine.width = this.badgeLine.height = px;
    this.badgeLine.getContext('2d').putImageData(INK.toImage(acc, px, px), 0, 0);
    Object.assign(this.badgeLine.style, { width: `${size}px`, height: `${size}px` });
  }

  // ------------------------------------------------------------ targets for the pointer
  toolAt(kind) { const r = this.slots[TOOL_KINDS.indexOf(kind)].rect; return this.upright ? [r[0] + 62, (r[1] + r[3]) / 2] : [(r[0] + r[2]) / 2, r[1] + 46]; }
  swatchAt(i) { const r = this.swatches[i].rect; return [(r[0] + r[2]) / 2, (r[1] + r[3]) / 2]; }
  cellAt(i) { const r = this.pop.cells[i]; return [(r[0] + r[2]) / 2, (r[1] + r[3]) / 2]; }
  modeAt(i) { const r = this.pop.modes[i]; return [(r[0] + r[2]) / 2, (r[1] + r[3]) / 2]; }
  gridAt(c, r) { return [this.pop.grid[0] + c * 20 + 10, this.pop.grid[1] + r * 20 + 10]; }
  knobAt() { return this.pop.knob.slice(); }
  trackAt(opacity) { const g = this.pop; return [g.track[0] + 14 + (230 - 28) * opacity, (g.track[1] + g.track[3]) / 2]; }
  gripAt() { return [this.panel[0] + this.grip[0], this.panel[1] + this.grip[1]]; }
  foldAt() { return [(this.foldRect[0] + this.foldRect[2]) / 2, (this.foldRect[1] + this.foldRect[3]) / 2]; }

  // ------------------------------------------------------------ every frame drawn
  render() {
    const a = clamp(this.alpha.value, 0, 1);
    this.root.style.opacity = a.toFixed(3);
    this.root.style.display = a > 0.002 ? 'block' : 'none';
    const sx = this.sx.value, sy = this.sy.value + this.slide.value, w = this.sw.value, h = this.sh.value, r = Math.max(this.sr.value, 0);
    const lift = this.lift.value;
    Object.assign(this.shapeEl.style, { transform: `translate(${sx}px, ${sy}px) scale(${lift})`, transformOrigin: `${this.grip[0]}px ${this.grip[1]}px` });
    Object.assign(this.outer.style, { width: `${w}px`, height: `${h}px`, borderRadius: `${r}px` });
    Object.assign(this.inner.style, { width: `${Math.max(w - 2, 0)}px`, height: `${Math.max(h - 2, 0)}px`, borderRadius: `${Math.max(r - 1, 0)}px` });
    this.wshadow.style.opacity = clamp(this.wsA.value, 0, 1).toFixed(3);
    this.rshadow.style.opacity = clamp(this.rsA.value, 0, 1).toFixed(3);
    this.contents.style.opacity = clamp(this.contentsA.value, 0, 1).toFixed(3);
    this.badgeEl.style.opacity = clamp(this.badgeA.value, 0, 1).toFixed(3);
    this.badgeVeil.style.opacity = clamp(this.badgeHover.value, 0, 1).toFixed(3);
    this.foldVeil.style.opacity = clamp(this.foldHover.value, 0, 1).toFixed(3);
    const inward = this.turns === 1 || this.turns === 2 ? 1 : -1, across = this.turns % 2 === 1;
    for (const s of this.slots) {
      const v = inward * s.raise.value;
      if (s.art) s.art.style.transform = across ? `translateX(${v}px)` : `translateY(${v}px)`;
    }
    const gl = this.gl.value, gt = this.gt.value;
    Object.assign(this.gripEl.style, { left: `${gl}px`, top: `${gt}px`, width: `${this.gr.value - gl}px`, height: `${this.gb.value - gt}px`, borderRadius: `${this.gRound.value}px`, opacity: this.gripA.value.toFixed(3) });
    const pa = clamp(this.popA.value, 0, 1);
    this.popEl.style.opacity = pa.toFixed(3);
    this.popEl.style.transform = `scale(${this.popS.value})`;
    if (!this.pop && pa < 0.002) this.popEl.style.display = 'none';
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
    this.lassoSvg = svgEl('svg', { class: 'ed-lasso', width: 1280, height: 800 }, this.root);
    this.lassoHalo = svgEl('path', { fill: 'none', stroke: '#000', 'stroke-opacity': 0.4, 'stroke-width': 4, 'stroke-linejoin': 'round' }, this.lassoSvg);
    this.lassoLine = svgEl('path', { fill: 'none', stroke: '#f3f2ef', 'stroke-width': 1.6, 'stroke-dasharray': '6 4', 'stroke-linejoin': 'round' }, this.lassoSvg);
    this.rulerEl = el('div', 'ed-ruler', this.root);
    this.chrome = el('div', 'ed-chrome', this.root);
    this.tools = { tool: 'pen', lastInk: 'pen', inks: JSON.parse(JSON.stringify(INKS)), eraserWidth: 2, chisel: 78, objectEraser: false, custom: 0x8E5CF7, customUsed: false };
    this.toolbar = new Toolbar(this);
    this.ringSvg = svgEl('svg', { class: 'ed-ring', width: 1280, height: 800 }, this.root);
    this.ringHalo = svgEl('path', { fill: 'none', stroke: '#000', 'stroke-opacity': 0.38, 'stroke-width': 4 }, this.ringSvg);
    this.ringLine = svgEl('path', { fill: 'none', stroke: '#fff', 'stroke-width': 1.4 }, this.ringSvg);
    this.dotHalo = svgEl('circle', { r: 2.6, fill: '#000', 'fill-opacity': 0.38 }, this.ringSvg);
    this.dot = svgEl('circle', { r: 1.3, fill: '#fff' }, this.ringSvg);
    this.flashEl = el('div', 'ed-flash', this.root);
    for (const k of ['bodyA', 'outsideA', 'lineA', 'handlesA', 'chromeA', 'land', 'rulerA', 'pivotA']) this[k] = new Spring(0);
    for (const k of ['vs', 'vx', 'vy', 'fl', 'ft', 'fr', 'fb']) this[k] = new Spring(0);
    this.phase = 'closed';
    this.records = []; this.texts = [];
    this.undoStack = []; this.redoStack = [];
    this.drag = null;
    this.rulerChosen = false; this.rulerOn = false; this.rulerStowed = true;
    this.ruler = { cx: 640, cy: 400, px: 640, py: 400, angle: 0, goal: 0, spin: 0, labelAt: 0, wheelAt: -1, sign: 0, rate: 0, until: 0, point: null };
    this.lasso = []; this.selection = []; this.moveDelta = [0, 0];
    this.visible = false;
    this.root.style.display = 'none';
    this.buildChrome();
    this.buildRuler();
  }

  // ------------------------------------------------------------ the view
  area() {
    let top = ED.chrome + ED.gap, left = ED.side, right = 1280 - ED.side, bottom = 800 - top;
    const tb = this.toolbar;
    if (tb.shown && !tb.folded) {
      const p = tb.panel;
      const side = tb.side();
      if (side === 'top') top = Math.max(top, p[3] + ED.gap);
      else if (side === 'left') left = Math.max(left, p[2] + ED.gap);
      else if (side === 'right') right = Math.min(right, p[0] - ED.gap);
      else if (side === 'bottom') bottom = p[1] - ED.gap;
    }
    return [left, top, Math.max(right, left + 1), Math.max(bottom, top + 1)];
  }
  fitView(crop) {
    const a = this.area(), w = crop[2] - crop[0], h = crop[3] - crop[1];
    const s = Math.min((a[2] - a[0]) / w, (a[3] - a[1]) / h, ED.maxFit);
    return { s, x: Math.round((a[0] + a[2]) / 2 - (s * w) / 2) - s * crop[0], y: Math.round((a[1] + a[3]) / 2 - (s * h) / 2) - s * crop[1] };
  }
  frameOf(v, crop) { return [v.s * crop[0] + v.x, v.s * crop[1] + v.y, v.s * crop[2] + v.x, v.s * crop[3] + v.y]; }
  applyView(v, frame, spec, delay = 0) {
    this.view = v; this.frame = frame;
    const set = (s, value) => (spec ? s.to(value, spec, delay) : s.snap(value));
    set(this.vs, v.s); set(this.vx, v.x); set(this.vy, v.y);
    set(this.fl, frame[0]); set(this.ft, frame[1]); set(this.fr, frame[2]); set(this.fb, frame[3]);
  }
  refit(spec) { const v = this.fitView(this.crop); this.applyView(v, this.frameOf(v, this.crop), spec); }
  toScreen(x, y) { return [this.vs.value * x + this.vx.value, this.vs.value * y + this.vy.value]; }
  toPlane(sx, sy) { const s = this.vs.value; return [(sx - this.vx.value) / s, (sy - this.vy.value) / s]; }
  zoom(factor, anchor) {
    const fit = this.fitView(this.crop).s;
    const s = clamp(this.view.s * factor, fit, Math.max(ED.maxZoom, fit));
    if (Math.abs(s - this.view.s) < 1e-5) return;
    let v = { s, x: anchor[0] - ((anchor[0] - this.view.x) * s) / this.view.s, y: anchor[1] - ((anchor[1] - this.view.y) * s) / this.view.s };
    if (s <= fit * 1.0001) v = this.fitView(this.crop);
    this.applyView(v, this.frameOf(v, this.crop), EDK.zoom);
  }

  // ------------------------------------------------------------ opening, choosing, and landing
  // Opened by the capture keys: the screen as it was, under the flash, shrinks into the panel to have a part chosen.
  // `photo` is where the article's photograph is on it, and `paper` the page around it that can be marked up too.
  openChoose(photo, paper) {
    this.phase = 'choosing';
    this.src = [0, 0, 1280, 800];
    this.crop = this.src.slice();
    this.original = this.crop.slice();
    this.visible = true;
    this.root.style.display = 'block';
    this.srcEl = el('div', 'ed-src', this.pic);
    Object.assign(this.srcEl.style, { left: '0px', top: '0px', width: '1280px', height: '800px' });
    this.copy = this.S.snapshot();
    this.srcEl.appendChild(this.copy);
    const figure = this.copy.querySelector('.viewport > .page .hl-hero');
    this.inkHost = el('div', 'ed-inkhost', null);
    figure.insertBefore(this.inkHost, figure.querySelector('.credit'));
    this.ink = new InkLayer(this.inkHost, photo);
    this.paper = new PaperInk(this.copy, paper);
    this.scrimEl = el('div', 'ed-scrim', this.srcEl);
    this.ringEl = el('div', 'ed-landring', this.srcEl);
    this.flashAt = clock.now;
    this.S.flashAt = clock.now;
    this.S.capsule.hide();
    const whole = { s: 1, x: 0, y: 0 };
    this.applyView(whole, this.frameOf(whole, this.src), null);
    const fit = this.fitView(this.src);
    this.applyView(fit, this.frameOf(fit, this.src), EDK.open);
    this.bodyA.to(1, EDK.fade);
    this.chromeA.to(1, EDK.fade, 0.12);
    this.showGroups(false, 0.12);
    this.capsule.bind(this.regions(), 0);
    this.chooseHover = null;
    this.inputFrom = clock.now + 0.12;
  }
  // The window under the pointer, the smallest if they nest.
  windowAt(p) {
    let best = null;
    for (const r of WINDOWS) {
      if (r.kind !== 'app') continue;
      const f = this.frameOf(this.view, r.rect);
      if (p.x < f[0] || p.x >= f[2] || p.y < f[1] || p.y >= f[3]) continue;
      if (!best || (r.rect[2] - r.rect[0]) * (r.rect[3] - r.rect[1]) < (best.rect[2] - best.rect[0]) * (best.rect[3] - best.rect[1])) best = r;
    }
    return best;
  }
  previewChoice(p) {
    const over = this.windowAt(p);
    if (over === this.chooseHover) return;
    this.chooseHover = over;
    this.applyView(this.view, this.frameOf(this.view, over ? over.rect : this.src), EDK.zoom);
    this.outsideA.to(over ? 1 : 0, EDK.quick);
    this.lineA.to(over ? 1 : 0, EDK.quick);
  }
  enterEditing(crop) {
    this.phase = 'editing';
    this.crop = crop;
    this.original = crop.slice();
    this.chooseHover = null;
    this.toolbar.show(0.08);
    this.refit(EDK.view);
    this.outsideA.to(1, EDK.fade); this.lineA.to(1, EDK.fade); this.handlesA.to(1, EDK.fade, 0.08);
    this.capsule.bind(this.regions(), 0);
    this.showGroups(true, 0.04);
    this.inputFrom = clock.now + 0.12;
  }
  regions() { return [{ kind: 'custom', rect: this.crop.slice() }, ...WINDOWS]; }
  // The screen as edited, for the thumbnail it lands as.
  bake() {
    const copy = cloneDeep(this.copy);
    copy.querySelector('.ed-float')?.remove();
    return copy;
  }
  done() {
    const crop = this.crop;
    const [w, h] = thumbSize([0, 0, crop[2] - crop[0], crop[3] - crop[1]]);
    const rect = rectForSize([w, h]);
    const s = w / (crop[2] - crop[0]);
    const v = { s, x: rect.l - s * crop[0], y: rect.t - s * crop[1] };
    this.landing = true;
    this.clearSelection();
    this.applyView(v, this.frameOf(v, crop), EDK.land);
    this.land.to(1, EDK.land);
    this.chromeA.to(0, EDK.fade);
    this.toolbar.hide();
    this.rulerA.to(0, EDK.fade);
  }

  // ------------------------------------------------------------ the document
  snapshot() { return { records: this.records.slice(), texts: this.texts.slice(), crop: this.crop.slice() }; }
  commit(before) { this.undoStack.push(before); this.redoStack = []; }
  applyDocument(target) {
    const cropChanged = target.crop.join() !== this.crop.join();
    this.clearSelection();
    this.records = target.records.slice();
    this.ink.records = this.records;
    this.ink.rebuild();
    this.texts = target.texts.slice();
    this.paper.records = this.texts;
    this.paper.rebuild();
    if (cropChanged) { this.crop = target.crop.slice(); this.capsule.bind(this.regions(), 0); this.refit(EDK.view); }
  }
  busy() { return this.ink.live || this.paper.live; }
  undo() { if (!this.undoStack.length || this.busy()) return; this.redoStack.push(this.snapshot()); this.applyDocument(this.undoStack.pop()); }
  redo() { if (!this.redoStack.length || this.busy()) return; this.undoStack.push(this.snapshot()); this.applyDocument(this.redoStack.pop()); }
  changed() { return this.records.length > 0 || this.texts.length > 0 || this.crop.join() !== this.original.join(); }
  inkTool() { return INK.isInk(this.tools.tool) ? this.tools.tool : this.tools.lastInk; }

  // ------------------------------------------------------------ the pointer, as the panel takes it
  handleAt(p) {
    const f = this.frame;
    const corners = [[f[0], f[1], 3], [f[2], f[1], 6], [f[0], f[3], 9], [f[2], f[3], 12]];
    for (const [x, y, e] of corners) if (Math.hypot(p.x - x, p.y - y) <= 26) return e;
    const bar = 15 + 8, cx = (f[0] + f[2]) / 2, cy = (f[1] + f[3]) / 2, edge = 16;
    const alongX = p.x > f[0] && p.x < f[2], alongY = p.y > f[1] && p.y < f[3];
    const inX = Math.abs(p.y - cy) < bar ? edge : 0, inY = Math.abs(p.x - cx) < bar ? edge : 0;
    if (alongY && p.x >= f[0] - edge && p.x <= f[0] + inX) return 1;
    if (alongY && p.x <= f[2] + edge && p.x >= f[2] - inX) return 4;
    if (alongX && p.y >= f[1] - edge && p.y <= f[1] + inY) return 2;
    if (alongX && p.y <= f[3] + edge && p.y >= f[3] - inY) return 8;
    return 0;
  }
  press(p, time) {
    const tb = this.toolbar;
    this.pressAt = { x: p.x, y: p.y };
    const button = this.buttonUnder(p);
    if (button) { this.drag = { kind: 'chrome', button }; this.buttons[button].press.to(0.92, EDK.press); return; }
    if (p.y < ED.margin + ED.button && p.x > 520 && p.x < 760) { this.drag = { kind: 'swallow' }; return; }
    if (tb.contains(p)) { this.drag = { kind: 'toolbar' }; this.toolbarEvent(tb.press(p)); return; }
    if (tb.pop) { tb.closePopover(); this.drag = { kind: 'swallow' }; return; }
    if (clock.now < this.inputFrom) { this.drag = { kind: 'swallow' }; return; }
    if (this.phase === 'choosing') {
      const f = this.frameOf(this.view, this.src);
      this.drag = { kind: 'choose', from: [Math.round(clamp(p.x, f[0], f[2])), Math.round(clamp(p.y, f[1], f[3]))], moved: false };
      return;
    }
    const edges = this.handleAt(p);
    if (edges) { this.beginCrop(edges, p); return; }
    if (this.onRuler(p)) { this.drag = { kind: 'ruler', last: { x: p.x, y: p.y } }; return; }
    const tool = this.tools.tool;
    const [x, y] = this.toPlane(p.x, p.y);
    if (tool === 'lasso') {
      if (this.selection.length && this.inSelection(x, y)) this.beginMove(x, y); else this.beginLasso(x, y);
      return;
    }
    this.clearSelection();
    if (tool === 'eraser' && this.tools.objectEraser) {
      this.drag = { kind: 'objectErase', before: this.snapshot(), last: [x, y] };
      this.eraseAlong([x, y], [x, y]);
      return;
    }
    if (INK.isInk(tool) || tool === 'eraser') this.beginStroke(tool, p, time);
  }
  move(p, time) {
    const d = this.drag;
    if (!d) return;
    if (d.kind === 'toolbar') this.toolbarEvent(this.toolbar.drag(p));
    else if (d.kind === 'choose') {
      if (!d.moved && Math.abs(p.x - this.pressAt.x) <= 4 && Math.abs(p.y - this.pressAt.y) <= 4) return;
      d.moved = true;
      const f = this.frameOf(this.view, this.src), x = clamp(p.x, f[0], f[2]), y = clamp(p.y, f[1], f[3]);
      this.applyView(this.view, [Math.min(d.from[0], x), Math.min(d.from[1], y), Math.max(d.from[0], x), Math.max(d.from[1], y)], null);
      this.outsideA.to(1, EDK.quick); this.lineA.to(1, EDK.quick);
      this.chooseHover = 'drag';
    } else if (d.kind === 'crop') this.dragCrop(p);
    else if (d.kind === 'draw') this.addPoint(p, time, false);
    else if (d.kind === 'objectErase') { const at = this.toPlane(p.x, p.y); this.eraseAlong(d.last, at); d.last = at; }
    else if (d.kind === 'lasso') {
      const at = this.toPlane(p.x, p.y), last = this.lasso[this.lasso.length - 1];
      if (Math.hypot(at[0] - last[0], at[1] - last[1]) * this.view.s >= 2) this.lasso.push(at);
    } else if (d.kind === 'move') {
      const at = this.toPlane(p.x, p.y);
      this.moveDelta = [Math.round((at[0] - d.from[0]) * MARK) / MARK, Math.round((at[1] - d.from[1]) * MARK) / MARK];
      this.ink.float(this.moveDelta[0], this.moveDelta[1]);
    } else if (d.kind === 'ruler') {
      const R = this.ruler;
      R.cx += p.x - d.last.x; R.cy += p.y - d.last.y; R.px += p.x - d.last.x; R.py += p.y - d.last.y;
      d.last = { x: p.x, y: p.y };
      this.placeRuler();
    }
  }
  release(p, time) {
    const d = this.drag;
    this.drag = null;
    if (!d) return;
    if (d.kind === 'chrome') { this.buttons[d.button].press.to(1, EDK.press); if (this.buttonUnder(p) === d.button) this.act(d.button); }
    else if (d.kind === 'toolbar') this.toolbarEvent(this.toolbar.release());
    else if (d.kind === 'choose') {
      const f = this.frame;
      if (d.moved && f[2] - f[0] >= 8 && f[3] - f[1] >= 8) {
        const [l, t] = this.toPlane(f[0], f[1]), [r, b] = this.toPlane(f[2], f[3]);
        this.enterEditing([Math.max(Math.round(l), 0), Math.max(Math.round(t), 0), Math.min(Math.round(r), 1280), Math.min(Math.round(b), 800)]);
      } else this.enterEditing((this.windowAt(p) || WINDOWS[0]).rect.slice());
    } else if (d.kind === 'crop') this.endCrop(d);
    else if (d.kind === 'draw') this.endStroke(p, time);
    else if (d.kind === 'objectErase') { if (this.records.length !== d.before.records.length) this.commit(d.before); }
    else if (d.kind === 'lasso') this.endLasso();
    else if (d.kind === 'move') this.endMove();
  }
  hover(p) {
    if (this.phase === 'choosing' && !this.drag && clock.now >= this.inputFrom) this.previewChoice(p);
    this.toolbar.hover(p);
    for (const [name, b] of Object.entries(this.buttons)) {
      const over = this.chromeA.value > 0.9 && b.group.shown && p.x >= b.x && p.x < b.x + b.w && p.y >= ED.margin && p.y < ED.margin + ED.button && b.enabled;
      if (b.hover.target !== (over ? 1 : 0)) b.hover.to(over ? 1 : 0, EDK.quick);
    }
  }
  wheel(p, notches, shift = false) {
    if (this.toolbar.contains(p)) return;
    if (this.onRuler(p)) { this.wheelRuler(p, notches, shift); return; }
    if (shift) {
      if (this.tools.tool === 'highlighter') this.tools.chisel = (((this.tools.chisel - notches * 5) % 180) + 180) % 180;
      return;
    }
    this.zoom(Math.pow(ED.zoomStep, notches), [p.x, p.y]);
  }
  key(name) {
    if (name === 'undo') this.undo();
    else if (name === 'redo') this.redo();
    else if (name === 'fit') this.refit(EDK.zoom);
  }
  toolbarEvent(ev) {
    if (ev === 'tool' && this.tools.tool !== 'lasso') this.clearSelection();
    else if (ev === 'color' && this.selection.length) this.recolor(this.tools.inks[this.inkTool()].color);
    else if (ev === 'ruler') this.showRuler(this.rulerChosen);
    else if (ev === 'placed' || ev === 'folded' || ev === 'unfolded') this.refit(EDK.toolbar);
  }
  act(name) {
    if (name === 'undo') this.undo();
    else if (name === 'redo') this.redo();
    else if (name === 'done') this.done();
  }

  // ------------------------------------------------------------ cropping
  beginCrop(edges, p) {
    const f = this.frame;
    this.drag = { kind: 'crop', edges, before: this.snapshot(), start: this.crop.slice(), view: { ...this.view },
      grab: [((edges & 1) ? f[0] : (edges & 4) ? f[2] : p.x) - p.x, ((edges & 2) ? f[1] : (edges & 8) ? f[3] : p.y) - p.y] };
    this.clearSelection();
    this.applyView(this.view, this.frame, null);
  }
  dragCrop(p) {
    const d = this.drag, v = d.view, s = v.s, b = this.src, least = Math.max(28 / s, 4);
    const hx = clamp(p.x + d.grab[0], 12, 1268), hy = clamp(p.y + d.grab[1], 12, 788);
    const c = d.start.slice();
    if (d.edges & 1) c[0] = clamp((hx - v.x) / s, b[0], Math.max(c[2] - least, b[0]));
    if (d.edges & 4) c[2] = clamp((hx - v.x) / s, Math.min(c[0] + least, b[2]), b[2]);
    if (d.edges & 2) c[1] = clamp((hy - v.y) / s, b[1], Math.max(c[3] - least, b[1]));
    if (d.edges & 8) c[3] = clamp((hy - v.y) / s, Math.min(c[1] + least, b[3]), b[3]);
    d.crop = c;
    this.applyView(v, this.frameOf(v, c), null);
  }
  endCrop(d) {
    if (d.crop) {
      const crop = d.crop.map(Math.round);
      if (crop.join() !== this.crop.join()) {
        this.crop = crop;
        this.commit(d.before);
        this.capsule.bind(this.regions(), 0);
      }
    }
    this.applyView(this.view, this.frameOf(this.view, this.crop), null);
    later(0.10, () => this.refit(EDK.view));
  }

  // ------------------------------------------------------------ strokes
  beginStroke(tool, p, time) {
    const t = this.tools, ink = t.inks[tool];
    const s = {
      tool, color: ink ? ink.color : 0, opacity: ink ? ink.opacity : 1, width: (ink ? ink.widths[ink.width] : ERASER_WIDTHS[t.eraserWidth]) * MARK,
      scale: MARK, zoom: this.view.s, tone: 1, chisel: t.chisel, mouse: true, seed: (Math.imul(this.records.length + 1, 2654435761) ^ (tool.length * 40503)) >>> 0,
      family: 0, points: [], stamps: [], bounds: null,
    };
    this.rulerEdge = 0;
    if (this.rulerOn && ink) {
      const R = this.ruler, a = (R.angle * Math.PI) / 180, c = Math.cos(a), sn = Math.sin(a);
      const v = -(p.x - R.cx) * sn + (p.y - R.cy) * c;
      if (v < -40 + 6 && v > -40 - 26) this.rulerEdge = -1;
      if (v > 40 - 6 && v < 40 + 26) this.rulerEdge = 1;
      this.rulerOffset = (s.width / MARK) * this.view.s * 0.5 + 1.5;
    }
    this.smoothed = this.snapToRuler(p.x, p.y);
    const [px, py] = this.toPlane(this.smoothed[0], this.smoothed[1]);
    const R = this.ink.rect;
    this.layer = ink && this.paper.contains(px, py) && !(px >= R[0] && px < R[2] && py >= R[1] && py < R[3]) ? this.paper : this.ink;
    const [x, y] = this.layer.toCanvas(px, py);
    if (ink && this.layer === this.ink) s.tone = INK.tone(this.ink.photo, this.ink.W, this.ink.H, x, y, Math.max(s.width * 2, 16 * MARK));
    s.points.push({ x, y, pressure: 0.5, time });
    this.layer.begin(s);
    this.drag = { kind: 'draw' };
  }
  snapToRuler(x, y) {
    if (!this.rulerEdge) return [x, y];
    const R = this.ruler, a = (R.angle * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
    const u = (x - R.cx) * c + (y - R.cy) * s, v = this.rulerEdge * (40 + this.rulerOffset);
    return [R.cx + u * c - v * s, R.cy + u * s + v * c];
  }
  addPoint(p, time, last) {
    const L = this.layer.live;
    if (!L) return;
    const screen = this.snapToRuler(p.x, p.y);
    if (last) this.smoothed = screen;
    else { this.smoothed[0] += (screen[0] - this.smoothed[0]) * 0.55; this.smoothed[1] += (screen[1] - this.smoothed[1]) * 0.55; }
    const [px, py] = this.toPlane(this.smoothed[0], this.smoothed[1]);
    const [x, y] = this.layer.toCanvas(px, py);
    const pts = L.s.points, prev = pts[pts.length - 1];
    time = Math.max(time, prev.time);
    if (Math.hypot(x - prev.x, y - prev.y) < 0.3) {
      if (!last) return;
      if (time > prev.time + 1e-3) pts.push({ ...prev, time });
      L.dirty = true;
      return;
    }
    pts.push({ x, y, pressure: 0.5, time });
    L.dirty = true;
  }
  endStroke(p, time) {
    this.addPoint(p, time, true);
    const before = this.snapshot();
    const rec = this.layer.finish();
    this.rulerEdge = 0;
    if (!rec) return;
    if (this.layer === this.paper) { this.texts.push(rec); this.paper.records = this.texts; this.commit(before); return; }
    this.records.push(rec);
    if (rec.s.tool === 'eraser') this.cutByEraser();
    this.ink.records = this.records;
    this.commit(before);
  }
  // A stroke the eraser cut right through becomes a piece of its own on each side, for the object eraser.
  cutByEraser() {
    const last = this.records.length - 1;
    const result = [];
    for (let i = 0; i < last; i++) {
      const r = this.records[i];
      if (INK.isInk(r.s.tool)) {
        const erasers = this.records.slice(i + 1).map((q) => q.s).filter((q) => q.tool === 'eraser');
        const pieces = INK.cutApart(r.s, erasers);
        if (pieces.length) {
          const family = r.s.family || ((i + 1) * 7919 + last) | 1;
          for (const piece of pieces) { piece.family = family; result.push(this.ink.record(piece)); }
          continue;
        }
      }
      result.push(r);
    }
    result.push(this.records[last]);
    this.records = result;
  }
  eraseAlong(from, to) {
    const reach = (ERASER_WIDTHS[this.tools.eraserWidth] * MARK) / 2;
    const [ax, ay] = this.ink.toCanvas(from[0], from[1]), [bx, by] = this.ink.toCanvas(to[0], to[1]);
    const steps = Math.max(1, Math.ceil(Math.hypot(bx - ax, by - ay) / Math.max(reach * 0.5, 1)));
    let changed = false;
    for (let i = 0; i <= steps; i++) {
      const x = ax + ((bx - ax) * i) / steps, y = ay + ((by - ay) * i) / steps;
      for (let k = this.records.length; k-- > 0;) {
        const r = this.records[k];
        if (r.s.tool === 'eraser' || !INK.touches(r.s, x, y, reach)) continue;
        this.records.splice(k, 1);
        changed = true;
      }
    }
    if (changed) { this.ink.records = this.records; this.ink.rebuild(); }
  }

  // ------------------------------------------------------------ the lasso
  beginLasso(x, y) { this.clearSelection(); this.lasso = [[x, y]]; this.drag = { kind: 'lasso' }; }
  endLasso() {
    if (this.lasso.length < 3) { this.clearSelection(); return; }
    const poly = this.lasso.map(([x, y]) => this.ink.toCanvas(x, y));
    this.selection = this.records.filter((r) => INK.isInk(r.s.tool) && r.s.points.length &&
      r.s.points.filter((q) => pointIn(poly, q.x, q.y)).length >= 0.5 * r.s.points.length);
    if (!this.selection.length) this.clearSelection();
  }
  clearSelection() { this.selection = []; this.lasso = []; this.moveDelta = [0, 0]; }
  inSelection(x, y) { return this.lasso.length >= 3 && pointIn(this.lasso, x - this.moveDelta[0], y - this.moveDelta[1]); }
  beginMove(x, y) {
    this.drag = { kind: 'move', from: [x, y] };
    this.moveDelta = [0, 0];
    this.ink.lift(this.selection);
  }
  endMove() {
    const [dx, dy] = this.moveDelta;
    this.ink.drop();
    if (!dx && !dy) { this.ink.rebuild(); return; }
    const before = this.snapshot();
    const cx = Math.round(dx * MARK), cy = Math.round(dy * MARK);
    const moved = new Map();
    for (const r of this.selection) {
      const s = { ...r.s, points: r.s.points.map((q) => ({ ...q, x: q.x + cx, y: q.y + cy })), stamps: r.s.stamps.map((q) => ({ ...q, x: q.x + cx, y: q.y + cy })),
        bounds: [r.s.bounds[0] + cx, r.s.bounds[1] + cy, r.s.bounds[2] + cx, r.s.bounds[3] + cy] };
      moved.set(r, this.ink.record(s));
    }
    this.records = this.records.map((r) => moved.get(r) || r);
    this.selection = this.selection.map((r) => moved.get(r));
    this.lasso = this.lasso.map(([x, y]) => [x + dx, y + dy]);
    this.moveDelta = [0, 0];
    this.ink.records = this.records;
    this.ink.rebuild();
    this.commit(before);
  }
  recolor(color) {
    const before = this.snapshot();
    const changed = new Map();
    for (const r of this.selection) changed.set(r, { ...r, s: { ...r.s, color } });
    this.records = this.records.map((r) => changed.get(r) || r);
    this.selection = this.selection.map((r) => changed.get(r));
    this.ink.records = this.records;
    this.ink.rebuild();
    this.commit(before);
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
    // Each group of buttons comes in on its own; the first, Close, is all there is while a part is chosen.
    this.groups = [];
    const group = (x, w, cls) => { const g = { el: button(x, w, cls), shown: false, alpha: new Spring(0), rise: new Spring(0) }; this.groups.push(g); return g; };
    const close = group(16, 40);
    this.buttons.close = { group: close, x: 16, w: 40, icon: iconIn(close.el, 'close', PAL.ink, 0) };
    const history = group(66, 120);
    this.buttons.reset = { group: history, x: 66, w: 40, icon: iconIn(history.el, 'reset', PAL.ink, 0) };
    this.buttons.undo = { group: history, x: 106, w: 40, icon: iconIn(history.el, 'undo', PAL.ink, 40) };
    this.buttons.redo = { group: history, x: 146, w: 40, icon: iconIn(history.el, 'redo', PAL.ink, 80) };
    const turns = group(1134, 80);
    this.buttons.rotateRight = { group: turns, x: 1134, w: 40, icon: iconIn(turns.el, 'rotateRight', PAL.ink, 0) };
    this.buttons.rotateLeft = { group: turns, x: 1174, w: 40, icon: iconIn(turns.el, 'rotateLeft', PAL.ink, 40) };
    const done = group(1224, 40, 'done');
    this.buttons.done = { group: done, x: 1224, w: 40, icon: iconIn(done.el, 'done', 0xFFFFFF, 0) };
    for (const b of Object.values(this.buttons)) {
      b.el = b.group.el;
      b.veil = el('i', 'ed-veil', b.el);
      Object.assign(b.veil.style, { left: `${b.x - parseFloat(b.el.style.left)}px`, width: `${b.w}px` });
      b.hover = new Spring(0); b.press = new Spring(1); b.shown = new Spring(1); b.enabled = true;
    }
    this.capsuleHost = el('div', 'ed-capsule', this.chrome);
    this.capsule = new Capsule({ fx: this.capsuleHost });
    this.capsule.moveTo(0, 0);
  }
  showGroups(everything, delay) {
    this.groups.forEach((g, i) => {
      if (g.shown || (i && !everything)) return;
      g.shown = true;
      if (g.alpha.value < 0.02) g.rise.snap(-10);
      g.alpha.to(1, EDK.fade, delay + (i ? 0.03 * i : 0));
      g.rise.to(0, EDK.toolbar, delay + (i ? 0.03 * i : 0));
    });
  }
  buttonUnder(p) {
    if (this.chromeA.value < 0.9) return null;
    for (const [name, b] of Object.entries(this.buttons)) if (b.enabled && b.group.shown && p.x >= b.x && p.x < b.x + b.w && p.y >= ED.margin && p.y < ED.margin + ED.button) return name;
    return null;
  }
  buttonAt(name) { const b = this.buttons[name]; return [b.x + b.w / 2, ED.margin + ED.button / 2]; }

  // ------------------------------------------------------------ the ruler
  buildRuler() {
    const L = 3200, T = 80;
    const c = document.createElement('canvas');
    c.width = L * DPR; c.height = T * DPR;
    const ctx = c.getContext('2d');
    ctx.scale(DPR, DPR);
    ctx.fillStyle = 'rgba(42,43,48,.84)';
    ctx.beginPath(); ctx.roundRect(0, 0, L, T, 3); ctx.fill();
    ctx.fillStyle = 'rgba(243,242,239,.85)';
    for (let i = -L / 8; i <= L / 8; i++) {
      const x = L / 2 + i * 4, k = Math.abs(i) % 10, reach = k === 0 ? 16 : k === 5 ? 11 : 6;
      ctx.fillRect(x - 0.5, 0, 1, reach);
      ctx.fillRect(x - 0.5, T - reach, 1, reach);
    }
    c.className = 'ed-ruler-band';
    this.rulerEl.appendChild(c);
    this.rulerBand = c;
    this.pivotEl = el('i', 'ed-pivot', this.rulerEl);
    this.angleEl = el('span', 'ed-angle', this.rulerEl);
  }
  showRuler(on) {
    this.rulerOn = on;
    if (on && this.rulerStowed) {
      this.rulerStowed = false;
      const a = this.area(), R = this.ruler;
      R.cx = R.px = (a[0] + a[2]) / 2; R.cy = R.py = (a[1] + a[3]) / 2;
      R.angle = R.goal = R.spin = 0; R.labelAt = 0;
    }
    this.pivotA.snap(0); this.ruler.until = 0;
    this.placeRuler();
    this.rulerA.to(on ? 1 : 0, EDK.fade);
  }
  // The band is laid a whole number of long marks from the middle of the screen, so its marks never jump.
  placeRuler() {
    const R = this.ruler, a = (R.angle * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
    const ahead = Math.round(((640 - R.cx) * c + (400 - R.cy) * s) / 40) * 40;
    R.cx += ahead * c; R.cy += ahead * s; R.labelAt -= ahead;
  }
  onRuler(p) {
    if (!this.rulerOn) return false;
    const R = this.ruler, a = (R.angle * Math.PI) / 180;
    return Math.abs(-(p.x - R.cx) * Math.sin(a) + (p.y - R.cy) * Math.cos(a)) <= 40;
  }
  rulerFoot(p) {
    const R = this.ruler, a = (R.angle * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
    const u = (p.x - R.cx) * c + (p.y - R.cy) * s;
    return [R.cx + u * c, R.cy + u * s];
  }
  pivotRuler(pivot) {
    const R = this.ruler, a = (R.angle * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
    R.px = pivot[0]; R.py = pivot[1];
    const u = (pivot[0] - R.cx) * c + (pivot[1] - R.cy) * s;
    R.labelAt = u + ((Math.abs(c) > 0.05 ? c : s) >= 0 ? 1 : -1) * 48;
    this.pivotA.to(1, EDK.quick);
    R.until = clock.now + 0.8;
  }
  turnRulerTo(deg) {
    const R = this.ruler, turn = ((deg - R.angle) * Math.PI) / 180, c = Math.cos(turn), s = Math.sin(turn);
    const dx = R.cx - R.px, dy = R.cy - R.py;
    R.cx = R.px + dx * c - dy * s; R.cy = R.py + dx * s + dy * c;
    R.angle = deg;
  }
  // One degree a notch at an easy pace, up to twelve spun fast, stopping at every 45; a tenth with Shift.
  wheelRuler(p, notches, fine) {
    const R = this.ruler, sign = notches > 0 ? 1 : -1, gap = clock.now - R.wheelAt;
    const spinning = gap < 0.25 && sign === R.sign;
    if (spinning) { const rate = Math.abs(notches) / Math.max(gap, 0.004); R.rate = R.rate === 0 ? rate : R.rate * 0.5 + rate * 0.5; } else R.rate = 0;
    R.wheelAt = clock.now; R.sign = sign;
    const held = spinning && R.point && Math.abs(p.x - R.point.x) <= 2 && Math.abs(p.y - R.point.y) <= 2;
    R.point = { x: p.x, y: p.y };
    this.pivotRuler(held ? [R.px, R.py] : this.rulerFoot(p));
    let step = 0.1;
    if (!fine) { const t = clamp((R.rate - 6) / 24, 0, 1); step = 1 + 11 * t * t; }
    if (!spinning || fine !== R.fine) R.spin = R.goal;
    R.fine = fine;
    R.spin -= notches * step;
    const grain = fine ? 0.1 : 1, from = R.goal;
    let goal = Math.round(R.spin / grain) * grain;
    if (!fine) {
      const k = from / 45, on = Math.round(k), stopped = Math.abs(k - on) < 1e-4;
      const stop = (goal > from ? (stopped ? on + 1 : Math.ceil(k)) : (stopped ? on - 1 : Math.floor(k))) * 45;
      if ((goal > from && goal > stop) || (goal < from && goal < stop)) { goal = stop; R.spin = stop; }
    }
    R.goal = goal;
  }
  stepRuler(dt) {
    const R = this.ruler;
    if (R.angle !== R.goal) {
      let angle = R.angle + (R.goal - R.angle) * (1 - Math.exp(-dt / 0.06));
      if (Math.abs(R.goal - angle) < 0.01) angle = R.goal;
      this.turnRulerTo(angle);
      this.placeRuler();
    }
    if (R.until > 0 && clock.now >= R.until) { R.until = 0; this.pivotA.to(0, EDK.fade); }
  }

  // ------------------------------------------------------------ every step of the clock
  step(dt) {
    if (!this.visible) return;
    this.hover(this.S.pointer);
    this.toolbar.step();
    this.stepRuler(dt);
    for (const b of Object.values(this.buttons)) {
      const enabled = b === this.buttons.undo ? this.undoStack.length > 0 : b === this.buttons.redo ? this.redoStack.length > 0 : b === this.buttons.reset ? this.changed() : true;
      if (enabled !== b.enabled) { b.enabled = enabled; b.shown.to(enabled ? 1 : 0.30, EDK.fade); }
    }
  }

  // ------------------------------------------------------------ every frame drawn
  render() {
    if (!this.visible) return;
    const S = this.S;
    const land = clamp(this.land.value, 0, 1), keep = 1 - land;
    const ft = clock.now - this.flashAt;
    this.flashEl.style.opacity = ft < 0.06 ? 0.26 * smooth(ft / 0.06) : Math.max(springStep(0.26, 0, 0, K.flashFall, ft - 0.06)[0], 0);
    this.bodyEl.style.opacity = (clamp(this.bodyA.value, 0, 1) * keep).toFixed(3);
    const s = this.vs.value;
    this.pic.style.transform = `translate(${this.vx.value}px, ${this.vy.value}px) scale(${s})`;
    const f = [this.fl.value, this.ft.value, this.fr.value, this.fb.value];
    const [cl, ct] = this.toPlane(f[0], f[1]), [cr, cb] = this.toPlane(f[2], f[3]);
    const [l, t] = this.src;
    const radius = this.landing ? (12 / s) * land : 0;
    if (this.landing) {
      this.srcEl.style.clipPath = `inset(${ct - t}px ${this.src[2] - cr}px ${this.src[3] - cb}px ${cl - l}px round ${radius}px)`;
      Object.assign(this.ringEl.style, { left: `${cl - l}px`, top: `${ct - t}px`, width: `${cr - cl}px`, height: `${cb - ct}px`,
        borderRadius: `${radius}px`, boxShadow: `inset 0 0 0 ${2 / s}px rgba(255,255,255,${land})` });
    }
    Object.assign(this.scrimEl.style, { left: `${cl - l}px`, top: `${ct - t}px`, width: `${cr - cl}px`, height: `${cb - ct}px`,
      boxShadow: `0 0 0 6000px rgba(0,0,0,${(0.66 * clamp(this.outsideA.value, 0, 1) * keep).toFixed(3)})` });
    // The frame and its handles, in screen pixels on the picture as it stands.
    this.frameEl.style.opacity = (clamp(this.lineA.value, 0, 1) * keep).toFixed(3);
    for (const e of [...this.corners, ...this.edges]) e.style.opacity = (clamp(this.handlesA.value, 0, 1) * keep).toFixed(3);
    Object.assign(this.landShadow.style, { left: `${f[0]}px`, top: `${f[1]}px`, width: `${f[2] - f[0]}px`, height: `${f[3] - f[1]}px`, borderRadius: `${radius * s}px`,
      boxShadow: `0 5px 18px rgba(0,0,0,${0.26 * land}), 0 1px 3px rgba(0,0,0,${0.14 * land})` });
    Object.assign(this.frameEl.style, { left: `${f[0]}px`, top: `${f[1]}px`, width: `${f[2] - f[0]}px`, height: `${f[3] - f[1]}px` });
    const cs = [[f[0], f[1]], [f[2], f[1]], [f[2], f[3]], [f[0], f[3]]];
    this.corners.forEach((c, i) => { c.style.transform = `translate(${cs[i][0]}px, ${cs[i][1]}px)`; });
    const es = [[(f[0] + f[2]) / 2, f[1]], [f[2], (f[1] + f[3]) / 2], [(f[0] + f[2]) / 2, f[3]], [f[0], (f[1] + f[3]) / 2]];
    this.edges.forEach((e, i) => { e.style.transform = `translate(${es[i][0]}px, ${es[i][1]}px)`; });
    // Controls.
    this.chrome.style.opacity = clamp(this.chromeA.value, 0, 1);
    for (const g of this.groups) Object.assign(g.el.style, { opacity: clamp(g.alpha.value, 0, 1).toFixed(3), transform: `translateY(${g.rise.value.toFixed(2)}px)` });
    this.capsule.render();
    this.capsule.root.style.transform = `translate(${640 - this.capsule.width.value / 2}px, 19px)`;
    this.capsule.root.style.opacity = 1;
    for (const [name, b] of Object.entries(this.buttons)) {
      b.veil.style.opacity = (clamp(b.hover.value, 0, 1) * (name === 'done' ? 0.12 : 0.08)).toFixed(3);
      b.icon.style.opacity = clamp(b.shown.value, 0, 1).toFixed(3);
      b.icon.style.transform = `scale(${b.press.value})`;
    }
    this.toolbar.render();
    this.renderRuler();
    this.ink.update();
    this.paper.update();
    this.renderLasso();
    this.renderRing();
  }
  renderRuler() {
    const ra = clamp(this.rulerA.value, 0, 1), R = this.ruler;
    this.rulerEl.style.opacity = ra.toFixed(3);
    this.rulerEl.style.display = ra > 0.004 ? 'block' : 'none';
    if (ra <= 0.004) return;
    const a = (R.angle * Math.PI) / 180, c = Math.cos(a), s = Math.sin(a);
    this.rulerBand.style.transform = `translate(${R.cx}px, ${R.cy}px) rotate(${R.angle}deg) translate(-1600px, -40px)`;
    this.pivotEl.style.transform = `translate(${R.px}px, ${R.py}px)`;
    this.pivotEl.style.opacity = clamp(this.pivotA.value, 0, 1).toFixed(3);
    let shown = Math.abs(R.angle) % 180;
    if (shown > 90) shown = 180 - shown;
    this.angleEl.textContent = `${(Math.round(shown * 10) / 10).toFixed(1)}°`;
    let lo = -1e9, hi = 1e9, crosses = true;
    const within = (origin, dir, low, high) => {
      if (Math.abs(dir) < 1e-6) { if (origin < low || origin > high) crosses = false; return; }
      const p = (low - origin) / dir, q = (high - origin) / dir;
      lo = Math.max(lo, Math.min(p, q)); hi = Math.min(hi, Math.max(p, q));
    };
    within(R.cx, c, 40, 1240); within(R.cy, s, 40, 760);
    const at = crosses && lo <= hi ? clamp(R.labelAt, lo, hi) : R.labelAt;
    this.angleEl.style.transform = `translate(${R.cx + at * c}px, ${R.cy + at * s}px) translate(-50%, -50%)`;
  }
  renderLasso() {
    const pts = this.lasso;
    if (!pts.length) { this.lassoLine.setAttribute('d', ''); this.lassoHalo.setAttribute('d', ''); return; }
    const [dx, dy] = this.moveDelta;
    let d = pts.map(([x, y], i) => { const [sx, sy] = this.toScreen(x + dx, y + dy); return `${i ? 'L' : 'M'}${sx.toFixed(2)} ${sy.toFixed(2)}`; }).join('');
    if (this.selection.length) d += 'Z';
    this.lassoLine.setAttribute('d', d);
    this.lassoHalo.setAttribute('d', d);
  }
  // The pointer over the picture: the edge of the mark the tool will lay, at the view's scale, as a white ring in a soft
  // dark halo; other pointers elsewhere.
  renderRing() {
    const S = this.S, p = S.pointer, t = this.tools, tb = this.toolbar, d = this.drag;
    const overControls = (this.chromeA.value > 0.5 && p.y < ED.margin + ED.button + 4) || tb.contains(p);
    const overPic = p.x >= this.fl.value && p.x < this.fr.value && p.y >= this.ft.value && p.y < this.fb.value;
    let cursor = 'arrow', ring = false;
    if (this.landing) cursor = 'arrow';
    else if (this.phase === 'choosing') cursor = overControls ? 'arrow' : 'cross';
    else if (d && d.kind === 'crop') cursor = (d.edges & 5) && (d.edges & 10) ? (d.edges === 3 || d.edges === 12 ? 'nwse' : 'nesw') : (d.edges & 5) ? 'ew' : 'ns';
    else if ((d && (d.kind === 'ruler' || d.kind === 'move')) || (d && d.kind === 'toolbar' && tb.gripping)) cursor = 'move';
    else if (!d && tb.onGrip(p)) cursor = 'move';
    else if (!overControls && !(d && d.kind === 'toolbar')) {
      const edges = d ? 0 : this.handleAt(p);
      if (edges) cursor = (edges & 5) && (edges & 10) ? (edges === 3 || edges === 12 ? 'nwse' : 'nesw') : (edges & 5) ? 'ew' : 'ns';
      else if (this.onRuler(p) && !(d && d.kind === 'draw')) cursor = 'move';
      else if (t.tool === 'lasso') { const [x, y] = this.toPlane(p.x, p.y); cursor = this.selection.length && this.inSelection(x, y) ? 'move' : 'cross'; }
      else if ((INK.isInk(t.tool) || t.tool === 'eraser') && (overPic || (d && d.kind === 'draw'))) ring = true;
    }
    this.ringSvg.style.display = ring ? 'block' : 'none';
    S.cursorKind = ring ? 'none' : cursor;
    if (!ring) return;
    const ink = t.inks[t.tool];
    const width = ink ? ink.widths[ink.width] : ERASER_WIDTHS[t.eraserWidth];
    const tip = INK.tipOf(t.tool, width);
    if (t.tool === 'pen') tip.aspect = 1;
    if (t.tool === 'highlighter') tip.angle = (t.chisel * Math.PI) / 180;
    const live = this.ink.live;
    const grow = t.tool === 'eraser' && live && live.trail.thin >= 0 ? live.trail.thin : 1;
    const r = Math.max(tip.radius * this.vs.value * grow, 3);
    let path;
    if (tip.chisel) {
      const minor = Math.max(r * tip.aspect, 0.5), corner = Math.min(minor, 1.2) * 0.8;
      const c = Math.cos(tip.angle), sn = Math.sin(tip.angle);
      const pts = [[-r, -minor], [r, -minor], [r, minor], [-r, minor]].map(([u, v]) => [p.x + u * c - v * sn, p.y + u * sn + v * c]);
      path = pts.map(([x, y], i) => `${i ? 'L' : 'M'}${x.toFixed(2)} ${y.toFixed(2)}`).join('') + 'Z';
      this.ringLine.setAttribute('stroke-linejoin', corner > 0.3 ? 'round' : 'miter');
    } else path = `M${p.x - r} ${p.y}a${r} ${r} 0 1 0 ${2 * r} 0a${r} ${r} 0 1 0 ${-2 * r} 0Z`;
    this.ringLine.setAttribute('d', path);
    this.ringHalo.setAttribute('d', path);
    const dot = r >= 6;
    for (const e of [this.dot, this.dotHalo]) { e.setAttribute('cx', p.x); e.setAttribute('cy', p.y); e.style.display = dot ? 'block' : 'none'; }
  }
}
