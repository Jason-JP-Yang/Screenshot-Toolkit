#include "sstk/editor/art.h"

#include "sstk/config/colors.h"
#include "sstk/config/layout.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>
#include <vector>

namespace sstk {

namespace {

constexpr float kPi = 3.14159265f;

uint8_t ToByte(float value) { return static_cast<uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f)); }

float Channel(uint32_t color, int index) { return static_cast<float>((color >> (index * 8)) & 0xFF); }

float Segment(float px, float py, float ax, float ay, float bx, float by) {
  const float abx = bx - ax;
  const float aby = by - ay;
  const float t = std::clamp(((px - ax) * abx + (py - ay) * aby) / std::max(abx * abx + aby * aby, 1e-6f), 0.0f, 1.0f);
  return std::hypot(px - (ax + abx * t), py - (ay + aby * t));
}

float Box(float px, float py, float cx, float cy, float half_w, float half_h, float radius) {
  radius = std::min({radius, half_w, half_h});
  const float qx = std::fabs(px - cx) - half_w + radius;
  const float qy = std::fabs(py - cy) - half_h + radius;
  return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - radius;
}

// A shape whose half width changes along its height, from `top` to `bottom`.
template <typename Half>
float Taper(float u, float v, float center, float top, float bottom, Half half) {
  return std::max({std::fabs(u - center) - half(std::clamp(v, top, bottom)), top - v, v - bottom});
}

// Round pen strokes on a 20-unit grid: an arc of `radius` about a center, over the angles a test accepts.
template <typename Accept>
float Arc(float x, float y, float cx, float cy, float radius, Accept accept, float ex0, float ey0, float ex1, float ey1) {
  const float angle = std::atan2(y - cy, x - cx) * 180.0f / kPi;
  if (accept(angle)) return std::fabs(std::hypot(x - cx, y - cy) - radius);
  return std::min(std::hypot(x - ex0, y - ey0), std::hypot(x - ex1, y - ey1));
}

// A band `half` either side of a circle of `radius`, running clockwise on screen from `from` to `to` degrees, as atan2
// measures them with y down, and cut square at both ends.
float Band(float x, float y, float cx, float cy, float radius, float half, float from, float to) {
  const float d = std::hypot(x - cx, y - cy);
  const float span = std::fmod(to - from + 360.0f, 360.0f);
  const float after = std::fmod(std::atan2(y - cy, x - cx) * 180.0f / kPi - from + 720.0f, 360.0f);
  if (after <= span) {
    const float to_end = std::min({after, span - after, 90.0f});
    return std::max(std::fabs(d - radius) - half, -d * std::sin(to_end * kPi / 180.0f));
  }
  const auto face = [&](float degrees) {
    const float c = std::cos(degrees * kPi / 180.0f);
    const float s = std::sin(degrees * kPi / 180.0f);
    return Segment(x, y, cx + c * (radius - half), cy + s * (radius - half), cx + c * (radius + half), cy + s * (radius + half));
  };
  return std::min(face(from), face(to));
}

// Signed distance to a triangle, negative inside.
float Triangle(float x, float y, float ax, float ay, float bx, float by, float cx, float cy) {
  const float d = std::min({Segment(x, y, ax, ay, bx, by), Segment(x, y, bx, by, cx, cy), Segment(x, y, cx, cy, ax, ay)});
  const auto side = [&](float px, float py, float qx, float qy) { return (qx - px) * (y - py) - (qy - py) * (x - px); };
  const float s0 = side(ax, ay, bx, by);
  const float s1 = side(bx, by, cx, cy);
  const float s2 = side(cx, cy, ax, ay);
  const bool inside = (s0 >= 0.0f && s1 >= 0.0f && s2 >= 0.0f) || (s0 <= 0.0f && s1 <= 0.0f && s2 <= 0.0f);
  return inside ? -d : d;
}

// An arrowhead at `tip`, pointing along (dx, dy).
float Head(float x, float y, float tip_x, float tip_y, float dx, float dy, float length) {
  const float norm = std::max(std::hypot(dx, dy), 1e-6f);
  dx /= norm;
  dy /= norm;
  const float c = std::cos(0.72f);
  const float s = std::sin(0.72f);
  const float ax = -(dx * c - dy * s) * length;
  const float ay = -(dx * s + dy * c) * length;
  const float bx = -(dx * c + dy * s) * length;
  const float by = -(-dx * s + dy * c) * length;
  return std::min(Segment(x, y, tip_x, tip_y, tip_x + ax, tip_y + ay), Segment(x, y, tip_x, tip_y, tip_x + bx, tip_y + by));
}

// Premultiplied color in floats, painted one shape over another. Shapes take device independent pixels.
class Painter {
 public:
  Painter(int width, int height, float scale) : width_(width), height_(height), scale_(scale), pixels_(static_cast<size_t>(width) * height * 4, 0.0f) {}

  // `shade` darkens below zero and lightens above it.
  template <typename Shape, typename Shade>
  void Fill(uint32_t color, float alpha, Shape shape, Shade shade) {
    for (int y = 0; y < height_; ++y) {
      const float v = (static_cast<float>(y) + 0.5f) / scale_;
      for (int x = 0; x < width_; ++x) {
        const float u = (static_cast<float>(x) + 0.5f) / scale_;
        const float cover = std::clamp(0.5f - shape(u, v) * scale_, 0.0f, 1.0f) * alpha;
        if (cover <= 0.0f) continue;
        const float s = shade(u, v);
        float* p = &pixels_[(static_cast<size_t>(y) * width_ + x) * 4];
        for (int c = 0; c < 3; ++c) {
          float value = Channel(color, c);
          value = s < 0.0f ? value * (1.0f + s) : value + (255.0f - value) * s;
          p[c] = p[c] * (1.0f - cover) + value * cover;
        }
        p[3] = p[3] * (1.0f - cover) + 255.0f * cover;
      }
    }
  }

  template <typename Shape>
  void Fill(uint32_t color, float alpha, Shape shape) {
    Fill(color, alpha, shape, [](float, float) { return 0.0f; });
  }

  // A shape whose color changes across it.
  template <typename Shape, typename Color>
  void Paint(float alpha, Shape shape, Color color) {
    for (int y = 0; y < height_; ++y) {
      const float v = (static_cast<float>(y) + 0.5f) / scale_;
      for (int x = 0; x < width_; ++x) {
        const float u = (static_cast<float>(x) + 0.5f) / scale_;
        const float cover = std::clamp(0.5f - shape(u, v) * scale_, 0.0f, 1.0f) * alpha;
        if (cover <= 0.0f) continue;
        const uint32_t value = color(u, v);
        float* p = &pixels_[(static_cast<size_t>(y) * width_ + x) * 4];
        for (int c = 0; c < 3; ++c) p[c] = p[c] * (1.0f - cover) + Channel(value, c) * cover;
        p[3] = p[3] * (1.0f - cover) + 255.0f * cover;
      }
    }
  }

  void Blend(const Image& part, int at_x, int at_y) {
    for (int y = 0; y < part.height(); ++y) {
      const int to_y = at_y + y;
      if (to_y < 0 || to_y >= height_) continue;
      for (int x = 0; x < part.width(); ++x) {
        const int to_x = at_x + x;
        if (to_x < 0 || to_x >= width_) continue;
        const uint8_t* from = part.data() + static_cast<ptrdiff_t>(y) * part.stride() + static_cast<ptrdiff_t>(x) * 4;
        float* p = &pixels_[(static_cast<size_t>(to_y) * width_ + to_x) * 4];
        const float keep = 1.0f - from[3] / 255.0f;
        for (int c = 0; c < 4; ++c) p[c] = p[c] * keep + from[c];
      }
    }
  }

  Image Finish() const {
    Image image = Image::Allocate(width_, height_);
    if (!image) return image;
    uint8_t* out = image.data();
    for (size_t i = 0; i < pixels_.size(); ++i) out[i] = ToByte(pixels_[i]);
    return image;
  }

 private:
  int width_;
  int height_;
  float scale_;
  std::vector<float> pixels_;
};

