// Renders the pages in this folder to frames in headless Edge over the DevTools protocol, then encodes them with
// ffmpeg: animated AVIFs for the README, seekable MP4s for the website, and stills. Needs Node 22+, Microsoft Edge, and
// an ffmpeg with libsvtav1 on PATH.
//   node render.mjs jobs.json [job-name ...]
// Every job is cut into runs of frames that many pages render at once, each in an Edge of its own, so that no browser
// or GPU process is shared, all composited on the graphics card. The scenes run on a simulated clock, so a run can
// start anywhere and still draw exactly what one page drawing every frame would. A job is encoded as soon as its last
// run is in, while the others go on. Frames and the browser profiles go to %TEMP%\sstk-media. Outputs are written
// where each job's "out" points, relative to this folder; a job's "start" skips that many seconds of its scene.
// SSTK_WORKERS sets how many pages render at once. A job with "motion" also has its frames measured for where the
// website may rest it. --motion measures the frames already rendered and --encode encodes them; neither renders.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL, fileURLToPath } from 'node:url';

const EDGE = process.env.EDGE_PATH || 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const PORT = 9333;
const here = path.dirname(fileURLToPath(import.meta.url));
const work = path.join(os.tmpdir(), 'sstk-media');
const WORKERS = Number(process.env.SSTK_WORKERS) || Math.max(2, Math.min(16, os.cpus().length - 6));

const jobs = JSON.parse(fs.readFileSync(path.resolve(here, process.argv[2] || 'jobs.json'), 'utf8'));
const args = process.argv.slice(3);
const measureOnly = args.includes('--motion');
const encodeOnly = args.includes('--encode');
const only = args.filter((a) => !a.startsWith('--'));
const selected = jobs.filter((j) => !only.length || only.includes(j.name));
const started = Date.now();
const elapsed = () => `${((Date.now() - started) / 1000).toFixed(1)} s`;

fs.mkdirSync(work, { recursive: true });
const edges = [];

function launch(i) {
  const proc = spawn(EDGE, [
    '--headless=new', `--remote-debugging-port=${PORT + i}`, `--user-data-dir=${path.join(work, `edge-${i}`)}`,
    '--hide-scrollbars', '--force-color-profile=srgb', '--no-first-run', '--no-default-browser-check', '--disable-extensions',
    '--allow-file-access-from-files', '--use-angle=d3d11', '--enable-gpu-rasterization', '--ignore-gpu-blocklist', '--force_high_performance_gpu',
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows', 'about:blank',
  ], { stdio: 'ignore' });
  edges.push(proc);
  return proc;
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function pageUrl(i) {
  for (let k = 0; k < 300; k++) {
    try {
      const page = (await (await fetch(`http://127.0.0.1:${PORT + i}/json/list`)).json()).find((t) => t.type === 'page');
      if (page) return page.webSocketDebuggerUrl;
    } catch {}
    await sleep(100);
  }
  throw new Error('Edge did not start');
}

function connect(url) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(url);
    let id = 0;
    const pending = new Map();
    const listeners = new Set();
    ws.onmessage = (event) => {
      const msg = JSON.parse(event.data);
      if (msg.id && pending.has(msg.id)) {
        const { ok, fail } = pending.get(msg.id);
        pending.delete(msg.id);
        msg.error ? fail(new Error(JSON.stringify(msg.error))) : ok(msg.result);
      } else if (msg.method) for (const l of listeners) l(msg);
    };
    ws.onopen = () => resolve({
      send: (method, params = {}, sessionId) => new Promise((ok, fail) => {
        const n = ++id;
        pending.set(n, { ok, fail });
        ws.send(JSON.stringify(sessionId ? { id: n, method, params, sessionId } : { id: n, method, params }));
      }),
      on: (fn) => { listeners.add(fn); return () => listeners.delete(fn); },
      close: () => ws.close(),
    });
    ws.onerror = reject;
  });
}

