// The desktop the demos run on: Windows 11 in dark mode over a photo wallpaper, a browser on the left with a long
// travel story, and a team chat on the right, both floating with their own shadows. The people, sites, and text are
// made up; the photographs are real (see NOTICE).
const WIN = { browser: [12, 10, 776, 740], chat: [788, 10, 1268, 740] };
const CHROME_H = 80;
const VIEW_LEFT = WIN.browser[0], VIEW_TOP = WIN.browser[1] + CHROME_H;
const VIEW_W = WIN.browser[2] - WIN.browser[0], VIEW_H = WIN.browser[3] - VIEW_TOP;
const HEADER_H = 56;

const ink = (c, w = 1.3) => ({ stroke: c, fill: 'none', 'stroke-width': w, 'stroke-linecap': 'round', 'stroke-linejoin': 'round' });
const attrs = (o) => Object.entries(o).map(([k, v]) => `${k}="${v}"`).join(' ');
const svg = (w, h, body, view) => `<svg width="${w}" height="${h}" viewBox="${view || `0 0 ${w} ${h}`}">${body}</svg>`;
const path = (d, c = '#3c4043', w = 1.3) => `<path d="${d}" ${attrs(ink(c, w))}/>`;
const LIGHT = '#d9d9de', DIM = '#9b9ba3';