float IconDistance(EditorIcon icon, float x, float y) {
  switch (icon) {
    case EditorIcon::kClose:
      return std::min(Segment(x, y, 5.6f, 5.6f, 14.4f, 14.4f), Segment(x, y, 14.4f, 5.6f, 5.6f, 14.4f)) - 0.95f;
    case EditorIcon::kDone:
      return std::min(Segment(x, y, 4.6f, 10.5f, 8.4f, 14.3f), Segment(x, y, 8.4f, 14.3f, 15.6f, 6.0f)) - 1.05f;
    case EditorIcon::kFold:
      return std::min(Segment(x, y, 5.6f, 8.0f, 10.0f, 12.4f), Segment(x, y, 10.0f, 12.4f, 14.4f, 8.0f)) - 0.95f;
    case EditorIcon::kUndo:
    case EditorIcon::kRedo: {
      if (icon == EditorIcon::kRedo) x = 20.0f - x;
      const float cx = 11.6f;
      const float cy = 11.4f;
      const float r = 3.6f;
      const float arc = x >= cx ? std::fabs(std::hypot(x - cx, y - cy) - r) : 1e9f;
      return std::min({arc, Segment(x, y, 4.4f, 7.8f, cx, 7.8f), Segment(x, y, cx, 15.0f, 8.4f, 15.0f), Head(x, y, 4.4f, 7.8f, -1.0f, 0.0f, 4.2f)}) - 0.95f;
    }
    case EditorIcon::kReset: {
      // An arrow turning anticlockwise, laid out on a 640-unit grid and set at 0.9 of the icon: a ring open at the left,
      // from a round end at the lower left round to a solid head at the upper left, which points down and to the left.
      const float k = 640.0f / 20.0f / 0.9f;
      const float u = 320.0f + (x - 10.0f) * k;
      const float v = 320.0f + (y - 10.0f) * k;
      const float tail = 147.6f * kPi / 180.0f;
      const float buried = -145.0f * kPi / 180.0f;  // Inside the head.
      const float ring = Arc(u, v, 320.0f, 320.0f, 224.0f, [](float angle) { return angle >= -145.0f && angle <= 147.6f; }, 320.0f + 224.0f * std::cos(tail),
                             320.0f + 224.0f * std::sin(tail), 320.0f + 224.0f * std::cos(buried), 320.0f + 224.0f * std::sin(buried)) -
                         32.0f;
      const float head = Triangle(u, v, 88.0f, 88.0f, 88.0f, 232.0f, 232.0f, 232.0f) - 24.0f;
      return std::min(ring, head) / k;
    }
    case EditorIcon::kRotateLeft:
    case EditorIcon::kRotateRight: {
      // A rounded square, and over its upper left corner an arrow that starts above it, turns anticlockwise down its left
      // side and ends in a solid head leaning down and out; turning right, the same mirrored. Laid out on a grid where the
      // whole is 50.8 units wide, set 14.6 across the icon.
      if (icon == EditorIcon::kRotateRight) x = 20.0f - x;
      const float k = 50.8f / 14.6f;
      const float u = 34.4f + (x - 10.0f) * k;
      const float v = 32.45f + (y - 10.0f) * k;
      const float half = 0.9f * k;
      const float square = std::fabs(Box(u, v, 41.45f, 38.95f, 18.35f - half, 18.35f - half, 6.0f - half)) - half;
      const float arc = Band(u, v, 25.5f, 22.9f, 15.3f - half, half, 160.0f, -78.0f);
      const float head = Triangle(u, v, 11.27f, 30.45f, 17.60f, 26.14f, 10.05f, 22.55f) - 0.9f;
      return std::min({square, arc, head}) / k;
    }
    case EditorIcon::kMarkup: {
      const float outline = std::min({Segment(x, y, 10.0f, 3.4f, 5.2f, 13.6f), Segment(x, y, 10.0f, 3.4f, 14.8f, 13.6f), Segment(x, y, 5.2f, 13.6f, 14.8f, 13.6f),
                                      Segment(x, y, 5.2f, 13.6f, 5.2f, 17.2f), Segment(x, y, 14.8f, 13.6f, 14.8f, 17.2f)}) - 0.85f;
      const float tip = Taper(x, y, 10.0f, 3.4f, 7.6f, [](float v) { return (v - 3.4f) * 0.47f; });
      return std::min(outline, tip);
    }
  }
  return 1e9f;
}

// A lit cylinder: darker toward its sides, a broad sheen and a sharp glint left of center, and a faint light
// reflected back along its right edge.
float Cylinder(float u, float center, float half) {
  const float q = (u - center) / std::max(half, 0.5f);
  const auto bump = [&](float at, float width) { return std::exp(-((q - at) / width) * ((q - at) / width)); };
  return -0.28f * q * q + 0.14f * bump(-0.42f, 0.26f) + 0.30f * bump(-0.52f, 0.07f) + 0.06f * bump(0.80f, 0.08f);
}

float ArtHash(int x, int y) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFFu) / 16777216.0f;
}

float ArtNoise(float x, float y) {
  const float fx = std::floor(x);
  const float fy = std::floor(y);
  const int ix = static_cast<int>(fx);
  const int iy = static_cast<int>(fy);
  const float tx = (x - fx) * (x - fx) * (3.0f - 2.0f * (x - fx));
  const float ty = (y - fy) * (y - fy) * (3.0f - 2.0f * (y - fy));
  const float top = ArtHash(ix, iy) + (ArtHash(ix + 1, iy) - ArtHash(ix, iy)) * tx;
  const float bottom = ArtHash(ix, iy + 1) + (ArtHash(ix + 1, iy + 1) - ArtHash(ix, iy + 1)) * tx;
  return top + (bottom - top) * ty;
}

uint32_t Toward(uint32_t from, uint32_t to, float share) {
  uint32_t out = 0;
  for (int c = 0; c < 3; ++c) out |= static_cast<uint32_t>(ToByte(Channel(from, c) + (Channel(to, c) - Channel(from, c)) * share)) << (c * 8);
  return out;
}

float Hue(float p, float q, float t) {
  if (t < 0.0f) t += 1.0f;
  if (t > 1.0f) t -= 1.0f;
  if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
  if (t < 0.5f) return q;
  if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
  return p;
}

uint32_t FromHsl(float hue, float saturation, float lightness) {
  const float q = lightness < 0.5f ? lightness * (1.0f + saturation) : lightness + saturation - lightness * saturation;
  const float p = 2.0f * lightness - q;
  const float h = hue / 360.0f;
  const float r = Hue(p, q, h + 1.0f / 3.0f);
  const float g = Hue(p, q, h);
  const float b = Hue(p, q, h - 1.0f / 3.0f);
  return static_cast<uint32_t>(ToByte(r * 255.0f)) << 16 | static_cast<uint32_t>(ToByte(g * 255.0f)) << 8 | ToByte(b * 255.0f);
}

float Brightness(uint32_t color) { return (0.299f * Channel(color, 2) + 0.587f * Channel(color, 1) + 0.114f * Channel(color, 0)) / 255.0f; }

// The checks behind anything that can be see-through.
uint32_t Check(float u, float v) {
  const int cell = (static_cast<int>(std::floor(u / 5.0f)) + static_cast<int>(std::floor(v / 5.0f))) & 1;
  return cell ? 0xD5D5D5u : 0xFFFFFFu;
}

// A color shaded as Painter::Fill shades: darker below zero, lighter above.
uint32_t Lit(uint32_t color, float shade) {
  uint32_t out = 0;
  for (int c = 0; c < 3; ++c) {
    const float value = Channel(color, c);
    out |= static_cast<uint32_t>(ToByte(shade < 0.0f ? value * (1.0f + shade) : value + (255.0f - value) * shade)) << (c * 8);
  }
  return out;
}

// A four-pointed star with curved sides, `r` from its middle to each point. The distance is the shape's own measure
// divided by how fast it grows, which keeps its edge smooth.
float Sparkle(float x, float y, float cx, float cy, float r) {
  const auto measure = [&](float px, float py) {
    const float ax = std::fabs(px - cx) / r;
    const float ay = std::fabs(py - cy) / r;
    return (std::pow(std::pow(ax, 0.55f) + std::pow(ay, 0.55f), 1.0f / 0.55f) - 1.0f) * r;
  };
  const float e = 0.01f;
  const float gx = (measure(x + e, y) - measure(x - e, y)) / (2.0f * e);
  const float gy = (measure(x, y + e) - measure(x, y - e)) / (2.0f * e);
  return measure(x, y) / std::max(std::hypot(gx, gy), 1.0f);
}

}  // namespace

