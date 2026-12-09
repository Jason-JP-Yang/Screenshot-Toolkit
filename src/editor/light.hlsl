// The AI erase's light, drawn by the graphics card into a layer over the picture. What is painted holds a veil of
// vivid, slowly flowing light, its bands and fine threads running through it, with dust and motes drifting up and now
// and then a spark, inside a crisp edge whose hue runs round it and along which a sheen travels. The hues stay pure: over
// a light picture more of them is laid, over a dark one light is added too, so that it reads on any ground. What was
// just painted flares and settles. Erasing, the flow grows richer as the erase goes on, from the edge inward along its
// own drifting shapes, with nothing marking how far it has come; done, all of it, held a moment. Then, from that very
// light, a front opens within what is painted and spreads out with its shape, reaching every edge at once, uneven and
// grainy so that it crumbles as it goes, and then fades on out through whatever else the erase changes. Ahead of it the
// light flows on unchanged; where it passes, the light breaks into fine glittering particles of its own colors that
// drift out a little and float up, and the erased picture, drawn here over the picture as it still is, shows through
// behind it.
//
// Everything comes from one field of signed distances to the edge of the whole painted area, so sweeps that overlap
// light as one. Lengths are plane pixels unless said. The layer is premultiplied: what is laid over covers the picture,
// and light past that is added to it. Compiled at build time.

cbuffer Frame : register(b0) {
  float4 layer_place;     // xy: the plane point of the layer's corner; z: layer pixels to a plane pixel; w: screen pixels to one, as shown now
  float4 layer_size;      // xy: the layer's pixels; z: pixels to a device independent pixel
  float4 field_place;     // xy: the plane point of the distances' corner; z: cells to a plane pixel; w: the deepest point inside
  float4 field_size;      // xy: cells; z: how far the distances reach past what is painted; w: how far the erased part reaches past it
  float4 clock;           // x: seconds; y: how far the erase has come; z: how much it looks like erasing; w: seconds since it began to give way, below 0 before
  float4 look;            // x: how much shows; y: the seconds a flare takes to settle; z: a particle's shortest life
  float4 timing;          // x: seconds the front takes from the heart of what is painted to the farthest change; y: how much the erased picture shows
  float4 motion;          // x: turns the sheen has run round; y: turns the edge's hue has; z: the flowing light's grain at 100%; w: 1 once the picture under it is in
  float4 sizes;           // On screen: x: half the edge; y: the glow past it, near; z: far; w: the glow within it
  float4 motes;           // On screen: x: the dust's cells; y: the motes'; z: the sparks'; w: seconds the motes have drifted
  float4 mote_sizes;      // On screen: x: dust; y: motes; z: sparks
  float4 erased_place;    // xy: the plane corner of the erased picture; zw: one over its size
  float4 points;          // xy: the plane middle of what is painted; zw: the plane direction that shows as up
  float4 backdrop_place;  // xy: the plane corner of the picture under it; zw: one over its size
  float4 levels;          // x: plane pixels to a pixel of the picture under it; y: its last level; z: the erased picture's last level
  float4 palette[4];      // Cyan, blue, indigo, violet.
};

Texture2D<float> distance_map : register(t0);
Texture2D<float> birth_map : register(t1);
Texture2D<float4> erased_map : register(t2);  // Its colors, and in alpha how much of them takes the picture's place.
Texture2D<float4> backdrop_map : register(t3);
SamplerState smooth_sampler : register(s0);

static const float kTau = 6.2831853;
static const float kPi = 3.14159265;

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

// ---- The field and the picture under it -----------------------------------------------------------------------------

float2 FieldUv(float2 plane) { return (plane - field_place.xy) * field_place.z / field_size.xy; }

float DistanceAt(float2 plane) { return distance_map.SampleLevel(smooth_sampler, FieldUv(plane), 0); }

