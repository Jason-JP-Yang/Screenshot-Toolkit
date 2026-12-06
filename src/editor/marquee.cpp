#include "sstk/editor/marquee.h"

#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/layout.h"
#include "sstk/editor/art.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

namespace sstk {

namespace {

constexpr float kTwoPi = 6.2831853f;
constexpr double kFar = 1e12;

uint8_t ToByte(float value) { return static_cast<uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f)); }

float Channel(uint32_t color, int index) { return static_cast<float>((color >> (index * 8)) & 0xFF); }

uint32_t Mix(uint32_t from, uint32_t to, float share) {
  uint32_t out = 0;
  for (int c = 0; c < 3; ++c) out |= static_cast<uint32_t>(ToByte(Channel(from, c) + (Channel(to, c) - Channel(from, c)) * share)) << (c * 8);
  return out;
}

bool Empty(const RECT& rect) { return rect.right <= rect.left || rect.bottom <= rect.top; }

RECT Intersect(const RECT& a, const RECT& b) {
  RECT out{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
  if (out.right < out.left) out.right = out.left;
  if (out.bottom < out.top) out.bottom = out.top;
  return out;
}

RECT Inflate(const RECT& rect, int by) { return RECT{rect.left - by, rect.top - by, rect.right + by, rect.bottom + by}; }

RECT Around(PointF a, PointF b, float reach) {
  return RECT{static_cast<LONG>(std::floor(std::min(a.x, b.x) - reach)), static_cast<LONG>(std::floor(std::min(a.y, b.y) - reach)),
              static_cast<LONG>(std::ceil(std::max(a.x, b.x) + reach)) + 1, static_cast<LONG>(std::ceil(std::max(a.y, b.y) + reach)) + 1};
}

float SegmentDistance(float px, float py, PointF a, PointF b) {
  const float abx = b.x - a.x;
  const float aby = b.y - a.y;
  const float t = std::clamp(((px - a.x) * abx + (py - a.y) * aby) / std::max(abx * abx + aby * aby, 1e-6f), 0.0f, 1.0f);
  return std::hypot(px - (a.x + abx * t), py - (a.y + aby * t));
}

// The way from the middle to a point, in turns from 0 to 1, near enough for color.
float Turns(float y, float x) {
  const float ax = std::fabs(x);
  const float ay = std::fabs(y);
  const float a = std::min(ax, ay) / std::max(std::max(ax, ay), 1e-6f);
  const float s = a * a;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0.0f) r = 3.14159274f - r;
  if (y < 0.0f) r = -r;
  r /= kTwoPi;
  return r < 0.0f ? r + 1.0f : r;
}

// How near `t` is to `at` around the cycle, as a bump `width` wide.
float Lobe(float t, float at, float width) {
  float d = std::fabs(t - at);
  d = std::min(d, 1.0f - d) / width;
  return std::exp(-d * d);
}

// Premultiplied color, laid one on another.
struct Paint {
  float b = 0.0f, g = 0.0f, r = 0.0f, a = 0.0f;

  static Paint From(uint32_t pixel) {
    return Paint{Channel(pixel, 0), Channel(pixel, 1), Channel(pixel, 2), static_cast<float>(pixel >> 24) / 255.0f};
  }
  void Over(uint32_t color, float alpha) {
    if (alpha <= 0.0f) return;
    const float keep = 1.0f - alpha;
    b = Channel(color, 0) * alpha + b * keep;
    g = Channel(color, 1) * alpha + g * keep;
    r = Channel(color, 2) * alpha + r * keep;
    a = alpha + a * keep;
  }
  uint32_t Pack() const {
    return static_cast<uint32_t>(ToByte(a * 255.0f)) << 24 | static_cast<uint32_t>(ToByte(r)) << 16 | static_cast<uint32_t>(ToByte(g)) << 8 | ToByte(b);
  }
};