// From cyan through blue and indigo to violet and back around the cycle, as the light over the picture runs.
uint32_t AiEraserHue(float t) {
  const float u = 1.0f - std::fabs(2.0f * (t - std::floor(t)) - 1.0f);
  const auto smooth = [u](float from, float to) {
    const float x = std::clamp((u - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
  };
  uint32_t color = Toward(config::kAiEraserCyan, config::kAiEraserBlue, smooth(0.0f, 0.34f));
  color = Toward(color, config::kAiEraserIndigo, smooth(0.34f, 0.67f));
  return Toward(color, config::kAiEraserViolet, smooth(0.67f, 1.0f));
}

// A large sparkle and a small one, filled cyan at the lower left into violet at the upper right, each lit at its heart.
Image RenderSparkle(int size, float scale) {
  Painter painter(size, size, scale);
  const float unit = static_cast<float>(size) / scale / 20.0f;
  const auto spectrum = [&](float u, float v) { return AiEraserHue(std::clamp((u / unit + 20.0f - v / unit) / 40.0f, 0.0f, 1.0f) * 0.5f); };
  painter.Paint(
      1.0f,
      [&](float u, float v) {
        const float x = u / unit;
        const float y = v / unit;
        return std::min(Sparkle(x, y, 8.6f, 11.4f, 8.2f), Sparkle(x, y, 16.0f, 4.2f, 3.6f)) * unit;
      },
      spectrum);
  painter.Paint(
      0.85f,
      [&](float u, float v) {
        const float x = u / unit;
        const float y = v / unit;
        return std::min(Sparkle(x, y, 8.6f, 11.4f, 3.4f), Sparkle(x, y, 16.0f, 4.2f, 1.4f)) * unit;
      },
      [&](float u, float v) { return Toward(spectrum(u, v), config::kAiEraserSpark, 0.7f); });
  return painter.Finish();
}

// The cycle run twice around, with a bright run at each end of it, for a rim that turns.
Image RenderAiEraserSweep(int size) {
  Image image = Image::Allocate(size, size);
  if (!image) return image;
  const float middle = static_cast<float>(size) * 0.5f;
  const auto lobe = [](float t, float at, float width) {
    float d = std::fabs(t - at);
    d = std::min(d, 1.0f - d) / width;
    return std::exp(-d * d);
  };
  auto* pixels = reinterpret_cast<uint32_t*>(image.data());
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      float t = std::atan2(static_cast<float>(y) + 0.5f - middle, static_cast<float>(x) + 0.5f - middle) / (2.0f * kPi);
      if (t < 0.0f) t += 1.0f;
      const float spark = std::max(lobe(t, 0.0f, 0.035f), lobe(t, 0.5f, 0.035f)) * 0.8f + std::max(lobe(t, 0.0f, 0.12f), lobe(t, 0.5f, 0.12f)) * 0.25f;
      const uint32_t color = Toward(AiEraserHue(t * 2.0f + 0.25f), config::kAiEraserSpark, std::min(spark, 1.0f));
      pixels[static_cast<size_t>(y) * size + x] = 0xFF000000u | color;
    }
  }
  return image;
}

// A disc of the light, lit from its upper left.
Image RenderAiEraserSpot(int diameter) {
  Painter painter(diameter, diameter, 1.0f);
  const float r = static_cast<float>(diameter) * 0.5f;
  const auto disc = [&](float u, float v) { return std::hypot(u - r, v - r) - r; };
  painter.Paint(1.0f, disc, [&](float u, float v) {
    const float shine = std::exp(-(std::pow(u - r * 0.65f, 2.0f) + std::pow(v - r * 0.6f, 2.0f)) / (r * r * 0.35f));
    return Toward(AiEraserHue(std::clamp((u + v) / (4.0f * r), 0.0f, 1.0f) * 0.5f), config::kAiEraserSpark, 0.45f * shine);
  });
  return painter.Finish();
}

Image RenderAiEraserToolGlow(int width, int height, int pad) {
  Image image = Image::Allocate(width + pad * 2, height + pad * 2);
  if (!image) return image;
  const float unit = static_cast<float>(width) / 26.0f;
  const float tip_x = 13.0f * unit + static_cast<float>(pad);
  const float tip_y = 11.5f * unit + static_cast<float>(pad);
  const float ring_y = 43.4f * unit + static_cast<float>(pad);
  auto* pixels = reinterpret_cast<uint32_t*>(image.data());
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      const float px = static_cast<float>(x) + 0.5f;
      const float py = static_cast<float>(y) + 0.5f;
      const float tx = (px - tip_x) / (7.5f * unit);
      const float ty = (py - tip_y) / (11.0f * unit);
      const float rx = (px - tip_x) / (13.0f * unit);
      const float ry = (py - ring_y) / (3.2f * unit);
      const float tip = std::exp(-(tx * tx + ty * ty) * 1.6f);
      const float ring = 0.45f * std::exp(-(rx * rx * rx * rx + ry * ry) * 1.4f);
      const float a = std::min((tip + ring) * config::kAiEraserToolGlowAlpha, 1.0f);
      const uint32_t color = AiEraserHue(std::clamp(1.0f - (py - static_cast<float>(pad)) / (44.0f * unit), 0.3f, 1.0f) * 0.5f);
      uint32_t out = static_cast<uint32_t>(ToByte(a * 255.0f)) << 24;
      for (int c = 0; c < 3; ++c) out |= static_cast<uint32_t>(ToByte(Channel(color, c) * a)) << (c * 8);
      pixels[static_cast<size_t>(y) * image.width() + x] = out;
    }
  }
  return image;
}

Image RenderAiEraserGlow(int width, int height, float radius, float sigma, int pad, float alpha) {
  const ShadowLayer layer{sigma, alpha, 0.0f};
  Image glow = RenderShadow(width, height, radius, static_cast<float>(pad), &layer, 1);
  if (!glow) return glow;
  for (int y = 0; y < glow.height(); ++y) {
    uint8_t* row = glow.data() + static_cast<ptrdiff_t>(y) * glow.stride();
    for (int x = 0; x < glow.width(); ++x) {
      uint8_t* p = row + static_cast<ptrdiff_t>(x) * 4;
      const float a = p[3] / 255.0f;
      const uint32_t color = AiEraserHue(std::clamp(static_cast<float>(x - pad) / static_cast<float>(std::max(width, 1)), 0.0f, 1.0f) * 0.5f);
      for (int c = 0; c < 3; ++c) p[c] = ToByte(Channel(color, c) * a);
    }
  }
  return glow;
}

Image RenderEditorIcon(EditorIcon icon, int size, float scale, uint32_t color) {
  Painter painter(size, size, scale);
  const float unit = static_cast<float>(size) / scale / 20.0f;
  painter.Fill(color, 1.0f, [&](float u, float v) { return IconDistance(icon, u / unit, v / unit) * unit; });
  return painter.Finish();
}

Image RenderBox(int width, int height, float radius, uint32_t color, float alpha) {
  Painter painter(width, height, 1.0f);
  const float w = static_cast<float>(width);
  const float h = static_cast<float>(height);
  painter.Fill(color, alpha, [&](float u, float v) { return Box(u, v, w * 0.5f, h * 0.5f, w * 0.5f, h * 0.5f, radius); });
  return painter.Finish();
}

Image RenderPanel(int width, int height, float radius, uint32_t fill, uint32_t hairline, float hairline_alpha) {
  Painter painter(width, height, 1.0f);
  const float w = static_cast<float>(width);
  const float h = static_cast<float>(height);
  painter.Fill(hairline, hairline_alpha, [&](float u, float v) { return Box(u, v, w * 0.5f, h * 0.5f, w * 0.5f, h * 0.5f, radius); });
  painter.Fill(fill, 1.0f, [&](float u, float v) { return Box(u, v, w * 0.5f, h * 0.5f, w * 0.5f - 1.0f, h * 0.5f - 1.0f, std::max(radius - 1.0f, 0.0f)); });
  return painter.Finish();
}