// From cyan through blue and indigo to violet and back, around a cycle.
float3 Palette(float t) {
  const float u = 1.0 - abs(2.0 * frac(t) - 1.0);
  float3 c = lerp(palette[0].rgb, palette[1].rgb, smoothstep(0.0, 0.34, u));
  c = lerp(c, palette[2].rgb, smoothstep(0.34, 0.67, u));
  return lerp(c, palette[3].rgb, smoothstep(0.67, 1.0, u));
}

float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

// The picture as it was under the light, averaged over `blur` plane pixels.
float3 Backdrop(float2 plane, float blur) {
  const float level = clamp(log2(max(blur / levels.x, 1.0)), 0.0, levels.y);
  return backdrop_map.SampleLevel(smooth_sampler, (plane - backdrop_place.xy) * backdrop_place.zw, level).rgb;
}

// How light the picture is about a point, from 0 dark to 1 light; middling until the picture is in.
float Lightness(float2 plane, float unit) {
  if (motion.w < 0.5) return 0.5;
  return smoothstep(0.30, 0.72, Luma(Backdrop(plane, 12.0 * unit)));
}

// A hue as laid over its ground: pure over a light picture, a little paler over a dark one, where light is added too.
float3 Tint(float3 hue, float lit) { return lerp(lerp(hue, 1.0, 0.18), hue, lit); }

// Lays a color over what is laid so far.
void Lay(inout float4 over, float3 color, float alpha) {
  const float a = saturate(alpha);
  over.rgb = color * a + over.rgb * (1.0 - a);
  over.a = a + over.a * (1.0 - a);
}

// ---- Motes ----------------------------------------------------------------------------------------------------------

// One lattice of motes, `cell` plane pixels wide, drifting `flow` cells for each second of `clock`: at most one to a
// cell, clear of its edges, each of its own size, hue, and twinkle; a spark is a four-pointed star that flashes now and
// then. Returns its hue and how much of it covers here.
float4 MoteLattice(float2 plane, float cell, float size, float density, float2 flow, float clock_seconds, float salt, bool spark) {
  const float2 q = plane / cell - flow * clock_seconds;
  const float2 c = floor(q);
  const float present = saturate((density - Hash12(c + salt)) * 12.0);
  float4 mote = 0.0;
  [branch] if (present > 0.0) {
    const float phase = kTau * Hash12(c + salt + 31.0);
    const float2 wobble = 0.09 * float2(sin(clock_seconds * 0.83 + phase), cos(clock_seconds * 0.61 + phase * 1.7));
    const float2 center = c + 0.27 + 0.46 * Hash22(c + salt + 17.0) + wobble;
    const float own = size * (0.7 + 0.6 * Hash12(c + salt + 47.0));
    const float2 d = (q - center) * cell / own;
    const float rate = 0.5 + 1.2 * Hash12(c + salt + 61.0);
    float shape;
    float twinkle;
    if (spark) {
      shape = exp(-dot(d, d) * 2.2) + 0.55 * (exp(-abs(d.x) * 5.0 - abs(d.y) * 0.85) + exp(-abs(d.y) * 5.0 - abs(d.x) * 0.85));
      const float beat = frac(clock.x * rate * 0.28 + Hash12(c + salt + 73.0));
      twinkle = beat < 0.42 ? pow(sin(beat / 0.42 * kPi), 3.0) : 0.0;
    } else {
      shape = exp(-dot(d, d) * 1.5);
      twinkle = 0.3 + 0.7 * pow(0.5 + 0.5 * sin(clock.x * rate + phase), 2.0);
    }
    mote = float4(Palette(Hash12(c + salt + 89.0)), saturate(shape) * twinkle * present);
  }
  return mote;
}