const I = {
  min: svg(10, 10, path('M0 5.5h10', LIGHT, 1)),
  max: svg(10, 10, `<rect x=".5" y=".5" width="9" height="9" rx="1.5" fill="none" stroke="${LIGHT}"/>`),
  close: svg(10, 10, path('M.5.5l9 9M9.5.5l-9 9', LIGHT, 1)),
  x: svg(10, 10, path('M2 2l6 6M8 2l-6 6', DIM, 1.2)),
  plus: (c = LIGHT) => svg(14, 14, path('M7 2v10M2 7h10', c)),
  back: svg(16, 16, path('M13 8H3.5M7.5 3.5L3 8l4.5 4.5', LIGHT)),
  fwd: svg(16, 16, path('M3 8h9.5M8.5 3.5L13 8l-4.5 4.5', '#5d5d64')),
  reload: svg(16, 16, path('M13 8a5 5 0 1 1-1.6-3.7M13 2.5v3.2H9.8', LIGHT)),
  lock: svg(12, 12, `<rect x="2.5" y="5.2" width="7" height="5.3" rx="1.2" fill="${DIM}"/>` + path('M4 5.2V4a2 2 0 0 1 4 0v1.2', DIM, 1.1)),
  star: svg(16, 16, path('M8 2.2l1.8 3.7 4 .6-2.9 2.8.7 4L8 11.4l-3.6 1.9.7-4L2.2 6.5l4-.6z', LIGHT)),
  read: svg(16, 16, path('M2.5 3.5h4a1.5 1.5 0 0 1 1.5 1.5v8a1.5 1.5 0 0 0-1.5-1.5h-4zM13.5 3.5h-4A1.5 1.5 0 0 0 8 5v8a1.5 1.5 0 0 1 1.5-1.5h4z', LIGHT)),
  dots: svg(16, 16, `<circle cx="3.5" cy="8" r="1.2" fill="${LIGHT}"/><circle cx="8" cy="8" r="1.2" fill="${LIGHT}"/><circle cx="12.5" cy="8" r="1.2" fill="${LIGHT}"/>`),
  search: (c = DIM, s = 14) => svg(s, s, `<circle cx="${s * 0.43}" cy="${s * 0.43}" r="${s * 0.3}" fill="none" stroke="${c}" stroke-width="1.3"/>` + path(`M${s * 0.66} ${s * 0.66}l${s * 0.24} ${s * 0.24}`, c), `0 0 ${s} ${s}`),
  bookmark: (c = '#6b6c70') => svg(16, 16, path('M4.5 2.5h7v11L8 10.8l-3.5 2.7z', c)),
  share: (c = '#6b6c70') => svg(16, 16, path('M8 2.5v8M4.8 5.6L8 2.5l3.2 3.1M3 9.5v3a1 1 0 0 0 1 1h8a1 1 0 0 0 1-1v-3', c)),
  heart: (c = '#6b6c70') => svg(16, 16, path('M8 13.2S2.5 10 2.5 6.1A2.9 2.9 0 0 1 8 4.6a2.9 2.9 0 0 1 5.5 1.5C13.5 10 8 13.2 8 13.2z', c)),
  chat: (c, s = 18) => svg(s, s, path('M3 4.5A2.5 2.5 0 0 1 5.5 2h7A2.5 2.5 0 0 1 15 4.5v5a2.5 2.5 0 0 1-2.5 2.5H8l-3.5 3v-3A2.5 2.5 0 0 1 3 9.5z', c, 1.5), '0 0 18 18'),
  home: (c) => svg(18, 18, path('M3 8l6-5 6 5v7H11v-4H7v4H3z', c)),
  bell: (c) => svg(18, 18, path('M5 12.5V8a4 4 0 0 1 8 0v4.5l1.3 1.5H3.7zM7.5 15.5a1.6 1.6 0 0 0 3 0', c)),
  dm: (c) => svg(18, 18, path('M2.5 4.5h13v9h-13zM2.5 5l6.5 5 6.5-5', c)),
  hash: (c = DIM) => svg(14, 14, path('M5.5 1.8L4.3 12.2M9.7 1.8L8.5 12.2M2.2 5h10M1.8 9h10', c, 1.1)),
  call: svg(16, 16, path('M5.2 2.5l1.6 3-1.3 1.4a8 8 0 0 0 3.6 3.6l1.4-1.3 3 1.6-.7 2.3c-5.3.6-10.2-4.3-9.6-9.6z', DIM, 1.2)),
  info: svg(16, 16, `<circle cx="8" cy="8" r="6" fill="none" stroke="${DIM}" stroke-width="1.2"/>` + path('M8 7.2v4M8 5v.2', DIM, 1.4)),
  plusRound: svg(16, 16, `<circle cx="8" cy="8" r="7" fill="#34353b"/>` + path('M8 4.5v7M4.5 8h7', LIGHT, 1.3)),
  emoji: svg(14, 14, `<circle cx="7" cy="7" r="5.6" fill="none" stroke="${DIM}" stroke-width="1.1"/><circle cx="5" cy="5.8" r=".7" fill="${DIM}"/><circle cx="9" cy="5.8" r=".7" fill="${DIM}"/>` + path('M4.6 8.3a2.8 2.8 0 0 0 4.8 0', DIM, 1.1)),
  at: (c = DIM) => svg(14, 14, path('M9.3 7a2.3 2.3 0 1 1-4.6 0a2.3 2.3 0 0 1 4.6 0v.8a1.6 1.6 0 0 0 3.2 0V7a5.5 5.5 0 1 0-2.2 4.4', c, 1.2)),
  clip: svg(14, 14, path('M9.5 4.5L5.2 8.8a1.3 1.3 0 0 0 1.8 1.8l4.6-4.6a2.5 2.5 0 0 0-3.5-3.5L3.4 7.2a3.6 3.6 0 0 0 5.1 5.1L12 8.8', DIM, 1.1)),
  send: svg(14, 14, path('M2 7.2L12.5 2.5 9.2 12.3 7.3 8.3z', '#6d6d76', 1.1)),
  image: svg(14, 14, `<rect x="1.5" y="2.5" width="11" height="9" rx="1.6" fill="none" stroke="${DIM}" stroke-width="1.1"/><circle cx="5" cy="5.6" r="1" fill="${DIM}"/>` + path('M2 10.5l3.2-3 2.3 2.1 1.8-1.6 3.2 2.9', DIM, 1.1)),
  play: svg(12, 12, '<path d="M4 2.5v7l6-3.5z" fill="#17181b"/>'),
  upload: svg(22, 22, path('M11 15V5M6.5 9.5L11 5l4.5 4.5M4 17.5h14', '#fff', 1.8)),
  arrowL: svg(14, 14, path('M8.5 3L4.5 7l4 4', '#17181b', 1.6)),
  arrowR: svg(14, 14, path('M5.5 3l4 4-4 4', '#17181b', 1.6)),
  pin: svg(14, 14, path('M7 12.5s4-3.6 4-6.8a4 4 0 0 0-8 0c0 3.2 4 6.8 4 6.8z', '#8a6a4c', 1.2) + '<circle cx="7" cy="5.7" r="1.4" fill="#8a6a4c"/>'),
};

const face = (initials, color, cls = 'face') => `<div class="${cls}" style="background:${color}">${initials}</div>`;

// ---------------------------------------------------------------- the article
const STATS = [['38 km', 'Distance'], ['2,450 m', 'Ascent'], ['3', 'Huts'], ['Jun–Sep', 'Season']];
const SLIDES = [['ridge', 'Sunrise over the Fanes plateau, 5:48 am'], ['meadow', 'Yarrow and lady’s bedstraw below Lagazuoi'],
  ['cabin', 'Rifugio Scotoni, the second night'], ['snowlake', 'An early-season lake on the way down']];
const CAROUSEL_START = 0.9, CAROUSEL_PERIOD = 1.45, CAROUSEL_MOVE = 0.42;