Image RenderToolArt(Tool tool, int width, int height, float scale, const ToolLook& look) {
  // Drawn 26 units wide whatever the size, the barrel 19.2 of them.
  const float unit = static_cast<float>(width) / 26.0f;
  Painter painter(width, height, unit);
  const float c = 13.0f;
  const float bottom = static_cast<float>(height) / unit + 20.0f;
  const float half = 9.6f;
  const bool outlined = Brightness(look.barrel) > 0.6f;
  const uint32_t steel = config::kNibSteel;
  const uint32_t dark = 0x26272B;
  const uint32_t gold = 0xC9A24C;
  // The opacity label sits in what a resting tool shows above the toolbar's bottom edge, clear of a clip.
  float label_y = 52.0f;
  float label_right = c + half - 1.6f;
  const auto cylinder = [&](float h) { return [&, h](float u, float) { return Cylinder(u, c, h); }; };
  const auto flat = [](float, float) { return 0.0f; };
  const auto linear = [](float y0, float y1, float h0, float h1) {
    return [=](float y) { return h0 + (std::clamp(y, y0, y1) - y0) / (y1 - y0) * (h1 - h0); };
  };

  // Painted twice where the body is light, the first time a little larger in the edge color, which keeps it apart
  // from a light toolbar.
  const auto body = [&](uint32_t color, auto shape, auto shade) {
    if (outlined) painter.Fill(look.edge, 0.55f, [&](float u, float v) { return shape(u, v) - 0.7f; });
    painter.Fill(color, 1.0f, shape, shade);
  };
  const auto barrel = [&](float top) {
    body(look.barrel, [&, top](float u, float v) { return Box(u, v, c, (top + bottom) * 0.5f, half, (bottom - top) * 0.5f, 2.2f); }, cylinder(half));
  };
  const auto band = [&](float top, float bottom_edge, uint32_t color, float h = 9.6f) {
    painter.Fill(color, 1.0f, [&, top, bottom_edge, h](float u, float v) { return Box(u, v, c, (top + bottom_edge) * 0.5f, h, (bottom_edge - top) * 0.5f, 0.0f); },
                 cylinder(h));
  };
  // A thin line around the barrel, darker or lighter, as a seam or a groove.
  const auto ring = [&](float at, float thickness, uint32_t color, float alpha, float h = 9.6f) {
    painter.Fill(color, alpha, [&, at, thickness, h](float u, float v) { return Box(u, v, c, at, h, thickness * 0.5f, 0.0f); }, cylinder(h));
  };
  // A pocket clip down the barrel's right side, ending in a ball.
  const auto clip = [&](float top, float length) {
    const float x = c + 6.2f;
    label_right = x - 1.05f - 0.9f;
    const auto shape = [&, top, length](float u, float v) {
      return std::min(Box(u, v, x, top + length * 0.5f, 1.05f, length * 0.5f, 1.0f), std::hypot(u - x, v - (top + length)) - 1.6f);
    };
    painter.Fill(0x000000, 0.18f, [&](float u, float v) { return shape(u - 0.5f, v - 0.6f) - 0.3f; });
    painter.Fill(steel, 1.0f, shape, [&](float u, float) { return 0.25f - 0.5f * std::fabs(u - x); });
  };

  switch (tool) {
    case Tool::kPen: {
      barrel(44.0f);
      clip(49.0f, 24.0f);
      band(44.0f, 47.6f, look.ink);
      ring(44.0f, 0.8f, gold, 1.0f);
      ring(47.8f, 0.6f, gold, 0.9f);
      // A fountain pen's nib: out of the section it widens to its shoulders, then narrows in straight sides to a fine
      // point. Plated steel, faceted along the slit, with a gold inlay that follows its outline, a breather hole, and the
      // slit running from it to the point, where the ink shows.
      const auto nib_half = [](float y) {
        const float widen = 4.5f + (24.5f - y) * (2.0f / 9.0f);
        const float narrow = 6.5f * (y - 3.0f) / 12.5f;
        const float k = 1.2f;
        const float h = std::max(k - std::fabs(widen - narrow), 0.0f) / k;
        return std::max(std::min(widen, narrow) - h * h * k * 0.25f, 0.0f);
      };
      const auto nib = [&](float u, float v) { return std::min(Taper(u, v, c, 3.0f, 26.0f, nib_half), std::hypot(u - c, v - 3.5f) - 0.4f); };
      const auto facet = [&](float u, float v) {
        return (u < c ? 0.16f : -0.10f) - 0.08f * std::fabs(u - c) / std::max(nib_half(v), 0.8f) + 0.04f * (v - 14.0f) / 11.0f;
      };
      body(steel, nib, facet);
      const auto inlay = [&](float u, float v) {
        return std::max(Taper(u, v, c, 3.0f, 26.0f, [&](float y) { return nib_half(y) - 1.35f; }), 10.4f + 0.42f * std::fabs(u - c) - v);
      };
      painter.Fill(0xD9B866, 1.0f, inlay, [&](float u, float v) { return facet(u, v) * 0.9f; });
      // Light along the edges that face it, shade along the others.
      painter.Fill(0xFFFFFF, 0.45f, [&](float u, float v) { return std::max({std::fabs(nib(u, v) + 0.42f) - 0.16f, u - c, 6.0f - v}); });
      painter.Fill(0x000000, 0.22f, [&](float u, float v) { return std::max({std::fabs(nib(u, v) + 0.42f) - 0.16f, c - u, 6.0f - v}); });
      painter.Fill(0x1E2023, 1.0f, [&](float u, float v) { return std::max(Segment(u, v, c, 3.2f, c, 13.6f) - 0.17f, nib(u, v)); });
      painter.Fill(0xFFFFFF, 0.32f, [&](float u, float v) { return std::fabs(std::hypot(u - c, v - 14.4f) - 1.32f) - 0.2f; });
      painter.Fill(0x1E2023, 1.0f, [&](float u, float v) { return std::hypot(u - c, v - 14.4f) - 1.05f; });
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return std::max(nib(u, v), v - 5.2f); }, [](float, float v) { return 0.12f - 0.03f * v; });
      // A glossy black section, narrow where the nib comes out and flaring to the barrel, ringed twice in gold.
      const auto section_half = [](float y) { return 4.9f + 4.7f * std::pow(std::clamp((y - 24.0f) / 20.3f, 0.0f, 1.0f), 1.35f); };
      const auto section = [&](float u, float v) { return Taper(u, v, c, 24.0f, 44.3f, section_half); };
      body(dark, section, [&](float u, float v) { return Cylinder(u, c, section_half(v)) * 1.2f; });
      painter.Fill(0xFFFFFF, 0.24f, [&](float u, float v) {
        return std::max({section(u, v) + 0.4f, std::fabs(u - c + section_half(v) * 0.5f) - 0.4f, 26.6f - v, v - 42.6f});
      });
      band(23.6f, 25.0f, gold, 5.1f);
      ring(25.9f, 0.45f, gold, 0.9f, 5.15f);
      label_y = 55.5f;
      break;
    }
    case Tool::kMonoline: {
      barrel(38.0f);
      clip(44.0f, 24.0f);
      band(38.0f, 41.6f, look.ink);
      ring(42.0f, 0.6f, dark, 0.35f);
      const auto cone = linear(14.0f, 38.0f, 2.4f, 9.6f);
      body(look.barrel, [&](float u, float v) { return Taper(u, v, c, 14.0f, 38.5f, cone); }, [&](float u, float v) { return Cylinder(u, c, cone(v)); });
      for (const float at : {28.5f, 31.0f, 33.5f}) {
        painter.Fill(dark, 0.16f, [&, at](float u, float v) { return std::max(Taper(u, v, c, 14.0f, 38.5f, cone), std::fabs(v - at) - 0.3f); });
      }
      band(9.6f, 14.6f, steel, 2.1f);
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return std::min(Box(u, v, c, 7.6f, 1.55f, 2.4f, 0.0f), std::hypot(u - c, v - 5.4f) - 1.55f); },
                   cylinder(1.55f));
      painter.Fill(0xFFFFFF, 0.5f, [&](float u, float v) { return std::hypot(u - (c - 0.6f), v - 5.2f) - 0.45f; });
      label_y = 50.0f;
      break;
    }
    case Tool::kHighlighter: {
      barrel(40.0f);
      // A window down the barrel shows the ink inside.
      painter.Fill(look.ink, 0.42f, [&](float u, float v) { return Box(u, v, c - 0.8f, 67.0f, 5.6f, 9.5f, 2.6f); }, cylinder(half));
      band(40.0f, 46.0f, look.ink);
      ring(46.3f, 0.7f, dark, 0.3f);
      const auto shoulder = linear(29.0f, 40.0f, 7.2f, 9.6f);
      body(look.barrel, [&](float u, float v) { return Taper(u, v, c, 29.0f, 40.5f, shoulder); }, [&](float u, float v) { return Cylinder(u, c, shoulder(v)); });
      for (const float at : {32.0f, 34.4f, 36.8f}) ring(at, 0.55f, dark, 0.18f, 9.0f);
      // A felt chisel, cut on the slant, its top face catching the light.
      const auto chisel = [&](float u, float v) { return std::max(Box(u, v, c, 19.5f, 7.0f, 10.0f, 0.0f), (10.0f + (u - (c - 7.0f)) * 0.55f) - v); };
      painter.Fill(look.ink, 1.0f, chisel, [&](float u, float v) { return Cylinder(u, c, 7.0f) * 0.7f - 0.10f * ArtNoise(u * 2.2f, v * 2.2f); });
      painter.Fill(0xFFFFFF, 0.26f, [&](float u, float v) { return std::max(chisel(u, v), v - (12.2f + (u - (c - 7.0f)) * 0.55f)); });
      label_y = 51.6f;
      break;
    }
    case Tool::kPencil: {
      // Sharpened wood with its grain running up to the lead, and the paint ending in scallops.
      const auto wood = linear(12.0f, 36.0f, 2.4f, 9.6f);
      painter.Fill(config::kPencilWood, 1.0f, [&](float u, float v) { return Taper(u, v, c, 12.0f, 36.0f, wood); },
                   [&](float u, float v) {
                     const float q = (u - c) / std::max(wood(v), 0.5f);
                     return Cylinder(u, c, wood(v)) * 0.8f - 0.09f * std::pow(std::fabs(std::sin(q * 7.0f + v * 0.18f)), 6.0f);
                   });
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return Taper(u, v, c, 3.4f, 12.6f, linear(3.4f, 12.6f, 0.3f, 2.5f)); }, cylinder(1.6f));
      painter.Fill(0xFFFFFF, 0.35f, [&](float u, float v) { return Segment(u, v, c - 0.4f, 5.0f, c - 1.2f, 11.4f) - 0.25f; });
      const auto paint = [&](float u, float v) {
        const float edge = 33.4f + 1.6f * (0.5f + 0.5f * std::cos((u - c) * 0.95f));
        return std::max(Box(u, v, c, (edge + bottom) * 0.5f, half, (bottom - 30.0f) * 0.5f, 0.0f), edge - v);
      };
      // Six sides, three of them seen, each lit on its own.
      body(look.barrel, paint, [&](float u, float) {
        const float q = (u - c) / half;
        return q < -0.33f ? -0.03f : (q < 0.33f ? 0.10f : -0.17f);
      });
      painter.Fill(dark, 0.14f, [&](float u, float v) { return std::max(paint(u, v), std::min(std::fabs(u - (c - 3.2f)), std::fabs(u - (c + 3.2f))) - 0.25f); });
      band(47.0f, 49.0f, look.ink);
      ring(51.2f, 0.6f, gold, 0.9f);
      label_y = 41.0f;
      break;
    }
    case Tool::kCrayon: {
      // The paper wrapper, cut in a zigzag, printed with the color and its marks.
      const auto wrapper = [&](float u, float v) {
        const float tooth = 31.0f + 1.3f * std::fabs(std::fmod(u + 100.0f, 2.6f) - 1.3f);
        return std::max(Box(u, v, c, (31.0f + bottom) * 0.5f, half, (bottom - 31.0f) * 0.5f, 0.0f), tooth - v);
      };
      body(look.barrel, wrapper, cylinder(half));
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return Box(u, v, c, 58.0f, half, 13.0f, 0.0f); }, cylinder(half));
      painter.Fill(look.barrel, 0.9f, [&](float u, float v) { return std::min(Box(u, v, c, 47.8f, half, 0.45f, 0.0f), Box(u, v, c, 68.2f, half, 0.45f, 0.0f)); });
      painter.Fill(look.barrel, 0.85f, [&](float u, float v) {
        float nearest = 1e9f;
        for (int k = -2; k <= 2; ++k) nearest = std::min(nearest, std::hypot(u - (c + static_cast<float>(k) * 3.4f), v - 58.0f) - 0.8f);
        return nearest;
      });
      painter.Fill(dark, 0.18f, [&](float u, float v) { return std::max(wrapper(u, v), std::fabs(u - (c + 6.2f)) - 0.22f); });
      // The wax, blunt from use, with a waxy sheen.
      const auto wax = linear(8.0f, 17.6f, 3.6f, 9.0f);
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return Box(u, v, c, 24.5f, 9.0f, 7.4f, 0.0f); },
                   [&](float u, float v) { return Cylinder(u, c, 9.0f) - 0.06f * ArtNoise(u * 1.4f, v * 1.4f); });
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return std::min(Taper(u, v, c, 8.0f, 17.6f, wax), Box(u, v, c, 8.2f, 3.6f, 1.2f, 1.2f)); },
                   [&](float u, float v) { return Cylinder(u, c, wax(v)) + 0.05f; });
      painter.Fill(0xFFFFFF, 0.28f, [&](float u, float v) { return Box(u, v, c, 7.6f, 3.0f, 0.6f, 0.6f); });
      label_y = 38.6f;
      break;
    }
    case Tool::kBrush: {
      barrel(44.0f);
      for (const float at : {60.0f, 78.0f}) {
        ring(at, 1.2f, dark, 0.20f);
        ring(at + 0.9f, 0.5f, 0xFFFFFF, 0.25f);
      }
      // A crimped ferrule, then a tuft of hairs, darker and wetter toward the point.
      const auto ferrule = linear(29.0f, 44.0f, 8.0f, 9.6f);
      body(steel, [&](float u, float v) { return Taper(u, v, c, 29.0f, 44.5f, ferrule); },
           [&](float u, float v) { return Cylinder(u, c, ferrule(v)) * 1.3f; });
      for (const float at : {37.0f, 39.6f}) ring(at, 0.6f, dark, 0.35f, 9.2f);
      const auto tuft = [](float y) { return 7.8f * std::pow(std::max(y - 3.0f, 0.0f) / 27.0f, 0.55f); };
      painter.Fill(look.ink, 1.0f, [&](float u, float v) { return Taper(u, v, c, 3.0f, 30.0f, tuft); },
                   [&](float u, float v) {
                     const float strands = std::pow(std::fabs(std::sin((u - c) * 3.1f + v * 0.12f)), 10.0f);
                     const float dry = std::clamp((v - 18.0f) / 12.0f, 0.0f, 1.0f);
                     return Cylinder(u, c, std::max(tuft(v), 0.8f)) + 0.14f * strands * dry - 0.08f * (1.0f - dry);
                   });
      painter.Fill(0xFFFFFF, 0.30f, [&](float u, float v) { return Segment(u, v, c - 1.2f, 7.0f, c - 3.2f, 22.0f) - 0.35f; });
      label_y = 52.0f;
      break;
    }
    case Tool::kEraser: {
      barrel(38.0f);
      clip(44.0f, 22.0f);
      band(32.6f, 38.6f, steel);
      for (const float at : {34.4f, 36.8f}) ring(at, 0.55f, dark, 0.35f);
      // Soft rubber, bevelled on top and flecked.
      const auto rubber = [&](float u, float v) { return Box(u, v, c, 20.0f, 9.2f, 12.6f, 4.6f); };
      body(config::kEraserRubber, rubber, [&](float u, float v) {
        const float flecks = ArtNoise(u * 3.0f, v * 3.0f) > 0.78f ? -0.10f : 0.0f;
        return Cylinder(u, c, 9.2f) + (v < 11.0f ? 0.16f : 0.0f) + flecks;
      });
      if (look.cross) {
        // Where the opacity sits on the others, clear of the clip.
        const float arm = 2.7f;
        const float x = std::min(c, label_right - arm - 0.7f);
        const float y = label_y;
        painter.Fill(look.label, config::kToolLabelInk, [&](float u, float v) {
          return std::min(Segment(u, v, x - arm, y - arm, x + arm, y + arm), Segment(u, v, x - arm, y + arm, x + arm, y - arm)) - 0.62f;
        });
      }
      break;
    }
    case Tool::kAiEraser: {
      // A stylus: a barrel with a strip of light down it, a ring of light where it meets a brushed steel nose, and a
      // faceted crystal point lit from within, violet at its point into blue. A sparkle sits where the others print
      // their opacity.
      const auto spectrum = [](float x) { return AiEraserHue(std::clamp(x, 0.0f, 1.0f) * 0.5f); };
      barrel(44.0f);
      // The strip of light, glowing onto the barrel around it.
      const auto strip_hue = [&](float v) { return spectrum((v - 46.0f) / 40.0f); };
      painter.Paint(0.20f, [&](float u, float v) { return Box(u, v, c - 4.4f, 74.0f, 1.8f, 27.0f, 1.8f); }, [&](float, float v) { return strip_hue(v); });
      painter.Paint(1.0f, [&](float u, float v) { return Box(u, v, c - 4.4f, 74.0f, 0.6f, 26.0f, 0.6f); },
                    [&](float, float v) { return Lit(strip_hue(v), 0.30f); });

      // The nose, brushed steel, ringed twice.
      const auto nose = linear(20.0f, 42.0f, 4.1f, 9.6f);
      const auto nose_shape = [&](float u, float v) { return Taper(u, v, c, 20.0f, 42.6f, nose); };
      body(steel, nose_shape, [&](float u, float v) { return Cylinder(u, c, nose(v)) * 1.3f; });
      for (const float at : {27.0f, 34.0f}) ring(at, 0.5f, dark, 0.32f, nose(at));
      painter.Fill(0xFFFFFF, 0.30f, [&](float u, float v) {
        return std::max({nose_shape(u, v) + 0.4f, std::fabs(u - c + nose(v) * 0.45f) - 0.35f, 22.0f - v, v - 41.0f});
      });

      // The ring of light: a dark groove, light spilling onto either side, the glowing band, and its bright core.
      const float ring_at = 43.4f;
      painter.Fill(0x101114, 0.9f, [&](float u, float v) { return Box(u, v, c, ring_at, half, 2.0f, 0.0f); }, cylinder(half));
      painter.Paint(0.26f, [&](float u, float v) { return Box(u, v, c, ring_at, half, 4.4f, 0.0f); },
                    [&](float u, float) { return spectrum((u - (c - half)) / (2.0f * half)); });
      painter.Paint(1.0f, [&](float u, float v) { return Box(u, v, c, ring_at, half, 1.25f, 0.0f); },
                    [&](float u, float) { return Lit(spectrum((u - (c - half)) / (2.0f * half)), Cylinder(u, c, half) * 0.5f + 0.12f); });
      painter.Paint(0.8f, [&](float u, float v) { return Box(u, v, c, ring_at, half - 1.2f, 0.28f, 0.0f); },
                    [&](float u, float) { return Toward(spectrum((u - (c - half)) / (2.0f * half)), config::kAiEraserSpark, 0.7f); });

      // The setting the crystal sits in.
      painter.Fill(dark, 1.0f, [&](float u, float v) { return Box(u, v, c, 20.2f, 4.2f, 0.9f, 0.5f); }, cylinder(4.2f));

      // The crystal: a point of six facets, three seen, over a straight prism.
      const auto gem_half = [](float v) { return v < 10.5f ? 3.8f * std::max(v - 3.6f, 0.0f) / 6.9f : 3.8f - 0.4f * (v - 10.5f) / 9.1f; };
      const auto gem = [&](float u, float v) { return Taper(u, v, c, 3.6f, 19.6f, gem_half); };
      const auto gem_hue = [&](float v) { return spectrum(1.0f - 0.67f * (v - 3.6f) / 16.0f); };
      const auto facet = [](float v) { return 1.35f * std::clamp((v - 3.6f) / 6.9f, 0.0f, 1.0f); };
      for (int k = 5; k >= 1; --k) {
        painter.Paint(0.055f, [&, k](float u, float v) { return gem(u, v) - 0.85f * static_cast<float>(k); }, [&](float, float v) { return gem_hue(v); });
      }
      if (outlined) painter.Fill(look.edge, 0.4f, [&](float u, float v) { return gem(u, v) - 0.6f; });
      painter.Paint(1.0f, gem, [&](float u, float v) {
        const float du = u - c;
        const float b = facet(v);
        const float shade = du < -b ? 0.30f : (du > b ? -0.28f : 0.08f);
        return Lit(gem_hue(v), shade);
      });
      painter.Fill(0xFFFFFF, 0.45f, [&](float u, float v) {
        const float b = facet(v);
        return std::max(std::min(std::fabs(u - c + b), std::fabs(u - c - b)) - 0.18f, gem(u, v) + 0.3f);
      });
      painter.Fill(0xFFFFFF, 0.32f, [&](float u, float v) { return std::max(std::fabs(v - 10.5f) - 0.16f, gem(u, v) + 0.3f); });
      painter.Paint(0.4f, [&](float u, float v) { return std::max(Segment(u, v, c, 6.5f, c, 18.0f) - 0.55f, gem(u, v)); },
                    [&](float, float v) { return Toward(gem_hue(v), config::kAiEraserSpark, 0.6f); });
      painter.Fill(0xFFFFFF, 0.85f, [&](float u, float v) { return Box(u, v, c - 2.3f, 13.6f, 0.45f, 2.6f, 0.45f); });
      painter.Fill(0xFFFFFF, 0.95f, [&](float u, float v) { return Sparkle(u, v, c, 4.0f, 2.3f); });

      // The sparkle on the barrel, lit at its heart.
      const auto emblem_hue = [&](float u, float v) { return spectrum((u - c + 4.0f + 60.0f - v) / 14.0f); };
      painter.Paint(1.0f, [&](float u, float v) { return std::min(Sparkle(u, v, c + 1.4f, 55.6f, 3.7f), Sparkle(u, v, c + 4.4f, 51.0f, 1.5f)); },
                    emblem_hue);
      painter.Paint(0.85f, [&](float u, float v) { return Sparkle(u, v, c + 1.4f, 55.6f, 1.5f); },
                    [&](float u, float v) { return Toward(emblem_hue(u, v), config::kAiEraserSpark, 0.7f); });
      break;
    }
    case Tool::kLasso: {
      barrel(38.0f);
      const auto taper = linear(5.0f, 38.0f, 0.8f, 9.6f);
      const auto cone = [&](float u, float v) { return Taper(u, v, c, 5.0f, 38.5f, taper); };
      body(look.barrel, cone, [&](float u, float v) { return Cylinder(u, c, taper(v)); });
      painter.Fill(look.edge, 0.9f, [&](float u, float v) {
        const float stripe = std::fmod(u * 0.9f + v * 0.75f + 100.0f, 5.2f) - 2.1f;
        return std::max(cone(u, v) + 0.6f, stripe * 0.6f);
      });
      painter.Fill(0xFFFFFF, 0.30f, [&](float u, float v) { return std::max(cone(u, v), Segment(u, v, c - 0.5f, 8.0f, c - 4.6f, 36.0f) - 0.5f); });
      painter.Fill(look.edge, 1.0f, [&](float u, float v) { return std::hypot(u - c, v - 5.6f) - 1.1f; });
      break;
    }
    case Tool::kRuler: {
      const auto ruler = [&](float u, float v) { return Box(u, v, c, (6.0f + bottom) * 0.5f, half, (bottom - 6.0f) * 0.5f, 2.0f); };
      body(look.barrel, ruler, flat);
      painter.Fill(0xFFFFFF, 0.35f, [&](float u, float v) { return std::max(ruler(u, v), std::fabs(u - (c + half - 1.0f)) - 0.4f); });
      painter.Fill(look.edge, 1.0f, [&](float u, float v) {
        float nearest = 1e9f;
        for (int k = 0; k < 26; ++k) {
          const float y = 10.0f + static_cast<float>(k) * 3.4f;
          const float length = k % 5 == 0 ? 7.6f : (k % 5 == 2 ? 5.0f : 3.4f);
          nearest = std::min(nearest, Segment(u, v, c - half + 1.2f, y, c - half + 1.2f + length, y));
        }
        return nearest - 0.34f;
      });
      painter.Fill(look.edge, 0.55f, [&](float u, float v) {
        float nearest = 1e9f;
        for (int k = 0; k < 6; ++k) nearest = std::min(nearest, std::hypot(u - (c + 3.6f), v - (10.0f + static_cast<float>(k) * 17.0f)) - 0.7f);
        return nearest;
      });
      break;
    }
  }

  if (look.percent >= 0 && look.percent < 100 && IsInk(tool)) {
    wchar_t text[8];
    swprintf_s(text, L"%d", look.percent);
    const TextStyle style{config::kToolLabelFaces, static_cast<int>(std::size(config::kToolLabelFaces)), config::kToolLabelWeight, false,
                          config::kToolLabelInk};
    const TextLine line = RenderText(text, std::max(static_cast<int>(std::lround(config::kToolLabelSize * scale)), 7), look.label, style);
    const Image label = TurnImage(line.image, 4 - look.label_turns);
    const RECT ink = InkBounds(label);
    const float center = std::min(c * unit, label_right * unit - static_cast<float>(ink.right - ink.left) * 0.5f);
    const int x = static_cast<int>(std::lround(center - static_cast<float>(ink.left + ink.right) * 0.5f));
    const int y = static_cast<int>(std::lround(label_y * unit - static_cast<float>(ink.top + ink.bottom) * 0.5f));
    painter.Blend(label, x, y);
  }
  return painter.Finish();
}