class Page {
  constructor(cdp) { this.cdp = cdp; this.loaded = null; }
  send(method, params) { return this.cdp.send(method, params); }
  async evaluate(expression) {
    const r = await this.send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) throw new Error(r.exceptionDetails.exception?.description || JSON.stringify(r.exceptionDetails));
    return r.result.value;
  }
  key(job) { return `${job.page}?${job.query || ''}@${job.width}x${job.height}x${job.dpr ?? 2}/${!!job.transparent}`; }
  async load(job) {
    if (this.loaded === this.key(job)) return;
    await this.send('Emulation.setDeviceMetricsOverride', { width: job.width, height: job.height, deviceScaleFactor: job.dpr ?? 2, mobile: false });
    await this.send('Emulation.setDefaultBackgroundColorOverride', job.transparent ? { color: { r: 0, g: 0, b: 0, a: 0 } } : {});
    const url = pathToFileURL(path.join(here, job.page)).href + (job.query ? `?${job.query}` : '');
    const loaded = new Promise((r) => {
      const off = this.cdp.on((m) => { if (m.method === 'Page.loadEventFired') { off(); r(); } });
    });
    await this.send('Page.navigate', { url });
    await loaded;
    await this.evaluate('window.ready');
    this.loaded = this.key(job);
  }
  // Animation frames come as near-lossless JPEG, quicker to make and to move than PNG. Stills stay PNG, since they may
  // be transparent.
  async shot(job) {
    const params = { ...(job.kind === 'still' ? { format: 'png' } : { format: 'jpeg', quality: 96 }), optimizeForSpeed: true, fromSurface: true, captureBeyondViewport: false };
    if (job.clip) params.clip = { ...job.clip, scale: 1 };
    return Buffer.from((await this.send('Page.captureScreenshot', params)).data, 'base64');
  }
}

async function openPage(i) {
  const proc = launch(i);
  const page = new Page(await connect(await pageUrl(i)));
  page.proc = proc;
  await page.send('Page.enable');
  await page.send('Runtime.enable');
  return page;
}

function ffmpeg(args) {
  return new Promise((resolve, reject) => {
    const p = spawn('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-y', ...args], { stdio: ['ignore', 'inherit', 'inherit'] });
    p.on('exit', (code) => (code ? reject(new Error(`ffmpeg exited with ${code}`)) : resolve()));
  });
}

const framesOf = (job) => path.join(work, 'frames', job.name);
const frameFile = (job, f) => path.join(framesOf(job), `f${typeof f === 'number' ? String(f).padStart(4, '0') : f}.jpg`);

async function encode(job) {
  const fade = job.loopFade ?? 0;
  const inputs = ['-framerate', String(job.fps), '-i', frameFile(job, '%04d')];
  let graph = '[0]format=rgb24[v]';
  if (fade > 0) {
    inputs.push('-loop', '1', '-framerate', String(job.fps), '-t', String(fade + 0.1), '-i', frameFile(job, 0));
    graph = `[0]format=rgb24[a];[1]format=rgb24[b];[a][b]xfade=transition=fade:duration=${fade}:offset=${(job.duration - fade).toFixed(3)}[v]`;
  }
  const out = path.resolve(here, job.out);
  fs.mkdirSync(path.dirname(out), { recursive: true });
  const scale = job.outWidth ? `scale=${job.outWidth}:-2:flags=lanczos` : 'scale=iw:ih';
  if (out.endsWith('.avif')) {
    // For the README: AV1 in full color at the rendered size, looping, every frame lasting exactly one tick.
    await ffmpeg([...inputs, '-filter_complex', `${graph};[v]${scale}:out_color_matrix=bt709:out_range=tv,format=yuv420p[o]`, '-map', '[o]',
      '-c:v', 'libsvtav1', '-preset', String(job.preset ?? 4), '-crf', String(job.crf ?? 30), '-g', String(job.fps * 5),
      '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'iec61966-2-1', '-color_range', 'tv',
      '-movie_timescale', String(job.fps), '-loop', '0', out]);
  } else if (job.scrub) {
    // For the website, where the scroll sets the time: no sound, no frames that refer ahead, and a key frame every
    // second, from which the website decodes a second at a time in either direction. x264 at its slower preset keeps
    // more of the frames than the graphics card's encoder did at a key frame every six frames, at under half the size.
    const codec = ['-c:v', 'libx264', '-preset', job.preset ?? 'slower', '-crf', String(job.crf ?? 27)];
    const gop = String(job.gop ?? job.fps);
    // A long demo is cut into parts at the times in `split`, each its own file named by "{n}" in "out", since the website's
    // host serves no file over 25 MiB.
    const count = Math.round(job.duration * job.fps);
    const cuts = [0, ...(job.split || []).map((t) => Math.round(t * job.fps)), count];
    const parts = cuts.slice(1).map((to, i) => ({ from: cuts[i], to, out: path.resolve(here, job.out.replace('{n}', String(i + 1))) }));
    await Promise.all([
      ...parts.map((p) => ffmpeg(['-framerate', String(job.fps), '-start_number', String(p.from), '-i', frameFile(job, '%04d'), '-frames:v', String(p.to - p.from),
        '-vf', `format=rgb24,${scale}:out_color_matrix=bt709:out_range=tv,format=yuv420p`, '-an', ...codec,
        '-g', gop, '-keyint_min', gop, '-sc_threshold', '0', '-bf', '0', '-profile:v', 'high', '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-movflags', '+faststart', p.out])),
      job.poster ? ffmpeg(['-i', frameFile(job, 0), '-vf', scale, '-q:v', '3', path.resolve(here, job.poster)]) : null,
    ]);
    for (const p of parts) console.log(`${elapsed()}  ${job.name} -> ${path.relative(here, p.out)} ${(fs.statSync(p.out).size / 1048576).toFixed(2)} MB`);
    return;
  } else {
    // H.264 with a silent stereo track, which Instagram and most players expect.
    const audio = inputs.filter((a) => a === '-i').length;
    await ffmpeg([...inputs, '-f', 'lavfi', '-t', String(job.duration), '-i', 'anullsrc=r=48000:cl=stereo', '-filter_complex',
      `${graph};[v]${scale}:out_color_matrix=bt709:out_range=tv,format=yuv420p[o]`,
      '-map', '[o]', '-map', `${audio}:a`, '-c:v', 'libx264', '-preset', 'slow', '-crf', '15', '-profile:v', 'high', '-r', String(job.fps),
      '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-c:a', 'aac', '-b:a', '128k', '-shortest', '-movflags', '+faststart', out]);
  }
  console.log(`${elapsed()}  ${job.name} -> ${job.out} ${(fs.statSync(out).size / 1048576).toFixed(2)} MB`);
}