// Squared distances along a line to its nearest zero, where `f` is 0 or kFar: Felzenszwalb and Huttenlocher's lower
// envelope of parabolas.
void Distance1D(const double* f, int n, double* d, int* v, double* z) {
  int k = 0;
  v[0] = 0;
  z[0] = -kFar;
  z[1] = kFar;
  for (int q = 1; q < n; ++q) {
    const double fq = f[q] + static_cast<double>(q) * q;
    double s = (fq - (f[v[k]] + static_cast<double>(v[k]) * v[k])) / (2.0 * (q - v[k]));
    while (k > 0 && s <= z[k]) {
      --k;
      s = (fq - (f[v[k]] + static_cast<double>(v[k]) * v[k])) / (2.0 * (q - v[k]));
    }
    ++k;
    v[k] = q;
    z[k] = s;
    z[k + 1] = kFar;
  }
  k = 0;
  for (int q = 0; q < n; ++q) {
    while (z[k + 1] < q) ++k;
    const double dq = q - v[k];
    d[q] = dq * dq + f[v[k]];
  }
}

float Hash(int x, int y) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFFu) / 16777216.0f;
}

float Noise(float x, float y) {
  const float fx = std::floor(x);
  const float fy = std::floor(y);
  const int ix = static_cast<int>(fx);
  const int iy = static_cast<int>(fy);
  const float tx = (x - fx) * (x - fx) * (3.0f - 2.0f * (x - fx));
  const float ty = (y - fy) * (y - fy) * (3.0f - 2.0f * (y - fy));
  const float top = Hash(ix, iy) + (Hash(ix + 1, iy) - Hash(ix, iy)) * tx;
  const float bottom = Hash(ix, iy + 1) + (Hash(ix + 1, iy + 1) - Hash(ix, iy + 1)) * tx;
  return top + (bottom - top) * ty;
}

void Disc(uint32_t* pixels, int width, int height, float x, float y, float radius, uint32_t color, float alpha) {
  const int x0 = std::max(static_cast<int>(std::floor(x - radius - 1.0f)), 0);
  const int x1 = std::min(static_cast<int>(std::ceil(x + radius + 1.0f)), width);
  const int y0 = std::max(static_cast<int>(std::floor(y - radius - 1.0f)), 0);
  const int y1 = std::min(static_cast<int>(std::ceil(y + radius + 1.0f)), height);
  for (int py = y0; py < y1; ++py) {
    for (int px = x0; px < x1; ++px) {
      const float cover = std::clamp(radius + 0.5f - std::hypot(static_cast<float>(px) + 0.5f - x, static_cast<float>(py) + 0.5f - y), 0.0f, 1.0f);
      if (cover <= 0.0f) continue;
      uint32_t& pixel = pixels[static_cast<size_t>(py) * width + px];
      Paint paint = Paint::From(pixel);
      paint.Over(color, cover * alpha);
      pixel = paint.Pack();
    }
  }
}

}  // namespace

void AiStroke::Add(PointF point) {
  points.push_back(point);
  bounds = Union(bounds, Around(point, point, radius));
}

RECT MaskBounds(const AiMask& mask) {
  RECT bounds{};
  for (const auto& stroke : mask) bounds = Union(bounds, stroke->bounds);
  return bounds;
}

std::vector<float> MaskCoverage(const AiMask& mask, const RECT& rect, float grow, float soft) {
  const int width = std::max(static_cast<int>(rect.right - rect.left), 0);
  const int height = std::max(static_cast<int>(rect.bottom - rect.top), 0);
  std::vector<float> out(static_cast<size_t>(width) * height, 0.0f);
  const float inverse = 1.0f / std::max(soft, 1e-3f);
  for (const auto& stroke : mask) {
    const size_t count = stroke->points.size();
    if (count == 0) continue;
    const float radius = stroke->radius + grow;
    const size_t segments = count > 1 ? count - 1 : 1;
    for (size_t s = 0; s < segments; ++s) {
      const PointF a = stroke->points[s];
      const PointF b = stroke->points[std::min(s + 1, count - 1)];
      const RECT box = Intersect(Around(a, b, radius + soft), rect);
      for (LONG y = box.top; y < box.bottom; ++y) {
        float* row = out.data() + static_cast<size_t>(y - rect.top) * width;
        for (LONG x = box.left; x < box.right; ++x) {
          const float d = SegmentDistance(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, a, b) - radius;
          float& cover = row[x - rect.left];
          cover = std::max(cover, std::clamp(0.5f - d * inverse, 0.0f, 1.0f));
        }
      }
    }
  }
  return out;
}