function profile() {
  const pts = [0, 12, 30, 26, 48, 72, 64, 88, 96, 70, 58, 80, 62, 40, 34, 18, 8].map((v, i, a) => [i * (440 / (a.length - 1)), 92 - v]);
  const line = pts.map(([x, y], i) => `${i ? 'L' : 'M'}${x.toFixed(1)} ${y}`).join('');
  let s = `<path d="${line}L440 100L0 100Z" fill="#efe6d6"/><path d="${line}" fill="none" stroke="#b5532f" stroke-width="2" stroke-linejoin="round"/>`;
  for (const [x, label] of [[0, 'Braies'], [150, 'Fanes'], [290, 'Lagazuoi'], [440, 'Giau']]) {
    s += `<line x1="${x}" y1="4" x2="${x}" y2="100" stroke="#e4ddd0" stroke-dasharray="2 3"/>`;
    s += `<text x="${Math.min(Math.max(x, 18), 422)}" y="116" text-anchor="middle" font-family="Segoe UI Variable Text" font-size="10.5" fill="#8a847a">${label}</text>`;
  }
  return svg(440, 122, s);
}

function articleHTML() {
  const slides = SLIDES.map(([p, cap], i) => `<div class="slide" data-slide="${i}"><img src="${PHOTOS[p]}"><span>${cap}</span></div>`).join('');
  return `
  <div class="hl-card">
    <figure class="hl-hero"><img src="${PHOTOS.lake}"><span class="credit">${I.pin}Lago di Misurina, 6:10 am</span></figure>
    <div class="hl-body">
      <div class="kick"><span class="chip">ROUTES</span>Dolomites&nbsp;·&nbsp;Issue 18</div>
      <h1>Three days on the Alta Via 1</h1>
      <p class="dek">Hut to hut from Lago di Braies to Passo Giau, with the weather turning twice.</p>
      <div class="byline">${face('LM', '#a86f45')}<div class="who"><b>Lina Moretti</b><span class="follow hov">Follow</span><br>Jun 14, 2026 · 12 min read</div>
        <div class="acts"><span class="ib">${I.bookmark()}</span><span class="ib">${I.share()}</span></div></div>
      <div class="stats">${STATS.map(([v, k]) => `<div><b>${v}</b><span>${k}</span></div>`).join('')}</div>
      <p class="drop">The first morning starts at the lake, before the buses. The water is still enough to hold the whole north face of the Croda del Becco, and the trail leaves it almost at once, climbing through larch toward the Biella hut.</p>
      <h2>Day 1 · Into the pale mountains</h2>
      <p>The limestone here is the color of old paper. By noon it throws back so much light that <a class="hov">sunglasses stop being optional</a>, and the path narrows to a ledge cut along the scree.</p>
      <figure class="fig"><img src="${PHOTOS.forest}"><figcaption>Fog lifting off the larches above Pederü.<span>Photo: L. Moretti</span></figcaption></figure>
      <p>We reached Rifugio Fanes with an hour of daylight to spare. Dinner was barley soup and a long argument about <a class="hov">whether to start at five</a>.</p>
      <blockquote>Up here the weather doesn’t change its mind. It changes the subject.</blockquote>
      <h2>Day 2 · Above the clouds</h2>
      <p>We started at five. The plateau was white with cloud below us, and for an hour the only sound was boots on gravel.</p>
      <div class="carousel" data-carousel>
        <div class="c-head"><b>Day 2 in pictures</b><span class="c-count">1 / 4</span></div>
        <div class="c-view"><div class="c-track">${slides}</div>
          <span class="c-arrow l hov">${I.arrowL}</span><span class="c-arrow r hov">${I.arrowR}</span></div>
        <div class="c-dots">${SLIDES.map(() => '<i></i>').join('')}</div>
      </div>
      <p>The descent to Lagazuoi is steep, with cables in two places. It is easier than it looks from the top, and <a class="hov">harder than it looks from the bottom</a>.</p>
      <div class="gear">
        <div class="g-card hov"><img src="${PHOTOS.boots}"><div><b>Boots, broken in</b><span>Three weeks of evening walks before the trip.</span></div></div>
        <div class="g-card hov"><img src="${PHOTOS.cabin}"><div><b>Huts, booked early</b><span>Lagazuoi and Scotoni fill up by March.</span></div></div>
      </div>
      <div class="profile"><div class="p-head"><b>Elevation</b><span>metres, Braies to Giau</span></div>${profile()}</div>
      <h2>Day 3 · Down to the valley</h2>
      <figure class="fig"><img src="${PHOTOS.village}"><figcaption>Cortina from the Giau road.<span>Photo: L. Moretti</span></figcaption></figure>
      <p>The last morning is all descent, through meadows and then pine. By two we were drinking lemonade at the pass, watching the clouds come back for the peaks we had just crossed.</p>
      <div class="tags"><span>Hiking</span><span>Dolomites</span><span>Hut to hut</span></div>
    </div>
    <div class="next"><div class="nt">READ NEXT</div><div class="cards">
      <div class="hov"><img src="${PHOTOS.snowlake}"><b>Winter lakes of the Fassa valley</b><span>8 min read</span></div>
      <div class="hov"><img src="${PHOTOS.meadow}"><b>A field guide to alpine flowers</b><span>6 min read</span></div>
      <div class="hov"><img src="${PHOTOS.ridge}"><b>Why we start at five</b><span>4 min read</span></div>
    </div></div>
  </div>
  <div class="hl-news"><div><b>One route a week.</b><span>Maps, huts, and what we would pack again.</span></div><div class="in">you@example.com</div><div class="go">Subscribe</div></div>
  <div class="hl-foot"><span>© 2026 Highline</span><span>Privacy · Terms · RSS</span></div>`;
}