Image RenderSwatch(int size, float scale, uint32_t color, bool chosen, uint32_t panel) {
  Painter painter(size, size, 1.0f);
  const float center = static_cast<float>(size) * 0.5f;
  const float r = center - 0.5f;
  const float ring = std::round(config::kSwatchRing * scale);
  const auto disc = [&](float radius) { return [&, radius](float u, float v) { return std::hypot(u - center, v - center) - radius; }; };
  // Colors close to the toolbar's own keep a faint edge.
  const bool faint = std::fabs(Brightness(color) - Brightness(panel)) < 0.12f;
  const uint32_t edge = Brightness(panel) > 0.5f ? 0x000000u : 0xFFFFFFu;
  if (chosen) {
    painter.Fill(color, 1.0f, disc(r));
    painter.Fill(panel, 1.0f, disc(r - ring));
    if (faint) painter.Fill(edge, 0.16f, disc(r - ring * 2.0f));
    painter.Fill(color, 1.0f, disc(r - ring * 2.0f - (faint ? 1.0f : 0.0f)));
  } else {
    if (faint) painter.Fill(edge, 0.16f, disc(r));
    painter.Fill(color, 1.0f, disc(r - (faint ? 1.0f : 0.0f)));
  }
  return painter.Finish();
}

Image RenderHueSwatch(int size, float scale, uint32_t center_color, bool filled, bool chosen, uint32_t panel) {
  Image image = Image::Allocate(size, size);
  if (!image) return image;
  const float center = static_cast<float>(size) * 0.5f;
  const float r = center - 0.5f;
  const float ring = std::round((chosen ? config::kSwatchRing : 3.5f) * scale);
  const float gap = chosen ? std::round(config::kSwatchRing * scale) : std::round(1.5f * scale);
  uint8_t* out = image.data();
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x, out += 4) {
      const float dx = static_cast<float>(x) + 0.5f - center;
      const float dy = static_cast<float>(y) + 0.5f - center;
      const float d = std::hypot(dx, dy);
      const float outer = std::clamp(r - d + 0.5f, 0.0f, 1.0f);
      const float hue_cover = outer * std::clamp(d - (r - ring) + 0.5f, 0.0f, 1.0f);
      const float inner = std::clamp((r - ring - gap) - d + 0.5f, 0.0f, 1.0f);
      const float hue = std::fmod(std::atan2(dy, dx) * 180.0f / kPi + 450.0f, 360.0f);
      const uint32_t wheel = FromHsl(hue, 0.9f, 0.55f);
      const uint32_t fill = filled ? center_color : panel;
      float color[3];
      for (int c = 0; c < 3; ++c) color[c] = Channel(wheel, c) * hue_cover + Channel(panel, c) * (outer - hue_cover - inner * outer) + Channel(fill, c) * inner * outer;
      for (int c = 0; c < 3; ++c) out[c] = ToByte(color[c]);
      out[3] = ToByte(outer * 255.0f);
    }
  }
  return image;
}