// Where a demo may rest. The website plays a demo unit by unit, each from one resting frame to the next at no less than
// its own speed, so a scroll never stops it in the middle of a movement. A unit is one action of the scene: the scene
// tells when each of its events happens and when the pointer moves, a stroke is drawn, or the page scrolls. Between
// one action and the next, the demo rests on the latest frame that moves least, after what the last action set
// going has settled, and never while the pointer is on its way or a stroke is being drawn; actions closer together
// than MIN_UNIT make one unit. Every frame's change from the one before is measured for this, and runs of frames that
// barely change are stills, which the website passes through at once. The result goes into the website's
// media/motion.js under the job's "motion".
const MOTION = path.resolve(here, '../../web/media/motion.js');
const QUIET = 0.005, STILL = 6, MIN_UNIT = 0.25;
let motionWrite = Promise.resolve();

async function marksOf(job, slot) {
  const page = await openPage(slot);
  try {
    await page.load(job);
    return await page.evaluate('window.marks()');
  } finally {
    page.cdp.close();
    page.proc.kill();
  }
}

function changes(job) {
  return new Promise((resolve, reject) => {
    const p = spawn('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-framerate', String(job.fps), '-i', frameFile(job, '%04d'),
      '-vf', 'scale=400:250:flags=area,format=gray,tblend=all_mode=difference,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=-',
      '-f', 'null', '-'], { stdio: ['ignore', 'pipe', 'inherit'] });
    let text = '';
    p.stdout.on('data', (d) => { text += d; });
    p.on('exit', (code) => (code ? reject(new Error(`ffmpeg exited with ${code}`))
      : resolve([0, ...[...text.matchAll(/YAVG=([\d.]+)/g)].map((m) => Number(m[1]))])));
  });
}

function rests(e, fps, marks) {
  const n = e.length, minF = Math.round(MIN_UNIT * fps);
  const quiet = (f) => e[f] < QUIET && (f + 1 >= n || e[f + 1] < QUIET);
  const stills = [];
  for (let f = 0; f < n;) {
    if (!quiet(f)) { f++; continue; }
    let g = f;
    while (g + 1 < n && quiet(g + 1)) g++;
    if (g - f + 1 >= STILL) stills.push([f, g]);
    f = g + 1;
  }
  // Resting on a frame shows the motion into it and out of it.
  const cost = (f) => Math.max(e[f - 1] ?? 0, e[f], e[f + 1] ?? 0, e[f + 2] ?? 0);
  const busy = new Uint8Array(n);
  for (const [a, b] of marks.spans) for (let f = Math.floor(a * fps) + 1; f < Math.ceil(b * fps); f++) if (f >= 0 && f < n) busy[f] = 1;
  const bounds = [...new Set([0, n - 1, ...marks.times.map((t) => clamp(Math.floor(t * fps), 0, n - 1))])].sort((x, y) => x - y);
  const out = new Set([0, n - 1]);
  for (const [a, b] of stills) { out.add(a); out.add(b); }
  let last = 0;
  for (let k = 0; k + 1 < bounds.length; k++) {
    const lo = bounds[k] + 1, hi = bounds[k + 1];
    let low = Infinity;
    for (let f = lo; f <= hi; f++) if (!busy[f]) low = Math.min(low, cost(f));
    if (low === Infinity) continue;
    let pick = -1;
    for (let f = hi; f >= lo && pick < 0; f--) if (!busy[f] && cost(f) <= low * 1.1 + 1e-3) pick = f;
    if (pick - last < minF || n - 1 - pick < minF) continue;
    out.add(pick);
    last = pick;
  }
  return { fps, frames: n, rests: [...out].sort((x, y) => x - y), stills };
}

const clamp = (v, a, b) => Math.min(Math.max(v, a), b);

