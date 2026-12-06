// AI erase on the picture: what is painted to clear, lit around its edge in blue running into violet while it waits and
// while it is erased, and the old picture breaking up into particles as the erased one comes through. Both are drawn on
// the processor for one view, in pixels laid over the plane, and move with the picture until drawn again.
#pragma once

#include "sstk/editor/document.h"
#include "sstk/graphics/image.h"

#include <memory>
#include <vector>

namespace sstk {

// One sweep of the AI eraser, round, in plane pixels.
struct AiStroke {
  std::vector<PointF> points;
  float radius = 0.0f;
  RECT bounds{};

  void Add(PointF point);
};

using AiMask = std::vector<std::shared_ptr<const AiStroke>>;

RECT MaskBounds(const AiMask& mask);
// How much of each pixel of `rect` the mask covers, from 0 to 1, its edge pushed out by `grow` plane pixels and softened
// over `soft`.
std::vector<float> MaskCoverage(const AiMask& mask, const RECT& rect, float grow, float soft);

// The light around a mask, over `area` of the plane at `k` of its pixels to a plane pixel. Lengths are its pixels: half
// the bright edge, how far the light reaches out and in, and the trail of the line that crosses it while it is erased.
class Marquee {
 public:
  Marquee(const RECT& area, float k, float line, float glow, float inner, float scan);

  const RECT& area() const { return area_; }
  float k() const { return k_; }
  const Image& image() const { return image_; }

  // A sweep added from its segment `first` on, or the whole mask again.
  void Add(const AiStroke& stroke, size_t first);
  void Reset(const AiMask& mask);

  // Lit for a moment: the colors have run `turn` of the way round; while it is erased, `work` is 1 and the line
  // crossing it has come `scan` of the way down. Returns what changed, in its pixels.
  RECT Render(float turn, float work, float scan);

 private:
  void Capsule(PointF a, PointF b, float radius, RECT& changed);
  void Settle(const RECT& changed);
  float Signed(size_t at) const;
  bool InBand(float distance) const { return distance > -(inner_ + 1.0f) && distance < glow_ + 1.0f; }
  uint32_t Rest(int x, int y, float distance) const;
  uint32_t Shade(int x, int y, float distance, float turn, float work, float scan_y) const;

  RECT area_;
  float k_;
  int width_ = 0;
  int height_ = 0;
  float line_, glow_, inner_, scan_;
  std::vector<float> outside_;  // How far outside the nearest sweep, negative inside it.
  std::vector<float> depth_;    // How far inside the mask, from its edge.
  std::vector<std::vector<int>> band_;  // Per row, the pixels within reach of the edge, drawn every time.
  RECT lit_{};       // What the light reaches.
  RECT box_{};       // What the mask covers.
  RECT pending_{};   // Drawn at rest since the last time.
  int scan_top_ = 0;  // The rows the crossing line drew last time.
  int scan_bottom_ = 0;
  Image image_;
  std::vector<double> column_, line_in_, line_out_, bounds_;
  std::vector<int> parabolas_;
};

// The old picture over a part of the plane breaking up as the new one comes through. `old` holds its opaque pixels over
// `rect` and `weight` how much each changes; it is drawn at `k` of its pixels to a plane pixel with `margin` of them
// around it, and its particles fly at `speed` and drift up by `rise`, its pixels a second, `dot` across.
class Reveal {
 public:
  Reveal(const Image& old, const std::vector<float>& weight, const RECT& rect, float k, int margin, float speed, float rise, float dot);

  PointF origin() const { return origin_; }  // The plane point of its top left corner.
  float k() const { return k_; }
  const Image& image() const { return image_; }

  // At `t` seconds from its start; false once it is over.
  bool Render(float t);

 private:
  struct Particle {
    float x, y, vx, vy;
    float born, size, alpha, hue, phase;
    uint32_t color;
  };

  float k_;
  int margin_;
  PointF origin_{};
  int inner_width_ = 0;
  int inner_height_ = 0;
  float rise_;
  std::vector<uint32_t> old_;
  std::vector<float> weight_;
  std::vector<float> threshold_;
  std::vector<Particle> particles_;
  Image image_;
};

}  // namespace sstk
