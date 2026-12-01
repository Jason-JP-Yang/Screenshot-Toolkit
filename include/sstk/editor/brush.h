// The markup tools' marks: stamps laid along a smooth path through a stroke's points, drawn into coverage masks, and
// laid into the picture. Pencil, crayon, and brush show a paper grain fixed to the picture, so going over a mark again
// finds the same grain, as on paper.
#pragma once

#include "sstk/editor/document.h"

namespace sstk {

// How far laying a stroke in progress has got.
struct StampTrail {
  size_t segment = 0;  // The next span between points.
  float carry = 0.0f;  // Distance along the path since the last stamp.
  float travelled = 0.0f;
  bool started = false;
  float speed = 0.0f;
  float head = -1.0f;     // How much a mouse's stroke was flicked at its start, once its points tell; it starts full till then.
  float soak = 0.0f;      // Seconds of rest the brush's ink has soaked in for, fading as it moves on.
  float thin = -1.0f;     // The share of the width a mouse's speed leaves, following it along the stroke, once moving.
  float peak = 1.0f;      // The most a mouse's eraser has grown in the stroke.
  bool reshaped = false;  // Stamps laid before changed, and the stroke must be drawn again.
};

// The least a mouse's eraser shrinks back to in a stroke, keeping a share of the most it has grown.
inline float EraserFloor(const StampTrail& trail) { return 1.0f + (trail.peak - 1.0f) * config::kEraserHold; }

// Lays the stamps for the spans its points settle so far, or for all of them once the stroke is finished. Returns the
// index of the first new stamp.
size_t LayStamps(Stroke& stroke, StampTrail& trail, bool finished);

// Lays every stamp again from the start, as a finished stroke has them: a mouse's stroke narrows at an end it flicked.
void RelayStamps(Stroke& stroke);

// The highlighter's chisel is swept from each mark on to the next, so its edges run straight rather than in steps: a
// mark is drawn again once the next one comes.
inline bool SweepsStamps(const Stroke& stroke) { return stroke.tool == Tool::kHighlighter; }

// Strides count pixels, not bytes.

// Coverage of stamps [first, last) over `area`, plane pixels, into `mask`: one float a pixel.
void DrawStamps(const Stroke& stroke, size_t first, size_t last, const RECT& area, float* mask, int stride);
inline void DrawStroke(const Stroke& stroke, const RECT& area, float* mask, int stride) {
  DrawStamps(stroke, 0, stroke.stamps.size(), area, mask, stride);
}

// Lays a stroke's coverage into opaque pixels. `base` is the picture under every stroke, which rubbing out brings back.
void BlendStroke(const Stroke& stroke, const float* mask, int mask_stride, uint32_t* pixels, ptrdiff_t stride, const uint32_t* base,
                 ptrdiff_t base_stride, int width, int height);

// The same over clear premultiplied pixels, as nearly as a stroke that multiplies can be shown on nothing.
void PaintStroke(const Stroke& stroke, const float* mask, int mask_stride, uint32_t* pixels, ptrdiff_t stride, int width, int height);

// The mark a tool lays where a mouse sets it down, for the pointer to show: plane pixels, and radians clockwise.
struct TipShape {
  float radius = 0.0f;  // Along the long axis.
  float aspect = 1.0f;  // The short axis over the long one.
  float angle = 0.0f;   // Of the long axis.
  bool chisel = false;  // A rectangle rather than round.
};
TipShape TipOf(Tool tool, float width);

// The pieces eraser strokes cut a stroke into where they rub out its whole width, each a stroke of its own with a run
// of its stamps; drawn together, they draw exactly as the whole did. Empty when it stays in one piece.
std::vector<Stroke> CutApart(const Stroke& stroke, const std::vector<const Stroke*>& erasers);

// Whether any of its stamps comes within `reach` of a point.
bool Touches(const Stroke& stroke, float x, float y, float reach);

// How far from its center a stamp may leave a mark: a soft or ragged edge, a pencil on its side, and wet ink bleeding
// past it included.
inline float StampReach(const Stamp& stamp) { return stamp.radius * (1.35f + 1.4f * stamp.wet) + 2.0f; }

}  // namespace sstk
