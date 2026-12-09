// What the AI eraser paints: round sweeps in plane pixels, and the distances from the area they cover, which its light
// is drawn from. The distances are kept on the processor and worked out again only where a sweep reaches.
#pragma once

#include "sstk/editor/document.h"

#include <memory>
#include <vector>

namespace sstk {

// One sweep of the AI eraser, in plane pixels.
struct AiEraserStroke {
  std::vector<PointF> points;
  float radius = 0.0f;
  RECT bounds{};

  void Add(PointF point);
};

using AiEraserMask = std::vector<std::shared_ptr<const AiEraserStroke>>;

RECT MaskBounds(const AiEraserMask& mask);
// How much of each pixel of `rect` the mask covers, from 0 to 1, its edge pushed out by `grow` plane pixels and softened
// over `soft`.
std::vector<float> MaskCoverage(const AiEraserMask& mask, const RECT& rect, float grow, float soft);

// Signed distances to the edge of what is painted, below zero inside, over `area` of the plane at `k` cells to a plane
// pixel, kept out to `reach` past it and in to `inner` within it until settled. Each sweep also leaves when it flared:
// a time that lies further back the further a cell is from the sweep, fading out over `soft` across its edge, so that a
// flare settling over `flare` seconds runs smoothly into what was painted before. Lengths are plane pixels.
class MaskField {
 public:
  MaskField(const RECT& area, float k, float reach, float inner, float soft, float flare);

  const RECT& area() const { return area_; }
  float k() const { return k_; }
  float reach() const { return reach_; }
  int width() const { return width_; }
  int height() const { return height_; }
  const std::vector<float>& distances() const { return signed_; }
  const std::vector<float>& births() const { return births_; }
  float deepest() const { return deepest_; }
  RECT painted() const;  // The plane pixels the sweeps cover.

  // A sweep added from its segment `first` on, painted at `now`. Its depth is exact only near the edge until settled.
  void Add(const AiEraserStroke& stroke, size_t first, float now);
  void Settle();
  // The whole mask again, painted long before.
  void Reset(const AiEraserMask& mask);
  // The cells changed since the last call.
  RECT TakeChanges();

  PointF Middle() const;
  float At(PointF plane) const;

 private:
  void Capsule(PointF a, PointF b, float radius, bool fresh, float now, RECT& changed, RECT& core);
  void Depths(const RECT& keep, const RECT& search);
  void Outside(const RECT& region);

  RECT area_;
  float k_;
  float reach_;
  int inner_cells_;
  float soft_;
  float flare_;
  int width_ = 0;
  int height_ = 0;
  std::vector<float> outside_;  // Past the nearest sweep, below zero inside it, which falls short where sweeps overlap.
  std::vector<float> signed_;
  std::vector<float> births_;
  RECT box_{};      // The cells the sweeps cover.
  RECT changes_{};
  float deepest_ = 0.0f;
  std::vector<double> column_, line_in_, line_out_, bounds_;
  std::vector<int> parabolas_, nearest_, rows_;
};

}  // namespace sstk
