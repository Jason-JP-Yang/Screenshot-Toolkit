#include "sstk/editor/editor.h"

#include "sstk/base/settings.h"
#include "sstk/capture/hook.h"
#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/core.h"
#include "sstk/config/erase.h"
#include "sstk/config/layout.h"
#include "sstk/editor/art.h"
#include "sstk/editor/brush.h"
#include "sstk/overlay/bin.h"
#include "sstk/overlay/capsule.h"
#include "sstk/overlay/sprite.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <random>
#include <unordered_set>

namespace sstk {

namespace {

constexpr wchar_t kEditorClass[] = L"ScreenshotToolkit.Editor";
constexpr wchar_t kShieldClass[] = L"ScreenshotToolkit.Shield";
constexpr UINT_PTR kBeatTimer = 1;
constexpr float kDegrees = 3.14159265f / 180.0f;
constexpr int kUploadRows = 512;
constexpr int kInkMargin = 2;  // Pixels of its neighbors around a tile of markup, enough to show one past its edges.

LRESULT CALLBACK EditorProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (editor != nullptr) return editor->Handle(message, wparam, lparam);
  return DefWindowProcW(window, message, wparam, lparam);
}

LRESULT CALLBACK ShieldProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_POINTERACTIVATE:
      return PA_NOACTIVATE;
    case WM_SETCURSOR:
      SetCursor(LoadCursorW(nullptr, IDC_ARROW));
      return TRUE;
    default:
      return DefWindowProcW(window, message, wparam, lparam);
  }
}

void RegisterClasses() {
  static bool registered = false;
  if (registered) return;
  registered = true;
  WNDCLASSW editor{};
  editor.lpfnWndProc = EditorProc;
  editor.hInstance = GetModuleHandleW(nullptr);
  editor.lpszClassName = kEditorClass;
  RegisterClassW(&editor);
  WNDCLASSW shield{};
  shield.lpfnWndProc = ShieldProc;
  shield.hInstance = GetModuleHandleW(nullptr);
  shield.lpszClassName = kShieldClass;
  RegisterClassW(&shield);
}

void ExcludeFromCapture(HWND window) {
  if (!OverlayVisibleToCapture()) SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE);
}

RectF ToRectF(const RECT& rect) {
  return RectF{static_cast<float>(rect.left), static_cast<float>(rect.top), static_cast<float>(rect.right), static_cast<float>(rect.bottom)};
}

RECT Outward(const RectF& rect) {
  return RECT{static_cast<LONG>(std::floor(rect.left)), static_cast<LONG>(std::floor(rect.top)), static_cast<LONG>(std::ceil(rect.right)),
              static_cast<LONG>(std::ceil(rect.bottom))};
}

RECT Intersect(const RECT& a, const RECT& b) {
  RECT out{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
  if (out.right < out.left) out.right = out.left;
  if (out.bottom < out.top) out.bottom = out.top;
  return out;
}

bool Empty(const RECT& rect) { return rect.right <= rect.left || rect.bottom <= rect.top; }

bool Contains(const RECT& outer, const RECT& inner) {
  return Empty(inner) || (inner.left >= outer.left && inner.top >= outer.top && inner.right <= outer.right && inner.bottom <= outer.bottom);
}

RECT Inflate(const RECT& rect, LONG by) {
  if (Empty(rect)) return RECT{};
  return RECT{rect.left - by, rect.top - by, rect.right + by, rect.bottom + by};
}

LONG Longer(const RECT& rect) { return std::max(rect.right - rect.left, rect.bottom - rect.top); }

RectF Inset(const RectF& rect, float by) { return RectF{rect.left + by, rect.top + by, rect.right - by, rect.bottom - by}; }

uint32_t Random() {
  static std::mt19937 engine{static_cast<unsigned>(GetTickCount64())};
  return engine();
}

bool PointInPolygon(const std::vector<PointF>& polygon, PointF point) {
  bool inside = false;
  for (size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
    const PointF& a = polygon[i];
    const PointF& b = polygon[j];
    if ((a.y > point.y) != (b.y > point.y) && point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x) inside = !inside;
  }
  return inside;
}

float SegmentDistance(float px, float py, float ax, float ay, float bx, float by, float* along) {
  const float abx = bx - ax;
  const float aby = by - ay;
  const float t = std::clamp(((px - ax) * abx + (py - ay) * aby) / std::max(abx * abx + aby * aby, 1e-6f), 0.0f, 1.0f);
  *along = t;
  return std::hypot(px - (ax + abx * t), py - (ay + aby * t));
}

uint8_t ToByte(float value) { return static_cast<uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f)); }

// A picture with the AI erase's patches laid in over `dirty`, plane pixels, and elsewhere as `current` has it.
std::shared_ptr<const Image> ComposePatches(const Image& original, const Image& current, const PatchList& patches, POINT origin, const RECT& dirty) {
  auto out = std::make_shared<Image>(Image::Allocate(current.width(), current.height()));
  if (!*out) return nullptr;
  std::memcpy(out->data(), current.data(), static_cast<size_t>(current.stride()) * current.height());
  const RECT local = Intersect(RECT{dirty.left - origin.x, dirty.top - origin.y, dirty.right - origin.x, dirty.bottom - origin.y},
                               RECT{0, 0, current.width(), current.height()});
  if (Empty(local)) return out;
  for (LONG y = local.top; y < local.bottom; ++y) {
    std::memcpy(out->data() + static_cast<ptrdiff_t>(y) * out->stride() + static_cast<ptrdiff_t>(local.left) * 4,
                original.data() + static_cast<ptrdiff_t>(y) * original.stride() + static_cast<ptrdiff_t>(local.left) * 4, static_cast<size_t>(local.right - local.left) * 4);
  }
  for (const auto& patch : patches) {
    if (!patch->pixels) continue;
    const Image& pixels = *patch->pixels;
    const RECT part = Intersect(Intersect(patch->rect, dirty), RECT{origin.x, origin.y, origin.x + current.width(), origin.y + current.height()});
    for (LONG y = part.top; y < part.bottom; ++y) {
      const uint8_t* from = pixels.data() + static_cast<ptrdiff_t>(y - patch->rect.top) * pixels.stride();
      uint8_t* to = out->data() + static_cast<ptrdiff_t>(y - origin.y) * out->stride();
      for (LONG x = part.left; x < part.right; ++x) {
        const uint8_t* p = from + static_cast<ptrdiff_t>(x - patch->rect.left) * 4;
        const int a = p[3];
        if (a == 0) continue;
        uint8_t* q = to + static_cast<ptrdiff_t>(x - origin.x) * 4;
        for (int c = 0; c < 3; ++c) q[c] = static_cast<uint8_t>((q[c] * (255 - a) + p[c] * a + 127) / 255);
      }
    }
  }
  return out;
}

}  // namespace

Editor::Editor(EditorHost& host, Compositor& compositor, Store& store, EditorJobs& jobs, HMONITOR monitor, const RECT& bounds, float scale)
    : host_(host), compositor_(compositor), store_(store), jobs_(jobs), monitor_(monitor), bounds_(bounds),
      size_{bounds.right - bounds.left, bounds.bottom - bounds.top}, scale_(scale) {
  RegisterClasses();
  light_ = UseLightTheme(CurrentSettings().theme);
  palette_ = light_ ? &config::kEditorLight : &config::kEditorDark;
  window_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kEditorClass, L"", WS_POPUP, bounds.left,
                            bounds.top, size_.cx, size_.cy, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (window_ == nullptr) return;
  SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  ExcludeFromCapture(window_);
  if (FAILED(compositor_.device()->CreateTargetForHwnd(window_, TRUE, &target_))) {
    DestroyWindow(window_);
    window_ = nullptr;
    return;
  }
  cursor_ = LoadCursorW(nullptr, IDC_ARROW);
  // The panel opens with the tools as last left, but on the pen rather than the AI eraser.
  ToolBox& tools = Tools();
  if (tools.tool == Tool::kAiEraser) tools.tool = tools.last_ink = Tool::kPen;
  BuildVisuals();
}

Editor::~Editor() {
  if (erasing_) jobs_.CancelErase();
  jobs_.ReleaseErase(0.0);
  pacer_.Stop();
  if (window_ != nullptr) {
    KillTimer(window_, kBeatTimer);
    SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
  }
  sprite_.reset();
  bin_.reset();
  capsule_.reset();
  toolbar_.reset();
  chrome_.reset();
  if (target_) target_->SetRoot(nullptr);
  target_.Reset();
  for (Shield& shield : shields_) {
    if (shield.target) shield.target->SetRoot(nullptr);
    shield.target.Reset();
    if (shield.window != nullptr) DestroyWindow(shield.window);
  }
  if (window_ != nullptr) DestroyWindow(window_);
  if (brush_cursor_ != nullptr) DestroyCursor(brush_cursor_);
  if (dot_cursor_ != nullptr) DestroyCursor(dot_cursor_);
  if (stale_cursor_ != nullptr) DestroyCursor(stale_cursor_);
  compositor_.Commit();
}

