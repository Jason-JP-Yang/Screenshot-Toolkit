// The markup toolbar: the tools standing in a row with the chosen one raised, the colors, and a button that folds it
// away into a round one in the screen's corner nearest to it. Pressing the chosen tool again opens its popover: widths
// and opacity for one that lays down color, widths and kind for the eraser, widths for the AI eraser, or until its
// extension is ready, where that stands and a button on to Settings. The last swatch opens a grid of colors. Once the AI eraser has painted something, the button that erases it stands beside it.
//
// Only the grip on its edge carries it. Let go, it settles on the nearest place of an even grid over the screen, lying
// across, or standing up along a side when let go near one. Its tools point toward the middle of the screen, and their
// labels stay upright.
#pragma once

#include "sstk/config/colors.h"
#include "sstk/editor/document.h"
#include "sstk/graphics/compositor.h"
#include "sstk/graphics/motion.h"

#include <array>
#include <vector>

namespace sstk {

enum class ToolbarEvent { kNone, kTool, kInk, kColor, kRuler, kFolded, kUnfolded, kPlaced, kErase, kGetExtension };

// The AI erase button: away, ready to erase what is painted, or showing that it is being erased.
enum class EraseButton { kHidden, kReady, kWorking };

// The edge of the screen the toolbar rests against, or none where it floats over the picture.
enum class ToolbarSide { kNone, kBottom, kTop, kLeft, kRight };

class MarkupToolbar {
 public:
  // `ceiling` is the top of the space below the controls along the top, where the toolbar and its button may go.
  MarkupToolbar(Compositor& compositor, IDCompositionVisual* parent, float scale, SIZE monitor, float ceiling, const config::EditorPalette& palette);
  MarkupToolbar(const MarkupToolbar&) = delete;
  MarkupToolbar& operator=(const MarkupToolbar&) = delete;

  void Show(const TimeBase& now, double delay);
  void Hide(const TimeBase& now);
  void Fold(bool fold, const TimeBase& now);
  bool folded() const { return folded_; }
  bool shown() const { return shown_; }

  // The ruler is a tool that stays on while another draws.
  void SetRuler(bool on, const TimeBase& now);
  bool ruler() const { return ruler_; }

  // Where the unfolded toolbar rests, and the edge it rests along.
  RECT panel() const { return panel_; }
  ToolbarSide side() const;

  bool Contains(POINT point) const;
  bool OnGrip(POINT point) const;  // Under the pointer, or held.
  bool popover_open() const { return popover_ != Popover::kNone; }
  ToolbarEvent Press(POINT point, const TimeBase& now);
  ToolbarEvent Drag(POINT point, const TimeBase& now);
  ToolbarEvent Release(const TimeBase& now);
  void Hover(POINT point, const TimeBase& now);
  void ClosePopover(const TimeBase& now);

  // Brings the tools and colors in line with Tools(), after a change made elsewhere.
  void Refresh(const TimeBase& now);

  // It shows beside the AI eraser while the toolbar is open and no popover is.
  void SetErase(EraseButton state, const TimeBase& now);

 private:
  enum class Popover { kNone, kInk, kEraser, kAiEraser, kExtension, kColors };

  struct Slot {
    Tool tool;
    RECT rect{};
    ComPtr<IDCompositionVisual> holder;  // At the tool's resting place,
    ComPtr<IDCompositionVisual> visual;  // and the tool, raised from it along the toolbar's depth.
    ComPtr<IDCompositionSurface> art;
    AnimFloat lift_x, lift_y;
    float raised = 0.0f;
    // The AI eraser's glow, beneath it, breathing while it is chosen.
    ComPtr<IDCompositionVisual> glow;
    ComPtr<IDCompositionEffectGroup> glow_effect;
    AnimFloat glow_alpha;
    bool breathing = false;
    double breath_from = 0.0;
  };

  struct Swatch {
    RECT rect{};
    ComPtr<IDCompositionVisual> visual;
    bool hue = false;
    uint32_t color = 0;
    int shown_state = -1;
  };

