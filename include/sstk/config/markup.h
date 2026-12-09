// Default build settings: the markup tools. Widths are device independent pixels of the screenshot as the screen showed
// it, five to a tool, and opacities run from 0 to 1.
#pragma once

#include <cstdint>

namespace sstk::config {

struct InkDefaults {
  float widths[5];
  int width;  // The one chosen at first.
  uint32_t color;  // 0xRRGGBB
  float opacity;
};

// In the toolbar's order: ink pen, monoline, highlighter, pencil, crayon, ink brush.
inline constexpr InkDefaults kInkDefaults[] = {
    {{2.0f, 3.2f, 5.0f, 8.0f, 12.0f}, 1, 0xFF453A, 1.0f},
    {{2.0f, 3.5f, 6.0f, 10.0f, 15.0f}, 1, 0x0A84FF, 1.0f},
    {{8.0f, 13.0f, 19.0f, 26.0f, 36.0f}, 2, 0xFFD60A, 0.80f},
    {{2.2f, 4.0f, 7.0f, 12.0f, 18.0f}, 1, 0x000000, 1.0f},
    {{4.0f, 7.0f, 11.0f, 16.0f, 24.0f}, 1, 0xFF453A, 1.0f},
    {{8.0f, 14.0f, 22.0f, 34.0f, 48.0f}, 1, 0x0A84FF, 1.0f},
};
inline constexpr float kEraserWidths[] = {6.0f, 12.0f, 20.0f, 32.0f, 50.0f};
inline constexpr int kEraserWidth = 2;
// The AI eraser paints round, its whole width at any pressure.
inline constexpr float kAiEraserWidths[] = {14.0f, 24.0f, 38.0f, 56.0f, 80.0f};
inline constexpr int kAiEraserWidth = 2;

// How each tool lays down its marks.
struct BrushTuning {
  float spacing;         // Between stamps, as a share of their diameter.
  float pressure_floor;  // The share of the width left at the lightest touch; 1 ignores pressure.
  float flow;            // How much one stamp lays down, from 0 to 1.
  float grain;           // The paper's grain, in pixels at 100%, or 0 for none.
  float grain_bite;      // How much the grain decides: 0 not at all, 1 only its peaks take color.
  float taper;           // The length of the narrowing ends, in widths, or 0 for none.
};

inline constexpr BrushTuning kBrushTuning[] = {
    {0.08f, 0.30f, 1.00f, 0.0f, 0.00f, 1.6f},  // Ink pen: pressure and speed, with a slanted nib.
    {0.10f, 1.00f, 1.00f, 0.0f, 0.00f, 0.0f},  // Monoline: one width throughout.
    {0.07f, 1.00f, 1.00f, 0.0f, 0.00f, 0.0f},  // Highlighter: a chisel, multiplied into the picture.
    {0.16f, 0.55f, 0.70f, 1.7f, 0.70f, 0.0f},  // Pencil: graphite on grain, building up where it passes again.
    {0.18f, 0.70f, 0.90f, 3.2f, 0.85f, 0.0f},  // Crayon: wax that skips the grain's hollows.
    {0.08f, 0.18f, 0.95f, 1.8f, 0.18f, 1.2f},  // Ink brush: wet, bleeding, and lighter as it runs dry.
};
inline constexpr BrushTuning kEraserTuning{0.10f, 0.40f, 1.00f, 0.0f, 0.00f, 0.0f};  // A pen's pressure sizes it.
// With a mouse the eraser is its set size when moved at an ordinary pace, and grows smoothly as the mouse sweeps
// faster. Once grown, it keeps part of that size for the rest of the stroke, and its preview, which grows with it,
// shrinks back smoothly once the stroke is let go.
inline constexpr float kEraserGrowth = 2.0f;       // Its size at full sweep, against its set size.
inline constexpr float kEraserSlow = 250.0f;       // Device independent pixels a second on screen, up to which it keeps its size,
inline constexpr float kEraserFast = 1600.0f;      // and from which it is fully grown.
inline constexpr float kEraserGrowTime = 0.15f;    // Seconds to grow most of the way,
inline constexpr float kEraserShrinkTime = 0.45f;  // and to shrink back.
inline constexpr float kEraserHold = 0.5f;         // The share of its largest growth it keeps for the rest of the stroke.
inline constexpr float kEraserSettleTime = 0.25f;  // Seconds over which the preview comes back to the set size once let go.

inline constexpr float kNibAspect = 0.72f;
inline constexpr float kNibAngleDegrees = -38.0f;
inline constexpr float kChiselAspect = 0.30f;
inline constexpr float kChiselAngleDegrees = 78.0f;

// The pencil: graphite takes only the paper's tooth and drags into fine streaks along the stroke, each mark sits a
// little differently, and going over it again darkens it without filling the tooth's hollows.
inline constexpr float kPencilStreak = 0.32f;    // How much the streaks decide where graphite takes, against the paper.
inline constexpr float kPencilContrast = 2.2f;   // How sharply the paper's tooth stands out of its hollows.
inline constexpr float kPencilJitter = 0.10f;    // Of the radius: how far each mark wanders, and how much its size varies.
inline constexpr float kPencilLayer = 0.14f;     // How much each overlapping mark adds over the strongest one.
// The crayon: wax takes the paper's peaks with ragged edges, smears along the stroke, and leaves flecks of paper.
inline constexpr float kCrayonStreak = 0.40f;
inline constexpr float kCrayonContrast = 2.4f;
inline constexpr float kCrayonJitter = 0.14f;
inline constexpr float kCrayonFlecks = 0.08f;    // The share of paper left as flecks.
inline constexpr float kCrayonLayer = 0.10f;

// The ink brush: a full brush lays dense ink that dries darker at its edges and bleeds into the paper's fibers; as it
// runs out, and the faster it moves, it goes lighter and breaks into dry bristle streaks.
inline constexpr float kBrushRim = 0.32f;        // How much darker the ink dries at its edges.
inline constexpr float kBrushBleed = 0.70f;      // Of the radius, how far a full, slow brush bleeds.
inline constexpr float kBrushBleedInk = 0.38f;   // How dark the bleed is, against the mark.
inline constexpr float kBrushLoad = 48.0f;       // Widths of stroke over which the brush gives up most of its ink.
inline constexpr float kBrushLeast = 0.55f;      // What an empty brush still lays down.
inline constexpr float kBrushThirst = 0.45f;     // How dry, in bristle streaks, an empty brush goes however slowly it moves.
inline constexpr float kBrushDrySpeed = 650.0f;  // Device independent pixels a second where the brush starts to go dry,
inline constexpr float kBrushDrySpan = 1800.0f;  // and over how much more speed it goes fully dry.
inline constexpr float kBrushPool = 0.05f;       // How much more each overlapping mark adds, where the brush crosses or stops.
// Where the brush rests, its ink soaks in: the longer it stays, the wider and farther it bleeds and the deeper its
// middle, and moving on it leaves the soaked ink behind it for a little way.
inline constexpr float kBrushRestSpeed = 60.0f;   // Device independent pixels a second on screen: time past what moving this fast takes is rest.
inline constexpr float kBrushSoakDelay = 0.30f;   // Seconds of rest before any soaks in, so a brush set down and moved on shows none,
inline constexpr float kBrushSoakTime = 0.7f;     // and past them, the seconds that bring the soak most of the way.
inline constexpr float kBrushSoakReach = 1.2f;    // Widths over which the soak fades as the brush moves on.
inline constexpr float kBrushSoakBleed = 1.1f;    // Of the radius, how much farther a full soak bleeds.
inline constexpr float kBrushSoakSwell = 0.25f;   // How much wider its mark.
inline constexpr float kBrushSoakHalo = 0.30f;    // How much darker its bleed.
inline constexpr float kBrushSoakDeep = 0.40f;    // How much deeper than the ink itself its middle goes.
inline constexpr double kBrushSoakTick = 0.05;    // Seconds between the looks at a brush resting while it is held.

// A mouse has no pressure: it presses this hard, and the ink pen and the brush thin with its speed instead.
inline constexpr float kMousePressure = 0.62f;
inline constexpr float kMouseThinning = 0.00045f;  // Per pixel a second.
inline constexpr float kMouseThinnest = 0.55f;
// The ink pen thins more gently, by the hand's own speed on screen, and its width follows the speed only gradually
// along the stroke, so that one quick or slow moment between the mouse's reports does not show.
inline constexpr float kPenThinning = 0.00026f;  // Per device independent pixel a second on screen.
inline constexpr float kPenThinnest = 0.74f;
inline constexpr float kThinningEase = 28.0f;    // Device independent pixels on screen over which the width comes most of the way.
// A mouse reports at least this often while it moves, so a longer span between its points held a rest, which says
// nothing of its speed.
inline constexpr double kMouseStep = 0.02;
// A mouse's stroke narrows at an end only where it was flicked: moving fast there, without resting before it moved or
// after it stopped. Speeds and lengths are device independent pixels on screen.
inline constexpr float kFlickRestShort = 0.035f;  // Seconds of rest that still make a flick,
inline constexpr float kFlickRestLong = 0.090f;   // and from which the end stays full.
inline constexpr float kFlickSlow = 350.0f;       // A second: below this the end stays full,
inline constexpr float kFlickFast = 1100.0f;      // and from this it narrows all the way.
inline constexpr float kFlickStir = 1.5f;         // How far the mouse goes before it counts as moving.
inline constexpr float kFlickReach = 16.0f;       // How much of the stroke the speed is taken over.
inline constexpr float kTaperTip = 0.35f;         // The share of the width left at the very tip.

// Ink looks at the picture where a stroke begins. Over a dark one, translucent ink mixes as light does, keeping its
// color bright rather than muddy; the highlighter lifts the dark toward its color rather than darkening it, leaving
// light text light; and a soaked brush goes denser rather than darker.
inline constexpr float kInkDarkTone = 0.30f;      // The picture's middle lightness, from 0 to 1, up to which it counts as dark,
inline constexpr float kInkLightTone = 0.55f;     // and from which as light.
inline constexpr float kHighlighterGlow = 0.60f;  // Over a dark picture, how much of its color the highlighter brings.

// Each new point is moved this share of the way from the last one, which smooths the hand's tremor. 1 keeps it as is.
inline constexpr float kSmoothingMouse = 0.55f;
inline constexpr float kSmoothingPen = 0.82f;

// The lasso takes a stroke when at least this share of its points lie inside the loop.
inline constexpr float kLassoShare = 0.5f;

}  // namespace sstk::config
