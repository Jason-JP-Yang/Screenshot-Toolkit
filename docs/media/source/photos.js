// The demos' photographs are real ones from Unsplash (see NOTICE). The article page's fixed background is a seamless
// topographic pattern drawn here, seeded, so every frame and every long image agrees.
function seeded(seed) {
  return () => {
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// Value noise on a 256 lattice. With a period it wraps, which makes tileable textures.
function valueNoise(seed) {
  const random = seeded(seed);
  const table = new Float32Array(256 * 256);
  for (let i = 0; i < table.length; i++) table[i] = random();
  return (x, y, period = 256) => {
    const xi = Math.floor(x), yi = Math.floor(y);
    const xf = x - xi, yf = y - yi;
    const u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
    const at = (a, b) => table[(((b % period) + period) % period) * 256 + (((a % period) + period) % period)];
    const top = at(xi, yi) + (at(xi + 1, yi) - at(xi, yi)) * u;
    const bottom = at(xi, yi + 1) + (at(xi + 1, yi + 1) - at(xi, yi + 1)) * u;
    return top + (bottom - top) * v;
  };
}

function fbm(noise, x, y, octaves = 5, period = 0) {
  let sum = 0, amp = 0.5, freq = 1, norm = 0;
  for (let o = 0; o < octaves; o++) {
    sum += amp * (period ? noise(x * freq, y * freq, period * freq) : noise(x * freq, y * freq));
    norm += amp; amp *= 0.5; freq *= 2;
  }
  return sum / norm;
}

const mix = (a, b, t) => a + (b - a) * t;
const mix3 = (a, b, t) => [mix(a[0], b[0], t), mix(a[1], b[1], t), mix(a[2], b[2], t)];
const sstep = (a, b, x) => { const t = Math.min(Math.max((x - a) / (b - a), 0), 1); return t * t * (3 - 2 * t); };

// Contour lines over a seamless height field: thin ones every step, every fourth heavier, on warm map paper.
function topoTile(size, seed = 17) {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = size;
  const ctx = canvas.getContext('2d');
  const image = ctx.createImageData(size, size);
  const noise = valueNoise(seed);
  const period = 4;
  const field = (x, y) => fbm(noise, (x / size) * period, (y / size) * period, 4, period) * 16;
  const paper = [236, 230, 216], thin = [196, 184, 160], heavy = [150, 132, 104];
  const grain = seeded(seed * 7 + 3);
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const v = field(x, y);
      const gx = field(x + 0.5, y) - field(x - 0.5, y), gy = field(x, y + 0.5) - field(x, y - 0.5);
      const width = Math.hypot(gx, gy) || 1e-3;
      const f = v - Math.floor(v);
      const major = Math.floor(v + 0.5) % 4 === 0;
      const line = 1 - sstep(major ? 0.7 : 0.45, major ? 1.6 : 1.15, Math.min(f, 1 - f) / width);
      const c = mix3(paper, major ? heavy : thin, line);
      const g = (grain() - 0.5) * 4;
      const i = (y * size + x) * 4;
      image.data[i] = c[0] + g; image.data[i + 1] = c[1] + g; image.data[i + 2] = c[2] + g; image.data[i + 3] = 255;
    }
  }
  ctx.putImageData(image, 0, 0);
  return canvas.toDataURL('image/png');
}

const PHOTO_FILES = ['wallpaper', 'lake', 'cabin', 'forest', 'ridge', 'meadow', 'village', 'snowlake', 'boots'];
const PHOTOS = {};
const PHOTO_IMAGES = {};
const PHOTO_BASE = (document.currentScript && document.currentScript.src.replace(/[^/]*$/, '')) || '';

// Mica, as Windows draws it: the wallpaper blurred once, which title bars and the taskbar show where they stand. A
// live backdrop blur would cost every frame, in every thumbnail's copy of the desktop.
function micaOf(img) {
  const c = document.createElement('canvas');
  c.width = 1280; c.height = 800;
  const ctx = c.getContext('2d');
  ctx.filter = 'blur(36px) saturate(1.6)';
  ctx.drawImage(img, -80, -50, 1440, 900);
  return c.toDataURL('image/jpeg', 0.9);
}

// Resolves once every photograph is decoded and the pattern drawn, so no frame is taken with a picture missing.
async function loadPhotos() {
  for (const name of PHOTO_FILES) PHOTOS[name] = `${PHOTO_BASE}photos/${name}.jpg`;
  PHOTOS.topo = topoTile(480);
  const images = await Promise.all(Object.entries(PHOTOS).map(async ([name, src]) => {
    const img = new Image();
    img.src = src;
    await img.decode().catch(() => {});
    PHOTO_IMAGES[name] = img;
    return [name, img];
  }));
  PHOTOS.mica = micaOf(Object.fromEntries(images).wallpaper);
  const mica = new Image();
  mica.src = PHOTOS.mica;
  await mica.decode().catch(() => {});
}