Marquee::Marquee(const RECT& area, float k, float line, float glow, float inner, float scan)
    : area_(area), k_(k), line_(std::max(line, 0.5f)), glow_(std::max(glow, 2.0f)), inner_(std::max(inner, 2.0f)), scan_(std::max(scan, 2.0f)) {
  width_ = std::max(1, static_cast<int>(std::ceil(static_cast<float>(area.right - area.left) * k)));
  height_ = std::max(1, static_cast<int>(std::ceil(static_cast<float>(area.bottom - area.top) * k)));
  const size_t pixels = static_cast<size_t>(width_) * height_;
  outside_.assign(pixels, glow_ + 2.0f);
  depth_.assign(pixels, 0.0f);
  band_.assign(static_cast<size_t>(height_), {});
  image_ = Image::Allocate(width_, height_);
  if (image_) std::memset(image_.data(), 0, pixels * 4);
  pending_ = RECT{0, 0, width_, height_};
}

void Marquee::Capsule(PointF a, PointF b, float radius, RECT& changed) {
  const float reach = radius + glow_ + 2.0f;
  const RECT layer{0, 0, width_, height_};
  const RECT box = Intersect(Around(a, b, reach), layer);
  if (Empty(box)) return;
  for (LONG y = box.top; y < box.bottom; ++y) {
    float* row = outside_.data() + static_cast<size_t>(y) * width_;
    for (LONG x = box.left; x < box.right; ++x) {
      const float d = SegmentDistance(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, a, b) - radius;
      if (d < row[x]) row[x] = d;
    }
  }
  changed = Union(changed, box);
  box_ = Union(box_, Intersect(Around(a, b, radius), layer));
}

void Marquee::Add(const AiStroke& stroke, size_t first) {
  const size_t count = stroke.points.size();
  if (count == 0) return;
  const auto to_layer = [&](PointF p) {
    return PointF{(p.x - static_cast<float>(area_.left)) * k_, (p.y - static_cast<float>(area_.top)) * k_};
  };
  const float radius = stroke.radius * k_;
  const size_t segments = count > 1 ? count - 1 : 1;
  RECT changed{};
  for (size_t s = first; s < segments; ++s) Capsule(to_layer(stroke.points[s]), to_layer(stroke.points[std::min(s + 1, count - 1)]), radius, changed);
  if (!Empty(changed)) Settle(changed);
}

void Marquee::Reset(const AiMask& mask) {
  std::fill(outside_.begin(), outside_.end(), glow_ + 2.0f);
  std::fill(depth_.begin(), depth_.end(), 0.0f);
  for (auto& row : band_) row.clear();
  if (image_) std::memset(image_.data(), 0, static_cast<size_t>(width_) * height_ * 4);
  lit_ = RECT{};
  box_ = RECT{};
  scan_top_ = scan_bottom_ = 0;
  RECT changed{};
  for (const auto& stroke : mask) {
    const size_t count = stroke->points.size();
    if (count == 0) continue;
    const auto to_layer = [&](PointF p) {
      return PointF{(p.x - static_cast<float>(area_.left)) * k_, (p.y - static_cast<float>(area_.top)) * k_};
    };
    const size_t segments = count > 1 ? count - 1 : 1;
    for (size_t s = 0; s < segments; ++s) {
      Capsule(to_layer(stroke->points[s]), to_layer(stroke->points[std::min(s + 1, count - 1)]), stroke->radius * k_, changed);
    }
  }
  if (!Empty(changed)) Settle(changed);
  pending_ = RECT{0, 0, width_, height_};
}

float Marquee::Signed(size_t at) const {
  const float out = outside_[at];
  if (out > 0.0f) return out;
  return -std::max(-out, depth_[at] - 1.0f);
}