function siteBar() {
  return `<div class="hl-bar"><div class="brand"><div class="mark">H</div><span>High<i>line</i></span></div>
    <div class="nav"><span>Routes</span><span>Gear</span><span>Journal</span></div><span class="ib">${I.search('#3c4043', 16)}</span><div class="subscribe">Subscribe</div></div>`;
}

// The parts of the page that stay put while it scrolls.
const FIXED = `<div class="hl-share"><span>${I.heart('#3a3b40')}<small>1.2k</small></span><span>${I.bookmark('#3a3b40')}</span><span>${I.share('#3a3b40')}</span></div>
  <div class="listen"><div class="play">${I.play}</div>Listen<small>12 min</small></div>
  <div class="help">${I.chat('#fff', 20)}<i>1</i></div>`;

function buildPage() {
  const page = document.createElement('div');
  page.className = 'page';
  page.innerHTML = `<div style="height:${HEADER_H + 22}px"></div>${articleHTML()}`;
  return page;
}

// Which slide the carousel shows at a moment: it holds, then slides to the next.
function carouselAt(t) {
  if (t < CAROUSEL_START) return 0;
  const k = Math.floor((t - CAROUSEL_START) / CAROUSEL_PERIOD);
  const u = (t - CAROUSEL_START - k * CAROUSEL_PERIOD) / CAROUSEL_MOVE;
  const e = u >= 1 ? 1 : u * u * (3 - 2 * u);
  return k + e;
}

function setCarousel(root, position) {
  const n = SLIDES.length;
  const c = root.querySelector('[data-carousel]');
  if (!c) return;
  const w = c.querySelector('.c-view').offsetWidth;
  c.querySelectorAll('.slide').forEach((s, i) => {
    let d = ((i - position) % n + n) % n;
    if (d > n / 2) d -= n;
    s.style.transform = `translateX(${(d * w).toFixed(2)}px)`;
  });
  const shown = ((Math.round(position) % n) + n) % n;
  c.querySelector('.c-count').textContent = `${shown + 1} / ${n}`;
  c.querySelectorAll('.c-dots i').forEach((dot, i) => dot.classList.toggle('on', i === shown));
}

// The long image a scrolling screenshot of the article keeps: the page from the top of the viewport down, the fixed
// pattern running on behind it, the site bar once at the top, and the floating parts once, where they last showed.
function buildLongPage(options = {}) {
  const el = document.createElement('div');
  el.className = 'longpage';
  el.style.cssText = `position:absolute;left:0;top:0;width:${VIEW_W}px;height:9000px;overflow:hidden;background:url(${PHOTOS.topo}) 0 0/480px 480px`;
  const page = buildPage();
  el.appendChild(page);
  el.insertAdjacentHTML('beforeend', siteBar() + '<div class="progress" style="width:0"></div>' + FIXED);
  const bottomParts = [el.querySelector('.listen'), el.querySelector('.help')];
  for (const b of bottomParts) b.style.bottom = 'auto';
  const rail = el.querySelector('.hl-share');
  return {
    el,
    // Called once the image is on the page, where its parts can be measured.
    setRows(rows) {
      for (const b of bottomParts) b.style.top = `${rows - 18 - b.offsetHeight}px`;
      rail.style.top = `${Math.round((VIEW_H - rail.offsetHeight) / 2)}px`;
      setCarousel(el, options.slide ?? 0);
    },
    rectOf: (selector) => rectIn(el, el.querySelector(selector)),
    fixedRects: () => [rail, ...bottomParts].map((p) => rectIn(el, p)),
  };
}