Image RenderCornerHandle(int corner, int arm, int thickness, int pad, uint32_t color, uint32_t halo, float halo_alpha) {
  const int size = arm + pad * 2;
  Painter painter(size, size, 1.0f);
  const float p = static_cast<float>(pad);
  const float a = static_cast<float>(arm);
  const float t = static_cast<float>(thickness);
  const auto shape = [&](float u, float v) {
    if (corner == 1 || corner == 3) u = static_cast<float>(size) - u;
    if (corner == 2 || corner == 3) v = static_cast<float>(size) - v;
    return std::min(Box(u, v, p + a * 0.5f, p + t * 0.5f, a * 0.5f, t * 0.5f, t * 0.5f), Box(u, v, p + t * 0.5f, p + a * 0.5f, t * 0.5f, a * 0.5f, t * 0.5f));
  };
  for (int ring = pad; ring >= 1; --ring) {
    const float spread = static_cast<float>(ring);
    painter.Fill(halo, halo_alpha / static_cast<float>(pad) * 0.6f, [&](float u, float v) { return shape(u, v) - spread; });
  }
  painter.Fill(color, 1.0f, shape);
  return painter.Finish();
}

Image RenderEdgeHandle(bool across, int length, int thickness, int pad, uint32_t color, uint32_t halo, float halo_alpha) {
  const int width = (across ? length : thickness) + pad * 2;
  const int height = (across ? thickness : length) + pad * 2;
  Painter painter(width, height, 1.0f);
  const float w = static_cast<float>(width);
  const float h = static_cast<float>(height);
  const float t = static_cast<float>(thickness);
  const auto shape = [&](float u, float v) {
    return Box(u, v, w * 0.5f, h * 0.5f, across ? static_cast<float>(length) * 0.5f : t * 0.5f, across ? t * 0.5f : static_cast<float>(length) * 0.5f, t * 0.5f);
  };
  for (int ring = pad; ring >= 1; --ring) {
    const float spread = static_cast<float>(ring);
    painter.Fill(halo, halo_alpha / static_cast<float>(pad) * 0.6f, [&](float u, float v) { return shape(u, v) - spread; });
  }
  painter.Fill(color, 1.0f, shape);
  return painter.Finish();
}

