#include "sstk/editor/brush.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace sstk {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kPieceLength = 0.75f;  // The path between points is walked in straight pieces this long.
constexpr float kLeast = 0.0005f;

const config::BrushTuning& TuningOf(Tool tool) {
  return IsInk(tool) ? config::kBrushTuning[static_cast<int>(tool)] : config::kEraserTuning;
}

// A pixel keeps the strongest coverage it got, so a stroke is even however often it crosses itself. Graphite, wax,
// and wet ink also add this much with each mark over it, which darkens without filling the paper's hollows.
float LayerOf(Tool tool) {
  switch (tool) {
    case Tool::kPencil:
      return config::kPencilLayer;
    case Tool::kCrayon:
      return config::kCrayonLayer;
    case Tool::kBrush:
      return config::kBrushPool;
    default:
      return 0.0f;
  }
}

bool Multiplies(Tool tool) { return tool == Tool::kHighlighter; }

float Smoothstep(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

float Lattice(int x, int y, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
}

float Noise(float x, float y, uint32_t seed) {
  const float fx = std::floor(x);
  const float fy = std::floor(y);
  const int ix = static_cast<int>(fx);
  const int iy = static_cast<int>(fy);
  const float tx = x - fx;
  const float ty = y - fy;
  const float sx = tx * tx * (3.0f - 2.0f * tx);
  const float sy = ty * ty * (3.0f - 2.0f * ty);
  const float top = Lattice(ix, iy, seed) + (Lattice(ix + 1, iy, seed) - Lattice(ix, iy, seed)) * sx;
  const float bottom = Lattice(ix, iy + 1, seed) + (Lattice(ix + 1, iy + 1, seed) - Lattice(ix, iy + 1, seed)) * sx;
  return top + (bottom - top) * sy;
}

// Two sizes of paper tooth, fixed to the picture.
float Grain(float x, float y, float size, uint32_t seed) {
  return 0.62f * Noise(x / size, y / size, seed) + 0.38f * Noise(x / (size * 2.7f), y / (size * 2.7f), seed + 17u);
}

PointF CatmullRom(const InkPoint& a, const InkPoint& b, const InkPoint& c, const InkPoint& d, float t) {
  const float t2 = t * t;
  const float t3 = t2 * t;
  const auto blend = [&](float p0, float p1, float p2, float p3) {
    return 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3);
  };
  return PointF{blend(a.x, b.x, c.x, d.x), blend(a.y, b.y, c.y, d.y)};
}

// Plane pixels per device independent pixel on screen, as the hand moved.
float Hand(const Stroke& stroke) { return std::max(stroke.scale, 0.1f) / std::max(stroke.zoom, 0.01f); }

// How much an end of a mouse's stroke was flicked, from 0 to 1: moving fast there, without resting before it moved or
// after it stopped. Below 0 while its points do not tell yet.
float Flick(const Stroke& stroke, bool tail, bool finished) {
  const std::vector<InkPoint>& points = stroke.points;
  const size_t count = points.size();
  if (count == 0) return finished ? 0.0f : -1.0f;
  const auto at = [&](size_t i) -> const InkPoint& { return points[tail ? count - 1 - i : i]; };
  const float hand = Hand(stroke);
  const InkPoint& rest = at(0);
  size_t i = 1;
  while (i < count && std::hypot(at(i).x - rest.x, at(i).y - rest.y) < config::kFlickStir * hand) ++i;
  if (i == count) return finished ? 0.0f : -1.0f;
  const float rested = static_cast<float>(std::fabs(at(i).time - rest.time));
  const float calm = 1.0f - Smoothstep(config::kFlickRestShort, config::kFlickRestLong, rested);
  if (calm <= 0.0f) return 0.0f;
  const float reach = config::kFlickReach * hand;
  float path = 0.0f;
  size_t j = i;
  for (; j + 1 < count && path < reach; ++j) path += std::hypot(at(j + 1).x - at(j).x, at(j + 1).y - at(j).y);
  if (path < reach && !finished) return -1.0f;
  const double span = std::fabs(at(j).time - at(i).time);
  const float speed = span > 1e-4 ? path / static_cast<float>(span) / hand : (path > 0.0f ? config::kFlickFast : 0.0f);
  return calm * Smoothstep(config::kFlickSlow, config::kFlickFast, speed);
}

// The share of the width left `along` into an end, by how much it was flicked.
float Narrowing(const Stroke& stroke, float flick, float along) {
  const float reach = TuningOf(stroke.tool).taper * stroke.width;
  return 1.0f - flick * (1.0f - config::kTaperTip) * (1.0f - Smoothstep(0.0f, reach, along));
}

// A mouse has no pressure, so the ink pen and the brush thin with its speed instead, and the eraser grows with it.
bool ThinsWithSpeed(const Stroke& stroke) {
  return stroke.mouse && (stroke.tool == Tool::kPen || stroke.tool == Tool::kBrush || stroke.tool == Tool::kEraser);
}

