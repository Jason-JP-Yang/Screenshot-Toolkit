// What the editing panel makes of a screenshot: the markup drawn on it, the part kept, and which way up it is. Places
// are plane pixels, as card.h numbers them: the screen's own, reaching past it for a window or a scrolling screenshot.
#pragma once

#include "sstk/base/platform.h"
#include "sstk/config/markup.h"

#include <dcommon.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace sstk {

class Image;

// In the toolbar's order. The first kInkTools lay down color. The AI eraser paints what the AI erase is to clear.
enum class Tool { kPen, kMonoline, kHighlighter, kPencil, kCrayon, kBrush, kEraser, kAiEraser, kLasso, kRuler };
inline constexpr int kToolCount = 10;
inline constexpr int kInkTools = 6;

inline bool IsInk(Tool tool) { return static_cast<int>(tool) < kInkTools; }

struct InkPoint {
  float x, y;
  float pressure;  // 0 to 1.
  float tilt;      // 0 upright, 1 lying flat.
  float azimuth;   // Radians, the way the pen leans.
  double time;
};

// One mark of the brush. Its shape is the tool's: round, a slanted nib, or a chisel.
struct Stamp {
  float x, y;
  float radius;  // Along the long axis.
  float aspect;  // The short axis over the long one.
  float angle;   // Radians, of the long axis.
  float alpha;
  float cut;      // The paper's grain below this level is left bare, for the tools that show it.
  float heading;  // Radians, the way the stroke was going.
  float along;    // How far along the stroke it lies, which lines up streaks from one mark to the next.
  float wet;      // How far wet ink bleeds past the mark, as a share of its radius.
  float dry;      // How much a fast brush breaks into bristle streaks.
  float soak;     // How much ink a resting brush soaked in here, from 0 to 1.
  uint32_t grain_seed;  // Varies the marks of one stroke from each other.
};

struct Stroke {
  Tool tool = Tool::kPen;  // An ink tool, or the eraser for pixels rubbed out.
  uint32_t color = 0;      // 0xRRGGBB.
  float opacity = 1.0f;
  float width = 1.0f;      // Plane pixels.
  float scale = 1.0f;      // Plane pixels per device independent pixel, which sizes the paper's grain.
  float zoom = 1.0f;       // Screen pixels per plane pixel as it was drawn, which tells how fast the hand moved.
  float tone = 1.0f;       // How light the picture is where it began, from 0 to 1, which sets how the ink mixes in.
  float chisel = config::kChiselAngleDegrees;  // The highlighter's chisel, in degrees clockwise.
  bool mouse = false;      // Drawn with a mouse, which has no pressure.
  uint32_t seed = 0;
  uint32_t family = 0;     // Pieces the eraser cut one stroke into share one, and are drawn together as it was.
  std::vector<InkPoint> points;
  std::vector<Stamp> stamps;
  RECT bounds{};  // What the stamps reach.
};

using StrokeList = std::vector<std::shared_ptr<const Stroke>>;

// A part of a picture the AI erase made again: its colors, and in alpha how much of them takes the picture's place.
// The markup stays over it.
struct ErasePatch {
  int source = 0;
  RECT rect{};  // Plane pixels.
  std::shared_ptr<const Image> pixels;
};

using PatchList = std::vector<std::shared_ptr<const ErasePatch>>;

struct EditDocument {
  StrokeList strokes;
  PatchList patches;  // In the order they were made.
  RECT crop{};     // The part kept.
  int option = 0;  // The panel's option it came from; 0 is a part chosen by hand.
  int source = 0;  // The picture it is cut from: the screen's, or one of a window or a scrolling screenshot.
  int turns = 0;   // Quarter turns clockwise.
};

// The tools as last left, which every editing panel starts with.
struct ToolBox {
  struct Ink {
    uint32_t color;
    float opacity;
    int width;
  };
  Tool tool = Tool::kPen;
  Tool last_ink = Tool::kPen;
  std::array<Ink, kInkTools> inks{};
  int eraser_width = config::kEraserWidth;
  int ai_eraser_width = config::kAiEraserWidth;
  float chisel = config::kChiselAngleDegrees;  // Turned by Shift and the wheel.
  bool object_eraser = false;
  uint32_t custom_color = 0x8E5CF7;
  bool custom_used = false;
  // Where the markup toolbar was left: standing along a side or lying across, and how far along the room it moves in,
  // from the left and from the top, each from 0 to 1.
  bool toolbar_upright = false;
  float toolbar_x = 0.5f;
  float toolbar_y = 1.0f;

  ToolBox();
  float WidthOf(Tool tool, int index) const;  // Device independent pixels.
  float CurrentWidth() const;
};

ToolBox& Tools();

// Plane to the turned picture and back, about the plane's origin. A quarter turn clockwise takes (x, y) to (-y, x).
struct PointF {
  float x, y;
};
PointF Turn(PointF point, int turns);
RECT TurnRect(const RECT& rect, int turns);
// The plane pixel a pixel of the turned picture shows.
POINT TurnedPixel(int x, int y, int turns);
D2D_MATRIX_3X2_F TurnMatrix(int turns);

RECT Union(const RECT& a, const RECT& b);
bool Overlaps(const RECT& a, const RECT& b);
bool Same(const RECT& a, const RECT& b);

}  // namespace sstk