Image RenderOpacityTrack(int width, int height, float scale, uint32_t color) {
  Image image = Image::Allocate(width, height);
  if (!image) return image;
  const float w = static_cast<float>(width);
  const float h = static_cast<float>(height);
  uint8_t* out = image.data();
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x, out += 4) {
      const float u = static_cast<float>(x) + 0.5f;
      const float v = static_cast<float>(y) + 0.5f;
      const float cover = std::clamp(0.5f - Box(u, v, w * 0.5f, h * 0.5f, w * 0.5f, h * 0.5f, h * 0.5f), 0.0f, 1.0f);
      const float share = std::clamp((u - h * 0.5f) / std::max(w - h, 1.0f), 0.0f, 1.0f);
      const uint32_t check = Check(u / scale, v / scale);
      for (int c = 0; c < 3; ++c) out[c] = ToByte((Channel(check, c) + (Channel(color, c) - Channel(check, c)) * share) * cover);
      out[3] = ToByte(cover * 255.0f);
    }
  }
  return image;
}

Image RenderOpacityKnob(int size, float scale, uint32_t color, float opacity) {
  Image image = Image::Allocate(size, size);
  if (!image) return image;
  const float center = static_cast<float>(size) * 0.5f;
  const float r = center - 0.5f;
  const float ring = std::round(3.0f * scale);
  uint8_t* out = image.data();
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x, out += 4) {
      const float u = static_cast<float>(x) + 0.5f;
      const float v = static_cast<float>(y) + 0.5f;
      const float d = std::hypot(u - center, v - center);
      const float outer = std::clamp(r - d + 0.5f, 0.0f, 1.0f);
      const float rim = std::clamp(d - (r - 1.0f) + 0.5f, 0.0f, 1.0f) * 0.25f;
      const float inner = std::clamp((r - ring) - d + 0.5f, 0.0f, 1.0f);
      const uint32_t check = Check(u / scale, v / scale);
      for (int c = 0; c < 3; ++c) {
        const float within = Channel(check, c) + (Channel(color, c) - Channel(check, c)) * opacity;
        const float face = 255.0f + (within - 255.0f) * inner;
        out[c] = ToByte(face * (1.0f - rim) * outer);
      }
      out[3] = ToByte(outer * 255.0f);
    }
  }
  return image;
}