// The share of the width a mouse moving at `speed`, plane pixels a second, gives.
float ThinFor(const Stroke& stroke, float speed) {
  switch (stroke.tool) {
    case Tool::kPen:
      return std::clamp(1.0f - speed / Hand(stroke) * config::kPenThinning, config::kPenThinnest, 1.0f);
    case Tool::kEraser:
      return 1.0f + (config::kEraserGrowth - 1.0f) * Smoothstep(config::kEraserSlow, config::kEraserFast, speed / Hand(stroke));
    default:
      return std::clamp(1.0f - speed * config::kMouseThinning, config::kMouseThinnest, 1.0f);
  }
}

float Share(const Stroke& stroke, const StampTrail& trail, float pressure) {
  const config::BrushTuning& tuning = TuningOf(stroke.tool);
  const float p = stroke.mouse ? config::kMousePressure : std::clamp(pressure, 0.0f, 1.0f);
  // A mouse's eraser is its set size, as its preview shows; only a pen's pressure sizes it down.
  float share = stroke.mouse && stroke.tool == Tool::kEraser ? 1.0f : tuning.pressure_floor + (1.0f - tuning.pressure_floor) * std::pow(p, 0.8f);
  if (ThinsWithSpeed(stroke)) share *= trail.thin >= 0.0f ? trail.thin : ThinFor(stroke, trail.speed);
  return share;
}

float Spacing(const Stroke& stroke, const StampTrail& trail, float pressure) {
  const float radius = std::max(stroke.width * 0.5f * Share(stroke, trail, pressure), 0.4f);
  return std::max(TuningOf(stroke.tool).spacing * 2.0f * radius, 0.35f);
}

Stamp MakeStamp(const Stroke& stroke, const StampTrail& trail, float x, float y, float pressure, float tilt, float azimuth, float heading) {
  const config::BrushTuning& tuning = TuningOf(stroke.tool);
  const float p = stroke.mouse ? config::kMousePressure : std::clamp(pressure, 0.0f, 1.0f);
  const uint32_t index = static_cast<uint32_t>(stroke.stamps.size());
  Stamp stamp{};
  stamp.x = x;
  stamp.y = y;
  stamp.radius = std::max(stroke.width * 0.5f * Share(stroke, trail, pressure), 0.4f);
  stamp.aspect = 1.0f;
  stamp.alpha = tuning.flow;
  stamp.heading = heading;
  stamp.along = trail.travelled;
  stamp.grain_seed = stroke.seed * 2654435761u + index * 40503u;
  // Pencil and crayon marks each sit a little differently, as no two touches of a lead or wax are alike.
  const auto jitter = [&](float amount) {
    stamp.x += (Lattice(static_cast<int>(index), 1, stroke.seed) - 0.5f) * 2.0f * amount * stamp.radius;
    stamp.y += (Lattice(static_cast<int>(index), 2, stroke.seed) - 0.5f) * 2.0f * amount * stamp.radius;
    stamp.radius *= 1.0f + (Lattice(static_cast<int>(index), 3, stroke.seed) - 0.5f) * 2.0f * amount;
  };
  switch (stroke.tool) {
    case Tool::kPen:
      stamp.aspect = config::kNibAspect;
      stamp.angle = config::kNibAngleDegrees * kPi / 180.0f;
      break;
    case Tool::kHighlighter:
      stamp.aspect = config::kChiselAspect;
      stamp.angle = stroke.chisel * kPi / 180.0f;
      break;
    case Tool::kPencil: {
      stamp.alpha = tuning.flow * (0.35f + 0.65f * p);
      stamp.cut = tuning.grain_bite * (1.05f - 0.75f * p) + (Lattice(static_cast<int>(index), 4, stroke.seed) - 0.5f) * 0.06f;
      jitter(config::kPencilJitter);
      // Laid over on its side, a pencil shades: a wider, fainter mark along the way it leans.
      const float side = std::clamp((tilt - 0.35f) / 0.65f, 0.0f, 1.0f);
      if (side > 0.0f && !stroke.mouse) {
        stamp.aspect = 1.0f - 0.55f * side;
        stamp.radius *= 1.0f + 1.6f * side;
        stamp.alpha *= 1.0f - 0.45f * side;
        stamp.angle = azimuth;
      }
      break;
    }
    case Tool::kCrayon:
      stamp.cut = tuning.grain_bite * (0.80f - 0.5f * p) + (Lattice(static_cast<int>(index), 4, stroke.seed) - 0.5f) * 0.08f;
      jitter(config::kCrayonJitter);
      break;
    case Tool::kBrush: {
      // The brush gives up its ink as it goes, and moving fast it skips and goes dry; slow and full, it bleeds. Where it
      // rested, the ink soaked in: a wider mark, bleeding farther and darker, its middle deeper than the ink.
      const float full = std::exp(-trail.travelled / (config::kBrushLoad * stroke.width));
      const float load = config::kBrushLeast + (1.0f - config::kBrushLeast) * full;
      const float speed = trail.speed / std::max(stroke.scale, 0.1f);
      const float soak = 1.0f - std::exp(-std::max(trail.soak - config::kBrushSoakDelay, 0.0f) / config::kBrushSoakTime);
      stamp.dry = std::max(std::clamp((speed - config::kBrushDrySpeed) / config::kBrushDrySpan, 0.0f, 1.0f), (1.0f - full) * config::kBrushThirst) *
                  (1.0f - soak);
      stamp.alpha = tuning.flow * load * (0.7f + 0.3f * p) * (1.0f - 0.3f * stamp.dry);
      stamp.alpha += (1.0f - stamp.alpha) * soak;
      stamp.wet = config::kBrushBleed * full * (1.0f - stamp.dry) * (0.6f + 0.4f * p) + config::kBrushSoakBleed * soak;
      stamp.radius *= 1.0f + config::kBrushSoakSwell * soak;
      stamp.soak = soak;
      break;
    }
    default:
      break;
  }
  if (stroke.mouse && tuning.taper > 0.0f) stamp.radius *= Narrowing(stroke, std::max(trail.head, 0.0f), trail.travelled);
  return stamp;
}

