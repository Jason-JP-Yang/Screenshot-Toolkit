// The editing panel's controls along the top: closing at the left with the history beside it, and turning and
// finishing at the right. The selector between them is a Capsule of its own.
#pragma once

#include "sstk/config/colors.h"
#include "sstk/graphics/compositor.h"
#include "sstk/graphics/motion.h"

#include <memory>
#include <vector>

namespace sstk {

enum class ChromeAction { kNone, kClose, kReset, kUndo, kRedo, kRotateRight, kRotateLeft, kDone };

class EditorChrome {
 public:
  EditorChrome(Compositor& compositor, IDCompositionVisual* parent, float scale, SIZE monitor, const config::EditorPalette& palette);
  EditorChrome(const EditorChrome&) = delete;
  EditorChrome& operator=(const EditorChrome&) = delete;

  // The close button always, and the rest once there is a picture to work on.
  void Show(bool everything, const TimeBase& now, double delay);
  void Hide(const TimeBase& now);
  void Enable(ChromeAction action, bool enabled, const TimeBase& now);

  ChromeAction HitTest(POINT point) const;  // The enabled control under the point.
  bool Contains(POINT point) const;
  void Hover(ChromeAction action, const TimeBase& now);
  void Press(ChromeAction action, const TimeBase& now);

  // Done widens to the left into a button that names what it starts, its tick at its left end, and the turns give it
  // their place. Narrowed, it is Done again.
  void ShowStart(bool start, const TimeBase& now);

  // A bubble with a line of guidance, centered on `center_x` with its top at `top`. A new line takes the old one's place.
  // Hiding the controls hides it too.
  void ShowHint(const wchar_t* text, float center_x, float top, const TimeBase& now);
  void HideHint(const TimeBase& now);

  float bottom() const { return bottom_; }
  float middle() const { return middle_; }

 private:
  struct Group {
    RECT rect{};
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha, rise;
    bool shown = false;
  };

  struct Cell {
    ChromeAction action = ChromeAction::kNone;
    int group = 0;
    RECT rect{};
    ComPtr<IDCompositionVisual> holder;
    ComPtr<IDCompositionScaleTransform> press;
    ComPtr<IDCompositionEffectGroup> veil_effect;
    ComPtr<IDCompositionEffectGroup> icon_effect;
    AnimFloat veil, icon, scale;
    bool enabled = true;
  };

  // Done, drawn in slices about its middle column so that it can stretch: its width and its left edge on screen move
  // on the same spring, so that its right edge stays where it is.
  struct Done {
    float right = 0.0f;
    float wide = 0.0f;  // Its width as the start button.
    ComPtr<IDCompositionScaleTransform> face_stretch;
    ComPtr<IDCompositionScaleTransform> shadow_stretch;
    ComPtr<IDCompositionVisual> face_right;
    ComPtr<IDCompositionVisual> shadow_right;
    ComPtr<IDCompositionVisual> label;
    ComPtr<IDCompositionRectangleClip> label_clip;
    ComPtr<IDCompositionEffectGroup> label_effect;
    ComPtr<IDCompositionEffectGroup> veil_effect;  // Over the whole start button, under the pointer.
    AnimFloat width, left, label_alpha, veil;
    bool start = false;
  };

  struct Hint {
    const wchar_t* text = nullptr;
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha, rise;
    double gone_at = 0.0;  // Once faded out, it is taken away.
  };

  void AddGroup(const RECT& rect, uint32_t face);
  void AddDone(const RECT& rect);
  void AddCell(int group, ChromeAction action, const RECT& rect, int icon, uint32_t ink, uint32_t veil);
  void ShowGroup(Group& group, const TimeBase& now, double delay);
  void RetireHint(Hint& hint, const TimeBase& now);

  Compositor& compositor_;
  ComPtr<IDCompositionVisual> layer_;
  float scale_;
  const config::EditorPalette& palette_;
  std::vector<Group> groups_;
  std::vector<Cell> cells_;
  Done done_;
  std::vector<std::unique_ptr<Hint>> hints_;  // The newest last.
  ChromeAction hover_ = ChromeAction::kNone;
  float bottom_ = 0.0f;
  float middle_ = 0.0f;
};

}  // namespace sstk