// Where the mask's distances changed, how deep inside it each pixel lies, measured exactly to the nearest pixel outside,
// as the sweeps' own distances fall short where two of them overlap; and the pixels within reach of the edge.
void Marquee::Settle(const RECT& changed) {
  const int reach = static_cast<int>(std::ceil(inner_)) + 3;
  const RECT layer{0, 0, width_, height_};
  const RECT keep = Intersect(Inflate(changed, reach), layer);
  const RECT edt = Intersect(Inflate(changed, reach * 2), layer);
  const int ew = edt.right - edt.left;
  const int eh = edt.bottom - edt.top;
  if (ew <= 0 || eh <= 0) return;
  const int longest = std::max(ew, eh);
  column_.resize(static_cast<size_t>(ew) * eh);
  line_in_.resize(static_cast<size_t>(longest));
  line_out_.resize(static_cast<size_t>(longest));
  parabolas_.resize(static_cast<size_t>(longest));
  bounds_.resize(static_cast<size_t>(longest) + 1);
  for (int x = 0; x < ew; ++x) {
    for (int y = 0; y < eh; ++y) line_in_[static_cast<size_t>(y)] = outside_[static_cast<size_t>(edt.top + y) * width_ + edt.left + x] > 0.0f ? 0.0 : kFar;
    Distance1D(line_in_.data(), eh, line_out_.data(), parabolas_.data(), bounds_.data());
    for (int y = 0; y < eh; ++y) column_[static_cast<size_t>(y) * ew + x] = line_out_[static_cast<size_t>(y)];
  }
  const double most = inner_ + 3.0f;
  uint32_t* pixels = image_ ? reinterpret_cast<uint32_t*>(image_.data()) : nullptr;
  std::vector<int> fresh;
  RECT lit{};
  for (LONG y = keep.top; y < keep.bottom; ++y) {
    std::copy_n(column_.data() + static_cast<size_t>(y - edt.top) * ew, ew, line_in_.data());
    Distance1D(line_in_.data(), ew, line_out_.data(), parabolas_.data(), bounds_.data());
    fresh.clear();
    LONG first = -1;
    LONG last = -1;
    for (LONG x = keep.left; x < keep.right; ++x) {
      const size_t at = static_cast<size_t>(y) * width_ + x;
      depth_[at] = static_cast<float>(std::min(std::sqrt(line_out_[static_cast<size_t>(x - edt.left)]), most));
      const float distance = Signed(at);
      if (InBand(distance)) {
        fresh.push_back(static_cast<int>(x));
      } else if (pixels != nullptr) {
        pixels[at] = Rest(static_cast<int>(x), static_cast<int>(y), distance);
      }
      if (distance < glow_ + 1.0f) {
        if (first < 0) first = x;
        last = x;
      }
    }
    if (first >= 0) lit = Union(lit, RECT{first, y, last + 1, y + 1});
    std::vector<int>& band = band_[static_cast<size_t>(y)];
    const ptrdiff_t from = std::lower_bound(band.begin(), band.end(), static_cast<int>(keep.left)) - band.begin();
    const ptrdiff_t to = std::lower_bound(band.begin(), band.end(), static_cast<int>(keep.right)) - band.begin();
    band.erase(band.begin() + from, band.begin() + to);
    band.insert(band.begin() + from, fresh.begin(), fresh.end());
  }
  lit_ = Union(lit_, lit);
  pending_ = Union(pending_, keep);
}

uint32_t Marquee::Rest(int x, int y, float distance) const {
  if (distance >= 0.0f) return 0u;
  Paint paint;
  paint.Over(AiHue((static_cast<float>(x) / static_cast<float>(width_) + static_cast<float>(y) / static_cast<float>(height_)) * 0.25f), config::kAiVeilAlpha);
  return paint.Pack();
}