float Ellipse(float u, float v, float radius, float aspect) {
  const float minor = std::max(radius * aspect, 0.3f);
  const float k = std::sqrt(u * u / (radius * radius) + v * v / (minor * minor));
  return (k - 1.0f) * minor;
}

uint8_t ToByte(float value) { return static_cast<uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f)); }

// How light the picture is under a stroke, from 0 dark to 1 light, as its ink treats it.
float LightOf(const Stroke& stroke) { return Smoothstep(config::kInkDarkTone, config::kInkLightTone, stroke.tone); }

// sRGB to light and back, for mixing translucent ink as light mixes.
float ToLight(float value) {
  static const auto table = [] {
    std::array<float, 256> t{};
    for (int i = 0; i < 256; ++i) {
      const float v = static_cast<float>(i) / 255.0f;
      t[static_cast<size_t>(i)] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    }
    return t;
  }();
  return table[static_cast<size_t>(std::clamp(value + 0.5f, 0.0f, 255.0f))];
}

float FromLight(float light) {
  constexpr int kSteps = 4096;
  static const auto table = [] {
    std::array<float, kSteps + 1> t{};
    for (int i = 0; i <= kSteps; ++i) {
      const float v = static_cast<float>(i) / kSteps;
      t[static_cast<size_t>(i)] = 255.0f * (v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f);
    }
    return t;
  }();
  return table[static_cast<size_t>(std::clamp(light, 0.0f, 1.0f) * kSteps + 0.5f)];
}

float Mixed(float base, float ink, float share) {
  const float from = ToLight(base);
  return FromLight(from + (ToLight(ink) - from) * share);
}

}  // namespace

