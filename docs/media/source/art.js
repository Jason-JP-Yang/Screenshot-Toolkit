// The editing panel's drawn parts, after src/editor/art.cpp: icons, the tools as they stand in the toolbar, and the
// swatches. Shapes are signed distances, painted with the same coverage, shading, and order as the program.
const ART = (() => {
  const PI = Math.PI;
  const clampA = (v, a, b) => Math.min(Math.max(v, a), b);
  const ch = (color, c) => (color >> (16 - c * 8)) & 255;
  const hypot = Math.hypot;

  const segment = (px, py, ax, ay, bx, by) => {
    const abx = bx - ax, aby = by - ay;
    const t = clampA(((px - ax) * abx + (py - ay) * aby) / Math.max(abx * abx + aby * aby, 1e-6), 0, 1);
    return hypot(px - (ax + abx * t), py - (ay + aby * t));
  };
  const box = (px, py, cx, cy, hw, hh, r) => {
    r = Math.min(r, hw, hh);
    const qx = Math.abs(px - cx) - hw + r, qy = Math.abs(py - cy) - hh + r;
    return hypot(Math.max(qx, 0), Math.max(qy, 0)) + Math.min(Math.max(qx, qy), 0) - r;
  };
  const taper = (u, v, center, top, bottom, half) => Math.max(Math.abs(u - center) - half(clampA(v, top, bottom)), top - v, v - bottom);
  const arc = (x, y, cx, cy, radius, accept, ex0, ey0, ex1, ey1) => {
    const angle = Math.atan2(y - cy, x - cx) * 180 / PI;
    if (accept(angle)) return Math.abs(hypot(x - cx, y - cy) - radius);
    return Math.min(hypot(x - ex0, y - ey0), hypot(x - ex1, y - ey1));
  };
  const band = (x, y, cx, cy, radius, half, from, to) => {
    const d = hypot(x - cx, y - cy);
    const span = ((to - from) % 360 + 360) % 360;
    const after = ((Math.atan2(y - cy, x - cx) * 180 / PI - from) % 360 + 720) % 360;
    if (after <= span) {
      const toEnd = Math.min(after, span - after, 90);
      return Math.max(Math.abs(d - radius) - half, -d * Math.sin(toEnd * PI / 180));
    }
    const face = (deg) => {
      const c = Math.cos(deg * PI / 180), s = Math.sin(deg * PI / 180);
      return segment(x, y, cx + c * (radius - half), cy + s * (radius - half), cx + c * (radius + half), cy + s * (radius + half));
    };
    return Math.min(face(from), face(to));
  };
  const triangle = (x, y, ax, ay, bx, by, cx, cy) => {
    const d = Math.min(segment(x, y, ax, ay, bx, by), segment(x, y, bx, by, cx, cy), segment(x, y, cx, cy, ax, ay));
    const side = (px, py, qx, qy) => (qx - px) * (y - py) - (qy - py) * (x - px);
    const s0 = side(ax, ay, bx, by), s1 = side(bx, by, cx, cy), s2 = side(cx, cy, ax, ay);
    const inside = (s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0);
    return inside ? -d : d;
  };
  const head = (x, y, tx, ty, dx, dy, length) => {
    const n = Math.max(hypot(dx, dy), 1e-6);
    dx /= n; dy /= n;
    const c = Math.cos(0.72), s = Math.sin(0.72);
    const ax = -(dx * c - dy * s) * length, ay = -(dx * s + dy * c) * length;
    const bx = -(dx * c + dy * s) * length, by = -(-dx * s + dy * c) * length;
    return Math.min(segment(x, y, tx, ty, tx + ax, ty + ay), segment(x, y, tx, ty, tx + bx, ty + by));
  };

  class Painter {
    constructor(w, h, scale) { this.w = w; this.h = h; this.scale = scale; this.p = new Float32Array(w * h * 4); }
    fill(color, alpha, shape, shade) {
      const { w, h, scale, p } = this;
      for (let y = 0; y < h; y++) {
        const v = (y + 0.5) / scale;
        for (let x = 0; x < w; x++) {
          const u = (x + 0.5) / scale;
          const cover = clampA(0.5 - shape(u, v) * scale, 0, 1) * alpha;
          if (cover <= 0) continue;
          const s = shade ? shade(u, v) : 0;
          const i = (y * w + x) * 4;
          for (let c = 0; c < 3; c++) {
            let value = ch(color, c);
            value = s < 0 ? value * (1 + s) : value + (255 - value) * s;
            p[i + c] = p[i + c] * (1 - cover) + value * cover;
          }
          p[i + 3] = p[i + 3] * (1 - cover) + 255 * cover;
        }
      }
    }
    canvas() {
      const c = document.createElement('canvas');
      c.width = this.w; c.height = this.h;
      const ctx = c.getContext('2d');
      const img = ctx.createImageData(this.w, this.h);
      for (let i = 0; i < this.p.length; i += 4) {
        const a = this.p[i + 3];
        const k = a > 0 ? 255 / a : 0;
        img.data[i] = this.p[i] * k; img.data[i + 1] = this.p[i + 1] * k; img.data[i + 2] = this.p[i + 2] * k; img.data[i + 3] = a;
      }
      ctx.putImageData(img, 0, 0);
      return c;
    }
  }

  function iconDistance(icon, x, y) {
    switch (icon) {
      case 'close': return Math.min(segment(x, y, 5.6, 5.6, 14.4, 14.4), segment(x, y, 14.4, 5.6, 5.6, 14.4)) - 0.95;
      case 'done': return Math.min(segment(x, y, 4.6, 10.5, 8.4, 14.3), segment(x, y, 8.4, 14.3, 15.6, 6.0)) - 1.05;
      case 'fold': return Math.min(segment(x, y, 5.6, 8.0, 10.0, 12.4), segment(x, y, 10.0, 12.4, 14.4, 8.0)) - 0.95;
      case 'undo': case 'redo': {
        if (icon === 'redo') x = 20 - x;
        const cx = 11.6, cy = 11.4, r = 3.6;
        const a = x >= cx ? Math.abs(hypot(x - cx, y - cy) - r) : 1e9;
        return Math.min(a, segment(x, y, 4.4, 7.8, cx, 7.8), segment(x, y, cx, 15.0, 8.4, 15.0), head(x, y, 4.4, 7.8, -1, 0, 4.2)) - 0.95;
      }
      case 'reset': {
        const k = 640 / 20 / 0.9;
        const u = 320 + (x - 10) * k, v = 320 + (y - 10) * k;
        const tail = 147.6 * PI / 180, buried = -145 * PI / 180;
        const ring = arc(u, v, 320, 320, 224, (a) => a >= -145 && a <= 147.6, 320 + 224 * Math.cos(tail), 320 + 224 * Math.sin(tail),
          320 + 224 * Math.cos(buried), 320 + 224 * Math.sin(buried)) - 32;
        const hd = triangle(u, v, 88, 88, 88, 232, 232, 232) - 24;
        return Math.min(ring, hd) / k;
      }
      case 'rotateLeft': case 'rotateRight': {
        if (icon === 'rotateRight') x = 20 - x;
        const k = 50.8 / 14.6;
        const u = 34.4 + (x - 10) * k, v = 32.45 + (y - 10) * k;
        const half = 0.9 * k;
        const square = Math.abs(box(u, v, 41.45, 38.95, 18.35 - half, 18.35 - half, 6.0 - half)) - half;
        const a = band(u, v, 25.5, 22.9, 15.3 - half, half, 160, -78);
        const hd = triangle(u, v, 11.27, 30.45, 17.60, 26.14, 10.05, 22.55) - 0.9;
        return Math.min(square, a, hd) / k;
      }
    }
    return 1e9;
  }

  function icon(name, size, color) {
    const pt = new Painter(size, size, 1);
    const unit = size / 20;
    pt.fill(color, 1, (u, v) => iconDistance(name, u / unit, v / unit) * unit);
    return pt.canvas();
  }

  function cylinder(u, center, half) {
    const q = (u - center) / Math.max(half, 0.5);
    const bump = (at, width) => Math.exp(-((q - at) / width) * ((q - at) / width));
    return -0.28 * q * q + 0.14 * bump(-0.42, 0.26) + 0.30 * bump(-0.52, 0.07) + 0.06 * bump(0.80, 0.08);
  }
  function artHash(x, y) {
    let h = (Math.imul(x, 374761393) + Math.imul(y, 668265263)) >>> 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177) >>> 0;
    return ((h ^ (h >>> 16)) & 0xffffff) / 16777216;
  }
  function artNoise(x, y) {
    const fx = Math.floor(x), fy = Math.floor(y);
    const tx = (x - fx) * (x - fx) * (3 - 2 * (x - fx)), ty = (y - fy) * (y - fy) * (3 - 2 * (y - fy));
    const top = artHash(fx, fy) + (artHash(fx + 1, fy) - artHash(fx, fy)) * tx;
    const bottom = artHash(fx, fy + 1) + (artHash(fx + 1, fy + 1) - artHash(fx, fy + 1)) * tx;
    return top + (bottom - top) * ty;
  }
  const brightness = (c) => (0.299 * ch(c, 0) + 0.587 * ch(c, 1) + 0.114 * ch(c, 2)) / 255;

  const STEEL = 0xA9ADB4, WOOD = 0xE9C793, RUBBER = 0xF4A3B4;

  // A tool standing upright, tip at the top, `width` pixels wide and drawn 26 units across.
  function tool(kind, width, height, scale, look) {
    const unit = width / 26;
    const pt = new Painter(width, height, unit);
    const c = 13;
    const bottom = height / unit + 20;
    const half = 9.6;
    const outlined = brightness(look.barrel) > 0.6;
    const steel = STEEL, dark = 0x26272B, gold = 0xC9A24C;
    let labelY = 52, labelRight = c + half - 1.6;
    const cyl = (h) => (u) => cylinder(u, c, h);
    const flat = () => 0;
    const linear = (y0, y1, h0, h1) => (y) => h0 + (clampA(y, y0, y1) - y0) / (y1 - y0) * (h1 - h0);
    const body = (color, shape, shade) => {
      if (outlined) pt.fill(look.edge, 0.55, (u, v) => shape(u, v) - 0.7);
      pt.fill(color, 1, shape, shade);
    };
    const barrel = (top) => body(look.barrel, (u, v) => box(u, v, c, (top + bottom) / 2, half, (bottom - top) / 2, 2.2), cyl(half));
    const bandF = (top, be, color, h = 9.6) => pt.fill(color, 1, (u, v) => box(u, v, c, (top + be) / 2, h, (be - top) / 2, 0), cyl(h));
    const ring = (at, th, color, alpha, h = 9.6) => pt.fill(color, alpha, (u, v) => box(u, v, c, at, h, th / 2, 0), cyl(h));
    const clip = (top, length) => {
      const x = c + 6.2;
      labelRight = x - 1.05 - 0.9;
      const shape = (u, v) => Math.min(box(u, v, x, top + length / 2, 1.05, length / 2, 1.0), hypot(u - x, v - (top + length)) - 1.6);
      pt.fill(0x000000, 0.18, (u, v) => shape(u - 0.5, v - 0.6) - 0.3);
      pt.fill(steel, 1, shape, (u) => 0.25 - 0.5 * Math.abs(u - x));
    };

    switch (kind) {
      case 'pen': {
        barrel(44); clip(49, 24); bandF(44, 47.6, look.ink); ring(44, 0.8, gold, 1); ring(47.8, 0.6, gold, 0.9);
        const nibHalf = (y) => {
          const widen = 4.5 + (24.5 - y) * (2 / 9), narrow = 6.5 * (y - 3) / 12.5, k = 1.2;
          const h = Math.max(k - Math.abs(widen - narrow), 0) / k;
          return Math.max(Math.min(widen, narrow) - h * h * k * 0.25, 0);
        };
        const nib = (u, v) => Math.min(taper(u, v, c, 3, 26, nibHalf), hypot(u - c, v - 3.5) - 0.4);
        const facet = (u, v) => (u < c ? 0.16 : -0.10) - 0.08 * Math.abs(u - c) / Math.max(nibHalf(v), 0.8) + 0.04 * (v - 14) / 11;
        body(steel, nib, facet);
        const inlay = (u, v) => Math.max(taper(u, v, c, 3, 26, (y) => nibHalf(y) - 1.35), 10.4 + 0.42 * Math.abs(u - c) - v);
        pt.fill(0xD9B866, 1, inlay, (u, v) => facet(u, v) * 0.9);
        pt.fill(0xFFFFFF, 0.45, (u, v) => Math.max(Math.abs(nib(u, v) + 0.42) - 0.16, u - c, 6 - v));
        pt.fill(0x000000, 0.22, (u, v) => Math.max(Math.abs(nib(u, v) + 0.42) - 0.16, c - u, 6 - v));
        pt.fill(0x1E2023, 1, (u, v) => Math.max(segment(u, v, c, 3.2, c, 13.6) - 0.17, nib(u, v)));
        pt.fill(0xFFFFFF, 0.32, (u, v) => Math.abs(hypot(u - c, v - 14.4) - 1.32) - 0.2);
        pt.fill(0x1E2023, 1, (u, v) => hypot(u - c, v - 14.4) - 1.05);
        pt.fill(look.ink, 1, (u, v) => Math.max(nib(u, v), v - 5.2), (u, v) => 0.12 - 0.03 * v);
        const sectionHalf = (y) => 4.9 + 4.7 * Math.pow(clampA((y - 24) / 20.3, 0, 1), 1.35);
        const section = (u, v) => taper(u, v, c, 24, 44.3, sectionHalf);
        body(dark, section, (u, v) => cylinder(u, c, sectionHalf(v)) * 1.2);
        pt.fill(0xFFFFFF, 0.24, (u, v) => Math.max(section(u, v) + 0.4, Math.abs(u - c + sectionHalf(v) * 0.5) - 0.4, 26.6 - v, v - 42.6));
        bandF(23.6, 25.0, gold, 5.1); ring(25.9, 0.45, gold, 0.9, 5.15);
        labelY = 55.5;
        break;
      }
      case 'monoline': {
        barrel(38); clip(44, 24); bandF(38, 41.6, look.ink); ring(42, 0.6, dark, 0.35);
        const cone = linear(14, 38, 2.4, 9.6);
        body(look.barrel, (u, v) => taper(u, v, c, 14, 38.5, cone), (u, v) => cylinder(u, c, cone(v)));
        for (const at of [28.5, 31, 33.5]) pt.fill(dark, 0.16, (u, v) => Math.max(taper(u, v, c, 14, 38.5, cone), Math.abs(v - at) - 0.3));
        bandF(9.6, 14.6, steel, 2.1);
        pt.fill(look.ink, 1, (u, v) => Math.min(box(u, v, c, 7.6, 1.55, 2.4, 0), hypot(u - c, v - 5.4) - 1.55), cyl(1.55));
        pt.fill(0xFFFFFF, 0.5, (u, v) => hypot(u - (c - 0.6), v - 5.2) - 0.45);
        labelY = 50;
        break;
      }
      case 'highlighter': {
        barrel(40);
        pt.fill(look.ink, 0.42, (u, v) => box(u, v, c - 0.8, 67, 5.6, 9.5, 2.6), cyl(half));
        bandF(40, 46, look.ink); ring(46.3, 0.7, dark, 0.3);
        const shoulder = linear(29, 40, 7.2, 9.6);
        body(look.barrel, (u, v) => taper(u, v, c, 29, 40.5, shoulder), (u, v) => cylinder(u, c, shoulder(v)));
        for (const at of [32, 34.4, 36.8]) ring(at, 0.55, dark, 0.18, 9.0);
        const chisel = (u, v) => Math.max(box(u, v, c, 19.5, 7, 10, 0), (10 + (u - (c - 7)) * 0.55) - v);
        pt.fill(look.ink, 1, chisel, (u, v) => cylinder(u, c, 7) * 0.7 - 0.10 * artNoise(u * 2.2, v * 2.2));
        pt.fill(0xFFFFFF, 0.26, (u, v) => Math.max(chisel(u, v), v - (12.2 + (u - (c - 7)) * 0.55)));
        labelY = 51.6;
        break;
      }
      case 'pencil': {
        const wood = linear(12, 36, 2.4, 9.6);
        pt.fill(WOOD, 1, (u, v) => taper(u, v, c, 12, 36, wood), (u, v) => {
          const q = (u - c) / Math.max(wood(v), 0.5);
          return cylinder(u, c, wood(v)) * 0.8 - 0.09 * Math.pow(Math.abs(Math.sin(q * 7 + v * 0.18)), 6);
        });
        pt.fill(look.ink, 1, (u, v) => taper(u, v, c, 3.4, 12.6, linear(3.4, 12.6, 0.3, 2.5)), cyl(1.6));
        pt.fill(0xFFFFFF, 0.35, (u, v) => segment(u, v, c - 0.4, 5.0, c - 1.2, 11.4) - 0.25);
        const paint = (u, v) => {
          const edge = 33.4 + 1.6 * (0.5 + 0.5 * Math.cos((u - c) * 0.95));
          return Math.max(box(u, v, c, (edge + bottom) / 2, half, (bottom - 30) / 2, 0), edge - v);
        };
        body(look.barrel, paint, (u) => { const q = (u - c) / half; return q < -0.33 ? -0.03 : (q < 0.33 ? 0.10 : -0.17); });
        pt.fill(dark, 0.14, (u, v) => Math.max(paint(u, v), Math.min(Math.abs(u - (c - 3.2)), Math.abs(u - (c + 3.2))) - 0.25));
        bandF(47, 49, look.ink); ring(51.2, 0.6, gold, 0.9);
        labelY = 41;
        break;
      }
      case 'crayon': {
        const wrapper = (u, v) => {
          const tooth = 31 + 1.3 * Math.abs(((u + 100) % 2.6) - 1.3);
          return Math.max(box(u, v, c, (31 + bottom) / 2, half, (bottom - 31) / 2, 0), tooth - v);
        };
        body(look.barrel, wrapper, cyl(half));
        pt.fill(look.ink, 1, (u, v) => box(u, v, c, 58, half, 13, 0), cyl(half));
        pt.fill(look.barrel, 0.9, (u, v) => Math.min(box(u, v, c, 47.8, half, 0.45, 0), box(u, v, c, 68.2, half, 0.45, 0)));
        pt.fill(look.barrel, 0.85, (u, v) => { let n = 1e9; for (let k = -2; k <= 2; k++) n = Math.min(n, hypot(u - (c + k * 3.4), v - 58) - 0.8); return n; });
        pt.fill(dark, 0.18, (u, v) => Math.max(wrapper(u, v), Math.abs(u - (c + 6.2)) - 0.22));
        const wax = linear(8, 17.6, 3.6, 9.0);
        pt.fill(look.ink, 1, (u, v) => box(u, v, c, 24.5, 9.0, 7.4, 0), (u, v) => cylinder(u, c, 9.0) - 0.06 * artNoise(u * 1.4, v * 1.4));
        pt.fill(look.ink, 1, (u, v) => Math.min(taper(u, v, c, 8, 17.6, wax), box(u, v, c, 8.2, 3.6, 1.2, 1.2)), (u, v) => cylinder(u, c, wax(v)) + 0.05);
        pt.fill(0xFFFFFF, 0.28, (u, v) => box(u, v, c, 7.6, 3.0, 0.6, 0.6));
        labelY = 38.6;
        break;
      }
      case 'brush': {
        barrel(44);
        for (const at of [60, 78]) { ring(at, 1.2, dark, 0.20); ring(at + 0.9, 0.5, 0xFFFFFF, 0.25); }
        const ferrule = linear(29, 44, 8.0, 9.6);
        body(steel, (u, v) => taper(u, v, c, 29, 44.5, ferrule), (u, v) => cylinder(u, c, ferrule(v)) * 1.3);
        for (const at of [37, 39.6]) ring(at, 0.6, dark, 0.35, 9.2);
        const tuft = (y) => 7.8 * Math.pow(Math.max(y - 3, 0) / 27, 0.55);
        pt.fill(look.ink, 1, (u, v) => taper(u, v, c, 3, 30, tuft), (u, v) => {
          const strands = Math.pow(Math.abs(Math.sin((u - c) * 3.1 + v * 0.12)), 10);
          const dry = clampA((v - 18) / 12, 0, 1);
          return cylinder(u, c, Math.max(tuft(v), 0.8)) + 0.14 * strands * dry - 0.08 * (1 - dry);
        });
        pt.fill(0xFFFFFF, 0.30, (u, v) => segment(u, v, c - 1.2, 7.0, c - 3.2, 22.0) - 0.35);
        labelY = 52;
        break;
      }
      case 'eraser': {
        barrel(38); clip(44, 22); bandF(32.6, 38.6, steel);
        for (const at of [34.4, 36.8]) ring(at, 0.55, dark, 0.35);
        const rubber = (u, v) => box(u, v, c, 20, 9.2, 12.6, 4.6);
        body(RUBBER, rubber, (u, v) => cylinder(u, c, 9.2) + (v < 11 ? 0.16 : 0) + (artNoise(u * 3, v * 3) > 0.78 ? -0.10 : 0));
        if (look.cross) {
          // Where the opacity sits on the others, clear of the clip: the eraser taking whole objects.
          const arm = 2.7, x = Math.min(c, labelRight - arm - 0.7), y = labelY;
          pt.fill(look.label ?? 0xF3F2EF, 0.85, (u, v) => Math.min(segment(u, v, x - arm, y - arm, x + arm, y + arm), segment(u, v, x - arm, y + arm, x + arm, y - arm)) - 0.62);
        }
        break;
      }
      case 'lasso': {
        barrel(38);
        const tp = linear(5, 38, 0.8, 9.6);
        const cone = (u, v) => taper(u, v, c, 5, 38.5, tp);
        body(look.barrel, cone, (u, v) => cylinder(u, c, tp(v)));
        pt.fill(look.edge, 0.9, (u, v) => { const stripe = ((u * 0.9 + v * 0.75 + 100) % 5.2) - 2.1; return Math.max(cone(u, v) + 0.6, stripe * 0.6); });
        pt.fill(0xFFFFFF, 0.30, (u, v) => Math.max(cone(u, v), segment(u, v, c - 0.5, 8, c - 4.6, 36) - 0.5));
        pt.fill(look.edge, 1, (u, v) => hypot(u - c, v - 5.6) - 1.1);
        break;
      }
      case 'ruler': {
        const ruler = (u, v) => box(u, v, c, (6 + bottom) / 2, half, (bottom - 6) / 2, 2.0);
        body(look.barrel, ruler, flat);
        pt.fill(0xFFFFFF, 0.35, (u, v) => Math.max(ruler(u, v), Math.abs(u - (c + half - 1)) - 0.4));
        pt.fill(look.edge, 1, (u, v) => {
          let n = 1e9;
          for (let k = 0; k < 26; k++) {
            const y = 10 + k * 3.4, length = k % 5 === 0 ? 7.6 : (k % 5 === 2 ? 5.0 : 3.4);
            n = Math.min(n, segment(u, v, c - half + 1.2, y, c - half + 1.2 + length, y));
          }
          return n - 0.34;
        });
        pt.fill(look.edge, 0.55, (u, v) => { let n = 1e9; for (let k = 0; k < 6; k++) n = Math.min(n, hypot(u - (c + 3.6), v - (10 + k * 17)) - 0.7); return n; });
        break;
      }
    }
    const canvas = pt.canvas();
    if (look.percent >= 0 && look.percent < 100) {
      // Printed turned back from the way the tool will be shown, so that it reads upright.
      const ctx = canvas.getContext('2d');
      ctx.font = `700 ${Math.round(10.5 * scale)}px "Segoe UI Variable Display", "Segoe UI"`;
      const text = String(look.percent);
      const m = ctx.measureText(text);
      const turned = ((4 - (look.labelTurns || 0)) % 4) % 2 === 1;
      const across = turned ? m.actualBoundingBoxAscent + m.actualBoundingBoxDescent : m.width;
      const cx = Math.min(c * unit, labelRight * unit - across / 2), cy = labelY * unit;
      ctx.save();
      ctx.translate(cx, cy);
      ctx.rotate((((4 - (look.labelTurns || 0)) % 4) * Math.PI) / 2);
      ctx.fillStyle = 'rgba(243,242,239,.85)';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(text, 0, 0);
      ctx.restore();
    }
    return canvas;
  }

  // A canvas turned by quarter turns clockwise.
  function turn(canvas, turns) {
    turns = ((turns % 4) + 4) % 4;
    if (!turns) return canvas;
    const c = document.createElement('canvas');
    c.width = turns % 2 ? canvas.height : canvas.width;
    c.height = turns % 2 ? canvas.width : canvas.height;
    const ctx = c.getContext('2d');
    ctx.translate(c.width / 2, c.height / 2);
    ctx.rotate((turns * Math.PI) / 2);
    ctx.drawImage(canvas, -canvas.width / 2, -canvas.height / 2);
    return c;
  }

  function swatch(size, color, chosen, panel) {
    const pt = new Painter(size, size, 1);
    const center = size / 2, r = center - 0.5, ringW = Math.round(2.2 * size / 29);
    const disc = (radius) => (u, v) => hypot(u - center, v - center) - radius;
    const faint = Math.abs(brightness(color) - brightness(panel)) < 0.12;
    const edge = brightness(panel) > 0.5 ? 0x000000 : 0xFFFFFF;
    if (chosen) {
      pt.fill(color, 1, disc(r)); pt.fill(panel, 1, disc(r - ringW));
      if (faint) pt.fill(edge, 0.16, disc(r - ringW * 2));
      pt.fill(color, 1, disc(r - ringW * 2 - (faint ? 1 : 0)));
    } else {
      if (faint) pt.fill(edge, 0.16, disc(r));
      pt.fill(color, 1, disc(r - (faint ? 1 : 0)));
    }
    return pt.canvas();
  }

  const hsl = (hue, s, l) => {
    const q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q, h = hue / 360;
    const f = (t) => { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1 / 6) return p + (q - p) * 6 * t; if (t < 0.5) return q; if (t < 2 / 3) return p + (q - p) * (2 / 3 - t) * 6; return p; };
    return (Math.round(f(h + 1 / 3) * 255) << 16) | (Math.round(f(h) * 255) << 8) | Math.round(f(h - 1 / 3) * 255);
  };

  function hueSwatch(size, centerColor, filled, chosen, panel) {
    const c = document.createElement('canvas');
    c.width = c.height = size;
    const ctx = c.getContext('2d');
    const img = ctx.createImageData(size, size);
    const k = size / 29, center = size / 2, r = center - 0.5;
    const ringW = Math.round((chosen ? 2.2 : 3.5) * k), gap = Math.round((chosen ? 2.2 : 1.5) * k);
    for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) {
      const dx = x + 0.5 - center, dy = y + 0.5 - center, d = hypot(dx, dy);
      const outer = clampA(r - d + 0.5, 0, 1);
      const hueCover = outer * clampA(d - (r - ringW) + 0.5, 0, 1);
      const inner = clampA((r - ringW - gap) - d + 0.5, 0, 1);
      const hue = ((Math.atan2(dy, dx) * 180 / PI + 450) % 360);
      const wheel = hsl(hue, 0.9, 0.55);
      const fill = filled ? centerColor : panel;
      const i = (y * size + x) * 4;
      const a = outer;
      for (let q = 0; q < 3; q++) {
        const v = ch(wheel, q) * hueCover + ch(panel, q) * (outer - hueCover - inner * outer) + ch(fill, q) * inner * outer;
        img.data[i + q] = a > 0 ? v / a : 0;
      }
      img.data[i + 3] = a * 255;
    }
    ctx.putImageData(img, 0, 0);
    return c;
  }

  function gridColor(column, row) {
    if (row === 0) { const level = Math.round((1 - column / 11) * 255); return (level << 16) | (level << 8) | level; }
    return hsl((200 + column * 30) % 360, 0.88, 0.22 + (row - 1) * (0.62 / 8));
  }

  return { icon, tool, turn, swatch, hueSwatch, gridColor, hsl };
})();