uint32_t Marquee::Shade(int x, int y, float distance, float turn, float work, float scan_y) const {
  const float px = static_cast<float>(x) + 0.5f;
  const float py = static_cast<float>(y) + 0.5f;
  float p = Turns(py - static_cast<float>(box_.top + box_.bottom) * 0.5f, px - static_cast<float>(box_.left + box_.right) * 0.5f) - turn;
  p -= std::floor(p);
  const uint32_t hue = AiHue(p * 2.0f);
  const float head = std::max(Lobe(p, 0.0f, 0.07f), Lobe(p, 0.5f, 0.07f));
  Paint paint;
  if (distance < 0.5f) {
    const uint32_t veil = AiHue((static_cast<float>(x) / static_cast<float>(width_) + static_cast<float>(y) / static_cast<float>(height_)) * 0.25f);
    paint.Over(veil, config::kAiVeilAlpha * std::clamp(0.5f - distance, 0.0f, 1.0f));
  }
  float glow = 0.0f;
  if (distance > 0.0f) {
    const float u = 1.0f - distance / glow_;
    if (u > 0.0f) glow = u * u * (0.35f + 0.65f * u);
  } else {
    const float u = 1.0f + distance / inner_;
    if (u > 0.0f) glow = u * u * 0.5f;
  }
  paint.Over(hue, std::min(glow * config::kAiGlowAlpha * (0.7f + 0.5f * head) * (1.0f + 0.35f * work), 1.0f));
  if (work > 0.0f && scan_y >= 0.0f && distance < 0.0f) {
    const float dy = scan_y - py;
    float scan = std::exp(-(dy / 1.6f) * (dy / 1.6f)) + (dy > 0.0f ? 0.4f * std::exp(-dy / scan_) : 0.0f);
    scan *= config::kAiScanAlpha * work * std::clamp(-distance, 0.0f, 1.0f);
    paint.Over(Mix(hue, config::kAiSpark, 0.55f), std::min(scan, 1.0f));
  }
  const float edge = std::exp(-(distance / line_) * (distance / line_)) * (0.82f + 0.18f * head);
  paint.Over(Mix(hue, config::kAiSpark, 0.3f + 0.5f * head), edge);
  return paint.Pack();
}

RECT Marquee::Render(float turn, float work, float scan) {
  if (!image_) return RECT{};
  auto* pixels = reinterpret_cast<uint32_t*>(image_.data());
  float scan_y = -1.0f;
  int top = 0;
  int bottom = 0;
  if (work > 0.0f && !Empty(box_)) {
    scan_y = static_cast<float>(box_.top) + static_cast<float>(box_.bottom - box_.top) * std::clamp(scan, 0.0f, 1.0f);
    top = std::max(static_cast<int>(box_.top), static_cast<int>(std::floor(scan_y - scan_ * 4.0f)));
    bottom = std::min(static_cast<int>(box_.bottom), static_cast<int>(std::ceil(scan_y + 4.0f)));
    if (bottom < top) bottom = top;
  }
  for (LONG y = lit_.top; y < lit_.bottom; ++y) {
    for (const int x : band_[static_cast<size_t>(y)]) {
      const size_t at = static_cast<size_t>(y) * width_ + x;
      pixels[at] = Shade(x, static_cast<int>(y), Signed(at), turn, work, scan_y);
    }
  }
  RECT dirty = Union(pending_, lit_);
  // Deep inside, only the rows the line crosses change, and those it crossed the last time go back.
  const bool before = scan_bottom_ > scan_top_;
  const bool now = bottom > top;
  if (before || now) {
    const int from = before && now ? std::min(scan_top_, top) : (now ? top : scan_top_);
    const int to = before && now ? std::max(scan_bottom_, bottom) : (now ? bottom : scan_bottom_);
    for (int y = from; y < to; ++y) {
      const bool crossing = y >= top && y < bottom;
      if (!crossing && !(y >= scan_top_ && y < scan_bottom_)) continue;
      for (LONG x = box_.left; x < box_.right; ++x) {
        const size_t at = static_cast<size_t>(y) * width_ + x;
        const float distance = Signed(at);
        if (distance >= 0.0f || InBand(distance)) continue;
        pixels[at] = crossing ? Shade(static_cast<int>(x), y, distance, turn, work, scan_y) : Rest(static_cast<int>(x), y, distance);
      }
      dirty = Union(dirty, RECT{box_.left, y, box_.right, y + 1});
    }
  }
  scan_top_ = top;
  scan_bottom_ = bottom;
  pending_ = RECT{};
  return Intersect(dirty, RECT{0, 0, width_, height_});
}

