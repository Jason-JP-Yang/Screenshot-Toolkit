#include "sstk/editor/aierasermask.h"

#include <algorithm>
#include <cmath>

namespace sstk {

namespace {

constexpr double kFar = 1e12;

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

// Squared distances along a line to its nearest zero, where `f` is 0 or kFar, and which point that is: Felzenszwalb and
// Huttenlocher's lower envelope of parabolas.
void Distance1D(const double* f, int n, double* d, int* v, double* z, int* nearest) {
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
    nearest[q] = v[k];
  }
}

}  // namespace

void AiEraserStroke::Add(PointF point) {
  points.push_back(point);
  bounds = Union(bounds, Around(point, point, radius));
}

RECT MaskBounds(const AiEraserMask& mask) {
  RECT bounds{};
  for (const auto& stroke : mask) bounds = Union(bounds, stroke->bounds);
  return bounds;
}

std::vector<float> MaskCoverage(const AiEraserMask& mask, const RECT& rect, float grow, float soft) {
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

MaskField::MaskField(const RECT& area, float k, float reach, float inner, float soft, float flare)
    : area_(area), k_(k), reach_(std::max(reach, 1.0f)), soft_(std::max(soft, 1.0f)), flare_(flare) {
  width_ = std::max(1, static_cast<int>(std::ceil(static_cast<float>(area.right - area.left) * k)));
  height_ = std::max(1, static_cast<int>(std::ceil(static_cast<float>(area.bottom - area.top) * k)));
  inner_cells_ = static_cast<int>(std::ceil(inner * k)) + 2;
  const size_t cells = static_cast<size_t>(width_) * height_;
  outside_.assign(cells, reach_);
  signed_.assign(cells, reach_);
  births_.assign(cells, -1e4f);
}

RECT MaskField::painted() const {
  if (Empty(box_)) return RECT{};
  return RECT{area_.left + static_cast<LONG>(std::floor(static_cast<float>(box_.left) / k_)), area_.top + static_cast<LONG>(std::floor(static_cast<float>(box_.top) / k_)),
              area_.left + static_cast<LONG>(std::ceil(static_cast<float>(box_.right) / k_)), area_.top + static_cast<LONG>(std::ceil(static_cast<float>(box_.bottom) / k_))};
}

// Past a sweep the nearest sweep's distance is exact; inside, the depth comes from the cells outside. `changed` gathers
// the cells within reach, `core` those the sweep covers. A fresh sweep flares at `now` over itself and a little past it.
void MaskField::Capsule(PointF a, PointF b, float radius, bool fresh, float now, RECT& changed, RECT& core) {
  const RECT cells{0, 0, width_, height_};
  const auto to_cells = [&](const RECT& plane) {
    return RECT{static_cast<LONG>(std::floor(static_cast<float>(plane.left - area_.left) * k_)), static_cast<LONG>(std::floor(static_cast<float>(plane.top - area_.top) * k_)),
                static_cast<LONG>(std::ceil(static_cast<float>(plane.right - area_.left) * k_)), static_cast<LONG>(std::ceil(static_cast<float>(plane.bottom - area_.top) * k_))};
  };
  const RECT box = Intersect(to_cells(Around(a, b, radius + std::max(reach_, soft_))), cells);
  if (Empty(box)) return;
  const float inverse = 1.0f / k_;
  const float half = soft_ * 0.5f;
  for (LONG y = box.top; y < box.bottom; ++y) {
    const size_t line = static_cast<size_t>(y) * width_;
    float* row = outside_.data() + line;
    float* born = births_.data() + line;
    const float py = static_cast<float>(area_.top) + (static_cast<float>(y) + 0.5f) * inverse;
    for (LONG x = box.left; x < box.right; ++x) {
      const float px = static_cast<float>(area_.left) + (static_cast<float>(x) + 0.5f) * inverse;
      const float d = SegmentDistance(px, py, a, b) - radius;
      if (d < row[x]) row[x] = d;
      if (fresh && d < half) {
        const float weight = std::clamp(0.5f - d / soft_, 0.0f, 1.0f);
        if (weight > 0.01f) born[x] = std::max(born[x], now + flare_ * std::log(weight));
      }
    }
  }
  changed = Union(changed, box);
  const RECT covered = Intersect(to_cells(Around(a, b, radius)), cells);
  core = Union(core, covered);
  box_ = Union(box_, covered);
}

// Cells past every sweep take their exact distance as it is.
void MaskField::Outside(const RECT& region) {
  for (LONG y = region.top; y < region.bottom; ++y) {
    const size_t row = static_cast<size_t>(y) * width_;
    for (LONG x = region.left; x < region.right; ++x) {
      const float out = outside_[row + x];
      if (out > 0.0f) signed_[row + x] = out;
    }
  }
  changes_ = Union(changes_, region);
}

// The depth of every cell in `keep`. Near the edge it is the sweeps' own distance, which is exact there and gives the edge
// exactly where it is. Deeper in, where two sweeps cross and their own distances fall short, it comes from the nearest
// cell outside within `search`: as far as that cell, less that cell's own exact distance to the edge.
void MaskField::Depths(const RECT& keep, const RECT& search) {
  const int ew = search.right - search.left;
  const int eh = search.bottom - search.top;
  if (ew <= 0 || eh <= 0) return;
  const int longest = std::max(ew, eh);
  column_.resize(static_cast<size_t>(ew) * eh);
  rows_.resize(static_cast<size_t>(ew) * eh);
  line_in_.resize(static_cast<size_t>(longest));
  line_out_.resize(static_cast<size_t>(longest));
  parabolas_.resize(static_cast<size_t>(longest));
  nearest_.resize(static_cast<size_t>(longest));
  bounds_.resize(static_cast<size_t>(longest) + 1);
  for (int x = 0; x < ew; ++x) {
    for (int y = 0; y < eh; ++y) {
      line_in_[static_cast<size_t>(y)] = outside_[static_cast<size_t>(search.top + y) * width_ + search.left + x] > 0.0f ? 0.0 : kFar;
    }
    Distance1D(line_in_.data(), eh, line_out_.data(), parabolas_.data(), bounds_.data(), nearest_.data());
    for (int y = 0; y < eh; ++y) {
      column_[static_cast<size_t>(y) * ew + x] = line_out_[static_cast<size_t>(y)];
      rows_[static_cast<size_t>(y) * ew + x] = nearest_[static_cast<size_t>(y)];
    }
  }
  const float inverse = 1.0f / k_;
  // Where nothing outside is within the search, the cell lies deeper than anything that shows.
  const float unseen = static_cast<float>(longest) * 0.5f * inverse;
  for (LONG y = keep.top; y < keep.bottom; ++y) {
    const int ly = y - search.top;
    std::copy_n(column_.data() + static_cast<size_t>(ly) * ew, ew, line_in_.data());
    Distance1D(line_in_.data(), ew, line_out_.data(), parabolas_.data(), bounds_.data(), nearest_.data());
    for (LONG x = keep.left; x < keep.right; ++x) {
      const size_t at = static_cast<size_t>(y) * width_ + x;
      const float out = outside_[at];
      float value = out;
      if (out <= 0.0f) {
        const int lx = x - search.left;
        float depth = unseen;
        if (line_out_[static_cast<size_t>(lx)] < kFar * 0.5) {
          const int sx = nearest_[static_cast<size_t>(lx)];
          const int sy = rows_[static_cast<size_t>(ly) * ew + sx];
          const float dx = static_cast<float>(lx - sx);
          const float dy = static_cast<float>(ly - sy);
          depth = std::sqrt(dx * dx + dy * dy) * inverse - outside_[static_cast<size_t>(search.top + sy) * width_ + search.left + sx];
        }
        const float own = -out;
        const float blend = std::clamp((own * k_ - 1.5f) / 1.5f, 0.0f, 1.0f);
        value = -(own + (std::max(own, depth) - own) * blend * blend * (3.0f - 2.0f * blend));
        deepest_ = std::max(deepest_, -value);
      }
      signed_[at] = value;
    }
  }
  changes_ = Union(changes_, keep);
}

void MaskField::Add(const AiEraserStroke& stroke, size_t first, float now) {
  const size_t count = stroke.points.size();
  if (count == 0) return;
  const size_t segments = count > 1 ? count - 1 : 1;
  RECT changed{};
  RECT core{};
  for (size_t s = first; s < segments; ++s) Capsule(stroke.points[s], stroke.points[std::min(s + 1, count - 1)], stroke.radius, true, now, changed, core);
  if (Empty(changed)) return;
  // Only near what the sweep covers do depths change; farther out, only the distances past it.
  Outside(changed);
  const RECT cells{0, 0, width_, height_};
  if (!Empty(core)) Depths(Intersect(Inflate(core, inner_cells_), cells), Intersect(Inflate(core, inner_cells_ * 2), cells));
}

void MaskField::Settle() {
  if (Empty(box_)) return;
  const RECT whole = Intersect(Inflate(box_, 2), RECT{0, 0, width_, height_});
  deepest_ = 0.0f;
  Depths(whole, whole);
}

void MaskField::Reset(const AiEraserMask& mask) {
  std::fill(outside_.begin(), outside_.end(), reach_);
  std::fill(signed_.begin(), signed_.end(), reach_);
  std::fill(births_.begin(), births_.end(), -1e4f);
  changes_ = RECT{0, 0, width_, height_};
  box_ = RECT{};
  deepest_ = 0.0f;
  RECT changed{};
  RECT core{};
  for (const auto& stroke : mask) {
    const size_t count = stroke->points.size();
    if (count == 0) continue;
    const size_t segments = count > 1 ? count - 1 : 1;
    for (size_t s = 0; s < segments; ++s) Capsule(stroke->points[s], stroke->points[std::min(s + 1, count - 1)], stroke->radius, false, 0.0f, changed, core);
  }
  // Every cell a sweep's distances reach is written again, inside or past it.
  if (!Empty(changed)) {
    const RECT cells{0, 0, width_, height_};
    const RECT whole = Intersect(Inflate(changed, 2), cells);
    Depths(whole, whole);
  }
}

RECT MaskField::TakeChanges() {
  const RECT changes = changes_;
  changes_ = RECT{};
  return changes;
}

PointF MaskField::Middle() const {
  double sum_x = 0.0;
  double sum_y = 0.0;
  double count = 0.0;
  for (LONG y = box_.top; y < box_.bottom; ++y) {
    for (LONG x = box_.left; x < box_.right; ++x) {
      if (signed_[static_cast<size_t>(y) * width_ + x] > 0.0f) continue;
      sum_x += static_cast<double>(x) + 0.5;
      sum_y += static_cast<double>(y) + 0.5;
      count += 1.0;
    }
  }
  if (count <= 0.0) return PointF{static_cast<float>(area_.left + area_.right) * 0.5f, static_cast<float>(area_.top + area_.bottom) * 0.5f};
  return PointF{static_cast<float>(area_.left) + static_cast<float>(sum_x / count) / k_, static_cast<float>(area_.top) + static_cast<float>(sum_y / count) / k_};
}

float MaskField::At(PointF plane) const {
  const int x = std::clamp(static_cast<int>((plane.x - static_cast<float>(area_.left)) * k_), 0, width_ - 1);
  const int y = std::clamp(static_cast<int>((plane.y - static_cast<float>(area_.top)) * k_), 0, height_ - 1);
  return signed_[static_cast<size_t>(y) * width_ + x];
}

}  // namespace sstk
