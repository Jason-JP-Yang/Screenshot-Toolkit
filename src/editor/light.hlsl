// The AI erase's light, drawn by the graphics card into a layer over the picture. What is painted holds a faint veil of
// slowly flowing light, fine threads and motes of light drifting in it, under a fine edge with a fainter line just
// within; a band of light sweeps along the edge now and then, and glints twinkle. What was just painted flares and
// settles. While it is erased, the light gathers, a little sooner near the edge but with no front: the threads, motes,
// and glints multiply and brighten as the erase goes on. Done, it breaks up from the middle outward along a fine front,
// into particles of the same light, as the erased picture comes through. Detail carries it, not strength.
//
// Everything comes from one field of signed distances to the edge of the whole painted area, so sweeps that overlap
// light as one. Lengths are plane pixels unless said. Light is added over the picture with little alpha, so that it
// brightens rather than covers; the veil and the old picture are laid over it as usual. Compiled at build time.

cbuffer Frame : register(b0) {
  float4 layer_place;  // xy: the plane point of the layer's corner; z: layer pixels to a plane pixel; w: screen pixels to one
  float4 layer_size;   // xy: the layer's pixels; z: pixels to a device independent pixel at 100%
  float4 field_place;  // xy: the plane point of the distances' corner; z: cells to a plane pixel; w: the deepest point inside
  float4 field_size;   // xy: cells; z: how far the distances reach past what is painted; w: how far the erased part reaches past it
  float4 clock;        // x: seconds; y: how far the erase has come; z: how much it looks like erasing; w: seconds into the reveal, below 0 before
  float4 look;         // x: how much shows; y: the reveal's length; z: the seconds a flare takes to settle; w: a particle's shortest life
  float4 sweep;        // x: seconds between the bands sweeping across, painting; y: erasing; z: the flowing light's grain, at 100%
  float4 sizes;        // On screen: x: the edge; y: the glow past it, near; z: far; w: the glow within it
  float4 glints;       // x: the cells they twinkle in, at 100%; y: their size on screen
  float4 old_place;    // xy: the plane corner of the old picture; zw: one over its size
  float4 middle;       // xy: the plane middle of what is painted
  float4 palette[4];   // Cyan, blue, indigo, violet.
};

Texture2D<float> distance_map : register(t0);
Texture2D<float> birth_map : register(t1);
Texture2D<float4> old_map : register(t2);
SamplerState smooth_sampler : register(s0);

static const float kTau = 6.2831853;

// ---- Noise ----------------------------------------------------------------------------------------------------------

float Hash12(float2 p) {
  float3 p3 = frac(p.xyx * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return frac((p3.x + p3.y) * p3.z);
}

float2 Hash22(float2 p) {
  float3 p3 = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
  p3 += dot(p3, p3.yzx + 33.33);
  return frac((p3.xx + p3.yz) * p3.zy);
}

// Gradient noise, about -1 to 1.
float Noise(float2 p) {
  const float2 i = floor(p);
  const float2 f = p - i;
  const float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  const float a = dot(Hash22(i) * 2.0 - 1.0, f);
  const float b = dot(Hash22(i + float2(1.0, 0.0)) * 2.0 - 1.0, f - float2(1.0, 0.0));
  const float c = dot(Hash22(i + float2(0.0, 1.0)) * 2.0 - 1.0, f - float2(0.0, 1.0));
  const float d = dot(Hash22(i + 1.0) * 2.0 - 1.0, f - 1.0);
  return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y) * 1.4;
}

float Fbm(float2 p) {
  float sum = 0.0;
  float amplitude = 0.5;
  [unroll] for (int i = 0; i < 4; ++i) {
    sum += amplitude * Noise(p);
    p = float2(1.6 * p.x + 1.2 * p.y, -1.2 * p.x + 1.6 * p.y);
    amplitude *= 0.5;
  }
  return sum;
}

// ---- The field ------------------------------------------------------------------------------------------------------

float2 FieldUv(float2 plane) { return (plane - field_place.xy) * field_place.z / field_size.xy; }

float DistanceAt(float2 plane) { return distance_map.SampleLevel(smooth_sampler, FieldUv(plane), 0); }