  Image ToolImage(Tool tool, bool percent, int turns) const;  // With its opacity printed on it below 100, when `percent`.
  void RenderTool(Slot& slot);
  void RenderBadge();
  void Morph(bool fold, const TimeBase& now, bool immediate);
  void RenderSwatches();
  void Lift(const TimeBase& now);
  void Breathe(Slot& slot, bool on, const TimeBase& now);
  int ChosenSwatch() const;  // -1 for none, the swatch count for the grid's color.
  Tool InkTool() const;      // The tool a color applies to.
  void SetColor(uint32_t color, bool custom, const TimeBase& now);
  void OpenPopover(Popover kind, POINT anchor, const TimeBase& now);
  void RenderPopover();
  void PlaceKnob();
  RECT Inner(float left, float top, float width, float height) const;
  Slot* SlotOf(Tool tool);

  // The AI erase button.
  void BuildErase();
  void RenderErase();
  void PlaceErase();
  void ShowErase(const TimeBase& now);  // In or out, as its state and the toolbar's call for.
  void SpinErase(float period, const TimeBase& now);

  // Placing.
  SIZE Extent(bool upright) const;
  RECT Room(bool upright) const;  // Where the toolbar's corner may go.
  bool UprightFits() const;
  RECT Settle(POINT center, bool upright) const;  // The grid's place nearest to a center.
  int TurnsAt(const RECT& rect, bool upright) const;  // How the tools there are turned from standing, to point inward.
  RECT ButtonRect(const RECT& from) const;  // The corner nearest to the toolbar.
  void Keep() const;  // Remembers the place for the next panel.
  void Layout();      // Places everything inside the toolbar for its place.
  void PlaceGrip(bool held, const TimeBase& now, bool immediate);
  void Land(const RECT& rect, bool upright, const TimeBase& now);

  Compositor& compositor_;
  float scale_;
  SIZE monitor_;
  float ceiling_;
  const config::EditorPalette& palette_;

  // One shape that is the toolbar unfolded and the round button folded, and slides and narrows from one to the other.
  ComPtr<IDCompositionVisual> layer_;
  ComPtr<IDCompositionVisual> root_;
  ComPtr<IDCompositionEffectGroup> root_effect_;
  ComPtr<IDCompositionVisual> shape_;
  ComPtr<IDCompositionScaleTransform> lift_;  // Raises the toolbar held by its grip, about the grip.
  ComPtr<IDCompositionVisual> wide_shadow_;
  ComPtr<IDCompositionEffectGroup> wide_shadow_effect_;
  ComPtr<IDCompositionVisual> round_shadow_;
  ComPtr<IDCompositionEffectGroup> round_shadow_effect_;
  ComPtr<IDCompositionVisual> outer_;
  ComPtr<IDCompositionRectangleClip> outer_clip_;
  ComPtr<IDCompositionVisual> inner_;
  ComPtr<IDCompositionRectangleClip> inner_clip_;
  ComPtr<IDCompositionVisual> contents_;
  ComPtr<IDCompositionEffectGroup> contents_effect_;
  ComPtr<IDCompositionVisual> tools_;
  ComPtr<IDCompositionRectangleClip> tools_clip_;
  ComPtr<IDCompositionVisual> fold_face_;
  ComPtr<IDCompositionVisual> fold_veil_;
  ComPtr<IDCompositionEffectGroup> fold_veil_effect_;
  ComPtr<IDCompositionVisual> fold_icon_;
  ComPtr<IDCompositionVisual> grip_;
  ComPtr<IDCompositionEffectGroup> grip_effect_;
  ComPtr<IDCompositionRectangleClip> grip_clip_;
  ComPtr<IDCompositionVisual> badge_;
  ComPtr<IDCompositionEffectGroup> badge_effect_;
  ComPtr<IDCompositionVisual> badge_art_;
  ComPtr<IDCompositionVisual> badge_line_;
  ComPtr<IDCompositionVisual> badge_veil_;
  ComPtr<IDCompositionEffectGroup> badge_veil_effect_;
  AnimFloat alpha_, slide_, fold_hover_, badge_hover_;
  AnimFloat shape_x_, shape_y_, shape_w_, shape_h_, shape_r_;
  AnimFloat contents_alpha_, badge_alpha_, wide_shadow_alpha_, round_shadow_alpha_;
  AnimFloat lift_scale_, grip_left_, grip_top_, grip_right_, grip_bottom_, grip_round_, grip_alpha_;
  uint32_t badge_state_ = 0xFFFFFFFFu;