// A kind of mote at the two lattices nearest its size on screen, blended as the view grows or shrinks, so that zooming
// neither scatters them anew nor lets them crowd. A lattice keeps its motes whichever of the two it is.
float4 Motes(float2 plane, float unit, float cell, float size, float density, float2 flow, float salt, bool spark) {
  const float level = log2(max(unit, 1.0 / 64.0));
  const float low = floor(level);
  const float blend = level - low;
  const float wide = cell * exp2(low);
  const float4 a = MoteLattice(plane, wide, size * unit, density, flow, motes.w, salt + 13.0 * low, spark);
  const float4 b = MoteLattice(plane, wide * 2.0, size * unit, density, flow, motes.w, salt + 13.0 * (low + 1.0), spark);
  const float wa = a.w * (1.0 - blend);
  const float wb = b.w * blend;
  const float w = wa + wb;
  return float4((a.rgb * wa + b.rgb * wb) / max(w, 1e-4), saturate(w));
}

// ---- Giving way -----------------------------------------------------------------------------------------------------

// Where the front has to come to before a point gives way: 0 at the heart of what is painted, rising with the shape so
// that it reaches every edge at once; past the edge, on through whatever else the erase changes, the stronger changes
// first and the faintest last, wherever they lie. Uneven at large, and grainy at its finest, so that it crumbles as it
// goes. The front so opens from within and spreads out to the edges, never across them, and then fades out through the
// rest of the change.
float RevealThreshold(float d, float2 plane, float unit, float changed) {
  const float beyond = saturate(0.5 * saturate(d / max(field_size.w, 1.0)) + 0.5 * (1.0 - changed));
  const float shape = d < 0.0 ? 1.0 - saturate(-d / max(field_place.w, 1.0)) : 1.0 + 0.28 * beyond;
  const float uneven = 0.5 + 0.5 * Fbm(plane / (motion.z * layer_size.z) * 1.6 + 7.0);
  const float grain = Hash12(floor(plane / (1.3 * unit)) + 0.37);
  return shape * 0.86 + 0.08 * uneven + 0.06 * grain;
}

// How wide the front is in the threshold's measure: a couple of pixels on screen.
float RevealFine(float unit) { return clamp(1.6 * unit / max(field_place.w, 1.0), 0.012, 0.08); }

// The front, from well short of anything so that nothing gives way before it sets out, opening gently within and easing
// into the last of the change; and the moment it reaches a threshold.
float RevealFront(float seconds, float fine) {
  const float from = -0.02 - 3.5 * fine;
  const float to = 1.25 + 2.5 * fine;
  const float x = saturate(seconds / timing.x);
  return from + (to - from) * (x * x * (3.0 - 2.0 * x));
}

float RevealTimeOf(float front, float fine) {
  const float from = -0.02 - 3.5 * fine;
  const float to = 1.25 + 2.5 * fine;
  const float y = saturate((front - from) / (to - from));
  return timing.x * (0.5 - sin(asin(1.0 - 2.0 * y) / 3.0));
}

// ---- The light ------------------------------------------------------------------------------------------------------

