// The marks the markup tools lay, ported from src/editor/brush.cpp with the tuning of include/sstk/config/markup.h:
// stamps laid along a smooth path through a stroke's points, drawn into a coverage mask, then laid into the picture.
// Lengths are pixels of the canvas a stroke is drawn on, and `scale` of them make one device independent pixel.
const INK = (() => {
  const PI = Math.PI;
  const TOOLS = ['pen', 'monoline', 'highlighter', 'pencil', 'crayon', 'brush', 'eraser'];
  // Spacing, pressure floor, flow, grain, grain bite, taper.
  const TUNE = {
    pen: [0.08, 0.30, 1.00, 0.0, 0.00, 1.6], monoline: [0.10, 1.00, 1.00, 0.0, 0.00, 0.0], highlighter: [0.07, 1.00, 1.00, 0.0, 0.00, 0.0],
    pencil: [0.16, 0.55, 0.70, 1.7, 0.70, 0.0], crayon: [0.18, 0.70, 0.90, 3.2, 0.85, 0.0], brush: [0.08, 0.18, 0.95, 1.8, 0.18, 1.2],
    eraser: [0.10, 0.40, 1.00, 0.0, 0.00, 0.0],
  };
  const LAYER = { pencil: 0.14, crayon: 0.10, brush: 0.05 };
  const C = {
    eraserGrowth: 2.0, eraserSlow: 250, eraserFast: 1600, eraserGrowTime: 0.15, eraserShrinkTime: 0.45, eraserHold: 0.5,
    pencilStreak: 0.32, pencilContrast: 2.2, pencilJitter: 0.10, crayonStreak: 0.40, crayonContrast: 2.4, crayonJitter: 0.14, crayonFlecks: 0.08,
    brushRim: 0.32, brushBleed: 0.70, brushBleedInk: 0.38, brushLoad: 48, brushLeast: 0.55, brushThirst: 0.45, drySpeed: 650, drySpan: 1800,
    restSpeed: 60, soakDelay: 0.30, soakTime: 0.7, soakReach: 1.2, soakBleed: 1.1, soakSwell: 0.25, soakHalo: 0.30, soakDeep: 0.40, soakTick: 0.05,
    mousePressure: 0.62, mouseThinning: 0.00045, mouseThinnest: 0.55, penThinning: 0.00026, penThinnest: 0.74, thinningEase: 28, mouseStep: 0.02,
    flickRestShort: 0.035, flickRestLong: 0.090, flickSlow: 350, flickFast: 1100, flickStir: 1.5, flickReach: 16, taperTip: 0.35,
    darkTone: 0.30, lightTone: 0.55, glow: 0.60,
  };
  const PIECE = 0.75;
  const LEAST = 0.0005;
  const clampf = (v, a, b) => (v < a ? a : v > b ? b : v);
  const smoothstep = (a, b, x) => { const t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); };
  const isInk = (tool) => TOOLS.indexOf(tool) >= 0 && TOOLS.indexOf(tool) < 6;

  function lattice(x, y, seed) {
    let h = (Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(seed, 0x85EBCA77)) >>> 0;
    h = Math.imul(h ^ (h >>> 13), 1274126177) >>> 0;
    h = (h ^ (h >>> 16)) >>> 0;
    return (h & 0xFFFFFF) / 16777216;
  }
  function noise(x, y, seed) {
    const fx = Math.floor(x), fy = Math.floor(y);
    const tx = x - fx, ty = y - fy;
    const sx = tx * tx * (3 - 2 * tx), sy = ty * ty * (3 - 2 * ty);
    const a = lattice(fx, fy, seed), b = lattice(fx + 1, fy, seed), c = lattice(fx, fy + 1, seed), d = lattice(fx + 1, fy + 1, seed);
    const top = a + (b - a) * sx;
    return top + (c + (d - c) * sx - top) * sy;
  }
  const grain = (x, y, size, seed) => 0.62 * noise(x / size, y / size, seed) + 0.38 * noise(x / (size * 2.7), y / (size * 2.7), (seed + 17) >>> 0);

  function catmull(a, b, c, d, t) {
    const t2 = t * t, t3 = t2 * t;
    const f = (p0, p1, p2, p3) => 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (3 * p1 - p0 - 3 * p2 + p3) * t3);
    return { x: f(a.x, b.x, c.x, d.x), y: f(a.y, b.y, c.y, d.y) };
  }

  const hand = (s) => Math.max(s.scale, 0.1) / Math.max(s.zoom, 0.01);
  const newTrail = () => ({ segment: 0, carry: 0, travelled: 0, started: false, speed: 0, head: -1, soak: 0, thin: -1, peak: 1, reshaped: false });
  const eraserFloor = (trail) => 1 + (trail.peak - 1) * C.eraserHold;
  const reachOf = (st) => st.radius * (1.35 + 1.4 * st.wet) + 2;
  const union = (a, b) => (a ? [Math.min(a[0], b[0]), Math.min(a[1], b[1]), Math.max(a[2], b[2]), Math.max(a[3], b[3])] : b.slice());

  // How much an end of a mouse's stroke was flicked, from 0 to 1, or below 0 while its points do not tell yet.
  function flick(s, tail, finished) {
    const pts = s.points, n = pts.length;
    if (!n) return finished ? 0 : -1;
    const at = (i) => pts[tail ? n - 1 - i : i];
    const hd = hand(s);
    const rest = at(0);
    let i = 1;
    while (i < n && Math.hypot(at(i).x - rest.x, at(i).y - rest.y) < C.flickStir * hd) i++;
    if (i === n) return finished ? 0 : -1;
    const calm = 1 - smoothstep(C.flickRestShort, C.flickRestLong, Math.abs(at(i).time - rest.time));
    if (calm <= 0) return 0;
    const reach = C.flickReach * hd;
    let path = 0, j = i;
    for (; j + 1 < n && path < reach; j++) path += Math.hypot(at(j + 1).x - at(j).x, at(j + 1).y - at(j).y);
    if (path < reach && !finished) return -1;
    const span = Math.abs(at(j).time - at(i).time);
    const speed = span > 1e-4 ? path / span / hd : (path > 0 ? C.flickFast : 0);
    return calm * smoothstep(C.flickSlow, C.flickFast, speed);
  }
  const narrowing = (s, amount, along) => 1 - amount * (1 - C.taperTip) * (1 - smoothstep(0, TUNE[s.tool][5] * s.width, along));
  const thinsWithSpeed = (s) => s.mouse && (s.tool === 'pen' || s.tool === 'brush' || s.tool === 'eraser');
  function thinFor(s, speed) {
    if (s.tool === 'pen') return clampf(1 - (speed / hand(s)) * C.penThinning, C.penThinnest, 1);
    if (s.tool === 'eraser') return 1 + (C.eraserGrowth - 1) * smoothstep(C.eraserSlow, C.eraserFast, speed / hand(s));
    return clampf(1 - speed * C.mouseThinning, C.mouseThinnest, 1);
  }
  function share(s, trail, pressure) {
    const tn = TUNE[s.tool];
    const p = s.mouse ? C.mousePressure : clampf(pressure, 0, 1);
    let sh = s.mouse && s.tool === 'eraser' ? 1 : tn[1] + (1 - tn[1]) * Math.pow(p, 0.8);
    if (thinsWithSpeed(s)) sh *= trail.thin >= 0 ? trail.thin : thinFor(s, trail.speed);
    return sh;
  }
  const spacing = (s, trail, pressure) => Math.max(TUNE[s.tool][0] * 2 * Math.max(s.width * 0.5 * share(s, trail, pressure), 0.4), 0.35);

  function makeStamp(s, trail, x, y, pressure, heading) {
    const tn = TUNE[s.tool];
    const p = s.mouse ? C.mousePressure : clampf(pressure, 0, 1);
    const index = s.stamps.length;
    const st = { x, y, radius: Math.max(s.width * 0.5 * share(s, trail, pressure), 0.4), aspect: 1, angle: 0, alpha: tn[2], cut: 0, heading, along: trail.travelled, wet: 0, dry: 0, soak: 0 };
    const jitter = (amount) => {
      st.x += (lattice(index, 1, s.seed) - 0.5) * 2 * amount * st.radius;
      st.y += (lattice(index, 2, s.seed) - 0.5) * 2 * amount * st.radius;
      st.radius *= 1 + (lattice(index, 3, s.seed) - 0.5) * 2 * amount;
    };
    if (s.tool === 'pen') { st.aspect = 0.72; st.angle = -38 * PI / 180; }
    else if (s.tool === 'highlighter') { st.aspect = 0.30; st.angle = s.chisel * PI / 180; }
    else if (s.tool === 'pencil') {
      st.alpha = tn[2] * (0.35 + 0.65 * p);
      st.cut = tn[4] * (1.05 - 0.75 * p) + (lattice(index, 4, s.seed) - 0.5) * 0.06;
      jitter(C.pencilJitter);
    } else if (s.tool === 'crayon') {
      st.cut = tn[4] * (0.80 - 0.5 * p) + (lattice(index, 4, s.seed) - 0.5) * 0.08;
      jitter(C.crayonJitter);
    } else if (s.tool === 'brush') {
      // The brush gives up its ink as it goes, and moving fast it skips and goes dry; slow and full, it bleeds, and
      // where it rested the ink soaked in.
      const full = Math.exp(-trail.travelled / (C.brushLoad * s.width));
      const load = C.brushLeast + (1 - C.brushLeast) * full;
      const speed = trail.speed / Math.max(s.scale, 0.1);
      const soak = 1 - Math.exp(-Math.max(trail.soak - C.soakDelay, 0) / C.soakTime);
      st.dry = Math.max(clampf((speed - C.drySpeed) / C.drySpan, 0, 1), (1 - full) * C.brushThirst) * (1 - soak);
      st.alpha = tn[2] * load * (0.7 + 0.3 * p) * (1 - 0.3 * st.dry);
      st.alpha += (1 - st.alpha) * soak;
      st.wet = C.brushBleed * full * (1 - st.dry) * (0.6 + 0.4 * p) + C.soakBleed * soak;
      st.radius *= 1 + C.soakSwell * soak;
      st.soak = soak;
    }
    if (s.mouse && tn[5] > 0) st.radius *= narrowing(s, Math.max(trail.head, 0), trail.travelled);
    return st;
  }

  // Lays the stamps for the spans its points settle so far, or for all of them once finished. Returns the first new one.
  function layStamps(s, trail, finished) {
    const first = s.stamps.length;
    const pts = s.points, n = pts.length;
    if (!n) return first;
    const tn = TUNE[s.tool];
    const emit = (x, y, pressure, heading) => {
      const st = makeStamp(s, trail, x, y, pressure, heading);
      s.stamps.push(st);
      const r = reachOf(st);
      s.bounds = union(s.bounds, [Math.floor(x - r), Math.floor(y - r), Math.ceil(x + r), Math.ceil(y + r)]);
    };
    if (s.mouse && tn[5] > 0 && trail.head < 0) {
      trail.head = flick(s, false, finished);
      if (trail.head > 0 && first > 0) {
        for (const st of s.stamps) st.radius *= narrowing(s, trail.head, st.along);
        trail.reshaped = true;
      }
    }
    const thins = thinsWithSpeed(s);
    const start = (heading) => {
      trail.started = true;
      if (thins) trail.thin = s.tool === 'eraser' ? 1 : thinFor(s, trail.speed);
      emit(pts[0].x, pts[0].y, pts[0].pressure, heading);
    };
    if (!trail.started && !thins) start(n > 1 ? Math.atan2(pts[1].y - pts[0].y, pts[1].x - pts[0].x) : 0);
    const soaks = s.tool === 'brush';
    const restSpeed = C.restSpeed * hand(s);
    const soakReach = Math.max(C.soakReach * s.width, 0.5);
    const grows = s.tool === 'eraser';
    const thinEase = C.thinningEase * hand(s);
    const moveOn = (d) => {
      trail.travelled += d;
      if (trail.soak > 0) trail.soak *= Math.exp(-d / soakReach);
      if (trail.thin >= 0 && !grows) trail.thin += (thinFor(s, trail.speed) - trail.thin) * (1 - Math.exp(-d / thinEase));
    };
    const settled = finished ? n - 1 : (n >= 3 ? n - 2 : 0);
    for (; trail.segment < settled; trail.segment++) {
      const k = trail.segment;
      const a = pts[k === 0 ? 0 : k - 1], b = pts[k], c = pts[k + 1], d = pts[Math.min(k + 2, n - 1)];
      const chord = Math.hypot(c.x - b.x, c.y - b.y);
      const dt = c.time - b.time;
      if (dt > 1e-4) {
        if (chord > 0) {
          const speed = chord / (s.mouse ? Math.min(dt, C.mouseStep) : dt);
          trail.speed = trail.speed === 0 ? speed : trail.speed * 0.6 + speed * 0.4;
        }
        if (grows && trail.thin >= 0) {
          const target = Math.max(thinFor(s, trail.speed), eraserFloor(trail));
          const time = target > trail.thin ? C.eraserGrowTime : C.eraserShrinkTime;
          trail.thin += (target - trail.thin) * (1 - Math.exp(-dt / time));
          trail.peak = Math.max(trail.peak, trail.thin);
        }
        const rest = soaks ? dt - chord / restSpeed : 0;
        if (rest > 0) {
          trail.soak += rest;
          if (rest >= C.soakTick * 0.5 && trail.soak > C.soakDelay) emit(b.x, b.y, b.pressure, s.stamps.length ? s.stamps[s.stamps.length - 1].heading : 0);
        }
      }
      if (!trail.started && chord > 0) start(Math.atan2(c.y - b.y, c.x - b.x));
      const pieces = Math.max(1, Math.ceil(chord / PIECE));
      let fx = b.x, fy = b.y;
      for (let i = 1; i <= pieces; i++) {
        const to = catmull(a, b, c, d, i / pieces);
        const length = Math.hypot(to.x - fx, to.y - fy);
        const heading = length > 0 ? Math.atan2(to.y - fy, to.x - fx) : 0;
        let along = 0;
        for (;;) {
          const t = (i - 1 + (length > 0 ? along / length : 0)) / pieces;
          const pressure = b.pressure + (c.pressure - b.pressure) * t;
          const need = spacing(s, trail, pressure) - trail.carry;
          if (along + need > length) {
            trail.carry += length - along;
            moveOn(length - along);
            break;
          }
          along += need;
          moveOn(need);
          trail.carry = 0;
          const f = length > 0 ? along / length : 0;
          emit(fx + (to.x - fx) * f, fy + (to.y - fy) * f, pressure, heading);
        }
        fx = to.x; fy = to.y;
      }
    }
    if (!trail.started && finished) start(0);
    return first;
  }

  // Every stamp again from the start, as a finished stroke has them: a mouse's stroke narrows at an end it flicked.
  function relayStamps(s) {
    s.stamps = [];
    s.bounds = null;
    layStamps(s, newTrail(), true);
    const tn = TUNE[s.tool];
    if (!s.mouse || tn[5] <= 0 || s.stamps.length < 3) return;
    const amount = flick(s, true, true);
    if (amount <= 0) return;
    const reach = tn[5] * s.width;
    let fromEnd = 0;
    for (let i = s.stamps.length; i-- > 0;) {
      const st = s.stamps[i];
      if (i + 1 < s.stamps.length) fromEnd += Math.hypot(s.stamps[i + 1].x - st.x, s.stamps[i + 1].y - st.y);
      if (fromEnd >= reach) break;
      st.radius *= narrowing(s, amount, fromEnd);
    }
  }

  const ellipse = (u, v, radius, aspect) => {
    const minor = Math.max(radius * aspect, 0.3);
    return (Math.sqrt((u * u) / (radius * radius) + (v * v) / (minor * minor)) - 1) * minor;
  };

  // Coverage of stamps [first, last) into `mask`, which covers `area` [left, top, right, bottom], one float a pixel.
  function drawStamps(s, first, last, area, mask) {
    const tn = TUNE[s.tool];
    const layer = LAYER[s.tool] || 0;
    const unit = Math.max(s.scale, 0.1);
    const g = Math.max(tn[3] * s.scale, 0.5);
    const paper = Math.imul(0x9E3779B9 | 0, TOOLS.indexOf(s.tool) + 1) >>> 0;
    const stride = area[2] - area[0];
    const tool = s.tool;
    const brush = tool === 'brush';
    const sweeps = tool === 'highlighter';
    const offset = s.seed % 997;
    const seed = s.seed, seed11 = (s.seed + 11) >>> 0, seed21 = (s.seed + 21) >>> 0;
    const p1 = (paper + 1) >>> 0, p2 = (paper + 2) >>> 0, p3 = (paper + 3) >>> 0, p4 = (paper + 4) >>> 0, p5 = (paper + 5) >>> 0, p7 = (paper + 7) >>> 0, p8 = (paper + 8) >>> 0;
    last = Math.min(last, s.stamps.length);
    for (let i = first; i < last; i++) {
      const st = s.stamps[i];
      const next = sweeps && i + 1 < s.stamps.length ? s.stamps[i + 1] : st;
      const reach = reachOf(st) - 0.5;
      const x0 = Math.max(Math.floor(Math.min(st.x, next.x) - reach), area[0]);
      const x1 = Math.min(Math.ceil(Math.max(st.x, next.x) + reach), area[2]);
      const y0 = Math.max(Math.floor(Math.min(st.y, next.y) - reach), area[1]);
      const y1 = Math.min(Math.ceil(Math.max(st.y, next.y) + reach), area[3]);
      if (x0 >= x1 || y0 >= y1) continue;
      const cosine = Math.cos(st.angle), sine = Math.sin(st.angle);
      const stepX = next.x - st.x, stepY = next.y - st.y;
      const stepU = stepX * cosine + stepY * sine, stepV = stepY * cosine - stepX * sine;
      const step = Math.hypot(stepX, stepY);
      const sideX = step > 1e-4 ? -stepY / step : 0, sideY = step > 1e-4 ? stepX / step : 0;
      const halfU = st.radius, halfV = Math.max(st.radius * st.aspect, 0.5);
      const sideReach = halfU * Math.abs(cosine * sideX + sine * sideY) + halfV * Math.abs(cosine * sideY - sine * sideX);
      const hc = Math.cos(st.heading), hs = Math.sin(st.heading);
      const r = st.radius;
      const far = brush ? Math.max(1.13, 1 + 1.35 * st.wet) * r : 0;
      for (let y = y0; y < y1; y++) {
        const py = y + 0.5, dy = py - st.y;
        const row = (y - area[1]) * stride - area[0];
        for (let x = x0; x < x1; x++) {
          const px = x + 0.5, dx = px - st.x;
          let cover = 0, deep = 0;
          if (tool === 'pen') {
            cover = clampf(0.5 - ellipse(dx * cosine + dy * sine, dy * cosine - dx * sine, r, st.aspect), 0, 1);
          } else if (tool === 'highlighter') {
            const u = dx * cosine + dy * sine, v = dy * cosine - dx * sine;
            let d = Math.max(u - Math.max(stepU, 0) - halfU, -u - Math.max(-stepU, 0) - halfU, v - Math.max(stepV, 0) - halfV, -v - Math.max(-stepV, 0) - halfV);
            if (step > 1e-4) d = Math.max(d, Math.abs(dx * sideX + dy * sideY) - sideReach);
            cover = clampf(0.5 - d, 0, 1);
          } else if (tool === 'pencil') {
            cover = clampf(0.5 - ellipse(dx * cosine + dy * sine, dy * cosine - dx * sine, r, st.aspect) / Math.max(1, r * 0.3), 0, 1);
            if (cover <= 0) continue;
            const along = st.along + dx * hc + dy * hs, across = dy * hc - dx * hs;
            const tooth = 0.5 * noise(px / g, py / g, paper) + 0.3 * noise(px / (g * 2.3), py / (g * 2.3), p1) + 0.2 * noise(px / (g * 0.55), py / (g * 0.55), p2);
            const streak = noise(along / (4 * unit) + offset, across / (0.55 * unit), seed);
            const level = 0.5 + (tooth * (1 - C.pencilStreak) + streak * C.pencilStreak - 0.5) * C.pencilContrast;
            cover *= smoothstep(st.cut - 0.12, st.cut + 0.12, level);
          } else if (tool === 'crayon') {
            const dist = Math.sqrt(dx * dx + dy * dy);
            if (dist > r * 1.16 + 0.5) continue;
            const rough = r * (0.78 + 0.22 * noise((px * 0.45) / unit, (py * 0.45) / unit, p3) + 0.10 * (noise((px * 1.6) / unit, (py * 1.6) / unit, p4) - 0.5));
            cover = clampf(rough - dist + 0.5, 0, 1);
            if (cover <= 0) continue;
            const along = st.along + dx * hc + dy * hs, across = dy * hc - dx * hs;
            const tooth = 0.55 * noise(px / g, py / g, paper) + 0.3 * noise(px / (g * 2.6), py / (g * 2.6), p1) + 0.15 * noise(px / (g * 0.5), py / (g * 0.5), p2);
            const smear = noise(along / (8 * unit) + offset, across / (0.8 * unit), seed11);
            const level = 0.5 + (tooth * (1 - C.crayonStreak) + smear * C.crayonStreak - 0.5) * C.crayonContrast;
            cover *= smoothstep(st.cut - 0.05, st.cut + 0.05, level);
            if (lattice(Math.floor(px / (1.3 * unit)), Math.floor(py / (1.3 * unit)), p5) < C.crayonFlecks) cover *= 0.15;
          } else if (brush) {
            const dist = Math.sqrt(dx * dx + dy * dy);
            if (dist > far) continue;
            const fiber = 0.5 * noise(px / (1.2 * unit), py / (4.5 * unit), p7) + 0.5 * noise(px / (4.5 * unit), py / (1.2 * unit), p8);
            const t = dist / r;
            const edge = 1 + (fiber - 0.5) * 0.22;
            const body = 1 - smoothstep(0.62 * edge, edge, t);
            const rim = smoothstep(0.55 * edge, 0.9 * edge, t) * (1 - smoothstep(0.92 * edge, 1.02 * edge, t));
            let core = clampf(body * (1 - C.brushRim) + rim * C.brushRim, 0, 1);
            if (st.dry > 0 && core > 0) {
              const along = st.along + dx * hc + dy * hs, across = dy * hc - dx * hs;
              core *= 1 - st.dry * smoothstep(0.40, 0.62, noise(along / (9 * unit) + offset, across / (1.2 * unit), seed21));
            }
            let bleed = 0;
            if (st.wet > 0) {
              const spread = t - (fiber - 0.5) * 0.7 * st.wet;
              bleed = C.brushBleedInk * (1 + C.soakHalo * st.soak) * (1 - smoothstep(0.85, 1 + st.wet, spread));
            }
            cover = Math.max(core, bleed);
            if (cover > 0) cover *= 1 - tn[4] * (1 - grain(px, py, g, paper));
            if (st.soak > 0) deep = st.soak * (1 - smoothstep(0.15 * edge, 0.8 * edge, t));
          } else {
            cover = clampf(r - Math.sqrt(dx * dx + dy * dy) + 0.5, 0, 1);
          }
          cover *= st.alpha;
          if (cover <= 0) continue;
          const at = row + x;
          const m = mask[at];
          mask[at] = brush ? Math.max(m, cover + deep) + layer * cover * Math.max(1 - m, 0) : Math.max(m, cover) + layer * cover * (1 - m);
        }
      }
    }
  }

  // sRGB to light and back, for mixing translucent ink as light mixes.
  const LIGHT = Float32Array.from({ length: 256 }, (_, i) => { const v = i / 255; return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); });
  const BACK = Float32Array.from({ length: 4097 }, (_, i) => { const v = i / 4096; return 255 * (v <= 0.0031308 ? v * 12.92 : 1.055 * Math.pow(v, 1 / 2.4) - 0.055); });
  const toLight = (v) => LIGHT[clampf(Math.floor(v + 0.5), 0, 255)];
  const mixed = (base, ink, share) => { const from = toLight(base); return BACK[Math.floor(clampf(from + (toLight(ink) - from) * share, 0, 1) * 4096 + 0.5)]; };
  const lightOf = (s) => smoothstep(C.darkTone, C.lightTone, s.tone);

  // Lays a stroke's coverage into opaque RGBA pixels `pix`, `width` across, within `region`; `under` is the picture
  // under every stroke, which rubbing out brings back.
  function blend(s, mask, area, pix, width, under, region = area) {
    const erase = s.tool === 'eraser';
    const multiply = s.tool === 'highlighter';
    const deepens = s.tool === 'brush';
    const opacity = clampf(s.opacity, 0, 1);
    const light = lightOf(s);
    const asLight = !multiply && opacity < 1 && light < 1;
    const ink = [(s.color >> 16) & 255, (s.color >> 8) & 255, s.color & 255];
    const stride = area[2] - area[0];
    const x0 = Math.max(area[0], region[0]), x1 = Math.min(area[2], region[2]);
    for (let y = Math.max(area[1], region[1]); y < Math.min(area[3], region[3]); y++) {
      for (let x = x0; x < x1; x++) {
        const a = mask[(y - area[1]) * stride + (x - area[0])];
        if (a <= LEAST) continue;
        const i = (y * width + x) * 4;
        if (erase) {
          const k = Math.min(a, 1);
          for (let c = 0; c < 3; c++) pix[i + c] = pix[i + c] + (under[i + c] - pix[i + c]) * k;
          continue;
        }
        const shade = deepens && a > 1 ? 1 - C.soakDeep * light * Math.min(a - 1, 1) : 1;
        const cover = Math.min(a, 1);
        for (let c = 0; c < 3; c++) {
          const k = ink[c] * shade, b = pix[i + c];
          let over;
          if (multiply) {
            const glow = 255 - ((255 - b) * (255 - k * C.glow)) / 255;
            over = b + (glow + ((b * k) / 255 - glow) * light - b) * opacity;
          } else {
            over = b + (k - b) * opacity;
            if (asLight) over += (mixed(b, k, opacity) - over) * (1 - light);
          }
          pix[i + c] = b + (over - b) * cover;
        }
      }
    }
  }

  // The same over clear premultiplied pixels, floats, as nearly as a stroke that multiplies can be shown on nothing.
  function paint(s, mask, area, acc, width, height) {
    if (s.tool === 'eraser') return;
    const light = lightOf(s);
    const opacity = clampf(s.opacity, 0, 1) * (s.tool === 'highlighter' ? C.glow + (0.85 - C.glow) * light : 1);
    const deepens = s.tool === 'brush' && light > 0;
    const ink = [(s.color >> 16) & 255, (s.color >> 8) & 255, s.color & 255];
    const stride = area[2] - area[0];
    for (let y = Math.max(area[1], 0); y < Math.min(area[3], height); y++) {
      for (let x = Math.max(area[0], 0); x < Math.min(area[2], width); x++) {
        const m = mask[(y - area[1]) * stride + (x - area[0])];
        const a = Math.min(m, 1) * opacity;
        if (a <= LEAST) continue;
        const shade = deepens && m > 1 ? 1 - C.soakDeep * light * Math.min(m - 1, 1) : 1;
        const i = (y * width + x) * 4;
        for (let c = 0; c < 4; c++) acc[i + c] *= 1 - a;
        for (let c = 0; c < 3; c++) acc[i + c] += ink[c] * shade * a;
        acc[i + 3] += 255 * a;
      }
    }
  }

  // Premultiplied floats to an image a canvas takes.
  function toImage(acc, width, height) {
    const img = new ImageData(width, height);
    for (let i = 0; i < acc.length; i += 4) {
      const a = acc[i + 3];
      if (a <= 0) continue;
      const k = 255 / a;
      img.data[i] = acc[i] * k; img.data[i + 1] = acc[i + 1] * k; img.data[i + 2] = acc[i + 2] * k; img.data[i + 3] = a;
    }
    return img;
  }

  // The mark a mouse sets down, for the pointer's ring.
  function tipOf(tool, width) {
    const probe = { tool, width, mouse: true, scale: 1, zoom: 1 };
    const tip = { radius: Math.max(width * 0.5 * share(probe, newTrail(), C.mousePressure), 0.4), aspect: 1, angle: 0, chisel: false };
    if (tool === 'pen') { tip.aspect = 0.72; tip.angle = -38 * PI / 180; }
    else if (tool === 'highlighter') { tip.aspect = 0.30; tip.angle = 78 * PI / 180; tip.chisel = true; }
    else if (tool === 'crayon') tip.radius *= 0.92;
    return tip;
  }

  // The pieces eraser strokes cut a stroke into where they rub out its whole width, or none when it stays whole.
  function cutApart(s, erasers) {
    const pieces = [];
    const count = s.stamps.length;
    if (count < 2 || !isInk(s.tool)) return pieces;
    const overlaps = (a, b) => a && b && a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
    const rubs = [];
    for (const e of erasers) if (e.tool === 'eraser' && overlaps(e.bounds, s.bounds)) rubs.push(...e.stamps);
    if (!rubs.length) return pieces;
    const cut = new Uint8Array(count);
    for (let i = 0; i < count; i++) {
      const st = s.stamps[i];
      const nx = -Math.sin(st.heading), ny = Math.cos(st.heading);
      let half = st.radius;
      if (s.tool === 'highlighter') {
        const cs = Math.cos(st.angle), sn = Math.sin(st.angle);
        half = st.radius * Math.abs(cs * nx + sn * ny) + Math.max(st.radius * st.aspect, 0.5) * Math.abs(cs * ny - sn * nx);
      }
      const near = rubs.filter((rub) => Math.abs(rub.x - st.x) <= rub.radius + half && Math.abs(rub.y - st.y) <= rub.radius + half);
      if (!near.length) continue;
      let whole = true;
      for (let k = -3; k <= 3 && whole; k++) {
        const px = st.x + (nx * half * k) / 3, py = st.y + (ny * half * k) / 3;
        whole = near.some((rub) => (rub.x - px) ** 2 + (rub.y - py) ** 2 <= rub.radius * rub.radius);
      }
      cut[i] = whole ? 1 : 0;
    }
    const runs = [];
    for (let at = 0; at < count;) {
      if (cut[at]) { at++; continue; }
      let end = at;
      while (end < count && !cut[end]) end++;
      runs.push([at, end]);
      at = end;
    }
    if (runs.length < 2) return pieces;
    for (let k = 0; k < runs.length; k++) {
      const from = k === 0 ? 0 : Math.floor((runs[k - 1][1] + runs[k][0] + 1) / 2);
      const to = k + 1 === runs.length ? count : Math.floor((runs[k][1] + runs[k + 1][0] + 1) / 2);
      const piece = { ...s, stamps: s.stamps.slice(from, to), points: [], bounds: null };
      for (const st of piece.stamps) {
        piece.points.push({ x: st.x, y: st.y, pressure: 0.5, time: 0 });
        const r = reachOf(st);
        piece.bounds = union(piece.bounds, [Math.floor(st.x - r), Math.floor(st.y - r), Math.ceil(st.x + r), Math.ceil(st.y + r)]);
      }
      pieces.push(piece);
    }
    return pieces;
  }

  function touches(s, x, y, reach) {
    const b = s.bounds;
    if (!b || x < b[0] - reach || x > b[2] + reach || y < b[1] - reach || y > b[3] + reach) return false;
    return s.stamps.some((st) => (st.x - x) ** 2 + (st.y - y) ** 2 <= (st.radius + reach) ** 2);
  }

  // How light a picture of RGBA pixels is around a point, from 0 to 1: the middle of its lightnesses.
  function tone(pix, width, height, x, y, reach) {
    const left = Math.max(Math.floor(x - reach), 0), top = Math.max(Math.floor(y - reach), 0);
    const right = Math.min(Math.ceil(x + reach), width), bottom = Math.min(Math.ceil(y + reach), height);
    if (left >= right || top >= bottom) return 1;
    const step = Math.max(1, Math.floor(reach / 24));
    const counts = new Int32Array(256);
    let total = 0;
    for (let row = top; row < bottom; row += step) {
      for (let col = left; col < right; col += step) {
        const i = (row * width + col) * 4;
        counts[(54 * pix[i] + 183 * pix[i + 1] + 19 * pix[i + 2]) >> 8]++;
        total++;
      }
    }
    let seen = 0;
    for (let level = 0; level < 256; level++) {
      seen += counts[level];
      if (seen * 2 >= total) return level / 255;
    }
    return 1;
  }

  // A stroke's coverage, cut to what its stamps reach within [0, 0, width, height].
  function maskOf(s, width, height) {
    if (!s.bounds) return null;
    const area = [Math.max(s.bounds[0], 0), Math.max(s.bounds[1], 0), Math.min(s.bounds[2], width), Math.min(s.bounds[3], height)];
    if (area[0] >= area[2] || area[1] >= area[3]) return null;
    const mask = new Float32Array((area[2] - area[0]) * (area[3] - area[1]));
    drawStamps(s, 0, s.stamps.length, area, mask);
    return { mask, area };
  }

  return { TOOLS, isInk, newTrail, layStamps, relayStamps, drawStamps, blend, paint, toImage, tipOf, cutApart, touches, tone, maskOf, reachOf, union };
})();