  ComPtr<IDCompositionVisual> popover_root_;
  ComPtr<IDCompositionEffectGroup> popover_effect_;
  ComPtr<IDCompositionScaleTransform> popover_scale_;
  ComPtr<IDCompositionVisual> popover_body_;
  ComPtr<IDCompositionVisual> knob_;
  AnimFloat popover_alpha_, popover_pop_;

  std::vector<Slot> slots_;  // The tools this program has, in order.
  std::vector<Swatch> swatches_;

  // The AI erase button: a rim of the AI eraser's hue turning under a face like the toolbar's, a sparkle and a label on it, and
  // a glow of the same hue beneath.
  ComPtr<IDCompositionVisual> erase_root_;
  ComPtr<IDCompositionEffectGroup> erase_effect_;
  ComPtr<IDCompositionScaleTransform> erase_scale_;
  ComPtr<IDCompositionVisual> erase_shadow_;
  ComPtr<IDCompositionVisual> erase_glow_;
  ComPtr<IDCompositionVisual> erase_rim_;
  ComPtr<IDCompositionRectangleClip> erase_clip_;
  ComPtr<IDCompositionVisual> erase_sweep_;
  ComPtr<IDCompositionRotateTransform> erase_turn_;
  ComPtr<IDCompositionVisual> erase_face_;
  ComPtr<IDCompositionVisual> erase_veil_;
  ComPtr<IDCompositionEffectGroup> erase_veil_effect_;
  ComPtr<IDCompositionVisual> erase_icon_;
  ComPtr<IDCompositionVisual> erase_label_;
  AnimFloat erase_alpha_, erase_pop_, erase_hover_;
  EraseButton erase_state_ = EraseButton::kHidden;
  EraseButton erase_drawn_ = EraseButton::kHidden;  // The state its images were made for.
  RECT erase_rect_{};
  SIZE erase_size_{};
  bool erase_shown_ = false;
  float erase_angle_ = 0.0f;  // Where its rim was when it last started turning,
  double erase_spun_at_ = 0.0;
  float erase_period_ = 0.0f;  // and how fast, 0 when still.
  RECT panel_{};
  RECT fold_{};
  RECT button_rect_{};
  RECT grip_rect_{};  // Where a press takes hold of the grip.
  float grip_x_ = 0.0f;  // The grip's middle, inside the toolbar.
  float grip_y_ = 0.0f;
  float width_ = 0.0f;   // Lying across the screen.
  float height_ = 0.0f;
  bool upright_ = false;
  int turns_ = 0;
  int laid_turns_ = -1;
  int laid_upright_ = -1;

  // A press on the grip, which carries the toolbar, or on the folded button, which unfolds it when let go over it.
  POINT grab_{};  // From the shape's corner to the press.
  POINT last_point_{};
  bool pressing_ = false;
  bool gripping_ = false;
  bool carrying_ = false;
  bool over_grip_ = false;

  Popover popover_ = Popover::kNone;
  RECT popover_rect_{};
  std::array<RECT, 5> width_cells_{};
  RECT track_{};
  std::array<RECT, 2> modes_{};
  RECT grid_{};
  RECT extension_button_{};
  bool dragging_opacity_ = false;
  int hover_slot_ = -1;
  bool shown_ = false;
  bool folded_ = false;
  bool ruler_ = false;
};

}  // namespace sstk
