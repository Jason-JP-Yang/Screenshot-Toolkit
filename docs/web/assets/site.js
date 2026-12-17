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
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const fine = matchMedia('(hover: hover) and (pointer: fine)').matches;
  const html = document.documentElement;
  const vh = () => html.clientHeight;
  const maxY = () => Math.max(html.scrollHeight - html.clientHeight, 0);
  const docTop = (el) => el.getBoundingClientRect().top + scrollY;
  const TAU = Math.PI * 2;
  const NAV_H = parseFloat(getComputedStyle(html).getPropertyValue('--nav-h')) || 60;

  // Scroll lengths, in viewport heights: how early a demo starts, the rest after it ends, the hero, its title's
  // flight, and the comparison's pan. A demo's own pace, in viewport heights a second, is on its section.
  const ARM = 0.3, HOLD = 0.5, HERO = 0.9, HERO_FLY = 0.45, PAN = 1.25, FPS = 30;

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
  // The wheel and the keys move a target, and the page follows it critically damped, at a capped speed. The target
  // never runs further ahead than the page can follow in about half a second, so stopping the wheel stops the page.
  const scroller = {
    on: fine && !reduce,
    pos: 0, target: 0, v: 0, mode: 'free', written: NaN,
    sync() { this.pos = this.target = scrollY; this.v = 0; this.written = NaN; this.mode = 'free'; },
    cap() { return vh() * (this.mode === 'home' ? 16 : this.mode === 'nav' ? 7 : 3.4); },
    input(dy) {
      if (introActive) return;
      if (this.mode !== 'free') { this.mode = 'free'; this.target = this.pos; }
      const lead = clamp(this.cap(Math.sign(dy)) * 0.55, 140, vh() * 1.4);
      this.target = clamp(this.target + dy, Math.max(this.pos - lead, 0), Math.min(this.pos + lead, maxY()));
    },
    to(y, mode = 'nav') {
      y = clamp(y, 0, maxY());
      if (!this.on) { scrollTo(0, y); return; }
      this.mode = mode;
      this.target = y;
    },
    frame(dt) {
      if (!this.on || introActive) return;
      const sy = scrollY;
      if (this.target === this.pos && this.v === 0) { this.pos = this.target = sy; this.written = NaN; return; }
      if (!Number.isNaN(this.written) && Math.abs(sy - this.written) > 2) { this.sync(); return; }
      const d = this.target - this.pos;
      const cap = this.cap(Math.sign(d));
      this.v += (clamp(d * 9, -cap, cap) - this.v) * (1 - Math.exp(-dt * 36));
      this.pos = clamp(this.pos + this.v * dt, 0, maxY());
      if (Math.abs(this.target - this.pos) < 0.5 && Math.abs(this.v) < 12) {
        this.pos = this.target; this.v = 0;
        this.mode = 'free';
      }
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
  // so any moment decodes quickly. The scroll sets the moment, forwards or backwards; the picture follows it closely,
  // and a new moment is asked for only once the last one has been drawn, so a fast scroll never queues seeks.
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

  class Story {
    constructor(section) {
      this.section = section;
      this.chapters = $$('.chapters li', section).map((li) => ({ li, at: Number(li.dataset.at || 0) }));
      this.n = Math.max(this.chapters.length, 1);
      this.tmax = Number(section.dataset.tmax || 1);
      this.pace = Number(section.dataset.pace || 0.2);
      // A long demo comes in parts, each a video of its own from its moment on.
      this.videos = $$('video[data-scrub]', section).map((v) => ({ v, from: Number(v.dataset.from || 0), ready: false }));
      this.shownVideo = 0;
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
      Object.assign(this, { shown: -1, t: 0, logN: -1, se: 0, loading: false });
      if (this.bar) for (const c of this.chapters.slice(1)) {
        const tick = document.createElement('b');
        tick.style.left = `${(c.at / this.tmax) * 100}%`;
        this.bar.appendChild(tick);
      }
      if (this.count) this.count.textContent = `01 / ${String(this.n).padStart(2, '0')}`;
    }
    // The whole file is fetched first, so that every moment can be shown without waiting on the network.
    load() {
      if (this.loading || !this.videos.length) return;
      this.loading = true;
      for (const item of this.videos) {
        const v = item.v;
        v.addEventListener('loadeddata', () => { item.ready = true; v.classList.add('is-ready'); }, { once: true });
        fetch(v.dataset.src).then((r) => (r.ok ? r.blob() : Promise.reject(r.status)))
          .then((blob) => { v.src = URL.createObjectURL(blob); })
          .catch(() => { v.preload = 'auto'; v.src = v.dataset.src; });
      }
    }
    run() { return vh() * this.pace * this.tmax; }
    start() { return docTop(this.section) - vh() * ARM; }
    seg(i) { return [this.chapters[i].at, i + 1 < this.n ? this.chapters[i + 1].at : this.tmax]; }
    chapterOf(t) {
      let i = 0;
      for (let k = 0; k < this.n; k++) if (this.chapters[k].at <= t) i = k;
      return i;
    }
    frame(dt, y) {
      const h = vh();
      const r = this.section.getBoundingClientRect();
      const enter = clamp(1 - r.top / (h * 0.85), 0, 1);
      this.se += (enter - this.se) * (reduce ? 1 : 1 - Math.exp(-dt * 9));
      if (this.stage) this.stage.style.setProperty('--enter', smooth(this.se).toFixed(4));
      if (!this.loading && !introActive && r.top < h * 2.5 && r.bottom > -h) this.load();
      const target = clamp(((y - this.start()) / this.run()) * this.tmax, 0, this.tmax);
      this.t += (target - this.t) * (reduce ? 1 : 1 - Math.exp(-dt * 11));
      if (Math.abs(target - this.t) < 2e-3) this.t = target;
      // The part the moment falls in is shown once it has loaded; the parts before it wait at their ends and those after
      // at their starts, so crossing from one to the next shows no stale frame.
      let k = 0;
      this.videos.forEach((item, i) => { if (item.from <= this.t) k = i; });
      if (this.videos[k]?.ready) this.shownVideo = k;
      this.videos.forEach((item, i) => {
        const v = item.v;
        v.classList.toggle('is-off', i !== this.shownVideo);
        if (!item.ready || v.seeking) return;
        const end = (v.duration || this.tmax) - 0.5 / FPS;
        const want = i < k ? end : i > k ? 0 : Math.min(this.t - item.from, end);
        if (Math.abs(v.currentTime - want) > 0.5 / FPS) v.currentTime = want;
      });
      this.render(this.t);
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
        c.li.style.setProperty('--cp', fill.toFixed(4));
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
      if (this.bar) this.bar.style.setProperty('--t', (t / this.tmax).toFixed(4));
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

  // ------------------------------------------------------------ the comparison
  const compareEl = $('[data-pan]');
  const compare = compareEl && {
    pan: 0,
    strips: $$('.long-strip', compareEl),
    frame(dt, y) {
      const h = vh();
      const target = clamp((y - docTop(compareEl) + h * 0.1) / (h * PAN), 0, 1);
      const r = compareEl.getBoundingClientRect();
      this.pan = r.top < h && r.bottom > 0 ? this.pan + (target - this.pan) * (1 - Math.exp(-dt * 5)) : target;
      for (const s of this.strips) {
        const travel = Math.max(s.offsetHeight - s.parentElement.clientHeight, 0);
        s.style.transform = `translate3d(0, ${(-travel * smooth(this.pan)).toFixed(2)}px, 0)`;
      }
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
    for (const s of stories) s.section.style.height = `${h + Math.round(s.run() - h * ARM + h * HOLD) + tail(s.section)}px`;
    if (compareEl) compareEl.style.height = `${h + Math.round(h * PAN) + tail(compareEl)}px`;
    for (const sheet of sheets) sheet.style.marginTop = `${-h}px`;
  }
  size();

  function renderSheets() {
    const h = vh();
    for (const sheet of sheets) {
      const arrive = clamp(1 - sheet.getBoundingClientRect().top / h, 0, 1);
      sheet.style.setProperty('--arrive', arrive.toFixed(4));
      const prev = sheet.previousElementSibling;
      const pin = prev && prev.querySelector(':scope > .pin');
      if (!pin) continue;
      const u = smooth(arrive);
      pin.style.setProperty('--under', u.toFixed(4));
      pin.style.transform = u > 0 ? `scale(${(1 - u * 0.07).toFixed(4)}) translateY(${(-u * 3).toFixed(3)}vh)` : '';
    }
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
      heroRest.style.transform = hp ? `translate3d(0, ${(-hp * 44).toFixed(2)}px, 0)` : '';
      heroRest.style.opacity = hp ? (1 - hp * 0.6).toFixed(3) : '';
    }
    if (dialG) dialG.style.transform = `rotate(${(y * 0.035).toFixed(2)}deg)`;
    if (typeof Sensor !== 'undefined') Sensor.setFade(1 - hp * 0.5);
    if (reduce || introActive) return;
    if (finder) finder.style.transform = `translate3d(${(aim.x * -7).toFixed(2)}px, ${(aim.y * -7 - hp * 40).toFixed(2)}px, 0)`;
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
    pxp = Math.max(Math.round(vh() * 0.1), 40);
    let s = '';
    for (let i = 0; i <= 100; i++) {
      s += `<i class="tk${i % 5 ? '' : ' mj'}" style="top:${i * pxp}px"></i>`;
      if (i % 5 === 0) s += `<b class="tn" style="top:${i * pxp}px">${i}</b>`;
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
      for (const f of c.fl) f.style.transform = '';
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
      const top = c.sec.getBoundingClientRect().top;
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
    const p = max > 0 ? clamp(y / max, 0, 1) : 0;
    const my = NAV_H + 24 + p * (h - 48 - NAV_H);
    mark.style.transform = `translate3d(0, ${my.toFixed(2)}px, 0)`;
    strip.style.transform = `translate3d(0, ${(my - NAV_H - p * 100 * pxp).toFixed(2)}px, 0)`;
    setText(pctEl, `${String(Math.round(p * 100)).padStart(3, '0')}%`);
    if (!indexOn) return;

    const end = clamp(1 - (max - y) / (h * 0.3), 0, 1);
    let cur = -1;
    chapters.forEach((c, i) => {
      progress(c, h, y, end);
      if (c.q >= 1) cur = i;
    });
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
      c.item.style.transform = `translate3d(0, ${c.y.x.toFixed(2)}px, 0) scale(${c.s.x.toFixed(4)})`;
      c.item.style.opacity = c.o.toFixed(3);
    });

    chapters.forEach((c, i) => {
      if (!away(c, i)) {
        if (c.flying) { c.flying = false; for (const f of c.fl) f.style.opacity = '0'; }
        return;
      }
      c.flying = true;
      const n = c.fl.length;
      const spread = n > 1 ? Math.min(0.5, 0.04 * n) : 0;
      const stagger = (v, k) => easeIO(clamp((v - ((n - 1 - k) / Math.max(n - 1, 1)) * spread) / (1 - spread), 0, 1));
      const sd = c.s.x, dL = geo.xr - c.w * sd, dy = c.y.x + (c.f * sd) / 2;
      const place = (f, k, x, yy, ang, g, a) => {
        const [bw, bh] = c.box[k];
        f.style.transform = `translate3d(${(x - bw / 2).toFixed(2)}px, ${(yy - bh / 2).toFixed(2)}px, 0) rotate(${ang.toFixed(2)}deg) scale(${g.toFixed(4)})`;
        f.style.opacity = a;
      };

      // The title leaves the page without the rail's dark halo and gathers it on the way, so it lands wearing it.
      if (c.hero) {
        const R = c.srcLetters.map((l) => l.getBoundingClientRect());
        const g0 = (parseFloat(getComputedStyle(c.src).fontSize) * heroScale) / c.f;
        c.fl.forEach((f, k) => {
          const e = stagger(c.q, k);
          f.style.setProperty('--glow', sstep(0.1, 0.9, e).toFixed(3));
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
      scroller.to(clamp((ev.clientY - top) / (bottom - top), 0, 1) * maxY());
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

  function renderCursor(dt) {
    if (!cursorOn) return;
    if (ptr.in && (ptr.dirty || ptr.sy !== scrollY || ptr.selecting || box.live)) {
      ptr.dirty = false;
      box.live = false;
      ptr.sy = scrollY;
      target();
    }
    const k = reduce ? 1 : 1 - Math.exp(-dt * (box.mode === 'point' || box.mode === 'screen' ? 32 : 20));
    box.x += (box.tx - box.x) * k; box.y += (box.ty - box.y) * k;
    box.w += (box.tw - box.w) * k; box.h += (box.th - box.h) * k;
    const pinch = ptr.down && box.mode !== 'select' ? Math.min(box.w, box.h) * 0.12 : 0;
    cursorEl.style.transform = `translate3d(${(box.x + pinch).toFixed(2)}px, ${(box.y + pinch).toFixed(2)}px, 0)`;
    cursorEl.style.width = `${Math.max(box.w - pinch * 2, 6).toFixed(2)}px`;
    cursorEl.style.height = `${Math.max(box.h - pinch * 2, 6).toFixed(2)}px`;
    cursorEl.classList.toggle('is-hit', box.mode === 'hit' || box.mode === 'select');
    cursorEl.classList.toggle('on', ptr.in && box.mode !== 'type');
    const kc = reduce ? 1 : 1 - Math.exp(-dt * 40), kg = reduce ? 1 : 1 - Math.exp(-dt * 14);
    caret.x += (caret.tx - caret.x) * kc; caret.t += (caret.tt - caret.t) * kc; caret.b += (caret.tb - caret.b) * kc;
    caretEl.style.transform = `translate3d(${caret.x.toFixed(2)}px, ${caret.t.toFixed(2)}px, 0)`;
    caretEl.style.height = `${Math.max(caret.b - caret.t, 2).toFixed(2)}px`;
    caretEl.classList.toggle('on', ptr.in && caret.on);
    caretEl.classList.toggle('is-type', box.mode === 'type');
    guide.l += (guide.tl - guide.l) * kg; guide.r += (guide.tr - guide.r) * kg;
    guide.c += (guide.tc - guide.c) * kc; guide.b += (guide.tb - guide.b) * kc;
    guideEl.style.transform = `translate3d(${guide.l.toFixed(2)}px, ${guide.c.toFixed(2)}px, 0)`;
    guideEl.style.width = `${Math.max(guide.r - guide.l, 0).toFixed(2)}px`;
    guideEl.style.height = `${Math.max(guide.b - guide.c, 0).toFixed(2)}px`;
    guideEl.classList.toggle('on', ptr.in && box.mode === 'type');
    dotEl.style.transform = `translate3d(${ptr.x}px, ${ptr.y}px, 0)`;
    dotEl.classList.toggle('on', ptr.in && (box.mode === 'point' || box.mode === 'screen' || box.mode === 'ruler'));
    setText(tagEl, box.tag);
    tagEl.classList.toggle('on', ptr.in && !!box.tag);
    if (box.tag) {
      const tw = tagEl.offsetWidth, th = tagEl.offsetHeight;
      let tx = box.x + box.w + 8, ty = box.y + box.h + 6;
      if (tx + tw > innerWidth - 8) tx = box.x - tw - 8;
      if (ty + th > vh() - 8) ty = box.y - th - 6;
      tagEl.style.transform = `translate3d(${tx.toFixed(1)}px, ${ty.toFixed(1)}px, 0)`;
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

  fetch('https://api.github.com/repos/Jason-JP-Yang/Screenshot-Toolkit/releases?per_page=20', { headers: { Accept: 'application/vnd.github+json' } })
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
    measureRail();
    fitColumns();
    sizeBrand();
    showBadge();
  }

  const fontsReady = document.fonts ? Promise.race([document.fonts.ready, new Promise((r) => setTimeout(r, 1500))]) : Promise.resolve();
  fontsReady.then(() => {
    layout();
    runIntro();
  });

  let resizeTimer = 0;
  addEventListener('resize', () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(() => {
      layout();
      scroller.sync();
    }, 150);
  });

  let last = performance.now();
  function frame(now) {
    const dt = clamp((now - last) / 1000, 0, 0.1);
    last = now;
    scroller.frame(dt);
    const y = scrollY;
    for (const s of stories) s.frame(dt, y);
    if (compare) compare.frame(dt, y);
    renderSheets();
    renderHero(dt, y);
    renderRail(dt, y);
    renderPullZone(y);
    renderCursor(dt);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