// A rectangle in an element's own unscaled pixels, however the element is shown.
function rectIn(root, node) {
  const o = root.getBoundingClientRect(), r = node.getBoundingClientRect();
  const k = o.width / root.offsetWidth || 1;
  return { x: (r.left - o.left) / k, y: (r.top - o.top) / k, w: r.width / k, h: r.height / k };
}

// One screenful of the article as the window showed it at a scroll position, with the carousel on a given slide.
function buildView(y, slide) {
  const view = document.createElement('div');
  view.className = 'view';
  view.style.cssText = `position:absolute;left:0;width:${VIEW_W}px;height:${VIEW_H}px;overflow:hidden;background:#ece6d8`;
  view.innerHTML = `<div class="pagebg" style="background-image:url(${PHOTOS.topo})"></div>`;
  const page = buildPage();
  page.style.transform = `translateY(${-y}px)`;
  view.appendChild(page);
  view.insertAdjacentHTML('beforeend', siteBar() + FIXED);
  view.slide = slide;
  return view;
}

// What a stitcher that appends each frame's new rows below the last makes of the same scroll: every frame brings its
// floating parts and its piece of the fixed background along, the carousel is cut between two slides, and whatever
// the pointer lit up stays lit. `marks` says where, once the strip is on the page.
function buildNaive(stops, pointer) {
  const rows = VIEW_H + stops[stops.length - 1];
  const el = document.createElement('div');
  el.className = 'longpage naive';
  el.style.cssText = `position:absolute;left:0;top:0;width:${VIEW_W}px;height:${rows}px;overflow:hidden`;
  const chunks = stops.map((y, k) => {
    const top = k ? stops[k - 1] + VIEW_H : 0;
    const height = y + VIEW_H - top;
    const chunk = document.createElement('div');
    chunk.style.cssText = `position:absolute;left:0;top:${top}px;width:${VIEW_W}px;height:${height}px;overflow:hidden`;
    const view = buildView(y, k % SLIDES.length);
    view.style.top = `${height - VIEW_H}px`;
    chunk.appendChild(view);
    el.appendChild(chunk);
    return { chunk, view, top, height };
  });
  const result = {
    el,
    marks: null,
    settle() {
      const fixed = [], hover = [];
      let carousel = null;
      for (const { view, top, height } of chunks) {
        setCarousel(view, view.slide);
        const shown = (r) => {
          const a = Math.max(r.y, top), b = Math.min(r.y + r.h, top + height);
          return b - a > 4 ? { x: r.x, y: a, w: r.w, h: b - a } : null;
        };
        for (const part of view.querySelectorAll('.hl-share, .listen, .help')) {
          const r = shown(rectIn(el, part));
          if (r) fixed.push(r);
        }
        const vr = view.getBoundingClientRect(), k = vr.width / VIEW_W;
        const px = vr.left + pointer[0] * k, py = vr.top + pointer[1] * k;
        for (const h of view.querySelectorAll('.page .hov')) {
          const q = h.getBoundingClientRect();
          if (px < q.left || px >= q.right || py < q.top || py >= q.bottom) continue;
          h.classList.add('is-hover');
          const r = shown(rectIn(el, h));
          if (r) hover.push(r);
        }
        const c = shown(rectIn(el, view.querySelector('[data-carousel] .c-view')));
        if (c) carousel = carousel ? { x: c.x, y: Math.min(carousel.y, c.y), w: c.w, h: Math.max(carousel.y + carousel.h, c.y + c.h) - Math.min(carousel.y, c.y) } : c;
      }
      result.marks = { fixed, hover, carousel };
    },
  };
  return result;
}