uint32_t GridColor(int column, int row) {
  if (row == 0) {
    const float value = 1.0f - static_cast<float>(column) / 11.0f;
    const uint8_t level = ToByte(value * 255.0f);
    return static_cast<uint32_t>(level) << 16 | static_cast<uint32_t>(level) << 8 | level;
  }
  const float hue = std::fmod(200.0f + static_cast<float>(column) * 30.0f, 360.0f);
  const float lightness = 0.22f + static_cast<float>(row - 1) * (0.62f / 8.0f);
  return FromHsl(hue, 0.88f, lightness);
}

Image RenderColorGrid(int columns, int rows, int cell, float scale, int chosen_column, int chosen_row) {
  const int width = columns * cell;
  const int height = rows * cell;
  Painter painter(width, height, 1.0f);
  const float w = static_cast<float>(width);
  const float h = static_cast<float>(height);
  const float radius = std::round(8.0f * scale);
  Image cells = Image::Allocate(width, height);
  if (!cells) return cells;
  for (int y = 0; y < height; ++y) {
    auto* row = reinterpret_cast<uint32_t*>(cells.data() + static_cast<ptrdiff_t>(y) * cells.stride());
    for (int x = 0; x < width; ++x) {
      const float u = static_cast<float>(x) + 0.5f;
      const float v = static_cast<float>(y) + 0.5f;
      const float cover = std::clamp(0.5f - Box(u, v, w * 0.5f, h * 0.5f, w * 0.5f, h * 0.5f, radius), 0.0f, 1.0f);
      const uint32_t color = GridColor(x / cell, y / cell);
      row[x] = static_cast<uint32_t>(ToByte(cover * 255.0f)) << 24 | static_cast<uint32_t>(ToByte(Channel(color, 2) * cover)) << 16 |
               static_cast<uint32_t>(ToByte(Channel(color, 1) * cover)) << 8 | ToByte(Channel(color, 0) * cover);
    }
  }
  painter.Blend(cells, 0, 0);
  if (chosen_column >= 0 && chosen_row >= 0) {
    const float cx = (static_cast<float>(chosen_column) + 0.5f) * cell;
    const float cy = (static_cast<float>(chosen_row) + 0.5f) * cell;
    const float half = static_cast<float>(cell) * 0.5f;
    painter.Fill(0x000000, 0.55f, [&](float u, float v) { return std::fabs(Box(u, v, cx, cy, half + 0.5f, half + 0.5f, 3.0f)) - 1.6f; });
    painter.Fill(0xFFFFFF, 1.0f, [&](float u, float v) { return std::fabs(Box(u, v, cx, cy, half - 0.8f, half - 0.8f, 2.4f)) - 1.0f; });
  }
  return painter.Finish();
}

Image RenderRuler(int length, int thickness, float scale) {
  Painter painter(length, thickness, 1.0f);
  const float l = static_cast<float>(length);
  const float t = static_cast<float>(thickness);
  painter.Fill(config::kRulerBody, config::kRulerAlpha, [&](float u, float v) { return Box(u, v, l * 0.5f, t * 0.5f, l * 0.5f, t * 0.5f, 3.0f * scale); });
  // Marks every few pixels from both long edges, measured from the middle so that they meet the center line evenly.
  const float step = config::kRulerTick * scale;
  const float line = std::max(0.5f * scale, 0.6f);
  painter.Fill(config::kRulerInk, 0.85f, [&](float u, float v) {
    const float from_center = u - l * 0.5f;
    const float index = std::round(from_center / step);
    const float x = l * 0.5f + index * step;
    const int k = static_cast<int>(std::fabs(index)) % 10;
    const float reach = (k == 0 ? 16.0f : (k == 5 ? 11.0f : 6.0f)) * scale;
    const float edge = std::min(v, t - v);
    return std::max(std::fabs(u - x) - line, edge - reach);
  });
  return painter.Finish();
}

Image RenderBrushPreview(float radius, float aspect, float angle, bool chisel, float scale, bool ring, bool dot) {
  const float line = config::kBrushCursorRing * scale * 0.5f;
  const float halo = config::kBrushCursorHalo * scale;
  const float spot = config::kBrushCursorDot * scale;
  const float minor = std::max(radius * aspect, 0.5f);
  // A chisel reaches farthest at its corners, which a turn can bring to any side.
  const float extent = chisel ? std::hypot(radius, minor) : radius;
  const float reach = (ring ? extent + line : spot) + halo + 1.0f;
  const int size = (static_cast<int>(std::ceil(reach * 2.0f)) + 1) & ~1;
  Painter painter(size, size, 1.0f);
  const float c = static_cast<float>(size) * 0.5f;
  const float cosine = std::cos(angle);
  const float sine = std::sin(angle);
  // How far a point lies outside the tip's edge, in pixels.
  const auto edge = [&](float u, float v) {
    const float dx = u - c;
    const float dy = v - c;
    const float x = dx * cosine + dy * sine;
    const float y = dy * cosine - dx * sine;
    if (chisel) {
      const float corner = std::min(minor, 1.2f * scale) * 0.8f;
      const float qx = std::fabs(x) - radius + corner;
      const float qy = std::fabs(y) - minor + corner;
      return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - corner;
    }
    if (aspect >= 1.0f) return std::hypot(x, y) - radius;
    const float a2 = radius * radius;
    const float b2 = minor * minor;
    const float slope = 2.0f * std::sqrt(x * x / (a2 * a2) + y * y / (b2 * b2));
    return slope > 1e-6f ? (x * x / a2 + y * y / b2 - 1.0f) / slope : -radius;
  };
  if (ring) {
    painter.Fill(0x000000, config::kBrushCursorHaloAlpha, [&](float u, float v) { return std::fabs(edge(u, v)) - line - halo; });
    painter.Fill(0xFFFFFF, 1.0f, [&](float u, float v) { return std::fabs(edge(u, v)) - line; });
  }
  if (dot) {
    painter.Fill(0x000000, config::kBrushCursorHaloAlpha, [&](float u, float v) { return std::hypot(u - c, v - c) - spot - halo; });
    painter.Fill(0xFFFFFF, 1.0f, [&](float u, float v) { return std::hypot(u - c, v - c) - spot; });
  }
  return painter.Finish();
}

Image RenderRulerPivot(float scale) {
  const float radius = config::kRulerPivot * scale;
  const int size = static_cast<int>(std::ceil(radius * 2.0f + 4.0f * scale));
  Painter painter(size, size, 1.0f);
  const float c = static_cast<float>(size) * 0.5f;
  const float ring = std::max(0.75f * scale, 0.6f);
  const float dot = 1.6f * scale;
  painter.Fill(config::kRulerInk, 0.95f, [&](float u, float v) {
    const float d = std::hypot(u - c, v - c);
    return std::min(std::fabs(d - radius) - ring, d - dot);
  });
  return painter.Finish();
}

}  // namespace sstk
