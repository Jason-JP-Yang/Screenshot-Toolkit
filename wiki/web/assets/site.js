// Scroll-linked motion for the page: word reveals, the shortcut band, the demos scrubbed by scrolling, the long
// images panning side by side, and the navigation following the section beneath it.
(() => {
  const $ = (s, r = document) => r.querySelector(s);
  const $$ = (s, r = document) => [...r.querySelectorAll(s)];
  const clamp = (v, a, b) => Math.min(Math.max(v, a), b);
  const smooth = (u) => u * u * (3 - 2 * u);
  const reduce = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const SSTK = (window.SSTK = window.SSTK || {});

  // ------------------------------------------------------------ words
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

  const reveal = new IntersectionObserver((entries) => {
    for (const e of entries) {
      if (!e.isIntersecting) continue;
      e.target.classList.add('in');
      reveal.unobserve(e.target);
    }
  }, { threshold: 0.15, rootMargin: '0px 0px -5% 0px' });
  $$('[data-split], [data-reveal]').forEach((e) => reveal.observe(e));

  // ------------------------------------------------------------ embedded frames
  const byIframe = new WeakMap();
  const players = new Map();

  class Frame {
    constructor(host, src, size, crop) {
      this.host = host; this.size = size; this.crop = crop;
      host.classList.add('frame-host');
      host.style.aspectRatio = `${crop[2]} / ${crop[3]}`;
      const iframe = document.createElement('iframe');
      iframe.setAttribute('loading', 'lazy');
      iframe.setAttribute('aria-hidden', 'true');
      iframe.setAttribute('tabindex', '-1');
      iframe.title = '';
      iframe.style.width = `${size[0]}px`;
      iframe.style.height = `${size[1]}px`;
      iframe.src = src;
      host.appendChild(iframe);
      this.iframe = iframe;
      byIframe.set(iframe, this);
      new ResizeObserver(() => this.fit()).observe(host);
      this.fit();
    }
    fit() {
      const s = this.host.clientWidth / this.crop[2];
      this.iframe.style.transform = `translate(${-this.crop[0] * s}px, ${-this.crop[1] * s}px) scale(${s})`;
    }
  }

  class Player extends Frame {
    constructor(host) {
      const id = Math.random().toString(36).slice(2, 10);
      const mode = host.dataset.mode || 'scrub';
      const crop = (host.dataset.crop || '0 0 1280 800').split(/\s+/).map(Number);
      const base = `demo/player.html?scene=${encodeURIComponent(host.dataset.scene)}&mode=${mode}&duration=${Number(host.dataset.duration || 9)}`;
      super(host, `${base}&id=${id}`, [1280, 800], crop);
      this.base = base; this.id = id; this.mode = mode; this.t = 0; this.sent = -1; this.playing = false;
      players.set(id, this);
      host.sstkPlayer = this;
      if (mode === 'loop') new IntersectionObserver(([e]) => this.play(e.isIntersecting), { threshold: 0.12 }).observe(host);
    }
    send(msg) {
      const w = this.iframe.contentWindow;
      if (w) w.postMessage({ sstk: 'host', ...msg }, '*');
    }
    seek(t) {
      if (Math.abs(t - this.sent) < 1e-4) return;
      this.sent = t;
      this.t = t;
      this.send({ t });
    }
    play(on) {
      this.playing = on;
      this.send({ playing: on });
    }
    receive(d) {
      if (d.ready) this.send({ t: this.t, playing: this.playing });
      if (typeof d.t === 'number' && this.mode === 'loop') this.t = d.t;
    }
    freezeUrl() { return `${this.base}&freeze=${this.t.toFixed(4)}`; }
  }

  addEventListener('message', (e) => {
    const d = e.data;
    if (!d || d.sstk !== 'player') return;
    const p = players.get(d.id);
    if (p && e.source === p.iframe.contentWindow) p.receive(d);
  });

  SSTK.frameState = (iframe) => {
    const f = byIframe.get(iframe);
    return f && f.freezeUrl ? f.freezeUrl() : null;
  };

  $$('[data-player]').forEach((host) => new Player(host));
  $$('[data-frame]').forEach((host) => {
    const size = (host.dataset.size || '1280 800').split(/\s+/).map(Number);
    const crop = (host.dataset.crop || `0 0 ${size[0]} ${size[1]}`).split(/\s+/).map(Number);
    new Frame(host, host.dataset.frame, size, crop);
  });
  $$('[data-long]').forEach((host) => new Frame(host, `demo/compare.html?mode=${host.dataset.long}`, [628, 2124], [0, 0, 628, 2124]));

  // ------------------------------------------------------------ scroll-scrubbed stories
  const progressOf = (el) => {
    const r = el.getBoundingClientRect();
    return { r, p: clamp(-r.top / Math.max(r.height - innerHeight, 1), 0, 1) };
  };

  const stories = $$('[data-story]').map((section) => {
    const [a, b] = (section.dataset.range || '0 1').split(/\s+/).map(Number);
    const tmax = Number(section.dataset.tmax || 8);
    const host = $('[data-player]', section);
    const chapters = $$('.chapters li', section).map((li) => ({ li, at: Number(li.dataset.at || 0) }));
    const scrub = $('.scrub', section);
    if (scrub) for (const c of chapters.slice(1)) {
      const tick = document.createElement('b');
      tick.style.left = `${(c.at / tmax) * 100}%`;
      scrub.appendChild(tick);
    }
    return { section, a, b, tmax, player: host && host.sstkPlayer, stage: $('.story-stage', section), chapters, scrub, sp: 0, se: 0, on: -1 };
  });

  function updateStory(s, k) {
    const { r, p } = progressOf(s.section);
    const enter = clamp(1 - r.top / (innerHeight * 0.85), 0, 1);
    s.sp += (p - s.sp) * k;
    s.se += (enter - s.se) * k;
    if (Math.abs(p - s.sp) < 1e-5) s.sp = p;
    if (Math.abs(enter - s.se) < 1e-5) s.se = enter;
    const u = clamp((s.sp - s.a) / (s.b - s.a), 0, 1);
    const t = u * s.tmax;
    if (s.player) s.player.seek(t);
    if (s.stage) s.stage.style.setProperty('--enter', smooth(s.se).toFixed(4));
    if (s.scrub) s.scrub.style.setProperty('--t', u.toFixed(4));
    let on = 0;
    s.chapters.forEach((c, i) => { if (t >= c.at) on = i; });
    s.chapters.forEach((c, i) => {
      const next = i + 1 < s.chapters.length ? s.chapters[i + 1].at : s.tmax;
      const fill = i < on ? 1 : i > on ? 0 : clamp((t - c.at) / Math.max(next - c.at, 1e-3), 0, 1);
      c.li.style.setProperty('--cp', fill.toFixed(4));
    });
    if (on !== s.on) {
      s.on = on;
      s.chapters.forEach((c, i) => c.li.classList.toggle('is-on', i === on));
    }
  }

  // ------------------------------------------------------------ the long images, side by side
  const compare = $('[data-compare]');
  const strips = compare ? $$('.long-strip', compare) : [];
  let compareP = 0;
  function updateCompare(k) {
    if (!compare) return;
    const { r, p } = progressOf(compare);
    if (r.bottom < -innerHeight || r.top > innerHeight * 2) { compareP = p; return; }
    compareP += (p - compareP) * k;
    const u = smooth(clamp((compareP - 0.06) / 0.86, 0, 1));
    for (const strip of strips) {
      const travel = Math.max(strip.offsetHeight - strip.parentElement.clientHeight, 0);
      strip.style.transform = `translate3d(0, ${(-travel * u).toFixed(2)}px, 0)`;
    }
  }

  // ------------------------------------------------------------ the shortcut band
  const bands = $$('[data-marquee]').map((row) => {
    const track = $('.band-track', row);
    return { row, track, html: track.innerHTML, dir: Number(row.dataset.marquee) || 1, unit: 0, offset: 0 };
  });
  function fillBand(b) {
    b.track.innerHTML = b.html;
    b.unit = b.track.scrollWidth;
    const copies = Math.ceil(b.row.clientWidth / Math.max(b.unit, 1)) + 1;
    b.track.innerHTML = b.html.repeat(copies);
  }
  function updateBands(dt, velocity) {
    for (const b of bands) {
      if (!b.unit) continue;
      const r = b.row.getBoundingClientRect();
      if (r.bottom < 0 || r.top > innerHeight) continue;
      b.offset += dt * (reduce ? 0 : 38 + velocity * 0.16) * b.dir;
      const x = -(((b.offset % b.unit) + b.unit) % b.unit);
      b.track.style.transform = `translate3d(${x.toFixed(2)}px, 0, 0)`;
    }
  }

  // ------------------------------------------------------------ navigation and hero
  const nav = $('[data-nav]');
  const themed = $$('main > [data-theme], body > [data-theme]');
  function updateNav() {
    if (!nav) return;
    let theme = 'dark';
    for (const s of themed) {
      const r = s.getBoundingClientRect();
      if (r.top <= 32 && r.bottom > 32) { theme = s.dataset.theme; break; }
    }
    nav.classList.toggle('on-light', theme === 'light');
    nav.classList.toggle('is-scrolled', scrollY > 8);
  }

  const hero = $('.hero');
  const heroInner = $('[data-hero]');
  const finder = $('.finder');
  const aim = { x: 0, y: 0, tx: 0, ty: 0 };
  if (hero && finder) hero.addEventListener('pointermove', (e) => {
    const r = hero.getBoundingClientRect();
    aim.tx = ((e.clientX - r.left) / r.width - 0.5) * 2;
    aim.ty = ((e.clientY - r.top) / r.height - 0.5) * 2;
  });
  function updateHero(k) {
    if (!hero) return;
    const hp = clamp(scrollY / Math.max(hero.offsetHeight, 1), 0, 1);
    if (heroInner) {
      heroInner.style.transform = `translate3d(0, ${(hp * -110).toFixed(2)}px, 0)`;
      heroInner.style.opacity = clamp(1 - hp * 1.25, 0, 1).toFixed(3);
    }
    if (typeof Sensor !== 'undefined') Sensor.setFade(1 - hp * 0.65);
    if (finder && !reduce) {
      aim.x += (aim.tx - aim.x) * k * 0.5;
      aim.y += (aim.ty - aim.y) * k * 0.5;
      finder.style.transform = `translate3d(${(aim.x * -7).toFixed(2)}px, ${(aim.y * -7 - hp * 40).toFixed(2)}px, 0)`;
    }
  }

  // ------------------------------------------------------------ the keycaps
  function press(key) {
    key.classList.add('is-down');
    setTimeout(() => key.classList.remove('is-down'), 140);
  }
  $$('[data-press]').forEach((key) => key.addEventListener('click', () => {
    press(key);
    if (typeof Capture !== 'undefined') Capture.shoot(key);
  }));
  document.addEventListener('sstk:press', () => $$('[data-press]').forEach(press));

  if (matchMedia('(hover: hover)').matches && !reduce) {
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

  // ------------------------------------------------------------ the latest release
  fetch('https://api.github.com/repos/Jason-JP-Yang/Screenshot-Toolkit/releases/latest', { headers: { Accept: 'application/vnd.github+json' } })
    .then((r) => (r.ok ? r.json() : null))
    .then((release) => {
      if (!release || !release.tag_name) return;
      const version = release.tag_name.replace(/^v/, '');
      const asset = (release.assets || []).find((a) => /\.exe$/i.test(a.name));
      $$('[data-version]').forEach((e) => { e.textContent = version; });
      if (asset) $$('[data-download]').forEach((a) => { a.href = asset.browser_download_url; });
    })
    .catch(() => {});

  // ------------------------------------------------------------ start
  const fontsReady = document.fonts ? Promise.race([document.fonts.ready, new Promise((r) => setTimeout(r, 1500))]) : Promise.resolve();
  fontsReady.then(() => {
    fitText();
    bands.forEach(fillBand);
    requestAnimationFrame(() => document.body.classList.add('is-loaded'));
  });
  let resizeTimer = 0;
  addEventListener('resize', () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(() => { fitText(); bands.forEach(fillBand); }, 150);
  });

  let last = performance.now(), lastY = scrollY, velocity = 0;
  function frame(ts) {
    const dt = clamp((ts - last) / 1000, 0, 0.1);
    last = ts;
    const y = scrollY;
    velocity += ((dt > 0 ? (y - lastY) / dt : 0) - velocity) * (1 - Math.exp(-dt * 6));
    lastY = y;
    const k = reduce ? 1 : 1 - Math.exp(-dt * 9);
    for (const s of stories) updateStory(s, k);
    updateCompare(k);
    updateBands(dt, velocity);
    updateHero(k);
    updateNav();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