Reveal::Reveal(const Image& old, const std::vector<float>& weight, const RECT& rect, float k, int margin, float speed, float rise, float dot)
    : k_(k), margin_(margin), rise_(rise) {
  const int width = rect.right - rect.left;
  const int height = rect.bottom - rect.top;
  if (width <= 0 || height <= 0 || !old || old.width() != width || old.height() != height || weight.size() != static_cast<size_t>(width) * height) return;
  inner_width_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(width) * k)));
  inner_height_ = std::max(1, static_cast<int>(std::lround(static_cast<float>(height) * k)));
  origin_ = PointF{static_cast<float>(rect.left) - static_cast<float>(margin) / k, static_cast<float>(rect.top) - static_cast<float>(margin) / k};
  image_ = Image::Allocate(inner_width_ + margin * 2, inner_height_ + margin * 2);
  if (!image_) return;
  const size_t inner = static_cast<size_t>(inner_width_) * inner_height_;
  old_.assign(inner, 0u);
  weight_.assign(inner, 0.0f);
  threshold_.assign(inner, 1.0f);
  const bool same = inner_width_ == width && inner_height_ == height;
  const Image scaled = same ? Image() : ResampleArea(old, 0.0, 0.0, width, height, inner_width_, inner_height_);
  const Image& colors = same ? old : scaled;
  if (!colors) return;

  double sum_x = 0.0;
  double sum_y = 0.0;
  double sum = 0.0;
  for (int y = 0; y < inner_height_; ++y) {
    const auto* row = reinterpret_cast<const uint32_t*>(colors.data() + static_cast<ptrdiff_t>(y) * colors.stride());
    const int wy = std::min(height - 1, static_cast<int>((static_cast<float>(y) + 0.5f) * static_cast<float>(height) / static_cast<float>(inner_height_)));
    for (int x = 0; x < inner_width_; ++x) {
      const int wx = std::min(width - 1, static_cast<int>((static_cast<float>(x) + 0.5f) * static_cast<float>(width) / static_cast<float>(inner_width_)));
      const size_t at = static_cast<size_t>(y) * inner_width_ + x;
      old_[at] = row[x] | 0xFF000000u;
      const float w = weight[static_cast<size_t>(wy) * width + wx];
      weight_[at] = w;
      if (w > 0.0f) {
        sum_x += static_cast<double>(x) * w;
        sum_y += static_cast<double>(y) * w;
        sum += w;
      }
    }
  }
  if (sum <= 0.0) return;
  const float cx = static_cast<float>(sum_x / sum) + 0.5f;
  const float cy = static_cast<float>(sum_y / sum) + 0.5f;
  float reach = 1.0f;
  for (int y = 0; y < inner_height_; ++y) {
    for (int x = 0; x < inner_width_; ++x) {
      if (weight_[static_cast<size_t>(y) * inner_width_ + x] > 0.0f) reach = std::max(reach, std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy));
    }
  }
  // It breaks up from the middle outward along a ragged front.
  const float grain = std::max(dot * 7.0f, 3.0f);
  float low = 1e9f;
  float high = -1e9f;
  for (int y = 0; y < inner_height_; ++y) {
    for (int x = 0; x < inner_width_; ++x) {
      const size_t at = static_cast<size_t>(y) * inner_width_ + x;
      if (weight_[at] <= 0.0f) continue;
      const float fx = static_cast<float>(x);
      const float fy = static_cast<float>(y);
      const float rough = 0.65f * Noise(fx / grain, fy / grain) + 0.35f * Noise(fx / (grain * 0.4f) + 17.0f, fy / (grain * 0.4f) + 31.0f);
      const float t = 0.5f * std::hypot(fx + 0.5f - cx, fy + 0.5f - cy) / reach + 0.5f * rough;
      threshold_[at] = t;
      low = std::min(low, t);
      high = std::max(high, t);
    }
  }
  const float span = std::max(high - low, 1e-3f);
  std::vector<int> candidates;
  for (size_t at = 0; at < inner; ++at) {
    if (weight_[at] <= 0.0f) continue;
    threshold_[at] = (threshold_[at] - low) / span;
    if (weight_[at] > 0.25f) candidates.push_back(static_cast<int>(at));
  }
  if (candidates.empty()) return;
  std::mt19937 random(static_cast<unsigned>(GetTickCount64()));
  std::uniform_real_distribution<float> unit(0.0f, 1.0f);
  const size_t count = std::min(static_cast<size_t>(config::kRevealParticles), candidates.size());
  particles_.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const int at = candidates[static_cast<size_t>(unit(random) * static_cast<float>(candidates.size() - 1) + 0.5f)];
    const float x = static_cast<float>(at % inner_width_) + unit(random);
    const float y = static_cast<float>(at / inner_width_) + unit(random);
    float dx = x - cx;
    float dy = y - cy;
    const float length = std::hypot(dx, dy);
    if (length < 1e-3f) {
      const float angle = unit(random) * kTwoPi;
      dx = std::cos(angle);
      dy = std::sin(angle);
    } else {
      dx /= length;
      dy /= length;
    }
    const float swing = (unit(random) - 0.5f) * 1.3f;
    const float c = std::cos(swing);
    const float s = std::sin(swing);
    const float pace = speed * (0.3f + 0.7f * unit(random));
    Particle particle;
    particle.x = x + static_cast<float>(margin);
    particle.y = y + static_cast<float>(margin);
    particle.vx = (dx * c - dy * s) * pace;
    particle.vy = (dx * s + dy * c) * pace;
    particle.born = (threshold_[static_cast<size_t>(at)] + 0.08f) / 1.16f * config::kRevealTime;
    particle.size = dot * (0.6f + 1.0f * unit(random));
    particle.alpha = 0.55f + 0.45f * unit(random);
    particle.hue = unit(random);
    particle.phase = unit(random) * kTwoPi;
    particle.color = old_[static_cast<size_t>(at)];
    particles_.push_back(particle);
  }
}