// ---------------------------------------------------------------- the chat
const STAGING = () => `<div class="preview"><img src="${PHOTOS.lake}"><div><div class="ps">staging.highline.example</div><div class="pt">Three days on the Alta Via 1</div><div class="pd">Hut to hut from Lago di Braies to Passo Giau.</div></div></div>`;
const NH = ['NH', '#3e7cb1', 'Noor Haddad'], TB = ['TB', '#4d9a6a', 'Theo Brandt'], LM = ['LM', '#a86f45', 'Lina Moretti'], AK = ['AK', '#7b62c9', 'Ari Kade'];
// What the team has said by the time a demo starts, the message that comes in as it starts, and what is said after
// the shot is shared. The editing demo has a conversation of its own, about sketching on the story's photograph.
const CHAT = new URLSearchParams(location.search).get('scene') === 'editing' ? {
  messages: () => [
    [...NH, '9:12 AM', 'Alta Via 1 is up on staging. Photos are final, captions still rough.', STAGING()],
    [...TB, '9:20 AM', 'For Friday’s newsletter I’d like the lake photo drawn on by hand, like we did for Fanes.',
      '<div class="reacts"><span class="react">👍 2</span><span class="react">✏️ 1</span></div>'],
    [...LM, '9:31 AM', 'A boat on the water, the route up to the summit, and the title in script?'],
  ],
  incoming: [...TB, '9:40 AM', 'Ari, could you rough it out on the page itself? Doesn’t need to be neat.'],
  sent: 'Something like this?',
  reply: [...TB, '9:42 AM', 'That’s it. Love the boat, and the purple works.'],
} : {
  messages: () => [
    [...NH, '9:12 AM', 'Layout for the Dolomites piece is on staging. Photos are final, captions still rough.', STAGING()],
    [...TB, '9:20 AM', 'Route card reads well. Could the elevation chart sit right after Day 2?',
      '<div class="reacts"><span class="react">👍 2</span><span class="react">🏔️ 1</span></div>'],
    [...LM, '9:31 AM', 'Moved it, and the carousel now opens on the sunrise.',
      `<div class="thread"><span class="s"><span style="background:#3e7cb1">NH</span><span style="background:#4d9a6a">TB</span></span>3 replies <small>Last reply 9:36 AM</small></div>`],
    [...TB, '9:40 AM', 'Can someone send me how the top of the article looks right now?'],
  ],
  incoming: [...TB, '9:41 AM', 'Just the browser window is enough.'],
  sent: 'Here it is.',
};

function message([ini, color, who, time, text, extra]) {
  return `<div class="msg">${face(ini, color)}<div class="body"><div class="who">${who}<span>${time}</span></div><div class="txt">${text}</div>${extra ?? ''}</div></div>`;
}

function buildRelay() {
  return `
    <div class="titlebar"><div class="logo">${I.chat('#fff', 12)}</div>Relay<div class="search">${I.search()}Search Highline</div>
      <div class="caption"><span>${I.min}</span><span>${I.max}</span><span>${I.close}</span></div></div>
    <div class="rail">
      <div class="ws on" style="background:#efe9dd;color:#1b1c1f;font-family:var(--serif-head);font-size:16px">H</div>
      <div class="ws" style="background:#5b4fd8">S</div>
      <div class="ws add">${I.plus(DIM)}</div>
      <div class="sep"></div>
      <div class="ws icon on2">${I.home('#e9e9ec')}</div>
      <div class="ws icon">${I.dm(DIM)}<i>2</i></div>
      <div class="ws icon">${I.bell(DIM)}</div>
      <div class="me">${face('AK', '#7b62c9', 'face me-face')}</div>
    </div>
    <div class="conv">
      <div class="conv-head"><span class="ch">${I.hash('#e9e9ec')}field-notes</span><span class="grow"></span>
        <div class="stack"><span class="s"><span style="background:#3e7cb1">NH</span><span style="background:#4d9a6a">TB</span><span style="background:#a86f45">LM</span></span>8</div>
        <span class="ib">${I.call}</span><span class="ib">${I.info}</span></div>
      <div class="msgs"><div class="day"><span>Today</span></div>${CHAT.messages().map(message).join('')}
        <div class="incoming" style="height:0;opacity:0">${message(CHAT.incoming)}</div>
        <div class="newwrap" style="height:0;opacity:0"><div class="msg">${face('AK', '#7b62c9')}<div class="body">
          <div class="who">Ari Kade<span>9:41 AM</span></div><div class="txt">${CHAT.sent}</div>
          <div class="attach"><div class="shot"></div><div class="file">${I.image}Screenshot 2026-12-08 094112.png</div></div></div></div></div>
        ${CHAT.reply ? `<div class="reply" style="height:0;opacity:0">${message(CHAT.reply)}</div>` : ''}
      </div>
      <div class="composer"><div class="draft"><div class="dchip"></div></div><div class="ph">Message #field-notes</div><div class="typed"></div>
        <div class="row"><span>${I.plusRound}</span><span>${I.emoji}</span><span>${I.at()}</span><span>${I.clip}</span><span class="grow"></span><span class="send">${I.send}</span></div></div>
      <div class="typing"><b>Theo Brandt</b> is typing<span class="dots">...</span></div>
      <div class="dropzone"><div class="dz"></div><div class="dt"><div class="di">${I.upload}</div>Share in #field-notes</div></div>
    </div>`;
}

