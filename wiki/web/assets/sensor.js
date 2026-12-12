// The hero's backdrop: a sensor of porcelain dots on graphite. Dots swell and turn cobalt near the pointer, and a
// capture sends a shutter wave across them.
const Sensor = (() => {
  const canvas = document.querySelector('[data-sensor]');
  const none = { ripple() {}, capture() { return null; }, setFade() {} };
  if (!canvas) return none;
  const gl = canvas.getContext('webgl', { antialias: false, alpha: false, depth: false, stencil: false, powerPreference: 'low-power' });
  if (!gl) return none;

  const vertex = 'attribute vec2 p; void main() { gl_Position = vec4(p, 0.0, 1.0); }';
  const fragment = `
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform vec2 uRes;
uniform float uTime;
uniform float uDpr;
uniform float uFade;
uniform vec3 uPointer;
uniform vec4 uRip[4];

float hash(vec2 p) {
  p = fract(p * vec2(234.34, 435.345));
  p += dot(p, p + 34.23);
  return fract(p.x * p.y);
}

float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), u.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

void main() {
  float sp = 15.0 * uDpr;
  vec2 cell = floor(gl_FragCoord.xy / sp);
  vec2 c = (cell + 0.5) * sp;
  vec2 d = gl_FragCoord.xy - c;
  float t = uTime;
  float n = noise(cell * 0.045 + vec2(t * 0.06, t * 0.025)) * 0.65 + noise(cell * 0.13 - vec2(t * 0.04, -t * 0.07)) * 0.35;
  float field = smoothstep(0.44, 0.92, n);
  float unit = uRes.y;
  float pd = length(c - uPointer.xy) / unit;
  float near = exp(-pd * pd * 24.0) * uPointer.z;
  float ring = 0.0;
  for (int i = 0; i < 4; i++) {
    vec4 r = uRip[i];
    float age = t - r.z;
    if (r.w <= 0.0 || age < 0.0 || age > 3.2) continue;
    float rd = length(c - r.xy) / unit;
    float band = exp(-pow((rd - age * 1.05) * 10.0, 2.0));
    ring += band * exp(-age * 1.2) * r.w;
  }
  ring = min(ring, 1.0);
  float hot = step(0.988, hash(cell + 7.13)) * (0.5 + 0.5 * sin(t * 1.7 + hash(cell) * 6.2832));
  float rad = sp * (0.07 + 0.12 * field + 0.2 * near + 0.24 * ring);
  float dotA = 1.0 - smoothstep(rad - 0.8, rad + 0.8, length(d));
  float level = clamp(0.07 + 0.3 * field + 0.55 * near + 0.8 * ring + 0.35 * hot, 0.0, 1.0);
  float lift = 0.38 + 0.62 * smoothstep(0.0, 0.55, gl_FragCoord.y / uRes.y);
  vec3 ground = vec3(0.0549, 0.0588, 0.0667);
  vec3 porcelain = vec3(0.953, 0.949, 0.937);
  vec3 cobalt = vec3(0.239, 0.353, 1.0);
  vec3 ink = mix(porcelain, cobalt, clamp(near * 1.2 - ring * 0.6, 0.0, 1.0));
  gl_FragColor = vec4(mix(ground, ink, dotA * level * lift * uFade), 1.0);
}`;

  function shader(type, source) {
    const s = gl.createShader(type);
    gl.shaderSource(s, source);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
    return s;
  }
  let program;
  try {
    program = gl.createProgram();
    gl.attachShader(program, shader(gl.VERTEX_SHADER, vertex));
    gl.attachShader(program, shader(gl.FRAGMENT_SHADER, fragment));
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
  } catch (e) {
    console.warn(e);
    return none;
  }
  gl.useProgram(program);
  const buffer = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, -1, 1, 1, -1, 1, 1]), gl.STATIC_DRAW);
  const loc = gl.getAttribLocation(program, 'p');
  gl.enableVertexAttribArray(loc);
  gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, 0, 0);
  const u = {};
  for (const name of ['uRes', 'uTime', 'uDpr', 'uFade', 'uPointer', 'uRip']) u[name] = gl.getUniformLocation(program, name);

  const ripples = new Float32Array(16);
  let nextRipple = 0;
  let dpr = 1, visible = true, fade = 1, running = false;
  const pointer = { x: -1e4, y: -1e4, tx: -1e4, ty: -1e4, on: 0, target: 0 };
  const start = performance.now();
  const seconds = () => (performance.now() - start) / 1000;

  function resize() {
    dpr = Math.min(window.devicePixelRatio || 1, 2);
    const w = Math.max(1, Math.round(canvas.clientWidth * dpr)), h = Math.max(1, Math.round(canvas.clientHeight * dpr));
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    gl.viewport(0, 0, canvas.width, canvas.height);
  }

  function toCanvas(x, y) {
    const r = canvas.getBoundingClientRect();
    return [(x - r.left) * dpr, (r.bottom - y) * dpr];
  }

  let last = 0;
  function draw() {
    const now = seconds();
    const dt = Math.min(now - (last || now), 0.1);
    last = now;
    const k = 1 - Math.exp(-dt * 9);
    pointer.x += (pointer.tx - pointer.x) * (pointer.x < -9e3 ? 1 : k);
    pointer.y += (pointer.ty - pointer.y) * (pointer.y < -9e3 ? 1 : k);
    pointer.on += (pointer.target - pointer.on) * (1 - Math.exp(-dt * 4));
    gl.uniform2f(u.uRes, canvas.width, canvas.height);
    gl.uniform1f(u.uTime, now);
    gl.uniform1f(u.uDpr, dpr);
    gl.uniform1f(u.uFade, fade);
    gl.uniform3f(u.uPointer, pointer.x, pointer.y, pointer.on);
    gl.uniform4fv(u.uRip, ripples);
    gl.drawArrays(gl.TRIANGLES, 0, 6);
  }

  function loop() {
    if (!visible) { running = false; return; }
    draw();
    requestAnimationFrame(loop);
  }
  function wake() {
    if (running || !visible) return;
    running = true;
    requestAnimationFrame(loop);
  }

  resize();
  new ResizeObserver(resize).observe(canvas);
  new IntersectionObserver(([entry]) => { visible = entry.isIntersecting; wake(); }).observe(canvas);
  const hero = canvas.parentElement;
  hero.addEventListener('pointermove', (e) => {
    if (e.pointerType === 'touch') return;
    [pointer.tx, pointer.ty] = toCanvas(e.clientX, e.clientY);
    if (pointer.x < -9e3) { pointer.x = pointer.tx; pointer.y = pointer.ty; }
    pointer.target = 1;
  });
  hero.addEventListener('pointerleave', () => { pointer.target = 0; });
  wake();

  return {
    ripple(x, y, strength = 1) {
      const [cx, cy] = toCanvas(x, y);
      ripples.set([cx, cy, seconds(), strength], nextRipple * 4);
      nextRipple = (nextRipple + 1) % 4;
      wake();
    },
    capture() {
      draw();
      return canvas.toDataURL('image/png');
    },
    setFade(value) { fade = value; },
  };
})();
