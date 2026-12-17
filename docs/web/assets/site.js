// The page's motion. Scrolling is smoothed and held to a top speed. Each demo is a rendered video whose moment the
// scroll sets, forwards and backwards, so the page never locks and never waits. The rail measures the scroll and lists
// the chapters, whose names travel up it.
(() => {
  const $ = (s, r = document) => r.querySelector(s);
  const $$ = (s, r = document) => [...r.querySelectorAll(s)];
  const clamp = (v, a, b) => Math.min(Math.max(v, a), b);
  const lerp = (a, b, u) => a + (b - a) * u;
  const smooth = (u) => u * u * (3 - 2 * u);
  const sstep = (a, b, x) => smooth(clamp((x - a) / (b - a), 0, 1));
  const easeIO = (u) => (u < 0.5 ? 4 * u * u * u : 1 - Math.pow(-2 * u + 2, 3) / 2);
  // A piecewise-linear map through the points (xs[k], ws[k]), xs rising.
  const interp = (xs, ws, x) => {
    let k = 1;
    while (k < xs.length - 1 && xs[k] < x) k++;
    const span = xs[k] - xs[k - 1];
    return span > 0 ? lerp(ws[k - 1], ws[k], clamp((x - xs[k - 1]) / span, 0, 1)) : ws[k];
  };
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const fine = matchMedia('(hover: hover) and (pointer: fine)').matches;
  const html = document.documentElement;
  // The window's height, the page's, and where an element starts on the page and how tall it is, measured once after
  // each change of layout instead of on every frame, so no frame reads the layout after writing to it.
  let winH = html.clientHeight, pageMax = -1;
  const vh = () => winH;
  const maxY = () => (pageMax >= 0 ? pageMax : (pageMax = Math.max(html.scrollHeight - winH, 0)));
  const boxes = new Map();
  const boxOf = (el) => {
    let b = boxes.get(el);
    if (!b) { const r = el.getBoundingClientRect(); b = { top: r.top + scrollY, h: r.height }; boxes.set(el, b); }
    return b;
  };
  const docTop = (el) => boxOf(el).top;
  const remeasure = () => { boxes.clear(); pageMax = -1; };
  addEventListener('resize', () => { winH = html.clientHeight; remeasure(); });
  new ResizeObserver(remeasure).observe(document.body);
  // Inline styles written only when they change, so a page at rest costs the browser nothing.
  const written = new WeakMap();
  const put = (el, key, value) => {
    let m = written.get(el);
    if (!m) written.set(el, (m = {}));
    if (m[key] === value) return;
    m[key] = value;
    if (key.charCodeAt(0) === 45) el.style.setProperty(key, value);
    else el.style[key] = value;
  };
  const TAU = Math.PI * 2;
  const NAV_H = parseFloat(getComputedStyle(html).getPropertyValue('--nav-h')) || 60;

  // Scroll lengths, in viewport heights: the rest after a demo ends, the hero, its title's flight, the comparison's
  // pan, one second of any demo, and how far the wheel may run ahead of a demo. A demo plays at one to DEMO_MAX times
  // its own speed, changing speed by at most DEMO_ACC times a second, and catches up with the scroll over DEMO_LAG
  // seconds; when the scroll is more than DEMO_FAR seconds of it away, it runs there fast.
  const HOLD = 0.5, HERO = 0.9, HERO_FLY = 0.45, PAN = 1.25, SEC = 0.5, LEAD = 0.6, FPS = 30;
  const DEMO_MAX = 3, DEMO_ACC = 4, DEMO_LAG = 0.4, DEMO_FAR = 3;

  let introActive = !!$('[data-intro]');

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

  const setText = (el, text) => { if (el && el.dataset.shown !== text) { el.dataset.shown = text; el.textContent = text; } };
  const stamp = (t) => {
    const s = Math.max(t, 0), m = Math.floor(s / 60);
    return `${String(m).padStart(2, '0')}:${(s - m * 60).toFixed(2).padStart(5, '0')}`;
  };

  if ('scrollRestoration' in history) history.scrollRestoration = 'manual';

  // ------------------------------------------------------------ words and letters
  function split(root) {
    let i = 0;
    const walk = (node) => {
      for (const child of [...node.childNodes]) {
        if (child.nodeType === Node.TEXT_NODE) {
          const frag = document.createDocumentFragment();
          for (const part of child.textContent.split(/(\s+)/)) {
            if (!part) continue;
            if (/^\s+$/.test(part)) { frag.appendChild(document.createTextNode(' ')); continue; }
            const w = document.createElement('span');
            w.className = 'w';
            const inner = document.createElement('span');
            inner.textContent = part;
            inner.style.setProperty('--i', i++);
            w.appendChild(inner);
            frag.appendChild(w);
          }
          child.replaceWith(frag);
        } else if (child.nodeType === Node.ELEMENT_NODE && /^(EM|I|B|STRONG|SPAN)$/.test(child.tagName)) walk(child);
      }
    };
    walk(root);
  }
  $$('[data-split]').forEach(split);

  function letters(root) {
    let i = 0;
    const walk = (node) => {
      for (const child of [...node.childNodes]) {
        if (child.nodeType === Node.TEXT_NODE) {
          const frag = document.createDocumentFragment();
          for (const part of child.textContent.split(/(\s+)/)) {
            if (!part) continue;
            if (/^\s+$/.test(part)) { frag.appendChild(document.createTextNode(' ')); continue; }
            const word = document.createElement('span');
            word.className = 'wm';
            for (const c of part) {
              const ch = document.createElement('span');
              ch.className = 'ch';
              ch.textContent = c;
              ch.style.setProperty('--i', i++);
              word.appendChild(ch);
            }
            frag.appendChild(word);
          }
          child.replaceWith(frag);
        } else if (child.nodeType === Node.ELEMENT_NODE) walk(child);
      }
    };
    walk(root);
  }

  function splitLetters(root) {
    const out = [];
    const walk = (node) => {
      for (const child of [...node.childNodes]) {
        if (child.nodeType === Node.TEXT_NODE) {
          const frag = document.createDocumentFragment();
          for (const c of child.textContent) {
            if (/\s/.test(c)) { frag.appendChild(document.createTextNode(' ')); continue; }
            const s = document.createElement('span');
            s.className = 'lt';
            s.textContent = c;
            s.style.setProperty('--i', out.length);
            out.push(s);
            frag.appendChild(s);
          }
          child.replaceWith(frag);
        } else if (child.nodeType === Node.ELEMENT_NODE) walk(child);
      }
    };
    walk(root);
    return out;
  }

  const GLYPHS = 'ABCDEFGHJKLMNPRSTUVWXYZ0123456789/\\<>[]=+#';
  function scramble(el, text = el.dataset.text || el.textContent) {
    el.dataset.text = text;
    if (reduce) { el.textContent = text; return; }
    const t0 = performance.now(), dur = 640;
    const tick = (now) => {
      if (el.dataset.text !== text) return;
      const u = (now - t0) / dur;
      let out = '';
      for (let i = 0; i < text.length; i++) {
        const settle = 0.25 + 0.6 * (i / Math.max(text.length - 1, 1));
        out += text[i] === ' ' || u >= settle ? text[i] : GLYPHS[Math.floor(Math.random() * GLYPHS.length)];
      }
      el.textContent = out;
      if (u < 1) requestAnimationFrame(tick);
      else el.textContent = text;
    };
    requestAnimationFrame(tick);
  }

  const reveal = new IntersectionObserver((entries) => {
    for (const e of entries) {
      if (!e.isIntersecting) continue;
      e.target.classList.add('in');
      if (e.target.hasAttribute('data-scramble')) scramble(e.target);
      reveal.unobserve(e.target);
    }
  }, { threshold: 0.15, rootMargin: '0px 0px -5% 0px' });
  $$('[data-split], [data-reveal], [data-scramble]').forEach((e) => reveal.observe(e));

  $$('.tile').forEach((t) => t.insertAdjacentHTML('beforeend', '<span class="brk" aria-hidden="true"><i></i><i></i><i></i><i></i></span>'));

  // ------------------------------------------------------------ scrolling with a top speed
  // The wheel and the keys move a target, and the page runs after it at the speed the hand turns the wheel, measured
  // from the time between notches, so a steady hand gives a steady page instead of a lurch at every notch. It brakes
  // evenly onto the target, so stopping the wheel stops the page, and never passes its top speed. The target never
  // runs further ahead than the page can follow in about half a second. Inside a demo's run the demo holds the page:
  // the scroll is where the demo is, and the target is how far the hand wants it to go.
  const scroller = {
    on: fine && !reduce,
    pos: 0, target: 0, v: 0, rate: 0, acc: 0, last: -1e9, jump: 0, mode: 'free', written: NaN, held: false, outside: 0,
    demo: () => 0,
    sync() {
      this.pos = this.target = scrollY; this.v = this.rate = this.acc = 0; this.written = NaN; this.mode = 'free';
      this.outside = performance.now() + 400;
    },
    cap(u) { return this.mode === 'free' ? lerp(vh() * 3.4, vh() * SEC * DEMO_MAX, u) : this.jump; },
    input(dy) {
      if (introActive) return;
      if (this.mode !== 'free') { this.mode = 'free'; this.target = this.pos; this.rate = 0; }
      this.acc += dy;
      const u = this.demo(this.pos);
      const lead = lerp(clamp(this.cap(u) * 0.55, 140, vh() * 1.4), vh() * LEAD, u);
      this.target = clamp(this.target + dy, Math.max(this.pos - lead, 0), Math.min(this.pos + lead, maxY()));
    },
    to(y, mode = 'nav') {
      y = clamp(y, 0, maxY());
      if (!this.on) { scrollTo(0, y); return; }
      // A jump of any length lands in under a second; dragging the ruler follows the pointer closely.
      this.jump = Math.max(vh() * 5, Math.abs(y - this.pos) * (mode === 'drag' ? 6 : 1.5));
      this.mode = mode;
      this.target = y;
    },
    hold(y, v) {
      this.held = true;
      this.pos = clamp(y, 0, maxY());
      this.v = clamp(v, -vh() * 3.4, vh() * 3.4);
      scrollTo(0, this.pos);
      this.written = this.pos;
    },
    frame(dt) {
      if (!this.on || introActive) return;
      const sy = scrollY;
      if (this.acc) {
        const now = performance.now(), gap = (now - this.last) / 1000;
        this.last = now;
        const r = this.acc / clamp(gap, Math.max(dt, 1 / 240), 0.12);
        this.rate = gap > 0.25 || Math.sign(r) !== Math.sign(this.rate) ? r : lerp(this.rate, r, 0.5);
        this.acc = 0;
      }
      const held = this.held;
      this.held = false;
      if (held) { if (!Number.isNaN(this.written) && Math.abs(sy - this.written) > 2) this.sync(); return; }
      if (this.target === this.pos && this.v === 0) { this.pos = this.target = sy; this.written = NaN; return; }
      if (!Number.isNaN(this.written) && Math.abs(sy - this.written) > 2) { this.sync(); return; }
      const d = this.target - this.pos, ad = Math.abs(d), dir = Math.sign(d);
      const u = this.mode === 'free' ? this.demo(this.pos) : 0;
      const cap = this.cap(u), brake = cap * 5;
      const hand = Math.sign(this.rate) === dir ? Math.abs(this.rate) * lerp(1, 0.85, u) : 0;
      const cruise = this.mode === 'free' ? Math.max(hand, ad * lerp(8, 3, u)) : cap;
      const want = dir * Math.min(cap, Math.sqrt(2 * brake * ad), cruise);
      const step = brake * 1.2 * dt;
      this.v += clamp(want - this.v, -step, step);
      const next = this.pos + this.v * dt;
      if ((this.target - next) * d <= 0 || (ad < 0.5 && Math.abs(this.v) < 12)) {
        this.pos = this.target; this.v = 0;
        this.mode = 'free';
      } else this.pos = clamp(next, 0, maxY());
      scrollTo(0, this.pos);
      this.written = this.pos;
    },
  };

  if (scroller.on) {
    addEventListener('wheel', (e) => {
      if (introActive || e.ctrlKey || Math.abs(e.deltaX) > Math.abs(e.deltaY)) return;
      e.preventDefault();
      const unit = e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? vh() : 1;
      scroller.input(e.deltaY * unit);
    }, { passive: false });
    addEventListener('keydown', (e) => {
      if (introActive || e.defaultPrevented || e.altKey || e.ctrlKey || e.metaKey) return;
      const t = e.target;
      if (t && (t.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(t.tagName))) return;
      const page = vh() * 0.85;
      let dy = 0;
      if (e.key === 'PageDown') dy = page;
      else if (e.key === 'PageUp') dy = -page;
      else if (e.key === ' ') { if (t && /^(BUTTON|A)$/.test(t.tagName)) return; dy = e.shiftKey ? -page : page; }
      else if (e.key === 'ArrowDown') dy = 90;
      else if (e.key === 'ArrowUp') dy = -90;
      else if (e.key === 'Home' || e.key === 'End') { e.preventDefault(); scroller.to(e.key === 'Home' ? 0 : maxY()); return; }
      if (!dy) return;
      e.preventDefault();
      scroller.input(dy);
    });
  }

  // ------------------------------------------------------------ demos the scroll plays
  // Each demo is a video rendered from the overlay replica in docs/media/source, with a key frame every few frames,
  // so any moment decodes quickly. The render also measured where the picture may rest (media/motion.js): frames
  // between movements, which cut the demo into units of a movement each, and stills, where nothing moves. The demo
  // plays unit by unit, each from rest to rest at no less than its own speed, so the scroll never stops it in the
  // middle of a movement, and passes through a still at once; a still takes almost none of the scroll. Over the run
  // the demo holds the page, so the scroll is always where the demo is, and the wheel only says how far to go: a notch
  // plays the next unit, a steady hand plays them one after another, faster the further ahead it is. A jump runs the
  // demo there fast instead, on a spring.
  //
  // Where the browser decodes video itself (WebCodecs), the frames come from a decoder of the demo's own and are
  // drawn on a canvas: a key frame's group at a time, ahead of the playhead in either direction, so going backwards is
  // as smooth as going forwards. Running fast, only the key frames are decoded, and each is laid over the last so the
  // run blurs instead of flickering; once it stops, the picture settles sharp. Elsewhere the video element plays it.
  const CACHE = 40;

  function demux(buffer) {
    const dv = new DataView(buffer), u8 = new Uint8Array(buffer);
    const name = (s) => String.fromCharCode(u8[s], u8[s + 1], u8[s + 2], u8[s + 3]);
    const boxes = (s, e) => {
      const out = {};
      while (s + 8 <= e) {
        let size = dv.getUint32(s), head = 8;
        if (size === 1) { size = Number(dv.getBigUint64(s + 8)); head = 16; } else if (size === 0) size = e - s;
        if (size < head) break;
        (out[name(s + 4)] ||= []).push([s + head, s + size]);
        s += size;
      }
      return out;
    };
    const moov = boxes(...boxes(0, buffer.byteLength).moov[0]);
    for (const trak of moov.trak) {
      const mdia = boxes(...boxes(...trak).mdia[0]);
      if (name(mdia.hdlr[0][0] + 8) !== 'vide') continue;
      const stbl = boxes(...boxes(...mdia.minf[0]).stbl[0]);
      const [ss] = stbl.stsd[0];
      const entry = ss + 8, body = entry + 8;
      if (name(entry + 4) !== 'avc1') throw new Error('not H.264');
      const avcC = boxes(body + 78, entry + dv.getUint32(entry)).avcC[0];
      const description = u8.slice(avcC[0], avcC[1]);
      const [zs] = stbl.stsz[0];
      const fixed = dv.getUint32(zs + 4), count = dv.getUint32(zs + 8);
      const size = (i) => fixed || dv.getUint32(zs + 12 + i * 4);
      const co = stbl.stco ? stbl.stco[0][0] : stbl.co64[0][0], wide = !stbl.stco;
      const chunks = dv.getUint32(co + 4);
      const [cs] = stbl.stsc[0];
      const runs = Array.from({ length: dv.getUint32(cs + 4) }, (_, k) => [dv.getUint32(cs + 8 + k * 12) - 1, dv.getUint32(cs + 12 + k * 12)]);
      const keys = stbl.stss ? new Set(Array.from({ length: dv.getUint32(stbl.stss[0][0] + 4) }, (_, k) => dv.getUint32(stbl.stss[0][0] + 8 + k * 4) - 1)) : null;
      const samples = [];
      for (let c = 0, r = 0; c < chunks && samples.length < count; c++) {
        while (r + 1 < runs.length && runs[r + 1][0] <= c) r++;
        let o = wide ? Number(dv.getBigUint64(co + 8 + c * 8)) : dv.getUint32(co + 8 + c * 4);
        for (let j = 0; j < runs[r][1] && samples.length < count; j++) {
          const i = samples.length, n = size(i);
          samples.push({ o, n, key: keys ? keys.has(i) : true });
          o += n;
        }
      }
      const hex = (b) => b.toString(16).padStart(2, '0');
      return {
        samples,
        config: {
          codec: `avc1.${hex(description[1])}${hex(description[2])}${hex(description[3])}`,
          codedWidth: dv.getUint16(body + 24), codedHeight: dv.getUint16(body + 26), description, optimizeForLatency: true,
        },
      };
    }
    throw new Error('no video');
  }

  async function makeClip(buffer, width) {
    if (typeof VideoDecoder === 'undefined' || typeof EncodedVideoChunk === 'undefined') return null;
    try {
      const track = demux(buffer);
      const { supported } = await VideoDecoder.isConfigSupported(track.config);
      return supported ? new Clip(new Uint8Array(buffer), track, width) : null;
    } catch { return null; }
  }

  // A file's frames can be decoded as soon as their bytes are in: `avail` counts the frames that have arrived.
  class Clip {
    constructor(data, track, width) {
      this.data = data;
      this.samples = track.samples;
      this.n = track.samples.length;
      this.avail = 0;
      this.keys = this.samples.map((s, i) => (s.key ? i : -1)).filter((i) => i >= 0);
      const { codedWidth: cw, codedHeight: ch } = track.config;
      this.w = Math.min(cw, Math.max(Math.round(width), 480));
      this.h = Math.round((this.w * ch) / cw);
      Object.assign(this, { cache: new Map(), pending: new Set(), focus: 0, failed: false });
      this.dec = new VideoDecoder({ output: (f) => this.take(f), error: () => { this.failed = true; } });
      this.dec.configure(track.config);
    }
    reach(got) {
      while (this.avail < this.n && this.samples[this.avail].o + this.samples[this.avail].n <= got) this.avail++;
    }
    keyBefore(i) {
      let lo = 0, hi = this.keys.length - 1;
      while (lo < hi) { const m = (lo + hi + 1) >> 1; if (this.keys[m] <= i) lo = m; else hi = m - 1; }
      return this.keys[lo] ?? 0;
    }
    keyAfter(i) {
      const k = this.keys.find((j) => j > i);
      return k === undefined ? this.n : k;
    }
    take(frame) {
      const i = frame.timestamp;
      if (this.cache.has(i) || Math.abs(i - this.focus) > CACHE) { this.pending.delete(i); frame.close(); return; }
      createImageBitmap(frame, { resizeWidth: this.w, resizeHeight: this.h, resizeQuality: 'medium' })
        .then((b) => { this.cache.set(i, b); this.trim(); }, () => {})
        .finally(() => { this.pending.delete(i); frame.close(); });
    }
    trim() {
      while (this.cache.size > CACHE) {
        let far = -1, d = -1;
        for (const j of this.cache.keys()) if (Math.abs(j - this.focus) > d) { d = Math.abs(j - this.focus); far = j; }
        this.cache.get(far).close();
        this.cache.delete(far);
      }
    }
    drop() {
      for (const b of this.cache.values()) b.close();
      this.cache.clear();
    }
    feed(i) {
      const s = this.samples[i];
      this.dec.decode(new EncodedVideoChunk({ type: s.key ? 'key' : 'delta', timestamp: i, data: this.data.subarray(s.o, s.o + s.n) }));
      this.pending.add(i);
    }
    // Every batch starts at a key frame and is flushed, so no frame waits in the decoder.
    want(i, dir, quick) {
      i = clamp(Math.round(i), 0, this.n - 1);
      this.focus = i;
      const top = this.avail - 1;
      if (this.failed || top < 0 || this.dec.state !== 'configured' || this.pending.size > 12) return;
      const has = (j) => this.cache.has(j) || this.pending.has(j);
      let from = -1, to = -1;
      if (quick) {
        from = to = this.keyBefore(Math.min(i, top));
        if (has(from)) return;
      } else {
        let need = -1;
        // Far enough ahead that the next second is decoded before a playhead at full speed reaches it.
        if (dir >= 0) { for (let j = Math.min(i, top); j <= Math.min(i + 20, top); j++) if (!has(j)) { need = j; break; } }
        else for (let j = Math.min(i, top); j >= Math.max(i - 20, 0); j--) if (!has(j)) { need = j; break; }
        if (need < 0) return;
        from = this.keyBefore(need);
        to = Math.min(this.keyAfter(need) - 1, top);
      }
      try {
        for (let j = from; j <= to; j++) this.feed(j);
        this.dec.flush().catch(() => {});
      } catch { this.failed = true; }
    }
    pick(i) {
      const exact = this.cache.get(i);
      if (exact) return exact;
      let best = null, d = Infinity;
      for (const [j, b] of this.cache) if (Math.abs(j - i) < d) { d = Math.abs(j - i); best = b; }
      return best;
    }
  }
  const LOGS = {
    capture: [
      [0.68, 'Key', 'PrtSc down'],
      [0.7, 'Shot', 'Whole screen, 1280 × 800'],
      [0.74, 'Save', 'Screenshot 2026-12-08 094105.png'],
      [0.75, 'Copy', 'Image on the clipboard'],
      [3.6, 'Shot', 'Second shot, saved'],
      [4.14, 'Shot', 'Third shot, saved'],
      [4.35, 'Chat', 'Just the browser window is enough.'],
      [5.55, 'Region', 'No Taskbar, 1280 × 752'],
      [6.05, 'Region', 'Window, 764 × 730'],
      [6.07, 'Sync', 'File and clipboard updated'],
      [7.62, 'Drag', 'Thumbnail picked up'],
      [8.95, 'Drop', 'PNG dropped into Relay'],
      [10.22, 'Drag', 'Second shot picked up'],
      [11.3, 'Bin', 'Moved to the Recycle Bin'],
      [12.58, 'Swipe', 'Third shot dismissed'],
    ],
    scrolling: [
      [0.64, 'Key', 'PrtSc down'],
      [0.66, 'Shot', 'Whole screen, 1280 × 800'],
      [1.25, 'Found', 'More to scroll in the article'],
      [2.05, 'Region', 'Scrolling Screenshot'],
      [2.85, 'Start', 'Win Enter, scroll to capture'],
      [3.6, 'Record', 'Recording'],
      [7.6, 'Stop', 'Win Enter'],
      [7.65, 'Save', 'Scrolling Screenshot Saved, 754 × 2310'],
      [9.1, 'Region', 'The long image, kept as a region'],
    ],
    editing: [
      [0.3, 'Chat', 'Ari, could you rough it out on the page itself?'],
      [1.15, 'Shot', 'Whole screen, into the editing panel'],
      [2.97, 'Region', 'Custom, 512 × 460'],
      [4.61, 'Toolbar', 'Standing along the right edge'],
      [5.63, 'Zoom', '202%'],
      [8.92, 'Ink brush', 'Alta Via 1'],
      [11.39, 'Crayon', 'A yellow sun'],
      [13.33, 'Zoom', '418%'],
      [14.81, 'Eraser', 'Along the ridge, 32 px'],
      [18.34, 'Pencil', '4 birds and a cloud, 2.2 px'],
      [20.13, 'Object eraser', 'One bird removed whole'],
      [22.38, 'Ink pen', 'Tre Cime'],
      [24.21, 'Ink pen', 'The ducks on the lake'],
      [26.76, 'Monoline', 'The trail, 18 dashes'],
      [27.3, 'Zoom', '348%'],
      [28.62, 'Monoline', 'A flag on the summit'],
      [30.75, 'Ink pen', '2,999 m'],
      [31.78, 'Highlighter', 'The height, 80%'],
      [34.2, 'Ink brush', '34 px, 45%'],
      [34.91, 'Color', 'White, from the grid'],
      [36.39, 'Ink brush', 'Mist over the water'],
      [38.39, 'Ink pen', 'Where the walk starts'],
      [39.91, 'Ink pen', 'A sailboat on the water'],
      [42.28, 'Ink brush', 'A wash, 8 px, 45%'],
      [43.44, 'Ink pen', 'From the boat to the house'],
      [44.52, 'Ruler', 'On, level'],
      [46.12, 'Ruler', 'Turned to 3.0°'],
      [47.28, 'Monoline', 'Along the ruler'],
      [49.03, 'Lasso', '9 strokes selected'],
      [50.01, 'Move', 'Up, clear of the mountains'],
      [50.67, 'Color', 'Purple, from the grid'],
      [51.59, 'Undo', 'The new color'],
      [52.22, 'Redo', 'The new color'],
      [55.32, 'Ink pen', '3 days · 38 km'],
      [55.89, 'Fit', 'Ctrl 0, 140%'],
      [57.9, 'Highlighter', 'Alta Via 1, and the route'],
      [60.65, 'Ink pen', 'Friday!'],
      [61.23, 'Fold', 'The toolbar into its button'],
      [62.28, 'Done', 'Saved and copied'],
      [64.71, 'Drop', 'Into the message box in Relay'],
      [66.13, 'Send', 'Posted in #field-notes'],
      [67.38, 'Chat', 'That’s it. Love the boat.'],
    ],
  };

  // The demos' files come one at a time, the one the page is nearest first, so the demo in view gets the whole
  // connection instead of sharing it with every file further down; the first starts while the opening plays. A file
  // the page has reached starts at once, beside the one already coming.
  const media = {
    jobs: [], busy: 0, on: false,
    add(rank, run) { this.jobs.push({ rank, run }); },
    start() { this.on = true; this.pump(); },
    pump() {
      while (this.on && this.jobs.length) {
        let best = 0, low = Infinity;
        this.jobs.forEach((j, k) => { const r = j.rank(); if (r < low) { low = r; best = k; } });
        if (this.busy >= 2 || (this.busy >= 1 && low > 0)) return;
        const job = this.jobs.splice(best, 1)[0];
        this.busy++;
        Promise.resolve().then(job.run).catch(() => {}).finally(() => { this.busy--; this.pump(); });
      }
    },
  };

  class Story {
    constructor(section) {
      this.section = section;
      this.chapters = $$('.chapters li', section).map((li) => ({ li, at: Number(li.dataset.at || 0) }));
      this.n = Math.max(this.chapters.length, 1);
      this.tmax = Number(section.dataset.tmax || 1);
      this.last = Math.round(this.tmax * FPS) - 1;
      // A long demo comes in parts, each a video of its own from its moment on.
      this.videos = $$('video[data-scrub]', section).map((v) => {
        const from = Number(v.dataset.from || 0);
        return { v, from, fromF: Math.round(from * FPS), ready: false, clip: null };
      });
      this.shownVideo = 0;
      this.screen = $('.screen', section);
      const motion = window.SSTK_MOTION && window.SSTK_MOTION[section.id];
      this.rests = motion ? motion.rests : null;
      this.stills = motion ? motion.stills : [];
      // The scroll in frames: a still counts as a fifth of a second at most.
      const fs = [0], ws = [0];
      const knot = (f, w) => { fs.push(f); ws.push(ws[ws.length - 1] + w); };
      for (const [a, b] of this.stills) { knot(a, a - fs[fs.length - 1]); knot(b, Math.min(b - a, FPS * 0.2)); }
      knot(this.last, Math.max(this.last - fs[fs.length - 1], 0));
      this.wf = fs;
      this.ww = ws;
      // Lines that roll in word by word, one after another, as the demo reaches each.
      this.rolls = $$('[data-roll]', section).map((el) => ({
        on: -1,
        lines: $$(':scope > span', el).map((line) => {
          line.innerHTML = line.textContent.trim().split(/\s+/).map((w, i) => `<span class="rw" style="--i:${i}"><span>${w}</span></span>`).join(' ');
          return { line, at: Number(line.dataset.at || 0) };
        }),
      }));
      this.stage = $('.story-stage', section);
      this.bar = $('.bar', section);
      this.count = $('[data-count]', section);
      this.tc = $('[data-tc]', section);
      this.frameEl = $('[data-frame]', section);
      this.logEl = $('[data-log]', section);
      this.log = LOGS[section.id] || [];
      Object.assign(this, { shown: -1, F: 0, S: 0, goal: null, dir: 1, fast: false, prevD: 0, logN: -1, se: 0, own: false, near: false });
      Object.assign(this, { canvas: null, ctx: null, lastBm: null, settled: false, settle: 0, cached: false, postered: false });
      if (this.bar) for (const c of this.chapters.slice(1)) {
        const tick = document.createElement('b');
        tick.style.left = `${(c.at / this.tmax) * 100}%`;
        this.bar.appendChild(tick);
      }
      if (this.count) this.count.textContent = `01 / ${String(this.n).padStart(2, '0')}`;
      this.videos.forEach((item, i) => media.add(() => this.rank() + i, () => this.fetchItem(item)));
      this.waitSince = -1;
      this.wait = null;
      if (this.screen) {
        this.screen.insertAdjacentHTML('beforeend', '<div class="buffer" aria-hidden="true"><div class="buffer-frame"><i></i><i></i><i></i><i></i>' +
          '<span class="buffer-scan"></span></div><div class="buffer-row"><span class="buffer-bar"><b></b></span><span class="buffer-pct">000%</span>' +
          '<span class="buffer-mb"></span></div></div>');
        const el = this.screen.lastElementChild;
        this.wait = { el, fill: $('.buffer-bar b', el), pct: $('.buffer-pct', el), mb: $('.buffer-mb', el), item: null, p: 0, v: 0 };
      }
    }
    // How far the page is from the demo, for the order its files are fetched in: nothing while it is within a window
    // of it, and those passed count double.
    rank() {
      const a = this.start(), b = a + this.run(), y = scrollY, h = vh();
      return y < a - h ? a - h - y : y > b + h ? (y - b - h) * 2 : 0;
    }
    // A file streams into a buffer of its full length. Once its index is in, a decoder is made for it, and every
    // chunk after that makes more of its frames available.
    fetchItem(item) {
      const url = item.v.dataset.src;
      const asVideo = () => { if (!item.clip && !item.v.src) { item.v.preload = 'auto'; this.useVideo(item, url); } };
      if (typeof VideoDecoder === 'undefined') { asVideo(); return Promise.resolve(); }
      const width = (this.screen ? this.screen.getBoundingClientRect().width : 1280) * Math.min(devicePixelRatio || 1, 1.5);
      return fetch(url).then(async (r) => {
        if (!r.ok) throw new Error(String(r.status));
        const total = Number(r.headers.get('content-length')) || 0;
        if (!r.body || !total || r.headers.get('content-encoding')) {
          const data = new Uint8Array(await r.arrayBuffer());
          await this.arrive(item, data, data.length, width);
          return;
        }
        const data = new Uint8Array(total), reader = r.body.getReader(), t0 = performance.now();
        let got = 0;
        item.total = total;
        for (;;) {
          const { done, value } = await reader.read();
          if (done) break;
          if (got + value.length > total) throw new Error('longer than its length');
          data.set(value, got);
          got += value.length;
          const spent = (performance.now() - t0) / 1000;
          if (spent > 0.15) item.rate = got / spent;
          const making = this.arrive(item, data, got, width);
          if (making) await making;
          if (item.noClip) { reader.cancel(); break; }
        }
      }).then(() => { if (item.noClip) asVideo(); }, asVideo);
    }
    arrive(item, data, got, width) {
      item.got = got;
      item.data = data;
      if (item.clip) { item.clip.reach(got); return null; }
      if (item.making || item.noClip) return null;
      let s = 0, end = -1;
      while (s + 8 <= got) {
        const size = ((data[s] << 24) | (data[s + 1] << 16) | (data[s + 2] << 8) | data[s + 3]) >>> 0;
        const moov = data[s + 4] === 0x6d && data[s + 5] === 0x6f && data[s + 6] === 0x6f && data[s + 7] === 0x76;
        if (moov) { end = s + size + 16; break; }
        if (size < 8) break;
        s += size;
      }
      if (end < 0 || got < Math.min(end, data.length)) return null;
      item.making = true;
      return makeClip(data.buffer, width).then((clip) => {
        item.making = false;
        if (!clip) { item.noClip = true; return; }
        clip.reach(item.got);
        item.clip = clip;
        item.ready = true;
      });
    }
    // The last frame that can be shown, across the parts in order; a part not yet in holds the demo before it.
    availF() {
      for (const item of this.videos) {
        if (item.clip) { if (item.clip.avail < item.clip.n) return Math.max(item.fromF + item.clip.avail - 1, 0); }
        else if (!item.v.src) return Math.max(item.fromF - 1, 0);
      }
      return this.last;
    }
    // Whether the demo may start its next unit: the part it is in has arrived, or is arriving fast enough that even
    // played on at full speed it would not catch up with the download, with a second in hand. Otherwise it waits at
    // the frame it rests on, so it never plays into a stall.
    partAhead() {
      const f = Math.min(Math.floor(this.F) + 1, this.last);
      let item = null;
      for (const it of this.videos) if (it.fromF <= f) item = it;
      return item;
    }
    flowing() {
      const item = this.partAhead();
      if (!item) return true;
      if (!item.clip) return !!item.v.src;
      const clip = item.clip;
      if (clip.avail >= clip.n) return true;
      const have = item.fromF + clip.avail - 1, end = item.fromF + clip.n - 1;
      if (have - this.F < FPS || !item.rate) return false;
      return (item.total - item.got) / item.rate < ((end - have) / (FPS * DEMO_MAX)) * 0.8;
    }
    useVideo(item, src) {
      item.clip = null;
      item.ready = false;
      item.v.addEventListener('loadeddata', () => { item.ready = true; item.v.classList.add('is-ready'); }, { once: true });
      item.v.src = src;
    }
    warpOf(f) { return interp(this.wf, this.ww, f); }
    run() { return (vh() * SEC * this.ww[this.ww.length - 1]) / FPS; }
    // The demo starts once its page has fully come in, so playing it never drags the page before it along.
    start() { return docTop(this.section); }
    frameOf(y) {
      const w = clamp(((y - this.start()) / (vh() * SEC)) * FPS, 0, this.ww[this.ww.length - 1]);
      return clamp(interp(this.ww, this.wf, w), 0, this.last);
    }
    yOf(f) { return this.start() + (this.warpOf(f) / FPS) * vh() * SEC; }
    restAfter(x) {
      if (!this.rests) return clamp(Math.ceil(x - 1e-3), 0, this.last);
      const r = this.rests.find((j) => j >= x - 1e-3);
      return r === undefined ? this.last : r;
    }
    restBefore(x) {
      if (!this.rests) return clamp(Math.floor(x + 1e-3), 0, this.last);
      for (let k = this.rests.length - 1; k >= 0; k--) if (this.rests[k] <= x + 1e-3) return this.rests[k];
      return 0;
    }
    stillAt(f, dir) {
      for (const s of this.stills) if (dir > 0 ? f >= s[0] - 1e-3 && f < s[1] : f > s[0] && f <= s[1] + 1e-3) return s;
      return null;
    }
    atRest(f) {
      return Math.abs(this.restAfter(f) - f) < 1e-3 || this.stills.some(([a, b]) => f >= a && f <= b);
    }
    // Where a demand takes the playhead: the rest at or past it, and never only across a still, so a notch always
    // plays a movement.
    goalFor(D, dir) {
      let g = dir > 0 ? this.restAfter(D) : this.restBefore(D);
      const lo = Math.min(this.F, g), hi = Math.max(this.F, g);
      if (this.stills.some(([a, b]) => a <= lo + 1e-3 && hi <= b + 1e-3)) g = dir > 0 ? this.restAfter(g + 1e-3) : this.restBefore(g - 1e-3);
      return g;
    }
    // The demo holds the page while the page is inside its run, unless it has run out at the end the scroll heads for.
    owns() {
      if (!scroller.on || scroller.mode !== 'free' || this.fast || scroller.outside > performance.now()) return false;
      const a = this.start(), b = a + this.run(), p = scroller.pos, t = scroller.target;
      if (p < a - 1 || p > b + 1) return false;
      if (t >= b - 0.5 && this.F >= this.last - 1e-3) return false;
      if (t <= a + 0.5 && this.F <= 1e-3) return false;
      return true;
    }
    // Moves the playhead `F` (in frames, at `S` frames a second) toward the demand `D`.
    advance(dt, D, own) {
      if (reduce) { this.F = D; this.S = 0; return; }
      const jumping = scroller.on && scroller.mode !== 'free';
      if (jumping || Math.abs(this.warpOf(D) - this.warpOf(this.F)) > DEMO_FAR * FPS) this.fast = true;
      if (this.fast) {
        [this.F, this.S] = springStep(this.F, this.S, D, [0.32, 1], dt);
        if (this.F <= 0 || this.F >= this.last) { this.F = clamp(this.F, 0, this.last); this.S = 0; }
        if (!jumping && Math.abs(D - this.F) < 1 && Math.abs(this.S) < FPS * 1.5) {
          this.fast = false;
          this.goal = null;
          if (this.S) this.dir = Math.sign(this.S);
        }
        return;
      }
      const F = this.F, near = 0.5;
      if (this.goal !== null) {
        const dir = Math.sign(this.goal - F);
        if (dir > 0 && D > this.goal) this.goal = this.restAfter(D);
        else if (dir < 0 && D < this.goal) this.goal = this.restBefore(D);
        else if (dir > 0 && D < F - near && (own || D < this.prevD - 1e-3)) this.goal = this.restBefore(D);
        else if (dir < 0 && D > F + near && (own || D > this.prevD + 1e-3)) this.goal = this.restAfter(D);
      } else if (!this.atRest(F)) this.goal = this.dir < 0 ? this.restBefore(F) : this.restAfter(F);
      else if (own) {
        if (D > F + near) this.goal = this.goalFor(D, 1);
        else if (D < F - near) this.goal = this.goalFor(D, -1);
      } else {
        // Without the page in hand, a demo that ran on to the end of its unit waits there until the scroll passes the
        // unit before it, so it never swings back and forth around a scroll that stopped in the middle.
        if (this.dir >= 0 ? D > F + near : D >= this.restAfter(F + 1e-3)) this.goal = this.goalFor(D, 1);
        else if (this.dir < 0 ? D < F - near : D <= this.restBefore(F - 1e-3)) this.goal = this.goalFor(D, -1);
      }
      // It starts no unit its file can't keep up with, and never plays past the frames that have arrived; holding the
      // page, it holds the scroll there too.
      if (this.goal !== null && this.goal > F) {
        const top = this.availF();
        if (this.atRest(F) && !this.flowing()) this.goal = null;
        else if (this.goal > top) this.goal = Math.max(this.restBefore(top), F);
      }
      if (this.goal === null || Math.abs(this.goal - F) < 1e-3) {
        if (this.goal !== null) this.F = this.goal;
        this.goal = null;
        this.S = 0;
        return;
      }
      const dir = Math.sign(this.goal - F);
      this.dir = dir;
      const want = clamp(((D - F) * dir) / DEMO_LAG, FPS, FPS * DEMO_MAX);
      let s = Math.sign(this.S) === dir ? Math.abs(this.S) : 0;
      s = Math.max(clamp(want, s - DEMO_ACC * FPS * dt, s + DEMO_ACC * FPS * dt), FPS);
      let f = F;
      const still = this.stillAt(f, dir);
      if (still) f = dir > 0 ? Math.min(still[1], this.goal) : Math.max(still[0], this.goal);
      f += dir * s * dt;
      if ((this.goal - f) * dir <= 0) { f = this.goal; this.goal = null; s = 0; }
      this.F = clamp(f, 0, this.last);
      this.S = dir * s;
    }
    seg(i) { return [this.chapters[i].at, i + 1 < this.n ? this.chapters[i + 1].at : this.tmax]; }
    chapterOf(t) {
      let i = 0;
      for (let k = 0; k < this.n; k++) if (this.chapters[k].at <= t) i = k;
      return i;
    }
    // Moves the demo on, and the page with it while it holds the page. Reads and writes no layout.
    update(dt) {
      const h = vh(), b = boxOf(this.section), top = b.top - scrollY;
      this.se += (clamp(1 - top / (h * 0.85), 0, 1) - this.se) * (reduce ? 1 : 1 - Math.exp(-dt * 9));
      this.near = top < h * 2 && top + b.h > -h;
      if (!this.postered && top < h * 2.5 && top + b.h > -h) {
        this.postered = true;
        for (const item of this.videos) if (item.v.dataset.poster) item.v.poster = item.v.dataset.poster;
      }
      const own = this.owns();
      const D = this.frameOf(own ? scroller.target : scrollY);
      if (!this.near && !own && !this.fast) { this.F = D; this.S = 0; this.goal = null; }
      else this.advance(dt, D, own);
      this.prevD = D;
      if (own) {
        // The scroll follows the demo, and the target never trails it, so the next notch always plays on.
        const yy = this.yOf(this.F);
        if (this.dir > 0) scroller.target = Math.max(scroller.target, yy);
        else scroller.target = Math.min(scroller.target, yy);
        scroller.hold(yy, dt > 0 ? (yy - scroller.pos) / dt : 0);
      }
    }
    draw(dt) {
      if (this.stage) put(this.stage, '--enter', smooth(this.se).toFixed(4));
      if (this.bar) put(this.bar, '--b', (this.availF() / this.last).toFixed(4));
      this.drawWait(dt);
      if (this.near) { this.paint(this.F, Math.abs(this.S) / FPS); this.cached = true; }
      else if (this.cached) { for (const item of this.videos) if (item.clip) item.clip.drop(); this.cached = false; this.lastBm = null; }
      if (this.near || this.F !== this.drawnF) { this.drawnF = this.F; this.render(this.F / FPS); }
    }
    // While the demo waits for its file, a viewfinder searches over the picture, a line sweeping through it, above a
    // bar of how much of the part it waits for has come in; once the file can keep up, it fades and the demo plays.
    drawWait(dt) {
      if (!this.wait) return;
      const now = performance.now(), item = this.partAhead();
      const waiting = this.near && !!item && this.availF() < this.last && !this.flowing();
      if (!waiting) this.waitSince = -1;
      else if (this.waitSince < 0) this.waitSince = now;
      const on = waiting && now - this.waitSince > 150;
      this.wait.el.classList.toggle('is-on', on);
      if (!on && !this.wait.p) return;
      if (item !== this.wait.item) Object.assign(this.wait, { item, p: 0, v: 0 });
      const total = (item && item.total) || 0, got = (item && item.got) || 0;
      const want = on ? (total ? got / total : 0) : 0;
      [this.wait.p, this.wait.v] = on ? springStep(this.wait.p, this.wait.v, Math.max(want, this.wait.p), [0.55, 1], dt) : [0, 0];
      put(this.wait.fill, 'transform', `translateX(${((Math.min(this.wait.p, 1) - 1) * 100).toFixed(2)}%)`);
      setText(this.wait.pct, `${String(Math.round(want * 100)).padStart(3, '0')}%`);
      setText(this.wait.mb, total ? `${(got / 1048576).toFixed(1)} / ${(total / 1048576).toFixed(1)} MB` : '');
    }
    paint(F, speed) {
      const fi = clamp(Math.round(F), 0, this.last);
      let k = 0;
      this.videos.forEach((item, i) => { if (item.fromF <= fi) k = i; });
      const item = this.videos[k];
      if (!item) return;
      if (item.clip && item.clip.failed) { item.v.preload = 'auto'; this.useVideo(item, item.v.dataset.src); }
      if (!item.clip) {
        if (this.canvas) this.canvas.classList.remove('is-on');
        this.drive(F / FPS, this.S / FPS);
        return;
      }
      const clip = item.clip, local = Math.min(fi - item.fromF, clip.n - 1), dir = this.S < 0 ? -1 : 1, quick = speed > 5;
      clip.want(local, dir, quick);
      const next = this.videos[k + dir];
      if (next && next.clip && !quick && (dir > 0 ? clip.n - 1 - local : local) < 12) next.clip.want(dir > 0 ? 0 : next.clip.n - 1, dir, false);
      this.videos.forEach((other, i) => { if (other.clip && Math.abs(i - k) > 1) other.clip.drop(); });
      const bm = clip.pick(local);
      if (!bm) return;
      if (!this.canvas) {
        this.canvas = document.createElement('canvas');
        this.canvas.className = 'frames';
        this.canvas.width = clip.w;
        this.canvas.height = clip.h;
        this.ctx = this.canvas.getContext('2d', { alpha: false });
        this.screen.appendChild(this.canvas);
      }
      const fresh = bm !== this.lastBm, on = this.canvas.classList.contains('is-on');
      if (!fresh && this.settled) return;
      if (fresh) this.settle = 0;
      // Fast, each frame is laid over the trail of the ones before; still, the trail fades into the last one.
      const a = !on ? 1 : fresh ? (speed > 2.5 ? clamp(2.5 / speed, 0.3, 1) : 1) : ++this.settle > 8 ? 1 : 0.45;
      this.ctx.globalAlpha = a;
      try { this.ctx.drawImage(bm, 0, 0, this.canvas.width, this.canvas.height); } catch { return; }
      this.lastBm = bm;
      this.settled = a === 1;
      if (!on) {
        this.canvas.classList.add('is-on');
        for (const other of this.videos) other.v.classList.add('is-off');
      }
    }
    // The video elements, where the frames can't be decoded here. The part the moment falls in is shown once it has
    // loaded; the parts before it wait at their ends and those after at their starts. Going forwards the video plays at
    // the playhead's speed, its rate nudged to hold it on the playhead; otherwise it seeks.
    drive(t, tv) {
      let k = 0;
      this.videos.forEach((item, i) => { if (item.from <= t + 1e-6) k = i; });
      if (this.videos[k] && this.videos[k].ready) this.shownVideo = k;
      this.videos.forEach((item, i) => {
        const v = item.v;
        v.classList.toggle('is-off', i !== this.shownVideo);
        if (!item.ready || item.clip) return;
        const end = (v.duration || this.tmax) - 0.5 / FPS;
        const want = i < k ? end : i > k ? 0 : clamp(t - item.from, 0, end);
        const speed = i === k && want < end - 1 / FPS ? tv : 0;
        const playing = !v.paused || item.starting;
        if (!item.noPlay && speed < 6 && speed > (playing ? 0.12 : 0.3)) {
          if (v.seeking) return;
          const drift = want - v.currentTime;
          if (Math.abs(drift) > 0.4) v.currentTime = want;
          const rate = clamp(speed + drift * 2.5, 0.25, 4);
          if (Math.abs(v.playbackRate - rate) > 0.02) v.playbackRate = rate;
          if (v.paused && !item.starting && !v.ended) {
            item.starting = true;
            v.play().then(() => { item.starting = false; }, (e) => { item.starting = false; if (e?.name !== 'AbortError') item.noPlay = true; });
          }
          return;
        }
        if (!v.paused) v.pause();
        if (!v.seeking && Math.abs(v.currentTime - want) > 0.5 / FPS) v.currentTime = want;
      });
    }
    render(t) {
      const shown = this.chapterOf(Math.max(t - 1e-3, 0));
      if (shown !== this.shown) {
        this.shown = shown;
        this.chapters.forEach((c, k) => c.li.classList.toggle('is-on', k === shown));
        if (this.count) scramble(this.count, `${String(shown + 1).padStart(2, '0')} / ${String(this.n).padStart(2, '0')}`);
      }
      this.chapters.forEach((c, i) => {
        const [a, b] = this.seg(i);
        const fill = i < shown ? 1 : i > shown ? 0 : clamp((t - a) / Math.max(b - a, 1e-3), 0, 1);
        put(c.li, '--cp', fill.toFixed(4));
      });
      for (const roll of this.rolls) {
        let k = 0;
        roll.lines.forEach((l, i) => { if (l.at <= t + 1e-3) k = i; });
        if (k === roll.on) continue;
        roll.on = k;
        roll.lines.forEach((l, i) => {
          l.line.classList.toggle('is-in', i === k);
          l.line.classList.toggle('is-above', i < k);
          l.line.classList.toggle('is-below', i > k);
        });
      }
      if (this.bar) put(this.bar, '--t', (t / this.tmax).toFixed(4));
      setText(this.tc, stamp(t));
      setText(this.frameEl, `F ${String(Math.round(t * FPS)).padStart(3, '0')}`);
      let n = 0;
      while (n < this.log.length && this.log[n][0] <= t + 1e-3) n++;
      if (n !== this.logN) {
        const grew = this.logN >= 0 && n > this.logN;
        this.logN = n;
        this.drawLog(n, grew);
      }
    }
    drawLog(n, grew) {
      if (!this.logEl) return;
      this.logEl.innerHTML = this.log.slice(Math.max(0, n - 3), n)
        .map(([t, k, v]) => `<li><span class="lg-t">${stamp(t)}</span><span class="lg-k">${k}</span><span class="lg-v">${v}</span></li>`).join('');
      const last = this.logEl.lastElementChild;
      if (grew && last) scramble(last.querySelector('.lg-v'));
    }
  }

  const stories = $$('[data-steps]').map((s) => new Story(s));
  // How far the scroll is inside a demo's run, easing in and out over a quarter of the window at each end.
  scroller.demo = (y) => {
    const w = vh() * 0.25;
    let u = 0;
    for (const s of stories) {
      const a = s.start(), b = a + s.run();
      u = Math.max(u, Math.min(sstep(a - w, a, y), 1 - sstep(b, b + w, y)));
    }
    return u;
  };

  // ------------------------------------------------------------ the comparison
  const compareEl = $('[data-pan]');
  const compare = compareEl && {
    pan: 0,
    strips: $$('.long-strip', compareEl),
    travels: null,
    frame(dt, y) {
      const h = vh(), b = boxOf(compareEl), top = b.top - y;
      const target = clamp((y - b.top + h * 0.1) / (h * PAN), 0, 1);
      this.pan = top < h && top + b.h > 0 ? this.pan + (target - this.pan) * (1 - Math.exp(-dt * 5)) : target;
      this.strips.forEach((s, i) => {
        put(s, 'transform', `translate3d(0, ${(-this.travelOf(s, i) * smooth(this.pan)).toFixed(2)}px, 0)`);
      });
    },
    // How far each long image runs past its window, measured with the rest of the layout.
    travelOf(s, i) {
      if (!this.travels || this.measured !== boxOf(compareEl)) {
        this.measured = boxOf(compareEl);
        this.travels = this.strips.map((q) => Math.max(q.offsetHeight - q.parentElement.clientHeight, 0));
      }
      return this.travels[i];
    },
  };

  // ------------------------------------------------------------ sizes
  const heroEl = $('main > .hero');
  const sheets = $$('.sheet');
  // A demo's section is long enough for the whole demo to play while it is pinned, and a little more.
  function size() {
    const h = vh();
    const tail = (section) => (section.nextElementSibling && section.nextElementSibling.classList.contains('sheet') ? h : 0);
    if (heroEl) heroEl.style.height = `${h + Math.round(h * HERO) + tail(heroEl)}px`;
    for (const s of stories) s.section.style.height = `${h + Math.round(s.run() + h * HOLD) + tail(s.section)}px`;
    if (compareEl) compareEl.style.height = `${h + Math.round(h * PAN) + tail(compareEl)}px`;
    for (const sheet of sheets) sheet.style.marginTop = `${-h}px`;
  }
  size();
  remeasure();

  const under = sheets.map((sheet) => {
    const prev = sheet.previousElementSibling;
    return prev && prev.querySelector(':scope > .pin');
  });
  function renderSheets() {
    const h = vh();
    sheets.forEach((sheet, i) => {
      const arrive = clamp(1 - (docTop(sheet) - scrollY) / h, 0, 1);
      put(sheet, '--arrive', arrive.toFixed(4));
      const pin = under[i];
      if (!pin) return;
      const u = smooth(arrive);
      put(pin, '--under', u.toFixed(4));
      put(pin, 'transform', u > 0 ? `scale(${(1 - u * 0.07).toFixed(4)}) translateY(${(-u * 3).toFixed(3)}vh)` : '');
    });
  }

  // ------------------------------------------------------------ hero
  const heroFrame = $('.hero-frame');
  const heroTitle = $('.hero-title');
  const heroRest = $('[data-hero-rest]');
  const heroInner = $('[data-hero]');
  const heroPin = heroEl && $(':scope > .pin', heroEl);
  const dialG = $('[data-dial]');
  const finder = $('.finder');
  const aim = { x: 0, y: 0, tx: 0, ty: 0 };
  let heroScale = 1;
  if (heroEl) heroEl.addEventListener('pointermove', (e) => {
    aim.tx = (e.clientX / innerWidth - 0.5) * 2;
    aim.ty = (e.clientY / vh() - 0.5) * 2;
  });

  // The title fills the width it has, on one line, and no more than a sixth of the height.
  function fitHero() {
    if (!heroFrame || !heroTitle || !heroInner) return;
    heroFrame.style.fontSize = '100px';
    const range = document.createRange();
    range.selectNodeContents(heroTitle);
    const w = range.getBoundingClientRect().width;
    const cs = getComputedStyle(heroInner);
    const avail = Math.min(heroInner.clientWidth - parseFloat(cs.paddingLeft) - parseFloat(cs.paddingRight), 1500) * 0.94;
    const F = Math.max(Math.min(avail / (w / 100 + 0.4), vh() * 0.16), 36);
    heroFrame.style.fontSize = `${F.toFixed(1)}px`;
  }

  // A pinned page never runs past the window: a column taller than its room is scaled down to fit. A chapter's text
  // opens to its own height, so while one closes and the next opens the two never add up to more than the taller,
  // and the column is measured with each chapter open in turn.
  function fitColumns() {
    for (const col of $$('[data-fitcol]')) {
      col.style.transform = '';
      const items = $$('.chapters li', col);
      for (const li of items) { const p = $('p', li); if (p) p.style.setProperty('--h', `${p.scrollHeight}px`); }
      if (innerWidth <= 900) continue;
      let need = col.offsetHeight;
      if (items.length) {
        const was = items.map((li) => li.classList.contains('is-on'));
        col.classList.add('is-measure');
        for (const li of items) {
          for (const o of items) o.classList.toggle('is-on', o === li);
          need = Math.max(need, col.offsetHeight);
        }
        items.forEach((li, k) => li.classList.toggle('is-on', was[k]));
        void col.offsetHeight;
        col.classList.remove('is-measure');
      }
      const room = col.parentElement.clientHeight;
      if (need > room && need > 0) col.style.transform = `scale(${(room / need).toFixed(4)})`;
    }
    if (heroInner && heroPin) {
      heroInner.style.transform = '';
      const cs = getComputedStyle(heroPin);
      const room = heroPin.clientHeight - parseFloat(cs.paddingTop) - parseFloat(cs.paddingBottom) - 16;
      const need = heroInner.offsetHeight;
      heroScale = need > room && need > 0 ? room / need : 1;
      if (heroScale < 1) heroInner.style.transform = `scale(${heroScale.toFixed(4)})`;
    }
  }

  function renderHero(dt, y) {
    if (!heroEl) return;
    const h = vh();
    if (y > h * (HERO + 1.1)) return;
    const hp = clamp(y / (h * HERO), 0, 1);
    const k = 1 - Math.exp(-dt * 5);
    aim.x += (aim.tx - aim.x) * k;
    aim.y += (aim.ty - aim.y) * k;
    if (heroRest) {
      put(heroRest, 'transform', hp ? `translate3d(0, ${(-hp * 44).toFixed(2)}px, 0)` : '');
      put(heroRest, 'opacity', hp ? (1 - hp * 0.6).toFixed(3) : '');
    }
    if (dialG) put(dialG, 'transform', `rotate(${(y * 0.035).toFixed(2)}deg)`);
    if (typeof Sensor !== 'undefined') Sensor.setFade(1 - hp * 0.5);
    if (reduce || introActive) return;
    if (finder) put(finder, 'transform', `translate3d(${(aim.x * -7).toFixed(2)}px, ${(aim.y * -7 - hp * 40).toFixed(2)}px, 0)`);
  }

  // ------------------------------------------------------------ the rail
  // The chapters' names sit beside the ruler: the ones passed small at the top, the current one large below them,
  // the ones ahead at the bottom. As a section slides in, its name is pulled out of the list at the bottom, last
  // letter first, runs up the ruler as a line of letters, and turns into place under the current name. Once it has
  // landed, the current name joins the ones passed and the new one takes its place. The hero's title makes the same
  // trip from the middle of the page. All of it is tied to the scroll, so it runs backwards too.
  const rail = $('[data-rail]');
  const strip = rail && $('[data-strip]', rail);
  const mark = rail && $('[data-mark]', rail);
  const pctEl = rail && $('[data-pct]', rail);
  const scaleEl = rail && $('[data-scale]', rail);
  const ixRoot = rail && $('[data-index]', rail);
  const flightEl = $('[data-flight]');
  const IX_SMALL = 12.5, GAP_S = 5, GAP_B = 10;
  let indexOn = false, pxp = 90, railCur = -2, layoutNow = [];
  // The ruler reads the page with each demo's run shortened, so a long demo doesn't take most of the percentages and
  // the rest of the page can still be reached exactly. `ys` are scroll positions, `qs` the lengths the ruler counts.
  const railMap = { ys: [0, 0], qs: [0, 0], total: 0 };
  const railOf = (y) => (railMap.total > 0 ? interp(railMap.ys, railMap.qs, y) / railMap.total : 0);
  const scrollOf = (p) => interp(railMap.qs, railMap.ys, p * railMap.total);
  function measureMap() {
    const h = vh(), max = maxY();
    const ys = [0], qs = [0];
    const add = (y, q) => { ys.push(y); qs.push(qs[qs.length - 1] + q); };
    for (const s of stories) {
      const a = clamp(s.start(), ys[ys.length - 1], max), b = clamp(a + s.run(), a, max);
      add(a, a - ys[ys.length - 1]);
      add(b, h * 2 * Math.log(1 + (b - a) / (h * 2)));
    }
    add(max, max - ys[ys.length - 1]);
    Object.assign(railMap, { ys, qs, total: qs[qs.length - 1] });
  }
  const geo = { xr: 0, xp: 0, y0: 0 };

  const chapters = rail && ixRoot && flightEl ? $$('main > [data-chapter]').map((sec) => {
    const hero = sec.classList.contains('hero');
    const src = hero ? $('[data-chapter-src]', sec) : null;
    const srcLetters = src ? splitLetters(src) : [];
    const item = document.createElement('div');
    const base = hero ? 'ix ix-serif' : 'ix';
    item.className = base;
    if (src) item.innerHTML = src.innerHTML;
    else item.innerHTML = sec.dataset.chapter.split(/\s+/).map((w) => [...w].map((ch) => `<span class="lt">${ch}</span>`).join('')).join(' ');
    ixRoot.appendChild(item);
    const letters = $$('.lt', item);
    const fl = letters.map((l) => {
      const f = document.createElement('span');
      f.className = `fl${hero ? ' fl-serif' : ''}${l.closest('em') ? ' fl-it' : ''}`;
      f.textContent = l.textContent;
      flightEl.appendChild(f);
      return f;
    });
    const c = {
      sec, hero, src, srcLetters, item, base, letters, fl, u: 0, q: 0, y: { x: 0, v: 0 }, s: { x: 1, v: 0 }, o: 0, placed: false, flying: false,
      f: 28, sm: 0.5, w: 0, offs: [], box: [],
      jx: letters.map((_, k) => Math.sin(k * 12.9898 + 1.3) * 70),
      jy: letters.map((_, k) => Math.cos(k * 78.233 + 0.7) * 50 - 30),
      rot: letters.map((_, k) => Math.sin(k * 4.1 + 1) * 26),
    };
    item.addEventListener('click', () => scroller.to(c.hero ? 0 : docTop(c.sec)));
    return c;
  }) : [];

  // Where every name rests with chapter `cur` current, and the slot each name ahead lands in.
  function railLayout(cur) {
    const out = [];
    let y = geo.y0;
    for (let i = 0; i < cur; i++) { const c = chapters[i]; out[i] = { y, s: c.sm, o: 0.42, st: 'is-past' }; y += c.f * c.sm + GAP_S; }
    let slot = geo.y0;
    if (cur >= 0) { const yc = y + (cur > 0 ? 8 : 0); out[cur] = { y: yc, s: 1, o: 1, st: 'is-cur' }; slot = yc + chapters[cur].f + GAP_B; }
    let b = vh() - 22;
    for (let i = chapters.length - 1; i > cur; i--) {
      const c = chapters[i];
      if (c.hero) { out[i] = { y: geo.y0, s: 1, o: 0, st: 'is-hidden' }; continue; }
      b -= c.f * c.sm;
      out[i] = { y: b, s: c.sm, o: 0.55, st: 'is-next' };
      b -= GAP_S;
    }
    for (let i = cur + 1; i < chapters.length; i++) { out[i].slot = slot; slot += chapters[i].f + GAP_B; }
    return out;
  }

  function measureRail() {
    if (!rail) return;
    measureMap();
    // On a short page the ticks close up until the ruler moves no faster than the page, and thin out to stay legible.
    const travel = vh() - 48 - NAV_H;
    pxp = Math.max(Math.round(vh() * 0.1), 40);
    if (railMap.total > 0) pxp = Math.max(Math.min(pxp, (railMap.total + travel) / 100), 2);
    const minor = [1, 2, 5, 10].find((m) => m * pxp >= 6) || 25;
    const label = [5, 10, 20, 25, 50, 100].find((l) => l % minor === 0 && l * pxp >= 34) || 100;
    let s = '';
    for (let i = 0; i <= 100; i += minor) {
      const top = (i * pxp).toFixed(2);
      s += `<i class="tk${i % label ? '' : ' mj'}" style="top:${top}px"></i>`;
      if (i % label === 0) s += `<b class="tn" style="top:${top}px">${i}</b>`;
    }
    strip.innerHTML = s;
    indexOn = chapters.length > 0 && innerWidth >= 1100 && fine && !reduce;
    html.classList.toggle('has-index', indexOn);
    railCur = -2;
    for (const c of chapters) { c.sec.style.removeProperty('--ixt'); c.sec.style.removeProperty('--ixb'); }
    if (!indexOn) {
      if (heroFrame) heroFrame.classList.remove('is-flown');
      return;
    }
    const W = html.clientWidth, rw = scaleEl.offsetWidth;
    Object.assign(geo, { xr: W - rw - 16, xp: W - rw / 2 - 6, y0: NAV_H + 16 });
    for (const c of chapters) {
      c.item.style.transform = 'none';
      const ir = c.item.getBoundingClientRect();
      c.f = parseFloat(getComputedStyle(c.item).fontSize);
      c.sm = (c.hero ? IX_SMALL * 1.15 : IX_SMALL) / c.f;
      c.w = ir.width;
      c.offs = c.letters.map((l) => { const r = l.getBoundingClientRect(); return r.left + r.width / 2 - ir.left; });
      for (const f of c.fl) { f.style.fontSize = `${c.f}px`; f.style.transform = 'none'; }
      c.box = c.fl.map((f) => { const r = f.getBoundingClientRect(); return [r.width, r.height]; });
      for (const f of c.fl) { f.style.transform = ''; written.delete(f); }
      written.delete(c.item);
      c.placed = false;
    }
    chapters.forEach((c, i) => {
      const L = railLayout(i);
      let bottom = vh();
      for (let j = i + 1; j < chapters.length; j++) bottom = Math.min(bottom, L[j].y);
      c.sec.style.setProperty('--ixt', `${Math.round(L[i].y + c.f)}px`);
      c.sec.style.setProperty('--ixb', `${Math.round(vh() - bottom)}px`);
    });
  }

  // How far a name has come. `u` takes it out of the list at the bottom and parks it on the ruler while the section
  // before is still on screen; `q` takes it from the ruler into place as its own section slides in. The hero's title
  // has no list to leave and flies straight to its place.
  function progress(c, h, y, end) {
    if (c.hero) {
      c.u = 0;
      c.q = introActive ? 0 : clamp(y / (h * HERO_FLY), 0, 1);
    } else {
      const top = docTop(c.sec) - y;
      c.u = clamp((h * 1.78 - top) / (h * 0.35), 0, 1);
      c.q = clamp((h * 0.98 - top) / (h * 0.78), 0, 1);
    }
    if (c.q > 0) c.q = Math.max(c.q, end);
    if (c.u > 0) c.u = c.q > 0 ? 1 : Math.max(c.u, end);
  }

  // The way a name travels: along its own line, a quarter turn into the ruler, up the ruler, and a hook that turns
  // it to read along its slot. Sampled into a polyline so a letter can be placed by distance along it.
  function makePath(aL, aR, ay, dL, dR, dy) {
    const pts = [[aL, ay], [aR, ay]];
    const xv = Math.max(geo.xp, aR + 24), r = xv - aR;
    for (let k = 1; k <= 12; k++) {
      const t = (k / 12) * Math.PI / 2;
      pts.push([aR + r * Math.sin(t), ay - r + r * Math.cos(t)]);
    }
    const yV = ay - r;
    const D = clamp((yV - dy) * 0.3, 50, 110);
    const yh = Math.min(yV, dy + D);
    if (yh < yV - 1) pts.push([xv, yh]);
    const P = [[xv, yh], [xv, yh - D * 0.75], [dL - D * 0.6, dy], [dL, dy]];
    for (let k = 1; k <= 40; k++) {
      const t = k / 40, u = 1 - t;
      const a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
      pts.push([a * P[0][0] + b * P[1][0] + c * P[2][0] + d * P[3][0], a * P[0][1] + b * P[1][1] + c * P[2][1] + d * P[3][1]]);
    }
    pts.push([dR, dy]);
    const len = [0];
    for (let k = 1; k < pts.length; k++) len.push(len[k - 1] + Math.hypot(pts[k][0] - pts[k - 1][0], pts[k][1] - pts[k - 1][1]));
    return { pts, len, total: len[len.length - 1], sV: len[13], yV, yh };
  }

  function pathAt(P, s) {
    s = clamp(s, 0, P.total);
    let lo = 0, hi = P.len.length - 1;
    while (hi - lo > 1) {
      const m = (lo + hi) >> 1;
      if (P.len[m] <= s) lo = m; else hi = m;
    }
    const a = P.pts[lo], b = P.pts[hi];
    const u = (s - P.len[lo]) / (P.len[hi] - P.len[lo] || 1);
    return [a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, Math.atan2(b[1] - a[1], b[0] - a[0]) * 180 / Math.PI];
  }

  function renderRail(dt, y) {
    if (!rail) return;
    const h = vh(), max = maxY();
    const p = max > 0 ? clamp(railOf(y), 0, 1) : 0;
    const my = NAV_H + 24 + p * (h - 48 - NAV_H);
    const end = clamp(1 - (max - y) / (h * 0.3), 0, 1);
    let cur = -1, heroRects = null, heroSize = 0;
    if (indexOn) {
      chapters.forEach((c, i) => {
        progress(c, h, y, end);
        if (c.q >= 1) cur = i;
      });
      // The title's letters are read before anything on the page is written this frame.
      const c0 = chapters[0];
      if (c0 && c0.hero && cur < 0 && (c0.u > 0 || c0.q > 0)) {
        heroRects = c0.srcLetters.map((l) => l.getBoundingClientRect());
        heroSize = parseFloat(getComputedStyle(c0.src).fontSize);
      }
    }
    put(mark, 'transform', `translate3d(0, ${my.toFixed(2)}px, 0)`);
    put(strip, 'transform', `translate3d(0, ${(my - NAV_H - p * 100 * pxp).toFixed(2)}px, 0)`);
    setText(pctEl, `${String(Math.round(p * 100)).padStart(3, '0')}%`);
    if (!indexOn) return;

    if (cur !== railCur) {
      railCur = cur;
      layoutNow = railLayout(cur);
      chapters.forEach((c, i) => { c.item.className = `${c.base} ${layoutNow[i].st}`; });
    }

    const fade = 1 - Math.exp(-dt * 8);
    const away = (c, i) => i > cur && (c.u > 0 || c.q > 0);
    chapters.forEach((c, i) => {
      const L = layoutNow[i];
      const off = away(c, i);
      const ty = off ? L.slot : L.y, ts = off ? 1 : L.s;
      if (!c.placed || (i > cur && !off)) { c.y.x = ty; c.s.x = ts; c.y.v = c.s.v = 0; c.placed = true; }
      else {
        [c.y.x, c.y.v] = springStep(c.y.x, c.y.v, ty, [0.5, 0.92], dt);
        [c.s.x, c.s.v] = springStep(c.s.x, c.s.v, ts, [0.5, 0.92], dt);
      }
      const to = off ? 0 : L.o;
      c.o = i >= cur ? to : c.o + (to - c.o) * fade;
      put(c.item, 'transform', `translate3d(0, ${c.y.x.toFixed(2)}px, 0) scale(${c.s.x.toFixed(4)})`);
      put(c.item, 'opacity', c.o.toFixed(3));
    });

    chapters.forEach((c, i) => {
      if (!away(c, i)) {
        if (c.flying) { c.flying = false; for (const f of c.fl) put(f, 'opacity', '0'); }
        return;
      }
      c.flying = true;
      const n = c.fl.length;
      const spread = n > 1 ? Math.min(0.5, 0.04 * n) : 0;
      const stagger = (v, k) => easeIO(clamp((v - ((n - 1 - k) / Math.max(n - 1, 1)) * spread) / (1 - spread), 0, 1));
      const sd = c.s.x, dL = geo.xr - c.w * sd, dy = c.y.x + (c.f * sd) / 2;
      const place = (f, k, x, yy, ang, g, a) => {
        const [bw, bh] = c.box[k];
        put(f, 'transform', `translate3d(${(x - bw / 2).toFixed(2)}px, ${(yy - bh / 2).toFixed(2)}px, 0) rotate(${ang.toFixed(2)}deg) scale(${g.toFixed(4)})`);
        put(f, 'opacity', a);
      };

      // The title leaves the page without the rail's dark halo and gathers it on the way, so it lands wearing it.
      if (c.hero) {
        if (!heroRects) return;
        const R = heroRects;
        const g0 = (heroSize * heroScale) / c.f;
        c.fl.forEach((f, k) => {
          const e = stagger(c.q, k);
          put(f, '--glow', sstep(0.1, 0.9, e).toFixed(3));
          const sx = R[k].left + R[k].width / 2, sy = R[k].top + R[k].height / 2;
          const dx = dL + c.offs[k] * sd;
          const cx = lerp(sx, dx, 0.72) + c.jx[k], cy = lerp(sy, dy, 0.2) + c.jy[k];
          const u = 1 - e;
          place(f, k, u * u * sx + 2 * u * e * cx + e * e * dx, u * u * sy + 2 * u * e * cy + e * e * dy,
            Math.sin(Math.PI * e) * c.rot[k], lerp(g0, sd, sstep(0, 0.55, e)), '1');
        });
        return;
      }

      // Parked on the ruler, the name reads upward just below the scroll mark and rides along with it.
      const L = layoutNow[i];
      const aR = geo.xr, aL = aR - c.w * c.sm, ay = L.y + (c.f * c.sm) / 2;
      const P = makePath(aL, aR, ay, dL, geo.xr, dy);
      const g1 = (IX_SMALL * 1.3) / c.f, run = c.w * g1;
      const park = Math.min(Math.max(my + 24, P.yh + 8), P.yV - 8 - run);
      const s1 = P.sV + (P.yV - park - run);
      const s2 = P.total - c.w * sd;
      c.fl.forEach((f, k) => {
        const on = s1 + c.offs[k] * g1;
        let s, g, a;
        if (c.q > 0) {
          const e = stagger(c.q, k);
          s = lerp(on, s2 + c.offs[k] * sd, e); g = lerp(g1, sd, sstep(0, 0.5, e)); a = lerp(0.6, 1, e);
        } else {
          const e = stagger(c.u, k);
          s = lerp(c.offs[k] * c.sm, on, e); g = lerp(c.sm, g1, e); a = lerp(0.55, 0.6, e);
        }
        const [x, yy, ang] = pathAt(P, s);
        place(f, k, x, yy, ang, g, a.toFixed(3));
      });
    });
    if (heroFrame && chapters[0].hero) heroFrame.classList.toggle('is-flown', chapters[0].q > 0);
  }

  if (scaleEl) scaleEl.addEventListener('pointerdown', (e) => {
    if (e.button !== 0 || introActive) return;
    e.preventDefault();
    scaleEl.setPointerCapture(e.pointerId);
    const go = (ev) => {
      const top = NAV_H + 24, bottom = vh() - 24;
      scroller.to(scrollOf(clamp((ev.clientY - top) / (bottom - top), 0, 1)), 'drag');
    };
    const end = () => {
      scaleEl.removeEventListener('pointermove', go);
      scaleEl.removeEventListener('pointerup', end);
      scaleEl.removeEventListener('pointercancel', end);
    };
    go(e);
    scaleEl.addEventListener('pointermove', go);
    scaleEl.addEventListener('pointerup', end);
    scaleEl.addEventListener('pointercancel', end);
  });

  // ------------------------------------------------------------ navigation
  $$('[data-menu]').forEach((menu) => {
    const button = $('button', menu);
    const set = (open) => { menu.classList.toggle('is-open', open); button.setAttribute('aria-expanded', String(open)); };
    button.addEventListener('click', (e) => { e.stopPropagation(); set(!menu.classList.contains('is-open')); });
    document.addEventListener('click', (e) => { if (!menu.contains(e.target)) set(false); });
    menu.addEventListener('keydown', (e) => { if (e.key === 'Escape') { set(false); button.focus(); } });
  });

  $$('a[href^="#"]').forEach((a) => a.addEventListener('click', (e) => {
    const target = $(a.getAttribute('href'));
    if (!target) return;
    e.preventDefault();
    if (!introActive) scroller.to(docTop(target));
  }));

  // On the home page the brand in the bar is a PrtScn key: under the pointer its name turns into the key's label, a
  // keycap draws itself around the mark and the label, and pressing it takes a screenshot of the page.
  const brand = heroEl && fine ? $('.nav-brand') : null;
  const brandName = brand && $(':scope > span', brand);
  let sizeBrand = () => {};
  if (brand && brandName) {
    const toLetters = (root, from = 0) => {
      let i = from;
      const walk = (node) => {
        for (const child of [...node.childNodes]) {
          if (child.nodeType === Node.TEXT_NODE) {
            const frag = document.createDocumentFragment();
            for (const c of child.textContent) {
              const s = document.createElement('span');
              s.className = 'bl';
              s.textContent = c;
              s.style.setProperty('--i', i++);
              frag.appendChild(s);
            }
            child.replaceWith(frag);
          } else if (child.nodeType === Node.ELEMENT_NODE) walk(child);
        }
      };
      walk(root);
    };
    brandName.className = 'brand-name';
    toLetters(brandName);
    const words = document.createElement('span');
    words.className = 'brand-words';
    brandName.replaceWith(words);
    const key = document.createElement('span');
    key.className = 'brand-key';
    key.setAttribute('aria-hidden', 'true');
    key.textContent = 'PrtScn';
    toLetters(key);
    words.append(brandName, key);
    const cap = document.createElement('span');
    cap.className = 'brand-cap';
    cap.setAttribute('aria-hidden', 'true');
    cap.innerHTML = '<svg><path pathLength="100"/><path pathLength="100"/></svg>';
    brand.prepend(cap);
    brand.classList.add('is-key');
    brand.setAttribute('aria-label', 'PrtScn: take a screenshot of this page');
    const [rimR, rimL] = $$('path', cap);
    const logo = $(':scope > img', brand);
    // The rim is two strokes from the middle of the bottom edge, one each way round, meeting at the top.
    sizeBrand = () => {
      const b = brand.getBoundingClientRect(), l = logo.getBoundingClientRect();
      if (!l.width || !key.offsetWidth) return;
      const right = words.getBoundingClientRect().left + key.offsetLeft + key.offsetWidth;
      const x = l.left - b.left - 9, W = Math.round(right + 12 - l.left + 9), H = 38, r = 9;
      brand.style.setProperty('--cx', `${x.toFixed(1)}px`);
      brand.style.setProperty('--cw', `${W}px`);
      const m = W / 2;
      rimR.setAttribute('d', `M${m} ${H - 0.75}H${W - r}A${r - 0.75} ${r - 0.75} 0 0 0 ${W - 0.75} ${H - r}V${r}A${r - 0.75} ${r - 0.75} 0 0 0 ${W - r} 0.75H${m}`);
      rimL.setAttribute('d', `M${m} ${H - 0.75}H${r}A${r - 0.75} ${r - 0.75} 0 0 1 0.75 ${H - r}V${r}A${r - 0.75} ${r - 0.75} 0 0 1 ${r} 0.75H${m}`);
    };
    brand.addEventListener('click', (e) => {
      e.preventDefault();
      if (introActive || typeof Capture === 'undefined') return;
      brand.classList.add('is-down');
      setTimeout(() => brand.classList.remove('is-down'), 150);
      Capture.shoot(brand);
    });
  }

  // ------------------------------------------------------------ past the ends
  // At the very top, pulling on down (a finger, or the wheel turned on past the top) draws a key out from under the
  // bar, its rim closing as the pull deepens; once it is whole it fills with cobalt, and letting go reloads the page.
  // At the very bottom the same push upward draws a key up from the foot of the window, and letting go runs the page
  // back to the top. The key's travel is an exponential of the input, so it takes a deliberate pull, and a wheel only
  // counts if its stream began at that end: momentum carried from further along never becomes a pull.
  const PULL = { tile: 44, max: 132, arm: 78, rest: 64, resist: 220, gain: 0.55, lock: 8, press: 450, stream: 300, quiet: 220 };
  const travel = (p) => PULL.max * (1 - Math.exp(-p / PULL.resist));
  const inputFor = (d) => -PULL.resist * Math.log(1 - Math.min(d, PULL.max - 0.5) / PULL.max);
  const easeOut3 = (k) => 1 - Math.pow(1 - k, 3);
  const easeBack = (k) => 1 + 2.2 * Math.pow(k - 1, 3) + 1.2 * Math.pow(k - 1, 2);
  const atEnd = (edge) => (edge === 'top'
    ? scrollY <= 0.5 && (!scroller.on || scroller.target <= 0.5)
    : maxY() > 0 && scrollY >= maxY() - 0.5 && (!scroller.on || scroller.target >= maxY() - 0.5));

  function makePull(edge) {
    const top = edge === 'top';
    const el = document.createElement('div');
    el.className = `pull pull-${edge}`;
    el.setAttribute('aria-hidden', 'true');
    const glyph = top
      ? '<path d="M12.2 5.6A5.2 5.2 0 1 0 13.2 9"/><path d="M12.6 2.4v3.4H9.2"/>'
      : '<path d="M8 13.5V4.5M4 8.2L8 4.2l4 4"/><path d="M3.5 1.8h9"/>';
    el.innerHTML = '<div class="pull-key"><svg class="pull-rim" viewBox="0 0 44 44">' +
      (top
        ? '<path pathLength="100" d="M22 .75H33A10.25 10.25 0 0 1 43.25 11V33A10.25 10.25 0 0 1 33 43.25H22"/><path pathLength="100" d="M22 .75H11A10.25 10.25 0 0 0 .75 11V33A10.25 10.25 0 0 0 11 43.25H22"/>'
        : '<path pathLength="100" d="M22 43.25H33A10.25 10.25 0 0 0 43.25 33V11A10.25 10.25 0 0 0 33 .75H22"/><path pathLength="100" d="M22 43.25H11A10.25 10.25 0 0 1 .75 33V11A10.25 10.25 0 0 1 11 .75H22"/>') +
      `</svg><svg class="pull-glyph" viewBox="0 0 16 16">${glyph}</svg>` +
      '<svg class="pull-spin" viewBox="0 0 44 44"><circle cx="22" cy="22" r="8" pathLength="100"/></svg></div>';
    document.body.appendChild(el);
    const rims = $$('.pull-rim path', el), glyphEl = $('.pull-glyph', el);
    const P = { edge, phase: 'idle', d: 0, armed: false, raf: 0, tween: null };

    P.paint = () => {
      const busy = P.phase === 'busy';
      const q = busy ? 1 : Math.min(1, P.d / PULL.arm);
      const s = 0.7 + 0.3 * (1 - (1 - q) * (1 - q));
      el.classList.toggle('is-on', P.d > 0.5 || busy);
      const y = top ? NAV_H - PULL.tile + P.d : vh() - P.d;
      el.style.transform = `translate3d(-50%, ${y.toFixed(2)}px, 0) scale(${s.toFixed(4)})`;
      el.style.opacity = Math.min(1, P.d / (PULL.tile * 0.55)).toFixed(3);
      const off = (100 - q * 100).toFixed(2);
      for (const r of rims) r.style.strokeDashoffset = off;
      glyphEl.style.opacity = clamp((q - 0.12) / 0.4, 0, 1).toFixed(3);
      glyphEl.style.transform = top
        ? `rotate(${(q * 220 - 220).toFixed(1)}deg)`
        : `translateY(${((1 - Math.min(1, q / 0.6)) * 7).toFixed(2)}px)`;
    };
    P.request = () => {
      if (P.raf) return;
      P.raf = requestAnimationFrame((now) => {
        P.raf = 0;
        if (P.tween) P.tween(now);
        P.paint();
        if (P.tween) P.request();
      });
    };
    P.animate = (to, ms, ease, done) => {
      const from = P.d;
      let t0 = 0;
      P.tween = (now) => {
        t0 = t0 || now;
        const k = Math.min(1, (now - t0) / ms);
        P.d = from + (to - from) * ease(k);
        if (k < 1) return;
        P.tween = null;
        if (done) done();
      };
      P.request();
    };
    P.arm = (on) => {
      if (on === P.armed) return;
      P.armed = on;
      el.classList.toggle('is-armed', on);
      if (on) try { if (navigator.userActivation && navigator.userActivation.hasBeenActive) navigator.vibrate(8); } catch { /* no vibration */ }
    };
    P.begin = () => {
      const input = P.phase === 'settling' ? inputFor(P.d) : 0;
      P.tween = null;
      P.phase = 'pulling';
      return input;
    };
    P.to = (p) => { P.d = travel(Math.max(0, p)); P.arm(P.d >= PULL.arm); P.request(); };
    P.settle = () => {
      P.phase = 'settling';
      P.arm(false);
      P.animate(0, 180 + P.d * 1.2, easeOut3, () => { P.phase = 'idle'; P.d = 0; });
    };
    P.release = (commit) => {
      if (P.phase !== 'pulling') return;
      if (!commit || !P.armed) { P.settle(); return; }
      P.phase = 'busy';
      el.classList.add('is-busy');
      P.animate(PULL.rest, 420, easeBack);
      if (top) { setTimeout(() => location.reload(), 240); return; }
      setTimeout(() => {
        if (scroller.on) scroller.to(0, 'home'); else scrollTo({ top: 0, behavior: 'smooth' });
        el.classList.remove('is-busy');
        P.phase = 'pulling';
        P.settle();
      }, 260);
    };
    return P;
  }

  const pulls = { top: makePull('top'), bottom: makePull('bottom') };
  const pullBusy = () => pulls.top.phase === 'busy' || pulls.bottom.phase === 'busy';

  // Whether a gesture that starts on `target` belongs to the page rather than to a control or a screenshot over it.
  function pullable(target) {
    if (introActive) return false;
    const vv = window.visualViewport;
    if (vv && (vv.scale > 1.01 || vv.offsetTop > 0.5)) return false;
    return !(target instanceof Element && target.closest('input, textarea, select, [contenteditable], .shots, .rail-scale, .nav-drop'));
  }

  const wheel = { last: -Infinity, ok: null, edge: 'top', p: 0, quiet: 0 };
  addEventListener('wheel', (e) => {
    if (pullBusy() || e.ctrlKey || e.shiftKey) return;
    if (e.timeStamp - wheel.last > PULL.stream) wheel.ok = null;
    wheel.last = e.timeStamp;
    // A stream is judged by its first vertical movement: a touchpad often opens with a few events that carry none.
    if (wheel.ok === null) {
      if (!e.deltaY) return;
      wheel.edge = e.deltaY < 0 ? 'top' : 'bottom';
      wheel.ok = Math.abs(e.deltaY) >= Math.abs(e.deltaX) && atEnd(wheel.edge) && pullable(e.target);
    }
    if (!wheel.ok) return;
    const P = pulls[wheel.edge];
    if (!atEnd(wheel.edge)) { wheel.ok = false; P.release(false); return; }
    const unit = e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? vh() : 1;
    const delta = (wheel.edge === 'top' ? -e.deltaY : e.deltaY) * unit * PULL.gain;
    if (P.phase !== 'pulling') {
      if (delta <= 0) return;
      wheel.p = P.begin();
    }
    wheel.p = Math.max(0, wheel.p + delta);
    P.to(wheel.p);
    // A touchpad's momentum trails off in sub-pixel steps; only a real movement keeps the pull held.
    if (Math.abs(e.deltaY) * unit < 2 && wheel.quiet) return;
    clearTimeout(wheel.quiet);
    wheel.quiet = setTimeout(() => {
      wheel.quiet = 0;
      wheel.ok = false;
      P.release(true);
    }, PULL.quiet);
  }, { passive: true });

  let touch = null;
  const findTouch = (list) => { for (const t of list) if (t.identifier === touch.id) return t; return null; };
  document.addEventListener('touchstart', (e) => {
    if (pullBusy()) return;
    if (e.touches.length !== 1) {
      if (touch && touch.edge) pulls[touch.edge].release(false);
      touch = null;
      return;
    }
    if ((!atEnd('top') && !atEnd('bottom')) || !pullable(e.target)) return;
    const t = e.touches[0];
    touch = { id: t.identifier, x: t.clientX, y: t.clientY, at: e.timeStamp, edge: null, base: 0 };
  }, { passive: true });
  document.addEventListener('touchmove', (e) => {
    if (!touch) return;
    const t = findTouch(e.touches);
    if (!t) return;
    const dx = t.clientX - touch.x, dy = t.clientY - touch.y;
    if (!touch.edge) {
      if (Math.abs(dx) < PULL.lock && Math.abs(dy) < PULL.lock) return;
      const edge = dy > 0 ? 'top' : 'bottom';
      const sel = getSelection();
      if (Math.abs(dx) > Math.abs(dy) || e.timeStamp - touch.at > PULL.press || (sel && !sel.isCollapsed) || !atEnd(edge)) { touch = null; return; }
      touch.edge = edge;
      touch.base = pulls[edge].begin();
    }
    const P = pulls[touch.edge];
    if (!atEnd(touch.edge)) { touch = null; P.release(false); return; }
    P.to(touch.base + (touch.edge === 'top' ? dy : -dy));
  }, { passive: true });
  const touchEnd = (e) => {
    if (!touch || !findTouch(e.changedTouches)) return;
    const edge = touch.edge;
    touch = null;
    if (edge) pulls[edge].release(e.type === 'touchend');
  };
  document.addEventListener('touchend', touchEnd, { passive: true });
  document.addEventListener('touchcancel', touchEnd, { passive: true });

  // Near either end the browser's own pull and rubber band are off, so a pull reaches only the key.
  let pullZone = null;
  function renderPullZone(y) {
    const on = y < vh() || y > maxY() - vh();
    if (on !== pullZone) { pullZone = on; html.classList.toggle('pull-zone', on); }
  }

  // ------------------------------------------------------------ the pointer
  // A viewfinder replaces the system cursor. Over text it closes around the word under it, with a caret at the exact
  // point a drag would start from; over a heading it marks the word's cap height and baseline, and the caret becomes
  // an I-beam between them. Labels, keys, and the opening are not text to select and get neither. A drag frames the
  // selection and stays inside its paragraph; nothing is copied until asked. Over a control it closes around the
  // control, over a demo it reads the replica's own coordinates, over a long image the row, and over the ruler the
  // place a drag would take the page to.
  const cursorEl = $('[data-cursor]'), dotEl = $('[data-cursor-dot]'), tagEl = $('[data-cursor-tag]');
  const cursorOn = !!(cursorEl && dotEl && tagEl) && fine;
  const ptr = { x: -100, y: -100, in: false, down: false, from: null, selecting: false, dirty: false, sy: 0 };
  const box = { x: -100, y: -100, w: 26, h: 26, tx: -100, ty: -100, tw: 26, th: 26, mode: 'point', tag: '' };
  const caret = { x: 0, t: 0, b: 0, tx: 0, tt: 0, tb: 0, on: false };
  const guide = { l: 0, r: 0, c: 0, b: 0, tl: 0, tr: 0, tc: 0, tb: 0 };
  const HIT = 'a, button, [data-press], .ix, kbd.k, .shot-clip, .cap';
  const HEADING = 'h1, h2, h3, h4, h5, h6';
  const NOSEL = '.intro, .nav, .rail, .flight, .shots, svg, [data-cursor-tag], .hero-frame.is-flown, .kicker, .tele, .badge, .keystrip, .ch-keys, ' +
    '.hero-press, .tile-head, .tile-vis, .stats dt, .cl-no, .st-no, .doc-no, .long figcaption, .cue, .foot-mark, .pull';
  const BLOCK = 'h1, h2, h3, h4, h5, h6, p, li, dt, dd, figcaption, blockquote, pre, td, th, div, section, article, header, footer';
  let caretEl = null, guideEl = null;
  if (cursorOn) {
    caretEl = document.createElement('div');
    caretEl.className = 'cursor-caret';
    guideEl = document.createElement('div');
    guideEl.className = 'cursor-guide';
    guideEl.innerHTML = '<i class="g-cap"></i><i class="g-base"></i>';
    for (const e of [guideEl, caretEl]) { e.setAttribute('aria-hidden', 'true'); document.body.appendChild(e); }
  }

  const grow = (r, dx, dy = dx) => ({ left: r.left - dx, top: r.top - dy, width: r.width + dx * 2, height: r.height + dy * 2 });
  const union = (rs) => {
    const l = Math.min(...rs.map((r) => r.left)), t = Math.min(...rs.map((r) => r.top));
    const r = Math.max(...rs.map((q) => q.right)), b = Math.max(...rs.map((q) => q.bottom));
    return { left: l, top: t, right: r, bottom: b, width: r - l, height: b - t };
  };

  function caretAt(x, y) {
    if (document.caretPositionFromPoint) {
      const p = document.caretPositionFromPoint(x, y);
      return p ? [p.offsetNode, p.offset] : null;
    }
    if (document.caretRangeFromPoint) {
      const r = document.caretRangeFromPoint(x, y);
      return r ? [r.startContainer, r.startOffset] : null;
    }
    return null;
  }

  const probe = document.createRange();
  function charRect(node, a, b, y) {
    if (a < 0 || b > node.textContent.length) return null;
    probe.setStart(node, a);
    probe.setEnd(node, b);
    for (const q of probe.getClientRects()) if (q.width > 0 && y >= q.top - 6 && y <= q.bottom + 6) return q;
    return null;
  }

  // The word under the pointer and the caret position in it: before the character the pointer is on, or after the
  // last one.
  function textAt(x, y) {
    if (introActive) return null;
    const hit = caretAt(x, y);
    if (!hit || !hit[0] || hit[0].nodeType !== Node.TEXT_NODE) return null;
    const [node, offset] = hit;
    const parent = node.parentElement;
    if (!parent || parent.closest(NOSEL)) return null;
    let word = null;
    if (parent.classList.contains('lt')) {
      const run = [parent];
      for (let s = parent.previousSibling; s && s.nodeType === 1 && s.classList.contains('lt'); s = s.previousSibling) run.unshift(s);
      for (let s = parent.nextSibling; s && s.nodeType === 1 && s.classList.contains('lt'); s = s.nextSibling) run.push(s);
      word = union(run.map((e) => e.getBoundingClientRect()));
    } else {
      const t = node.textContent;
      let i = Math.min(offset, t.length - 1);
      if (i < 0) return null;
      if (/\s/.test(t[i]) && i > 0 && !/\s/.test(t[i - 1])) i--;
      if (/\s/.test(t[i])) return null;
      let a = i, b = i + 1;
      while (a > 0 && !/\s/.test(t[a - 1])) a--;
      while (b < t.length && !/\s/.test(t[b])) b++;
      word = charRect(node, a, b, y);
    }
    if (!word || word.width < 1) return null;
    if (x < word.left - 6 || x > word.right + 6 || y < word.top - 6 || y > word.bottom + 6) return null;
    let at = charRect(node, offset, offset + 1, y), cx = at && at.left;
    if (!at) { at = charRect(node, offset - 1, offset, y); cx = at && at.right; }
    if (!at) return null;
    return { parent, word, cx: clamp(cx, word.left, word.right), top: at.top, bottom: at.bottom };
  }

  let measureCtx = null;
  const metrics = new Map();
  if (document.fonts) document.fonts.addEventListener('loadingdone', () => metrics.clear());
  function metricsOf(el) {
    const cs = getComputedStyle(el);
    const font = `${cs.fontStyle} ${cs.fontWeight} ${cs.fontSize} ${cs.fontFamily}`;
    let m = metrics.get(font);
    if (!m) {
      measureCtx = measureCtx || document.createElement('canvas').getContext('2d');
      measureCtx.font = font;
      const q = measureCtx.measureText('H'), size = parseFloat(cs.fontSize);
      m = { asc: q.fontBoundingBoxAscent || size * 0.9, desc: q.fontBoundingBoxDescent || size * 0.22, cap: q.actualBoundingBoxAscent || size * 0.7 };
      metrics.set(font, m);
    }
    return m;
  }

  // A drag selects within the paragraph it starts in.
  let selBlock = null;
  function release() {
    if (selBlock) selBlock.classList.remove('sel-block');
    html.classList.remove('is-dragsel');
    selBlock = null;
  }
  function holdSelection() {
    if (!selBlock || !ptr.down) return;
    const sel = getSelection();
    if (!sel || !sel.rangeCount || !sel.anchorNode || !sel.focusNode) return;
    try {
      probe.selectNodeContents(selBlock);
      if (probe.comparePoint(sel.anchorNode, sel.anchorOffset) !== 0) return;
      const side = probe.comparePoint(sel.focusNode, sel.focusOffset);
      if (side < 0) sel.setBaseAndExtent(sel.anchorNode, sel.anchorOffset, probe.startContainer, probe.startOffset);
      else if (side > 0) sel.setBaseAndExtent(sel.anchorNode, sel.anchorOffset, probe.endContainer, probe.endOffset);
    } catch { /* the selection has moved on */ }
  }

  function target() {
    const { x, y } = ptr;
    let mode = 'point', r = null, tag = '', bar = null;
    const sel = getSelection();
    if (ptr.selecting && sel && !sel.isCollapsed && sel.rangeCount) {
      const sr = sel.getRangeAt(0).getBoundingClientRect();
      if (sr.width > 0) { mode = 'select'; r = grow(sr, 6, 4); }
    }
    if (mode === 'point') {
      const el = document.elementFromPoint(x, y);
      const scale = el && el.closest('.rail-scale');
      const hit = el && !scale && el.closest(HIT);
      const frame = el && !scale && !hit && el.closest('.screen, .long-strip');
      if (scale) {
        const sr = scale.getBoundingClientRect();
        mode = 'ruler';
        r = { left: sr.left - 10, top: y - 5, width: sr.width + 10, height: 10 };
        const top = NAV_H + 24, bottom = vh() - 24;
        tag = `${String(Math.round(clamp((y - top) / (bottom - top), 0, 1) * 100)).padStart(3, '0')}%`;
      } else if (hit) {
        mode = 'hit';
        // Over the screenshot's region bar it closes around the one button under it, and follows the bar as it moves.
        const button = hit.classList.contains('cap') && typeof Capture !== 'undefined' ? Capture.barButtonAt(x, y) : null;
        box.live = !!button || hit.classList.contains('shot-clip');
        r = button ? grow(button, 2) : grow((hit.classList.contains('is-key') && hit.querySelector('.brand-cap') || hit).getBoundingClientRect(), 6);
      } else if (frame) {
        const fr = frame.getBoundingClientRect();
        mode = 'screen';
        if (frame.classList.contains('long-strip')) tag = `Row ${Math.round(((y - fr.top) / fr.height) * Number(frame.dataset.rows || 0))}`;
        else {
          const [w, hh] = (frame.dataset.size || '1280 800').split(' ').map(Number);
          tag = `${Math.round(((x - fr.left) / fr.width) * w)}, ${Math.round(((y - fr.top) / fr.height) * hh)}`;
        }
      } else if (el) {
        const w = textAt(x, y);
        if (w && w.parent.closest(HEADING)) {
          mode = 'type';
          const m = metricsOf(w.parent), k = (w.bottom - w.top) / (m.asc + m.desc);
          const base = w.top + m.asc * k, cap = base - m.cap * k, pad = (base - cap) * 0.16;
          bar = [w.cx, cap - pad, base + pad];
          if (box.mode !== 'type') Object.assign(guide, { l: w.cx, r: w.cx, c: cap, b: base });
          Object.assign(guide, { tl: w.word.left, tr: w.word.right, tc: cap, tb: base });
          r = { left: w.cx - 6, top: cap, width: 12, height: base - cap };
        } else if (w) {
          mode = 'word';
          r = grow(w.word, 5, 3);
          const inset = (w.bottom - w.top) * 0.12;
          bar = [w.cx, w.top + inset, w.bottom - inset];
        }
      }
    }
    if (bar) {
      if (!caret.on) Object.assign(caret, { x: bar[0], t: bar[1], b: bar[2] });
      Object.assign(caret, { tx: bar[0], tt: bar[1], tb: bar[2], on: true });
    } else caret.on = false;
    box.mode = mode;
    box.tag = tag;
    if (r) Object.assign(box, { tx: r.left, ty: r.top, tw: r.width, th: r.height });
    else {
      const s = mode === 'screen' ? 34 : 26;
      Object.assign(box, { tx: x - s / 2, ty: y - s / 2, tw: s, th: s });
    }
  }

  if (cursorOn) {
    html.classList.add('has-cursor');
    addEventListener('pointermove', (e) => {
      if (e.pointerType !== 'mouse') return;
      ptr.x = e.clientX; ptr.y = e.clientY; ptr.dirty = true;
      if (!ptr.in) {
        ptr.in = true;
        Object.assign(box, { x: ptr.x - 13, y: ptr.y - 13, w: 26, h: 26 });
      }
      if (ptr.down && ptr.from && !ptr.selecting && Math.hypot(ptr.x - ptr.from[0], ptr.y - ptr.from[1]) > 5) ptr.selecting = true;
    }, { passive: true });
    addEventListener('pointerdown', (e) => {
      if (e.pointerType !== 'mouse' || e.button !== 0) return;
      ptr.down = true; ptr.dirty = true;
      const t = e.target;
      const text = !introActive && !!(t && t.closest && !t.closest(`${HIT}, .rail-scale, ${NOSEL}`));
      ptr.from = text ? [e.clientX, e.clientY] : null;
      release();
      // A press anywhere, even where nothing can be selected, lets go of the selection; Shift extends it instead.
      const sel = getSelection();
      if (sel && !sel.isCollapsed && !e.shiftKey) sel.removeAllRanges();
      if (!text) return;
      const at = e.shiftKey && sel && sel.anchorNode ? [sel.anchorNode] : caretAt(e.clientX, e.clientY);
      const node = at && at[0];
      const from = node && (node.nodeType === Node.ELEMENT_NODE ? node : node.parentElement);
      selBlock = from && from !== document.body && from !== html ? from.closest(BLOCK) : null;
      if (selBlock) {
        selBlock.classList.add('sel-block');
        html.classList.add('is-dragsel');
      }
    }, true);
    const lift = (e) => {
      if (e.pointerType !== 'mouse') return;
      holdSelection();
      Object.assign(ptr, { down: false, from: null, selecting: false, dirty: true });
      release();
    };
    addEventListener('pointerup', lift, true);
    addEventListener('pointercancel', lift, true);
    document.addEventListener('selectionchange', holdSelection);
    html.addEventListener('mouseleave', () => { ptr.in = false; });
  }

  // What lies under the pointer is looked up at the start of a frame, while the layout is still the last one drawn.
  function probeCursor() {
    if (!cursorOn) return;
    if (ptr.in && (ptr.dirty || ptr.sy !== scrollY || ptr.selecting || box.live)) {
      ptr.dirty = false;
      box.live = false;
      ptr.sy = scrollY;
      target();
    }
    // The tag is set in a monospaced face, so its size changes only with its length.
    if (box.tag && box.tag.length !== box.sized) {
      box.sized = box.tag.length;
      setText(tagEl, box.tag);
      box.tagW = tagEl.offsetWidth;
      box.tagH = tagEl.offsetHeight;
    }
  }

  function renderCursor(dt) {
    if (!cursorOn) return;
    const k = reduce ? 1 : 1 - Math.exp(-dt * (box.mode === 'point' || box.mode === 'screen' ? 32 : 20));
    box.x += (box.tx - box.x) * k; box.y += (box.ty - box.y) * k;
    box.w += (box.tw - box.w) * k; box.h += (box.th - box.h) * k;
    const pinch = ptr.down && box.mode !== 'select' ? Math.min(box.w, box.h) * 0.12 : 0;
    put(cursorEl, 'transform', `translate3d(${(box.x + pinch).toFixed(2)}px, ${(box.y + pinch).toFixed(2)}px, 0)`);
    put(cursorEl, 'width', `${Math.max(box.w - pinch * 2, 6).toFixed(2)}px`);
    put(cursorEl, 'height', `${Math.max(box.h - pinch * 2, 6).toFixed(2)}px`);
    cursorEl.classList.toggle('is-hit', box.mode === 'hit' || box.mode === 'select');
    cursorEl.classList.toggle('on', ptr.in && box.mode !== 'type');
    const kc = reduce ? 1 : 1 - Math.exp(-dt * 40), kg = reduce ? 1 : 1 - Math.exp(-dt * 14);
    caret.x += (caret.tx - caret.x) * kc; caret.t += (caret.tt - caret.t) * kc; caret.b += (caret.tb - caret.b) * kc;
    put(caretEl, 'transform', `translate3d(${caret.x.toFixed(2)}px, ${caret.t.toFixed(2)}px, 0)`);
    put(caretEl, 'height', `${Math.max(caret.b - caret.t, 2).toFixed(2)}px`);
    caretEl.classList.toggle('on', ptr.in && caret.on);
    caretEl.classList.toggle('is-type', box.mode === 'type');
    guide.l += (guide.tl - guide.l) * kg; guide.r += (guide.tr - guide.r) * kg;
    guide.c += (guide.tc - guide.c) * kc; guide.b += (guide.tb - guide.b) * kc;
    put(guideEl, 'transform', `translate3d(${guide.l.toFixed(2)}px, ${guide.c.toFixed(2)}px, 0)`);
    put(guideEl, 'width', `${Math.max(guide.r - guide.l, 0).toFixed(2)}px`);
    put(guideEl, 'height', `${Math.max(guide.b - guide.c, 0).toFixed(2)}px`);
    guideEl.classList.toggle('on', ptr.in && box.mode === 'type');
    put(dotEl, 'transform', `translate3d(${ptr.x}px, ${ptr.y}px, 0)`);
    dotEl.classList.toggle('on', ptr.in && (box.mode === 'point' || box.mode === 'screen' || box.mode === 'ruler'));
    setText(tagEl, box.tag);
    tagEl.classList.toggle('on', ptr.in && !!box.tag);
    if (box.tag) {
      const tw = box.tagW || 0, th = box.tagH || 0;
      let tx = box.x + box.w + 8, ty = box.y + box.h + 6;
      if (tx + tw > innerWidth - 8) tx = box.x - tw - 8;
      if (ty + th > vh() - 8) ty = box.y - th - 6;
      put(tagEl, 'transform', `translate3d(${tx.toFixed(1)}px, ${ty.toFixed(1)}px, 0)`);
    }
  }

  // ------------------------------------------------------------ keycaps, tilt, magnets
  function press(key) {
    key.classList.add('is-down');
    setTimeout(() => key.classList.remove('is-down'), 140);
  }
  $$('[data-press]').forEach((key) => key.addEventListener('click', () => {
    press(key);
    if (typeof Capture !== 'undefined' && !introActive) Capture.shoot(key);
  }));
  document.addEventListener('sstk:press', () => $$('[data-press]').forEach(press));

  if (fine && !reduce) {
    $$('[data-tilt]').forEach((el) => {
      el.addEventListener('pointermove', (e) => {
        const r = el.getBoundingClientRect();
        const x = (e.clientX - r.left) / r.width - 0.5, y = (e.clientY - r.top) / r.height - 0.5;
        el.style.transform = `perspective(900px) rotateX(${(-y * 10).toFixed(2)}deg) rotateY(${(x * 10).toFixed(2)}deg)`;
      });
      el.addEventListener('pointerleave', () => { el.style.transform = ''; });
    });
    $$('[data-magnetic]').forEach((b) => {
      b.addEventListener('pointermove', (e) => {
        const r = b.getBoundingClientRect();
        b.style.transform = `translate(${((e.clientX - r.left - r.width / 2) * 0.16).toFixed(2)}px, ${((e.clientY - r.top - r.height / 2) * 0.28).toFixed(2)}px)`;
      });
      b.addEventListener('pointerleave', () => { b.style.transform = ''; });
    });
  }

  function fitText() {
    for (const box of $$('[data-fit]')) {
      const span = box.firstElementChild;
      if (!span) continue;
      box.style.fontSize = '';
      const base = parseFloat(getComputedStyle(box).fontSize);
      const w = span.getBoundingClientRect().width;
      if (w > 0) box.style.fontSize = `${(base * box.clientWidth / w).toFixed(2)}px`;
    }
  }

  // ------------------------------------------------------------ releases
  // The latest release and the developer build, the pre-release of main's newest commit. While the version badge is
  // under the pointer it shows the other build, and the download button splits along a slash, its second half
  // downloading that one. Pressing the badge switches every download on the page over to it, and back.
  const builds = { stable: null, dev: null };
  let channel = 'stable', peeking = false, peekTimer = 0, peekFresh = true;
  const other = (c) => (c === 'stable' ? 'dev' : 'stable');
  const badge = $('[data-channel]'), dlEl = $('[data-dl]');
  const LABELS = { stable: ['Download for Windows', 'Latest release'], dev: ['Download developer build', 'Developer build'] };
  const buildOf = (r) => {
    const asset = r && (r.assets || []).find((a) => /\.exe$/i.test(a.name));
    if (!asset) return null;
    const when = new Date(r.published_at);
    return {
      tag: r.tag_name, short: r.tag_name.replace(/^v/, '').replace(/-[0-9a-f]{7,}$/, ''), url: asset.browser_download_url,
      when: isNaN(when) ? '' : when.toLocaleDateString('en-GB', { day: 'numeric', month: 'short', year: 'numeric' }),
    };
  };

  function showBadge() {
    if (!badge) return;
    const shown = peeking ? other(channel) : channel;
    badge.dataset.show = shown;
    const pill = $(`.bp[data-pill="${shown}"]`, badge), when = $(`.bw[data-when="${shown}"]`, badge);
    badge.style.setProperty('--pw', `${pill.offsetWidth + 18}px`);
    badge.style.setProperty('--ww', `${when.offsetWidth}px`);
    if (dlEl) dlEl.classList.toggle('is-split', peeking);
  }

  function applyChannel() {
    const b = builds[channel];
    if (!b) return;
    html.classList.toggle('is-dev', channel === 'dev');
    $$('[data-version]').forEach((e) => { e.textContent = b.short; });
    $$('[data-download]').forEach((a) => { a.href = b.url; });
    if (badge) {
      for (const c of ['stable', 'dev']) {
        if (!builds[c]) continue;
        $(`.bp[data-pill="${c}"]`, badge).textContent = builds[c].tag;
        $(`.bw[data-when="${c}"]`, badge).textContent = builds[c].when;
      }
      badge.setAttribute('aria-pressed', String(channel === 'dev'));
    }
    if (dlEl) {
      const alt = $('[data-download-alt]', dlEl), o = builds[other(channel)];
      $('[data-dl-label]', dlEl).textContent = LABELS[channel][0];
      $('[data-dl-alt-label]', alt).textContent = LABELS[other(channel)][1];
      if (o) alt.href = o.url;
    }
    showBadge();
  }

  function peek(on) {
    clearTimeout(peekTimer);
    if (on && (!peekFresh || !builds.stable || !builds.dev)) return;
    if (on === peeking) return;
    peeking = on;
    showBadge();
  }
  const peekLater = () => { clearTimeout(peekTimer); peekTimer = setTimeout(() => peek(false), 320); };
  if (badge) {
    badge.addEventListener('pointerenter', () => { peekFresh = true; peek(true); });
    badge.addEventListener('pointerleave', peekLater);
    badge.addEventListener('focus', () => peek(true));
    badge.addEventListener('blur', peekLater);
    badge.addEventListener('click', () => {
      if (!builds.stable || !builds.dev) return;
      channel = other(channel);
      peeking = false;
      peekFresh = false;
      applyChannel();
    });
  }
  if (dlEl) {
    dlEl.addEventListener('pointerenter', () => { if (peeking) clearTimeout(peekTimer); });
    dlEl.addEventListener('pointerleave', () => { if (peeking) peekLater(); });
  }

  // Asked for once the page is up, so it never competes with what the first screen needs.
  const loadBuilds = () => fetch('https://api.github.com/repos/Jason-JP-Yang/Screenshot-Toolkit/releases?per_page=20', { headers: { Accept: 'application/vnd.github+json' } })
    .then((r) => (r.ok ? r.json() : null))
    .then((list) => {
      if (!Array.isArray(list)) return;
      builds.stable = buildOf(list.find((r) => !r.draft && !r.prerelease));
      builds.dev = buildOf(list.find((r) => !r.draft && /-dev-/.test(r.tag_name)));
      applyChannel();
    })
    .catch(() => {});

  // ------------------------------------------------------------ the opening
  const intro = $('[data-intro]');
  function opened() {
    introActive = false;
    html.classList.remove('is-intro');
    document.body.classList.add('is-loaded');
    scroller.sync();
    setTimeout(() => { if (heroFrame) heroFrame.classList.add('is-settled'); }, 2600);
  }

  function runIntro() {
    if (!intro) { opened(); return; }
    scrollTo(0, 0);
    if (reduce) { intro.remove(); opened(); return; }
    if (typeof Capture !== 'undefined') Capture.warm();
    letters($('[data-letters]', intro));
    const timers = [];
    const anims = [];
    let taken = false;

    const expand = () => {
      intro.classList.add('s2');
      const pieces = ['.ia.tl', '.ia.tr', '.ia.br', '.ic'].map((s) => $(s, intro));
      const targets = ['.finder .tl', '.finder .tr', '.finder .br', '.finder-card'].map((s) => $(s));
      const props = ['left', 'top', 'width', 'height', 'borderTopWidth', 'borderRightWidth', 'borderBottomWidth', 'borderLeftWidth',
        'borderTopLeftRadius', 'borderTopRightRadius', 'borderBottomRightRadius', 'borderBottomLeftRadius', 'borderTopColor', 'borderRightColor',
        'borderBottomColor', 'borderLeftColor', 'backgroundColor'];
      const frameOf = (el) => {
        const r = el.getBoundingClientRect(), cs = getComputedStyle(el), f = {};
        for (const p of props) f[p] = cs[p];
        Object.assign(f, { left: `${r.left}px`, top: `${r.top}px`, width: `${r.width}px`, height: `${r.height}px` });
        return f;
      };
      pieces.forEach((p, i) => {
        if (!p || !targets[i]) return;
        const from = frameOf(p), to = frameOf(targets[i]);
        intro.appendChild(p);
        p.classList.add('flying');
        Object.assign(p.style, from);
        anims.push(p.animate([from, to], { duration: 1050, delay: i * 45, easing: 'cubic-bezier(.75, 0, .2, 1)', fill: 'forwards' }));
      });
    };

    const shutter = () => {
      if (taken) return;
      taken = true;
      timers.forEach(clearTimeout);
      for (const a of anims) {
        try { a.finish(); a.commitStyles(); a.cancel(); } catch { /* the element is gone */ }
      }
      const snap = intro.cloneNode(true);
      snap.removeAttribute('data-intro');
      snap.classList.add('s1', 's2');
      intro.remove();
      opened();
      if (typeof Capture !== 'undefined') Capture.present(snap, 1.6);
      removeEventListener('pointerdown', skip, true);
      removeEventListener('keydown', skip, true);
      removeEventListener('wheel', skip, true);
      removeEventListener('touchstart', skip, true);
    };
    const skip = () => {
      if (!intro.classList.contains('s2')) expand();
      timers.push(setTimeout(shutter, 60));
    };
    addEventListener('pointerdown', skip, true);
    addEventListener('keydown', skip, true);
    addEventListener('wheel', skip, { capture: true, passive: true });
    addEventListener('touchstart', skip, { capture: true, passive: true });

    requestAnimationFrame(() => requestAnimationFrame(() => intro.classList.add('s1')));
    timers.push(setTimeout(expand, 1150));
    timers.push(setTimeout(shutter, 1150 + 2000));
  }

  // ------------------------------------------------------------ start
  function layout() {
    fitHero();
    fitText();
    size();
    remeasure();
    measureRail();
    fitColumns();
    sizeBrand();
    showBadge();
  }

  // The page is laid out once the fonts are in. While a page loads, its boot script in the head keeps the window black,
  // and the opening starts when the boot screen has gone; the demos' files start coming then.
  const boot = window.SSTK_BOOT;
  const fontsReady = boot ? boot.fonts
    : document.fonts ? Promise.race([document.fonts.ready, new Promise((r) => setTimeout(r, 1500))]) : Promise.resolve();
  fontsReady.then(() => {
    layout();
    const go = () => {
      runIntro();
      media.start();
      setTimeout(loadBuilds, 1200);
    };
    if (boot) boot.finish(go); else go();
  });

  // Endless animations stop while their section is out of sight.
  const away = new IntersectionObserver((entries) => {
    for (const e of entries) e.target.classList.toggle('is-away', !e.isIntersecting);
  });
  $$('main > section, body > footer').forEach((s) => away.observe(s));

  let resizeTimer = 0;
  addEventListener('resize', () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(() => {
      layout();
      scroller.sync();
    }, 150);
  });

  // Each frame first moves everything and reads what it needs from the layout last drawn, then writes, so no frame
  // makes the browser lay the page out twice.
  let last = performance.now();
  function frame(now) {
    const dt = clamp((now - last) / 1000, 0, 0.1);
    last = now;
    scroller.frame(dt);
    for (const s of stories) s.update(dt);
    const y = scrollY;
    probeCursor();
    renderRail(dt, y);
    for (const s of stories) s.draw(dt);
    if (compare) compare.frame(dt, y);
    renderSheets();
    renderHero(dt, y);
    renderPullZone(y);
    renderCursor(dt);
    media.pump();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
