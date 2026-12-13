#include "sstk/editor/chrome.h"

#include "sstk/config/animation.h"
#include "sstk/config/layout.h"
#include "sstk/editor/art.h"

#include <algorithm>
#include <cmath>

namespace sstk {

namespace {

constexpr size_t kTurnGroup = 2;
constexpr size_t kDoneGroup = 3;

}  // namespace

EditorChrome::EditorChrome(Compositor& compositor, IDCompositionVisual* parent, float scale, SIZE monitor, const config::EditorPalette& palette)
    : compositor_(compositor), scale_(scale), palette_(palette) {
  layer_ = compositor_.CreateVisual();
  layer_->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
  parent->AddVisual(layer_.Get(), FALSE, nullptr);

  const LONG margin = std::lround(config::kEditorMargin * scale);
  const LONG button = std::lround(config::kEditorButton * scale);
  const LONG gap = std::lround(config::kEditorControlGap * scale);
  bottom_ = static_cast<float>(margin + button);
  middle_ = static_cast<float>(margin) + static_cast<float>(button) * 0.5f;

  const auto cell = [&](LONG left) { return RECT{left, margin, left + button, margin + button}; };
  const uint32_t ink = palette.control_ink;
  const uint32_t veil = palette.hover;

  AddGroup(cell(margin), palette.control);
  AddCell(0, ChromeAction::kClose, cell(margin), static_cast<int>(EditorIcon::kClose), ink, veil);

  const LONG history = margin + button + gap;
  AddGroup(RECT{history, margin, history + button * 3, margin + button}, palette.control);
  AddCell(1, ChromeAction::kReset, cell(history), static_cast<int>(EditorIcon::kReset), ink, veil);
  AddCell(1, ChromeAction::kUndo, cell(history + button), static_cast<int>(EditorIcon::kUndo), ink, veil);
  AddCell(1, ChromeAction::kRedo, cell(history + button * 2), static_cast<int>(EditorIcon::kRedo), ink, veil);

  const LONG done = monitor.cx - margin - button;
  const LONG turns = done - gap - button * 2;
  AddGroup(RECT{turns, margin, turns + button * 2, margin + button}, palette.control);
  AddCell(2, ChromeAction::kRotateRight, cell(turns), static_cast<int>(EditorIcon::kRotateRight), ink, veil);
  AddCell(2, ChromeAction::kRotateLeft, cell(turns + button), static_cast<int>(EditorIcon::kRotateLeft), ink, veil);

  AddDone(cell(done));
  AddCell(3, ChromeAction::kDone, cell(done), static_cast<int>(EditorIcon::kDone), palette.done_ink, palette.done_ink);
}

void EditorChrome::AddDone(const RECT& rect) {
  const int height = rect.bottom - rect.top;
  const int middle = height / 2;
  Group group;
  group.rect = rect;
  group.root = compositor_.CreateVisual();
  group.effect = compositor_.CreateEffectGroup();
  group.root->SetEffect(group.effect.Get());

  const config::ShadowSpec& cast = config::kCapsuleShadow;
  const ShadowLayer layers[] = {{cast.sigma * scale_, cast.alpha, cast.offset * scale_}};
  const float shadow_pad = std::ceil(cast.sigma * 3.0f * scale_ + cast.offset * scale_);
  const int pad = static_cast<int>(shadow_pad);
  const Image shadow = RenderShadow(height, height, static_cast<float>(height) * 0.5f, shadow_pad, layers, 1);
  const Image face = RenderPanel(height, height, static_cast<float>(height) * 0.5f, palette_.done, palette_.hairline, palette_.hairline_alpha);
  const auto slice = [&](const Image& image, int x, int width, float at, float top) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
    visual->SetContent(compositor_.CreateSurface(CopyRect(image, x, 0, width, image.height()), false).Get());
    visual->SetBorderMode(DCOMPOSITION_BORDER_MODE_HARD);
    visual->SetOffsetX(at);
    visual->SetOffsetY(top);
    group.root->AddVisual(visual.Get(), FALSE, nullptr);
    return visual;
  };
  const float split = static_cast<float>(middle);
  slice(shadow, 0, pad + middle, -shadow_pad, -shadow_pad);
  ComPtr<IDCompositionVisual> shadow_middle = slice(shadow, pad + middle, 1, split, -shadow_pad);
  done_.shadow_right = slice(shadow, pad + middle, shadow.width() - pad - middle, split, -shadow_pad);
  slice(face, 0, middle, 0.0f, 0.0f);
  ComPtr<IDCompositionVisual> face_middle = slice(face, middle, 1, split, 0.0f);
  done_.face_right = slice(face, middle, height - middle, split, 0.0f);
  done_.shadow_stretch = compositor_.CreateScale();
  shadow_middle->SetTransform(done_.shadow_stretch.Get());
  done_.face_stretch = compositor_.CreateScale();
  face_middle->SetTransform(done_.face_stretch.Get());