let motionSlot = 40;
async function motion(job) {
  const marks = await marksOf(job, motionSlot++);
  const data = rests(await changes(job), job.fps, marks);
  motionWrite = motionWrite.then(() => {
    let all = {};
    try {
      const text = fs.readFileSync(MOTION, 'utf8');
      all = JSON.parse(text.slice(text.indexOf('{'), text.lastIndexOf('}') + 1));
    } catch {}
    all[job.motion] = data;
    fs.writeFileSync(MOTION, `// Where each demo may rest, measured by docs/media/source/render.mjs.\nwindow.SSTK_MOTION = ${JSON.stringify(all)};\n`);
  });
  await motionWrite;
  console.log(`${elapsed()}  ${job.name} -> ${data.rests.length} rests, ${data.stills.length} stills`);
}

async function still(page, job) {
  await page.load(job);
  for (const t of job.times || [job.time]) {
    if (t !== undefined) await page.evaluate(`frame(${t})`);
    if (job.eval) console.log(JSON.stringify(await page.evaluate(job.eval)));
    const out = path.resolve(here, job.out.replace('{t}', String(t)));
    fs.mkdirSync(path.dirname(out), { recursive: true });
    const png = await page.shot(job);
    if (out.endsWith('.png')) fs.writeFileSync(out, png);
    else {
      // A photograph-heavy still is smaller as WebP or JPEG; the PNG is only a step on the way.
      const tmp = path.join(work, `${job.name}-${t}.png`);
      fs.writeFileSync(tmp, png);
      await ffmpeg(['-i', tmp, ...(out.endsWith('.webp') ? ['-c:v', 'libwebp', '-quality', String(job.quality ?? 84)] : ['-q:v', '3']), out]);
    }
  }
  console.log(`${elapsed()}  ${job.name} -> ${job.out}`);
}

async function run() {
  if (measureOnly || encodeOnly) {
    await Promise.all([
      ...(measureOnly ? selected.filter((j) => j.motion).map(motion) : []),
      ...(encodeOnly ? selected.filter((j) => j.kind !== 'still' && j.out).map(encode) : []),
    ]);
    return;
  }
  const animated = selected.filter((j) => j.kind !== 'still' && !j.encodeOnly);
  const total = animated.reduce((n, j) => n + Math.round(j.duration * j.fps), 0);
  // Runs of frames, longest jobs first, a few per page so the pages finish together.
  const size = Math.max(12, Math.ceil(total / (WORKERS * 3)));
  const tasks = [];
  const left = new Map();
  for (const job of selected.filter((j) => j.kind === 'still')) tasks.push({ job, still: true });
  for (const job of [...animated].sort((a, b) => b.duration * b.fps - a.duration * a.fps)) {
    const count = Math.round(job.duration * job.fps);
    fs.rmSync(framesOf(job), { recursive: true, force: true });
    fs.mkdirSync(framesOf(job), { recursive: true });
    const runs = Math.ceil(count / size);
    left.set(job, runs);
    for (let r = 0; r < runs; r++) tasks.push({ job, from: Math.floor((r * count) / runs), to: Math.floor(((r + 1) * count) / runs) });
  }
  const encodes = selected.filter((j) => j.encodeOnly).map(encode);
  const pages = await Promise.all(Array.from({ length: Math.min(WORKERS, tasks.length) }, (_, i) => openPage(i)));
  console.log(`${elapsed()}  ${pages.length} pages, ${total} frames in ${tasks.length} runs`);
  await Promise.all(pages.map(async (page) => {
    for (;;) {
      // Stay with the job already loaded while it has runs left.
      let i = tasks.findIndex((t) => page.loaded && page.key(t.job) === page.loaded);
      if (i < 0) i = 0;
      const task = tasks.splice(i, 1)[0];
      if (!task) return;
      const { job } = task;
      if (task.still) { await still(page, job); continue; }
      await page.load(job);
      const writes = [];
      for (let f = task.from; f < task.to; f++) {
        await page.evaluate(`frame(${((job.start ?? 0) + f / job.fps).toFixed(5)})`);
        writes.push(fs.promises.writeFile(frameFile(job, f), await page.shot(job)));
      }
      await Promise.all(writes);
      left.set(job, left.get(job) - 1);
      if (left.get(job) === 0) {
        console.log(`${elapsed()}  ${job.name}: ${Math.round(job.duration * job.fps)} frames`);
        if (job.out) encodes.push(encode(job));
        if (job.motion) encodes.push(motion(job));
      }
    }
  }));
  for (const page of pages) page.cdp.close();
  for (const e of edges) e.kill();
  await Promise.all(encodes);
  console.log(`${elapsed()}  done`);
}

run().then(() => process.exit(0), (e) => { console.error(e); for (const p of edges) p.kill(); process.exit(1); });