// From cyan through blue and indigo to violet and back, around a cycle.
float3 Palette(float t) {
  const float u = 1.0 - abs(2.0 * frac(t) - 1.0);
  float3 c = lerp(palette[0].rgb, palette[1].rgb, smoothstep(0.0, 0.34, u));
  c = lerp(c, palette[2].rgb, smoothstep(0.34, 0.67, u));
  return lerp(c, palette[3].rgb, smoothstep(0.67, 1.0, u));
}

// Where the reveal's front has to come to before a point breaks up, from 0 at the deepest point inside to 1 past the
// farthest change, ragged.
float RevealThreshold(float d, float2 grain) {
  const float deepest = max(field_place.w, 1.0);
  const float spread = saturate((d + deepest) / (deepest + max(field_size.w, 1.0)));
  return spread * 0.76 + 0.24 * (0.5 + 0.5 * Fbm(grain * 3.0 + 11.0));
}

float RevealFront(float seconds) { return -0.08 + 1.22 * saturate(seconds / look.y); }

// A four-pointed glint, `d` in units of its size.
float Glint(float2 d) {
  const float core = exp(-dot(d, d) * 3.0);
  const float rays = exp(-abs(d.x) * 7.0 - abs(d.y) * 0.85) + exp(-abs(d.y) * 7.0 - abs(d.x) * 0.85);
  return core + 0.5 * rays;
}

// Glints twinkling in cells laid on the picture, each at its own place and pace, only where painted or just at its edge.
float3 Glints(float2 plane, float unit, float t, float density) {
  const float cell = glints.x * layer_size.z;
  const float2 base = floor(plane / cell);
  const float size = clamp(glints.y * layer_size.z, glints.y * 0.7 * unit, glints.y * 1.5 * unit);
  float3 sum = 0.0;
  [unroll] for (int y = -1; y <= 1; ++y) {
    [unroll] for (int x = -1; x <= 1; ++x) {
      const float2 c = base + float2(x, y);
      if (Hash12(c + 7.13) > density) continue;
      const float2 center = (c + 0.2 + 0.6 * Hash22(c)) * cell;
      if (DistanceAt(center) > 2.0 * unit) continue;
      const float period = 2.6 + 3.4 * Hash12(c + 3.31);
      const float phase = frac(t / period + Hash12(c + 9.77));
      const float twinkle = phase < 0.45 ? pow(saturate(sin(phase * 2.2 * 3.14159265)), 3.0) : 0.0;
      const float own = size * (0.7 + 0.6 * Hash12(c + 1.91));
      sum += lerp(Palette(Hash12(c + 4.41)), 1.0, 0.65) * Glint((plane - center) / own) * twinkle;
    }
  }
  return sum;
}

// Motes of light, one at most to a small cell laid on the picture, each slowly waxing and waning.
float Dust(float2 plane, float unit, float t, float density) {
  const float cell = 9.0 * layer_size.z;
  const float2 c = floor(plane / cell);
  if (Hash12(c + 2.71) > density) return 0.0;
  const float2 center = (c + 0.2 + 0.6 * Hash22(c + 5.3)) * cell;
  const float period = 3.0 + 4.0 * Hash12(c + 8.1);
  const float wax = 0.5 + 0.5 * sin(kTau * (t / period + Hash12(c + 1.3)));
  const float2 d = (plane - center) / (0.75 * unit);
  return exp(-dot(d, d)) * wax * wax;
}

// ---- The light ------------------------------------------------------------------------------------------------------