  // The start button's label beside the tick, and its veil.
  const TextLine label = RenderText(config::kEditorStartLabel, static_cast<int>(std::lround(config::kCapsuleFontSize * scale_)), palette_.done_ink);
  const float icon_size = std::round(config::kEditorIcon * scale_);
  const float icon_at = std::round((static_cast<float>(height) - icon_size) * 0.5f);
  const float label_x = icon_at + icon_size + std::round(config::kEditorStartGap * scale_);
  done_.wide = label_x + static_cast<float>(label.image.width()) + std::round(config::kEditorStartPad * scale_);
  const int veil_inset = static_cast<int>(std::lround(3.0f * scale_));
  const int veil_height = height - veil_inset * 2;
  ComPtr<IDCompositionVisual> veil = compositor_.CreateVisual();
  veil->SetContent(compositor_.CreateSurface(RenderBox(static_cast<int>(done_.wide) - veil_inset * 2, veil_height, static_cast<float>(veil_height) * 0.5f, palette_.done_ink, 1.0f), false).Get());
  veil->SetOffsetX(static_cast<float>(veil_inset));
  veil->SetOffsetY(static_cast<float>(veil_inset));
  done_.veil_effect = compositor_.CreateEffectGroup();
  veil->SetEffect(done_.veil_effect.Get());
  group.root->AddVisual(veil.Get(), FALSE, nullptr);
  done_.label = compositor_.CreateVisual();
  done_.label->SetContent(compositor_.CreateSurface(label.image, false).Get());
  done_.label->SetOffsetX(label_x);
  done_.label->SetOffsetY(std::round(static_cast<float>(height) * 0.5f - (label.baseline - label.cap_height * 0.5f)));
  done_.label_effect = compositor_.CreateEffectGroup();
  done_.label->SetEffect(done_.label_effect.Get());
  // Cut at the button's end while it narrows, so that the label never shows past it.
  done_.label_clip = compositor_.CreateClip();
  done_.label_clip->SetLeft(0.0f);
  done_.label_clip->SetTop(0.0f);
  done_.label_clip->SetBottom(static_cast<float>(label.image.height()));
  done_.label->SetClip(done_.label_clip.Get());
  group.root->AddVisual(done_.label.Get(), FALSE, nullptr);