void Editor::BuildVisuals() {
  IDCompositionDevice* dc = compositor_.device();
  const config::EditorPalette& palette = *palette_;
  const float w = static_cast<float>(size_.cx);
  const float h = static_cast<float>(size_.cy);
  const auto effect_of = [&](IDCompositionVisual* visual) {
    ComPtr<IDCompositionEffectGroup> effect = compositor_.CreateEffectGroup();
    visual->SetEffect(effect.Get());
    return effect;
  };

  root_ = compositor_.CreateVisual();
  root_effect_ = effect_of(root_.Get());
  root_->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
  target_->SetRoot(root_.Get());

  body_ = compositor_.CreateSolidVisual(0xFF000000u | palette.body, w, h);
  body_effect_ = effect_of(body_.Get());
  root_->AddVisual(body_.Get(), FALSE, nullptr);

  rotor_ = compositor_.CreateVisual();
  rotor_effect_ = effect_of(rotor_.Get());
  dc->CreateRotateTransform(&rotate_);
  rotor_->SetTransform(rotate_.Get());
  root_->AddVisual(rotor_.Get(), FALSE, nullptr);

  dc->CreateScaleTransform(&view_scale_);
  dc->CreateTranslateTransform(&view_shift_);
  IDCompositionTransform* parts[] = {view_scale_.Get(), view_shift_.Get()};
  dc->CreateTransformGroup(parts, 2, &view_transform_);

  outside_holder_ = compositor_.CreateVisual();
  outside_effect_ = effect_of(outside_holder_.Get());
  rotor_->AddVisual(outside_holder_.Get(), FALSE, nullptr);
  outside_view_ = compositor_.CreateVisual();
  outside_view_->SetTransform(view_transform_.Get());
  outside_holder_->AddVisual(outside_view_.Get(), FALSE, nullptr);
  outside_plane_ = compositor_.CreateVisual();
  outside_view_->AddVisual(outside_plane_.Get(), FALSE, nullptr);

  const auto big_solid = [&](uint32_t argb) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateSolidVisual(argb, w * 3.0f, h * 3.0f);
    visual->SetOffsetX(-w);
    visual->SetOffsetY(-h);
    return visual;
  };

  frame_holder_ = compositor_.CreateVisual();
  frame_clip_ = compositor_.CreateClip();
  frame_holder_->SetClip(frame_clip_.Get());
  frame_holder_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  ComPtr<IDCompositionVisual> line = big_solid(0xFF000000u | palette.frame);
  line_effect_ = effect_of(line.Get());
  frame_holder_->AddVisual(line.Get(), FALSE, nullptr);
  rotor_->AddVisual(frame_holder_.Get(), FALSE, nullptr);

  ring_holder_ = compositor_.CreateVisual();
  ring_clip_ = compositor_.CreateClip();
  ring_holder_->SetClip(ring_clip_.Get());
  ring_holder_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  ComPtr<IDCompositionVisual> ring = big_solid(0xFF000000u | config::kCardBorderColor);
  ring_effect_ = effect_of(ring.Get());
  ring_holder_->AddVisual(ring.Get(), FALSE, nullptr);
  rotor_->AddVisual(ring_holder_.Get(), FALSE, nullptr);

  inner_holder_ = compositor_.CreateVisual();
  inner_clip_ = compositor_.CreateClip();
  inner_holder_->SetClip(inner_clip_.Get());
  inner_holder_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  rotor_->AddVisual(inner_holder_.Get(), FALSE, nullptr);
  inside_view_ = compositor_.CreateVisual();
  inside_view_->SetTransform(view_transform_.Get());
  inner_holder_->AddVisual(inside_view_.Get(), FALSE, nullptr);
  inside_plane_ = compositor_.CreateVisual();
  inside_view_->AddVisual(inside_plane_.Get(), FALSE, nullptr);
  preview_ = compositor_.CreateVisual();
  preview_effect_ = effect_of(preview_.Get());
  inside_view_->AddVisual(preview_.Get(), FALSE, nullptr);

  inside_ink_ = compositor_.CreateVisual();
  outside_ink_ = compositor_.CreateVisual();
  inside_float_ = compositor_.CreateVisual();
  outside_float_ = compositor_.CreateVisual();
  for (IDCompositionVisual* ink : {inside_ink_.Get(), outside_ink_.Get()}) ink->SetBorderMode(DCOMPOSITION_BORDER_MODE_HARD);
  inside_plane_->AddVisual(inside_ink_.Get(), FALSE, nullptr);
  inside_plane_->AddVisual(inside_float_.Get(), FALSE, nullptr);
  outside_plane_->AddVisual(outside_ink_.Get(), FALSE, nullptr);
  outside_plane_->AddVisual(outside_float_.Get(), FALSE, nullptr);

  // The crop frame's handles sit just outside it, so that they never hide what is kept.
  handles_ = compositor_.CreateVisual();
  handles_effect_ = effect_of(handles_.Get());
  rotor_->AddVisual(handles_.Get(), FALSE, nullptr);
  const int thickness = static_cast<int>(std::max(std::round(config::kEditorHandleWidth * scale_), 2.0f));
  const int arm = static_cast<int>(std::round(config::kEditorCornerArm * scale_));
  const int edge = static_cast<int>(std::round(config::kEditorEdgeArm * scale_));
  const int pad = static_cast<int>(std::ceil(3.0f * scale_));
  const float t = static_cast<float>(thickness);
  const float p = static_cast<float>(pad);
  const float corner_size = static_cast<float>(arm + pad * 2);
  const auto handle = [&](const Image& image) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
    visual->SetContent(compositor_.CreateSurface(image, false).Get());
    handles_->AddVisual(visual.Get(), FALSE, nullptr);
    handle_visuals_.push_back(visual);
    return visual;
  };
  const float line_width = std::max(std::round(config::kEditorFrameLine * scale_), 1.0f);
  ComPtr<IDCompositionVisual> corners[4];
  for (int i = 0; i < 4; ++i) corners[i] = handle(RenderCornerHandle(i, arm, thickness, pad, palette.frame, palette.halo, palette.halo_alpha));
  ComPtr<IDCompositionVisual> top_bar = handle(RenderEdgeHandle(true, edge, thickness, pad, palette.frame, palette.halo, palette.halo_alpha));
  ComPtr<IDCompositionVisual> bottom_bar = handle(RenderEdgeHandle(true, edge, thickness, pad, palette.frame, palette.halo, palette.halo_alpha));
  ComPtr<IDCompositionVisual> left_bar = handle(RenderEdgeHandle(false, edge, thickness, pad, palette.frame, palette.halo, palette.halo_alpha));
  ComPtr<IDCompositionVisual> right_bar = handle(RenderEdgeHandle(false, edge, thickness, pad, palette.frame, palette.halo, palette.halo_alpha));
  const float half_edge = static_cast<float>(edge) * 0.5f;

  const auto x_of = SSTK_SETTER(IDCompositionVisual, SetOffsetX);
  const auto y_of = SSTK_SETTER(IDCompositionVisual, SetOffsetY);
  fl_.Bind(frame_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetLeft), -line_width);
  fl_.Bind(ring_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetLeft));
  fl_.Bind(corners[0].Get(), x_of, -(t + p));
  fl_.Bind(corners[2].Get(), x_of, -(t + p));
  fl_.Bind(left_bar.Get(), x_of, -(t + p));
  fr_.Bind(frame_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight), line_width);
  fr_.Bind(ring_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  fr_.Bind(corners[1].Get(), x_of, t + p - corner_size);
  fr_.Bind(corners[3].Get(), x_of, t + p - corner_size);
  fr_.Bind(right_bar.Get(), x_of, -p);
  ft_.Bind(frame_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetTop), -line_width);
  ft_.Bind(ring_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetTop));
  ft_.Bind(corners[0].Get(), y_of, -(t + p));
  ft_.Bind(corners[1].Get(), y_of, -(t + p));
  ft_.Bind(top_bar.Get(), y_of, -(t + p));
  fb_.Bind(frame_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom), line_width);
  fb_.Bind(ring_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom));
  fb_.Bind(corners[2].Get(), y_of, t + p - corner_size);
  fb_.Bind(corners[3].Get(), y_of, t + p - corner_size);
  fb_.Bind(bottom_bar.Get(), y_of, -p);
  fcx_.Bind(top_bar.Get(), x_of, -half_edge - p);
  fcx_.Bind(bottom_bar.Get(), x_of, -half_edge - p);
  fcy_.Bind(left_bar.Get(), y_of, -half_edge - p);
  fcy_.Bind(right_bar.Get(), y_of, -half_edge - p);
  il_.Bind(inner_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetLeft));
  it_.Bind(inner_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetTop));
  ir_.Bind(inner_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  ib_.Bind(inner_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom));
  radius_.Bind(frame_clip_.Get(), SetClipRadii, line_width);
  radius_.Bind(ring_clip_.Get(), SetClipRadii);
  inner_radius_.Bind(inner_clip_.Get(), SetClipRadii);
  s_.Bind(view_scale_.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  s_.Bind(view_scale_.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));
  x_.Bind(view_shift_.Get(), SSTK_SETTER(IDCompositionTranslateTransform, SetOffsetX));
  y_.Bind(view_shift_.Get(), SSTK_SETTER(IDCompositionTranslateTransform, SetOffsetY));
  angle_.Bind(rotate_.Get(), SSTK_SETTER(IDCompositionRotateTransform, SetAngle));

  lasso_ = compositor_.CreateVisual();
  root_->AddVisual(lasso_.Get(), FALSE, nullptr);

  ruler_ = compositor_.CreateVisual();
  ruler_effect_ = effect_of(ruler_.Get());
  ruler_band_ = compositor_.CreateVisual();
  ruler_pivot_mark_ = compositor_.CreateVisual();
  ruler_pivot_effect_ = effect_of(ruler_pivot_mark_.Get());
  ruler_label_ = compositor_.CreateVisual();
  ruler_->AddVisual(ruler_band_.Get(), FALSE, nullptr);
  ruler_->AddVisual(ruler_pivot_mark_.Get(), FALSE, nullptr);
  ruler_->AddVisual(ruler_label_.Get(), FALSE, nullptr);
  root_->AddVisual(ruler_.Get(), FALSE, nullptr);

  brush_ring_ = compositor_.CreateVisual();
  brush_ring_effect_ = effect_of(brush_ring_.Get());
  brush_ring_effect_->SetOpacity(0.0f);
  root_->AddVisual(brush_ring_.Get(), FALSE, nullptr);

  flash_ = compositor_.CreateSolidVisual(0xFF000000u | config::kFlashColor, w, h);
  flash_effect_ = effect_of(flash_.Get());
  root_->AddVisual(flash_.Get(), FALSE, nullptr);

  chrome_layer_ = compositor_.CreateVisual();
  root_->AddVisual(chrome_layer_.Get(), FALSE, nullptr);
  capsule_ = std::make_unique<Capsule>(compositor_, chrome_layer_.Get(), scale_, size_, palette.capsule);
  chrome_ = std::make_unique<EditorChrome>(compositor_, chrome_layer_.Get(), scale_, size_, palette);
  toolbar_ = std::make_unique<MarkupToolbar>(compositor_, chrome_layer_.Get(), scale_, size_, chrome_->bottom() + config::kToolbarTopGap * scale_, palette);
  bin_layer_ = compositor_.CreateVisual();
  root_->AddVisual(bin_layer_.Get(), FALSE, nullptr);

  root_alpha_.Bind(root_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  body_alpha_.Bind(body_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  flash_alpha_.Bind(flash_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  photo_alpha_.Bind(rotor_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  outside_alpha_.Bind(outside_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  line_alpha_.Bind(line_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  ring_alpha_.Bind(ring_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  handles_alpha_.Bind(handles_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  preview_alpha_.Bind(preview_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  ruler_alpha_.Bind(ruler_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  ruler_pivot_alpha_.Bind(ruler_pivot_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));

  root_alpha_.Snap(1.0f);
  body_alpha_.Snap(0.0f);
  flash_alpha_.Snap(0.0f);
  photo_alpha_.Snap(1.0f);
  outside_alpha_.Snap(0.0f);
  line_alpha_.Snap(0.0f);
  ring_alpha_.Snap(0.0f);
  handles_alpha_.Snap(0.0f);
  preview_alpha_.Snap(0.0f);
  ruler_alpha_.Snap(0.0f);
  ruler_pivot_alpha_.Snap(0.0f);
  angle_.Snap(0.0f);
  radius_.Snap(0.0f);
  inner_radius_.Snap(0.0f);
  ApplyView(EditorView{1.0f, 0.0f, 0.0f}, RectF{0.0f, 0.0f, w, h}, nullptr, TimeBase{});
  SetTurns(0);
}

void Editor::BuildShields() {
  std::vector<std::pair<HMONITOR, RECT>> monitors;
  EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR handle, HDC, LPRECT rect, LPARAM context) -> BOOL {
    reinterpret_cast<std::vector<std::pair<HMONITOR, RECT>>*>(context)->emplace_back(handle, *rect);
    return TRUE;
  }, reinterpret_cast<LPARAM>(&monitors));
  for (const auto& [handle, rect] : monitors) {
    if (handle == monitor_) continue;
    Shield shield;
    shield.window = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kShieldClass, L"", WS_POPUP, rect.left,
                                    rect.top, rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (shield.window == nullptr) continue;
    ExcludeFromCapture(shield.window);
    if (FAILED(compositor_.device()->CreateTargetForHwnd(shield.window, TRUE, &shield.target))) {
      DestroyWindow(shield.window);
      continue;
    }
    shield.visual = compositor_.CreateSolidVisual(0xFF000000u, static_cast<float>(rect.right - rect.left), static_cast<float>(rect.bottom - rect.top));
    shield.effect = compositor_.CreateEffectGroup();
    shield.visual->SetEffect(shield.effect.Get());
    shield.target->SetRoot(shield.visual.Get());
    shields_.push_back(std::move(shield));
    Shield& added = shields_.back();
    added.alpha.Bind(added.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    added.alpha.Snap(0.0f);
  }
}

int Editor::AddSource(std::shared_ptr<const Image> pixels, std::shared_ptr<const LongImage> packed, const RECT& rect) {
  if (packed) {
    for (size_t i = 0; i < sources_.size(); ++i) {
      if (sources_[i].packed == packed) return static_cast<int>(i);
    }
  }
  Source source;
  source.pixels = std::move(pixels);
  source.packed = std::move(packed);
  source.rect = rect;
  if (source.packed) source.rect = RECT{rect.left, rect.top, rect.left + source.packed->width(), rect.top + source.packed->height()};
  sources_.push_back(std::move(source));
  return static_cast<int>(sources_.size()) - 1;
}

void Editor::BuildOptions(const EditorRequest& request) {
  const RECT screen = request.regions.empty() ? RECT{0, 0, size_.cx, size_.cy} : request.regions.front().rect;
  AddSource(request.frame, nullptr, RECT{0, 0, screen.right - screen.left, screen.bottom - screen.top});
  options_.push_back(Option{});
  for (size_t i = 0; i < request.regions.size(); ++i) {
    const Region& region = request.regions[i];
    Option option;
    option.kind = region.kind;
    option.glyph = region.rect;
    option.region = static_cast<int>(i);
    option.window = region.window;
    const std::shared_ptr<const LongImage> picture = i < request.pictures.size() ? request.pictures[i] : nullptr;
    if (region.kind == RegionKind::kLong) {
      if (!request.long_image) continue;
      option.source = AddSource(nullptr, request.long_image, request.long_plane);
      option.crop = sources_[static_cast<size_t>(option.source)].rect;
    } else if (picture) {
      option.source = AddSource(nullptr, picture, region.rect);
      option.crop = sources_[static_cast<size_t>(option.source)].rect;
    } else {
      option.source = 0;
      option.crop = Intersect(region.rect, sources_[0].rect);
    }
    if (region.kind == RegionKind::kScroll) scroll_offered_ = true;
    if (Empty(option.crop)) continue;
    options_.push_back(option);
  }
}

bool Editor::LoadSource(int index) {
  if (index < 0 || index >= static_cast<int>(sources_.size())) return false;
  Source& source = sources_[static_cast<size_t>(index)];
  if (source.surface) return true;
  if (!source.pixels) {
    if (source.packed) {
      const LongImage& packed = *source.packed;
      auto image = std::make_shared<Image>(Image::Allocate(packed.width(), packed.height()));
      if (!*image) return false;
      for (int row = 0; row < packed.height(); row += kUploadRows) {
        packed.Read(row, std::min(kUploadRows, packed.height() - row), image->data() + static_cast<ptrdiff_t>(row) * image->stride(), image->stride(), false);
      }
      source.pixels = std::move(image);
    } else if (shot_) {
      source.pixels = store_.AcquireFrame(shot_);
    }
  }
  if (!source.pixels || !*source.pixels) return false;
  source.rect.right = source.rect.left + source.pixels->width();
  source.rect.bottom = source.rect.top + source.pixels->height();
  // What the AI erase made of it so far, from the last time it was edited.
  source.original = source.pixels;
  source.patches.clear();
  RECT patched{};
  for (const auto& patch : doc_.patches) {
    if (patch->source != index) continue;
    source.patches.push_back(patch);
    patched = Union(patched, patch->rect);
  }
  if (!source.patches.empty()) {
    if (auto composed = ComposePatches(*source.original, *source.original, source.patches, POINT{source.rect.left, source.rect.top}, patched)) {
      source.pixels = std::move(composed);
    }
  }
  const Image& pixels = *source.pixels;
  source.surface = compositor_.CreateVirtualSurface(pixels.width(), pixels.height(), true);
  if (!source.surface) return false;
  for (int row = 0; row < pixels.height(); row += kUploadRows) {
    const int count = std::min(kUploadRows, pixels.height() - row);
    compositor_.Upload(source.surface.Get(), POINT{0, row}, PixelView{pixels.data() + static_cast<ptrdiff_t>(row) * pixels.stride(), pixels.width(), count, pixels.stride()});
  }
  const auto place = [&](ComPtr<IDCompositionVisual>& visual, ComPtr<IDCompositionEffectGroup>& effect, IDCompositionVisual* plane) {
    visual = compositor_.CreateVisual();
    visual->SetContent(source.surface.Get());
    visual->SetOffsetX(static_cast<float>(source.rect.left));
    visual->SetOffsetY(static_cast<float>(source.rect.top));
    effect = compositor_.CreateEffectGroup();
    visual->SetEffect(effect.Get());
    plane->AddVisual(visual.Get(), TRUE, nullptr);
  };
  place(source.inside, source.inside_effect, inside_plane_.Get());
  place(source.outside, source.outside_effect, outside_plane_.Get());
  AddScrim(source.outside.Get(), static_cast<float>(pixels.width()), static_cast<float>(pixels.height()));
  source.alpha.Bind(source.inside_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  source.alpha.Bind(source.outside_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  source.alpha.Snap(0.0f);
  return true;
}

// Fading, the picture comes in over the others, which stay whole beneath it until it covers them and only then go, so
// that nothing behind ever shows through two pictures half gone.
void Editor::ShowSource(int index, const TimeBase& now, bool fade) {
  IDCompositionDevice* dc = compositor_.device();
  const double covered = SpringSettleTime(config::kEditorFade);
  for (size_t i = 0; i < sources_.size(); ++i) {
    Source& source = sources_[i];
    if (!source.surface) continue;
    const bool shown = static_cast<int>(i) == index;
    if (!fade) {
      source.alpha.Snap(shown ? 1.0f : 0.0f);
    } else if (shown) {
      inside_plane_->RemoveVisual(source.inside.Get());
      inside_plane_->AddVisual(source.inside.Get(), FALSE, inside_ink_.Get());
      outside_plane_->RemoveVisual(source.outside.Get());
      outside_plane_->AddVisual(source.outside.Get(), FALSE, outside_ink_.Get());
      source.alpha.To(dc, now, 1.0f, config::kEditorFade);
    } else if (source.alpha.target() > 0.0f) {
      source.alpha.To(dc, now, 0.0f, config::kQuickFade, covered);
    }
  }
}

void Editor::AddScrim(IDCompositionVisual* visual, float width, float height) {
  const uint32_t black = static_cast<uint32_t>(std::lround(palette_->outside_scrim * 255.0f)) << 24;
  visual->AddVisual(compositor_.CreateSolidVisual(black, width, height).Get(), FALSE, nullptr);
}

void Editor::MakeCanvas(int index) {
  // What the AI eraser painted belongs to the picture it was painted on.
  if (index != active_source_ && active_source_ >= 0) {
    const TimeBase now = compositor_.Now();
    DropAiEraserMask(now);
    StopErase(now);
  }
  Source& source = sources_[static_cast<size_t>(index)];
  canvas_ = std::make_unique<InkCanvas>(source.pixels, POINT{source.rect.left, source.rect.top});
  active_source_ = index;
  for (IDCompositionVisual* ink : {inside_ink_.Get(), outside_ink_.Get()}) ink->RemoveAllVisuals();
  ink_tiles_.clear();
  ink_tiles_.resize(static_cast<size_t>((canvas_->width() + kCanvasTile - 1) / kCanvasTile) * ((canvas_->height() + kCanvasTile - 1) / kCanvasTile));
  canvas_->Redraw(doc_.strokes, source.rect);
  FlushCanvas();
}

void Editor::ShowInkTile(const CanvasSnapshot& snapshot, int index) {
  const int width = snapshot.width();
  const int height = snapshot.height();
  const int columns = (width + kCanvasTile - 1) / kCanvasTile;
  const int left = (index % columns) * kCanvasTile;
  const int top = (index / columns) * kCanvasTile;
  const int right = std::min(left + kCanvasTile, width);
  const int bottom = std::min(top + kCanvasTile, height);
  Image pixels = Image::Allocate(right - left + kInkMargin * 2, bottom - top + kInkMargin * 2);
  if (!pixels) return;
  for (int y = 0; y < pixels.height(); ++y) {
    snapshot.Row(top - kInkMargin + y, left - kInkMargin, pixels.width(), reinterpret_cast<uint32_t*>(pixels.data() + static_cast<ptrdiff_t>(y) * pixels.stride()));
  }
  InkTile& tile = ink_tiles_[static_cast<size_t>(index)];
  if (tile.surface) {
    compositor_.Upload(tile.surface.Get(), POINT{0, 0}, pixels);
    return;
  }
  tile.surface = compositor_.CreateSurface(pixels, true);
  if (!tile.surface) return;
  // A pixel past each edge the picture has there, over the neighbor's own, so that no pixel falls between two tiles.
  const D2D_RECT_F shown{static_cast<float>(kInkMargin - (left > 0 ? 1 : 0)), static_cast<float>(kInkMargin - (top > 0 ? 1 : 0)),
                         static_cast<float>(kInkMargin + right - left + (right < width ? 1 : 0)),
                         static_cast<float>(kInkMargin + bottom - top + (bottom < height ? 1 : 0))};
  const POINT origin = snapshot.origin;
  const auto place = [&](IDCompositionVisual* holder) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
    visual->SetContent(tile.surface.Get());
    visual->SetOffsetX(static_cast<float>(origin.x + left - kInkMargin));
    visual->SetOffsetY(static_cast<float>(origin.y + top - kInkMargin));
    visual->SetClip(shown);
    holder->AddVisual(visual.Get(), FALSE, nullptr);
    return visual;
  };
  tile.inside = place(inside_ink_.Get());
  tile.outside = place(outside_ink_.Get());
  AddScrim(tile.outside.Get(), static_cast<float>(pixels.width()), static_cast<float>(pixels.height()));
}

void Editor::BindCapsule(const TimeBase& now) {
  std::vector<Region> regions;
  regions.reserve(options_.size());
  for (const Option& option : options_) regions.push_back(Region{option.kind, option.glyph, option.window});
  capsule_->Bind(regions, insets_, phase_ == Phase::kChoosing ? 0 : CapsuleIndex(doc_.option), nullptr, now);
}

int Editor::CapsuleIndex(int option) const { return std::clamp(option, 0, static_cast<int>(options_.size()) - 1); }

void Editor::Open(EditorRequest request) {
  if (window_ == nullptr) return;
  const TimeBase now = compositor_.Now();
  IDCompositionDevice* dc = compositor_.device();
  const config::EditorPalette& palette = *palette_;
  shot_ = request.shot;
  capture_ = std::move(request.capture);
  if (capture_) {
    capture_id_ = capture_->id;
    app_ = capture_->screen.app;
    app_rect_ = capture_->screen.app_rect;
  }
  insets_ = request.insets;
  BuildOptions(request);

  int chosen = 1;
  for (size_t i = 1; i < options_.size(); ++i) {
    if (options_[i].region == request.selected) chosen = static_cast<int>(i);
  }
  chosen = std::min(chosen, static_cast<int>(options_.size()) - 1);
  original_ = EditDocument{};
  original_.option = chosen;
  original_.source = options_[static_cast<size_t>(chosen)].source;
  original_.crop = options_[static_cast<size_t>(chosen)].crop;
  doc_ = original_;
  if (request.document && request.document->source >= 0 && request.document->source < static_cast<int>(sources_.size()) &&
      request.document->option >= 0 && request.document->option < static_cast<int>(options_.size())) {
    doc_ = *request.document;
  }
  if (doc_.option == 0) {
    custom_crop_ = doc_.crop;
    custom_source_ = doc_.source;
  }
  SetTurns(doc_.turns);
  BuildShields();
  capsule_->CenterOn(static_cast<float>(size_.cx) * 0.5f, std::round(chrome_->middle() - capsule_->height() * 0.5f), now);

  if (request.choose) {
    phase_ = Phase::kChoosing;
    if (LoadSource(0)) {
      MakeCanvas(0);
      ShowSource(0, now, false);
    }
    const RECT whole = sources_[0].rect;
    // It starts exactly where the screen showed it, and the flash goes on over it.
    ApplyView(EditorView{1.0f, 0.0f, 0.0f}, ToRectF(whole), nullptr, now);
    flash_alpha_.Snap(request.flash);
    flash_alpha_.To(dc, now, 0.0f, config::kFlashFall);
    body_alpha_.To(dc, now, 1.0f, config::kEditorFade);
    const EditorView fit = Fit(whole, 0, Area());
    ApplyView(fit, FrameOf(fit, whole, 0), &config::kEditorOpen, now);
    chrome_->Show(false, now, config::kEditorChromeDelay);
    BindCapsule(now);
    input_from_ = now.seconds + 0.12;
  } else {
    phase_ = Phase::kEditing;
    const float start = request.from.width() / std::max(request.from_view.width(), 1.0f);
    ApplyView(EditorView{start, request.from.left - start * request.from_view.left, request.from.top - start * request.from_view.top}, request.from,
              nullptr, now);
    radius_.Snap(request.from_radius);
    ApplyInner(Inset(request.from, request.from_border), std::max(request.from_radius - request.from_border, 0.0f), nullptr, now);
    ring_alpha_.Snap(1.0f);
    if (request.preview) {
      preview_->SetContent(compositor_.CreateSurface(request.preview, true).Get());
      preview_->SetTransform(D2D_MATRIX_3X2_F{request.from_view.width() / request.preview.width(), 0.0f, 0.0f,
                                              request.from_view.height() / request.preview.height(), request.from_view.left, request.from_view.top});
      preview_alpha_.Snap(1.0f);
    }
    const EditorView fit = Fit(doc_.crop, doc_.turns, Area());
    ApplyView(fit, FrameOf(fit, doc_.crop, doc_.turns), &config::kEditorOpen, now);
    radius_.To(dc, now, 0.0f, config::kEditorOpen);
    ring_alpha_.To(dc, now, 0.0f, config::kEditorFade, 0.05);
    body_alpha_.To(dc, now, 1.0f, config::kEditorFade);
    outside_alpha_.To(dc, now, 1.0f, config::kEditorFade, config::kEditorOutsideDelay);
    line_alpha_.To(dc, now, 1.0f, config::kEditorFade, config::kEditorChromeDelay);
    handles_alpha_.To(dc, now, 1.0f, config::kEditorFade, config::kEditorChromeDelay);
    chrome_->Show(true, now, config::kEditorChromeDelay);
    toolbar_->Show(now, config::kEditorChromeDelay);
    BindCapsule(now);
    UpdateChrome(now);
    input_from_ = now.seconds + 0.22;
    covering_frames_ = 2;
  }
  compositor_.Commit();
  SetWindowPos(window_, HWND_TOPMOST, bounds_.left, bounds_.top, size_.cx, size_.cy, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
  for (Shield& shield : shields_) {
    SetWindowPos(shield.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER | SWP_NOMOVE | SWP_NOSIZE);
    shield.alpha.To(dc, now, palette.shield_alpha, config::kEditorFade);
  }
  SetTimer(window_, kBeatTimer, config::kEditorHeartbeatMs, nullptr);
  EditorHeartbeat();

  if (phase_ == Phase::kEditing) {
    // The picture itself, once the thumbnail is already on its way out of the deck.
    const TimeBase later = compositor_.Now();
    if (LoadSource(doc_.source)) {
      MakeCanvas(doc_.source);
      ShowSource(doc_.source, later, false);
      preview_alpha_.To(dc, later, 0.0f, config::kQuickFade, 0.05);
    }
  }
  compositor_.Commit();
  last_frame_ = now.seconds;
  WantFrames();
}

RectF Editor::Area() const {
  float top = chrome_->bottom() + config::kEditorPictureTop * scale_;
  const float side = config::kEditorPictureSide * scale_;
  float left = side;
  float right = static_cast<float>(size_.cx) - side;
  float bottom = static_cast<float>(size_.cy) - top;
  // The picture keeps clear of the toolbar resting against an edge; anywhere else the toolbar floats over it.
  if (phase_ != Phase::kChoosing && toolbar_->shown() && !toolbar_->folded()) {
    const RECT panel = toolbar_->panel();
    const float gap = config::kEditorPictureBottom * scale_;
    switch (toolbar_->side()) {
      case ToolbarSide::kTop:
        top = std::max(top, static_cast<float>(panel.bottom) + gap);
        break;
      case ToolbarSide::kLeft:
        left = std::max(left, static_cast<float>(panel.right) + gap);
        break;
      case ToolbarSide::kRight:
        right = std::min(right, static_cast<float>(panel.left) - gap);
        break;
      case ToolbarSide::kBottom:
        bottom = static_cast<float>(panel.top) - gap;
        break;
      default:
        break;
    }
  }
  return RectF{left, top, std::max(right, left + 1.0f), std::max(bottom, top + 1.0f)};
}

EditorView Editor::Fit(const RECT& crop, int turns, const RectF& area) const {
  const RECT turned = TurnRect(crop, turns);
  const float w = static_cast<float>(std::max(turned.right - turned.left, 1L));
  const float h = static_cast<float>(std::max(turned.bottom - turned.top, 1L));
  const float s = std::min({area.width() / w, area.height() / h, config::kEditorMaxFit});
  EditorView view;
  view.scale = s;
  view.x = std::round((area.left + area.right) * 0.5f - s * w * 0.5f) - s * static_cast<float>(turned.left);
  view.y = std::round((area.top + area.bottom) * 0.5f - s * h * 0.5f) - s * static_cast<float>(turned.top);
  return view;
}

RectF Editor::FrameOf(const EditorView& view, const RECT& crop, int turns) const {
  const RECT turned = TurnRect(crop, turns);
  return RectF{view.scale * turned.left + view.x, view.scale * turned.top + view.y, view.scale * turned.right + view.x, view.scale * turned.bottom + view.y};
}

void Editor::ApplyView(const EditorView& view, const RectF& frame, const SpringSpec* spec, const TimeBase& now, double delay) {
  const bool rescaled = view.scale != view_.scale;
  if (rescaled || view.x != view_.x || view.y != view_.y) {
    // The light's layer goes on moving with the picture, laid again as the view needs, and exactly once it is still.
    light_exact_ = false;
    field_checked_ = false;
    view_moved_at_ = now.seconds;
  }
  view_ = view;
  frame_ = frame;
  IDCompositionDevice* dc = compositor_.device();
  const auto set = [&](AnimFloat& value, float target) {
    if (spec != nullptr && dc != nullptr) {
      value.To(dc, now, target, *spec, delay);
    } else {
      value.Snap(target);
    }
  };
  set(s_, view.scale);
  set(x_, view.x);
  set(y_, view.y);
  set(fl_, frame.left);
  set(ft_, frame.top);
  set(fr_, frame.right);
  set(fb_, frame.bottom);
  set(fcx_, (frame.left + frame.right) * 0.5f);
  set(fcy_, (frame.top + frame.bottom) * 0.5f);
  set(radius_, 0.0f);
  ApplyInner(frame, 0.0f, spec, now);
  view_until_ = spec != nullptr ? now.seconds + delay + SpringSettleTime(*spec) : now.seconds;
  // What is sharpened goes on showing, moving with the picture, until one made for the new view comes.
  CancelSharp();
  if (view.scale >= 0.999f) FadeSharp(now);
  sharpen_at_ = std::max(view_until_, now.seconds) + config::kEditorSharpDelay;
  if (!lasso_path_.empty()) RenderLasso();
  if (window_ != nullptr && dc != nullptr) WantFrames();
  // The brush's preview takes the new scale wherever it changed from, as long as the pointer is over the panel.
  if (rescaled && phase_ == Phase::kEditing && window_ != nullptr) {
    POINT screen{};
    GetCursorPos(&screen);
    if (WindowFromPoint(screen) == window_) UpdateCursor(last_point_);
  }
}

void Editor::ApplyInner(const RectF& inner, float radius, const SpringSpec* spec, const TimeBase& now) {
  IDCompositionDevice* dc = compositor_.device();
  const auto set = [&](AnimFloat& value, float target) {
    if (spec != nullptr && dc != nullptr) {
      value.To(dc, now, target, *spec);
    } else {
      value.Snap(target);
    }
  };
  set(il_, inner.left);
  set(it_, inner.top);
  set(ir_, inner.right);
  set(ib_, inner.bottom);
  set(inner_radius_, radius);
}

void Editor::Refit(const SpringSpec& spec, const TimeBase& now) {
  if (phase_ != Phase::kEditing) return;
  const EditorView fit = Fit(doc_.crop, doc_.turns, Area());
  ApplyView(fit, FrameOf(fit, doc_.crop, doc_.turns), &spec, now);
}

void Editor::SetTurns(int turns) {
  const D2D_MATRIX_3X2_F matrix = TurnMatrix(turns);
  inside_plane_->SetTransform(matrix);
  outside_plane_->SetTransform(matrix);
}

// The picture in its new way up, turned back by the same angle, looks just as it did a moment ago, and turns forward
// from there. Everything under the turn is taken where it is at this moment and as fast as it moves, not where it was
// heading, so a turn that comes while another is still under way joins it: the picture keeps moving as it was, and
// only has further to go, though never more than one whole turn.
void Editor::AnimateTurn(int from, int to) {
  const int delta = ((to - from) % 4 + 4) % 4;
  // Begun now, not at the next frame as estimated, which comes sooner once the compositor speeds up: the springs would
  // hold the view where it was while the new way up already shows, and the picture would vanish for a frame.
  const TimeBase now = compositor_.Current();
  SetTurns(to);
  if (delta == 0) {
    Refit(config::kEditorView, now);
    return;
  }
  IDCompositionDevice* dc = compositor_.device();
  const double t = now.seconds;
  if (t >= angle_.end_time()) {
    const RectF area = Area();
    turn_pivot_ = PointF{(area.left + area.right) * 0.5f, (area.top + area.bottom) * 0.5f};
    rotate_->SetCenterX(turn_pivot_.x);
    rotate_->SetCenterY(turn_pivot_.y);
  }
  const PointF pivot = turn_pivot_;
  const float degrees = delta == 3 ? -90.0f : static_cast<float>(delta) * 90.0f;
  const float c = std::round(std::cos(degrees * kDegrees));
  const float s = std::round(std::sin(degrees * kDegrees));
  struct Moving {
    float x, y, vx, vy;
  };
  const auto turned = [&](AnimFloat& ax, AnimFloat& ay) {
    const float x = ax.ValueAt(t) - pivot.x;
    const float y = ay.ValueAt(t) - pivot.y;
    const float vx = ax.VelocityAt(t);
    const float vy = ay.VelocityAt(t);
    return Moving{pivot.x + x * c - y * s, pivot.y + x * s + y * c, vx * c - vy * s, vx * s + vy * c};
  };
  const SpringSpec& spec = config::kEditorView;
  const EditorView fit = Fit(doc_.crop, to, Area());
  const RectF frame = FrameOf(fit, doc_.crop, to);
  const Moving shift = turned(x_, y_);
  x_.Launch(dc, now, shift.x, shift.vx, fit.x, spec);
  y_.Launch(dc, now, shift.y, shift.vy, fit.y, spec);
  s_.Launch(dc, now, s_.ValueAt(t), s_.VelocityAt(t), fit.scale, spec);
  // A rectangle's corners turn into its other corners.
  const auto turn_rect = [&](AnimFloat& left, AnimFloat& top, AnimFloat& right, AnimFloat& bottom) {
    const Moving a = turned(left, top);
    const Moving b = turned(right, bottom);
    const Moving& low_x = a.x <= b.x ? a : b;
    const Moving& high_x = a.x <= b.x ? b : a;
    const Moving& low_y = a.y <= b.y ? a : b;
    const Moving& high_y = a.y <= b.y ? b : a;
    left.Launch(dc, now, low_x.x, low_x.vx, frame.left, spec);
    right.Launch(dc, now, high_x.x, high_x.vx, frame.right, spec);
    top.Launch(dc, now, low_y.y, low_y.vy, frame.top, spec);
    bottom.Launch(dc, now, high_y.y, high_y.vy, frame.bottom, spec);
  };
  turn_rect(fl_, ft_, fr_, fb_);
  turn_rect(il_, it_, ir_, ib_);
  const Moving middle = turned(fcx_, fcy_);
  fcx_.Launch(dc, now, middle.x, middle.vx, (frame.left + frame.right) * 0.5f, spec);
  fcy_.Launch(dc, now, middle.y, middle.vy, (frame.top + frame.bottom) * 0.5f, spec);
  // More than a whole turn still to go loses its whole turns, which change nothing on screen, and the picture then
  // sets off no faster than it can stop in its new way up.
  float angle = angle_.ValueAt(t) - degrees;
  float spin = angle_.VelocityAt(t);
  if (std::fabs(angle) > 360.0f) {
    angle -= std::copysign((std::ceil(std::fabs(angle) / 360.0f) - 1.0f) * 360.0f, angle);
    if (angle * spin < 0.0f) spin = std::copysign(std::min(std::fabs(spin), SpringStopSpeed(spec, std::fabs(angle))), spin);
  }
  angle_.Launch(dc, now, angle, spin, 0.0f, spec);
  ClearSelection();
  // Already on their way there, so this only keeps the view's own account.
  ApplyView(fit, frame, &spec, now);
}

PointF Editor::ToPlane(float x, float y) const {
  const PointF turned{(x - view_.x) / view_.scale, (y - view_.y) / view_.scale};
  return Turn(turned, 4 - doc_.turns);
}

PointF Editor::ToScreen(PointF plane) const {
  const PointF turned = Turn(plane, doc_.turns);
  return PointF{view_.scale * turned.x + view_.x, view_.scale * turned.y + view_.y};
}

RECT Editor::SourceTurned() const {
  const int index = active_source_ >= 0 ? active_source_ : doc_.source;
  return TurnRect(sources_[static_cast<size_t>(std::clamp(index, 0, static_cast<int>(sources_.size()) - 1))].rect, doc_.turns);
}

RectF Editor::PictureOnScreen() const {
  const RECT turned = SourceTurned();
  return RectF{view_.scale * turned.left + view_.x, view_.scale * turned.top + view_.y, view_.scale * turned.right + view_.x,
               view_.scale * turned.bottom + view_.y};
}

void Editor::CancelSharp() {
  if (!sharp_waiting_) return;
  sharp_waiting_ = false;
  ++sharp_ticket_;
  sharp_dirty_.clear();
}

// Where a view needs no sharpening, the sharpened picture gives way to the picture itself as the view gets there.
void Editor::FadeSharp(const TimeBase& now) {
  const double gone = now.seconds + SpringSettleTime(config::kEditorFade);
  for (const auto& layer : sharps_) {
    if (layer->gone_at > 0.0) continue;
    layer->alpha.To(compositor_.device(), now, 0.0f, config::kEditorFade);
    layer->gone_at = gone;
  }
  WantFrames();
}

void Editor::RetireSharp(double now) {
  for (auto it = sharps_.begin(); it != sharps_.end();) {
    const SharpLayer& layer = **it;
    if (layer.gone_at <= 0.0 || now < layer.gone_at) {
      ++it;
      continue;
    }
    inside_plane_->RemoveVisual(layer.inside.Get());
    outside_plane_->RemoveVisual(layer.outside.Get());
    it = sharps_.erase(it);
  }
}

// The whole picture as it shows on the screen, inside the crop and past it, short of its edges' partial pixels.
void Editor::RequestSharp() {
  if (!canvas_ || (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) || view_.scale >= 0.999f) return;
  if (drag_ == Drag::kCrop || drag_ == Drag::kPanView || drag_ == Drag::kPanCrop || crop_gesture_ || touches_.size() >= 2) return;
  const RectF picture = PictureOnScreen();
  const RECT inward{static_cast<LONG>(std::ceil(picture.left)), static_cast<LONG>(std::ceil(picture.top)), static_cast<LONG>(std::floor(picture.right)),
                    static_cast<LONG>(std::floor(picture.bottom))};
  const RECT screen = Intersect(inward, RECT{0, 0, size_.cx, size_.cy});
  if (Empty(screen)) return;
  SharpenJob job;
  job.ticket = ++sharp_ticket_;
  job.canvas = canvas_->Snapshot();
  job.turns = doc_.turns;
  job.view = view_;
  job.screen = screen;
  jobs_.Sharpen(std::move(job));
  sharp_waiting_ = true;
  sharp_view_ = view_;
  sharp_turns_ = doc_.turns;
  sharp_dirty_.clear();
}

// The new one comes in over the one before, which goes once covered.
void Editor::OnJob(EditorJobResult& result) {
  if (result.kind == EditorJobResult::Kind::kEraseProgress) {
    if (erasing_ && result.ticket == erasing_->ticket) {
      erasing_->progress = std::max(erasing_->progress, result.progress);
      WantFrames();
    }
    return;
  }
  if (result.kind == EditorJobResult::Kind::kErase) {
    if (erasing_ && result.ticket == erasing_->ticket) {
      FinishErase(result, compositor_.Now());
      compositor_.Commit();
    }
    return;
  }
  if (result.kind != EditorJobResult::Kind::kSharp || result.ticket != sharp_ticket_ || !sharp_waiting_ || !result.pixels) return;
  sharp_waiting_ = false;
  auto layer = std::make_unique<SharpLayer>();
  layer->surface = compositor_.CreateSurface(result.pixels, true);
  if (!layer->surface) return;
  layer->view = sharp_view_;
  layer->turns = sharp_turns_;
  layer->screen = result.screen;
  // From its pixels to the plane: back through the view it was made for, then the turns.
  const float k = 1.0f / layer->view.scale;
  const D2D_MATRIX_3X2_F turn = TurnMatrix(4 - layer->turns);
  const float tx = (static_cast<float>(result.screen.left) - layer->view.x) * k;
  const float ty = (static_cast<float>(result.screen.top) - layer->view.y) * k;
  const D2D_MATRIX_3X2_F place{k * turn._11, k * turn._12, k * turn._21, k * turn._22, tx * turn._11 + ty * turn._21, tx * turn._12 + ty * turn._22};
  const auto make = [&](ComPtr<IDCompositionVisual>& visual, ComPtr<IDCompositionEffectGroup>& effect, IDCompositionVisual* plane, IDCompositionVisual* below) {
    visual = compositor_.CreateVisual();
    visual->SetContent(layer->surface.Get());
    visual->SetTransform(place);
    effect = compositor_.CreateEffectGroup();
    visual->SetEffect(effect.Get());
    plane->AddVisual(visual.Get(), FALSE, below);
  };
  make(layer->inside, layer->inside_effect, inside_plane_.Get(), inside_float_.Get());
  make(layer->outside, layer->outside_effect, outside_plane_.Get(), outside_float_.Get());
  AddScrim(layer->outside.Get(), static_cast<float>(result.pixels.width()), static_cast<float>(result.pixels.height()));
  const TimeBase now = compositor_.Now();
  layer->alpha.Bind(layer->inside_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  layer->alpha.Bind(layer->outside_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  layer->alpha.Snap(0.0f);
  layer->alpha.To(compositor_.device(), now, 1.0f, config::kQuickFade);
  // Beneath it they make no difference, and where they reached past it, as from another picture, they fade.
  const double covered = SpringSettleTime(config::kQuickFade);
  for (const auto& older : sharps_) {
    if (older->gone_at > 0.0) continue;
    older->alpha.To(compositor_.device(), now, 0.0f, config::kEditorFade, covered);
    older->gone_at = now.seconds + covered + SpringSettleTime(config::kEditorFade);
  }
  sharps_.push_back(std::move(layer));
  std::vector<RECT> dirty;
  dirty.swap(sharp_dirty_);
  for (const RECT& rect : dirty) PatchSharp(rect);
  WantFrames();
  compositor_.Commit();
}

// Each sharpened picture still showing is mended in the view it was made for.
void Editor::PatchSharp(const RECT& plane) {
  if (sharp_waiting_) sharp_dirty_.push_back(plane);
  if (!canvas_) return;
  for (const auto& layer : sharps_) {
    if (layer->gone_at > 0.0) continue;
    const auto shown = [&](float x, float y) {
      const PointF turned = Turn(PointF{x, y}, layer->turns);
      return PointF{layer->view.scale * turned.x + layer->view.x, layer->view.scale * turned.y + layer->view.y};
    };
    const PointF a = shown(static_cast<float>(plane.left), static_cast<float>(plane.top));
    const PointF b = shown(static_cast<float>(plane.right), static_cast<float>(plane.bottom));
    RECT screen = Outward(RectF{std::min(a.x, b.x) - 1.0f, std::min(a.y, b.y) - 1.0f, std::max(a.x, b.x) + 1.0f, std::max(a.y, b.y) + 1.0f});
    screen = Intersect(screen, layer->screen);
    if (Empty(screen)) continue;
    const Image pixels = Sharpen(canvas_->Snapshot(), layer->turns, layer->view, screen);
    if (pixels) compositor_.Upload(layer->surface.Get(), POINT{screen.left - layer->screen.left, screen.top - layer->screen.top}, pixels);
  }
}

void Editor::FlushCanvas() {
  if (!canvas_) return;
  const std::vector<RECT> changes = canvas_->TakeChanges();
  if (changes.empty()) return;
  const POINT origin = canvas_->origin();
  const int width = canvas_->width();
  const int height = canvas_->height();
  const int columns = (width + kCanvasTile - 1) / kCanvasTile;
  // Every tile whose pixels, or whose margin of its neighbors' pixels, changed.
  std::vector<int> dirty;
  for (const RECT& change : changes) {
    const RECT reach = Intersect(RECT{change.left - kInkMargin, change.top - kInkMargin, change.right + kInkMargin, change.bottom + kInkMargin}, RECT{0, 0, width, height});
    if (Empty(reach)) continue;
    for (int row = reach.top / kCanvasTile; row <= (reach.bottom - 1) / kCanvasTile; ++row) {
      for (int column = reach.left / kCanvasTile; column <= (reach.right - 1) / kCanvasTile; ++column) dirty.push_back(row * columns + column);
    }
    PatchSharp(RECT{change.left + origin.x, change.top + origin.y, change.right + origin.x, change.bottom + origin.y});
  }
  std::sort(dirty.begin(), dirty.end());
  dirty.erase(std::unique(dirty.begin(), dirty.end()), dirty.end());
  const CanvasSnapshot snapshot = canvas_->Snapshot();
  for (const int index : dirty) ShowInkTile(snapshot, index);
  compositor_.Flush();
}

void Editor::Commit(const EditDocument& before, const TimeBase& now) {
  undo_.push_back(before);
  if (undo_.size() > 200) undo_.erase(undo_.begin());
  redo_.clear();
  UpdateChrome(now);
}

bool Editor::Changed() const {
  return !doc_.strokes.empty() || !doc_.patches.empty() || doc_.turns != 0 || doc_.source != original_.source || !Same(doc_.crop, original_.crop);
}

void Editor::UpdateChrome(const TimeBase& now) {
  if (AiEraserMode()) {
    chrome_->Enable(ChromeAction::kUndo, !ai_eraser_undo_.empty(), now);
    chrome_->Enable(ChromeAction::kRedo, !ai_eraser_redo_.empty(), now);
    chrome_->Enable(ChromeAction::kReset, !ai_eraser_mask_.empty(), now);
    return;
  }
  chrome_->Enable(ChromeAction::kUndo, !undo_.empty(), now);
  chrome_->Enable(ChromeAction::kRedo, !redo_.empty(), now);
  chrome_->Enable(ChromeAction::kReset, Changed(), now);
}

void Editor::ApplyDocument(const EditDocument& target, const TimeBase& now) {
  const EditDocument from = doc_;
  ClearSelection();
  doc_ = target;
  for (size_t i = 0; i < sources_.size(); ++i) ApplyPatches(static_cast<int>(i));
  if (target.source != active_source_ && LoadSource(target.source)) {
    MakeCanvas(target.source);
    ShowSource(target.source, now, true);
  } else if (canvas_) {
    std::unordered_set<const Stroke*> before;
    std::unordered_set<const Stroke*> after;
    for (const auto& stroke : from.strokes) before.insert(stroke.get());
    for (const auto& stroke : target.strokes) after.insert(stroke.get());
    RECT dirty{};
    for (const auto& stroke : from.strokes) {
      if (after.count(stroke.get()) == 0) dirty = Union(dirty, stroke->bounds);
    }
    for (const auto& stroke : target.strokes) {
      if (before.count(stroke.get()) == 0) dirty = Union(dirty, stroke->bounds);
    }
    if (!Empty(dirty)) canvas_->Redraw(doc_.strokes, dirty);
    FlushCanvas();
  }
  if (from.turns != target.turns) {
    AnimateTurn(from.turns, target.turns);
  } else if (!Same(from.crop, target.crop) || from.source != target.source) {
    Refit(config::kEditorView, now);
  }
  if (target.option == 0) {
    custom_crop_ = target.crop;
    custom_source_ = target.source;
  }
  capsule_->Select(CapsuleIndex(target.option), now);
  UpdateChrome(now);
}

void Editor::Undo(const TimeBase& now) {
  if (AiEraserMode()) {
    if (ai_eraser_undo_.empty() || ai_eraser_live_) return;
    ai_eraser_redo_.push_back(ai_eraser_mask_);
    AiEraserMask target = std::move(ai_eraser_undo_.back());
    ai_eraser_undo_.pop_back();
    SetAiEraserMask(std::move(target), now);
    return;
  }
  if (undo_.empty() || live_) return;
  const EditDocument target = undo_.back();
  undo_.pop_back();
  redo_.push_back(doc_);
  ApplyDocument(target, now);
}

void Editor::Redo(const TimeBase& now) {
  if (AiEraserMode()) {
    if (ai_eraser_redo_.empty() || ai_eraser_live_) return;
    ai_eraser_undo_.push_back(ai_eraser_mask_);
    AiEraserMask target = std::move(ai_eraser_redo_.back());
    ai_eraser_redo_.pop_back();
    SetAiEraserMask(std::move(target), now);
    return;
  }
  if (redo_.empty() || live_) return;
  const EditDocument target = redo_.back();
  redo_.pop_back();
  undo_.push_back(doc_);
  ApplyDocument(target, now);
}

void Editor::Reset(const TimeBase& now) {
  if (AiEraserMode()) {
    if (ai_eraser_mask_.empty() || ai_eraser_live_) return;
    ai_eraser_undo_.push_back(ai_eraser_mask_);
    ai_eraser_redo_.clear();
    SetAiEraserMask(AiEraserMask{}, now);
    return;
  }
  if (!Changed()) return;
  const EditDocument before = doc_;
  ApplyDocument(original_, now);
  Commit(before, now);
}

void Editor::Rotate(int direction, const TimeBase& now) {
  const EditDocument before = doc_;
  doc_.turns = ((doc_.turns + direction) % 4 + 4) % 4;
  Commit(before, now);
  AnimateTurn(before.turns, doc_.turns);
}

int Editor::OptionFor(const RECT& crop, int source) const {
  for (size_t i = 1; i < options_.size(); ++i) {
    const Option& option = options_[i];
    if (option.kind != RegionKind::kScroll && option.source == source && Same(option.crop, crop)) return static_cast<int>(i);
  }
  return 0;
}

void Editor::ChooseOption(int option, const TimeBase& now) {
  if (option < 0 || option >= static_cast<int>(options_.size())) return;
  const Option& chosen = options_[static_cast<size_t>(option)];
  if (chosen.kind == RegionKind::kScroll) {
    Land(EditorEnd::kScroll, now);
    return;
  }
  if (phase_ == Phase::kChoosing) {
    if (option != 0) EnterEditing(option, chosen.crop, now);
    return;
  }
  if (option == 0) {
    if (doc_.option == 0) return;
    if (custom_source_ >= 0 && !Empty(custom_crop_)) {
      EditDocument target = doc_;
      target.option = 0;
      target.crop = custom_crop_;
      target.source = custom_source_;
      const EditDocument before = doc_;
      ApplyDocument(target, now);
      Commit(before, now);
    } else {
      EnterChoosing(now);
    }
    return;
  }
  if (option == doc_.option) return;
  EditDocument target = doc_;
  target.option = option;
  target.source = chosen.source;
  target.crop = chosen.crop;
  const EditDocument before = doc_;
  ApplyDocument(target, now);
  Commit(before, now);
}

void Editor::EnterChoosing(const TimeBase& now) {
  DropAiEraserMask(now);
  StopErase(now);
  choosing_again_ = true;
  before_choosing_ = doc_;
  ClearSelection();
  phase_ = Phase::kChoosing;
  choose_hover_ = -1;
  IDCompositionDevice* dc = compositor_.device();
  toolbar_->Hide(now);
  ShowRuler(false, now);
  handles_alpha_.To(dc, now, 0.0f, config::kEditorFade);
  outside_alpha_.To(dc, now, 0.0f, config::kEditorFade);
  line_alpha_.To(dc, now, 0.0f, config::kEditorFade);
  const RECT whole = sources_[static_cast<size_t>(std::max(active_source_, 0))].rect;
  const EditorView fit = Fit(whole, doc_.turns, Area());
  ApplyView(fit, FrameOf(fit, whole, doc_.turns), &config::kEditorView, now);
  capsule_->Select(0, now);
}

void Editor::EnterEditing(int option, const RECT& crop, const TimeBase& now) {
  IDCompositionDevice* dc = compositor_.device();
  const EditDocument before = choosing_again_ ? before_choosing_ : doc_;
  doc_.option = option;
  doc_.crop = crop;
  doc_.source = option > 0 ? options_[static_cast<size_t>(option)].source : std::max(active_source_, 0);
  if (doc_.source != active_source_ && LoadSource(doc_.source)) {
    MakeCanvas(doc_.source);
    ShowSource(doc_.source, now, true);
  }
  if (option == 0) {
    custom_crop_ = crop;
    custom_source_ = doc_.source;
  }
  phase_ = Phase::kEditing;
  if (choosing_again_) {
    Commit(before, now);
  } else {
    original_ = doc_;
    undo_.clear();
    redo_.clear();
  }
  choosing_again_ = false;
  choose_hover_ = -1;
  const EditorView fit = Fit(doc_.crop, doc_.turns, Area());
  ApplyView(fit, FrameOf(fit, doc_.crop, doc_.turns), &config::kEditorView, now);
  outside_alpha_.To(dc, now, 1.0f, config::kEditorFade);
  line_alpha_.To(dc, now, 1.0f, config::kEditorFade);
  handles_alpha_.To(dc, now, 1.0f, config::kEditorFade, 0.08);
  chrome_->Show(true, now, 0.04);
  toolbar_->Show(now, 0.08);
  if (toolbar_->ruler()) ShowRuler(true, now);
  capsule_->Select(CapsuleIndex(option), now);
  UpdateChrome(now);
  input_from_ = now.seconds + 0.12;
}

int Editor::WindowAt(POINT point) const {
  int best = -1;
  float best_area = 0.0f;
  for (size_t i = 1; i < options_.size(); ++i) {
    const Option& option = options_[i];
    if (option.kind != RegionKind::kApp && option.kind != RegionKind::kZone) continue;
    const RectF rect = FrameOf(view_, option.crop, doc_.turns);
    const float x = static_cast<float>(point.x);
    const float y = static_cast<float>(point.y);
    if (x < rect.left || x >= rect.right || y < rect.top || y >= rect.bottom) continue;
    const float area = rect.width() * rect.height();
    if (best < 0 || area < best_area) {
      best = static_cast<int>(i);
      best_area = area;
    }
  }
  return best;
}

void Editor::PreviewChoice(POINT point, const TimeBase& now) {
  const int over = WindowAt(point);
  if (over == choose_hover_) return;
  choose_hover_ = over;
  IDCompositionDevice* dc = compositor_.device();
  const EditorView view = view_;
  if (over >= 0) {
    const RectF frame = FrameOf(view_, options_[static_cast<size_t>(over)].crop, doc_.turns);
    ApplyView(view, frame, &config::kEditorZoom, now);
    outside_alpha_.To(dc, now, 1.0f, config::kQuickFade);
    line_alpha_.To(dc, now, 1.0f, config::kQuickFade);
  } else {
    ApplyView(view, PictureOnScreen(), &config::kEditorZoom, now);
    outside_alpha_.To(dc, now, 0.0f, config::kQuickFade);
    line_alpha_.To(dc, now, 0.0f, config::kQuickFade);
  }
}

LRESULT Editor::Handle(UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_POINTERACTIVATE:
      return PA_NOACTIVATE;
    case WM_SETCURSOR:
      if (LOWORD(lparam) == HTCLIENT) {
        SetCursor(cursor_);
        return TRUE;
      }
      break;
    case WM_MOUSEMOVE: {
      Contact contact;
      contact.x = static_cast<float>(GET_X_LPARAM(lparam));
      contact.y = static_cast<float>(GET_Y_LPARAM(lparam));
      contact.time = NowSeconds();
      if (drag_ != Drag::kNone) {
        Move(&contact, 1);
      } else {
        Hover(POINT{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)});
      }
      return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_RBUTTONDOWN: {
      if (drag_ != Drag::kNone) return 0;
      Contact contact;
      contact.x = static_cast<float>(GET_X_LPARAM(lparam));
      contact.y = static_cast<float>(GET_Y_LPARAM(lparam));
      contact.time = NowSeconds();
      panning_button_ = message != WM_LBUTTONDOWN;
      right_button_ = message == WM_RBUTTONDOWN;
      Press(contact, panning_button_);
      return 0;
    }
    case WM_LBUTTONUP:
    case WM_MBUTTONUP:
    case WM_RBUTTONUP: {
      if (drag_ == Drag::kNone || panning_button_ != (message != WM_LBUTTONUP)) return 0;
      Contact contact;
      contact.x = static_cast<float>(GET_X_LPARAM(lparam));
      contact.y = static_cast<float>(GET_Y_LPARAM(lparam));
      contact.time = NowSeconds();
      Release(contact);
      return 0;
    }
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
      if (OnPointer(message, wparam)) return 0;
      break;
    case WM_MOUSELEAVE:
    case WM_POINTERLEAVE:
      if (brush_ring_on_ && drag_ == Drag::kNone) {
        HideBrushRing();
        compositor_.Commit();
      }
      if (message == WM_MOUSELEAVE) return 0;
      break;
    case WM_CAPTURECHANGED:
      if (drag_ != Drag::kNone && reinterpret_cast<HWND>(lparam) != window_) {
        const TimeBase now = compositor_.Now();
        EndDrag(now);
        compositor_.Commit();
      }
      return 0;
    case WM_TIMER:
      if (wparam == kBeatTimer) EditorHeartbeat();
      return 0;
    case WM_PAINT:
      // Frames come as paints, which wait for any input already in the queue.
      ValidateRect(window_, nullptr);
      if (pacer_.Acknowledge()) OnFrame();
      return 0;
    default:
      break;
  }
  return DefWindowProcW(window_, message, wparam, lparam);
}

PointF Editor::PointerPixel(const POINTER_INFO& info) {
  auto found = std::find_if(devices_.begin(), devices_.end(), [&](const auto& entry) { return entry.first == info.sourceDevice; });
  if (found == devices_.end()) {
    RECT device{};
    RECT display{};
    if (GetPointerDeviceRects(info.sourceDevice, &device, &display)) {
      devices_.push_back({info.sourceDevice, {device, display}});
      found = devices_.end() - 1;
    }
  }
  float x = static_cast<float>(info.ptPixelLocation.x);
  float y = static_cast<float>(info.ptPixelLocation.y);
  if (found != devices_.end()) {
    const RECT& device = found->second.first;
    const RECT& display = found->second.second;
    if (device.right > device.left && device.bottom > device.top) {
      x = static_cast<float>(display.left) + static_cast<float>(info.ptHimetricLocation.x - device.left) * static_cast<float>(display.right - display.left) /
                                                 static_cast<float>(device.right - device.left);
      y = static_cast<float>(display.top) + static_cast<float>(info.ptHimetricLocation.y - device.top) * static_cast<float>(display.bottom - display.top) /
                                                static_cast<float>(device.bottom - device.top);
    }
  }
  return PointF{x - static_cast<float>(bounds_.left), y - static_cast<float>(bounds_.top)};
}

bool Editor::PenContacts(UINT32 id, std::vector<Contact>& contacts) {
  POINTER_PEN_INFO latest{};
  if (!GetPointerPenInfo(id, &latest)) return false;
  UINT32 count = std::max<UINT32>(latest.pointerInfo.historyCount, 1);
  std::vector<POINTER_PEN_INFO> history(count);
  if (count > 1 && GetPointerPenInfoHistory(id, &count, history.data())) {
    history.resize(count);
  } else {
    history.assign(1, latest);
  }
  const double frequency = static_cast<double>(QpcFrequency());
  // The history comes newest first.
  for (auto it = history.rbegin(); it != history.rend(); ++it) {
    const POINTER_PEN_INFO& pen = *it;
    Contact contact;
    const PointF at = PointerPixel(pen.pointerInfo);
    contact.x = at.x;
    contact.y = at.y;
    contact.pressure = (pen.penMask & PEN_MASK_PRESSURE) != 0 ? static_cast<float>(pen.pressure) / 1024.0f : 0.5f;
    if ((pen.penMask & (PEN_MASK_TILT_X | PEN_MASK_TILT_Y)) != 0) {
      const float tx = static_cast<float>(pen.tiltX);
      const float ty = static_cast<float>(pen.tiltY);
      contact.tilt = std::clamp(std::hypot(tx, ty) / 60.0f, 0.0f, 1.0f);
      contact.azimuth = std::atan2(ty, tx);
    }
    contact.mouse = false;
    contact.eraser = (pen.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0;
    contact.time = pen.pointerInfo.PerformanceCount != 0 ? static_cast<double>(pen.pointerInfo.PerformanceCount) / frequency : NowSeconds();
    contacts.push_back(contact);
  }
  return true;
}

bool Editor::OnPointer(UINT message, WPARAM wparam) {
  const UINT32 id = GET_POINTERID_WPARAM(wparam);
  POINTER_INPUT_TYPE type = PT_POINTER;
  if (!GetPointerType(id, &type)) return false;
  if (type == PT_PEN) {
    std::vector<Contact> contacts;
    if (!PenContacts(id, contacts) || contacts.empty()) return true;
    const Contact& latest = contacts.back();
    const POINT point{std::lround(latest.x), std::lround(latest.y)};
    if (message == WM_POINTERDOWN) {
      if (drag_ == Drag::kNone) {
        pen_ = id;
        panning_button_ = false;
        Press(latest, false);
      }
    } else if (message == WM_POINTERUPDATE) {
      if (pen_ == id && IS_POINTER_INCONTACT_WPARAM(wparam) && drag_ != Drag::kNone) {
        Move(contacts.data(), contacts.size());
      } else if (drag_ == Drag::kNone) {
        Hover(point);
      }
    } else if (pen_ == id) {
      pen_ = 0;
      if (drag_ != Drag::kNone) Release(latest);
    }
    return true;
  }
  if (type != PT_TOUCH) return false;
  POINTER_INFO info{};
  if (!GetPointerInfo(id, &info)) return true;
  const TimeBase now = compositor_.Now();
  Contact contact;
  const PointF at = PointerPixel(info);
  contact.x = at.x;
  contact.y = at.y;
  contact.time = NowSeconds();
  const auto found = std::find_if(touches_.begin(), touches_.end(), [&](const auto& touch) { return touch.first == id; });
  if (message == WM_POINTERDOWN) {
    if (found == touches_.end()) touches_.push_back({id, at});
    if (touches_.size() == 1) {
      if (drag_ == Drag::kNone) {
        panning_button_ = false;
        Press(contact, false);
      }
    } else if (touches_.size() == 2) {
      // A second finger turns the touch into a pinch, and whatever the first had begun is taken back.
      if (drag_ == Drag::kDraw) CancelStroke();
      if (drag_ != Drag::kNone && drag_ != Drag::kDraw) EndDrag(now);
      drag_ = Drag::kSwallow;
      const PointF a = touches_[0].second;
      const PointF b = touches_[1].second;
      pinch_distance_ = std::max(std::hypot(a.x - b.x, a.y - b.y), 1.0f);
      pinch_center_ = PointF{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
      if (toolbar_->folded() && !crop_gesture_) {
        crop_before_ = doc_;
        crop_gesture_ = true;
      }
    }
  } else if (message == WM_POINTERUPDATE) {
    if (found != touches_.end()) found->second = at;
    if (touches_.size() >= 2) {
      OnPinch(now);
    } else if (touches_.size() == 1 && found != touches_.end() && drag_ != Drag::kNone) {
      Move(&contact, 1);
    }
  } else {
    const bool was_pinch = touches_.size() >= 2;
    if (found != touches_.end()) touches_.erase(found);
    if (touches_.empty()) {
      if (drag_ != Drag::kNone) Release(contact);
      if (was_pinch && crop_gesture_) CommitCropGesture(now);
    }
  }
  compositor_.Commit();
  return true;
}

void Editor::OnPinch(const TimeBase& now) {
  if (phase_ != Phase::kEditing || touches_.size() < 2) return;
  const PointF a = touches_[0].second;
  const PointF b = touches_[1].second;
  const float distance = std::max(std::hypot(a.x - b.x, a.y - b.y), 1.0f);
  const PointF center{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
  const float factor = distance / pinch_distance_;
  const float old_scale = view_.scale;
  if (toolbar_->folded()) {
    ZoomCrop(factor, POINT{std::lround(pinch_center_.x), std::lround(pinch_center_.y)}, now);
    PanCrop(center.x - pinch_center_.x, center.y - pinch_center_.y);
  } else {
    const float fit = Fit(doc_.crop, doc_.turns, Area()).scale;
    const float scale = std::clamp(old_scale * factor, fit, std::max(config::kEditorMaxZoom, fit));
    EditorView view{scale, center.x - (pinch_center_.x - view_.x) * scale / old_scale, center.y - (pinch_center_.y - view_.y) * scale / old_scale};
    ApplyView(view, FrameOf(view, doc_.crop, doc_.turns), nullptr, now);
  }
  pinch_distance_ = distance;
  pinch_center_ = center;
}

void Editor::Press(const Contact& contact, bool pan) {
  if (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) return;
  const TimeBase now = compositor_.Now();
  const POINT point{std::lround(contact.x), std::lround(contact.y)};
  press_ = point;
  last_point_ = point;
  moved_ = false;
  SetCapture(window_);

  if (const ChromeAction action = chrome_->HitTest(point); action != ChromeAction::kNone) {
    drag_ = Drag::kChrome;
    pressed_action_ = action;
    chrome_->Press(action, now);
    compositor_.Commit();
    return;
  }
  if (chrome_->Contains(point)) {
    drag_ = Drag::kSwallow;
    return;
  }
  if (capsule_->visible() && capsule_->Contains(point.x, point.y)) {
    drag_ = Drag::kSwallow;
    const int segment = capsule_->HitTest(point.x, point.y);
    if (segment >= 0) ChooseOption(segment, now);
    compositor_.Commit();
    return;
  }
  if (toolbar_->Contains(point)) {
    drag_ = Drag::kToolbar;
    HandleToolbar(toolbar_->Press(point, now), now);
    compositor_.Commit();
    return;
  }
  if (toolbar_->popover_open()) {
    toolbar_->ClosePopover(now);
    drag_ = Drag::kSwallow;
    compositor_.Commit();
    return;
  }
  if (now.seconds < input_from_) {
    drag_ = Drag::kSwallow;
    return;
  }
  if (phase_ == Phase::kChoosing) {
    if (pan) {
      drag_ = Drag::kSwallow;
      return;
    }
    drag_ = Drag::kChoose;
    const RectF picture = PictureOnScreen();
    choose_from_ = POINT{std::lround(std::clamp(contact.x, picture.left, picture.right)), std::lround(std::clamp(contact.y, picture.top, picture.bottom))};
    return;
  }
  // Dragged round with the right button, the ruler turns about where it was pressed.
  if (pan && right_button_ && !space_ && OnRuler(point)) {
    drag_ = Drag::kRulerTurn;
    if (ruler_angle_ != ruler_goal_) TurnRulerTo(ruler_goal_);
    ruler_hand_ = ruler_goal_;
    ruler_lever_ = false;
    PivotRuler(RulerFoot(point), now);
    PlaceRuler();
    UpdateCursor(point);
    compositor_.Commit();
    return;
  }
  if (pan || space_) {
    drag_ = Drag::kPanView;
    UpdateCursor(point);
    return;
  }
  if (const int edges = HandleAt(point); edges != 0) {
    BeginCrop(edges, point, now);
    return;
  }
  if (OnRuler(point)) {
    drag_ = Drag::kRuler;
    return;
  }
  if (toolbar_->folded()) {
    drag_ = Drag::kPanCrop;
    if (!crop_gesture_) {
      crop_before_ = doc_;
      crop_gesture_ = true;
    }
    return;
  }
  if (!canvas_) {
    drag_ = Drag::kSwallow;
    return;
  }
  const Tool tool = contact.eraser ? Tool::kEraser : Tools().tool;
  const PointF plane = ToPlane(contact.x, contact.y);
  if (tool == Tool::kAiEraser) {
    // One erase at a time: while it runs, the AI eraser paints nothing.
    if (erasing_) {
      drag_ = Drag::kSwallow;
      return;
    }
    ClearSelection();
    BeginAiEraserSweep(plane);
    compositor_.Commit();
    return;
  }
  if (tool == Tool::kLasso) {
    if (!selection_.empty() && InSelection(plane)) {
      BeginMove(plane);
    } else {
      BeginLasso(plane);
    }
    compositor_.Commit();
    return;
  }
  ClearSelection();
  if (tool == Tool::kEraser && Tools().object_eraser) {
    drag_ = Drag::kObjectErase;
    erase_before_ = doc_;
    erase_last_ = plane;
    EraseAlong(plane, plane);
    compositor_.Commit();
    return;
  }
  if (IsInk(tool) || tool == Tool::kEraser) {
    BeginStroke(tool, contact);
    WantFrames();
  }
}

void Editor::Move(const Contact* contacts, size_t count) {
  if (count == 0) return;
  const Contact& latest = contacts[count - 1];
  const POINT point{std::lround(latest.x), std::lround(latest.y)};
  const TimeBase now = compositor_.Now();
  const LONG slop = std::lround(config::kEditorPressSlop * scale_);
  if (!moved_ && (std::abs(point.x - press_.x) > slop || std::abs(point.y - press_.y) > slop)) moved_ = true;
  const float dx = static_cast<float>(point.x - last_point_.x);
  const float dy = static_cast<float>(point.y - last_point_.y);
  switch (drag_) {
    case Drag::kChrome:
      chrome_->Press(chrome_->HitTest(point) == pressed_action_ ? pressed_action_ : ChromeAction::kNone, now);
      break;
    case Drag::kToolbar:
      HandleToolbar(toolbar_->Drag(point, now), now);
      break;
    case Drag::kChoose:
      if (moved_) {
        const RectF picture = PictureOnScreen();
        const float x = std::clamp(latest.x, picture.left, picture.right);
        const float y = std::clamp(latest.y, picture.top, picture.bottom);
        const float fx = static_cast<float>(choose_from_.x);
        const float fy = static_cast<float>(choose_from_.y);
        ApplyView(view_, RectF{std::min(fx, x), std::min(fy, y), std::max(fx, x), std::max(fy, y)}, nullptr, now);
        outside_alpha_.To(compositor_.device(), now, 1.0f, config::kQuickFade);
        line_alpha_.To(compositor_.device(), now, 1.0f, config::kQuickFade);
        choose_hover_ = -2;
      }
      break;
    case Drag::kCrop:
      last_point_ = point;
      DragCrop(point);
      break;
    case Drag::kDraw:
      for (size_t i = 0; i < count; ++i) AddPoint(contacts[i], false);
      live_pending_ = true;
      break;
    case Drag::kObjectErase: {
      const PointF plane = ToPlane(latest.x, latest.y);
      EraseAlong(erase_last_, plane);
      erase_last_ = plane;
      break;
    }
    case Drag::kAiEraserPaint:
      for (size_t i = 0; i < count; ++i) ExtendAiEraserSweep(ToPlane(contacts[i].x, contacts[i].y));
      WantFrames();
      break;
    case Drag::kLasso: {
      const PointF plane = ToPlane(latest.x, latest.y);
      const PointF& last = lasso_path_.back();
      if (std::hypot(plane.x - last.x, plane.y - last.y) * view_.scale >= 2.0f) {
        lasso_path_.push_back(plane);
        RenderLasso();
      }
      break;
    }
    case Drag::kMove: {
      const PointF plane = ToPlane(latest.x, latest.y);
      move_delta_ = POINT{std::lround(plane.x - move_from_.x), std::lround(plane.y - move_from_.y)};
      for (IDCompositionVisual* visual : {inside_float_.Get(), outside_float_.Get()}) {
        visual->SetOffsetX(static_cast<float>(float_bounds_.left + move_delta_.x));
        visual->SetOffsetY(static_cast<float>(float_bounds_.top + move_delta_.y));
      }
      RenderLasso();
      break;
    }
    case Drag::kPanView: {
      EditorView view = view_;
      view.x += dx;
      view.y += dy;
      ApplyView(view, FrameOf(view, doc_.crop, doc_.turns), nullptr, now);
      break;
    }
    case Drag::kPanCrop:
      PanCrop(dx, dy);
      break;
    case Drag::kRuler:
      ruler_center_.x += dx;
      ruler_center_.y += dy;
      ruler_pivot_.x += dx;
      ruler_pivot_.y += dy;
      PlaceRuler();
      if (const bool over = toolbar_->Contains(point); over != ruler_over_toolbar_) {
        ruler_over_toolbar_ = over;
        ruler_alpha_.To(compositor_.device(), now, over ? config::kRulerStowAlpha : 1.0f, config::kQuickFade);
      }
      break;
    case Drag::kRulerTurn:
      LeverRuler(PointF{latest.x, latest.y});
      break;
    default:
      break;
  }
  if (drag_ != Drag::kCrop) last_point_ = point;
  PlaceBrushRing(point);
  // A stroke only gathers points here and shows them in the next frame, so nothing is left to send unless its ring moved.
  if (drag_ != Drag::kDraw || brush_ring_on_) compositor_.Commit();
}

void Editor::Release(const Contact& contact) {
  const TimeBase now = compositor_.Now();
  const POINT point{std::lround(contact.x), std::lround(contact.y)};
  const Drag drag = drag_;
  switch (drag) {
    case Drag::kChrome:
      chrome_->Press(ChromeAction::kNone, now);
      drag_ = Drag::kNone;
      if (chrome_->HitTest(point) == pressed_action_) Act(pressed_action_, now);
      break;
    case Drag::kToolbar:
      HandleToolbar(toolbar_->Release(now), now);
      break;
    case Drag::kChoose: {
      drag_ = Drag::kNone;
      const float least = 8.0f * scale_;
      if (moved_ && frame_.width() >= least && frame_.height() >= least) {
        const PointF a = ToPlane(frame_.left, frame_.top);
        const PointF b = ToPlane(frame_.right, frame_.bottom);
        RECT crop{std::lround(std::min(a.x, b.x)), std::lround(std::min(a.y, b.y)), std::lround(std::max(a.x, b.x)), std::lround(std::max(a.y, b.y))};
        crop = Intersect(crop, sources_[static_cast<size_t>(std::max(active_source_, 0))].rect);
        if (!Empty(crop)) EnterEditing(OptionFor(crop, std::max(active_source_, 0)), crop, now);
      } else {
        int option = WindowAt(point);
        if (option < 0) {
          for (size_t i = 1; i < options_.size() && option < 0; ++i) {
            if (options_[i].kind == RegionKind::kFull) option = static_cast<int>(i);
          }
        }
        if (option < 0) option = std::min(1, static_cast<int>(options_.size()) - 1);
        if (option > 0) EnterEditing(option, options_[static_cast<size_t>(option)].crop, now);
      }
      break;
    }
    case Drag::kCrop:
      EndCrop(now);
      break;
    case Drag::kDraw:
      EndStroke(contact, now);
      break;
    case Drag::kObjectErase:
      if (doc_.strokes.size() != erase_before_.strokes.size()) Commit(erase_before_, now);
      break;
    case Drag::kAiEraserPaint:
      EndAiEraserSweep(now);
      break;
    case Drag::kLasso:
      EndLasso(now);
      break;
    case Drag::kMove:
      EndMove(now);
      break;
    case Drag::kPanCrop:
      CommitCropGesture(now);
      break;
    case Drag::kRulerTurn:
      SettleRuler(now);
      break;
    case Drag::kRuler:
      // Let go over the toolbar, it is put away as its button would.
      if (ruler_over_toolbar_) {
        ruler_over_toolbar_ = false;
        ruler_stowed_ = true;
        toolbar_->SetRuler(false, now);
        ShowRuler(false, now);
      }
      break;
    default:
      break;
  }
  drag_ = Drag::kNone;
  if (GetCapture() == window_) ReleaseCapture();
  Hover(point);
  WantFrames();
  compositor_.Commit();
}

void Editor::EndDrag(const TimeBase& now) {
  const Drag drag = drag_;
  drag_ = Drag::kNone;
  switch (drag) {
    case Drag::kChrome:
      chrome_->Press(ChromeAction::kNone, now);
      break;
    case Drag::kToolbar:
      HandleToolbar(toolbar_->Release(now), now);
      break;
    case Drag::kChoose:
      choose_hover_ = -1;
      ApplyView(view_, PictureOnScreen(), &config::kEditorZoom, now);
      outside_alpha_.To(compositor_.device(), now, 0.0f, config::kQuickFade);
      line_alpha_.To(compositor_.device(), now, 0.0f, config::kQuickFade);
      break;
    case Drag::kCrop:
      EndCrop(now);
      break;
    case Drag::kDraw: {
      if (!live_ || live_->points.empty()) {
        CancelStroke();
        break;
      }
      const InkPoint& last = live_->points.back();
      const PointF at = ToScreen(PointF{last.x, last.y});
      Contact contact;
      contact.x = at.x;
      contact.y = at.y;
      contact.pressure = last.pressure;
      contact.time = last.time;
      contact.mouse = live_->mouse;
      EndStroke(contact, now);
      break;
    }
    case Drag::kObjectErase:
      if (doc_.strokes.size() != erase_before_.strokes.size()) Commit(erase_before_, now);
      break;
    case Drag::kAiEraserPaint:
      EndAiEraserSweep(now);
      break;
    case Drag::kLasso:
      EndLasso(now);
      break;
    case Drag::kMove:
      EndMove(now);
      break;
    case Drag::kPanCrop:
      CommitCropGesture(now);
      break;
    case Drag::kRulerTurn:
      SettleRuler(now);
      break;
    case Drag::kRuler:
      if (ruler_over_toolbar_) {
        ruler_over_toolbar_ = false;
        ruler_alpha_.To(compositor_.device(), now, ruler_on_ ? 1.0f : 0.0f, config::kQuickFade);
      }
      break;
    default:
      break;
  }
}

void Editor::Hover(POINT point) {
  if (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) return;
  const TimeBase now = compositor_.Now();
  chrome_->Hover(chrome_->HitTest(point), now);
  capsule_->SetHover(capsule_->visible() ? capsule_->HitTest(point.x, point.y) : -1, now);
  toolbar_->Hover(point, now);
  if (phase_ == Phase::kChoosing && now.seconds >= input_from_ && !chrome_->Contains(point) && !capsule_->Contains(point.x, point.y)) {
    PreviewChoice(point, now);
  }
  last_point_ = point;
  UpdateCursor(point);
  compositor_.Commit();
}

void Editor::HandleToolbar(ToolbarEvent event, const TimeBase& now) {
  switch (event) {
    case ToolbarEvent::kTool:
      if (Tools().tool != Tool::kLasso) ClearSelection();
      // Another tool lets go of what the AI eraser painted, and a while after, of the model, unless it comes back.
      if (Tools().tool != Tool::kAiEraser) {
        DropAiEraserMask(now);
        jobs_.ReleaseErase(config::kEraseUnloadDelay);
      } else {
        jobs_.PrepareErase(false);
        PrepareLight();
      }
      UpdateChrome(now);
      break;
    case ToolbarEvent::kErase:
      StartErase(now);
      break;
    // The screenshot lands as Done lands it, and Settings follows.
    case ToolbarEvent::kGetExtension:
      wants_extension_ = true;
      Land(EditorEnd::kKeep, now);
      return;
    case ToolbarEvent::kColor:
      if (!selection_.empty()) {
        const ToolBox& tools = Tools();
        Recolor(tools.inks[static_cast<size_t>(IsInk(tools.tool) ? tools.tool : tools.last_ink)].color, now);
      }
      break;
    case ToolbarEvent::kRuler:
      ShowRuler(toolbar_->ruler(), now);
      break;
    case ToolbarEvent::kFolded:
      DropAiEraserMask(now);
      Refit(config::kEditorToolbar, now);
      break;
    case ToolbarEvent::kUnfolded:
    case ToolbarEvent::kPlaced:
      Refit(config::kEditorToolbar, now);
      break;
    default:
      break;
  }
  UpdateCursor(last_point_);
}

void Editor::Act(ChromeAction action, const TimeBase& now) {
  switch (action) {
    case ChromeAction::kClose: Delete(now); break;
    case ChromeAction::kReset: Reset(now); break;
    case ChromeAction::kUndo: Undo(now); break;
    case ChromeAction::kRedo: Redo(now); break;
    case ChromeAction::kRotateRight: Rotate(1, now); break;
    case ChromeAction::kRotateLeft: Rotate(-1, now); break;
    case ChromeAction::kDone: Land(EditorEnd::kKeep, now); break;
    case ChromeAction::kNone: break;
  }
}

// A pointer from premultiplied pixels, pointing at their middle.
HCURSOR Editor::MakeCursor(const Image& image) {
  if (!image) return nullptr;
  const int width = image.width();
  const int height = image.height();
  BITMAPV5HEADER header{};
  header.bV5Size = sizeof(header);
  header.bV5Width = width;
  header.bV5Height = -height;
  header.bV5Planes = 1;
  header.bV5BitCount = 32;
  header.bV5Compression = BI_BITFIELDS;
  header.bV5RedMask = 0x00FF0000;
  header.bV5GreenMask = 0x0000FF00;
  header.bV5BlueMask = 0x000000FF;
  header.bV5AlphaMask = 0xFF000000;
  void* bits = nullptr;
  HDC screen = GetDC(nullptr);
  HBITMAP color = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
  ReleaseDC(nullptr, screen);
  if (color == nullptr) return nullptr;
  for (int y = 0; y < height; ++y) {
    std::memcpy(static_cast<uint8_t*>(bits) + static_cast<ptrdiff_t>(y) * width * 4, image.data() + static_cast<ptrdiff_t>(y) * image.stride(),
                static_cast<size_t>(width) * 4);
  }
  std::vector<BYTE> zeros(static_cast<size_t>((width + 15) / 16 * 2) * height, 0);
  HBITMAP mask = CreateBitmap(width, height, 1, 1, zeros.data());
  ICONINFO info{FALSE, static_cast<DWORD>(width / 2), static_cast<DWORD>(height / 2), mask, color};
  HCURSOR cursor = CreateIconIndirect(&info);
  DeleteObject(color);
  DeleteObject(mask);
  return cursor;
}

// The edge of the mark the tool lays, as the screen will show it: enlarged with the view, turned with the picture, and
// never too small to see. Too large for a pointer, the ring is drawn over the picture instead, and the pointer is its dot.
HCURSOR Editor::BrushCursor(bool& ring) {
  const ToolBox& tools = Tools();
  TipShape tip = TipOf(tools.tool, tools.CurrentWidth() * scale_);
  if (tools.tool == Tool::kAiEraser) tip = TipShape{tools.CurrentWidth() * scale_ * 0.5f, 1.0f, 0.0f, false};
  // The ink pen shows round, its nib's slant being for the line alone; the highlighter shows its chisel as turned.
  if (tools.tool == Tool::kPen) tip.aspect = 1.0f;
  if (tools.tool == Tool::kHighlighter) tip.angle = tools.chisel * kDegrees;
  const float grow = tools.tool == Tool::kEraser ? cursor_grow_ : 1.0f;
  const float radius = std::max(tip.radius * view_.scale * grow, config::kEditorBrushCursorMin * scale_ * 0.5f);
  const int turns = ((doc_.turns % 4) + 4) % 4;
  const float angle = tip.angle + static_cast<float>(turns) * 1.57079633f;
  const uint64_t shape = tip.chisel ? 2u : (tip.aspect < 1.0f ? 1u : 0u);
  const uint64_t tenths = tip.aspect < 1.0f ? static_cast<uint64_t>(std::lround(std::fmod(angle / kDegrees + 3600.0f, 180.0f) * 10.0f)) : 0u;
  const uint64_t key = static_cast<uint64_t>(std::lround(radius * 4.0f)) << 32 | tenths << 8 | shape << 2 | static_cast<uint64_t>(turns);
  const float extent = tip.chisel ? std::hypot(radius, std::max(radius * tip.aspect, 0.5f)) : radius;
  const float reach = extent + (config::kBrushCursorRing * 0.5f + config::kBrushCursorHalo) * scale_ + 1.0f;
  ring = reach * 2.0f > static_cast<float>(config::kBrushCursorLargest);
  if (ring) {
    if (key != brush_ring_key_) {
      const Image image = RenderBrushPreview(radius, tip.aspect, angle, tip.chisel, scale_, true, false);
      brush_ring_size_ = image.width();
      brush_ring_->SetContent(compositor_.CreateSurface(image, false).Get());
      brush_ring_key_ = key;
    }
    if (dot_cursor_ == nullptr) dot_cursor_ = MakeCursor(RenderBrushPreview(0.0f, 1.0f, 0.0f, false, scale_, false, true));
    return dot_cursor_ != nullptr ? dot_cursor_ : LoadCursorW(nullptr, IDC_CROSS);
  }
  if (brush_cursor_ != nullptr && key == brush_cursor_key_) return brush_cursor_;
  const bool dot = radius >= config::kBrushCursorDotFrom * scale_;
  HCURSOR cursor = MakeCursor(RenderBrushPreview(radius, tip.aspect, angle, tip.chisel, scale_, true, dot));
  if (cursor == nullptr) return LoadCursorW(nullptr, IDC_CROSS);
  // One on screen goes only once the next has replaced it there.
  if (brush_cursor_ != nullptr) {
    if (brush_cursor_ == cursor_) {
      if (stale_cursor_ != nullptr) DestroyCursor(stale_cursor_);
      stale_cursor_ = brush_cursor_;
    } else {
      DestroyCursor(brush_cursor_);
    }
  }
  brush_cursor_ = cursor;
  brush_cursor_key_ = key;
  return cursor;
}

// The eraser's preview grows and shrinks with a mouse's eraser as it erases, and comes back smoothly once let go.
void Editor::FollowEraser(float dt) {
  float grow = eraser_grow_;
  if (live_ && live_->tool == Tool::kEraser && live_->mouse) {
    grow = trail_.thin >= 0.0f ? trail_.thin : 1.0f;
    // Held still, it shrinks back as far as it will once the mouse moves on.
    if (!live_->points.empty()) {
      const double idle = NowSeconds() - live_->points.back().time - config::kMouseStep;
      const float least = EraserFloor(trail_);
      if (idle > 0.0 && grow > least) grow += (least - grow) * (1.0f - std::exp(-static_cast<float>(idle) / config::kEraserShrinkTime));
    }
  } else if (grow > 1.0f) {
    grow = 1.0f + (grow - 1.0f) * std::exp(-dt / config::kEraserSettleTime);
    if (grow < 1.01f) grow = 1.0f;
  }
  eraser_grow_ = grow;
  // The pointer is made again only once the size has changed enough to see, and once it is back to the set size.
  if (std::fabs(grow - cursor_grow_) < 0.02f && (grow != 1.0f || cursor_grow_ == 1.0f)) return;
  cursor_grow_ = grow;
  if (Tools().tool != Tool::kEraser) return;
  if (drag_ != Drag::kDraw) {
    UpdateCursor(last_point_);
    return;
  }
  bool ring = false;
  const HCURSOR cursor = BrushCursor(ring);
  if (ring) {
    ShowBrushRing(last_point_);
  } else {
    HideBrushRing();
  }
  if (cursor == cursor_) return;
  cursor_ = cursor;
  POINT screen{};
  GetCursorPos(&screen);
  if (WindowFromPoint(screen) == window_) SetCursor(cursor_);
}

void Editor::ShowBrushRing(POINT point) {
  if (!brush_ring_on_) {
    brush_ring_on_ = true;
    brush_ring_effect_->SetOpacity(1.0f);
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
    TrackMouseEvent(&track);
  }
  PlaceBrushRing(point);
}

void Editor::PlaceBrushRing(POINT point) {
  if (!brush_ring_on_) return;
  const LONG half = brush_ring_size_ / 2;
  brush_ring_->SetOffsetX(static_cast<float>(point.x - half));
  brush_ring_->SetOffsetY(static_cast<float>(point.y - half));
}

void Editor::HideBrushRing() {
  if (!brush_ring_on_) return;
  brush_ring_on_ = false;
  brush_ring_effect_->SetOpacity(0.0f);
}

void Editor::UpdateCursor(POINT point) {
  HCURSOR cursor = LoadCursorW(nullptr, IDC_ARROW);
  bool ring = false;
  const bool over_controls = chrome_->Contains(point) || capsule_->Contains(point.x, point.y) || toolbar_->Contains(point);
  if ((phase_ == Phase::kEditing || phase_ == Phase::kChoosing) && !over_controls) {
    const int edges = drag_ == Drag::kCrop ? crop_edges_ : (phase_ == Phase::kEditing ? HandleAt(point) : 0);
    if (phase_ == Phase::kChoosing || drag_ == Drag::kRulerTurn) {
      cursor = LoadCursorW(nullptr, IDC_CROSS);
    } else if (drag_ == Drag::kPanView || drag_ == Drag::kPanCrop || drag_ == Drag::kRuler || space_) {
      cursor = LoadCursorW(nullptr, IDC_SIZEALL);
    } else if (edges != 0) {
      const bool horizontal = (edges & 5) != 0;
      const bool vertical = (edges & 10) != 0;
      if (horizontal && vertical) {
        cursor = LoadCursorW(nullptr, (edges == 3 || edges == 12) ? IDC_SIZENWSE : IDC_SIZENESW);
      } else {
        cursor = LoadCursorW(nullptr, horizontal ? IDC_SIZEWE : IDC_SIZENS);
      }
    } else if (OnRuler(point)) {
      cursor = LoadCursorW(nullptr, IDC_SIZEALL);
    } else if (toolbar_->folded()) {
      const float x = static_cast<float>(point.x);
      const float y = static_cast<float>(point.y);
      if (x >= frame_.left && x < frame_.right && y >= frame_.top && y < frame_.bottom) cursor = LoadCursorW(nullptr, IDC_SIZEALL);
    } else {
      const Tool tool = Tools().tool;
      if (tool == Tool::kLasso) {
        const bool inside = !selection_.empty() && InSelection(ToPlane(static_cast<float>(point.x), static_cast<float>(point.y)));
        cursor = LoadCursorW(nullptr, inside ? IDC_SIZEALL : IDC_CROSS);
      } else if (tool == Tool::kAiEraser && erasing_) {
        cursor = LoadCursorW(nullptr, IDC_APPSTARTING);
      } else if (IsInk(tool) || tool == Tool::kEraser || tool == Tool::kAiEraser) {
        cursor = BrushCursor(ring);
      }
    }
  }
  if (phase_ == Phase::kEditing && toolbar_->OnGrip(point)) cursor = LoadCursorW(nullptr, IDC_SIZEALL);
  if (ring) {
    ShowBrushRing(point);
  } else {
    HideBrushRing();
  }
  if (cursor == cursor_) return;
  cursor_ = cursor;
  POINT screen{};
  GetCursorPos(&screen);
  if (WindowFromPoint(screen) == window_) SetCursor(cursor_);
}

int Editor::HandleAt(POINT point) const {
  if (phase_ != Phase::kEditing) return 0;
  const float x = static_cast<float>(point.x);
  const float y = static_cast<float>(point.y);
  const float corner = config::kEditorCornerReach * scale_;
  const float edge = config::kEditorEdgeReach * scale_;
  const RectF& f = frame_;
  const struct {
    float x, y;
    int edges;
  } corners[] = {{f.left, f.top, 3}, {f.right, f.top, 6}, {f.left, f.bottom, 9}, {f.right, f.bottom, 12}};
  for (const auto& c : corners) {
    if (std::hypot(x - c.x, y - c.y) <= corner) return c.edges;
  }
  // An edge takes the pointer just outside it anywhere along it, and from inside only at its middle bar.
  const float bar = config::kEditorEdgeArm * scale_ * 0.5f + 8.0f * scale_;
  const float cx = (f.left + f.right) * 0.5f;
  const float cy = (f.top + f.bottom) * 0.5f;
  const bool along_x = x > f.left && x < f.right;
  const bool along_y = y > f.top && y < f.bottom;
  const float inside_x = std::fabs(y - cy) < bar ? edge : 0.0f;
  const float inside_y = std::fabs(x - cx) < bar ? edge : 0.0f;
  if (along_y && x >= f.left - edge && x <= f.left + inside_x) return 1;
  if (along_y && x <= f.right + edge && x >= f.right - inside_x) return 4;
  if (along_x && y >= f.top - edge && y <= f.top + inside_y) return 2;
  if (along_x && y <= f.bottom + edge && y >= f.bottom - inside_y) return 8;
  return 0;
}

void Editor::BeginCrop(int edges, POINT point, const TimeBase& now) {
  drag_ = Drag::kCrop;
  crop_edges_ = edges;
  crop_before_ = doc_;
  crop_turned_ = ToRectF(TurnRect(doc_.crop, doc_.turns));
  refit_at_ = 0.0;
  ClearSelection();
  // The view stops where its springs were heading, which is where the handles are measured from.
  ApplyView(view_, frame_, nullptr, now);
  crop_start_ = crop_turned_;
  crop_view_ = view_;
  crop_frame_ = frame_;
  crop_grab_.x = ((edges & 1) ? frame_.left : (edges & 4) ? frame_.right : static_cast<float>(point.x)) - static_cast<float>(point.x);
  crop_grab_.y = ((edges & 2) ? frame_.top : (edges & 8) ? frame_.bottom : static_cast<float>(point.y)) - static_cast<float>(point.y);
  last_point_ = point;
  UpdateCursor(point);
}

// The handle follows the pointer one for one, anywhere on the screen. Within the picture's space the view stays as it
// was. Drawn on into the margin, the view narrows about the opposite side in step with the handle, so that by the
// screen's edge the whole picture on that side has come within reach. Nothing changes while the pointer rests.
void Editor::DragCrop(POINT point) {
  const RectF area = Area();
  const RECT bound = SourceTurned();
  const float inset = config::kEditorEdgeInset * scale_;
  const float width = static_cast<float>(size_.cx);
  const float height = static_cast<float>(size_.cy);
  const float hx = std::clamp(static_cast<float>(point.x) + crop_grab_.x, inset, width - inset);
  const float hy = std::clamp(static_cast<float>(point.y) + crop_grab_.y, inset, height - inset);
  const float s0 = crop_view_.scale;
  const RectF& c0 = crop_start_;
  const RectF& f0 = crop_frame_;

  // How far into the margin the handle has gone, and how small the view must be by its far end.
  const auto narrowed = [&](float depth, float room, float anchor_screen, float limit, float anchor_turned, float far_turned) {
    const float reach = std::fabs(far_turned - anchor_turned);
    const float smallest = std::fabs(limit - anchor_screen) / std::max(reach, 1.0f);
    if (smallest >= s0 || depth <= 0.0f || room <= 1.0f) return s0;
    const float t = std::clamp(depth / room, 0.0f, 1.0f);
    return s0 * std::pow(smallest / s0, std::pow(t, config::kEditorEdgeEase));
  };
  // The margin starts at the picture's space, or where the handle was taken if that was already past it.
  const float right = std::max(area.right, f0.right);
  const float left = std::min(area.left, f0.left);
  const float bottom = std::max(area.bottom, f0.bottom);
  const float top = std::min(area.top, f0.top);
  float scale = s0;
  if (crop_edges_ & 4) scale = std::min(scale, narrowed(hx - right, width - inset - right, f0.left, width - inset, c0.left, static_cast<float>(bound.right)));
  if (crop_edges_ & 1) scale = std::min(scale, narrowed(left - hx, left - inset, f0.right, inset, c0.right, static_cast<float>(bound.left)));
  if (crop_edges_ & 8) scale = std::min(scale, narrowed(hy - bottom, height - inset - bottom, f0.top, height - inset, c0.top, static_cast<float>(bound.bottom)));
  if (crop_edges_ & 2) scale = std::min(scale, narrowed(top - hy, top - inset, f0.bottom, inset, c0.bottom, static_cast<float>(bound.top)));

  // The opposite side stays where it was on screen, and an axis not being dragged stays centered.
  EditorView view{scale, 0.0f, 0.0f};
  if (crop_edges_ & 4) {
    view.x = f0.left - scale * c0.left;
  } else if (crop_edges_ & 1) {
    view.x = f0.right - scale * c0.right;
  } else {
    view.x = (f0.left + f0.right) * 0.5f - scale * (c0.left + c0.right) * 0.5f;
  }
  if (crop_edges_ & 8) {
    view.y = f0.top - scale * c0.top;
  } else if (crop_edges_ & 2) {
    view.y = f0.bottom - scale * c0.bottom;
  } else {
    view.y = (f0.top + f0.bottom) * 0.5f - scale * (c0.top + c0.bottom) * 0.5f;
  }

  const float least = std::max(config::kEditorMinCrop * scale_ / scale, 4.0f);
  RectF crop = c0;
  if (crop_edges_ & 1) crop.left = std::clamp((hx - view.x) / scale, static_cast<float>(bound.left), std::max(crop.right - least, static_cast<float>(bound.left)));
  if (crop_edges_ & 4) crop.right = std::clamp((hx - view.x) / scale, std::min(crop.left + least, static_cast<float>(bound.right)), static_cast<float>(bound.right));
  if (crop_edges_ & 2) crop.top = std::clamp((hy - view.y) / scale, static_cast<float>(bound.top), std::max(crop.bottom - least, static_cast<float>(bound.top)));
  if (crop_edges_ & 8) crop.bottom = std::clamp((hy - view.y) / scale, std::min(crop.top + least, static_cast<float>(bound.bottom)), static_cast<float>(bound.bottom));
  crop_turned_ = crop;
  const RectF frame{scale * crop.left + view.x, scale * crop.top + view.y, scale * crop.right + view.x, scale * crop.bottom + view.y};
  ApplyView(view, frame, nullptr, compositor_.Now());
}

void Editor::EndCrop(const TimeBase& now) {
  drag_ = Drag::kNone;
  const RECT turned{std::lround(crop_turned_.left), std::lround(crop_turned_.top), std::lround(crop_turned_.right), std::lround(crop_turned_.bottom)};
  RECT crop = Intersect(TurnRect(turned, 4 - doc_.turns), sources_[static_cast<size_t>(std::max(active_source_, 0))].rect);
  if (!Empty(crop) && !Same(crop, doc_.crop)) {
    doc_.crop = crop;
    doc_.option = OptionFor(crop, doc_.source);
    if (doc_.option == 0) {
      custom_crop_ = crop;
      custom_source_ = doc_.source;
    }
    Commit(crop_before_, now);
    capsule_->Select(CapsuleIndex(doc_.option), now);
  }
  ApplyView(view_, FrameOf(view_, doc_.crop, doc_.turns), nullptr, now);
  refit_at_ = now.seconds + config::kEditorRefitDelay;
  WantFrames();
}

void Editor::PanCrop(float dx, float dy) {
  const RECT bound = SourceTurned();
  EditorView view = view_;
  view.x += dx;
  view.y += dy;
  const float s = view.scale;
  if ((frame_.left - view.x) / s < bound.left) view.x = frame_.left - s * bound.left;
  if ((frame_.right - view.x) / s > bound.right) view.x = frame_.right - s * bound.right;
  if ((frame_.top - view.y) / s < bound.top) view.y = frame_.top - s * bound.top;
  if ((frame_.bottom - view.y) / s > bound.bottom) view.y = frame_.bottom - s * bound.bottom;
  const TimeBase now = compositor_.Now();
  ApplyView(view, frame_, nullptr, now);
  crop_gesture_until_ = now.seconds + 0.35;
  WantFrames();
}

void Editor::ZoomCrop(float factor, POINT anchor, const TimeBase& now) {
  if (!crop_gesture_) {
    crop_before_ = doc_;
    crop_gesture_ = true;
  }
  const RECT bound = SourceTurned();
  const float least = std::max(frame_.width() / static_cast<float>(std::max(bound.right - bound.left, 1L)),
                               frame_.height() / static_cast<float>(std::max(bound.bottom - bound.top, 1L)));
  const float scale = std::clamp(view_.scale * factor, least, std::max(config::kEditorMaxZoom, least));
  const float ax = static_cast<float>(anchor.x);
  const float ay = static_cast<float>(anchor.y);
  EditorView view{scale, ax - (ax - view_.x) * scale / view_.scale, ay - (ay - view_.y) * scale / view_.scale};
  if ((frame_.left - view.x) / scale < bound.left) view.x = frame_.left - scale * bound.left;
  if ((frame_.right - view.x) / scale > bound.right) view.x = frame_.right - scale * bound.right;
  if ((frame_.top - view.y) / scale < bound.top) view.y = frame_.top - scale * bound.top;
  if ((frame_.bottom - view.y) / scale > bound.bottom) view.y = frame_.bottom - scale * bound.bottom;
  ApplyView(view, frame_, touches_.size() >= 2 ? nullptr : &config::kEditorZoom, now);
  crop_gesture_until_ = now.seconds + 0.35;
  WantFrames();
}

void Editor::CommitCropGesture(const TimeBase& now) {
  if (!crop_gesture_) return;
  crop_gesture_ = false;
  const RectF turned{(frame_.left - view_.x) / view_.scale, (frame_.top - view_.y) / view_.scale, (frame_.right - view_.x) / view_.scale,
                     (frame_.bottom - view_.y) / view_.scale};
  const RECT rounded{std::lround(turned.left), std::lround(turned.top), std::lround(turned.right), std::lround(turned.bottom)};
  const RECT crop = Intersect(TurnRect(rounded, 4 - doc_.turns), sources_[static_cast<size_t>(std::max(active_source_, 0))].rect);
  if (!Empty(crop) && !Same(crop, doc_.crop)) {
    doc_.crop = crop;
    doc_.option = OptionFor(crop, doc_.source);
    if (doc_.option == 0) {
      custom_crop_ = crop;
      custom_source_ = doc_.source;
    }
    Commit(crop_before_, now);
    capsule_->Select(CapsuleIndex(doc_.option), now);
  }
  ApplyView(view_, FrameOf(view_, doc_.crop, doc_.turns), nullptr, now);
}

void Editor::Zoom(float factor, POINT anchor, const TimeBase& now) {
  const float fit = Fit(doc_.crop, doc_.turns, Area()).scale;
  const float scale = std::clamp(view_.scale * factor, fit, std::max(config::kEditorMaxZoom, fit));
  if (std::fabs(scale - view_.scale) < 1e-5f) return;
  const float ax = static_cast<float>(anchor.x);
  const float ay = static_cast<float>(anchor.y);
  EditorView view{scale, ax - (ax - view_.x) * scale / view_.scale, ay - (ay - view_.y) * scale / view_.scale};
  if (scale <= fit * 1.0001f) view = Fit(doc_.crop, doc_.turns, Area());
  ApplyView(view, FrameOf(view, doc_.crop, doc_.turns), &config::kEditorZoom, now);
}

PointF Editor::SnapToRuler(float x, float y) const {
  if (ruler_edge_ == 0) return PointF{x, y};
  const float c = std::cos(ruler_angle_ * kDegrees);
  const float s = std::sin(ruler_angle_ * kDegrees);
  const float dx = x - ruler_center_.x;
  const float dy = y - ruler_center_.y;
  const float u = dx * c + dy * s;
  const float v = static_cast<float>(ruler_edge_) * (static_cast<float>(ruler_thickness_) * 0.5f + ruler_offset_);
  return PointF{ruler_center_.x + u * c - v * s, ruler_center_.y + u * s + v * c};
}

void Editor::BeginStroke(Tool tool, const Contact& contact) {
  const ToolBox& tools = Tools();
  live_ = std::make_shared<Stroke>();
  Stroke& stroke = *live_;
  stroke.tool = tool;
  if (IsInk(tool)) {
    const ToolBox::Ink& ink = tools.inks[static_cast<size_t>(tool)];
    stroke.color = ink.color;
    stroke.opacity = ink.opacity;
    stroke.width = tools.WidthOf(tool, ink.width) * scale_;
    stroke.chisel = tools.chisel;
  } else {
    stroke.width = tools.WidthOf(Tool::kEraser, tools.eraser_width) * scale_;
  }
  stroke.scale = scale_;
  stroke.zoom = view_.scale;
  stroke.mouse = contact.mouse;
  stroke.seed = Random();
  trail_ = StampTrail{};
  ruler_edge_ = 0;
  if (ruler_on_ && IsInk(tool)) {
    if (ruler_angle_ != ruler_goal_) {
      TurnRulerTo(ruler_goal_);
      PlaceRuler();
    }
    const float c = std::cos(ruler_angle_ * kDegrees);
    const float s = std::sin(ruler_angle_ * kDegrees);
    const float v = -(contact.x - ruler_center_.x) * s + (contact.y - ruler_center_.y) * c;
    const float half = static_cast<float>(ruler_thickness_) * 0.5f;
    const float reach = config::kRulerSnap * scale_;
    const float inside = 6.0f * scale_;
    if (v < -half + inside && v > -half - reach) ruler_edge_ = -1;
    if (v > half - inside && v < half + reach) ruler_edge_ = 1;
    ruler_offset_ = stroke.width * view_.scale * 0.5f + 1.5f * scale_;
  }
  canvas_->Begin();
  smoothed_ = SnapToRuler(contact.x, contact.y);
  const PointF plane = ToPlane(smoothed_.x, smoothed_.y);
  if (IsInk(tool)) stroke.tone = canvas_->Tone(plane.x, plane.y, std::max(stroke.width * 2.0f, 16.0f * scale_));
  stroke.points.push_back(InkPoint{plane.x, plane.y, contact.pressure, contact.tilt, contact.azimuth, contact.time});
  drag_ = Drag::kDraw;
  live_pending_ = true;
}

void Editor::AddPoint(const Contact& contact, bool last) {
  if (!live_) return;
  const PointF screen = SnapToRuler(contact.x, contact.y);
  if (last) {
    smoothed_ = screen;
  } else {
    const float k = contact.mouse ? config::kSmoothingMouse : config::kSmoothingPen;
    smoothed_.x += (screen.x - smoothed_.x) * k;
    smoothed_.y += (screen.y - smoothed_.y) * k;
  }
  const PointF plane = ToPlane(smoothed_.x, smoothed_.y);
  double time = contact.time;
  if (!live_->points.empty()) {
    InkPoint& previous = live_->points.back();
    time = std::max(time, previous.time);
    if (std::hypot(plane.x - previous.x, plane.y - previous.y) < 0.3f) {
      if (!last) return;
      previous.pressure = contact.pressure;
      // Lifted where it rested: the rest still counts, at the stroke's end.
      if (time > previous.time + 1e-3) {
        InkPoint lifted = previous;
        lifted.time = time;
        live_->points.push_back(lifted);
      }
      return;
    }
  }
  live_->points.push_back(InkPoint{plane.x, plane.y, contact.pressure, contact.tilt, contact.azimuth, time});
}

void Editor::EndStroke(const Contact& contact, const TimeBase& now) {
  if (!live_ || !canvas_) {
    live_.reset();
    return;
  }
  AddPoint(contact, true);
  const size_t first = LayStamps(*live_, trail_, true);
  if (live_->mouse && (live_->tool == Tool::kPen || live_->tool == Tool::kBrush)) {
    RelayStamps(*live_);
    canvas_->Restroke(*live_);
  } else if (live_->stamps.size() > first) {
    canvas_->Extend(*live_, first);
  }
  canvas_->End();
  const EditDocument before = doc_;
  const bool erased = live_->tool == Tool::kEraser;
  doc_.strokes.push_back(std::move(live_));
  if (erased) CutByEraser();
  live_.reset();
  live_pending_ = false;
  ruler_edge_ = 0;
  Commit(before, now);
  FlushCanvas();
}

// A stroke the eraser just cut through, alone or with the erasers before it, becomes a piece of its own on each side,
// which the object eraser takes one at a time. The pieces draw as the stroke did, so nothing on screen changes.
void Editor::CutByEraser() {
  const size_t last = doc_.strokes.size() - 1;
  const Stroke& eraser = *doc_.strokes[last];
  StrokeList result;
  result.reserve(doc_.strokes.size());
  for (size_t i = 0; i < last; ++i) {
    const Stroke& stroke = *doc_.strokes[i];
    if (IsInk(stroke.tool) && Overlaps(stroke.bounds, eraser.bounds)) {
      std::vector<const Stroke*> erasers;
      for (size_t k = i + 1; k <= last; ++k) {
        if (doc_.strokes[k]->tool == Tool::kEraser) erasers.push_back(doc_.strokes[k].get());
      }
      std::vector<Stroke> pieces = CutApart(stroke, erasers);
      if (!pieces.empty()) {
        const uint32_t family = stroke.family != 0 ? stroke.family : (Random() | 1u);
        for (Stroke& piece : pieces) {
          piece.family = family;
          result.push_back(std::make_shared<const Stroke>(std::move(piece)));
        }
        continue;
      }
    }
    result.push_back(doc_.strokes[i]);
  }
  result.push_back(doc_.strokes[last]);
  doc_.strokes = std::move(result);
}

void Editor::CancelStroke() {
  if (canvas_ && live_) canvas_->Cancel();
  live_.reset();
  live_pending_ = false;
  ruler_edge_ = 0;
  drag_ = Drag::kNone;
  FlushCanvas();
}

void Editor::EraseAlong(PointF from, PointF to) {
  const float reach = Tools().WidthOf(Tool::kEraser, Tools().eraser_width) * scale_ * 0.5f;
  const float length = std::hypot(to.x - from.x, to.y - from.y);
  const int steps = std::max(1, static_cast<int>(std::ceil(length / std::max(reach * 0.5f, 1.0f))));
  RECT dirty{};
  for (int i = 0; i <= steps; ++i) {
    const float t = static_cast<float>(i) / steps;
    const float x = from.x + (to.x - from.x) * t;
    const float y = from.y + (to.y - from.y) * t;
    for (size_t k = doc_.strokes.size(); k-- > 0;) {
      const Stroke& stroke = *doc_.strokes[k];
      if (stroke.tool == Tool::kEraser || !Touches(stroke, x, y, reach)) continue;
      dirty = Union(dirty, stroke.bounds);
      doc_.strokes.erase(doc_.strokes.begin() + static_cast<ptrdiff_t>(k));
    }
  }
  if (!Empty(dirty) && canvas_) {
    canvas_->Redraw(doc_.strokes, dirty);
    FlushCanvas();
  }
}

void Editor::BeginLasso(PointF plane) {
  ClearSelection();
  lasso_path_.push_back(plane);
  drag_ = Drag::kLasso;
}

void Editor::EndLasso(const TimeBase& now) {
  drag_ = Drag::kNone;
  if (lasso_path_.size() < 3) {
    ClearSelection();
    return;
  }
  selection_.clear();
  for (size_t i = 0; i < doc_.strokes.size(); ++i) {
    const Stroke& stroke = *doc_.strokes[i];
    if (!IsInk(stroke.tool) || stroke.points.empty()) continue;
    size_t inside = 0;
    for (const InkPoint& point : stroke.points) {
      if (PointInPolygon(lasso_path_, PointF{point.x, point.y})) ++inside;
    }
    if (static_cast<float>(inside) >= config::kLassoShare * static_cast<float>(stroke.points.size())) selection_.push_back(i);
  }
  if (selection_.empty()) {
    ClearSelection();
    return;
  }
  RenderLasso();
  (void)now;
}

void Editor::ClearSelection() {
  selection_.clear();
  lasso_path_.clear();
  move_delta_ = POINT{};
  if (lasso_) lasso_->SetContent(nullptr);
}

bool Editor::InSelection(PointF plane) const {
  if (lasso_path_.size() < 3) return false;
  return PointInPolygon(lasso_path_, PointF{plane.x - static_cast<float>(move_delta_.x), plane.y - static_cast<float>(move_delta_.y)});
}

RECT Editor::SelectionBounds() const {
  RECT bounds{};
  for (const size_t index : selection_) {
    if (index < doc_.strokes.size()) bounds = Union(bounds, doc_.strokes[index]->bounds);
  }
  return bounds;
}

void Editor::BeginMove(PointF plane) {
  drag_ = Drag::kMove;
  move_from_ = plane;
  move_delta_ = POINT{};
  float_bounds_ = SelectionBounds();
  const int width = float_bounds_.right - float_bounds_.left;
  const int height = float_bounds_.bottom - float_bounds_.top;
  if (width <= 0 || height <= 0 || !canvas_) {
    drag_ = Drag::kNone;
    return;
  }
  // The strokes lift off as one floating picture, and the canvas is drawn without them until they are put down.
  Image floating = Image::Allocate(width, height);
  if (floating) {
    std::fill_n(reinterpret_cast<uint32_t*>(floating.data()), static_cast<size_t>(width) * height, 0u);
    std::vector<float> mask(static_cast<size_t>(width) * height);
    for (const size_t index : selection_) {
      const Stroke& stroke = *doc_.strokes[index];
      std::fill(mask.begin(), mask.end(), 0.0f);
      DrawStroke(stroke, float_bounds_, mask.data(), width);
      PaintStroke(stroke, mask.data(), width, reinterpret_cast<uint32_t*>(floating.data()), width, width, height);
    }
    inside_float_->SetContent(compositor_.CreateSurface(floating, false).Get());
    // Past the crop the strokes show darkened, as the picture under them is.
    const float keep = 1.0f - palette_->outside_scrim;
    uint8_t* bytes = floating.data();
    for (size_t i = 0; i < static_cast<size_t>(width) * height * 4; i += 4) {
      for (size_t c = 0; c < 3; ++c) bytes[i + c] = static_cast<uint8_t>(std::lround(bytes[i + c] * keep));
    }
    outside_float_->SetContent(compositor_.CreateSurface(floating, false).Get());
    for (IDCompositionVisual* visual : {inside_float_.Get(), outside_float_.Get()}) {
      visual->SetOffsetX(static_cast<float>(float_bounds_.left));
      visual->SetOffsetY(static_cast<float>(float_bounds_.top));
    }
  }
  StrokeList rest;
  for (size_t i = 0; i < doc_.strokes.size(); ++i) {
    if (std::find(selection_.begin(), selection_.end(), i) == selection_.end()) rest.push_back(doc_.strokes[i]);
  }
  canvas_->Redraw(rest, float_bounds_);
  FlushCanvas();
}

void Editor::EndMove(const TimeBase& now) {
  drag_ = Drag::kNone;
  inside_float_->SetContent(nullptr);
  outside_float_->SetContent(nullptr);
  if (!canvas_) return;
  const POINT delta = move_delta_;
  move_delta_ = POINT{};
  if (delta.x == 0 && delta.y == 0) {
    canvas_->Redraw(doc_.strokes, float_bounds_);
    FlushCanvas();
    RenderLasso();
    return;
  }
  const EditDocument before = doc_;
  const float fx = static_cast<float>(delta.x);
  const float fy = static_cast<float>(delta.y);
  for (const size_t index : selection_) {
    auto moved = std::make_shared<Stroke>(*doc_.strokes[index]);
    for (InkPoint& point : moved->points) {
      point.x += fx;
      point.y += fy;
    }
    for (Stamp& stamp : moved->stamps) {
      stamp.x += fx;
      stamp.y += fy;
    }
    OffsetRect(&moved->bounds, delta.x, delta.y);
    doc_.strokes[index] = std::move(moved);
  }
  for (PointF& point : lasso_path_) {
    point.x += fx;
    point.y += fy;
  }
  RECT moved_bounds = float_bounds_;
  OffsetRect(&moved_bounds, delta.x, delta.y);
  canvas_->Redraw(doc_.strokes, Union(float_bounds_, moved_bounds));
  FlushCanvas();
  Commit(before, now);
  RenderLasso();
}

void Editor::RenderLasso() {
  if (lasso_path_.empty()) {
    lasso_->SetContent(nullptr);
    return;
  }
  std::vector<PointF> points;
  points.reserve(lasso_path_.size() + 1);
  for (const PointF& plane : lasso_path_) {
    points.push_back(ToScreen(PointF{plane.x + static_cast<float>(move_delta_.x), plane.y + static_cast<float>(move_delta_.y)}));
  }
  const bool closed = !selection_.empty();
  if (closed) points.push_back(points.front());
  float left = points[0].x;
  float top = points[0].y;
  float right = left;
  float bottom = top;
  for (const PointF& point : points) {
    left = std::min(left, point.x);
    top = std::min(top, point.y);
    right = std::max(right, point.x);
    bottom = std::max(bottom, point.y);
  }
  const float pad = 4.0f * scale_;
  const RECT box = Intersect(Outward(RectF{left - pad, top - pad, right + pad, bottom + pad}), RECT{0, 0, size_.cx, size_.cy});
  const int width = box.right - box.left;
  const int height = box.bottom - box.top;
  if (width <= 0 || height <= 0) {
    lasso_->SetContent(nullptr);
    return;
  }
  std::vector<float> line(static_cast<size_t>(width) * height, 0.0f);
  std::vector<float> halo(static_cast<size_t>(width) * height, 0.0f);
  const float dash = 6.0f * scale_;
  const float gap = 4.0f * scale_;
  const float core = std::max(0.8f * scale_, 0.8f);
  const float rim = core + 1.2f * scale_;
  float travelled = 0.0f;
  for (size_t i = 0; i + 1 < points.size(); ++i) {
    const PointF a{points[i].x - box.left, points[i].y - box.top};
    const PointF b{points[i + 1].x - box.left, points[i + 1].y - box.top};
    const float length = std::hypot(b.x - a.x, b.y - a.y);
    const int x0 = std::max(static_cast<int>(std::floor(std::min(a.x, b.x) - rim - 1.0f)), 0);
    const int x1 = std::min(static_cast<int>(std::ceil(std::max(a.x, b.x) + rim + 1.0f)), width);
    const int y0 = std::max(static_cast<int>(std::floor(std::min(a.y, b.y) - rim - 1.0f)), 0);
    const int y1 = std::min(static_cast<int>(std::ceil(std::max(a.y, b.y) + rim + 1.0f)), height);
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        float along = 0.0f;
        const float d = SegmentDistance(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, a.x, a.y, b.x, b.y, &along);
        const size_t at = static_cast<size_t>(y) * width + x;
        halo[at] = std::max(halo[at], std::clamp(rim - d + 0.5f, 0.0f, 1.0f));
        const bool on = std::fmod(travelled + along * length, dash + gap) < dash;
        if (on) line[at] = std::max(line[at], std::clamp(core - d + 0.5f, 0.0f, 1.0f));
      }
    }
    travelled += length;
  }
  Image image = Image::Allocate(width, height);
  if (!image) return;
  const uint32_t ink = palette_->frame;
  const uint32_t shade = palette_->halo;
  auto* pixels = reinterpret_cast<uint32_t*>(image.data());
  for (size_t i = 0; i < line.size(); ++i) {
    const float h = halo[i] * palette_->halo_alpha;
    const float l = line[i];
    const float alpha = l + h * (1.0f - l);
    uint32_t out = static_cast<uint32_t>(ToByte(alpha * 255.0f)) << 24;
    for (int c = 0; c < 3; ++c) {
      const float value = static_cast<float>((ink >> (c * 8)) & 0xFF) * l + static_cast<float>((shade >> (c * 8)) & 0xFF) * h * (1.0f - l);
      out |= static_cast<uint32_t>(ToByte(value)) << (c * 8);
    }
    pixels[i] = out;
  }
  lasso_->SetContent(compositor_.CreateSurface(image, false).Get());
  lasso_->SetOffsetX(static_cast<float>(box.left));
  lasso_->SetOffsetY(static_cast<float>(box.top));
}

void Editor::Recolor(uint32_t color, const TimeBase& now) {
  if (selection_.empty() || !canvas_) return;
  const EditDocument before = doc_;
  for (const size_t index : selection_) {
    auto recolored = std::make_shared<Stroke>(*doc_.strokes[index]);
    recolored->color = color;
    doc_.strokes[index] = std::move(recolored);
  }
  canvas_->Redraw(doc_.strokes, SelectionBounds());
  FlushCanvas();
  Commit(before, now);
}

void Editor::DeleteSelection(const TimeBase& now) {
  if (selection_.empty() || !canvas_) return;
  const EditDocument before = doc_;
  const RECT dirty = SelectionBounds();
  std::vector<size_t> doomed = selection_;
  std::sort(doomed.begin(), doomed.end());
  for (size_t i = doomed.size(); i-- > 0;) doc_.strokes.erase(doc_.strokes.begin() + static_cast<ptrdiff_t>(doomed[i]));
  ClearSelection();
  canvas_->Redraw(doc_.strokes, dirty);
  FlushCanvas();
  Commit(before, now);
}

// AI erase. The AI eraser paints what to clear, round sweeps over the picture kept apart from the markup, with a history
// of its own that undo, redo, and reset act on while it is the tool. Erasing sends the painted part with some of the
// picture around it to the model, and what comes back is laid into the picture under the markup as a patch the document
// keeps, so that undo takes it out again like any other change.

bool Editor::AiEraserMode() const { return Tools().tool == Tool::kAiEraser && (!ai_eraser_undo_.empty() || !ai_eraser_redo_.empty()); }

const AiEraserMask* Editor::LitMask() const { return erasing_ ? &erasing_->mask : &ai_eraser_mask_; }

void Editor::BeginAiEraserSweep(PointF plane) {
  const TimeBase now = compositor_.Now();
  // The model loads while the hand paints, so that the erase starts at once.
  jobs_.PrepareErase(true);
  ai_eraser_undo_.push_back(ai_eraser_mask_);
  if (ai_eraser_undo_.size() > 200) ai_eraser_undo_.erase(ai_eraser_undo_.begin());
  ai_eraser_redo_.clear();
  // Painting again cuts a reveal short, as its light is what the new sweep starts from.
  if (reveal_ != Reveal::kNone) ClearLight();
  const AiEraserMask before = ai_eraser_mask_;
  const bool had_field = field_ != nullptr;
  ai_eraser_live_ = std::make_shared<AiEraserStroke>();
  ai_eraser_live_->radius = Tools().WidthOf(Tool::kAiEraser, Tools().ai_eraser_width) * scale_ * 0.5f;
  ai_eraser_live_->Add(plane);
  ai_eraser_mask_.push_back(ai_eraser_live_);
  drag_ = Drag::kAiEraserPaint;
  if (!erasing_ && EnsureField(&plane)) {
    // A light going out, or one left from before, starts again from what is painted now; the new sweep flares.
    if (had_field && (light_fade_to_ <= 0.0f || before.empty())) {
      field_->Reset(before);
      field_->Settle();
    }
    field_->Add(*ai_eraser_live_, 0, static_cast<float>(now.seconds - light_epoch_));
    light_fade_to_ = 1.0f;
  }
  UpdateChrome(now);
  WantFrames();
}

void Editor::ExtendAiEraserSweep(PointF plane) {
  if (!ai_eraser_live_ || ai_eraser_live_->points.empty()) return;
  const PointF& last = ai_eraser_live_->points.back();
  if (std::hypot(plane.x - last.x, plane.y - last.y) * view_.scale < 1.5f * scale_) return;
  ai_eraser_live_->Add(plane);
  if (field_) field_->Add(*ai_eraser_live_, ai_eraser_live_->points.size() - 2, static_cast<float>(compositor_.Now().seconds - light_epoch_));
}

void Editor::EndAiEraserSweep(const TimeBase& now) {
  ai_eraser_live_.reset();
  drag_ = Drag::kNone;
  if (field_) {
    field_->Settle();
    light_middle_ = field_->Middle();
  }
  UpdateEraseButton(now);
  UpdateChrome(now);
}

void Editor::SetAiEraserMask(AiEraserMask mask, const TimeBase& now) {
  ai_eraser_mask_ = std::move(mask);
  if (!erasing_) {
    if (ai_eraser_mask_.empty()) {
      FadeLight();
    } else {
      ShowLight();
    }
  }
  UpdateEraseButton(now);
  UpdateChrome(now);
}

void Editor::DropAiEraserMask(const TimeBase& now) {
  if (drag_ == Drag::kAiEraserPaint) drag_ = Drag::kNone;
  const bool had = !ai_eraser_mask_.empty() || !ai_eraser_undo_.empty() || !ai_eraser_redo_.empty();
  ai_eraser_live_.reset();
  ai_eraser_mask_.clear();
  ai_eraser_undo_.clear();
  ai_eraser_redo_.clear();
  if (!erasing_ && reveal_ == Reveal::kNone) FadeLight();
  UpdateEraseButton(now);
  if (had) UpdateChrome(now);
}

void Editor::StopErase(const TimeBase& now) {
  if (!erasing_) return;
  jobs_.CancelErase();
  erasing_.reset();
  if (ai_eraser_mask_.empty()) {
    FadeLight();
  } else {
    ShowLight();
  }
  UpdateEraseButton(now);
  UpdateCursor(last_point_);
}

void Editor::UpdateEraseButton(const TimeBase& now) {
  EraseButton state = EraseButton::kHidden;
  // It reads Erasing until the light begins to give way.
  if (erasing_ || reveal_ == Reveal::kFinishing) {
    state = EraseButton::kWorking;
  } else if (!ai_eraser_mask_.empty() && !(ai_eraser_live_ && ai_eraser_mask_.size() == 1)) {
    state = EraseButton::kReady;
  }
  toolbar_->SetErase(state, now);
}

void Editor::StartErase(const TimeBase& now) {
  if (ai_eraser_mask_.empty() || erasing_ || ai_eraser_live_ || !canvas_ || active_source_ < 0) return;
  const Source& source = sources_[static_cast<size_t>(active_source_)];
  if (!source.pixels) return;
  // What is painted past the crop is erased too, as it shows there.
  const RECT painted = Intersect(MaskBounds(ai_eraser_mask_), source.rect);
  if (Empty(painted)) {
    DropAiEraserMask(now);
    return;
  }
  // The model sees the painted part with enough of the picture around it to know what belongs there.
  const LONG longer = std::max(painted.right - painted.left, painted.bottom - painted.top);
  const LONG context = std::max(static_cast<LONG>(config::kEraseMinContext), std::lround(static_cast<float>(longer) * config::kEraseContext));
  RECT rect = Intersect(RECT{painted.left - context, painted.top - context, painted.right + context, painted.bottom + context}, source.rect);
  const auto widen = [](LONG& low, LONG& high, LONG first, LONG last) {
    const LONG least = std::min(static_cast<LONG>(config::kEraseMinSide), last - first);
    const LONG missing = least - (high - low);
    if (missing <= 0) return;
    low -= missing / 2;
    high = low + least;
    if (low < first) {
      high += first - low;
      low = first;
    }
    if (high > last) {
      low -= high - last;
      high = last;
    }
  };
  widen(rect.left, rect.right, source.rect.left, source.rect.right);
  widen(rect.top, rect.bottom, source.rect.top, source.rect.bottom);
  const int width = rect.right - rect.left;
  const int height = rect.bottom - rect.top;
  auto picture = std::make_shared<Image>(CopyRect(*source.pixels, rect.left - source.rect.left, rect.top - source.rect.top, width, height));
  if (!*picture) return;
  const std::vector<float> grown = MaskCoverage(ai_eraser_mask_, rect, static_cast<float>(config::kEraseMaskGrowth), 1.0f);
  std::vector<uint8_t> mask(grown.size());
  for (size_t i = 0; i < grown.size(); ++i) mask[i] = grown[i] >= 0.5f ? 255 : 0;

  static uint64_t tickets = 0;
  auto work = std::make_unique<Erasing>();
  work->ticket = ++tickets;
  work->source = active_source_;
  work->rect = rect;
  work->cover = MaskCoverage(ai_eraser_mask_, rect, static_cast<float>(config::kEraseMaskGrowth), config::kEraseFeather * 2.0f);  work->mask = std::move(ai_eraser_mask_);
  EraseJob job;
  job.ticket = work->ticket;
  job.picture = std::move(picture);
  job.mask = std::move(mask);
  jobs_.Erase(std::move(job));
  erasing_ = std::move(work);
  ai_eraser_mask_.clear();
  ai_eraser_undo_.clear();
  ai_eraser_redo_.clear();
  Trace("editor: AI erase of %dx%d sent", width, height);
  UpdateEraseButton(now);
  UpdateChrome(now);
  UpdateCursor(last_point_);
  WantFrames();
}

void Editor::FinishErase(EditorJobResult& result, const TimeBase& now) {
  const std::unique_ptr<Erasing> work = std::move(erasing_);
  UpdateCursor(last_point_);
  const auto give_up = [&] {
    FadeLight();
    UpdateEraseButton(now);
    UpdateChrome(now);
  };
  const int width = work->rect.right - work->rect.left;
  const int height = work->rect.bottom - work->rect.top;
  Image& pixels = result.pixels;
  if (!pixels || pixels.width() != width || pixels.height() != height || work->source != active_source_ || !canvas_) {
    Trace("editor: the AI erase came back with nothing");
    give_up();
    return;
  }
  // Each pixel takes as much of the erased picture as the model gives it, and all of it where it was painted.
  RECT used{width, height, 0, 0};
  for (int y = 0; y < height; ++y) {
    uint8_t* row = pixels.data() + static_cast<ptrdiff_t>(y) * pixels.stride();
    const float* cover = work->cover.data() + static_cast<size_t>(y) * width;
    for (int x = 0; x < width; ++x) {
      uint8_t& alpha = row[static_cast<ptrdiff_t>(x) * 4 + 3];
      alpha = std::max(alpha, ToByte(cover[x] * 255.0f));
      if (alpha == 0) continue;
      used.left = std::min(used.left, static_cast<LONG>(x));
      used.top = std::min(used.top, static_cast<LONG>(y));
      used.right = std::max(used.right, static_cast<LONG>(x + 1));
      used.bottom = std::max(used.bottom, static_cast<LONG>(y + 1));
    }
  }
  if (Empty(used)) {
    give_up();
    return;
  }
  auto patch = std::make_shared<ErasePatch>();
  patch->source = work->source;
  patch->rect = RECT{work->rect.left + used.left, work->rect.top + used.top, work->rect.left + used.right, work->rect.top + used.bottom};
  patch->pixels = std::make_shared<const Image>(CopyRect(pixels, used.left, used.top, used.right - used.left, used.bottom - used.top));
  if (!*patch->pixels) {
    give_up();
    return;
  }
  const EditDocument previous = doc_;
  doc_.patches.push_back(patch);
  Commit(previous, now);
  // The picture shown stays as it was until the light has given way to the erased one, drawn in its layer meanwhile.
  if (StartReveal(*patch, now)) {
    patch_pending_ = true;
    pending_source_ = work->source;
  } else {
    ApplyPatches(work->source);
  }
  UpdateEraseButton(now);
}

void Editor::ApplyPatches(int index) {
  if (index < 0 || index >= static_cast<int>(sources_.size())) return;
  Source& source = sources_[static_cast<size_t>(index)];
  if (!source.surface || !source.original || !source.pixels) return;
  PatchList wanted;
  for (const auto& patch : doc_.patches) {
    if (patch->source == index) wanted.push_back(patch);
  }
  if (wanted == source.patches) return;
  // Everything past what both lists share changes.
  size_t common = 0;
  while (common < wanted.size() && common < source.patches.size() && wanted[common] == source.patches[common]) ++common;
  RECT dirty{};
  for (size_t i = common; i < wanted.size(); ++i) dirty = Union(dirty, wanted[i]->rect);
  for (size_t i = common; i < source.patches.size(); ++i) dirty = Union(dirty, source.patches[i]->rect);
  dirty = Intersect(dirty, source.rect);
  source.patches = std::move(wanted);
  if (Empty(dirty)) return;
  std::shared_ptr<const Image> composed = ComposePatches(*source.original, *source.pixels, source.patches, POINT{source.rect.left, source.rect.top}, dirty);
  if (!composed) return;
  source.pixels = std::move(composed);
  const Image& pixels = *source.pixels;
  const RECT local{dirty.left - source.rect.left, dirty.top - source.rect.top, dirty.right - source.rect.left, dirty.bottom - source.rect.top};
  for (LONG row = local.top; row < local.bottom; row += kUploadRows) {
    const int count = static_cast<int>(std::min(static_cast<LONG>(kUploadRows), local.bottom - row));
    compositor_.Upload(source.surface.Get(), POINT{local.left, row},
                       PixelView{pixels.data() + static_cast<ptrdiff_t>(row) * pixels.stride() + static_cast<ptrdiff_t>(local.left) * 4,
                                 static_cast<int>(local.right - local.left), count, pixels.stride()});
  }
  if (index == active_source_ && canvas_) {
    canvas_->Rebase(source.pixels, doc_.strokes, dirty);
    FlushCanvas();
    PatchSharp(dirty);
  }
}

void Editor::PrepareLight() {
  if (glow_ || !EraseAvailable()) return;
  glow_ = std::make_unique<AiEraserLight>(compositor_);
  inside_plane_->AddVisual(glow_->visual(), FALSE, nullptr);
  outside_plane_->AddVisual(glow_->outside(), FALSE, nullptr);
  light_epoch_ = compositor_.Now().seconds;
}

bool Editor::EnsureField(const PointF* at) {
  PrepareLight();
  if (!glow_ || !glow_->Ready() || active_source_ < 0 || !sources_[static_cast<size_t>(active_source_)].pixels) return false;
  if (!field_ || FieldStale(at)) MakeField();
  if (field_) WantFrames();
  return field_ != nullptr;
}

// Distances over what shows and well past it, and over what is painted, as fine as the budget allows, reaching past what
// is painted as far as the light shows at this view and as it gets smaller.
void Editor::PlanField(RECT* area, float* k, float* reach) const {
  const RECT source = sources_[static_cast<size_t>(active_source_)].rect;
  const float unit = scale_ / std::min(view_.scale, 1.0f);
  *reach = std::min(config::kLightReach * unit, 600.0f);
  const RECT shown = PlaneShown(view_, 0.0f);
  RECT wanted = Inflate(shown, Longer(shown) / 2);
  const RECT painted = MaskBounds(*LitMask());
  if (!Empty(painted)) wanted = Union(wanted, Inflate(painted, static_cast<LONG>(std::ceil(*reach))));
  *area = Intersect(wanted, source);
  const float cells = static_cast<float>(area->right - area->left) * static_cast<float>(area->bottom - area->top);
  *k = std::min(1.0f, std::sqrt(static_cast<float>(config::kFieldBudget) / std::max(cells, 1.0f)));
}

// What is painted, what shows of it, or a sweep about to begin lies past the field; or the view has come so close that
// its cells show coarse where a field made now would be finer; or it reaches too short a way past what is painted.
bool Editor::FieldStale(const PointF* at) const {
  if (!field_) return true;
  RECT area{};
  float k = 1.0f;
  float reach = 1.0f;
  PlanField(&area, &k, &reach);
  const RECT have = field_->area();
  const RECT source = sources_[static_cast<size_t>(active_source_)].rect;
  if (!Contains(have, Intersect(MaskBounds(*LitMask()), source))) return true;
  if (!Contains(have, Intersect(PlaneShown(view_, 0.0f), area)) && !Empty(Intersect(area, Inflate(MaskBounds(*LitMask()), static_cast<LONG>(reach))))) {
    return true;
  }
  if (at != nullptr) {
    const RECT inner = Inflate(have, -static_cast<LONG>(std::ceil(field_->reach())));
    const bool inside = at->x >= inner.left && at->x < inner.right && at->y >= inner.top && at->y < inner.bottom;
    const bool edge = at->x < source.left + field_->reach() || at->x >= source.right - field_->reach() || at->y < source.top + field_->reach() ||
                      at->y >= source.bottom - field_->reach();
    if (!inside && !edge) return true;
  }
  if (k > field_->k() * 1.4f && view_.scale / field_->k() > 2.2f) return true;
  return field_->reach() < reach * 0.6f;
}

void Editor::MakeField() {
  RECT area{};
  float k = 1.0f;
  float reach = 1.0f;
  PlanField(&area, &k, &reach);
  if (Empty(area)) {
    field_.reset();
    return;
  }
  const float unit = scale_ / std::min(view_.scale, 1.0f);
  const float inner = (3.0f * config::kLightInner + 2.0f * config::kLightEdge) * unit;
  field_ = std::make_unique<MaskField>(area, k, reach, inner, config::kLightFlareSoft * unit, config::kLightFlare);
  field_->Reset(*LitMask());
  field_->Settle();
  light_middle_ = field_->Middle();
  field_checked_ = true;
  const Source& source = sources_[static_cast<size_t>(active_source_)];
  glow_->SetBackdrop(source.pixels, POINT{source.rect.left, source.rect.top}, area);
}

RECT Editor::PlaneShown(const EditorView& view, float degrees) const {
  const float s = std::max(view.scale, 1e-4f);
  const float c = std::cos(degrees * kDegrees);
  const float n = std::sin(degrees * kDegrees);
  float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
  bool first = true;
  const float w = static_cast<float>(size_.cx);
  const float h = static_cast<float>(size_.cy);
  for (const PointF corner : {PointF{0.0f, 0.0f}, PointF{w, 0.0f}, PointF{0.0f, h}, PointF{w, h}}) {
    const float dx = corner.x - turn_pivot_.x;
    const float dy = corner.y - turn_pivot_.y;
    const PointF unturned{turn_pivot_.x + dx * c + dy * n, turn_pivot_.y - dx * n + dy * c};
    const PointF plane = Turn(PointF{(unturned.x - view.x) / s, (unturned.y - view.y) / s}, 4 - doc_.turns);
    left = first ? plane.x : std::min(left, plane.x);
    top = first ? plane.y : std::min(top, plane.y);
    right = first ? plane.x : std::max(right, plane.x);
    bottom = first ? plane.y : std::max(bottom, plane.y);
    first = false;
  }
  return Outward(RectF{left, top, right, bottom});
}

// The plane pixels the light reaches: what is painted with its glow, and while it gives way, as far as its particles fly
// and the whole of what the erase changes. `unit` is plane pixels to a device independent pixel on screen.
RECT Editor::LitBounds(float unit) const {
  if (!field_) return RECT{};
  const float reach = reveal_ != Reveal::kNone ? config::kParticleTravel : config::kLightBloomFar * 4.0f + 4.0f;
  RECT lit = Inflate(field_->painted(), static_cast<LONG>(std::ceil(reach * unit)));
  if (reveal_ != Reveal::kNone) lit = Union(lit, reveal_rect_);
  return lit;
}

// The light's layer covers what of the lit part shows, or will in a moment as the view moves, as finely as it shows
// there, with room to move and to paint further; it is laid again whenever the view outgrows it, and once more, exactly,
// when the view comes to rest.
void Editor::PlaceLight(const TimeBase& now, bool still) {
  const EditorView at_now{s_.ValueAt(now.seconds), x_.ValueAt(now.seconds), y_.ValueAt(now.seconds)};
  const double soon = now.seconds + config::kLightLead;
  const EditorView at_soon{s_.ValueAt(soon), x_.ValueAt(soon), y_.ValueAt(soon)};
  const RECT shown = Union(PlaneShown(at_now, angle_.ValueAt(now.seconds)), PlaneShown(at_soon, angle_.ValueAt(soon)));
  const RECT source = sources_[static_cast<size_t>(active_source_)].rect;
  const float least = std::max(std::min(at_now.scale, at_soon.scale), 1e-3f);
  const RECT lit = LitBounds(scale_ / least);
  const RECT need = Intersect(Intersect(shown, lit), source);
  if (Empty(need)) return;
  const LONG margin = static_cast<LONG>(std::ceil(static_cast<float>(Longer(shown)) * (still ? config::kLightRestMargin : config::kLightMargin)));
  const LONG room = drag_ == Drag::kAiEraserPaint ? static_cast<LONG>(std::ceil(static_cast<float>(Longer(shown)) * config::kLightMargin)) : 0;
  const RECT area = Intersect(Intersect(Inflate(shown, margin), Inflate(lit, room)), source);
  if (Empty(area)) return;
  const float wanted = still ? view_.scale : std::max(at_now.scale, at_soon.scale);
  const float pixels = static_cast<float>(area.right - area.left) * static_cast<float>(area.bottom - area.top);
  const float finest = std::sqrt(static_cast<float>(config::kLightBudget) / std::max(pixels, 1.0f));
  const float needed = std::min(wanted, finest);
  const float laid_k = glow_->placed_k();
  const bool covered = glow_->laid() && Contains(glow_->placed(), need);
  const bool sharp = laid_k >= needed * 0.97f && laid_k <= needed * 1.8f;
  if (covered && sharp && (light_exact_ || !still)) return;
  // Growing, it is laid a little finer than it shows, so that it is laid again less often. At rest its pixels lie on the
  // screen's, so that the view shows them as drawn, with nothing between.
  const bool growing = !still && at_soon.scale > at_now.scale * 1.002f;
  PointF origin{static_cast<float>(area.left), static_cast<float>(area.top)};
  if (still) {
    const float step = 1.0f / std::max(view_.scale, 1e-3f);
    const PointF corner = ToScreen(PointF{origin.x - step, origin.y - step});
    origin = ToPlane(std::round(corner.x), std::round(corner.y));
  }
  glow_->Place(area, std::min(growing ? wanted * 1.15f : wanted, finest), origin);
  light_exact_ = still;
}

void Editor::ShowLight() {
  if (!EnsureField(nullptr)) {
    WantFrames();
    return;
  }
  field_->Reset(*LitMask());
  field_->Settle();
  light_middle_ = field_->Middle();
  light_fade_to_ = LitMask()->empty() ? 0.0f : 1.0f;
  WantFrames();
}

void Editor::FadeLight() {
  light_fade_to_ = 0.0f;
  WantFrames();
}

void Editor::ClearLight() {
  LayErased();
  const bool revealing = reveal_ != Reveal::kNone;
  if (glow_) {
    glow_->Hide();
    glow_->EndReveal();
  }
  field_.reset();
  reveal_ = Reveal::kNone;
  reveal_start_ = -1.0;
  light_fade_ = 0.0f;
  light_fade_to_ = 0.0f;
  light_work_ = 0.0f;
  light_charge_ = 0.0f;
  light_exact_ = false;
  if (revealing) UpdateEraseButton(compositor_.Now());
}

// Each frame the light is drawn anew by the card. Its layer moves with the picture, and is laid again as the view
// needs, and exactly for it once it has come to rest.
void Editor::DrawLight(float dt, const TimeBase& now) {
  if (!glow_) return;
  if (!field_) {
    // Its device came only after the sweeps began.
    if (LitMask()->empty() || !EnsureField(nullptr)) return;
    light_fade_to_ = 1.0f;
  }
  const auto ease = [dt](float seconds) { return 1.0f - std::exp(-dt / seconds); };
  light_fade_ += (light_fade_to_ - light_fade_) * ease(config::kLightFade);
  const bool giving = reveal_ == Reveal::kRunning || reveal_ == Reveal::kSettling;
  const float revealed = giving ? static_cast<float>(now.seconds - reveal_start_) : -1.0f;
  // Given way and its particles gone, nothing moves: the erased picture is laid into the picture itself beneath the
  // layer's copy of it, which then fades from over it.
  if (reveal_ == Reveal::kRunning && revealed >= config::kRevealTime + config::kParticleLife * 1.5f + 0.05f) {
    LayErased();
    reveal_ = Reveal::kSettling;
    settle_start_ = compositor_.Now().seconds;
  }
  const float settled = reveal_ == Reveal::kSettling ? static_cast<float>(now.seconds - settle_start_) / config::kRevealSettle : 0.0f;
  if ((light_fade_to_ <= 0.0f && light_fade_ < 0.01f) || settled >= 1.0f) {
    ClearLight();
    return;
  }
  light_work_ += ((erasing_ || reveal_ != Reveal::kNone ? 1.0f : 0.0f) - light_work_) * ease(config::kLightWork);
  if (erasing_) {
    // Past the transformer the worker says nothing until it is done, so the light creeps on toward full meanwhile.
    const float goal = erasing_->progress >= 0.9f ? std::max(erasing_->progress, std::min(erasing_->shown + dt * 0.15f, 0.98f)) : erasing_->progress;
    erasing_->shown += (goal - erasing_->shown) * ease(config::kChargeEase);
    light_charge_ = erasing_->shown;
  } else if (reveal_ == Reveal::kFinishing) {
    // Done, it takes on the rest of its progress, easing into full, and holds there a moment before it gives way.
    const double since = now.seconds - finish_start_;
    const float x = std::clamp(static_cast<float>(since) / config::kRevealFinish, 0.0f, 1.0f);
    light_charge_ = finish_from_ + (1.0f - finish_from_) * (1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x));
    if (since >= config::kRevealFinish + config::kRevealHold) RunReveal();
  } else if (reveal_ != Reveal::kNone) {
    light_charge_ = 1.0f;
  } else {
    light_charge_ += (0.0f - light_charge_) * ease(config::kLightWork);
  }
  // Its motions run on clocks of their own, which only quicken while it erases, so that nothing jumps as they do.
  light_sheen_ = std::fmod(light_sheen_ + dt / (config::kLightSweep + (config::kLightWorkSweep - config::kLightSweep) * light_work_), 1.0f);
  light_spin_ = std::fmod(light_spin_ + dt * (0.03f + 0.09f * light_work_), 1.0f);
  light_drift_ += dt * (1.0f + 1.5f * light_work_);

  const bool still = now.seconds >= std::max(view_until_, view_moved_at_) + config::kLightSettle && drag_ != Drag::kPanView &&
                     drag_ != Drag::kPanCrop && drag_ != Drag::kCrop && !crop_gesture_ && touches_.size() < 2;
  // Come to rest much closer or farther, a field made for the view takes the place of the one before.
  if (still && !field_checked_ && !erasing_ && reveal_ == Reveal::kNone && drag_ != Drag::kAiEraserPaint) {
    field_checked_ = true;
    if (FieldStale(nullptr)) MakeField();
    if (!field_) return;
  }
  PlaceLight(now, still);
  glow_->Upload(*field_);

  const float shown_scale = std::max(s_.ValueAt(now.seconds), 1e-3f);
  LightFrame frame;
  frame.time = static_cast<float>(now.seconds - light_epoch_);
  frame.charge = light_charge_;
  frame.work = light_work_;
  frame.reveal = reveal_ == Reveal::kRunning || reveal_ == Reveal::kSettling ? static_cast<float>(now.seconds - reveal_start_) : -1.0f;
  frame.shown = 1.0f - std::clamp(settled, 0.0f, 1.0f);
  frame.fade = light_fade_;
  frame.sheen = light_sheen_;
  frame.spin = light_spin_;
  frame.drift = light_drift_;
  frame.screen_k = shown_scale;
  frame.scale = scale_;
  frame.middle = light_middle_;
  frame.up = Turn(PointF{0.0f, -1.0f}, 4 - doc_.turns);
  frame.lit = LitBounds(scale_ / std::min(shown_scale, view_.scale));
  if (!glow_->Draw(frame)) {
    // The card was lost; the light is made again the next time it is wanted.
    Trace("editor: the AI erase's light lost its device");
    inside_plane_->RemoveVisual(glow_->visual());
    outside_plane_->RemoveVisual(glow_->outside());
    glow_.reset();
    field_.reset();
    LayErased();
    reveal_ = Reveal::kNone;
    UpdateEraseButton(compositor_.Now());
    return;
  }
}

void Editor::LayErased() {
  if (!patch_pending_) return;
  patch_pending_ = false;
  ApplyPatches(pending_source_);
}

void Editor::RunReveal() {
  reveal_ = Reveal::kRunning;
  reveal_start_ = compositor_.Now().seconds;
  UpdateEraseButton(compositor_.Now());
  WantFrames();
}

// The light takes on the rest of its progress and holds full; then a front opens within what is painted and spreads out
// with its shape to every edge at once, where the light crumbles into particles of its own colors and the erased
// picture, drawn in the light's layer, comes through behind it. False when there is no light to show it.
bool Editor::StartReveal(const ErasePatch& patch, const TimeBase& now) {
  if (!glow_ || !glow_->Ready() || !field_ || !patch.pixels) {
    FadeLight();
    return false;
  }
  const RECT& rect = patch.rect;
  const int width = rect.right - rect.left;
  const int height = rect.bottom - rect.top;
  const Image& changed = *patch.pixels;
  // How far the change reaches past what is painted, and how much of what is painted it covers.
  float reach = 0.0f;
  float lit = 0.0f;
  const int stride = std::max(1, std::max(width, height) / 256);
  for (int y = 0; y < height; y += stride) {
    const uint8_t* weights = changed.data() + static_cast<ptrdiff_t>(y) * changed.stride();
    for (int x = 0; x < width; x += stride) {
      if (weights[static_cast<ptrdiff_t>(x) * 4 + 3] <= 12) continue;
      const float d = field_->At(PointF{static_cast<float>(rect.left + x) + 0.5f, static_cast<float>(rect.top + y) + 0.5f});
      reach = std::max(reach, d);
      if (d <= 0.0f) lit += static_cast<float>(stride * stride);
    }
  }
  // About one particle to every few pixels on screen of the light, each a grain of it.
  const float screen_area = lit * view_.scale * view_.scale;
  const size_t count = static_cast<size_t>(std::clamp(screen_area / (config::kParticleSpacing * config::kParticleSpacing * scale_ * scale_), 200.0f,
                                                      static_cast<float>(config::kParticleBudget)));
  const auto unit_random = [] { return static_cast<float>(Random() & 0xFFFFFFu) / 16777216.0f; };
  std::vector<LightParticle> particles;
  particles.reserve(count);
  for (size_t tries = 0; particles.size() < count && tries < count * 40; ++tries) {
    const int x = static_cast<int>(unit_random() * static_cast<float>(width));
    const int y = static_cast<int>(unit_random() * static_cast<float>(height));
    if (x >= width || y >= height) continue;
    LightParticle particle{};
    particle.x = static_cast<float>(rect.left + x) + unit_random();
    particle.y = static_cast<float>(rect.top + y) + unit_random();
    if (field_->At(PointF{particle.x, particle.y}) > 0.0f) continue;
    for (float& seed : particle.seed) seed = unit_random();
    particles.push_back(particle);
  }
  // Where markup lies over the change, the picture shown keeps it, as it will over the erased picture once laid in.
  Image erased = CopyRect(changed, 0, 0, width, height);
  if (!erased) {
    FadeLight();
    return false;
  }
  if (canvas_) {
    const CanvasSnapshot snapshot = canvas_->Snapshot();
    const Image& base = *snapshot.base;
    std::vector<uint32_t> shown(static_cast<size_t>(width));
    const int left = rect.left - snapshot.origin.x;
    for (int y = 0; y < height; ++y) {
      const int row = rect.top - snapshot.origin.y + y;
      if (row < 0 || row >= base.height() || left < 0 || left + width > base.width()) continue;
      snapshot.Row(row, left, width, shown.data());
      const auto* under = reinterpret_cast<const uint32_t*>(base.data() + static_cast<ptrdiff_t>(row) * base.stride()) + left;
      uint8_t* out = erased.data() + static_cast<ptrdiff_t>(y) * erased.stride();
      for (int x = 0; x < width; ++x) {
        const uint32_t a = shown[static_cast<size_t>(x)];
        const uint32_t b = under[x];
        for (int channel = 0; channel < 24; channel += 8) {
          if (std::abs(static_cast<int>((a >> channel) & 0xFF) - static_cast<int>((b >> channel) & 0xFF)) > 3) {
            out[static_cast<ptrdiff_t>(x) * 4 + 3] = 0;
            break;
          }
        }
      }
    }
  }
  glow_->BeginReveal(erased, rect, reach, particles);
  reveal_ = Reveal::kFinishing;
  finish_start_ = now.seconds;
  finish_from_ = light_charge_;
  reveal_start_ = -1.0;
  reveal_rect_ = rect;
  light_fade_to_ = 1.0f;
  WantFrames();
  return true;
}

void Editor::ShowRuler(bool show, const TimeBase& now) {
  if (show && phase_ != Phase::kEditing) show = false;
  ruler_on_ = show;
  if (show && ruler_length_ == 0) {
    ruler_length_ = static_cast<int>(std::ceil(std::hypot(static_cast<float>(size_.cx), static_cast<float>(size_.cy)) * 2.0f));
    ruler_thickness_ = static_cast<int>(std::round(config::kRulerWidth * scale_));
    ruler_band_->SetContent(compositor_.CreateSurface(RenderRuler(ruler_length_, ruler_thickness_, scale_), false).Get());
    const Image pivot = RenderRulerPivot(scale_);
    ruler_pivot_size_ = pivot.width();
    ruler_pivot_mark_->SetContent(compositor_.CreateSurface(pivot, false).Get());
  }
  if (show && ruler_stowed_) {
    ruler_stowed_ = false;
    const RectF area = Area();
    ruler_center_ = PointF{(area.left + area.right) * 0.5f, (area.top + area.bottom) * 0.5f};
    ruler_pivot_ = ruler_center_;
    ruler_angle_ = 0.0f;
    ruler_goal_ = 0.0f;
    ruler_label_at_ = 0.0f;
  }
  if (ruler_angle_ != ruler_goal_) TurnRulerTo(ruler_goal_);
  ruler_pivot_until_ = 0.0;
  ruler_pivot_alpha_.Snap(0.0f);
  if (show) PlaceRuler();
  ruler_alpha_.To(compositor_.device(), now, show ? 1.0f : 0.0f, config::kEditorFade);
}

void Editor::PlaceRuler() {
  if (ruler_length_ == 0) return;
  const float c = std::cos(ruler_angle_ * kDegrees);
  const float s = std::sin(ruler_angle_ * kDegrees);
  // The band is laid a whole number of long marks from the middle of the screen, so that it reaches past every edge
  // wherever the ruler goes, and its marks never jump.
  const float period = 10.0f * config::kRulerTick * scale_;
  const float ahead = std::round(((static_cast<float>(size_.cx) * 0.5f - ruler_center_.x) * c + (static_cast<float>(size_.cy) * 0.5f - ruler_center_.y) * s) /
                                 period) * period;
  ruler_center_.x += ahead * c;
  ruler_center_.y += ahead * s;
  ruler_label_at_ -= ahead;
  const float half_l = static_cast<float>(ruler_length_) * 0.5f;
  const float half_t = static_cast<float>(ruler_thickness_) * 0.5f;
  ruler_band_->SetTransform(D2D_MATRIX_3X2_F{c, s, -s, c, ruler_center_.x - (half_l * c - half_t * s), ruler_center_.y - (half_l * s + half_t * c)});
  const float half_p = static_cast<float>(ruler_pivot_size_) * 0.5f;
  ruler_pivot_mark_->SetOffsetX(std::round(ruler_pivot_.x - half_p));
  ruler_pivot_mark_->SetOffsetY(std::round(ruler_pivot_.y - half_p));

  // The angle against the horizontal, to a tenth of a degree.
  float shown = std::fmod(std::fabs(ruler_angle_), 180.0f);
  if (shown > 90.0f) shown = 180.0f - shown;
  const int tenths = static_cast<int>(std::lround(shown * 10.0f));
  if (tenths != ruler_tenths_) {
    ruler_tenths_ = tenths;
    wchar_t text[16];
    swprintf_s(text, L"%d.%d°", tenths / 10, tenths % 10);
    const TextLine label = RenderText(text, static_cast<int>(std::lround(config::kRulerFontSize * scale_)), config::kRulerInk);
    ruler_label_ink_ = InkBounds(label.image);
    ruler_label_->SetContent(compositor_.CreateSurface(label.image, false).Get());
  }
  // Read out beside the pivot, and kept on the screen as long as the ruler crosses it.
  const float margin = config::kRulerLabelMargin * scale_;
  float lo = -1e9f;
  float hi = 1e9f;
  bool crosses = true;
  const auto within = [&](float origin, float direction, float low, float high) {
    if (std::fabs(direction) < 1e-6f) {
      if (origin < low || origin > high) crosses = false;
      return;
    }
    const float a = (low - origin) / direction;
    const float b = (high - origin) / direction;
    lo = std::max(lo, std::min(a, b));
    hi = std::min(hi, std::max(a, b));
  };
  within(ruler_center_.x, c, margin, static_cast<float>(size_.cx) - margin);
  within(ruler_center_.y, s, margin, static_cast<float>(size_.cy) - margin);
  const float at = crosses && lo <= hi ? std::clamp(ruler_label_at_, lo, hi) : ruler_label_at_;
  const RECT& ink = ruler_label_ink_;
  ruler_label_->SetOffsetX(std::round(ruler_center_.x + at * c - static_cast<float>(ink.left + ink.right) * 0.5f));
  ruler_label_->SetOffsetY(std::round(ruler_center_.y + at * s - static_cast<float>(ink.top + ink.bottom) * 0.5f));
}

bool Editor::OnRuler(POINT point) const {
  if (!ruler_on_ || ruler_length_ == 0) return false;
  const float c = std::cos(ruler_angle_ * kDegrees);
  const float s = std::sin(ruler_angle_ * kDegrees);
  const float v = -(static_cast<float>(point.x) - ruler_center_.x) * s + (static_cast<float>(point.y) - ruler_center_.y) * c;
  return std::fabs(v) <= static_cast<float>(ruler_thickness_) * 0.5f;
}

PointF Editor::RulerFoot(POINT point) const {
  const float c = std::cos(ruler_angle_ * kDegrees);
  const float s = std::sin(ruler_angle_ * kDegrees);
  const float u = (static_cast<float>(point.x) - ruler_center_.x) * c + (static_cast<float>(point.y) - ruler_center_.y) * s;
  return PointF{ruler_center_.x + u * c, ruler_center_.y + u * s};
}

void Editor::PivotRuler(PointF pivot, const TimeBase& now) {
  ruler_pivot_ = pivot;
  const float c = std::cos(ruler_angle_ * kDegrees);
  const float s = std::sin(ruler_angle_ * kDegrees);
  const float u = (pivot.x - ruler_center_.x) * c + (pivot.y - ruler_center_.y) * s;
  // The readout goes on the side the ruler runs to the right, or down when it stands upright.
  const float side = (std::fabs(c) > 0.05f ? c : s) >= 0.0f ? 1.0f : -1.0f;
  ruler_label_at_ = u + side * config::kRulerLabelGap * scale_;
  ruler_pivot_alpha_.To(compositor_.device(), now, 1.0f, config::kQuickFade);
  ruler_pivot_until_ = now.seconds + config::kRulerPivotLinger;
  WantFrames();
}

void Editor::TurnRulerTo(float degrees) {
  const float turn = (degrees - ruler_angle_) * kDegrees;
  const float c = std::cos(turn);
  const float s = std::sin(turn);
  const float dx = ruler_center_.x - ruler_pivot_.x;
  const float dy = ruler_center_.y - ruler_pivot_.y;
  ruler_center_ = PointF{ruler_pivot_.x + dx * c - dy * s, ruler_pivot_.y + dx * s + dy * c};
  ruler_angle_ = degrees;
}

void Editor::WheelRuler(POINT point, int delta, bool fine, const TimeBase& now) {
  const float notches = static_cast<float>(delta) / 120.0f;
  if (notches == 0.0f) return;
  const int sign = notches > 0.0f ? 1 : -1;
  const double at = NowSeconds();
  const double gap = at - ruler_wheel_at_;
  const bool spinning = gap < config::kRulerWheelPause && sign == ruler_wheel_sign_;
  if (spinning) {
    const float rate = std::fabs(notches) / static_cast<float>(std::max(gap, 0.004));
    ruler_wheel_rate_ = ruler_wheel_rate_ == 0.0f ? rate : ruler_wheel_rate_ * 0.5f + rate * 0.5f;
  } else {
    ruler_wheel_rate_ = 0.0f;
  }
  ruler_wheel_at_ = at;
  ruler_wheel_sign_ = sign;
  // It turns about the place under the pointer, which holds through a spin as long as the pointer does.
  const bool held = spinning && std::abs(point.x - ruler_wheel_point_.x) <= 2 && std::abs(point.y - ruler_wheel_point_.y) <= 2;
  ruler_wheel_point_ = point;
  PivotRuler(held ? ruler_pivot_ : RulerFoot(point), now);

  float step = config::kRulerFineDegrees;
  if (!fine) {
    const float t = std::clamp((ruler_wheel_rate_ - config::kRulerWheelSlow) / (config::kRulerWheelFast - config::kRulerWheelSlow), 0.0f, 1.0f);
    step = config::kRulerWheelDegrees + (config::kRulerWheelFastDegrees - config::kRulerWheelDegrees) * t * t;
  }
  // The notches add up exactly, and the ruler goes to the nearest whole degree of their sum, or tenth with Shift.
  if (!spinning || fine != ruler_wheel_fine_) ruler_spin_ = ruler_goal_;
  ruler_wheel_fine_ = fine;
  ruler_spin_ -= notches * step;
  const float grain = fine ? config::kRulerFineDegrees : 1.0f;
  const float from = ruler_goal_;
  float goal = std::round(ruler_spin_ / grain) * grain;
  if (!fine) {
    // It stops at the next multiple of 45 degrees on the way, and goes on from it with the next notch.
    const float k = from / 45.0f;
    const float on = std::round(k);
    const bool stopped = std::fabs(k - on) < 1e-4f;
    const float stop = (goal > from ? (stopped ? on + 1.0f : std::ceil(k)) : (stopped ? on - 1.0f : std::floor(k))) * 45.0f;
    if ((goal > from && goal > stop) || (goal < from && goal < stop)) {
      goal = stop;
      ruler_spin_ = stop;
    }
  }
  ruler_goal_ = goal;
  PlaceRuler();
  WantFrames();
}

void Editor::SettleRuler(const TimeBase& now) {
  const float grain = shift_ ? config::kRulerFineDegrees : 1.0f;
  ruler_goal_ = std::round(ruler_angle_ / grain) * grain;
  ruler_pivot_until_ = now.seconds + config::kRulerPivotLinger;
  WantFrames();
}

void Editor::LeverRuler(PointF pointer) {
  const float dx = pointer.x - ruler_pivot_.x;
  const float dy = pointer.y - ruler_pivot_.y;
  if (std::hypot(dx, dy) < config::kRulerLever * scale_) {
    ruler_lever_ = false;
    return;
  }
  // It turns as far as the pointer goes round the pivot, so the farther out the finer.
  const float direction = std::atan2(dy, dx) / kDegrees;
  if (ruler_lever_) {
    float turn = direction - ruler_lever_from_;
    if (turn > 180.0f) turn -= 360.0f;
    if (turn < -180.0f) turn += 360.0f;
    ruler_hand_ += turn;
    float angle = ruler_hand_;
    const float nearest = std::round(angle / 45.0f) * 45.0f;
    if (!shift_ && std::fabs(angle - nearest) < config::kRulerSnapDegrees) angle = nearest;
    ruler_goal_ = angle;
    TurnRulerTo(angle);
    PlaceRuler();
  }
  ruler_lever_from_ = direction;
  ruler_lever_ = true;
}

void Editor::StepRuler(float dt, const TimeBase& now) {
  if (ruler_angle_ != ruler_goal_) {
    float angle = ruler_angle_ + (ruler_goal_ - ruler_angle_) * (1.0f - std::exp(-dt / config::kRulerGlide));
    if (std::fabs(ruler_goal_ - angle) < 0.01f) angle = ruler_goal_;
    TurnRulerTo(angle);
    if (angle == ruler_goal_) {
      // At rest it is brought back within a turn, which changes nothing on screen.
      const float turns = std::round(ruler_angle_ / 360.0f) * 360.0f;
      ruler_angle_ -= turns;
      ruler_goal_ = ruler_angle_;
      ruler_spin_ -= turns;
      ruler_hand_ -= turns;
    }
    PlaceRuler();
  }
  if (ruler_pivot_until_ > 0.0 && now.seconds >= ruler_pivot_until_ && drag_ != Drag::kRulerTurn) {
    ruler_pivot_until_ = 0.0;
    ruler_pivot_alpha_.To(compositor_.device(), now, 0.0f, config::kEditorFade);
  }
}

void Editor::OnKey(UINT key, LPARAM flags) {
  if (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) return;
  const bool down = (flags & kEditorKeyDown) != 0;
  const bool control = (flags & kEditorKeyControl) != 0;
  const bool shift = (flags & kEditorKeyShift) != 0;
  const bool alt = (flags & kEditorKeyAlt) != 0;
  shift_ = shift;
  const Settings settings = CurrentSettings();
  const config::Modifiers held{.shift = shift, .control = control, .alt = alt};
  // A digit's twin on the number pad, and the pad's plus and minus, count as the key; Backspace counts as Delete.
  auto same_key = [&](DWORD wanted) {
    if (wanted == key) return true;
    if (wanted >= '0' && wanted <= '9') return key == VK_NUMPAD0 + (wanted - '0');
    return (wanted == VK_OEM_PLUS && key == VK_ADD) || (wanted == VK_OEM_MINUS && key == VK_SUBTRACT) || (wanted == VK_DELETE && key == VK_BACK);
  };
  auto pressed = [&](config::Hotkey which) {
    const config::Chord& chord = settings.hotkey(which);
    return same_key(chord.key) && chord.modifiers == held;
  };
  if (key == settings.hotkey(config::Hotkey::kPan).key && !control && !alt) {
    space_ = down;
    UpdateCursor(last_point_);
    return;
  }
  if (!down) return;
  const TimeBase now = compositor_.Now();
  const RectF area = Area();
  const POINT middle{std::lround((area.left + area.right) * 0.5f), std::lround((area.top + area.bottom) * 0.5f)};
  // Undo with Shift added redoes, as long as Undo itself takes no Shift.
  config::Chord undo_shifted = settings.hotkey(config::Hotkey::kUndo);
  const bool undo_takes_shift = undo_shifted.modifiers.shift;
  undo_shifted.modifiers.shift = true;
  const bool zoom_in = pressed(config::Hotkey::kZoomIn);
  if (pressed(config::Hotkey::kBack)) {
    if (toolbar_->popover_open()) {
      toolbar_->ClosePopover(now);
    } else if (drag_ == Drag::kDraw) {
      CancelStroke();
      if (GetCapture() == window_) ReleaseCapture();
    } else if (drag_ == Drag::kAiEraserPaint) {
      DropAiEraserMask(now);
      if (GetCapture() == window_) ReleaseCapture();
    } else if (!selection_.empty()) {
      ClearSelection();
    } else if (!ai_eraser_mask_.empty() || erasing_) {
      DropAiEraserMask(now);
      StopErase(now);
    } else if (phase_ == Phase::kChoosing) {
      if (choosing_again_) {
        const EditDocument back = before_choosing_;
        choosing_again_ = false;
        phase_ = Phase::kEditing;
        ApplyDocument(back, now);
        Refit(config::kEditorView, now);
        outside_alpha_.To(compositor_.device(), now, 1.0f, config::kEditorFade);
        line_alpha_.To(compositor_.device(), now, 1.0f, config::kEditorFade);
        handles_alpha_.To(compositor_.device(), now, 1.0f, config::kEditorFade);
        toolbar_->Show(now, 0.0);
      } else {
        Delete(now);
      }
    } else {
      Land(EditorEnd::kKeep, now);
    }
  } else if (pressed(config::Hotkey::kDone)) {
    if (phase_ == Phase::kEditing) Land(EditorEnd::kKeep, now);
  } else if (pressed(config::Hotkey::kUndo)) {
    if (phase_ == Phase::kEditing) Undo(now);
  } else if (pressed(config::Hotkey::kRedo) || (!undo_takes_shift && same_key(undo_shifted.key) && undo_shifted.modifiers == held)) {
    if (phase_ == Phase::kEditing) Redo(now);
  } else if (zoom_in || pressed(config::Hotkey::kZoomOut)) {
    if (phase_ == Phase::kEditing) {
      const float factor = static_cast<float>(zoom_in ? config::kEditorZoomStep : 1.0 / config::kEditorZoomStep);
      if (toolbar_->folded()) {
        ZoomCrop(factor, POINT{std::lround((frame_.left + frame_.right) * 0.5f), std::lround((frame_.top + frame_.bottom) * 0.5f)}, now);
      } else {
        Zoom(factor, middle, now);
      }
    }
  } else if (pressed(config::Hotkey::kFit)) {
    Refit(config::kEditorZoom, now);
  } else if (pressed(config::Hotkey::kDelete)) {
    DeleteSelection(now);
  }
  UpdateCursor(last_point_);
  compositor_.Commit();
}

void Editor::OnWheel(POINT screen, int delta, LPARAM flags) {
  if (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) return;
  const POINT point{screen.x - bounds_.left, screen.y - bounds_.top};
  if (point.x < 0 || point.y < 0 || point.x >= size_.cx || point.y >= size_.cy) return;
  if (chrome_->Contains(point) || toolbar_->Contains(point) || capsule_->Contains(point.x, point.y)) return;
  if (drag_ != Drag::kNone && drag_ != Drag::kPanView) return;
  const TimeBase now = compositor_.Now();
  const bool shift = (flags & kEditorKeyShift) != 0;
  if (OnRuler(point)) {
    WheelRuler(point, delta, shift, now);
    compositor_.Commit();
    return;
  }
  if (phase_ != Phase::kEditing) return;
  // With Shift, the wheel turns the highlighter's chisel, and does nothing for any other tool.
  if (shift) {
    ToolBox& tools = Tools();
    if (!toolbar_->folded() && tools.tool == Tool::kHighlighter) {
      const float angle = std::fmod(tools.chisel - static_cast<float>(delta) / 120.0f * config::kChiselStepDegrees, 180.0f);
      tools.chisel = angle < 0.0f ? angle + 180.0f : angle;
      UpdateCursor(point);
      compositor_.Commit();
    }
    return;
  }
  if ((flags & kEditorWheelHorizontal) != 0) {
    const float amount = static_cast<float>(delta) / 120.0f * -48.0f * scale_;
    if (toolbar_->folded()) {
      if (!crop_gesture_) {
        crop_before_ = doc_;
        crop_gesture_ = true;
      }
      PanCrop(amount, 0.0f);
    } else {
      EditorView view = view_;
      view.x += amount;
      ApplyView(view, FrameOf(view, doc_.crop, doc_.turns), &config::kEditorZoom, now);
    }
    compositor_.Commit();
    return;
  }
  const float factor = static_cast<float>(std::pow(config::kEditorZoomStep, static_cast<double>(delta) / 120.0));
  if (toolbar_->folded()) {
    ZoomCrop(factor, point, now);
  } else {
    Zoom(factor, point, now);
  }
  UpdateCursor(point);
  compositor_.Commit();
}

void Editor::ThumbnailReady() {
  thumbnail_ready_ = true;
  WantFrames();
}

void Editor::AttachWindows(WindowShots& shots) {
  if (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) return;
  const TimeBase now = compositor_.Now();
  bool changed = false;
  for (WindowShot& shot : shots.shots) {
    if (shot.image == nullptr) continue;
    for (size_t i = 1; i < options_.size(); ++i) {
      Option& option = options_[i];
      const bool own = option.kind == RegionKind::kApp || option.kind == RegionKind::kZone || option.kind == RegionKind::kScroll;
      if (!own || option.window != shot.window) continue;
      option.source = AddSource(nullptr, shot.image, shot.rect);
      option.crop = sources_[static_cast<size_t>(option.source)].rect;
      option.glyph = shot.rect;
      changed = true;
      // Still untouched, the window's own picture takes the place of what the screen showed of it.
      if (phase_ == Phase::kEditing && doc_.option == static_cast<int>(i) && doc_.strokes.empty() && doc_.turns == 0 && undo_.empty()) {
        EditDocument target = doc_;
        target.source = option.source;
        target.crop = option.crop;
        ApplyDocument(target, now);
        original_ = doc_;
      }
    }
    window_shots_.push_back(std::move(shot));
  }
  if (changed) BindCapsule(now);
  compositor_.Commit();
}

void Editor::OfferScroll(const ScrollHints& hints) {
  hints_ = hints;
  if (scroll_offered_ || (phase_ != Phase::kEditing && phase_ != Phase::kChoosing)) return;
  int source_option = -1;
  for (size_t i = 1; i < options_.size() && source_option < 0; ++i) {
    if (app_ != nullptr && options_[i].window == app_) source_option = static_cast<int>(i);
  }
  for (size_t i = 1; i < options_.size() && source_option < 0; ++i) {
    const RECT& rect = options_[i].glyph;
    if (options_[i].window == nullptr && std::abs(rect.left - app_rect_.left) <= config::kSameRectTolerance &&
        std::abs(rect.top - app_rect_.top) <= config::kSameRectTolerance && std::abs(rect.right - app_rect_.right) <= config::kSameRectTolerance &&
        std::abs(rect.bottom - app_rect_.bottom) <= config::kSameRectTolerance) {
      source_option = static_cast<int>(i);
    }
  }
  if (source_option < 0) return;
  Option scroll = options_[static_cast<size_t>(source_option)];
  scroll.kind = RegionKind::kScroll;
  scroll.region = -1;
  options_.push_back(scroll);
  scroll_offered_ = true;
  BindCapsule(compositor_.Now());
  compositor_.Commit();
}

void Editor::Land(EditorEnd end, const TimeBase& now) {
  if (phase_ != Phase::kEditing && !(phase_ == Phase::kChoosing && end == EditorEnd::kScroll)) return;
  if (drag_ != Drag::kNone) EndDrag(now);
  if (GetCapture() == window_) ReleaseCapture();
  if (crop_gesture_) CommitCropGesture(now);
  ClearSelection();
  DropAiEraserMask(now);
  StopErase(now);
  jobs_.ReleaseErase(0.0);
  // The card shows the erased picture, which the panel's must match by the time it gets there.
  ClearLight();
  IDCompositionDevice* dc = compositor_.device();

  EditorOutcome outcome;
  outcome.end = end;
  if (end == EditorEnd::kScroll) {
    int index = -1;
    for (size_t i = 1; i < options_.size(); ++i) {
      if (options_[i].kind == RegionKind::kScroll) index = static_cast<int>(i);
    }
    if (index < 0) return;
    const Option& scroll = options_[static_cast<size_t>(index)];
    outcome.region = scroll.region;
    doc_.crop = scroll.crop;
    doc_.turns = 0;
    SetTurns(0);
    if (scroll.source != active_source_ && LoadSource(scroll.source)) {
      MakeCanvas(scroll.source);
      ShowSource(scroll.source, now, false);
    }
    doc_.source = scroll.source;
  } else {
    const Option& option = options_[static_cast<size_t>(doc_.option)];
    const bool edited = !doc_.strokes.empty() || !doc_.patches.empty() || doc_.turns != 0 || doc_.option == 0 || option.source != doc_.source ||
                        !Same(doc_.crop, option.crop);
    if (edited) {
      outcome.document = std::make_shared<EditDocument>(doc_);
      const RECT turned = TurnRect(doc_.crop, doc_.turns);
      outcome.size = SIZE{turned.right - turned.left, turned.bottom - turned.top};
    } else {
      outcome.region = option.region;
    }
  }
  phase_ = Phase::kLanding;
  const EditorLanding landing = host_.EditorLand(*this, outcome);
  const RectF view = outcome.document ? ToRectF(TurnRect(doc_.crop, doc_.turns)) : landing.view;
  const float s = landing.rect.width() / std::max(view.width(), 1.0f);
  ApplyView(EditorView{s, landing.rect.left - s * view.left, landing.rect.top - s * view.top}, landing.rect, &config::kEditorLand, now);
  const float border = std::max(std::round(config::kCardBorder * scale_), 1.0f);
  const float radius = config::kCardRadius * scale_;
  radius_.To(dc, now, radius, config::kEditorLand);
  ApplyInner(Inset(landing.rect, border), radius - border, &config::kEditorLand, now);
  ring_alpha_.To(dc, now, 1.0f, config::kEditorFade);
  line_alpha_.To(dc, now, 0.0f, config::kQuickFade);
  handles_alpha_.To(dc, now, 0.0f, config::kQuickFade);
  outside_alpha_.To(dc, now, 0.0f, config::kEditorFade);
  body_alpha_.To(dc, now, 0.0f, config::kEditorFade, 0.06);
  CancelSharp();
  sharpen_at_ = 0.0;
  refit_at_ = 0.0;
  chrome_->Hide(now);
  toolbar_->Hide(now);
  capsule_->Hide(now);
  ShowRuler(false, now);
  for (Shield& shield : shields_) shield.alpha.To(dc, now, 0.0f, config::kEditorFade);
  arrive_at_ = view_until_;
  outcome_ = outcome;
  thumbnail_ready_ = outcome.document == nullptr;
  if (outcome.document && canvas_) {
    ExportJob job;
    job.version = landing.version;
    job.shot = shot_;
    job.canvas = canvas_->Snapshot();
    job.turns = doc_.turns;
    job.crop = doc_.crop;
    job.thumbnail = ThumbnailSize(RECT{0, 0, outcome.size.cx, outcome.size.cy}, scale_);
    jobs_.Export(std::move(job));
  }
  UpdateCursor(last_point_);
  WantFrames();
}

Image Editor::Snapshot(const RectF& frame) {
  const RECT screen = Intersect(Outward(frame), RECT{0, 0, size_.cx, size_.cy});
  if (!canvas_ || Empty(screen)) return Image();
  return Sharpen(canvas_->Snapshot(), doc_.turns, view_, screen);
}

void Editor::Delete(const TimeBase& now) {
  if (phase_ != Phase::kEditing && phase_ != Phase::kChoosing) return;
  if (drag_ == Drag::kDraw) CancelStroke();
  if (drag_ != Drag::kNone) EndDrag(now);
  if (GetCapture() == window_) ReleaseCapture();
  DropAiEraserMask(now);
  StopErase(now);
  jobs_.ReleaseErase(0.0);
  crop_gesture_ = false;
  ClearSelection();
  IDCompositionDevice* dc = compositor_.device();
  const RectF frame = phase_ == Phase::kChoosing ? PictureOnScreen() : frame_;
  phase_ = Phase::kDeleting;
  CancelSharp();
  sharpen_at_ = 0.0;
  refit_at_ = 0.0;
  chrome_->Hide(now);
  toolbar_->Hide(now);
  capsule_->Hide(now);
  ShowRuler(false, now);

  // The picture as it shows becomes a sprite, which the bin draws in as it does a thumbnail.
  const Image picture = Snapshot(frame);
  const RECT shown = Intersect(Outward(frame), RECT{0, 0, size_.cx, size_.cy});
  bin_ = std::make_unique<RubbishBin>(compositor_, bin_layer_.Get(), scale_);
  bin_->Place(static_cast<float>(size_.cx) * 0.5f, static_cast<float>(size_.cy));
  bin_->Show();
  if (picture) {
    sprite_ = std::make_unique<DragSprite>(compositor_, picture, static_cast<float>(picture.width()) * 0.5f, static_cast<float>(picture.height()) * 0.5f,
                                           scale_, 0.0f, 0.0f);
    sprite_->AddView(bin_layer_.Get(), bounds_, bounds_);
    sprite_height_ = static_cast<float>(picture.height());
    bin_x_.Snap(static_cast<float>(bounds_.left) + static_cast<float>(shown.left + shown.right) * 0.5f);
    bin_y_.Snap(static_cast<float>(bounds_.top) + static_cast<float>(shown.top + shown.bottom) * 0.5f);
    bin_scale_.Snap(1.0f);
    bin_scale_.target = std::min(config::kEditorBinScale * static_cast<float>(size_.cy) / std::max(sprite_height_, 1.0f), 1.0f);
    bin_pull_.Snap(0.0f);
    photo_alpha_.To(dc, now, 0.0f, config::kQuickFade);
  } else {
    photo_alpha_.To(dc, now, 0.0f, config::kEditorFade);
  }
  body_alpha_.To(dc, now, 0.0f, config::kEditorFade, 0.12);
  for (Shield& shield : shields_) shield.alpha.To(dc, now, 0.0f, config::kEditorFade);
  delete_started_ = now.seconds;
  gulped_ = false;
  StepDelete(0.0f);
  UpdateCursor(last_point_);
  WantFrames();
}

void Editor::StepDelete(float dt) {
  const double elapsed = compositor_.Now().seconds - delete_started_;
  const float mouth_x = static_cast<float>(bounds_.left) + bin_->mouth_x();
  const float mouth_y = static_cast<float>(bounds_.top) + bin_->mouth_y();
  if (sprite_) {
    // Drawn toward a point above the bin while it shrinks, and then into it.
    const float hover = config::kEditorBinScale * static_cast<float>(size_.cy) * 0.5f + 34.0f * scale_;
    bin_x_.target = mouth_x;
    bin_y_.target = mouth_y - hover;
    bin_x_.Step(config::kEditorToBin, dt);
    bin_y_.Step(config::kEditorToBin, dt);
    bin_scale_.Step(config::kEditorToBin, dt);
    if (elapsed >= config::kEditorBinPullDelay) {
      bin_pull_.target = 1.0f;
      bin_pull_.Step(config::kBinSwallow, dt);
    }
    if (!gulped_) {
      bin_->Track(POINT{std::lround(bin_->mouth_x()), std::lround(bin_->mouth_y())});
      bin_->Aim(bin_x_.value - static_cast<float>(bounds_.left), bin_y_.value - static_cast<float>(bounds_.top));
    }
    const float pull = std::clamp(bin_pull_.value, 0.0f, 1.0f);
    if (!gulped_ && pull >= config::kBinGulpAt) {
      gulped_ = true;
      bin_->Gulp(true);
    }
    SpritePose pose{};
    pose.x = bin_x_.value;
    pose.y = bin_y_.value;
    pose.scale = bin_scale_.value;
    pose.pull = pull;
    pose.pull_x = mouth_x;
    pose.pull_y = mouth_y;
    pose.opacity = std::clamp((1.0f - pull) / config::kBinHideMargin, 0.0f, 1.0f);
    pose.shadow = 0.75f * std::clamp(static_cast<float>(elapsed) / 0.15f, 0.0f, 1.0f) * std::clamp(1.0f - pull * 3.0f, 0.0f, 1.0f);
    pose.shadow_free = 1.0f;
    sprite_->Render(pose);
  } else if (!gulped_ && elapsed >= 0.2) {
    gulped_ = true;
    bin_->Gulp(true);
  }
  const bool moving = bin_->Frame(dt);
  if (gulped_ && (!sprite_ || bin_pull_.value > 0.99f) && !moving) {
    host_.EditorDeleted(*this);
    sprite_.reset();
    Vanish();
  }
}

void Editor::Vanish() {
  phase_ = Phase::kGone;
  vanish_frames_ = 2;
  WantFrames();
}

void Editor::Abort() {
  if (erasing_) {
    jobs_.CancelErase();
    erasing_.reset();
  }
  jobs_.ReleaseErase(0.0);
  pacer_.Stop();
  if (GetCapture() == window_) ReleaseCapture();
  if (window_ != nullptr) {
    KillTimer(window_, kBeatTimer);
    ShowWindow(window_, SW_HIDE);
  }
  for (Shield& shield : shields_) {
    if (shield.window != nullptr) ShowWindow(shield.window, SW_HIDE);
  }
  phase_ = Phase::kGone;
  vanish_frames_ = 0;
}

void Editor::WantFrames() {
  if (window_ == nullptr || pacer_.running()) return;
  last_frame_ = compositor_.Now().seconds;
  pacer_.Start(window_, 0, FramePacer::Delivery::kPaint);
}

bool Editor::NeedsFrames() const {
  const bool retiring = std::any_of(sharps_.begin(), sharps_.end(), [](const auto& layer) { return layer->gone_at > 0.0; });
  return vanish_frames_ > 0 || covering_frames_ > 0 || live_ != nullptr || crop_gesture_ || refit_at_ > 0.0 || sharpen_at_ > 0.0 || retiring ||
         ruler_angle_ != ruler_goal_ || ruler_pivot_until_ > 0.0 || eraser_grow_ > 1.0f || phase_ == Phase::kDeleting || phase_ == Phase::kLanding ||
         field_ != nullptr || (glow_ && glow_->Building() && !LitMask()->empty());
}

void Editor::OnFrame() {
  const TimeBase now = compositor_.Now();
  const float dt = std::clamp(static_cast<float>(now.seconds - last_frame_), 0.0f, config::kMaxFrameTime);
  last_frame_ = now.seconds;

  if (vanish_frames_ > 0) {
    // The card took the picture's place in the last frame. The panel goes in the next two: first its pixels, then its windows.
    if (vanish_frames_ == 2) {
      root_alpha_.Snap(0.0f);
      for (Shield& shield : shields_) shield.alpha.Snap(0.0f);
    } else {
      KillTimer(window_, kBeatTimer);
      ShowWindow(window_, SW_HIDE);
      for (Shield& shield : shields_) {
        if (shield.window != nullptr) ShowWindow(shield.window, SW_HIDE);
      }
    }
    --vanish_frames_;
    compositor_.Commit();
    if (vanish_frames_ == 0) pacer_.Stop();
    return;
  }
  if (phase_ == Phase::kGone) {
    pacer_.Stop();
    return;
  }

  if (covering_frames_ > 0 && --covering_frames_ == 0) host_.EditorCovering(*this);
  // A brush held still soaks in for as long as it rests, which a point at the same place now and then records.
  if (live_ && drag_ == Drag::kDraw && live_->tool == Tool::kBrush && !live_->points.empty()) {
    const InkPoint& held = live_->points.back();
    const double at = NowSeconds();
    if (at - held.time >= config::kBrushSoakTick) {
      InkPoint still = held;
      still.time = at;
      live_->points.push_back(still);
      live_pending_ = true;
    }
  }
  if (live_ && live_pending_ && canvas_) {
    const size_t first = LayStamps(*live_, trail_, false);
    if (trail_.reshaped) {
      trail_.reshaped = false;
      canvas_->Restroke(*live_);
    } else if (live_->stamps.size() > first) {
      canvas_->Extend(*live_, first);
    }
    live_pending_ = false;
  }
  FollowEraser(dt);
  DrawLight(dt, now);
  if (crop_gesture_ && drag_ != Drag::kPanCrop && touches_.size() < 2 && now.seconds >= crop_gesture_until_) CommitCropGesture(now);
  if (refit_at_ > 0.0 && now.seconds >= refit_at_ && drag_ == Drag::kNone) {
    refit_at_ = 0.0;
    Refit(config::kEditorView, now);
  }
  if (sharpen_at_ > 0.0 && now.seconds >= sharpen_at_) {
    const bool still = drag_ != Drag::kCrop && drag_ != Drag::kPanView && drag_ != Drag::kPanCrop && !crop_gesture_ && touches_.size() < 2;
    if (still) {
      sharpen_at_ = 0.0;
      RequestSharp();
    }
  }
  StepRuler(dt, now);
  RetireSharp(now.seconds);
  if (phase_ == Phase::kDeleting && bin_) StepDelete(dt);
  if (phase_ == Phase::kLanding && now.seconds >= arrive_at_ && thumbnail_ready_) {
    host_.EditorArrived(*this, outcome_);
    phase_ = Phase::kGone;
    vanish_frames_ = 2;
  }
  FlushCanvas();
  compositor_.Commit();
  if (!NeedsFrames()) pacer_.Stop();
}

}  // namespace sstk