float4 FullscreenVertex(uint id : SV_VertexID) : SV_Position {
  const float2 uv = float2((id << 1) & 2, id & 2);
  return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 LightPixel(float4 position : SV_Position) : SV_Target {
  const float2 plane = layer_place.xy + position.xy / layer_place.z;
  const float unit = layer_size.z / layer_place.w;  // Plane pixels to a device independent pixel on screen.
  const float d = DistanceAt(plane);
  const float s = d / unit;
  const float aa = max(fwidth(s), 0.02);
  const float t = clock.x;
  const float charge = clock.y;
  const float work = clock.z;
  const float reveal = clock.w;
  const float inside = saturate(0.5 - s / aa);
  const float depth = saturate(-d / max(field_place.w, 1.0));
  const float2 grain = plane / (sweep.z * layer_size.z);

  // Light flowing within, noise bent by noise, drifting slowly, a little less slowly while it erases.
  const float drift = t * lerp(0.022, 0.04, work);
  const float2 warp = float2(Fbm(grain * 1.1 + float2(0.0, drift)), Fbm(grain * 1.1 + float2(5.2, 1.3) - float2(drift, 0.0)));
  const float n = Fbm(grain * 0.9 + warp * 1.6 + drift * 0.5);
  const float3 hue = Palette(0.30 + 0.42 * n + 0.012 * t + dot(grain, float2(0.08, 0.06)));
  const float silk = pow(saturate(1.0 - abs(n) * 2.6), 6.0);
  // Finer threads running through it, bent the same way.
  const float fine = Fbm(grain * 2.6 + warp * 2.2 - drift * 0.8);
  const float threads = pow(saturate(1.0 - abs(fine) * 4.0), 10.0);
  const float shimmer = 0.5 + 0.5 * Noise(grain * 5.0 + float2(t * 0.22, -t * 0.17));

  // Now and then a narrow band of light sweeps slowly across, running along the edge where it crosses it.
  const float along = dot(grain, float2(0.8, 0.6)) * 0.5 - t / lerp(sweep.x, sweep.y, work) + 0.10 * warp.x;
  const float sheen = pow(0.5 + 0.5 * cos(kTau * along), 40.0);

  // Just painted, it flares and settles.
  const float age = max(t - birth_map.SampleLevel(smooth_sampler, FieldUv(plane), 0), 0.0);
  const float flare = inside * exp(-age / look.z);

  // Erasing, the light gathers everywhere at once, a little sooner near the edge, with no front to divide it.
  const float charged = work * smoothstep(0.0, 1.0, saturate(charge * 1.3 - depth * 0.4));

  // Over the picture: a faint veil tinted by the flowing light.
  const float veil = inside * (0.10 + 0.05 * silk + 0.06 * flare + 0.10 * charged);
  float4 over = float4(hue * veil, veil);

  float3 light = 0.0;
  light += hue * inside * silk * (0.10 + 0.10 * charged);
  light += lerp(hue, 1.0, 0.5) * inside * threads * (0.03 + 0.16 * charged);
  light += lerp(hue, 1.0, 0.6) * inside * Dust(plane, unit, t, 0.25 + 0.35 * charged) * (0.18 + 0.25 * charged);
  light += lerp(hue, 1.0, 0.3) * flare * 0.22;
  light += hue * inside * exp(s / sizes.w) * (0.16 + 0.08 * shimmer + 0.10 * charged);

  // The edge: a fine bright line and a fainter one just within it, both lit where the sheen passes.
  const float edge = exp(-(s * s) / (sizes.x * sizes.x));
  const float within = inside * exp(-pow((s + 2.4) / 0.55, 2.0));
  const float breathe = 0.5 + 0.5 * sin(t * kTau * 0.35);
  light += lerp(hue, 1.0, 0.45 + 0.4 * sheen) * edge * (0.42 + 0.75 * sheen + 0.12 * shimmer + 0.12 * work * breathe);
  light += lerp(hue, 1.0, 0.3) * within * (0.08 + 0.25 * sheen);

  // Past the edge, only a slight halo.
  const float past = max(s, 0.0);
  float bloom = (0.16 * exp(-past / sizes.y) + 0.05 * exp(-past / sizes.z)) * (1.0 - inside);
  bloom *= (0.8 + 0.8 * sheen + 0.2 * work) * smoothstep(field_size.z, field_size.z * 0.6, d);
  light += hue * bloom;

  light += Glints(plane, unit, t, lerp(0.10, 0.26, charged)) * 0.6;

  // A little of the edge also tints, so that it shows over white.
  const float tint = saturate(edge * 0.32 + bloom * 0.10);
  over.rgb = hue * tint + over.rgb * (1.0 - tint);
  over.a = tint + over.a * (1.0 - tint);

  if (reveal >= 0.0) {
    const float threshold = RevealThreshold(d, grain);
    const float at = RevealFront(reveal);
    const float keep = smoothstep(at, at + 0.04, threshold);
    const float burst = exp(-pow((threshold - at) / 0.016, 2.0));
    const float flash = exp(-pow((reveal - 0.08) / 0.09, 2.0));
    const float2 old_uv = (plane - old_place.xy) * old_place.zw;
    const float4 old = old_map.SampleLevel(smooth_sampler, old_uv, 0);
    const float has_old = all(old_uv > 0.0) && all(old_uv < 1.0) && old.a > 0.003 ? 1.0 : 0.0;
    // The old picture holds under the light until the front reaches it, and both go together.
    const float old_alpha = has_old * keep;
    over *= keep;
    light *= keep * (1.0 + 0.6 * flash);
    over.rgb += old.rgb * old_alpha * (1.0 - over.a);
    over.a += old_alpha * (1.0 - over.a);
    light += lerp(hue, 1.0, 0.55) * burst * max(has_old, inside) * 0.7;
  }

  float4 color;
  color.rgb = over.rgb + light;
  color.a = saturate(over.a + 0.08 * max(light.r, max(light.g, light.b)));
  return color * look.x;
}

// ---- The particles --------------------------------------------------------------------------------------------------

struct ParticleOut {
  float4 position : SV_Position;
  float2 local : TEXCOORD0;
  float4 color : COLOR0;
  float star : TEXCOORD1;
};

// One particle, as four corners of a square: it leaves its place as the reveal's front passes it, flies outward from the
// middle and drifts up, slowing, turning from the picture's color into the light's, and fades.
ParticleOut ParticleVertex(float2 origin : ORIGIN, float4 seed : SEED, uint corner : SV_VertexID) {
  ParticleOut output;
  const float unit = layer_size.z / layer_place.w;
  const float2 grain = origin / (sweep.z * layer_size.z);
  const float threshold = RevealThreshold(DistanceAt(origin), grain);
  const float born = (threshold + 0.08) / 1.22 * look.y;
  const float life = look.w * (1.0 + seed.x);
  const float age = clock.w - born;
  const float a = saturate(age / life);
  const bool alive = age >= 0.0 && age < life;

  float2 away = origin - middle.xy;
  const float span = length(away);
  away = span > 0.5 ? away / span : float2(cos(seed.y * kTau), sin(seed.y * kTau));
  const float turn = (seed.y - 0.5) * 1.6;
  away = float2(away.x * cos(turn) - away.y * sin(turn), away.x * sin(turn) + away.y * cos(turn));
  const float speed = (24.0 + 110.0 * seed.z) * unit;
  float2 at = origin + away * speed * life * (a - 0.5 * a * a);
  at.y -= (25.0 + 45.0 * seed.w) * unit * age * a;
  at.x += sin(age * 6.0 + seed.w * kTau) * 4.0 * unit * a;

  const float size = (0.85 + 1.8 * seed.w * seed.w) * unit * (1.0 - 0.4 * a);
  const float star = seed.x > 0.82 ? 1.0 : 0.0;
  const float reach = star > 0.5 ? 4.0 : 2.0;
  const float2 offset = float2((corner & 1) ? 1.0 : -1.0, (corner & 2) ? 1.0 : -1.0);
  const float2 pixel = (at - layer_place.xy + offset * size * reach) * layer_place.z;
  output.position = alive ? float4(pixel.x / layer_size.x * 2.0 - 1.0, 1.0 - pixel.y / layer_size.y * 2.0, 0.0, 1.0) : float4(2.0, 2.0, 0.0, 1.0);
  output.local = offset * reach;
  const float3 picture = old_map.SampleLevel(smooth_sampler, (origin - old_place.xy) * old_place.zw, 0).rgb;
  float3 color = lerp(picture, Palette(seed.y + 0.25 * a + 0.1 * clock.x), saturate(0.35 + a * 1.4));
  color = lerp(color, 1.0, (1.0 - saturate(a / 0.15)) * 0.7);
  const float strength = (alive ? 1.0 : 0.0) * pow(1.0 - a, 1.3) * (0.40 + 0.35 * seed.z) * look.x;
  output.color = float4(color * strength, strength);
  output.star = star;
  return output;
}

float4 ParticlePixel(ParticleOut input) : SV_Target {
  const float2 p = input.local;
  float glow = exp(-dot(p, p) * 1.6);
  if (input.star > 0.5) glow += 0.6 * (exp(-abs(p.x) * 6.0 - abs(p.y) * 0.8) + exp(-abs(p.y) * 6.0 - abs(p.x) * 0.8));
  return float4(input.color.rgb * glow, input.color.a * glow * 0.25);
}