// ---------------------------------------------------------------- the browser
function buildBrowser() {
  const tab = (left, width, fav, title, on) => `<div class="tab ${on ? 'on' : ''}" style="left:${left}px;width:${width}px">${fav}<span class="title">${title}</span>${on ? I.x : ''}</div>`;
  const favH = '<div class="fav" style="background:#efe9dd;color:#1b1c1f;font-family:var(--serif-head);font-size:11px">H</div>';
  const favDoc = `<div class="fav" style="background:#2f6fd6">${svg(10, 10, path('M2.5 2.5h5M2.5 5h5M2.5 7.5h3', '#fff', 1.2))}</div>`;
  const favMap = `<div class="fav" style="background:#1d8a7f">${svg(10, 10, path('M1.5 2.8l2.4-1 2.4 1 2.2-1v6.4l-2.2 1-2.4-1-2.4 1z', '#fff', 1))}</div>`;
  return `
    <div class="tabstrip">${tab(8, 214, favH, 'Three days on the Alta Via 1 · Highline', true)}${tab(226, 170, favDoc, 'Issue 18 running order · Docs')}${tab(400, 160, favMap, 'Alta Via 1 · Trail map')}
      <div class="newtab" style="left:566px">${I.plus()}</div>
      <div class="caption"><span>${I.min}</span><span>${I.max}</span><span>${I.close}</span></div></div>
    <div class="toolbar"><span class="ib">${I.back}</span><span class="ib">${I.fwd}</span><span class="ib">${I.reload}</span>
      <div class="omni"><span class="site">${I.lock}</span><span><b>highline.example</b>/routes/alta-via-1</span><span class="grow"></span><span class="ib sm">${I.read}</span><span class="ib sm">${I.star}</span></div>
      <span class="ib"><div class="avatar-s" style="background:#7b62c9">AK</div></span><span class="ib">${I.dots}</span></div>
    <div class="viewport"><div class="pagebg" style="background-image:url(${PHOTOS.topo})"></div>${siteBar()}<div class="progress"></div>${FIXED}<div class="scrollbar"></div></div>`;
}

function buildTaskbar() {
  const g = (body) => svg(24, 24, body);
  const apps = [
    ['', g('<g fill="#4cc2ff"><rect x="3" y="3" width="8.4" height="8.4" rx="1.2"/><rect x="12.6" y="3" width="8.4" height="8.4" rx="1.2"/><rect x="3" y="12.6" width="8.4" height="8.4" rx="1.2"/><rect x="12.6" y="12.6" width="8.4" height="8.4" rx="1.2"/></g>')],
    ['tsearch', `${I.search('#cfcfd4', 15)}<span>Search</span>`],
    ['', g('<rect x="3.5" y="6" width="11" height="12" rx="2" fill="none" stroke="#cfcfd4" stroke-width="1.5"/><rect x="10" y="4" width="10.5" height="12" rx="2" fill="#2b2b30" stroke="#cfcfd4" stroke-width="1.5"/>')],
    ['run focus', g('<circle cx="12" cy="12" r="9.5" fill="#1b7fd6"/><path d="M12 2.5a9.5 9.5 0 0 1 9.4 8.2c-1.5-2-4.4-3.2-7.4-3.2-4.4 0-7.6 2.6-7.6 5.8 0 2.8 2.4 4.8 5.6 4.8 2.6 0 4.6-1.2 5.6-2.6-1 4.1-4.7 7-9 6.9a9.5 9.5 0 0 1 3.4-19.9z" fill="#36c3a9"/>')],
    ['run', g('<path d="M3 7a2 2 0 0 1 2-2h4.6l2 2.2H19a2 2 0 0 1 2 2V18a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z" fill="#e3a82b"/><path d="M3 10h18v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z" fill="#f6c94f"/>')],
    ['run', g('<rect x="2.5" y="2.5" width="19" height="19" rx="5.5" fill="#5b4fd8"/><path d="M7.4 8.8A1.7 1.7 0 0 1 9.1 7.1h5.8a1.7 1.7 0 0 1 1.7 1.7v3.9a1.7 1.7 0 0 1-1.7 1.7h-3.3L9.3 16.6v-2.2h-.2a1.7 1.7 0 0 1-1.7-1.7z" fill="#fff"/>')],
    ['', g('<rect x="3" y="2.5" width="18" height="19" rx="4" fill="#e74c3c"/><circle cx="12" cy="11" r="4.2" fill="none" stroke="#fff" stroke-width="1.8"/><circle cx="12" cy="11" r="1.4" fill="#fff"/>')],
    ['', g('<rect x="2.5" y="4" width="19" height="16" rx="3.5" fill="#2a2b30" stroke="#55565c"/><path d="M7 9.5l2.8 2.6L7 14.7M11.5 15h5" stroke="#e8e9ec" stroke-width="1.5" fill="none" stroke-linecap="round" stroke-linejoin="round"/>')],
  ].map(([cls, body]) => `<div class="${cls}">${body}${cls.includes('run') ? '<i></i>' : ''}</div>`).join('');
  const weather = svg(28, 28, '<circle cx="11" cy="11" r="5.5" fill="#f5b83d"/><path d="M8 22h12.5a4.2 4.2 0 0 0 .4-8.4A6 6 0 0 0 9.6 15.6 3.3 3.3 0 0 0 8 22z" fill="#d6dde6" stroke="#9aa5b3" stroke-width=".8"/>');
  const tray = `${svg(14, 14, path('M3.5 9L7 5.5 10.5 9', '#cfcfd4'))}<div class="lang">ENG<br>US</div>
    <div class="grp">${svg(16, 16, path('M1.5 6.2a9.5 9.5 0 0 1 13 0M3.8 8.8a6.2 6.2 0 0 1 8.4 0M6.1 11.3a2.9 2.9 0 0 1 3.8 0', '#e6e6ea') + '<circle cx="8" cy="13.4" r="1" fill="#e6e6ea"/>')}
      ${svg(16, 16, path('M2.5 6h2.5L8.5 3v10L5 10H2.5zM10.8 5.6a3.4 3.4 0 0 1 0 4.8M12.6 3.8a6 6 0 0 1 0 8.4', '#e6e6ea', 1.2))}
      ${svg(22, 16, '<rect x="1.5" y="4.5" width="17" height="8" rx="2" fill="none" stroke="#e6e6ea" stroke-width="1.1"/><rect x="3" y="6" width="11" height="5" rx="1" fill="#e6e6ea"/><rect x="19" y="7" width="1.6" height="3" rx=".6" fill="#e6e6ea"/>')}</div>
    <div class="clock">9:41 AM<br>12/8/2026</div>`;
  return `<div class="widget">${weather}<div>11°C<small>Mostly sunny</small></div></div><div class="tb-apps">${apps}</div><div class="tray">${tray}</div>`;
}