size_t LayStamps(Stroke& stroke, StampTrail& trail, bool finished) {
  const size_t first = stroke.stamps.size();
  const std::vector<InkPoint>& points = stroke.points;
  const size_t count = points.size();
  if (count == 0) return first;

  const auto emit = [&](float x, float y, float pressure, float tilt, float azimuth, float heading) {
    const Stamp stamp = MakeStamp(stroke, trail, x, y, pressure, tilt, azimuth, heading);
    stroke.stamps.push_back(stamp);
    const float reach = StampReach(stamp);
    const RECT box{static_cast<LONG>(std::floor(x - reach)), static_cast<LONG>(std::floor(y - reach)), static_cast<LONG>(std::ceil(x + reach)),
                   static_cast<LONG>(std::ceil(y + reach))};
    stroke.bounds = Union(stroke.bounds, box);
  };

  // A flicked start narrows, which the first points can only tell once the mouse has moved off. Stamps laid full before
  // then narrow now.
  if (stroke.mouse && TuningOf(stroke.tool).taper > 0.0f && trail.head < 0.0f) {
    trail.head = Flick(stroke, false, finished);
    if (trail.head > 0.0f && first > 0) {
      for (Stamp& stamp : stroke.stamps) stamp.radius *= Narrowing(stroke, trail.head, stamp.along);
      trail.reshaped = true;
    }
  }

  // Where speed sets the width, the first mark waits for the mouse to move, so that the stroke starts as wide as it goes.
  const bool thins = ThinsWithSpeed(stroke);
  const auto start = [&](float heading) {
    trail.started = true;
    // The eraser starts at its set size and grows from there; the pens start at their speed's width.
    if (thins) trail.thin = stroke.tool == Tool::kEraser ? 1.0f : ThinFor(stroke, trail.speed);
    emit(points[0].x, points[0].y, points[0].pressure, points[0].tilt, points[0].azimuth, heading);
  };
  if (!trail.started && !thins) start(count > 1 ? std::atan2(points[1].y - points[0].y, points[1].x - points[0].x) : 0.0f);

  const bool soaks = stroke.tool == Tool::kBrush;
  const float rest_speed = config::kBrushRestSpeed * Hand(stroke);
  const float soak_reach = std::max(config::kBrushSoakReach * stroke.width, 0.5f);
  // The pens' widths follow the speed along the stroke; the eraser's size follows it in time, a span at a time.
  const bool grows = stroke.tool == Tool::kEraser;
  const float thin_ease = config::kThinningEase * Hand(stroke);
  const auto move_on = [&](float distance) {
    trail.travelled += distance;
    if (trail.soak > 0.0f) trail.soak *= std::exp(-distance / soak_reach);
    if (trail.thin >= 0.0f && !grows) trail.thin += (ThinFor(stroke, trail.speed) - trail.thin) * (1.0f - std::exp(-distance / thin_ease));
  };

  // A span needs the point after it to know how it bends, so the last one waits for the stroke to go on or end.
  const size_t settled = finished ? count - 1 : (count >= 3 ? count - 2 : 0);
  for (; trail.segment < settled; ++trail.segment) {
    const size_t k = trail.segment;
    const InkPoint& a = points[k == 0 ? 0 : k - 1];
    const InkPoint& b = points[k];
    const InkPoint& c = points[k + 1];
    const InkPoint& d = points[std::min(k + 2, count - 1)];
    const float chord = std::hypot(c.x - b.x, c.y - b.y);
    const double dt = c.time - b.time;
    if (dt > 1e-4) {
      // A span without movement tells nothing of the speed, nor does a mouse's rest within one.
      if (chord > 0.0f) {
        const float speed = static_cast<float>(chord / (stroke.mouse ? std::min(dt, config::kMouseStep) : dt));
        trail.speed = trail.speed == 0.0f ? speed : trail.speed * 0.6f + speed * 0.4f;
      }
      if (grows && trail.thin >= 0.0f) {
        const float target = std::max(ThinFor(stroke, trail.speed), EraserFloor(trail));
        const float time = target > trail.thin ? config::kEraserGrowTime : config::kEraserShrinkTime;
        trail.thin += (target - trail.thin) * (1.0f - std::exp(-static_cast<float>(dt) / time));
        trail.peak = std::max(trail.peak, trail.thin);
      }
      // The time the brush took over the span past what moving on would have, it rested where the span starts.
      const float rest = soaks ? static_cast<float>(dt) - chord / rest_speed : 0.0f;
      if (rest > 0.0f) {
        trail.soak += rest;
        if (rest >= static_cast<float>(config::kBrushSoakTick) * 0.5f && trail.soak > config::kBrushSoakDelay) {
          emit(b.x, b.y, b.pressure, b.tilt, b.azimuth, stroke.stamps.empty() ? 0.0f : stroke.stamps.back().heading);
        }
      }
    }
    if (!trail.started && chord > 0.0f) start(std::atan2(c.y - b.y, c.x - b.x));
    const int pieces = std::max(1, static_cast<int>(std::ceil(chord / kPieceLength)));
    PointF from{b.x, b.y};
    for (int i = 1; i <= pieces; ++i) {
      const PointF to = CatmullRom(a, b, c, d, static_cast<float>(i) / pieces);
      const float length = std::hypot(to.x - from.x, to.y - from.y);
      const float heading = length > 0.0f ? std::atan2(to.y - from.y, to.x - from.x) : 0.0f;
      float along = 0.0f;
      for (;;) {
        const float t = (static_cast<float>(i - 1) + (length > 0.0f ? along / length : 0.0f)) / pieces;
        const float pressure = b.pressure + (c.pressure - b.pressure) * t;
        const float need = Spacing(stroke, trail, pressure) - trail.carry;
        if (along + need > length) {
          trail.carry += length - along;
          move_on(length - along);
          break;
        }
        along += need;
        move_on(need);
        trail.carry = 0.0f;
        const float f = length > 0.0f ? along / length : 0.0f;
        emit(from.x + (to.x - from.x) * f, from.y + (to.y - from.y) * f, pressure, b.tilt + (c.tilt - b.tilt) * t,
             b.azimuth + (c.azimuth - b.azimuth) * t, heading);
      }
      from = to;
    }
  }
  // A stroke that never moved is a dot.
  if (!trail.started && finished) start(0.0f);
  return first;
}