float4 FullscreenVertex(uint id : SV_VertexID) : SV_Position {
  const float2 uv = float2((id << 1) & 2, id & 2);
  return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 LightPixel(float4 position : SV_Position) : SV_Target {
  const float2 plane = layer_place.xy + position.xy / layer_place.z;
  const float unit = layer_size.z / layer_place.w;  // Plane pixels to a device independent pixel on screen.
  const float t = clock.x;
  const float charge = clock.y;
  const float work = clock.z;
  const float reveal = clock.w;
  const float d = DistanceAt(plane);
  const float s = d / unit;
  const float aa = max(fwidth(s), 0.02);
  const float inside = saturate(0.5 - s / aa);

  float4 over = 0.0;
  float3 glow = 0.0;

  // Giving way, the light holds as it was until the front comes, and there crumbles away, gathering a little just ahead
  // of it; behind it shows the erased picture, laid over the picture as it still is just as it will be laid in.
  float keep = 1.0;
  float ahead = 0.0;
  float4 erased = 0.0;
  [branch] if (reveal >= 0.0) {
    const float2 erased_uv = (plane - erased_place.xy) * erased_place.zw;
    if (all(erased_uv > 0.0) && all(erased_uv < 1.0)) {
      erased = erased_map.SampleLevel(smooth_sampler, erased_uv, clamp(log2(max(1.0 / layer_place.z, 1.0)) - 0.3, 0.0, levels.z));
    }
    // Each grain goes over a couple of pixels on screen; the grains themselves spread the crumbling over a band.
    const float threshold = RevealThreshold(d, plane, unit, erased.a);
    const float fine = RevealFine(unit);
    const float front = RevealFront(reveal, fine);
    keep = smoothstep(front - fine, front + fine, threshold);
    ahead = exp(-max(threshold - front, 0.0) / 0.06) * keep * smoothstep(0.0, 0.15, reveal);
    erased.a *= (1.0 - keep) * timing.y;
  }

  [branch] if (s < 44.0) {
    const float lit = Lightness(plane, unit);
    const float shade = 1.0 - lit;
    const float2 grain = plane / (motion.z * layer_size.z);
    const float age = max(t - birth_map.SampleLevel(smooth_sampler, FieldUv(plane), 0), 0.0);
    const float flare = inside * exp(-age / look.y);
    const float pulse = work * (0.5 + 0.5 * sin(t * kTau / 1.6));

    // The flow: bands and finer threads, bent by noise and drifting.
    const float drift = motes.w * 0.03;
    const float2 warp = float2(Fbm(grain * 1.1 + float2(0.0, drift)), Fbm(grain * 1.1 + float2(5.2, 1.3) - float2(drift, 0.0)));
    const float n = Fbm(grain * 0.9 + warp * 1.6 + drift * 0.5);
    const float fine = Fbm(grain * 2.6 + warp * 2.2 - drift * 0.8);

    // Erasing, the flow grows richer as the erase goes on: from the edge inward, but along its own drifting shapes and
    // softly, so that nothing marks where it has come to; at the end, all of it.
    const float order = 0.6 * saturate(-d / max(field_place.w, 1.0)) + 0.4 * saturate(0.5 + 0.5 * n);
    const float energy = work * inside * smoothstep(-0.22, 0.22, 1.5 * charge - 0.25 - order);
    const float3 hue = Palette(0.30 + 0.45 * n + 0.012 * t + dot(grain, float2(0.08, 0.06)) + 0.04 * energy);
    const float silk = pow(saturate(1.0 - abs(n) * 2.4), 5.0 - 1.2 * energy);
    const float threads = pow(saturate(1.0 - abs(fine) * 4.0), 10.0 - 2.5 * energy);
    const float flow = 0.55 * silk + 0.45 * threads;
    const float shimmer = 0.5 + 0.5 * Noise(grain * 5.0 + float2(t * 0.22, -t * 0.17));

    // A veil of the flowing light in pure hues, more of it where its bands and threads run; over a dark picture, light
    // added too.
    const float veil = inside * (lerp(0.17, 0.26, lit) + lerp(0.12, 0.24, lit) * flow * (1.0 + 0.7 * energy) + 0.05 * shimmer * lit + 0.12 * flare +
                                 energy * lerp(0.06, 0.12, lit));
    Lay(over, Tint(hue, lit), veil);
    glow += inside * (hue * (0.05 + 0.14 * silk) * (1.0 + 1.2 * energy) + lerp(hue, 1.0, 0.5) * threads * 0.15 * (1.0 + 1.4 * energy) +
                      lerp(hue, 1.0, 0.3) * flare * 0.22) * shade;

    // Light gathering just within the edge.
    const float rim = inside * exp(s / sizes.w);
    Lay(over, hue, rim * lerp(0.06, 0.20, lit) * (1.0 + 0.4 * work));
    glow += hue * rim * (0.20 + 0.08 * shimmer + 0.10 * work) * shade;

    // Dust and motes drifting up, thicker and brighter where the flow has taken on light, and sparks flashing among
    // them, kept off the edge.
    const float clear = inside * smoothstep(0.0, 1.6, -s);
    [branch] if (clear > 0.0) {
      const float2 up = points.zw;
      const float2 across = float2(-up.y, up.x);
      const float lift = 1.0 + 0.3 * energy + 0.2 * pulse;
      const float4 dust = Motes(plane, unit, motes.x, mote_sizes.x, 0.32 + 0.30 * energy + 0.15 * flare, up * 0.045 + across * 0.012, 1.0, false);
      const float4 mote = Motes(plane, unit, motes.y, mote_sizes.y, 0.28 + 0.26 * energy + 0.15 * flare, up * 0.028 - across * 0.008, 211.0, false);
      const float4 spark = Motes(plane, unit, motes.z, mote_sizes.z, 0.22 + 0.20 * energy, up * 0.012, 401.0, true);
      Lay(over, Tint(dust.rgb, lit), clear * dust.w * lerp(0.40, 0.62, lit) * lift);
      Lay(over, Tint(mote.rgb, lit), clear * mote.w * lerp(0.50, 0.78, lit) * lift);
      Lay(over, lerp(spark.rgb, 1.0, 0.55 * shade), clear * spark.w * lerp(0.60, 0.92, lit));
      glow += (lerp(dust.rgb, 1.0, 0.5) * dust.w * 0.5 + lerp(mote.rgb, 1.0, 0.45) * mote.w * 0.6 + spark.w * 0.9) * clear * shade * lift;
    }

    // The edge: a crisp line whose hue runs round it and along which a sheen travels, with a slight glow past it.
    const float2 from = plane - points.xy;
    const float turn = atan2(from.y, from.x) / kTau;
    const float3 edge_hue = Palette(turn + motion.y);
    const float sheen = pow(0.5 + 0.5 * cos(kTau * (turn - motion.x)), 24.0);
    const float half_width = sizes.x * (1.0 + 0.45 * sheen + 0.2 * work);
    const float stroke = saturate(0.5 - (abs(s) - half_width) / aa);
    const float past = max(s, 0.0);
    Lay(over, lerp(lerp(edge_hue, 1.0, 0.25 + 0.5 * sheen), edge_hue * 0.88, lit), stroke * lerp(0.85, 0.96, lit));
    glow += lerp(edge_hue, 1.0, 0.4 + 0.4 * sheen) * stroke * (0.45 + 0.70 * sheen + 0.15 * work + 0.10 * pulse) * shade;
    float bloom = (0.16 * exp(-past / sizes.y) + 0.05 * exp(-past / sizes.z)) * (1.0 - inside);
    bloom *= (0.8 + 0.8 * sheen + 0.3 * work) * smoothstep(field_size.z, field_size.z * 0.6, d);
    glow += edge_hue * bloom * shade;
    Lay(over, edge_hue, bloom * lit * 0.4);

    // Just ahead of the front the light gathers a little, as the particles are about to leave it.
    Lay(over, Tint(hue, lit), ahead * inside * lerp(0.04, 0.10, lit));
    glow += lerp(hue, 1.0, 0.3) * ahead * inside * 0.18 * shade;
  }

  over *= keep;
  glow *= keep;
  over.rgb += erased.rgb * erased.a * (1.0 - over.a);
  over.a += erased.a * (1.0 - over.a);
  const float4 color = float4(over.rgb + glow, saturate(over.a + 0.05 * max(glow.r, max(glow.g, glow.b))));
  return color * look.x;
}

// ---- The particles --------------------------------------------------------------------------------------------------

struct ParticleOut {
  float4 position : SV_Position;
  float2 local : TEXCOORD0;
  float4 color : COLOR0;  // Premultiplied, as it covers.
  float4 light : COLOR1;  // rgb: light added at its heart; a: 1 for a star.
};

// One particle, as four corners of a square: a grain of the light that leaves its place as the front passes it,
// drifting out a little the way the front goes and slowing, floating up ever quicker and swirling a little, twinkling,
// and fading.
ParticleOut ParticleVertex(float2 origin : ORIGIN, float4 seed : SEED, uint corner : SV_VertexID) {
  ParticleOut output;
  const float unit = layer_size.z / layer_place.w;
  const float d = DistanceAt(origin);
  const float born = RevealTimeOf(RevealThreshold(d, origin, unit, 1.0), RevealFine(unit));
  const float life = look.z * (0.7 + 0.8 * seed.x);
  const float age = clock.w - born;
  const float a = saturate(age / life);
  const bool alive = age >= 0.0 && age < life;

  // The way the front goes there: out of the shape, across its edge.
  const float apart = 2.0 / field_place.z;
  float2 away = float2(DistanceAt(origin + float2(apart, 0.0)) - DistanceAt(origin - float2(apart, 0.0)),
                       DistanceAt(origin + float2(0.0, apart)) - DistanceAt(origin - float2(0.0, apart)));
  const float span = length(away);
  away = span > 1e-4 ? away / span : float2(cos(seed.y * kTau), sin(seed.y * kTau));
  const float bend = (seed.y - 0.5) * 1.4;
  away = float2(away.x * cos(bend) - away.y * sin(bend), away.x * sin(bend) + away.y * cos(bend));
  const float2 up = points.zw;
  const float2 across = float2(-up.y, up.x);
  const float drifted = (5.0 + 12.0 * seed.z) * unit * 0.4 * (1.0 - exp(-age / 0.4));
  float2 at = origin + away * drifted;
  at += up * (12.0 + 22.0 * seed.w) * unit * age * (0.35 + 0.65 * a);
  at += across * sin(age * (2.6 + 2.0 * seed.x) + seed.w * kTau) * 3.0 * unit * a;
  at += away * cos(age * (2.1 + 1.7 * seed.w) + seed.x * kTau) * 1.5 * unit * a;

  const float size = (0.5 + 1.1 * seed.w * seed.w) * unit * (1.0 - 0.5 * a);
  const bool star = seed.x > 0.9;
  const float reach = star ? 4.0 : 2.2;
  const float2 offset = float2((corner & 1) ? 1.0 : -1.0, (corner & 2) ? 1.0 : -1.0);
  const float2 pixel = (at - layer_place.xy + offset * size * reach) * layer_place.z;
  output.position = alive ? float4(pixel.x / layer_size.x * 2.0 - 1.0, 1.0 - pixel.y / layer_size.y * 2.0, 0.0, 1.0) : float4(2.0, 2.0, 0.0, 1.0);
  output.local = offset * reach;

  // It is the flow's light, in about the flow's hue there, with a little of the picture it lay over as it leaves.
  const float lit = Lightness(origin, unit);
  const float2 grain = origin / (motion.z * layer_size.z);
  const float3 hue = Palette(0.30 + 0.45 * Fbm(grain * 0.9) + 0.012 * clock.x + dot(grain, float2(0.08, 0.06)) + 0.15 * (seed.y - 0.5));
  const float3 light = lerp(lerp(hue, 1.0, 0.35), hue, lit);
  const float3 picture = motion.w > 0.5 ? Backdrop(origin, 2.0 * unit) : light;
  const float3 color = lerp(lerp(picture, light, 0.75), light, smoothstep(0.0, 0.3, a));
  const float twinkle = 0.7 + 0.3 * sin(age * (9.0 + 7.0 * seed.z) + seed.y * kTau);
  const float strength = (alive ? 1.0 : 0.0) * smoothstep(0.0, 0.06, age) * pow(1.0 - a, 1.5) * twinkle * (0.7 + 0.3 * seed.z) * look.x;
  output.color = float4(color * strength, strength);
  output.light = float4(lerp(hue, 1.0, 0.6) * strength * (1.0 - lit) * 0.9, star ? 1.0 : 0.0);
  return output;
}

float4 ParticlePixel(ParticleOut input) : SV_Target {
  const float2 p = input.local;
  float shape = exp(-dot(p, p) * 1.8);
  if (input.light.a > 0.5) shape += 0.55 * (exp(-abs(p.x) * 6.0 - abs(p.y) * 0.8) + exp(-abs(p.y) * 6.0 - abs(p.x) * 0.8));
  const float heart = exp(-dot(p, p) * 5.0);
  return float4(input.color.rgb * shape + input.light.rgb * heart, input.color.a * saturate(shape));
}