function place(el, [l, t, r, b]) { Object.assign(el.style, { left: `${l}px`, top: `${t}px`, width: `${r - l}px`, height: `${b - t}px` }); }

function buildDesktop() {
  const desk = document.createElement('div');
  desk.className = 'desk';
  desk.style.setProperty('--mica-img', `url(${PHOTOS.mica})`);
  desk.innerHTML = `<div class="wallpaper" style="background-image:url(${PHOTOS.wallpaper})"></div>
    <div class="win browser">${buildBrowser()}</div><div class="win relay">${buildRelay()}</div><div class="taskbar">${buildTaskbar()}</div>`;
  place(desk.querySelector('.browser'), WIN.browser);
  place(desk.querySelector('.relay'), WIN.chat);
  const viewport = desk.querySelector('.viewport');
  viewport.insertBefore(buildPage(), viewport.querySelector('.hl-bar'));
  return desk;
}

// Scrolls the page, moves its reading bar and scroll bar, turns the carousel, and lights whatever the pointer rests on.
function setScroll(desk, y, t = 0, pointer = null) {
  const viewport = desk.querySelector('.viewport');
  const page = viewport.querySelector(':scope > .page');
  const total = page.offsetHeight;
  page.style.transform = `translateY(${-y}px)`;
  const h = VIEW_H * VIEW_H / total;
  const bar = viewport.querySelector('.scrollbar');
  bar.style.height = `${h}px`;
  bar.style.top = `${HEADER_H + 4 + (y / (total - VIEW_H)) * (VIEW_H - HEADER_H - 8 - h)}px`;
  viewport.querySelector(':scope > .progress').style.width = `${VIEW_W * Math.min(y / (total - VIEW_H), 1)}px`;
  setCarousel(page, carouselAt(t));
  hover(desk, viewport, pointer);
}

// The pointer is in the desktop's own pixels, whatever size the desktop is shown at.
function hover(desk, viewport, pointer) {
  const dr = desk.getBoundingClientRect();
  const k = dr.width / 1280 || 1;
  const x = pointer ? dr.left + pointer.x * k : 0, y = pointer ? dr.top + pointer.y * k : 0;
  const vr = viewport.getBoundingClientRect();
  const inside = pointer && !pointer.hidden && x >= vr.left && x < vr.right && y >= vr.top + HEADER_H * k && y < vr.bottom;
  for (const el of viewport.querySelectorAll('.page .hov')) {
    let on = false;
    if (inside) {
      const r = el.getBoundingClientRect();
      on = x >= r.left && x < r.right && y >= r.top && y < r.bottom;
    }
    if (el.classList.contains('is-hover') !== on) el.classList.toggle('is-hover', on);
  }
}