void RelayStamps(Stroke& stroke) {
  stroke.stamps.clear();
  stroke.bounds = RECT{};
  StampTrail trail;
  LayStamps(stroke, trail, true);
  const config::BrushTuning& tuning = TuningOf(stroke.tool);
  if (!stroke.mouse || tuning.taper <= 0.0f || stroke.stamps.size() < 3) return;
  const float flick = Flick(stroke, true, true);
  if (flick <= 0.0f) return;
  const float reach = tuning.taper * stroke.width;
  float from_end = 0.0f;
  for (size_t i = stroke.stamps.size(); i-- > 0;) {
    Stamp& stamp = stroke.stamps[i];
    if (i + 1 < stroke.stamps.size()) from_end += std::hypot(stroke.stamps[i + 1].x - stamp.x, stroke.stamps[i + 1].y - stamp.y);
    if (from_end >= reach) break;
    stamp.radius *= Narrowing(stroke, flick, from_end);
  }
}

void DrawStamps(const Stroke& stroke, size_t first, size_t last, const RECT& area, float* mask, int stride) {
  const config::BrushTuning& tuning = TuningOf(stroke.tool);
  const float layer = LayerOf(stroke.tool);
  const float unit = std::max(stroke.scale, 0.1f);
  const float g = std::max(tuning.grain * stroke.scale, 0.5f);
  const uint32_t paper = 0x9E3779B9u * (static_cast<uint32_t>(stroke.tool) + 1u);
  // The brush's coverage goes past 1 where soaked ink runs deeper than the ink itself.
  const bool brush = stroke.tool == Tool::kBrush;
  const bool sweeps = SweepsStamps(stroke);
  last = std::min(last, stroke.stamps.size());
  for (size_t i = first; i < last; ++i) {
    const Stamp& stamp = stroke.stamps[i];
    // Swept, the chisel reaches on to the next mark: the step there in its own axes, and the sides it sweeps.
    const Stamp& next = sweeps && i + 1 < stroke.stamps.size() ? stroke.stamps[i + 1] : stamp;
    const float reach = StampReach(stamp) - 0.5f;
    const int x0 = std::max(static_cast<int>(std::floor(std::min(stamp.x, next.x) - reach)), static_cast<int>(area.left));
    const int x1 = std::min(static_cast<int>(std::ceil(std::max(stamp.x, next.x) + reach)), static_cast<int>(area.right));
    const int y0 = std::max(static_cast<int>(std::floor(std::min(stamp.y, next.y) - reach)), static_cast<int>(area.top));
    const int y1 = std::min(static_cast<int>(std::ceil(std::max(stamp.y, next.y) + reach)), static_cast<int>(area.bottom));
    if (x0 >= x1 || y0 >= y1) continue;
    const float cosine = std::cos(stamp.angle);
    const float sine = std::sin(stamp.angle);
    const float step_x = next.x - stamp.x;
    const float step_y = next.y - stamp.y;
    const float step_u = step_x * cosine + step_y * sine;
    const float step_v = step_y * cosine - step_x * sine;
    const float step = std::hypot(step_x, step_y);
    const float side_x = step > 1e-4f ? -step_y / step : 0.0f;
    const float side_y = step > 1e-4f ? step_x / step : 0.0f;
    const float half_u = stamp.radius;
    const float half_v = std::max(stamp.radius * stamp.aspect, 0.5f);
    const float side_reach = half_u * std::fabs(cosine * side_x + sine * side_y) + half_v * std::fabs(cosine * side_y - sine * side_x);
    const float hc = std::cos(stamp.heading);
    const float hs = std::sin(stamp.heading);
    const float offset = static_cast<float>(stroke.seed % 997u);
    for (int y = y0; y < y1; ++y) {
      float* row = mask + static_cast<ptrdiff_t>(y - area.top) * stride - area.left;
      const float py = static_cast<float>(y) + 0.5f;
      const float dy = py - stamp.y;
      for (int x = x0; x < x1; ++x) {
        const float px = static_cast<float>(x) + 0.5f;
        const float dx = px - stamp.x;
        const float u = dx * cosine + dy * sine;
        const float v = dy * cosine - dx * sine;
        // Along and across the stroke, which keeps streaks running with it from one mark to the next.
        const float along = stamp.along + dx * hc + dy * hs;
        const float across = dy * hc - dx * hs;
        float cover = 0.0f;
        float deep = 0.0f;
        switch (stroke.tool) {
          case Tool::kPen:
            cover = std::clamp(0.5f - Ellipse(u, v, stamp.radius, stamp.aspect), 0.0f, 1.0f);
            break;
          case Tool::kHighlighter: {
            float d = std::max({u - std::max(step_u, 0.0f) - half_u, -u - std::max(-step_u, 0.0f) - half_u, v - std::max(step_v, 0.0f) - half_v,
                                -v - std::max(-step_v, 0.0f) - half_v});
            if (step > 1e-4f) d = std::max(d, std::fabs(dx * side_x + dy * side_y) - side_reach);
            cover = std::clamp(0.5f - d, 0.0f, 1.0f);
            break;
          }
          case Tool::kPencil: {
            cover = std::clamp(0.5f - Ellipse(u, v, stamp.radius, stamp.aspect) / std::max(1.0f, stamp.radius * 0.3f), 0.0f, 1.0f);
            if (cover <= 0.0f) break;
            // The paper's tooth in three sizes, fixed to the picture, and fine graphite streaks dragged along the stroke.
            const float tooth = 0.5f * Noise(px / g, py / g, paper) + 0.3f * Noise(px / (g * 2.3f), py / (g * 2.3f), paper + 1u) +
                                0.2f * Noise(px / (g * 0.55f), py / (g * 0.55f), paper + 2u);
            const float streak = Noise(along / (4.0f * unit) + offset, across / (0.55f * unit), stroke.seed);
            const float level = 0.5f + (tooth * (1.0f - config::kPencilStreak) + streak * config::kPencilStreak - 0.5f) * config::kPencilContrast;
            cover *= Smoothstep(stamp.cut - 0.12f, stamp.cut + 0.12f, level);
            break;
          }
          case Tool::kCrayon: {
            // A ragged edge, wax taking only the paper's peaks, smears along the stroke, and flecks of paper left bare.
            const float rough = stamp.radius * (0.78f + 0.22f * Noise(px * 0.45f / unit, py * 0.45f / unit, paper + 3u) +
                                                0.10f * (Noise(px * 1.6f / unit, py * 1.6f / unit, paper + 4u) - 0.5f));
            cover = std::clamp(rough - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
            if (cover <= 0.0f) break;
            const float tooth = 0.55f * Noise(px / g, py / g, paper) + 0.3f * Noise(px / (g * 2.6f), py / (g * 2.6f), paper + 1u) +
                                0.15f * Noise(px / (g * 0.5f), py / (g * 0.5f), paper + 2u);
            const float smear = Noise(along / (8.0f * unit) + offset, across / (0.8f * unit), stroke.seed + 11u);
            const float level = 0.5f + (tooth * (1.0f - config::kCrayonStreak) + smear * config::kCrayonStreak - 0.5f) * config::kCrayonContrast;
            cover *= Smoothstep(stamp.cut - 0.05f, stamp.cut + 0.05f, level);
            const float fleck = Lattice(static_cast<int>(std::floor(px / (1.3f * unit))), static_cast<int>(std::floor(py / (1.3f * unit))), paper + 5u);
            if (fleck < config::kCrayonFlecks) cover *= 0.15f;
            break;
          }
          case Tool::kBrush: {
            // The paper's fibers, crossing each other, along which wet ink creeps out past the mark.
            const float fiber = 0.5f * Noise(px / (1.2f * unit), py / (4.5f * unit), paper + 7u) + 0.5f * Noise(px / (4.5f * unit), py / (1.2f * unit), paper + 8u);
            const float t = std::sqrt(dx * dx + dy * dy) / stamp.radius;
            const float edge = 1.0f + (fiber - 0.5f) * 0.22f;
            const float body = 1.0f - Smoothstep(0.62f * edge, edge, t);
            const float rim = Smoothstep(0.55f * edge, 0.9f * edge, t) * (1.0f - Smoothstep(0.92f * edge, 1.02f * edge, t));
            float core = std::clamp(body * (1.0f - config::kBrushRim) + rim * config::kBrushRim, 0.0f, 1.0f);
            if (stamp.dry > 0.0f && core > 0.0f) {
              const float bristle = Noise(along / (9.0f * unit) + offset, across / (1.2f * unit), stroke.seed + 21u);
              core *= 1.0f - stamp.dry * Smoothstep(0.40f, 0.62f, bristle);
            }
            float bleed = 0.0f;
            if (stamp.wet > 0.0f) {
              const float spread = t - (fiber - 0.5f) * 0.7f * stamp.wet;
              bleed = config::kBrushBleedInk * (1.0f + config::kBrushSoakHalo * stamp.soak) * (1.0f - Smoothstep(0.85f, 1.0f + stamp.wet, spread));
            }
            cover = std::max(core, bleed);
            if (cover > 0.0f) cover *= 1.0f - tuning.grain_bite * (1.0f - Grain(px, py, g, paper));
            if (stamp.soak > 0.0f) deep = stamp.soak * (1.0f - Smoothstep(0.15f * edge, 0.8f * edge, t));
            break;
          }
          default:
            cover = std::clamp(stamp.radius - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
            break;
        }
        cover *= stamp.alpha;
        if (cover <= 0.0f) continue;
        float& m = row[x];
        if (brush) {
          m = std::max(m, cover + deep) + layer * cover * std::max(1.0f - m, 0.0f);
        } else {
          m = std::max(m, cover) + layer * cover * (1.0f - m);
        }
      }
    }
  }
}

void BlendStroke(const Stroke& stroke, const float* mask, int mask_stride, uint32_t* pixels, ptrdiff_t stride, const uint32_t* base,
                 ptrdiff_t base_stride, int width, int height) {
  const bool erase = stroke.tool == Tool::kEraser;
  const bool multiply = Multiplies(stroke.tool);
  const bool deepens = stroke.tool == Tool::kBrush;
  const float opacity = std::clamp(stroke.opacity, 0.0f, 1.0f);
  const float light = LightOf(stroke);
  // Translucent ink over a dark picture mixes as light does; over a light one, as before.
  const bool as_light = !multiply && opacity < 1.0f && light < 1.0f;
  const float color[3] = {static_cast<float>(stroke.color & 0xFF), static_cast<float>((stroke.color >> 8) & 0xFF),
                          static_cast<float>((stroke.color >> 16) & 0xFF)};
  for (int y = 0; y < height; ++y) {
    const float* coverage = mask + static_cast<ptrdiff_t>(y) * mask_stride;
    uint32_t* row = pixels + y * stride;
    const uint32_t* under = base + y * base_stride;
    for (int x = 0; x < width; ++x) {
      const float a = coverage[x];
      if (a <= kLeast) continue;
      const uint32_t pixel = row[x];
      float channel[3] = {static_cast<float>(pixel & 0xFF), static_cast<float>((pixel >> 8) & 0xFF), static_cast<float>((pixel >> 16) & 0xFF)};
      if (erase) {
        const uint32_t back = under[x];
        for (int c = 0; c < 3; ++c) channel[c] += (static_cast<float>((back >> (c * 8)) & 0xFF) - channel[c]) * std::min(a, 1.0f);
      } else {
        const float shade = deepens && a > 1.0f ? 1.0f - config::kBrushSoakDeep * light * std::min(a - 1.0f, 1.0f) : 1.0f;
        const float cover = std::min(a, 1.0f);
        for (int c = 0; c < 3; ++c) {
          const float ink = color[c] * shade;
          const float b = channel[c];
          // The ink as it would lie over the whole picture there, then laid in by the mark's coverage.
          float over;
          if (multiply) {
            const float glow = 255.0f - (255.0f - b) * (255.0f - ink * config::kHighlighterGlow) / 255.0f;
            const float mark = glow + (b * ink / 255.0f - glow) * light;
            over = b + (mark - b) * opacity;
          } else {
            over = b + (ink - b) * opacity;
            if (as_light) over += (Mixed(b, ink, opacity) - over) * (1.0f - light);
          }
          channel[c] = b + (over - b) * cover;
        }
      }
      row[x] = 0xFF000000u | static_cast<uint32_t>(ToByte(channel[2])) << 16 | static_cast<uint32_t>(ToByte(channel[1])) << 8 | ToByte(channel[0]);
    }
  }
}

void PaintStroke(const Stroke& stroke, const float* mask, int mask_stride, uint32_t* pixels, ptrdiff_t stride, int width, int height) {
  if (stroke.tool == Tool::kEraser) return;
  // On nothing, the highlighter shows as it does over a light picture, or over a dark one as its glow.
  const float light = LightOf(stroke);
  const float opacity = std::clamp(stroke.opacity, 0.0f, 1.0f) *
                        (Multiplies(stroke.tool) ? config::kHighlighterGlow + (0.85f - config::kHighlighterGlow) * light : 1.0f);
  const bool deepens = stroke.tool == Tool::kBrush && light > 0.0f;
  const float color[3] = {static_cast<float>(stroke.color & 0xFF), static_cast<float>((stroke.color >> 8) & 0xFF),
                          static_cast<float>((stroke.color >> 16) & 0xFF)};
  for (int y = 0; y < height; ++y) {
    const float* coverage = mask + static_cast<ptrdiff_t>(y) * mask_stride;
    uint32_t* row = pixels + y * stride;
    for (int x = 0; x < width; ++x) {
      const float a = std::min(coverage[x], 1.0f) * opacity;
      if (a <= kLeast) continue;
      const float shade = deepens && coverage[x] > 1.0f ? 1.0f - config::kBrushSoakDeep * light * std::min(coverage[x] - 1.0f, 1.0f) : 1.0f;
      const uint32_t pixel = row[x];
      float out[4];
      for (int c = 0; c < 4; ++c) out[c] = static_cast<float>((pixel >> (c * 8)) & 0xFF) * (1.0f - a);
      for (int c = 0; c < 3; ++c) out[c] += color[c] * shade * a;
      out[3] += 255.0f * a;
      row[x] = static_cast<uint32_t>(ToByte(out[3])) << 24 | static_cast<uint32_t>(ToByte(out[2])) << 16 | static_cast<uint32_t>(ToByte(out[1])) << 8 |
               ToByte(out[0]);
    }
  }
}

TipShape TipOf(Tool tool, float width) {
  Stroke probe;
  probe.tool = tool;
  probe.width = width;
  probe.mouse = true;
  TipShape tip;
  tip.radius = std::max(width * 0.5f * Share(probe, StampTrail{}, config::kMousePressure), 0.4f);
  switch (tool) {
    case Tool::kPen:
      tip.aspect = config::kNibAspect;
      tip.angle = config::kNibAngleDegrees * kPi / 180.0f;
      break;
    case Tool::kHighlighter:
      tip.aspect = config::kChiselAspect;
      tip.angle = config::kChiselAngleDegrees * kPi / 180.0f;
      tip.chisel = true;
      break;
    case Tool::kCrayon:
      tip.radius *= 0.92f;  // Where its ragged edge mostly lies.
      break;
    default:
      break;
  }
  return tip;
}

std::vector<Stroke> CutApart(const Stroke& stroke, const std::vector<const Stroke*>& erasers) {
  std::vector<Stroke> pieces;
  const size_t count = stroke.stamps.size();
  if (count < 2 || !IsInk(stroke.tool)) return pieces;
  std::vector<const Stamp*> rubs;
  for (const Stroke* eraser : erasers) {
    if (eraser->tool != Tool::kEraser || !Overlaps(eraser->bounds, stroke.bounds)) continue;
    for (const Stamp& rub : eraser->stamps) rubs.push_back(&rub);
  }
  if (rubs.empty()) return pieces;

  // A mark is cut where every point across the stroke there is rubbed out.
  std::vector<uint8_t> cut(count, 0);
  std::vector<const Stamp*> nearby;
  for (size_t i = 0; i < count; ++i) {
    const Stamp& stamp = stroke.stamps[i];
    const float nx = -std::sin(stamp.heading);
    const float ny = std::cos(stamp.heading);
    float half = stamp.radius;
    if (stroke.tool == Tool::kHighlighter) {
      const float cosine = std::cos(stamp.angle);
      const float sine = std::sin(stamp.angle);
      half = stamp.radius * std::fabs(cosine * nx + sine * ny) + std::max(stamp.radius * stamp.aspect, 0.5f) * std::fabs(cosine * ny - sine * nx);
    }
    nearby.clear();
    for (const Stamp* rub : rubs) {
      const float reach = rub->radius + half;
      if (std::fabs(rub->x - stamp.x) <= reach && std::fabs(rub->y - stamp.y) <= reach) nearby.push_back(rub);
    }
    if (nearby.empty()) continue;
    bool whole = true;
    for (int k = -3; k <= 3 && whole; ++k) {
      const float px = stamp.x + nx * half * static_cast<float>(k) / 3.0f;
      const float py = stamp.y + ny * half * static_cast<float>(k) / 3.0f;
      whole = std::any_of(nearby.begin(), nearby.end(), [&](const Stamp* rub) {
        const float dx = rub->x - px;
        const float dy = rub->y - py;
        return dx * dx + dy * dy <= rub->radius * rub->radius;
      });
    }
    cut[i] = whole ? 1 : 0;
  }

  // Each run of marks left standing is a piece, and the cut marks between two runs go half to each.
  std::vector<std::pair<size_t, size_t>> runs;
  for (size_t at = 0; at < count;) {
    if (cut[at] != 0) {
      ++at;
      continue;
    }
    size_t end = at;
    while (end < count && cut[end] == 0) ++end;
    runs.emplace_back(at, end);
    at = end;
  }
  if (runs.size() < 2) return pieces;
  for (size_t k = 0; k < runs.size(); ++k) {
    const size_t from = k == 0 ? 0 : (runs[k - 1].second + runs[k].first + 1) / 2;
    const size_t to = k + 1 == runs.size() ? count : (runs[k].second + runs[k + 1].first + 1) / 2;
    Stroke piece = stroke;
    piece.points.clear();
    piece.stamps.assign(stroke.stamps.begin() + static_cast<ptrdiff_t>(from), stroke.stamps.begin() + static_cast<ptrdiff_t>(to));
    piece.bounds = RECT{};
    for (const Stamp& stamp : piece.stamps) {
      piece.points.push_back(InkPoint{stamp.x, stamp.y, 0.5f, 0.0f, 0.0f, 0.0});
      const float reach = StampReach(stamp);
      piece.bounds = Union(piece.bounds, RECT{static_cast<LONG>(std::floor(stamp.x - reach)), static_cast<LONG>(std::floor(stamp.y - reach)),
                                              static_cast<LONG>(std::ceil(stamp.x + reach)), static_cast<LONG>(std::ceil(stamp.y + reach))});
    }
    pieces.push_back(std::move(piece));
  }
  return pieces;
}

bool Touches(const Stroke& stroke, float x, float y, float reach) {
  const RECT& b = stroke.bounds;
  if (x < static_cast<float>(b.left) - reach || x > static_cast<float>(b.right) + reach || y < static_cast<float>(b.top) - reach ||
      y > static_cast<float>(b.bottom) + reach) {
    return false;
  }
  for (const Stamp& stamp : stroke.stamps) {
    const float limit = stamp.radius + reach;
    const float dx = stamp.x - x;
    const float dy = stamp.y - y;
    if (dx * dx + dy * dy <= limit * limit) return true;
  }
  return false;
}

}  // namespace sstk
