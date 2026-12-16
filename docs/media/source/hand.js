// Writing by hand for the editing demo: letters as the paths a hand takes, laid out along a slanting baseline with the
// small irregularities of handwriting, and timed the way a hand moves, quick on upstrokes and slower down and round
// turns. Glyph units: the x-height is 1, y points up, and the baseline is 0.
const HAND = (() => {
  // "Alta Via 1" in a connected brush script.
  const TITLE = [
    [[0.00, 0.05], [0.22, 0.62], [0.46, 1.25], [0.70, 1.80], [0.86, 2.10], [0.95, 2.18], [1.02, 2.05], [1.10, 1.55], [1.19, 0.95], [1.28, 0.42], [1.36, 0.08], [1.45, -0.02], [1.58, 0.06]],
    [[0.18, 0.80], [0.55, 0.86], [0.95, 0.92], [1.35, 0.98], [1.62, 1.04]],
    [[1.62, 0.10], [1.85, 0.55], [2.08, 1.10], [2.24, 1.62], [2.30, 1.98], [2.26, 2.20], [2.16, 2.24], [2.08, 2.10], [2.04, 1.70], [2.03, 1.10], [2.06, 0.50],
      [2.13, 0.14], [2.26, 0.00], [2.42, 0.04], [2.56, 0.18], [2.70, 0.48], [2.82, 0.88], [2.92, 1.30], [2.98, 1.62], [2.94, 1.20], [2.90, 0.70], [2.90, 0.28],
      [2.98, 0.05], [3.12, 0.00], [3.28, 0.06], [3.42, 0.22], [3.60, 0.50], [3.80, 0.82], [3.92, 0.96], [3.78, 1.02], [3.58, 0.96], [3.40, 0.78], [3.30, 0.50],
      [3.32, 0.22], [3.44, 0.04], [3.60, 0.00], [3.76, 0.10], [3.90, 0.38], [3.98, 0.72], [4.02, 0.98], [3.99, 0.62], [3.98, 0.28], [4.04, 0.06], [4.16, 0.00],
      [4.32, 0.08], [4.48, 0.24]],
    [[2.66, 1.24], [2.90, 1.30], [3.16, 1.34], [3.36, 1.36]],
    [[4.90, 1.92], [5.00, 2.06], [5.10, 2.10], [5.18, 1.95], [5.28, 1.50], [5.40, 0.95], [5.52, 0.42], [5.60, 0.10], [5.66, 0.00], [5.74, 0.10], [5.90, 0.55],
      [6.10, 1.10], [6.32, 1.62], [6.52, 1.96], [6.68, 2.12], [6.80, 2.16]],
    [[6.62, 0.55], [6.74, 0.82], [6.80, 0.96], [6.78, 0.70], [6.76, 0.35], [6.80, 0.08], [6.92, 0.00], [7.08, 0.06], [7.24, 0.24], [7.44, 0.56], [7.62, 0.86],
      [7.72, 0.97], [7.58, 1.02], [7.38, 0.96], [7.20, 0.78], [7.10, 0.50], [7.12, 0.22], [7.24, 0.04], [7.40, 0.00], [7.56, 0.10], [7.70, 0.38], [7.78, 0.72],
      [7.82, 0.98], [7.79, 0.62], [7.78, 0.28], [7.84, 0.06], [7.96, 0.00], [8.12, 0.08], [8.28, 0.22]],
    [[6.86, 1.40], [6.90, 1.44], [6.93, 1.46]],
    [[8.70, 1.58], [8.86, 1.74], [9.04, 1.94], [9.18, 2.14], [9.16, 1.70], [9.12, 1.10], [9.08, 0.50], [9.05, 0.00]],
  ];

  // A plain upright hand for labels.
  const PRINT = {
    T: [0.95, [[0.0, 1.42], [0.42, 1.44], [0.86, 1.42]], [[0.43, 1.43], [0.42, 0.70], [0.41, 0.0]]],
    r: [0.72, [[0.02, 1.0], [0.01, 0.5], [0.0, 0.0], [0.02, 0.52], [0.16, 0.86], [0.38, 1.01], [0.58, 0.96]]],
    e: [0.82, [[0.04, 0.52], [0.36, 0.56], [0.64, 0.62], [0.62, 0.86], [0.40, 1.01], [0.14, 0.90], [0.01, 0.56], [0.08, 0.18], [0.32, 0.0], [0.58, 0.04], [0.70, 0.18]]],
    C: [1.04, [[0.88, 1.20], [0.68, 1.40], [0.40, 1.44], [0.14, 1.26], [0.01, 0.86], [0.04, 0.40], [0.24, 0.08], [0.54, 0.0], [0.80, 0.10], [0.92, 0.24]]],
    i: [0.34, [[0.06, 0.98], [0.05, 0.48], [0.05, 0.0]], [[0.07, 1.36], [0.09, 1.40], [0.10, 1.42]]],
    m: [1.2, [[0.0, 1.0], [0.0, 0.5], [0.0, 0.0], [0.01, 0.56], [0.12, 0.88], [0.30, 1.01], [0.46, 0.88], [0.50, 0.50], [0.50, 0.0], [0.51, 0.56], [0.62, 0.88],
      [0.80, 1.01], [0.96, 0.88], [1.0, 0.48], [1.0, 0.0]]],
    2: [0.88, [[0.04, 1.12], [0.18, 1.36], [0.42, 1.45], [0.66, 1.32], [0.70, 1.04], [0.52, 0.70], [0.24, 0.34], [0.0, 0.0], [0.36, 0.02], [0.76, 0.0]]],
    ',': [0.30, [[0.10, 0.14], [0.09, -0.02], [0.02, -0.24]]],
    9: [0.86, [[0.64, 1.18], [0.46, 1.44], [0.20, 1.42], [0.04, 1.20], [0.06, 0.94], [0.28, 0.80], [0.54, 0.88], [0.66, 1.10], [0.68, 1.40], [0.66, 0.84],
      [0.60, 0.36], [0.52, 0.0]]],
    ' ': [0.45],
  };

  // A smooth path through control points, a point about every `step` units of its length.
  function spline(pts, step) {
    const out = [];
    const at = (i) => pts[Math.min(Math.max(i, 0), pts.length - 1)];
    for (let i = 0; i < pts.length - 1; i++) {
      const p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
      const n = Math.max(2, Math.ceil(Math.hypot(p2[0] - p1[0], p2[1] - p1[1]) / step));
      for (let k = 0; k < n; k++) {
        const t = k / n, t2 = t * t, t3 = t2 * t;
        const f = (a, b, c, d) => 0.5 * (2 * b + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (-a + 3 * b - 3 * c + d) * t3);
        out.push([f(p0[0], p1[0], p2[0], p3[0]), f(p0[1], p1[1], p2[1], p3[1])]);
      }
    }
    out.push(pts[pts.length - 1].slice());
    return out;
  }

  // Times along a path, in seconds from its start: `speed` picture pixels a second on the straight, quicker going up by
  // `rise`, slower round tight turns, easing in over the first few pixels.
  function timed(path, { speed, rise = 0.8, fall = 0.75, turn = 0.5, ease = 3 }) {
    const times = [0];
    let travelled = 0;
    for (let i = 1; i < path.length; i++) {
      const dx = path[i][0] - path[i - 1][0], dy = path[i][1] - path[i - 1][1];
      const ds = Math.hypot(dx, dy) || 1e-6;
      const up = Math.max(-dy / ds, 0), down = Math.max(dy / ds, 0);
      let bend = 0;
      if (i + 1 < path.length) {
        const ex = path[i + 1][0] - path[i][0], ey = path[i + 1][1] - path[i][1];
        const a = Math.atan2(dy, dx), b = Math.atan2(ey, ex);
        let d = Math.abs(b - a);
        if (d > Math.PI) d = 2 * Math.PI - d;
        bend = d / Math.max(ds, 0.3);
      }
      travelled += ds;
      const v = speed * (1 + rise * up) * (1 - (1 - fall) * down) / (1 + turn * bend * 6) * Math.min(1, 0.35 + 0.65 * travelled / ease);
      times.push(times[i - 1] + ds / v);
    }
    return times;
  }

  // Each stroke of a run of glyphs as picture pixels: placed from `origin` along a baseline turned by `angle` degrees,
  // `size` pixels to the unit, slanted by `slant`, each letter a little off as a hand leaves it.
  function place(strokes, { origin, size, angle = 0, slant = 0, seed = 1, wobble = 0.02, step = 0.08 }) {
    const random = seeded(seed);
    const c = Math.cos((angle * Math.PI) / 180), s = Math.sin((angle * Math.PI) / 180);
    return strokes.map((ctrl) => {
      const jx = (random() - 0.5) * wobble * 2, jy = (random() - 0.5) * wobble * 2;
      const pts = ctrl.map(([u, v]) => [u + slant * v + jx + (random() - 0.5) * wobble, v + jy + (random() - 0.5) * wobble]);
      return spline(pts, step).map(([u, v]) => [origin[0] + (u * c + v * s) * size, origin[1] + (u * s - v * c) * size]);
    });
  }

  function text(str) {
    const strokes = [];
    let x = 0;
    for (const ch of str) {
      const g = PRINT[ch];
      for (const stroke of g.slice(1)) strokes.push(stroke.map(([u, v]) => [u + x, v]));
      x += g[0];
    }
    return strokes;
  }

  return { TITLE, text, place, timed, spline };
})();