  layer_->AddVisual(group.root.Get(), FALSE, nullptr);
  groups_.push_back(std::move(group));
  Group& added = groups_.back();
  added.alpha.Bind(added.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  added.rise.Bind(added.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), static_cast<float>(rect.top));
  added.alpha.Snap(0.0f);
  added.rise.Snap(0.0f);
  const float h = static_cast<float>(height);
  done_.right = static_cast<float>(rect.right);
  done_.left.Bind(added.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX));
  done_.width.Bind(done_.shadow_stretch.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX), -h);
  done_.width.Bind(done_.face_stretch.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX), -h);
  done_.width.Bind(done_.shadow_right.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), split - h);
  done_.width.Bind(done_.face_right.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), split - h);
  done_.width.Bind(done_.label_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight), -label_x - std::round(config::kEditorStartPad * scale_ * 0.5f));
  done_.label_alpha.Bind(done_.label_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  done_.veil.Bind(done_.veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  done_.left.Snap(static_cast<float>(rect.left));
  done_.width.Snap(h);
  done_.label_alpha.Snap(0.0f);
  done_.veil.Snap(0.0f);
}

void EditorChrome::ShowStart(bool start, const TimeBase& now) {
  if (done_.start == start) return;
  done_.start = start;
  IDCompositionDevice* dc = compositor_.device();
  Group& done = groups_[kDoneGroup];
  const float width = start ? done_.wide : static_cast<float>(done.rect.bottom - done.rect.top);
  done_.width.To(dc, now, width, config::kEditorDoneMorph);
  done_.left.To(dc, now, done_.right - width, config::kEditorDoneMorph);
  done_.label_alpha.To(dc, now, start ? 1.0f : 0.0f, config::kEditorFade, start ? 0.08 : 0.0);
  done.rect.left = std::lround(done_.right - width);
  for (Cell& cell : cells_) {
    if (cell.action == ChromeAction::kDone) cell.rect.left = done.rect.left;
  }
  Group& turns = groups_[kTurnGroup];
  if (start) {
    turns.shown = false;
    turns.alpha.To(dc, now, 0.0f, config::kEditorFade);
  } else if (done.shown) {
    ShowGroup(turns, now, 0.0);
  }
  const ChromeAction hovered = hover_;
  hover_ = ChromeAction::kNone;
  Hover(hovered, now);
}

void EditorChrome::RetireHint(Hint& hint, const TimeBase& now) {
  hint.alpha.To(compositor_.device(), now, 0.0f, config::kEditorFade);
  hint.gone_at = std::max(hint.alpha.end_time(), now.seconds + 0.001);
}

void EditorChrome::ShowHint(const wchar_t* text, float center_x, float top, const TimeBase& now) {
  hints_.erase(std::remove_if(hints_.begin(), hints_.end(),
                              [&](const std::unique_ptr<Hint>& hint) {
                                if (hint->gone_at == 0.0 || now.seconds < hint->gone_at) return false;
                                layer_->RemoveVisual(hint->root.Get());
                                return true;
                              }),
               hints_.end());
  const bool replacing = !hints_.empty();
  if (!hints_.empty() && hints_.back()->gone_at == 0.0) {
    if (hints_.back()->text == text) return;
    RetireHint(*hints_.back(), now);
  }
  auto hint = std::make_unique<Hint>();
  hint->text = text;
  const TextLine line = RenderText(text, static_cast<int>(std::lround(config::kCapsuleFontSize * scale_)), palette_.text);
  const int height = static_cast<int>(std::lround(config::kEditorHintHeight * scale_));
  const int pad = static_cast<int>(std::lround(config::kEditorHintPad * scale_));
  const int width = line.image.width() + pad * 2;
  const float radius = static_cast<float>(height) * 0.5f;
  hint->root = compositor_.CreateVisual();
  hint->effect = compositor_.CreateEffectGroup();
  hint->root->SetEffect(hint->effect.Get());
  hint->root->SetOffsetX(std::round(center_x - static_cast<float>(width) * 0.5f));

  const config::ShadowSpec& cast = config::kCapsuleShadow;
  const ShadowLayer layers[] = {{cast.sigma * scale_, cast.alpha, cast.offset * scale_}};
  const float shadow_pad = std::ceil(cast.sigma * 3.0f * scale_ + cast.offset * scale_);
  ComPtr<IDCompositionVisual> shadow = compositor_.CreateVisual();
  shadow->SetContent(compositor_.CreateSurface(RenderShadow(width, height, radius, shadow_pad, layers, 1), false).Get());
  shadow->SetOffsetX(-shadow_pad);
  shadow->SetOffsetY(-shadow_pad);
  hint->root->AddVisual(shadow.Get(), FALSE, nullptr);
  ComPtr<IDCompositionVisual> face = compositor_.CreateVisual();
  face->SetContent(compositor_.CreateSurface(RenderPanel(width, height, radius, palette_.panel, palette_.hairline, palette_.hairline_alpha), false).Get());
  hint->root->AddVisual(face.Get(), FALSE, nullptr);
  ComPtr<IDCompositionVisual> label = compositor_.CreateVisual();
  label->SetContent(compositor_.CreateSurface(line.image, false).Get());
  label->SetOffsetX(static_cast<float>(pad));
  label->SetOffsetY(std::round(radius - (line.baseline - line.cap_height * 0.5f)));
  hint->root->AddVisual(label.Get(), FALSE, nullptr);
  layer_->AddVisual(hint->root.Get(), FALSE, nullptr);

  IDCompositionDevice* dc = compositor_.device();
  const double delay = replacing ? 0.06 : 0.0;
  hint->alpha.Bind(hint->effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  hint->rise.Bind(hint->root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), top);
  hint->alpha.Snap(0.0f);
  hint->alpha.To(dc, now, 1.0f, config::kEditorFade, delay);
  hint->rise.Snap(-config::kEditorChromeRise * scale_);
  hint->rise.To(dc, now, 0.0f, config::kEditorToolbar, delay);
  hints_.push_back(std::move(hint));
}

void EditorChrome::HideHint(const TimeBase& now) {
  for (auto& hint : hints_) {
    if (hint->gone_at == 0.0) RetireHint(*hint, now);
  }
}

void EditorChrome::AddGroup(const RECT& rect, uint32_t face) {
  Group group;
  group.rect = rect;
  group.root = compositor_.CreateVisual();
  group.effect = compositor_.CreateEffectGroup();
  group.root->SetEffect(group.effect.Get());
  group.root->SetOffsetX(static_cast<float>(rect.left));
  const int width = rect.right - rect.left;
  const int height = rect.bottom - rect.top;
  const float radius = static_cast<float>(height) * 0.5f;

  // The selector's shadow and hairline.
  const config::ShadowSpec& cast = config::kCapsuleShadow;
  const ShadowLayer layers[] = {{cast.sigma * scale_, cast.alpha, cast.offset * scale_}};
  const float shadow_pad = std::ceil(cast.sigma * 3.0f * scale_ + cast.offset * scale_);
  ComPtr<IDCompositionVisual> shadow_visual = compositor_.CreateVisual();
  shadow_visual->SetContent(compositor_.CreateSurface(RenderShadow(width, height, radius, shadow_pad, layers, 1), false).Get());
  shadow_visual->SetOffsetX(-shadow_pad);
  shadow_visual->SetOffsetY(-shadow_pad);
  group.root->AddVisual(shadow_visual.Get(), FALSE, nullptr);

  ComPtr<IDCompositionVisual> face_visual = compositor_.CreateVisual();
  face_visual->SetContent(compositor_.CreateSurface(RenderPanel(width, height, radius, face, palette_.hairline, palette_.hairline_alpha), false).Get());
  group.root->AddVisual(face_visual.Get(), FALSE, nullptr);
  layer_->AddVisual(group.root.Get(), FALSE, nullptr);
  groups_.push_back(std::move(group));
  Group& added = groups_.back();
  added.alpha.Bind(added.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  added.rise.Bind(added.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), static_cast<float>(rect.top));
  added.alpha.Snap(0.0f);
  added.rise.Snap(0.0f);
}

void EditorChrome::AddCell(int group, ChromeAction action, const RECT& rect, int icon, uint32_t ink, uint32_t veil) {
  Group& owner = groups_[static_cast<size_t>(group)];
  Cell cell;
  cell.action = action;
  cell.group = group;
  cell.rect = rect;
  const float size = static_cast<float>(rect.right - rect.left);
  cell.holder = compositor_.CreateVisual();
  cell.holder->SetOffsetX(static_cast<float>(rect.left - owner.rect.left));
  cell.press = compositor_.CreateScale();
  cell.press->SetCenterX(size * 0.5f);
  cell.press->SetCenterY(size * 0.5f);
  cell.holder->SetTransform(cell.press.Get());

  const int veil_size = static_cast<int>(std::lround(size - 6.0f * scale_));
  ComPtr<IDCompositionVisual> veil_visual = compositor_.CreateVisual();
  veil_visual->SetContent(compositor_.CreateSurface(RenderBox(veil_size, veil_size, veil_size * 0.5f, veil, 1.0f), false).Get());
  const float veil_at = std::round((size - static_cast<float>(veil_size)) * 0.5f);
  veil_visual->SetOffsetX(veil_at);
  veil_visual->SetOffsetY(veil_at);
  cell.veil_effect = compositor_.CreateEffectGroup();
  veil_visual->SetEffect(cell.veil_effect.Get());
  cell.holder->AddVisual(veil_visual.Get(), FALSE, nullptr);

  const int icon_size = static_cast<int>(std::lround(config::kEditorIcon * scale_));
  ComPtr<IDCompositionVisual> icon_visual = compositor_.CreateVisual();
  icon_visual->SetContent(compositor_.CreateSurface(RenderEditorIcon(static_cast<EditorIcon>(icon), icon_size, scale_, ink), false).Get());
  const float icon_at = std::round((size - static_cast<float>(icon_size)) * 0.5f);
  icon_visual->SetOffsetX(icon_at);
  icon_visual->SetOffsetY(icon_at);
  cell.icon_effect = compositor_.CreateEffectGroup();
  icon_visual->SetEffect(cell.icon_effect.Get());
  cell.holder->AddVisual(icon_visual.Get(), FALSE, nullptr);
  owner.root->AddVisual(cell.holder.Get(), FALSE, nullptr);

  cells_.push_back(std::move(cell));
  Cell& added = cells_.back();
  added.veil.Bind(added.veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  added.icon.Bind(added.icon_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  added.scale.Bind(added.press.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  added.scale.Bind(added.press.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));
  added.veil.Snap(0.0f);
  added.icon.Snap(1.0f);
  added.scale.Snap(1.0f);
}

void EditorChrome::ShowGroup(Group& group, const TimeBase& now, double delay) {
  if (group.shown) return;
  group.shown = true;
  IDCompositionDevice* dc = compositor_.device();
  if (group.alpha.ValueAt(now.seconds) < 0.02f) group.rise.Snap(-config::kEditorChromeRise * scale_);
  group.alpha.To(dc, now, 1.0f, config::kEditorFade, delay);
  group.rise.To(dc, now, 0.0f, config::kEditorToolbar, delay);
}

void EditorChrome::Show(bool everything, const TimeBase& now, double delay) {
  ShowGroup(groups_[0], now, delay);
  if (!everything) return;
  for (size_t i = 1; i < groups_.size(); ++i) {
    if (i == kTurnGroup && done_.start) continue;
    ShowGroup(groups_[i], now, delay + 0.03 * static_cast<double>(i));
  }
}

void EditorChrome::Hide(const TimeBase& now) {
  IDCompositionDevice* dc = compositor_.device();
  for (Group& group : groups_) {
    group.shown = false;
    group.alpha.To(dc, now, 0.0f, config::kEditorFade);
  }
  HideHint(now);
  Hover(ChromeAction::kNone, now);
  Press(ChromeAction::kNone, now);
}

void EditorChrome::Enable(ChromeAction action, bool enabled, const TimeBase& now) {
  for (Cell& cell : cells_) {
    if (cell.action != action || cell.enabled == enabled) continue;
    cell.enabled = enabled;
    cell.icon.To(compositor_.device(), now, enabled ? 1.0f : palette_.disabled_alpha, config::kEditorFade);
    if (!enabled && hover_ == action) Hover(ChromeAction::kNone, now);
  }
}

ChromeAction EditorChrome::HitTest(POINT point) const {
  for (const Cell& cell : cells_) {
    if (cell.enabled && groups_[static_cast<size_t>(cell.group)].shown && PtInRect(&cell.rect, point)) return cell.action;
  }
  return ChromeAction::kNone;
}

bool EditorChrome::Contains(POINT point) const {
  return std::any_of(groups_.begin(), groups_.end(), [&](const Group& group) { return group.shown && PtInRect(&group.rect, point); });
}

void EditorChrome::Hover(ChromeAction action, const TimeBase& now) {
  if (action == hover_) return;
  hover_ = action;
  IDCompositionDevice* dc = compositor_.device();
  for (Cell& cell : cells_) {
    const bool done = cell.action == ChromeAction::kDone;
    const bool lit = cell.action == action && cell.enabled;
    cell.veil.To(dc, now, lit && !(done && done_.start) ? (done ? 0.10f : palette_.hover_alpha) : 0.0f, config::kQuickFade);
    if (done) done_.veil.To(dc, now, lit && done_.start ? 0.10f : 0.0f, config::kQuickFade);
  }
}

void EditorChrome::Press(ChromeAction action, const TimeBase& now) {
  for (Cell& cell : cells_) cell.scale.To(compositor_.device(), now, cell.action == action ? config::kEditorPressScale : 1.0f, config::kEditorPress);
}

}  // namespace sstk
