// Default build settings: every color and shadow. Colors are 0xRRGGBB, and opacities run from 0 to 1.
//
// Visual language, "Graphite Glass": warm graphite and porcelain, so the screenshot itself is the most colorful thing
// on screen. One brand hue, cobalt, marks the program in a few places only: the one action that finishes a window, and
// the badge that says a drop will land. Red says a drop will delete. The icon, and selections, stay graphite and
// porcelain. Flat colors only.
#pragma once

#include <cstdint>

namespace sstk::config {

// The brand's cobalt, and a lighter one that keeps its weight on dark faces.
inline constexpr uint32_t kCobalt = 0x2342FF;
inline constexpr uint32_t kCobaltOnDark = 0x3D5AFF;

// Capture flash, at its peak for each strength in core.h: off, soft, normal, and bright.
inline constexpr uint32_t kFlashColor = 0xFFFFFF;
inline constexpr float kFlashPeaks[] = {0.0f, 0.14f, 0.26f, 0.42f};

// Thumbnails.
inline constexpr uint32_t kCardBorderColor = 0xFFFFFF;
inline constexpr float kCardBorderAlpha = 1.0f;
inline constexpr float kDeckOpacityPerLevel = 0.14f;
inline constexpr float kSwipeEndOpacity = 0.90f;
inline constexpr float kExitOpacity = 0.86f;

// Region selector.
inline constexpr uint32_t kGlassTint = 0x16171A;
inline constexpr float kGlassTintAlpha = 0.80f;
inline constexpr uint32_t kPorcelain = 0xF3F2EF;
inline constexpr uint32_t kGlyphOnGlass = 0xFFFFFF;
inline constexpr float kGlyphOnGlassAlpha = 0.74f;
inline constexpr uint32_t kGlyphOnPorcelain = 0x16171A;
inline constexpr uint32_t kHoverVeilColor = 0xFFFFFF;
inline constexpr float kHoverVeilAlpha = 0.10f;
inline constexpr float kShortcutInk = 0.46f;  // The keycaps beside an option's name, as a share of the name's ink.

// The outcome of a scrolling screenshot, filling the selector for a moment, and the ink on it.
inline constexpr uint32_t kScrollSucceeded = 0x1C7C43;
inline constexpr uint32_t kScrollPartial = 0x0D4527;
inline constexpr uint32_t kScrollFailed = 0x8E1519;
inline constexpr uint32_t kStatusInk = 0xFFFFFF;
inline constexpr float kStatusInkAlpha = 0.94f;
inline constexpr float kFinishHintAlpha = 0.58f;

// The hairline around the selector and the rubbish bin.
inline constexpr uint32_t kCapsuleHairlineColor = 0xFFFFFF;
inline constexpr float kCapsuleHairlineAlpha = 0.14f;

// The selector's colors: over a screenshot, and in each theme of the editing panel.
struct CapsuleStyle {
  uint32_t glass;
  uint32_t hairline;
  float hairline_alpha;
  uint32_t glyph;  // On the glass.
  float glyph_alpha;
  uint32_t pill;
  uint32_t pill_glyph;
  uint32_t hover;
  float hover_alpha;
  bool shortcuts;  // Whether the scroll option's name carries the keys that start it.
};

inline constexpr CapsuleStyle kCapsuleOnScreen{kGlassTint, kCapsuleHairlineColor, kCapsuleHairlineAlpha, kGlyphOnGlass, kGlyphOnGlassAlpha,
                                               kPorcelain, kGlyphOnPorcelain, kHoverVeilColor, kHoverVeilAlpha, true};

// Dragging.
inline constexpr uint32_t kDropBlue = kCobalt;

// Rubbish bin.
inline constexpr uint32_t kBinRed = 0x8E1519;
inline constexpr uint32_t kBinRedOver = 0x9E181D;
inline constexpr uint32_t kBinInk = 0xFFFFFF;

// The program's icon.
inline constexpr uint32_t kLogoTile = 0x16171A;
inline constexpr uint32_t kLogoInk = 0xF3F2EF;
inline constexpr float kLogoRimAlpha = 0.12f;  // A hairline that keeps the tile's edge on dark backgrounds.

// The setup and About window, in each Windows app theme. Buttons are a face and the ink on it; a veil of the hover
// color lightens or darkens the face under the pointer, twice as strong while pressed.
struct SetupButtonColors {
  uint32_t face;
  uint32_t ink;
  uint32_t hover;
  float hover_alpha;
};

struct SetupPalette {
  uint32_t body;
  uint32_t title;
  uint32_t text;
  SetupButtonColors primary;
  SetupButtonColors secondary;
  SetupButtonColors danger;
  uint32_t track;
  uint32_t progress;
  uint32_t focus;
};

inline constexpr SetupPalette kSetupDark{
    0x16171A, 0xF3F2EF, 0x8E8F94,
    {kCobaltOnDark, 0xFFFFFF, 0xFFFFFF, 0.10f},
    {0x2A2B30, 0xF3F2EF, 0xFFFFFF, 0.06f},
    {0x8E1519, 0xFFFFFF, 0xFFFFFF, 0.07f},
    0x2A2B30, kCobaltOnDark, 0x8E8F94,
};

inline constexpr SetupPalette kSetupLight{
    0xF3F2EF, 0x16171A, 0x6B6C70,
    {kCobalt, 0xFFFFFF, 0xFFFFFF, 0.12f},
    {0xE3E2DE, 0x16171A, 0x000000, 0.05f},
    {0x8E1519, 0xFFFFFF, 0xFFFFFF, 0.07f},
    0xE0DFDB, kCobalt, 0x6B6C70,
};

// Settings, in each theme. Its rows sit on cards of the surface color, parted by hairlines. A control that is on, and
// the chosen choice, take the page's ink as the selector's chosen option does; cobalt stays on Check for Updates.
struct SettingsPalette {
  uint32_t surface;
  uint32_t hairline;
  float hairline_alpha;
  uint32_t chosen;    // Behind the chosen section.
  uint32_t hover;     // A veil over a section under the pointer.
  float hover_alpha;
  uint32_t off;       // A switch's track when off,
  uint32_t off_knob;  // and its knob.
  uint32_t on;
  uint32_t on_knob;
  uint32_t groove;    // The track of a choice, and the face of a button.
  uint32_t pill;      // The chosen option of a choice.
  uint32_t pill_ink;
  uint32_t border;    // Around the window on Windows 11, and around it while it moves into Settings.
  uint32_t danger;    // The danger zone's subheading and the edge of its card, which the Reset button's deep red face
  float danger_alpha;   // matches, going brighter once it asks for a second press.
  uint32_t confirm;
  float thumb_alpha;  // The scroll bar's thumb, in the hairline's color.
  float lift_alpha;   // A markup tool's row while it is carried, in the hover color.
  float mark_alpha;   // Under selected text, in the text's ink.
};

inline constexpr SettingsPalette kSettingsDark{
    0x1E1F23, 0xFFFFFF, 0.07f,
    0x2A2B30, 0xFFFFFF, 0.04f,
    0x3A3B41, 0xA9AAAF, 0xF3F2EF, 0x16171A,
    0x2A2B30, 0xF3F2EF, 0x16171A,
    0x35363C,
    0xD8474C, 0.55f, 0xB3242A,
    0.22f, 0.10f, 0.22f,
};

inline constexpr SettingsPalette kSettingsLight{
    0xFFFFFF, 0x000000, 0.07f,
    0xE3E2DE, 0x000000, 0.035f,
    0xD3D2CD, 0xFFFFFF, 0x16171A, 0xF3F2EF,
    0xE8E7E3, 0x16171A, 0xF3F2EF,
    0xD3D2CD,
    0x8E1519, 0.45f, 0xB3242A,
    0.25f, 0.08f, 0.14f,
};

// The close button under the pointer, as Windows draws its own.
inline constexpr uint32_t kCloseHover = 0xC42B1C;
inline constexpr uint32_t kCloseHoverInk = 0xFFFFFF;
inline constexpr float kClosePressAlpha = 0.86f;
inline constexpr float kCloseDisabledAlpha = 0.35f;  // Of the cross while the window may not close.

// The editing panel, in each Windows app theme.
struct EditorPalette {
  uint32_t body;          // Behind the picture.
  float outside_scrim;    // Black over the picture past the crop, which darkens it rather than fading it out.
  uint32_t control;       // Round buttons and clusters.
  uint32_t control_ink;
  float disabled_alpha;   // Of the ink on a control with nothing to do.
  uint32_t hover;
  float hover_alpha;
  uint32_t done;
  uint32_t done_ink;
  uint32_t frame;         // The crop frame and its handles,
  uint32_t halo;          // and the soft edge that keeps them apart from the picture.
  float halo_alpha;
  uint32_t panel;         // The markup toolbar and its popovers.
  uint32_t hairline;      // Around them and the buttons along the top, as around the selector.
  float hairline_alpha;
  uint32_t barrel;        // The tools' bodies.
  uint32_t barrel_shade;
  uint32_t barrel_edge;
  uint32_t chosen;        // The chosen width in a popover, and the ink on it.
  uint32_t chosen_ink;
  uint32_t text;
  float shield_alpha;     // Black over the other monitors.
  CapsuleStyle capsule;
};

inline constexpr EditorPalette kEditorDark{
    0x0E0F11, 0.66f,
    0x232428, 0xF3F2EF, 0.30f, 0xFFFFFF, 0.08f,
    kCobaltOnDark, 0xFFFFFF,
    0xF3F2EF, 0x000000, 0.40f,
    0x1D1E22, 0xFFFFFF, 0.10f,
    0x34353B, 0x1B1C1F, 0x4A4B52,
    0xF3F2EF, 0x16171A, 0xF3F2EF,
    0.45f,
    {0x232428, 0xFFFFFF, 0.10f, 0xFFFFFF, 0.70f, 0xF3F2EF, 0x16171A, 0xFFFFFF, 0.08f, false},
};

inline constexpr EditorPalette kEditorLight{
    0xF3F2EF, 0.50f,
    0xE4E3DF, 0x16171A, 0.30f, 0x000000, 0.06f,
    kCobalt, 0xFFFFFF,
    0x16171A, 0xFFFFFF, 0.60f,
    0xFFFFFF, 0x000000, 0.06f,
    0xFFFFFF, 0xCFCEC9, 0xBDBCB7,
    0x16171A, 0xF3F2EF, 0x16171A,
    0.25f,
    {0xE4E3DF, 0x000000, 0.06f, 0x16171A, 0.62f, 0xFFFFFF, 0x16171A, 0x000000, 0.06f, false},
};

// Markup. The toolbar's five colors; the sixth swatch opens a grid of more.
inline constexpr uint32_t kInkColors[] = {0x000000, 0x0A84FF, 0x30D158, 0xFFD60A, 0xFF453A};
inline constexpr uint32_t kRulerBody = 0x2A2B30;
inline constexpr float kRulerAlpha = 0.84f;
inline constexpr float kRulerStowAlpha = 0.4f;  // Dragged over the toolbar, where letting go puts it away.
inline constexpr float kBrushCursorHaloAlpha = 0.38f;
inline constexpr uint32_t kRulerInk = 0xF3F2EF;
inline constexpr uint32_t kPencilWood = 0xE9C793;
inline constexpr uint32_t kNibSteel = 0xA9ADB4;
inline constexpr uint32_t kEraserRubber = 0xF4A3B4;

// AI erase, the one place the panel shows hue of its own: light running from cyan through blue and indigo to violet, in
// what is painted to clear, on the tool and the button that clears it, and in the particles it breaks up into.
inline constexpr uint32_t kAiEraserCyan = 0x64D2FF;
inline constexpr uint32_t kAiEraserBlue = 0x0A84FF;
inline constexpr uint32_t kAiEraserIndigo = 0x5E5CE6;
inline constexpr uint32_t kAiEraserViolet = 0xBF5AF2;
inline constexpr uint32_t kAiEraserSpark = 0xFFFFFF;
inline constexpr float kAiEraserButtonGlowAlpha = 0.50f;
inline constexpr float kAiEraserToolGlowAlpha = 0.85f;  // The glow at the chosen AI eraser's tip, at its brightest.
inline constexpr float kAiEraserOutsideAlpha = 0.6f;    // The light past the crop, dimmed with the picture there.
// Shadows are always neutral black. Blur and offset are in device independent pixels.
struct ShadowSpec {
  float sigma;
  float alpha;
  float offset;
  float spread = 0.0f;
};

// A resting thumbnail: a wide ambient layer and a tight contact layer. They never fall on the taskbar.
inline constexpr ShadowSpec kCardShadowAmbient{9.0f, 0.26f, 5.0f};
inline constexpr ShadowSpec kCardShadowContact{1.5f, 0.14f, 1.0f};
inline constexpr float kBehindShadowAlpha = 0.5f;

// The selector and the rubbish bin, and in the editing panel every control above the picture: the buttons along the top,
// the markup toolbar, and its folded button.
inline constexpr ShadowSpec kCapsuleShadow{9.0f, 0.34f, 4.0f};

// A thumbnail in the air.
inline constexpr ShadowSpec kDragShadowWide{15.0f, 0.34f, 11.0f};
inline constexpr ShadowSpec kDragShadowTight{3.5f, 0.16f, 2.5f};

// The setup window's shadow while it moves into Settings and back, standing in for the one Windows 11 gives it when it
// is the active window, so that the hand-over at either end can't be seen. Measured on screen against white at 175%
// and rebuilt from three layers to within two levels in 255 along the edges and corners. Windows draws it darker for a
// window in the dark theme: the same shape, more opaque.
inline constexpr ShadowSpec kStageShadowLight[] = {{9.85f, 0.079f, -21.5f, -15.6f}, {20.2f, 0.205f, 38.7f, -4.0f}, {17.0f, 0.227f, 8.7f, -4.6f}};
inline constexpr ShadowSpec kStageShadowDark[] = {{9.85f, 0.195f, -21.5f, -15.6f}, {20.2f, 0.402f, 38.7f, -4.0f}, {17.0f, 0.590f, 8.7f, -4.6f}};

// The toolbar's grip, in the controls' ink at these alphas: resting, under the pointer, and held.
inline constexpr float kToolbarGripAlpha = 0.26f;
inline constexpr float kToolbarGripHoverAlpha = 0.42f;
inline constexpr float kToolbarGripHeldAlpha = 0.62f;

}  // namespace sstk::config