bool Reveal::Render(float t) {
  if (!image_) return false;
  const int full_width = image_.width();
  const int full_height = image_.height();
  auto* pixels = reinterpret_cast<uint32_t*>(image_.data());
  std::memset(image_.data(), 0, static_cast<size_t>(full_width) * full_height * 4);
  const float front_at = -0.08f + 1.16f * t / config::kRevealTime;
  for (int y = 0; y < inner_height_; ++y) {
    uint32_t* row = pixels + static_cast<size_t>(y + margin_) * full_width + margin_;
    for (int x = 0; x < inner_width_; ++x) {
      const size_t at = static_cast<size_t>(y) * inner_width_ + x;
      const float w = weight_[at];
      if (w <= 0.0f) continue;
      const float d = threshold_[at] - front_at;
      const float keep = std::clamp(d / 0.05f, 0.0f, 1.0f);
      const float front = std::fabs(d) < 0.12f ? w * std::exp(-(d / 0.03f) * (d / 0.03f)) : 0.0f;
      if (keep <= 0.0f && front < 0.004f) continue;
      Paint paint;
      paint.Over(old_[at], keep);
      paint.Over(Mix(AiHue(threshold_[at] * 0.5f + t * 0.35f), config::kAiSpark, 0.35f), std::min(front * 0.9f, 1.0f));
      row[x] = paint.Pack();
    }
  }
  const float life = config::kParticleLife;
  for (const Particle& particle : particles_) {
    const float age = t - particle.born;
    if (age < 0.0f || age >= life) continue;
    const float a = age / life;
    const float travel = life * (a - 0.5f * a * a);
    const float x = particle.x + particle.vx * travel + std::sin(age * 8.0f + particle.phase) * particle.size * 1.2f * a;
    const float y = particle.y + particle.vy * travel - rise_ * age * a;
    uint32_t color = Mix(particle.color, AiHue(particle.hue + 0.4f * a), std::min(1.0f, a * 1.8f));
    if (a < 0.12f) color = Mix(color, config::kAiSpark, (1.0f - a / 0.12f) * 0.6f);
    Disc(pixels, full_width, full_height, x, y, particle.size * (1.0f - 0.45f * a), color, particle.alpha * std::pow(1.0f - a, 1.4f));
  }
  return t < config::kRevealTime + config::kParticleLife;
}

}  // namespace sstk
