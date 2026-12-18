#include "sstk/overlay/overlay.h"

#include "sstk/base/settings.h"
#include "sstk/capture/screen.h"
#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/core.h"
#include "sstk/config/extension.h"
#include "sstk/config/layout.h"
#include "sstk/overlay/bin.h"
#include "sstk/overlay/capsule.h"
#include "sstk/overlay/card.h"
#include "sstk/overlay/dragdrop.h"
#include "sstk/overlay/sprite.h"
#include "sstk/setup/installer.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <thread>

namespace sstk {

namespace {

constexpr wchar_t kStageClass[] = L"ScreenshotToolkit.Stage";
constexpr wchar_t kSinkClass[] = L"ScreenshotToolkit.Sink";
constexpr float kDegreesToRadians = 3.14159265f / 180.0f;

}  // namespace

// The overlay of one monitor. Two windows work together: a full-monitor, click-through stage that
// holds all visuals, and a small input sink that covers only the interactive shapes.
class Deck {
 public:
  Deck(Overlay& owner, Compositor& compositor, Store& store, HMONITOR monitor, const RECT& bounds);
  ~Deck();
  Deck(const Deck&) = delete;
  Deck& operator=(const Deck&) = delete;

  HMONITOR monitor() const { return monitor_; }
  bool ready() const { return window_ != nullptr; }

  void Flash();
  uint64_t AddShot(std::unique_ptr<CaptureResult> capture);  // Returns the shot's id.
  void Tick();
  bool IsIdle() const;
  void Rest();

  // Whether the front card offers anything to switch to, and moves to its next option if it can.
  bool HasOptions() const;
  void StepRegion(int direction);

  // Scrolling screenshots. The option appears once the shot's scrollable areas are known, and is ready while it is
  // selected. Beginning fills in the request.
  bool OfferScroll(uint64_t shot, ScrollHints& hints);
  bool ScrollReady() const;
  bool BeginScroll(ScrollRequest& request);
  void ScrollUpdated(const ScrollUpdate& update);
  void EndScroll(const ScrollUpdate& update);
  void CancelScroll();

  // The windows of a shot read by themselves. Returns whether the shot is here.
  bool AttachWindows(WindowShots& shots);

  // Offers of scrolling screenshots stand only while their apps still show what was shot: input reaching an app since
  // has it checked on, and what the thumbnail and its selector take is no such input.
  bool WatchesInput() const;
  void Disturb(double when);
  void WithdrawShot(uint64_t shot);
  bool Covers(POINT screen) const;

  // A press on the thumbnail, before it becomes a drag. Calling it off lets the thumbnail go back.
  bool pressing() const { return press_ != Press::kNone; }
  void CancelPress();

  LRESULT HandleSinkMessage(UINT message, WPARAM wparam, LPARAM lparam);

  // While a thumbnail is held by the pointer. Screen positions are in virtual screen coordinates.
  const RECT& bounds() const { return bounds_; }
  float scale() const { return scale_; }
  IDCompositionVisual* drag_layer() const { return drag_layer_.Get(); }
  RECT FreeArea() const;
  void EnsureShown();
  void SetDragActive(bool active, const TimeBase& now);
  void ExtendDwell(double now);
  void TakeBack(std::unique_ptr<Card> card, size_t index, const TimeBase& now);
  void Land(Card* card);
  void PollInsets(const TimeBase& now);

  // The editing panel's card: made for a shot the panel took, laid out at once out of sight, shown where the panel's
  // picture comes to rest, or taken away once it went into the bin.
  Card* CardOf(const std::shared_ptr<Shot>& shot) const { return Find(shot); }
  Card* AdoptShot(std::unique_ptr<CaptureResult> capture, std::shared_ptr<Shot> shot);
  RectF Settle(Card* card);
  void RevealCard(Card* card);
  void RemoveCard(Card* card);
  void ChooseRegion(Card* card, int region);
  void EditorChanged();
  float FlashLevel() const { return flash_alpha_.ValueAt(NowSeconds()); }

  void ShowBin();
  void HideBin();
  void GulpBin();
  void NudgeBin(float impulse) { bin_->Nudge(impulse); }
  bool TrackBin(POINT screen);
  bool BinContains(POINT screen) const;
  void AimBin(float screen_x, float screen_y) { bin_->Aim(screen_x - static_cast<float>(bounds_.left), screen_y - static_cast<float>(bounds_.top)); }
  float BinCloseness() const { return bin_->closeness(); }
  float BinX() const { return static_cast<float>(bounds_.left) + bin_->mouth_x(); }
  float BinY() const { return static_cast<float>(bounds_.top) + bin_->mouth_y(); }
  bool FrameBin(float dt);

  // Whether the overlay's windows show in screenshots, as the settings say.
  void ApplyCaptureVisibility();

 private:
  enum class Press { kNone, kCard, kSwipe };

  float Dip(float value) const { return value * scale_; }
  ComPtr<IDCompositionSurface> FrostFor(const CaptureResult& capture);
  void ApplyInsets(const TaskbarInsets& insets);
  RectF RectForSize(SIZE size) const;
  RectF RectBehind(const Card& card, const RectF& front, int depth) const;
  void Layout(const SpringSpec& front_spec, const TimeBase& now, double delay = 0.0, bool in_flight = false);
  void UpdateSink();
  void Dismiss(size_t index, const TimeBase& now, float velocity);
  void SelectRegion(int index);
  void SubmitSelection(Card& card);
  void BindCapsuleToFront(const TimeBase& now);
  void CheckScrollApps();
  void EndOutcome(const TimeBase& now);
  void ExcludeWhileScrolling(bool exclude);
  int LongMaxRows() const;
  bool Holds(const Card* card) const;
  Card* Find(const std::shared_ptr<Shot>& shot) const;
  void HideSink();
  POINT StagePoint(LPARAM lparam) const;
  Card* front() const { return cards_.empty() ? nullptr : cards_.back().get(); }

  void OnMouseMove(POINT point);
  void OnButtonDown(POINT point);
  void OnButtonUp(POINT point);
  void OnMouseLeave();
  void PassOnWheel(UINT message, WPARAM wparam, LPARAM lparam);
  void LiftFront();
  void OpenFront();
  void PlaceBin();
  void ShowBinHole();

  Overlay& owner_;
  Compositor& compositor_;
  Store& store_;
  HMONITOR monitor_;
  RECT bounds_;
  SIZE size_;
  int stage_width_;
  float scale_ = 1.0f;

  HWND window_ = nullptr;
  HWND sink_ = nullptr;
  POINT sink_origin_{};
  ComPtr<IDCompositionTarget> target_;
  ComPtr<IDCompositionVisual> root_;
  ComPtr<IDCompositionVisual> cards_layer_;
  ComPtr<IDCompositionVisual> capsule_layer_;
  ComPtr<IDCompositionVisual> drag_layer_;
  ComPtr<IDCompositionVisual> bin_layer_;
  ComPtr<IDCompositionVisual> flash_;
  ComPtr<IDCompositionEffectGroup> flash_effect_;
  AnimFloat flash_alpha_;
  std::unique_ptr<Capsule> capsule_;
  std::unique_ptr<RubbishBin> bin_;
  CardShadow card_shadow_;
  ComPtr<IDCompositionRectangleClip> shadow_clip_;

  std::vector<std::unique_ptr<Card>> cards_;  // Oldest first; the back is the front of the deck.
  std::vector<std::unique_ptr<Card>> exiting_;

  TaskbarInsets insets_;
  RectF front_rect_{};
  bool shown_ = false;
  int tick_count_ = 0;
  double last_tick_ = 0.0;
  bool dragging_ = false;
  bool capsule_stale_ = false;
  bool bin_running_ = false;
  bool bin_showing_ = false;
  bool bin_over_ = false;

  // The shot a scrolling screenshot is recording, finishing, or showing the outcome of. Its card may have left the deck
  // meanwhile, lifted, swiped away, or opened, and the screenshot is kept all the same.
  std::shared_ptr<Shot> scroll_shot_;
  bool scroll_excluded_ = false;
  double outcome_until_ = 0.0;
  std::shared_ptr<Shot> open_when_ready_;  // Pressed while its scrolling screenshot was being made.

  // What the input sink was last shaped around, so that an unchanged shape is not set again.
  bool sink_set_ = false;
  RECT sink_card_{};
  RECT sink_capsule_{};

  bool hovering_ = false;
  bool tracking_leave_ = false;
  Press press_ = Press::kNone;
  POINT press_point_{};
  float swipe_velocity_ = 0.0f;
  float swipe_offset_ = 0.0f;
  double swipe_time_ = 0.0;
};

namespace {

LRESULT CALLBACK SinkProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  auto* deck = reinterpret_cast<Deck*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (deck != nullptr) return deck->HandleSinkMessage(message, wparam, lparam);
  return DefWindowProcW(window, message, wparam, lparam);
}

void RegisterClasses() {
  static bool registered = false;
  if (registered) return;
  registered = true;

  WNDCLASSW stage{};
  stage.lpfnWndProc = DefWindowProcW;
  stage.hInstance = GetModuleHandleW(nullptr);
  stage.lpszClassName = kStageClass;
  RegisterClassW(&stage);

  WNDCLASSW sink{};
  sink.lpfnWndProc = SinkProc;
  sink.hInstance = GetModuleHandleW(nullptr);
  sink.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  sink.lpszClassName = kSinkClass;
  RegisterClassW(&sink);
}

void ExcludeFromCapture(HWND window) {
  if (!OverlayVisibleToCapture()) SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE);
}

// Takes a screenshot the way the capture keys do.
void SignalCapture() {
  HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, kTriggerEventName);
  if (event == nullptr) return;
  SetEvent(event);
  CloseHandle(event);
}

}  // namespace

Deck::Deck(Overlay& owner, Compositor& compositor, Store& store, HMONITOR monitor, const RECT& bounds)
    : owner_(owner), compositor_(compositor), store_(store), monitor_(monitor), bounds_(bounds),
      size_{bounds.right - bounds.left, bounds.bottom - bounds.top},
      // A window covering a whole monitor counts as a fullscreen app, and Windows answers by dropping the
      // taskbar below every other window. One pixel short of that, nothing on the desktop changes. The
      // pixel goes unmissed: the screenshot starts out identical to what is under it.
      stage_width_(size_.cx - 1) {
  RegisterClasses();
  const HINSTANCE instance = GetModuleHandleW(nullptr);

  window_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                                WS_EX_LAYERED | WS_EX_TRANSPARENT,
                            kStageClass, L"", WS_POPUP, bounds.left, bounds.top, stage_width_, size_.cy, nullptr, nullptr,
                            instance, nullptr);
  if (window_ == nullptr) return;
  SetLayeredWindowAttributes(window_, 0, 255, LWA_ALPHA);
  ExcludeFromCapture(window_);
  scale_ = static_cast<float>(GetDpiForWindow(window_)) / USER_DEFAULT_SCREEN_DPI;

  sink_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kSinkClass,
                          L"", WS_POPUP, bounds.left, bounds.top, 1, 1, nullptr, nullptr, instance, nullptr);
  SetWindowLongPtrW(sink_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  ExcludeFromCapture(sink_);

  compositor_.device()->CreateTargetForHwnd(window_, TRUE, &target_);
  root_ = compositor_.CreateVisual();
  cards_layer_ = compositor_.CreateVisual();
  capsule_layer_ = compositor_.CreateVisual();
  drag_layer_ = compositor_.CreateVisual();
  bin_layer_ = compositor_.CreateVisual();
  // The capsule sits under the cards, so the flying screenshot uncovers it instead of crossing over it.
  root_->AddVisual(capsule_layer_.Get(), FALSE, nullptr);
  root_->AddVisual(cards_layer_.Get(), FALSE, nullptr);
  root_->AddVisual(drag_layer_.Get(), FALSE, nullptr);
  root_->AddVisual(bin_layer_.Get(), FALSE, nullptr);

  flash_ = compositor_.CreateSolidVisual(0xFF000000u | config::kFlashColor, static_cast<float>(size_.cx), static_cast<float>(size_.cy));
  flash_effect_ = compositor_.CreateEffectGroup();
  flash_->SetEffect(flash_effect_.Get());
  flash_alpha_.Bind(flash_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  flash_alpha_.Snap(0.0f);
  root_->AddVisual(flash_.Get(), FALSE, nullptr);
  target_->SetRoot(root_.Get());

  capsule_ = std::make_unique<Capsule>(compositor_, capsule_layer_.Get(), scale_, size_);
  card_shadow_ = BuildCardShadow(compositor_, scale_);
  shadow_clip_ = compositor_.CreateClip();
}

Deck::~Deck() {
  cards_.clear();
  exiting_.clear();
  capsule_.reset();
  bin_.reset();
  if (target_) target_->SetRoot(nullptr);
  target_.Reset();
  if (sink_ != nullptr) DestroyWindow(sink_);
  if (window_ != nullptr) DestroyWindow(window_);
}

void Deck::Flash() {
  const int strength = std::clamp(static_cast<int>(CurrentSettings().flash), 0, static_cast<int>(std::size(config::kFlashPeaks)) - 1);
  if (config::kFlashPeaks[strength] > 0.0f) {
    flash_alpha_.Pulse(compositor_.device(), compositor_.Now(), config::kFlashPeaks[strength], config::kFlashRise, config::kFlashFall);
  }
  compositor_.Commit();

  // Shown after the commit so that the first composed frame already contains the flash.
  SetWindowPos(window_, owner_.StageAfter(), bounds_.left, bounds_.top, stage_width_, size_.cy,
               SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
  shown_ = true;
}

void Deck::ApplyInsets(const TaskbarInsets& insets) {
  if (insets != insets_) Trace("taskbar insets: %d %d %d %d", insets.left, insets.top, insets.right, insets.bottom);
  insets_ = insets;
  // Shadows pass under the taskbar, as those of ordinary windows do.
  shadow_clip_->SetLeft(static_cast<float>(insets.left));
  shadow_clip_->SetTop(static_cast<float>(insets.top));
  shadow_clip_->SetRight(static_cast<float>(size_.cx - insets.right));
  shadow_clip_->SetBottom(static_cast<float>(size_.cy - insets.bottom));
  if (bin_) {
    PlaceBin();
    if (bin_showing_) ShowBinHole();
  }
}

RectF Deck::RectForSize(SIZE size) const {
  const float width = static_cast<float>(size.cx);
  const float height = static_cast<float>(size.cy);
  const float left = std::round(static_cast<float>(insets_.left) + Dip(config::kEdgeMargin));
  const float bottom = std::round(static_cast<float>(size_.cy - insets_.bottom) - Dip(config::kEdgeMargin));
  return RectF{left, bottom - height, left + width, bottom};
}

RectF Deck::RectBehind(const Card& card, const RectF& front, int depth) const {
  // Each card keeps the shape of its own selection. Only its place in the stack comes from the front card.
  const RectF own = RectForSize(card.DisplaySize());
  const int level = std::min(depth, config::kDeckVisibleBehind + 1);
  const float keep = 1.0f - config::kDeckShrinkPerLevel * level;
  const float width = own.width() * keep;
  const float height = own.height() * keep;
  const float left = own.left + (own.width() - width) * 0.5f;
  const float peek = Dip(config::kDeckPeek) * level;
  // A card taller than the front rises above it rather than hanging below the deck.
  const float top = std::min(front.top - peek, front.bottom - height - peek);
  return RectF{left, top, left + width, top + height};
}

void Deck::Layout(const SpringSpec& front_spec, const TimeBase& now, double delay, bool in_flight) {
  Card* top = front();
  if (top == nullptr) return;

  front_rect_ = RectForSize(top->DisplaySize());
  const int count = static_cast<int>(cards_.size());
  for (int i = count - 1; i >= 0; --i) {
    const int depth = count - 1 - i;
    if (depth == 0) {
      cards_[i]->MoveTo(front_rect_, 0, front_spec, now, delay, in_flight);
    } else {
      cards_[i]->MoveTo(RectBehind(*cards_[i], front_rect_, depth), depth, config::kReflow, now, 0.0, false);
    }
  }

  // The capsule is anchored to the tallest possible card, not the current one, so it does not
  // move under the pointer when the selected region changes the thumbnail's shape. A scrolling
  // screenshot in sight raises that ceiling, as the capsule passes under the cards.
  float tallest = Dip(config::kCardMaxHeight * ThumbnailScale());
  for (int i = std::max(count - 1 - config::kDeckVisibleBehind, 0); i < count; ++i) tallest = std::max(tallest, cards_[i]->long_height());
  const float box_top = static_cast<float>(size_.cy - insets_.bottom) - Dip(config::kEdgeMargin) - tallest;
  const int peeking = std::min(count - 1, config::kDeckVisibleBehind);
  const float capsule_y = std::round(box_top - Dip(config::kDeckPeek) * peeking - Dip(config::kCapsuleGap) - capsule_->height());
  capsule_->MoveTo(front_rect_.left, capsule_y, now);
  UpdateSink();
}

void Deck::HideSink() {
  ShowWindow(sink_, SW_HIDE);
  sink_set_ = false;
}

void Deck::UpdateSink() {
  if (dragging_) return;
  Card* top = front();
  // The editing panel takes every press on its monitor.
  if (top == nullptr || owner_.EditorOver(monitor_)) {
    HideSink();
    return;
  }

  // A scrolling screenshot's thumbnail takes presses as any other does, and passes the wheel on to the app beneath it.
  RECT card{static_cast<LONG>(front_rect_.left), static_cast<LONG>(front_rect_.top),
            static_cast<LONG>(front_rect_.right), static_cast<LONG>(front_rect_.bottom)};
  const RECT shown_capsule = capsule_->visible() ? capsule_->Bounds() : RECT{};
  // A growing scrolling screenshot lays the deck out many times a second, mostly in the same shape.
  if (sink_set_ && EqualRect(&card, &sink_card_) && EqualRect(&shown_capsule, &sink_capsule_)) return;
  sink_set_ = true;
  sink_card_ = card;
  sink_capsule_ = shown_capsule;
  RECT bounding = card;
  HRGN shape = CreateRectRgnIndirect(&bounding);

  if (capsule_->visible()) {
    const RECT capsule = shown_capsule;
    // The gap between the capsule and the card stays interactive, so crossing it keeps hover alive.
    RECT bridge{std::max(card.left, capsule.left), capsule.bottom, std::min(card.right, capsule.right), card.top};
    HRGN extra = CreateRectRgnIndirect(&capsule);
    CombineRgn(shape, shape, extra, RGN_OR);
    SetRectRgn(extra, bridge.left, bridge.top, bridge.right, bridge.bottom);
    CombineRgn(shape, shape, extra, RGN_OR);
    DeleteObject(extra);
    UnionRect(&bounding, &card, &capsule);
  }

  sink_origin_ = POINT{bounding.left, bounding.top};
  OffsetRgn(shape, -bounding.left, -bounding.top);
  SetWindowPos(sink_, owner_.StageAfter(), bounds_.left + bounding.left, bounds_.top + bounding.top,
               bounding.right - bounding.left, bounding.bottom - bounding.top,
               SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
  SetWindowRgn(sink_, shape, FALSE);  // The window takes ownership of the region.
}

void Deck::BindCapsuleToFront(const TimeBase& now) {
  if (dragging_) {
    capsule_stale_ = true;
    return;
  }
  capsule_stale_ = false;
  Card* top = front();
  // An edited picture is changed in the editing panel, not here.
  if (top == nullptr || top->edited() || top->editing) {
    capsule_->Hide(now);
    return;
  }
  // The capsule tells the scrolling screenshot's story until it is over.
  if (top->busy) return;
  top->Wake(store_);
  capsule_->Bind(top->regions(), top->insets(), top->selected(), top->frost(), now);
}

uint64_t Deck::AddShot(std::unique_ptr<CaptureResult> capture) {
  const double started = NowSeconds();
  TimeBase now = compositor_.Now();

  // A card that was paused by hover resumes a full dwell once it stops being the front.
  if (Card* previous = front(); previous != nullptr && hovering_) {
    previous->expiry = std::max(previous->expiry, now.seconds + CurrentSettings().dwell_seconds);
  }
  // A scrolling screenshot's card gives way to the new one.
  if (outcome_until_ != 0.0) {
    EndOutcome(now);
  } else if (scroll_shot_ != nullptr) {
    owner_.FinishScroll();
  }

  auto shot = std::make_shared<Shot>();
  shot->frame = capture->frame;
  shot->local_time = capture->local_time;
  shot->id = owner_.next_shot_id_++;
  store_.Submit(shot, capture->screen.regions.front().rect);

  ApplyInsets(capture->screen.insets);
  auto card = std::make_unique<Card>(compositor_, cards_layer_.Get(), shot, *capture, scale_, FrostFor(*capture),
                                     card_shadow_, shadow_clip_.Get(), now.seconds);
  Card* raw = card.get();
  raw->PlaceFullScreen();
  cards_.push_back(std::move(card));

  // The first frame only needs the full-resolution surface, so it is committed before anything else is prepared.
  // The selector rises in a moment later, so drawing its labels after that frame costs it nothing.
  now = compositor_.Now();
  Layout(config::kFlight, now, config::kFlightHold, true);
  compositor_.Commit();
  const double committed = NowSeconds();

  BindCapsuleToFront(now);
  UpdateSink();
  raw->BuildDerivedAssets(now);
  compositor_.Commit();
  Trace("shot: trigger->commit %.1f ms (ui %.1f ms), derived %.1f ms, options %zu",
        (committed - capture->trigger_time) * 1000.0, (committed - started) * 1000.0, (NowSeconds() - committed) * 1000.0,
        capture->screen.regions.size());
  return shot->id;
}

ComPtr<IDCompositionSurface> Deck::FrostFor(const CaptureResult& capture) {
  const float capsule_full = capsule_->frost_width();
  const float left = static_cast<float>(insets_.left) + Dip(config::kEdgeMargin);
  const float box_top = static_cast<float>(size_.cy - insets_.bottom) - Dip(config::kEdgeMargin) - Dip(config::kCardMaxHeight * ThumbnailScale());
  const float frost_top = box_top - Dip(config::kCapsuleGap) - capsule_->height();
  RECT frost_rect{static_cast<LONG>(left), static_cast<LONG>(frost_top), static_cast<LONG>(left + capsule_full),
                  static_cast<LONG>(frost_top + capsule_->height())};
  RECT monitor_rect{0, 0, size_.cx, size_.cy};
  IntersectRect(&frost_rect, &frost_rect, &monitor_rect);
  ComPtr<IDCompositionSurface> frost;
  if (!IsRectEmpty(&frost_rect) && capture.frame) {
    uint32_t tint = config::kGlassTint;
    uint32_t tint_bgr = (tint & 0xFF) << 16 | (tint & 0xFF00) | (tint >> 16);
    Image frost_pixels = RenderFrost(*capture.frame, frost_rect, config::kFrostDownscale, tint_bgr, config::kGlassTintAlpha);
    frost = compositor_.CreateSurface(frost_pixels, true);
  }
  return frost;
}

Card* Deck::AdoptShot(std::unique_ptr<CaptureResult> capture, std::shared_ptr<Shot> shot) {
  if (!capture || !capture->frame || capture->screen.regions.empty()) return nullptr;
  TimeBase now = compositor_.Now();
  if (Card* previous = front(); previous != nullptr && hovering_) {
    previous->expiry = std::max(previous->expiry, now.seconds + CurrentSettings().dwell_seconds);
  }
  if (outcome_until_ != 0.0) {
    EndOutcome(now);
  } else if (scroll_shot_ != nullptr) {
    owner_.FinishScroll();
  }
  ApplyInsets(capture->screen.insets);
  auto card = std::make_unique<Card>(compositor_, cards_layer_.Get(), std::move(shot), *capture, scale_, FrostFor(*capture), card_shadow_,
                                     shadow_clip_.Get(), now.seconds);
  Card* raw = card.get();
  raw->PlaceFullScreen();
  raw->Conceal();
  raw->BuildDerivedAssets(now);
  cards_.push_back(std::move(card));
  EnsureShown();
  return raw;
}

RectF Deck::Settle(Card* card) {
  const TimeBase now = compositor_.Now();
  Layout(config::kReflow, now);
  const int count = static_cast<int>(cards_.size());
  for (int i = 0; i < count; ++i) {
    if (cards_[i].get() != card) continue;
    const int depth = count - 1 - i;
    const RectF rect = depth == 0 ? front_rect_ : RectBehind(*card, front_rect_, depth);
    card->PlaceAt(rect, depth, now);
    return rect;
  }
  return front_rect_;
}

void Deck::RevealCard(Card* card) {
  if (!Holds(card)) return;
  const TimeBase now = compositor_.Now();
  card->Reveal(now);
  card->expiry = now.seconds + CurrentSettings().dwell_seconds;
  BindCapsuleToFront(now);
  UpdateSink();
}

void Deck::RemoveCard(Card* card) {
  const auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& each) { return each.get() == card; });
  if (found == cards_.end()) return;
  cards_.erase(found);
  const TimeBase now = compositor_.Now();
  BindCapsuleToFront(now);
  Layout(config::kReflow, now);
  if (cards_.empty()) UpdateSink();
}

void Deck::ChooseRegion(Card* card, int region) {
  if (!Holds(card)) return;
  const TimeBase now = compositor_.Now();
  const bool was_edited = card->edited();
  card->ClearEdited(now);
  const bool changed = region >= 0 && region != card->selected() && card->CanSelect(region);
  if (changed) card->Select(region, now);
  // A shot the panel took has not been saved yet, and one edited before is saved as it was edited.
  if (changed || was_edited || card->shot()->requested_version == 0) SubmitSelection(*card);
}

void Deck::EditorChanged() {
  const TimeBase now = compositor_.Now();
  hovering_ = false;
  tracking_leave_ = false;
  capsule_->SetHover(-1, now);
  BindCapsuleToFront(now);
  UpdateSink();
  if (shown_) {
    SetWindowPos(window_, owner_.StageAfter(), bounds_.left, bounds_.top, stage_width_, size_.cy, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOMOVE | SWP_NOSIZE);
  }
}

void Deck::Dismiss(size_t index, const TimeBase& now, float velocity) {
  std::unique_ptr<Card> card = std::move(cards_[index]);
  const bool was_front = index + 1 == cards_.size();
  cards_.erase(cards_.begin() + static_cast<ptrdiff_t>(index));

  card->SlideOut(now, velocity);
  exiting_.push_back(std::move(card));

  if (was_front) {
    BindCapsuleToFront(now);
    if (press_ != Press::kNone) {
      press_ = Press::kNone;
      if (GetCapture() == sink_) ReleaseCapture();
    }
  }
  Layout(config::kReflow, now);
  if (cards_.empty()) UpdateSink();
}

void Deck::SelectRegion(int index) {
  Card* top = front();
  if (top == nullptr || top->busy || index == top->selected() || !top->CanSelect(index)) return;

  // A selection belongs to one screenshot, so the cards behind it stay exactly where they are.
  const TimeBase now = compositor_.Now();
  top->Select(index, now);
  top->expiry = now.seconds + CurrentSettings().dwell_seconds;
  capsule_->Select(index, now);
  front_rect_ = RectForSize(top->DisplaySize());
  top->MoveTo(front_rect_, 0, config::kMorph, now, 0.0, false);
  UpdateSink();
  compositor_.Commit();
  SubmitSelection(*top);
  owner_.SyncHookMode();
}

void Deck::SubmitSelection(Card& card) {
  if (card.edited()) {
    // The edited picture is saved once it is made.
    if (const std::shared_ptr<const LongImage> picture = card.whole(); picture != nullptr) {
      store_.Submit(card.shot(), RECT{0, 0, picture->width(), picture->height()}, picture);
    }
    return;
  }
  const Region& region = card.regions()[card.selected()];
  store_.Submit(card.shot(), region.kind == RegionKind::kLong ? card.long_rect() : region.rect, card.whole());
}

bool Deck::AttachWindows(WindowShots& shots) {
  const auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& card) { return card->capture() == shots.capture; });
  if (found == cards_.end()) return false;
  Card* card = found->get();
  const TimeBase now = compositor_.Now();
  // Shown already, the window's own picture takes the place of the screen's, and becomes the file.
  if (card->AttachWindows(shots.shots, now) && !card->busy) {
    Layout(card == front() ? config::kMorph : config::kReflow, now);
    SubmitSelection(*card);
  }
  compositor_.Commit();
  return true;
}

bool Deck::WatchesInput() const {
  return std::any_of(cards_.begin(), cards_.end(), [](const auto& card) { return card->scroll_open() && !card->busy && !card->disturbed; });
}

void Deck::Disturb(double when) {
  for (auto& card : cards_) {
    if (!card->scroll_open() || card->busy || card->disturbed || card->taken() >= when) continue;
    card->disturbed = true;
    card->next_check = when + config::kScrollGuardSeconds * 0.5;
  }
}

void Deck::WithdrawShot(uint64_t shot) {
  const auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& card) { return card->shot()->id == shot; });
  if (found == cards_.end() || !(*found)->WithdrawScroll() || found->get() != front()) return;
  const TimeBase now = compositor_.Now();
  BindCapsuleToFront(now);
  UpdateSink();
  compositor_.Commit();
}

// An app window that moved or changed size is not as it was shot. One that input has reached is looked at again and
// again, as what the input does may show only a moment later.
void Deck::CheckScrollApps() {
  const double now = NowSeconds();
  bool changed = false;
  for (auto& card : cards_) {
    if (!card->scroll_open() || card->busy) continue;
    if (card->AppChanged()) {
      if (card->WithdrawScroll() && card.get() == front()) changed = true;
      continue;
    }
    if (card->disturbed && now >= card->next_check) {
      card->next_check = now + config::kScrollGuardSeconds;
      owner_.GuardScroll(*card, bounds_);
    }
  }
  if (!changed) return;
  BindCapsuleToFront(compositor_.Now());
  UpdateSink();
}

// The thumbnail and its selector, as the input sink last covered them.
bool Deck::Covers(POINT screen) const {
  if (!sink_set_) return false;
  const POINT point{screen.x - bounds_.left, screen.y - bounds_.top};
  if (PtInRect(&sink_card_, point)) return true;
  if (IsRectEmpty(&sink_capsule_)) return false;
  const RECT bridge{std::max(sink_card_.left, sink_capsule_.left), sink_capsule_.bottom, std::min(sink_card_.right, sink_capsule_.right), sink_card_.top};
  return PtInRect(&sink_capsule_, point) || PtInRect(&bridge, point);
}

void Deck::CancelPress() {
  if (press_ == Press::kNone) return;
  const Press press = press_;
  // The pointer stays with the sink until the button comes up, so that the release reaches nothing else.
  press_ = Press::kNone;
  const TimeBase now = compositor_.Now();
  if (Card* top = front(); top != nullptr) {
    if (press == Press::kSwipe) top->SnapBack(now, 0.0f);
    top->expiry = now.seconds + CurrentSettings().dwell_seconds;
  }
  compositor_.Commit();
}

bool Deck::HasOptions() const {
  const Card* top = front();
  return top != nullptr && !top->edited() && !top->editing && top->regions().size() >= 2;
}

bool Deck::Holds(const Card* card) const {
  return std::any_of(cards_.begin(), cards_.end(), [&](const auto& each) { return each.get() == card; });
}

bool Deck::OfferScroll(uint64_t shot, ScrollHints& hints) {
  const auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& card) { return card->shot()->id == shot; });
  if (found == cards_.end()) return false;
  Card* card = found->get();
  if (card->OfferScroll(std::move(hints)) && card == front() && !card->busy) {
    const TimeBase now = compositor_.Now();
    BindCapsuleToFront(now);
    UpdateSink();
    compositor_.Commit();
  }
  return true;
}

bool Deck::ScrollReady() const {
  const Card* top = front();
  return top != nullptr && !top->busy && !top->floating && !top->edited() && !top->editing && !dragging_ && press_ == Press::kNone &&
         top->regions()[top->selected()].kind == RegionKind::kScroll;
}

bool Deck::BeginScroll(ScrollRequest& request) {
  if (!ScrollReady()) return false;
  Card* top = front();
  request.window = top->app();
  request.monitor = bounds_;
  request.hints = top->scroll_hints();
  request.scale = scale_;

  const TimeBase now = compositor_.Now();
  top->busy = true;
  top->CloseScroll();
  scroll_shot_ = top->shot();
  // Whoever wants the file from now on, to drop it somewhere or to open it, gets the scrolling screenshot.
  store_.Expect(scroll_shot_);
  capsule_->ShowRecording(false, now);
  ExcludeWhileScrolling(true);
  UpdateSink();
  compositor_.Commit();
  return true;
}

void Deck::ScrollUpdated(const ScrollUpdate& update) {
  Card* card = Find(scroll_shot_);
  if (card == nullptr || card != front()) return;
  const TimeBase now = compositor_.Now();
  if (update.locked) {
    if (!card->BeginLong(update, LongMaxRows(), now)) return;
    capsule_->ShowRecording(true, now);
  } else {
    card->DrawLong(update);
  }
  Layout(config::kScrollFollow, now);
  compositor_.Commit();
}

void Deck::EndScroll(const ScrollUpdate& update) {
  ExcludeWhileScrolling(false);
  const std::shared_ptr<Shot> shot = scroll_shot_;
  if (shot == nullptr) return;
  const TimeBase now = compositor_.Now();
  const bool kept = update.outcome != ScrollOutcome::kFailed && update.image != nullptr;
  Card* card = Find(shot);
  // Lifted, the card still takes the image, and shows it should it come back.
  Card* held = card == nullptr ? owner_.HeldCard(shot) : nullptr;
  if (Card* taker = card != nullptr ? card : held; taker != nullptr) {
    if (kept) {
      taker->KeepLong(update);
    } else {
      taker->DropLong(now);
    }
    SubmitSelection(*taker);
  } else if (kept) {
    // The card left while the image was being made, swiped away or opened, and the image is kept all the same.
    store_.Submit(shot, RECT{0, 0, update.image->width(), update.image->height()}, update.image);
  } else {
    store_.Settle(shot);
  }
  if (held != nullptr) held->busy = false;
  if (card == nullptr) {
    scroll_shot_ = nullptr;
    compositor_.Commit();
    return;
  }
  // A press on the thumbnail finished it, and the thumbnail is already wanted, so there is no moment for the outcome.
  if (card == front() && press_ == Press::kNone && capsule_->visible() && open_when_ready_ != shot) {
    capsule_->ShowOutcome(update.outcome, now);
    outcome_until_ = now.seconds + config::kScrollResultSeconds;
    Layout(config::kMorph, now);
  } else {
    // Or a newer shot came to the front while this one was still recording.
    card->busy = false;
    card->expiry = now.seconds + CurrentSettings().dwell_seconds;
    scroll_shot_ = nullptr;
    if (card == front()) BindCapsuleToFront(now);
    Layout(card == front() ? config::kMorph : config::kReflow, now);
  }
  compositor_.Commit();
  if (open_when_ready_ == shot) {
    open_when_ready_ = nullptr;
    if (card == front() && press_ == Press::kNone && !card->busy) OpenFront();
  }
}

// The outcome has had its moment, and the card goes back to being an ordinary screenshot.
void Deck::EndOutcome(const TimeBase& now) {
  outcome_until_ = 0.0;
  if (Card* card = Find(scroll_shot_); card != nullptr) {
    card->busy = false;
    card->expiry = now.seconds + CurrentSettings().dwell_seconds;
  }
  scroll_shot_ = nullptr;
}

// Called off with the screens it was on: whoever waits for the file gets it as it was.
void Deck::CancelScroll() {
  if (scroll_shot_ != nullptr) store_.Settle(scroll_shot_);
  scroll_shot_ = nullptr;
}

Card* Deck::Find(const std::shared_ptr<Shot>& shot) const {
  if (shot == nullptr) return nullptr;
  const auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& card) { return card->shot() == shot; });
  return found != cards_.end() ? found->get() : nullptr;
}

// Screenshots may be set to show the overlay, but a scrolling screenshot must never stitch in its own thumbnail.
void Deck::ExcludeWhileScrolling(bool exclude) {
  scroll_excluded_ = exclude;
  ApplyCaptureVisibility();
}

void Deck::ApplyCaptureVisibility() {
  const DWORD affinity = scroll_excluded_ || !OverlayVisibleToCapture() ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
  SetWindowDisplayAffinity(window_, affinity);
  SetWindowDisplayAffinity(sink_, affinity);
}

int Deck::LongMaxRows() const {
  const float free = static_cast<float>(size_.cy - insets_.top - insets_.bottom);
  const float tallest = std::min(Dip(config::kScrollCardMaxHeight), free * config::kScrollCardMaxShare);
  return static_cast<int>(std::max(tallest, Dip(config::kCardMaxHeight * ThumbnailScale())));
}

void Deck::StepRegion(int direction) {
  Card* top = front();
  if (!HasOptions() || top->floating || top->busy || press_ != Press::kNone) return;
  const int count = static_cast<int>(top->regions().size());
  for (int step = 1; step < count; ++step) {
    const int index = (top->selected() + direction * step + count) % count;
    if (top->CanSelect(index)) {
      SelectRegion(index);
      return;
    }
  }
}

void Deck::Tick() {
  const TimeBase now = compositor_.Now();

  if (outcome_until_ != 0.0 && now.seconds >= outcome_until_) {
    EndOutcome(now);
    BindCapsuleToFront(now);
    UpdateSink();
    owner_.SyncHookMode();
  }
  CheckScrollApps();

  // Checked in place from the back so that dismissing the front cannot invalidate older indices.
  const double elapsed = std::min(now.seconds - last_tick_, 0.25);
  last_tick_ = now.seconds;
  for (size_t i = cards_.size(); i-- > 0;) {
    Card* card = cards_[i].get();
    // Nothing leaves the deck while a thumbnail is held or the editing panel is open.
    if (owner_.drag_held() || owner_.editor_ != nullptr) {
      card->expiry += elapsed;
      continue;
    }
    const bool paused = card->floating || card->busy || (hovering_ && card == front());
    if (!paused && now.seconds >= card->expiry) Dismiss(i, now, 0.0f);
  }

  for (size_t i = 0; i < cards_.size(); ++i) {
    Card* card = cards_[i].get();
    card->Tick(now.seconds, store_);
    // Cards still in sight keep everything, so that dismissing the front card never has to wait for a decode.
    const int depth = static_cast<int>(cards_.size() - 1 - i);
    if (depth > config::kDeckVisibleBehind) card->Hibernate(store_);
  }
  for (auto it = exiting_.begin(); it != exiting_.end();) {
    if ((*it)->FinishedExiting(now.seconds)) {
      it = exiting_.erase(it);
    } else {
      (*it)->Tick(now.seconds, store_);
      ++it;
    }
  }
  capsule_->Tick(now.seconds);

  // A release outside the sink, or a shape change under a still cursor, can end hover without a leave message.
  if (hovering_ && press_ == Press::kNone) {
    POINT cursor{};
    GetCursorPos(&cursor);
    if (WindowFromPoint(cursor) != sink_) OnMouseLeave();
  }

  if (!cards_.empty()) PollInsets(now);
  compositor_.Commit();
}

void Deck::PollInsets(const TimeBase& now) {
  // An auto-hiding taskbar can slide in at any moment, and thumbnails must stay clear of it.
  if (++tick_count_ % config::kTaskbarPollTicks != 0) return;
  const TaskbarInsets insets = QueryTaskbarInsets(monitor_);
  if (insets != insets_) {
    ApplyInsets(insets);
    Layout(config::kReflow, now);
  }
}

RECT Deck::FreeArea() const {
  return RECT{bounds_.left + insets_.left, bounds_.top + insets_.top, bounds_.right - insets_.right, bounds_.bottom - insets_.bottom};
}

void Deck::EnsureShown() {
  if (shown_) return;
  SetWindowPos(window_, owner_.StageAfter(), bounds_.left, bounds_.top, stage_width_, size_.cy,
               SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
  shown_ = true;
}

void Deck::SetDragActive(bool active, const TimeBase& now) {
  if (active == dragging_) return;
  dragging_ = active;
  if (active) {
    hovering_ = false;
    tracking_leave_ = false;
    capsule_->SetHover(-1, now);
    HideSink();
    return;
  }
  last_tick_ = now.seconds;
  bin_over_ = false;
  bin_showing_ = false;
  if (capsule_stale_) BindCapsuleToFront(now);
  UpdateSink();
}

void Deck::ExtendDwell(double now) {
  for (auto& card : cards_) {
    const double remaining = card->expiry - now;
    if (remaining < CurrentSettings().dwell_seconds) card->expiry = now + std::min(remaining + config::kDropDwellBonus, CurrentSettings().dwell_seconds);
  }
}

void Deck::TakeBack(std::unique_ptr<Card> card, size_t index, const TimeBase& now) {
  card->expiry = now.seconds + CurrentSettings().dwell_seconds;
  cards_.insert(cards_.begin() + static_cast<ptrdiff_t>(std::min(index, cards_.size())), std::move(card));
  Layout(config::kReflow, now);
}

void Deck::Land(Card* card) {
  card->floating = false;
  card->Attach();
  auto found = std::find_if(cards_.begin(), cards_.end(), [&](const auto& entry) { return entry.get() == card; });
  if (found == cards_.end()) return;
  for (++found; found != cards_.end(); ++found) (*found)->Raise();
}

void Deck::PlaceBin() {
  bin_->Place(static_cast<float>(insets_.left + size_.cx - insets_.right) * 0.5f, static_cast<float>(size_.cy - insets_.bottom));
}

// During a drag the sink covers the bin's hot zone, so that the application behind it can't receive the drop.
void Deck::ShowBinHole() {
  const RECT zone = bin_->HotZone();
  sink_set_ = false;
  SetWindowRgn(sink_, nullptr, FALSE);
  SetWindowPos(sink_, HWND_TOPMOST, bounds_.left + zone.left, bounds_.top + zone.top, zone.right - zone.left,
               zone.bottom - zone.top, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
}

void Deck::ShowBin() {
  EnsureShown();
  if (!bin_) bin_ = std::make_unique<RubbishBin>(compositor_, bin_layer_.Get(), scale_);
  const TaskbarInsets insets = QueryTaskbarInsets(monitor_);
  if (insets != insets_) {
    ApplyInsets(insets);
    Layout(config::kReflow, compositor_.Now());
  }
  PlaceBin();
  bin_->Show();
  bin_running_ = true;
  bin_showing_ = true;
  bin_over_ = false;
  ShowBinHole();
}

void Deck::HideBin() {
  if (!bin_) return;
  bin_->Hide();
  bin_showing_ = false;
  bin_over_ = false;
  HideSink();
}

void Deck::GulpBin() {
  if (bin_) bin_->Gulp(!dragging_);
}

bool Deck::TrackBin(POINT screen) {
  const bool over = bin_->Track(POINT{screen.x - bounds_.left, screen.y - bounds_.top});
  if (over != bin_over_) {
    bin_over_ = over;
    ShowBinHole();
  }
  return over;
}

bool Deck::BinContains(POINT screen) const {
  return bin_ && bin_->Contains(POINT{screen.x - bounds_.left, screen.y - bounds_.top});
}

bool Deck::FrameBin(float dt) {
  if (!bin_running_) return false;
  bin_running_ = bin_->Frame(dt);
  return bin_running_;
}

bool Deck::IsIdle() const {
  return cards_.empty() && exiting_.empty() && NowSeconds() >= flash_alpha_.end_time();
}

void Deck::Rest() {
  if (!shown_) return;
  shown_ = false;
  outcome_until_ = 0.0;
  capsule_->Clear();
  if (bin_) bin_->Reset();
  bin_running_ = false;
  compositor_.Commit();
  HideSink();
  ShowWindow(window_, SW_HIDE);
  hovering_ = false;
  tracking_leave_ = false;
}

// The thumbnail lies over the app being scrolled, and a wheel turned over it is meant for the app.
void Deck::PassOnWheel(UINT message, WPARAM wparam, LPARAM lparam) {
  const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
  for (HWND under = GetWindow(sink_, GW_HWNDNEXT); under != nullptr; under = GetWindow(under, GW_HWNDNEXT)) {
    RECT rect;
    if (under == window_ || !IsWindowVisible(under) || (GetWindowLongPtrW(under, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0 || !GetWindowRect(under, &rect) || PtInRect(&rect, point) == FALSE) continue;
    BOOL cloaked = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(under, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) continue;
    HWND target = under;
    for (;;) {
      POINT inside = point;
      ScreenToClient(target, &inside);
      HWND child = ChildWindowFromPointEx(target, inside, CWP_SKIPINVISIBLE | CWP_SKIPTRANSPARENT);
      if (child == nullptr || child == target) break;
      target = child;
    }
    PostMessageW(target, message, wparam, lparam);
    return;
  }
}

POINT Deck::StagePoint(LPARAM lparam) const {
  return POINT{GET_X_LPARAM(lparam) + sink_origin_.x, GET_Y_LPARAM(lparam) + sink_origin_.y};
}

void Deck::OnMouseMove(POINT point) {
  if (!tracking_leave_) {
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, sink_, 0};
    TrackMouseEvent(&track);
    tracking_leave_ = true;
  }
  hovering_ = true;
  const TimeBase now = compositor_.Now();

  // A press that finished a scrolling screenshot acts on the thumbnail at once, while the image is still being made.
  if (press_ == Press::kCard) {
    const int dx = point.x - press_point_.x;
    const int dy = point.y - press_point_.y;
    const int slop = static_cast<int>(Dip(config::kPressSlop));
    if (std::abs(dx) > slop || std::abs(dy) > slop) {
      // Left is dismissal; every other direction is a file drag toward another application.
      if (dx < 0 && std::abs(dx) > std::abs(dy)) {
        press_ = Press::kSwipe;
        swipe_velocity_ = 0.0f;
        swipe_offset_ = 0.0f;
        swipe_time_ = now.seconds;
      } else {
        LiftFront();
        return;
      }
    }
  }

  if (press_ == Press::kSwipe) {
    Card* top = front();
    if (top == nullptr) return;
    float offset = static_cast<float>(point.x - press_point_.x);
    if (offset > 0.0f) offset *= config::kRubberBand;
    const float elapsed = static_cast<float>(now.seconds - swipe_time_);
    if (elapsed > 0.001f) {
      // Smoothed so that one irregular sample does not decide whether a flick dismisses.
      swipe_velocity_ = swipe_velocity_ * 0.6f + (offset - swipe_offset_) / elapsed * 0.4f;
      swipe_offset_ = offset;
      swipe_time_ = now.seconds;
    }
    const float travel = std::max(front_rect_.right + Dip(config::kExitOvershoot), 1.0f);
    top->SetSwipe(offset, std::clamp(-offset / travel, 0.0f, 1.0f));
    compositor_.Commit();
    return;
  }

  if (press_ == Press::kNone) {
    const bool over_recording = capsule_->recording() && capsule_->Contains(point.x, point.y);
    capsule_->SetHover(capsule_->recording() ? (over_recording ? 0 : -1) : capsule_->HitTest(point.x, point.y), now);
    compositor_.Commit();
  }
}

void Deck::OnButtonDown(POINT point) {
  Card* top = front();
  if (top == nullptr || top->floating) return;
  const bool on_card = point.x >= front_rect_.left && point.x < front_rect_.right && point.y >= front_rect_.top &&
                       point.y < front_rect_.bottom;
  if (top->busy && capsule_->recording()) {
    // While recording, the capsule is one button that finishes. A press on the thumbnail finishes as well, and stays a
    // press on the thumbnail, for whatever it turns out to be.
    if (capsule_->Contains(point.x, point.y)) {
      owner_.FinishScroll();
    } else if (on_card) {
      owner_.FinishScroll();
      SetCapture(sink_);
      press_point_ = point;
      press_ = Press::kCard;
      owner_.SyncHookMode();
    }
    return;
  }
  if (top->busy) {
    // Showing the outcome is only showing it.
    const TimeBase now = compositor_.Now();
    EndOutcome(now);
    BindCapsuleToFront(now);
    UpdateSink();
    owner_.SyncHookMode();
    compositor_.Commit();
  }
  const int segment = capsule_->HitTest(point.x, point.y);
  Trace("sink: down at %ld,%ld segment %d", point.x, point.y, segment);
  if (segment >= 0) {
    // Pressing the scrolling option again starts the scrolling screenshot it offers.
    if (segment == top->selected() && top->regions()[segment].kind == RegionKind::kScroll) {
      owner_.StartScroll(*this);
      return;
    }
    // Switching is reversible and costs nothing, so it happens on press rather than making the user wait for release.
    SelectRegion(segment);
    return;
  }
  if (!on_card) return;
  SetCapture(sink_);
  press_point_ = point;
  press_ = Press::kCard;
  // From here the cancel key and button call the press off, as they do a drag.
  owner_.SyncHookMode();
}

void Deck::OnButtonUp(POINT point) {
  const Press press = press_;
  Trace("sink: up at %ld,%ld press %d", point.x, point.y, static_cast<int>(press));
  press_ = Press::kNone;
  if (GetCapture() == sink_) ReleaseCapture();

  switch (press) {
    case Press::kCard:
      OpenFront();
      break;
    case Press::kSwipe: {
      Card* top = front();
      if (top == nullptr) break;
      const TimeBase now = compositor_.Now();
      const bool far_enough = -swipe_offset_ > front_rect_.width() * config::kSwipeDismissFraction;
      const bool flicked = swipe_velocity_ < -Dip(config::kSwipeDismissVelocity);
      if (far_enough || flicked) {
        Dismiss(cards_.size() - 1, now, swipe_velocity_);
      } else {
        top->SnapBack(now, swipe_velocity_);
        top->expiry = now.seconds + CurrentSettings().dwell_seconds;
      }
      compositor_.Commit();
      break;
    }
    case Press::kNone:
      break;
  }
  owner_.SyncHookMode();
}

void Deck::OnMouseLeave() {
  tracking_leave_ = false;
  if (press_ != Press::kNone || dragging_) return;
  hovering_ = false;
  const TimeBase now = compositor_.Now();
  if (Card* top = front(); top != nullptr) top->expiry = now.seconds + CurrentSettings().dwell_seconds;
  capsule_->SetHover(-1, now);
  compositor_.Commit();
}

// The thumbnail opens out into the editing panel, unless Settings send a click to the viewer. Should the panel not open,
// it goes at once, and the viewer opens the file once it is saved, as a scrolling screenshot may not be yet.
void Deck::OpenFront() {
  Card* top = front();
  if (top == nullptr) return;
  // A scrolling screenshot still being made opens once it is.
  if (top->busy) {
    open_when_ready_ = top->shot();
    return;
  }
  const bool editor = CurrentSettings().thumbnail_click == config::ClickAction::kEditor;
  if (editor && !top->floating && owner_.OpenEditor(*this, *top)) return;
  const std::shared_ptr<Shot> shot = top->shot();
  const TimeBase now = compositor_.Now();
  Dismiss(cards_.size() - 1, now, 0.0f);
  compositor_.Commit();
  // The click makes this process eligible to pass the foreground on, which the viewer needs to come to the front.
  AllowSetForegroundWindow(ASFW_ANY);
  store_.OpenWhenSaved(shot);
}

void Deck::LiftFront() {
  press_ = Press::kNone;
  // A scrolling screenshot still being made is lifted as drawn so far.
  if (Card* top = front(); top != nullptr) top->FreezeView();
  if (front() == nullptr || front()->thumbnail() == nullptr) {
    if (GetCapture() == sink_) ReleaseCapture();
    return;
  }

  // The capture stays until the drag thread's loop takes it over.
  const TimeBase now = compositor_.Now();
  const size_t index = cards_.size() - 1;
  std::unique_ptr<Card> card = std::move(cards_.back());
  cards_.pop_back();
  capsule_->Hide(now);
  capsule_stale_ = true;

  const POINT press{bounds_.left + press_point_.x, bounds_.top + press_point_.y};
  owner_.BeginDrag(*this, std::move(card), index, press, now);
  Layout(config::kReflow, now);
  compositor_.Commit();
}

// One thumbnail from lift until it lands, vanishes, or enters the bin. Stepped per frame, as the pointer
// decides the next value. The card is off screen meanwhile, and its sprite is drawn where the card was.
class DragSession {
 public:
  DragSession(Overlay& overlay, Compositor& compositor, Store& store, Deck& deck, std::unique_ptr<Card> card, size_t index,
              POINT press, uint64_t id, const TimeBase& now);

  uint64_t id() const { return id_; }
  const std::shared_ptr<Shot>& shot() const { return shot_; }
  Card* card() const { return card_.get(); }
  bool over_bin() const { return over_bin_; }
  void SetAccepts(bool accepts) { accepts_ = accepts; }

  // Returns whether the screenshot left the deck for good.
  bool Finish(const FileDragOutcome& outcome, const TimeBase& now);

  // Returns false once there is nothing more to show.
  bool Frame(const TimeBase& now);

 private:
  enum class Phase { kHeld, kVanishing, kSwallowed, kReturning, kDone };

  void StepHeld(float dt);
  void StepVanishing(float dt);
  void StepSwallowed(float dt);
  void StepReturning(float dt);
  void EnsureViews();
  bool TrackBin(POINT cursor);
  void Render();

  struct Monitor {
    HMONITOR handle;
    RECT bounds;
    bool viewed;
  };

  Overlay& overlay_;
  Store& store_;
  Deck& deck_;
  std::unique_ptr<Card> card_;
  Card* landing_card_ = nullptr;
  std::shared_ptr<Shot> shot_;
  size_t index_;
  uint64_t id_;
  std::unique_ptr<DragSprite> sprite_;
  std::vector<Monitor> monitors_;
  Deck* bin_deck_ = nullptr;

  Phase phase_ = Phase::kHeld;
  double last_time_;
  float dip_;
  float thumb_width_;
  float thumb_height_;
  float grab_x_;
  float grab_y_;
  bool accepts_ = false;
  bool over_bin_ = false;
  bool gulped_ = false;
  bool inside_ = false;
  POINT last_cursor_{};
  float pointer_vx_ = 0.0f;
  float pointer_vy_ = 0.0f;
  float pull_x_ = 0.0f;
  float pull_y_ = 0.0f;

  SpringValue x_, y_, catch_x_, catch_y_, scale_, tilt_, lift_, pull_, badge_, vanish_, opacity_;
};

DragSession::DragSession(Overlay& overlay, Compositor& compositor, Store& store, Deck& deck, std::unique_ptr<Card> card, size_t index,
                         POINT press, uint64_t id, const TimeBase& now)
    : overlay_(overlay), store_(store), deck_(deck), card_(std::move(card)), shot_(card_->shot()), index_(index), id_(id),
      last_time_(now.seconds), dip_(deck.scale()) {
  const RECT& bounds = deck.bounds();
  const Image& thumbnail = *card_->thumbnail();
  const RectF from = card_->RectAt(now.seconds);
  const float start_scale = from.width() / static_cast<float>(thumbnail.width());
  thumb_width_ = static_cast<float>(thumbnail.width());
  thumb_height_ = static_cast<float>(thumbnail.height());
  grab_x_ = (static_cast<float>(press.x - bounds.left) - from.left) / start_scale;
  grab_y_ = (static_cast<float>(press.y - bounds.top) - from.top) / start_scale;
  sprite_ = std::make_unique<DragSprite>(compositor, thumbnail, grab_x_, grab_y_, dip_);
  card_->Detach();

  EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR handle, HDC, LPRECT rect, LPARAM context) -> BOOL {
    reinterpret_cast<std::vector<Monitor>*>(context)->push_back(Monitor{handle, *rect, false});
    return TRUE;
  }, reinterpret_cast<LPARAM>(&monitors_));

  GetCursorPos(&last_cursor_);
  // The pointer is already past the press threshold, so the image closes that gap over a few frames.
  x_.Snap(static_cast<float>(press.x));
  y_.Snap(static_cast<float>(press.y));
  catch_x_.Snap(static_cast<float>(press.x - last_cursor_.x));
  catch_y_.Snap(static_cast<float>(press.y - last_cursor_.y));
  catch_x_.target = 0.0f;
  catch_y_.target = 0.0f;
  scale_.Snap(start_scale);
  lift_.Snap(0.0f);
  lift_.target = 1.0f;
  opacity_.Snap(1.0f);
}

void DragSession::EnsureViews() {
  const float reach = (sprite_->reach() + 24.0f * dip_) * std::max(scale_.value, 1.0f);
  const RECT area{static_cast<LONG>(x_.value - reach), static_cast<LONG>(y_.value - reach), static_cast<LONG>(x_.value + reach),
                  static_cast<LONG>(y_.value + reach)};
  for (Monitor& monitor : monitors_) {
    RECT overlap;
    if (monitor.viewed || !IntersectRect(&overlap, &area, &monitor.bounds)) continue;
    Deck* deck = overlay_.DeckFor(monitor.handle);
    if (deck == nullptr) continue;
    deck->EnsureShown();
    sprite_->AddView(deck->drag_layer(), deck->bounds(), deck->FreeArea());
    monitor.viewed = true;
  }
}

bool DragSession::TrackBin(POINT cursor) {
  Deck* deck = overlay_.DeckFor(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST));
  if (deck != nullptr && deck != bin_deck_) {
    if (bin_deck_ != nullptr) bin_deck_->HideBin();
    deck->ShowBin();
    bin_deck_ = deck;
  }
  if (bin_deck_ == nullptr) return false;
  const bool over = bin_deck_->TrackBin(cursor);
  pull_x_ = bin_deck_->BinX();
  pull_y_ = bin_deck_->BinY();
  return over;
}

void DragSession::StepHeld(float dt) {
  POINT cursor;
  GetCursorPos(&cursor);
  if (dt > 0.0f) {
    const float blend = 1.0f - std::exp(-dt / config::kDragSpeedSmoothing);
    pointer_vx_ += (static_cast<float>(cursor.x - last_cursor_.x) / dt - pointer_vx_) * blend;
    pointer_vy_ += (static_cast<float>(cursor.y - last_cursor_.y) / dt - pointer_vy_) * blend;
    last_cursor_ = cursor;
  }

  const bool was_over = over_bin_;
  over_bin_ = TrackBin(cursor);

  catch_x_.Step(config::kDragCatchUp, dt);
  catch_y_.Step(config::kDragCatchUp, dt);
  x_.value = static_cast<float>(cursor.x) + catch_x_.value;
  y_.value = static_cast<float>(cursor.y) + catch_y_.value;

  scale_.target = config::kDragScale;
  scale_.Step(config::kDragLift, dt);
  lift_.Step(config::kDragLift, dt);

  const float tilt_limit = config::kDragTiltMaxDegrees;
  tilt_.target = std::clamp(pointer_vx_ / dip_ * config::kDragTiltPerSpeed, -tilt_limit, tilt_limit);
  tilt_.Step(config::kDragTilt, dt);

  // The card stays on the pointer throughout, and only this one value draws it in and lets it out. Coming close, the
  // pull is already felt. Crossing the edge starts it moving at once, faster the faster the pointer came.
  if (bin_deck_ != nullptr) {
    bin_deck_->AimBin(x_.value + (thumb_width_ * 0.5f - grab_x_) * scale_.value, y_.value + (thumb_height_ * 0.5f - grab_y_) * scale_.value);
    const float felt = std::max(bin_deck_->BinCloseness() - config::kBinMagnetFrom, 0.0f) / (1.0f - config::kBinMagnetFrom);
    pull_.target = over_bin_ ? 1.0f : config::kBinMagnetPull * felt * std::sqrt(felt);
  }
  if (over_bin_ != was_over) {
    const float speed = std::sqrt(pointer_vx_ * pointer_vx_ + pointer_vy_ * pointer_vy_) / dip_;
    const float kick = std::min(config::kBinPullKick + speed * config::kBinPullKickPerSpeed, config::kBinPullKickMax);
    pull_.velocity += over_bin_ ? kick : -kick;
  }
  pull_.Step(config::kBinPull, dt);

  const bool inside = pull_.value > config::kBinInsideAt;
  if (inside != inside_) {
    inside_ = inside;
    if (bin_deck_ != nullptr) bin_deck_->NudgeBin(inside ? config::kBinInsideImpulse : config::kBinOutsideImpulse);
  }

  badge_.target = accepts_ && !over_bin_ && pull_.value < config::kBinMagnetPull * 1.5f ? 1.0f : 0.0f;
  badge_.Step(badge_.target > 0.0f ? config::kDropBadgeIn : config::kDropBadgeOut, dt);
}

void DragSession::StepVanishing(float dt) {
  const float decay = std::exp(-dt * config::kDropDriftDecay);
  pointer_vx_ *= decay;
  pointer_vy_ *= decay;
  x_.value += pointer_vx_ * dt;
  y_.value += pointer_vy_ * dt;

  tilt_.target = 0.0f;
  tilt_.Step(config::kDragTilt, dt);
  vanish_.Step(config::kDropVanish, dt);
  badge_.Step(config::kDropBadgeOut, dt);
  opacity_.value = std::clamp(1.0f - vanish_.value, 0.0f, 1.0f);
  if (vanish_.value > 0.985f) phase_ = Phase::kDone;
}

void DragSession::StepSwallowed(float dt) {
  if (bin_deck_ != nullptr) {
    pull_x_ = bin_deck_->BinX();
    pull_y_ = bin_deck_->BinY();
  }
  pull_.Step(config::kBinSwallow, dt);
  tilt_.Step(config::kBinSwallow, dt);
  if (!gulped_ && pull_.value >= config::kBinGulpAt) {
    gulped_ = true;
    if (bin_deck_ != nullptr) bin_deck_->GulpBin();
  }
  if (pull_.value > 0.99f) phase_ = Phase::kDone;
}

void DragSession::StepReturning(float dt) {
  // Read every frame: a shot taken during the flight can change where this card belongs.
  const RECT& bounds = deck_.bounds();
  const RectF home = landing_card_->target_rect();
  const float home_scale = home.width() / thumb_width_;
  x_.target = static_cast<float>(bounds.left) + home.left + grab_x_ * home_scale;
  y_.target = static_cast<float>(bounds.top) + home.top + grab_y_ * home_scale;
  scale_.target = home_scale;
  opacity_.target = landing_card_->resting_opacity();

  x_.Step(config::kFlyHome, dt);
  y_.Step(config::kFlyHome, dt);
  scale_.Step(config::kFlyHome, dt);
  opacity_.Step(config::kFade, dt);
  tilt_.target = 0.0f;
  tilt_.Step(config::kDragTilt, dt);
  pull_.target = 0.0f;
  pull_.Step(config::kBinPull, dt);
  badge_.target = 0.0f;
  badge_.Step(config::kDropBadgeOut, dt);

  const float dx = x_.value - x_.target;
  const float dy = y_.value - y_.target;
  const float distance = std::sqrt(dx * dx + dy * dy);
  lift_.target = std::min(distance / (config::kDragLandingZone * dip_), 1.0f);
  lift_.Step(config::kFade, dt);

  const bool arrived = distance < 0.3f && std::fabs(x_.velocity) + std::fabs(y_.velocity) < 8.0f &&
                       std::fabs(scale_.value - scale_.target) < 0.0012f && std::fabs(tilt_.value) < 0.02f &&
                       pull_.value < 0.002f;
  if (arrived) {
    deck_.Land(landing_card_);
    phase_ = Phase::kDone;
  }
}

void DragSession::Render() {
  const float shadow_base = config::kDragShadowRest + (1.0f - config::kDragShadowRest) * std::clamp(lift_.value, 0.0f, 1.0f);
  const float vanish = std::clamp(vanish_.value, 0.0f, 1.0f);

  SpritePose pose{};
  pose.x = x_.value;
  pose.y = y_.value;
  pose.scale = scale_.value * (1.0f - config::kDropVanishShrink * vanish);
  pose.angle = tilt_.value * kDegreesToRadians;
  pose.pull = std::max(pull_.value, 0.0f);
  pose.pull_x = pull_x_;
  pose.pull_y = pull_y_;
  // Fully inside the bin it stays out of sight until drawn back out.
  pose.opacity = std::clamp(opacity_.value, 0.0f, 1.0f) * std::clamp((1.0f - pull_.value) / config::kBinHideMargin, 0.0f, 1.0f);
  // The shadow keeps the card's flat shape, so it is gone before the bending shows against it.
  pose.shadow = shadow_base * std::clamp(1.0f - (pose.pull - config::kBinMagnetPull) * config::kBinShadowFade, 0.0f, 1.0f) *
                std::clamp(1.0f - vanish * config::kDropShadowFade, 0.0f, 1.0f);
  pose.shadow_free = lift_.value;
  pose.shadow_drop = std::clamp(lift_.value, 0.0f, 1.0f) * config::kDragShadowDrop * dip_;
  pose.badge = badge_.value * (1.0f + config::kDropBadgeGrow * vanish);
  sprite_->Render(pose);
}

bool DragSession::Frame(const TimeBase& now) {
  const float dt = std::clamp(static_cast<float>(now.seconds - last_time_), 0.0f, config::kMaxFrameTime);
  last_time_ = now.seconds;
  switch (phase_) {
    case Phase::kHeld: StepHeld(dt); break;
    case Phase::kVanishing: StepVanishing(dt); break;
    case Phase::kSwallowed: StepSwallowed(dt); break;
    case Phase::kReturning: StepReturning(dt); break;
    case Phase::kDone: break;
  }
  if (phase_ == Phase::kDone) return false;
  EnsureViews();
  Render();
  return true;
}

bool DragSession::Finish(const FileDragOutcome& outcome, const TimeBase& now) {
  const bool dropped = outcome.effect != DROPEFFECT_NONE;
  const bool into_bin = !dropped && !outcome.cancelled && bin_deck_ != nullptr && bin_deck_->BinContains(outcome.release);
  Trace("drag: released dropped %d bin %d cancelled %d", dropped, into_bin, outcome.cancelled);

  if (into_bin) {
    phase_ = Phase::kSwallowed;
    pull_.target = 1.0f;
    tilt_.target = 0.0f;
    badge_.Snap(0.0f);
    if (store_.Discard(shot_)) PostMessageW(overlay_.controller_, kMsgClearClipboard, 0, 0);
    return true;
  }

  if (bin_deck_ != nullptr) bin_deck_->HideBin();
  if (dropped) {
    phase_ = Phase::kVanishing;
    vanish_.target = 1.0f;
    return true;
  }

  phase_ = Phase::kReturning;
  x_.velocity = pointer_vx_;
  y_.velocity = pointer_vy_;
  landing_card_ = card_.get();
  landing_card_->floating = true;
  deck_.TakeBack(std::move(card_), index_, now);
  return false;
}

LRESULT Deck::HandleSinkMessage(UINT message, WPARAM wparam, LPARAM lparam) {
  if (dragging_ && message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) return 0;
  switch (message) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
      OnMouseMove(StagePoint(lparam));
      return 0;
    case WM_LBUTTONDOWN:
      OnButtonDown(StagePoint(lparam));
      return 0;
    case WM_LBUTTONUP:
      OnButtonUp(StagePoint(lparam));
      return 0;
    case WM_MOUSEWHEEL:
      if (capsule_->recording()) PassOnWheel(message, wparam, lparam);
      return 0;
    case WM_CAPTURECHANGED:
      Trace("sink: capture changed, press %d", static_cast<int>(press_));
      if (press_ == Press::kSwipe) {
        press_ = Press::kNone;
        if (Card* top = front(); top != nullptr) {
          top->SnapBack(compositor_.Now(), 0.0f);
          compositor_.Commit();
        }
      } else if (press_ != Press::kNone && reinterpret_cast<HWND>(lparam) != sink_) {
        press_ = Press::kNone;
      }
      return 0;
    case WM_MOUSELEAVE:
      OnMouseLeave();
      return 0;
    default:
      return DefWindowProcW(sink_, message, wparam, lparam);
  }
}

Overlay::Overlay(HWND controller, Compositor& compositor, Store& store)
    : controller_(controller), compositor_(compositor), store_(store) {}

Overlay::~Overlay() {
  CloseEditor();
  CancelDrags();
  CancelScroll();
  guard_.reset();
  detector_.reset();
  file_drag_.reset();
  decks_.clear();
  jobs_.reset();
}

Deck* Overlay::DeckFor(HMONITOR monitor) {
  for (auto& deck : decks_) {
    if (deck->monitor() == monitor) return deck.get();
  }
  MONITORINFO info{sizeof(info)};
  if (!GetMonitorInfoW(monitor, &info)) return nullptr;
  auto deck = std::make_unique<Deck>(*this, compositor_, store_, monitor, info.rcMonitor);
  if (!deck->ready()) return nullptr;
  if (session_) deck->SetDragActive(true, compositor_.Now());
  decks_.push_back(std::move(deck));
  return decks_.back().get();
}

void Overlay::Warmup() {
  POINT cursor{};
  GetCursorPos(&cursor);
  DeckFor(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST));
  compositor_.Commit();
}

void Overlay::EnsureTicking() {
  active_ = true;
  if (ticking_) return;
  ticking_ = true;
  SetTimer(controller_, kTickTimer, config::kTickIntervalMs, nullptr);
}

void Overlay::OnFlash(HMONITOR monitor) {
  if (!compositor_.IsHealthy()) {
    // DWM restarted underneath us: every composition object is gone, so start over.
    CloseEditor();
    CancelDrags();
    CancelScroll();
    decks_.clear();
    compositor_.Shutdown();
    compositor_.Initialize();
  }
  if (Deck* deck = DeckFor(monitor); deck != nullptr) {
    deck->Flash();
    EnsureTicking();
  }
}

void Overlay::OnCaptured(std::unique_ptr<CaptureResult> capture) {
  if (!capture->frame || capture->screen.regions.empty()) return;
  // The panel's keys open it with the shot, unless a thumbnail is in the air or a scrolling screenshot is running.
  if (capture->edit && !editor_ && !session_ && !recorder_) {
    OpenEditorFromCapture(std::move(capture));
    return;
  }
  if (Deck* deck = DeckFor(capture->screen.monitor); deck != nullptr) {
    const HWND app = capture->screen.app;
    const RECT bounds = capture->screen.bounds;
    const uint64_t shot = deck->AddShot(std::move(capture));
    // Looked for after the shot is on screen, so that a slow app never delays it.
    if (app != nullptr && CurrentSettings().offer_scrolling) {
      if (!detector_) detector_ = std::make_unique<ScrollDetector>(controller_);
      detector_->Request(shot, app, bounds, deck->scale());
    }
    EnsureTicking();
    SyncHookMode();
  }
}

void Overlay::SyncHookMode() {
  const bool watch = std::any_of(decks_.begin(), decks_.end(), [](const auto& deck) { return deck->WatchesInput(); });
  if (watch != watching_input_) {
    watching_input_ = watch;
    SetInputWatch(watch);
  }
  HookMode mode = HookMode::kIdle;
  if (editor_) {
    mode = HookMode::kEditor;
  } else if (session_ || std::any_of(decks_.begin(), decks_.end(), [](const auto& deck) { return deck->pressing(); })) {
    mode = HookMode::kDrag;
  } else if (recorder_) {
    mode = HookMode::kScrolling;
  } else if (std::any_of(decks_.begin(), decks_.end(), [](const auto& deck) { return deck->ScrollReady(); })) {
    mode = HookMode::kScrollReady;
  } else if (std::any_of(decks_.begin(), decks_.end(), [](const auto& deck) { return deck->HasOptions(); })) {
    mode = HookMode::kSelector;
  }
  if (mode == hook_mode_) return;
  hook_mode_ = mode;
  SetHookMode(mode);
}

void Overlay::OnSelectorStep(int direction) {
  Trace("selector: step %d", direction);
  if (session_ || recorder_) return;
  POINT cursor{};
  GetCursorPos(&cursor);
  const HMONITOR under = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
  Deck* chosen = nullptr;
  for (auto& deck : decks_) {
    if (deck->HasOptions() && (chosen == nullptr || deck->monitor() == under)) chosen = deck.get();
  }
  if (chosen != nullptr) chosen->StepRegion(direction);
}

void Overlay::OnWindowShots(std::unique_ptr<WindowShots> shots) {
  for (auto& deck : decks_) {
    if (deck->AttachWindows(*shots)) return;
  }
  if (editor_ && editor_->capture_id() == shots->capture) editor_->AttachWindows(*shots);
}

void Overlay::OnPointerInput(double when, POINT point) {
  // What the editing panel, the thumbnail, and its selector take reaches no app.
  if (editor_) return;
  for (const auto& deck : decks_) {
    if (deck->Covers(point)) return;
  }
  Disturb(when);
}

void Overlay::OnKeyInput(double when) { Disturb(when); }

void Overlay::Disturb(double when) {
  for (auto& deck : decks_) deck->Disturb(when);
  SyncHookMode();
}

void Overlay::OnScrollMismatch(uint64_t shot) {
  for (auto& deck : decks_) deck->WithdrawShot(shot);
  SyncHookMode();
}

void Overlay::GuardScroll(const Card& card, const RECT& monitor) {
  if (!guard_) guard_ = std::make_unique<OfferGuard>(controller_, store_);
  OfferGuard::Check check;
  check.shot = card.shot()->id;
  check.source = card.shot();
  check.monitor = monitor;
  check.view = card.app_rect();
  OffsetRect(&check.view, monitor.left, monitor.top);
  // The largest area the app reports is what scrolls, if it has said so by now. Otherwise the whole window does.
  check.area = check.view;
  if (const std::vector<RECT>& areas = card.scroll_hints().areas; !areas.empty()) {
    check.area = areas.front();
    OffsetRect(&check.area, monitor.left, monitor.top);
  }
  guard_->Request(std::move(check));
}

void Overlay::OnScrollAreas(std::unique_ptr<ScrollAreas> found) {
  bool taken = false;
  for (auto& deck : decks_) {
    if (deck->OfferScroll(found->shot, found->hints)) {
      taken = true;
      break;
    }
  }
  if (!taken && editor_ && editor_->shot() && editor_->shot()->id == found->shot) editor_->OfferScroll(found->hints);
  SyncHookMode();
}

void Overlay::OnScrollChord(bool from_capture) {
  if (recorder_) {
    Trace("scroll: finished by a chord");
    recorder_->Finish();
    return;
  }
  // A capture chord comes here only when a scrolling screenshot ended a moment before, and still takes a screenshot.
  if (from_capture) {
    SignalCapture();
    return;
  }
  if (session_) return;
  POINT cursor{};
  GetCursorPos(&cursor);
  const HMONITOR under = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
  Deck* chosen = nullptr;
  for (auto& deck : decks_) {
    if (deck->ScrollReady() && (chosen == nullptr || deck->monitor() == under)) chosen = deck.get();
  }
  if (chosen != nullptr) StartScroll(*chosen);
}

void Overlay::OnScrollWheel(POINT point) {
  if (recorder_) recorder_->Wheel(point);
}

void Overlay::OnScrollUpdate(std::unique_ptr<ScrollUpdate> update) {
  if (!recorder_ || scroll_deck_ == nullptr || update->session != scroll_session_) return;
  Deck* deck = scroll_deck_;
  if (!update->finished) {
    deck->ScrollUpdated(*update);
    return;
  }
  // Its thread may still be writing traces, so it is let go without waiting.
  retired_.push_back(std::move(recorder_));
  scroll_deck_ = nullptr;
  deck->EndScroll(*update);
  SyncHookMode();
}

Card* Overlay::HeldCard(const std::shared_ptr<Shot>& shot) const {
  return session_ && session_->shot() == shot ? session_->card() : nullptr;
}

void Overlay::StartScroll(Deck& deck) {
  if (recorder_ || session_) return;
  ScrollRequest request;
  if (!deck.BeginScroll(request)) return;
  request.session = ++scroll_session_;
  request.controller = controller_;
  Trace("scroll: started over %zu areas", request.hints.areas.size());
  scroll_deck_ = &deck;
  recorder_ = std::make_unique<ScrollRecorder>(std::move(request));
  EnsureTicking();
  SyncHookMode();
}

void Overlay::FinishScroll() {
  if (recorder_) recorder_->Finish();
}

// Calls a scrolling screenshot off with nothing to show for it, as when the screens change under it along with the decks.
void Overlay::CancelScroll() {
  recorder_.reset();
  if (scroll_deck_ != nullptr) scroll_deck_->CancelScroll();
  scroll_deck_ = nullptr;
}

void Overlay::BeginDrag(Deck& deck, std::unique_ptr<Card> card, size_t index, POINT press, const TimeBase& now) {
  const double started = NowSeconds();
  for (auto& each : decks_) each->SetDragActive(true, now);
  const uint64_t id = next_drag_id_++;
  session_ = std::make_unique<DragSession>(*this, compositor_, store_, deck, std::move(card), index, press, id, now);
  if (!file_drag_) file_drag_ = std::make_unique<FileDragThread>(controller_, store_);
  file_drag_->Begin(session_->shot(), id);
  last_frame_ = now.seconds;
  session_->Frame(now);
  pacer_.Start(controller_, kMsgDragFrame);
  EnsureTicking();
  SyncHookMode();
  Trace("drag: lifted in %.1f ms", (NowSeconds() - started) * 1000.0);
}

void Overlay::CancelDrags() {
  if (file_drag_) file_drag_->Cancel();
  session_.reset();
  finishing_.clear();
  pacer_.Stop();
}

void Overlay::OnDragFrame() {
  pacer_.Acknowledge();
  const TimeBase now = compositor_.Now();
  const float dt = std::clamp(static_cast<float>(now.seconds - last_frame_), 0.0f, config::kMaxFrameTime);
  last_frame_ = now.seconds;

  if (session_) session_->Frame(now);
  // Let go over the bin while the file is still being saved, the card has nothing to hand over, and goes in at once.
  if (session_ && session_->over_bin() && file_drag_ && !file_drag_->Started(session_->id())) {
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    if ((GetAsyncKeyState(swapped ? VK_RBUTTON : VK_LBUTTON) & 0x8000) == 0) {
      file_drag_->Cancel();
      FileDragOutcome outcome;
      outcome.id = session_->id();
      GetCursorPos(&outcome.release);
      EndDrag(outcome);
    }
  }
  finishing_.erase(std::remove_if(finishing_.begin(), finishing_.end(), [&](const auto& each) { return !each->Frame(now); }),
                   finishing_.end());
  bool bins_moving = false;
  for (auto& deck : decks_) bins_moving = deck->FrameBin(dt) || bins_moving;
  compositor_.Commit();

  if (!session_ && finishing_.empty() && !bins_moving) pacer_.Stop();
}

void Overlay::OnDragFeedback(uint64_t id, bool accepts) {
  if (session_ && session_->id() == id) session_->SetAccepts(accepts);
}

void Overlay::OnDragFinished(std::unique_ptr<FileDragOutcome> outcome) {
  // A drag called off from here has already ended, and the loop is only now reporting back.
  if (session_ && session_->id() == outcome->id) EndDrag(*outcome);
}

void Overlay::OnDragCancel() {
  if (!session_) {
    for (auto& deck : decks_) deck->CancelPress();
    SyncHookMode();
    return;
  }
  Trace("drag: called off");
  file_drag_->Cancel();
  FileDragOutcome outcome;
  outcome.id = session_->id();
  outcome.cancelled = true;
  GetCursorPos(&outcome.release);
  EndDrag(outcome);
}

void Overlay::EndDrag(const FileDragOutcome& outcome) {
  const TimeBase now = compositor_.Now();
  std::unique_ptr<DragSession> session = std::move(session_);
  const bool removed = session->Finish(outcome, now);
  finishing_.push_back(std::move(session));
  for (auto& deck : decks_) {
    if (removed) deck->ExtendDwell(now.seconds);
    deck->SetDragActive(false, now);
  }
  SyncHookMode();
  compositor_.Commit();
}

void Overlay::OnTick() {
  // A finished recorder's thread may still be writing traces, and is let go once it has ended.
  retired_.erase(std::remove_if(retired_.begin(), retired_.end(), [](const auto& recorder) { return recorder->done(); }), retired_.end());
  if (editor_ && editor_->finished()) CloseEditor();
  bool any_active = session_ != nullptr || !finishing_.empty() || pacer_.running() || recorder_ != nullptr || !retired_.empty() || editor_ != nullptr;
  const TimeBase now = compositor_.Now();
  for (auto& deck : decks_) {
    if (!deck->IsIdle()) {
      deck->Tick();
      any_active = any_active || !deck->IsIdle();
    } else if (session_) {
      deck->PollInsets(now);
    }
  }
  SyncHookMode();
  if (any_active) return;

  for (auto& deck : decks_) deck->Rest();
  KillTimer(controller_, kTickTimer);
  ticking_ = false;
  active_ = false;
}

void Overlay::OnDisplayChange() {
  scroll_after_editor_ = false;
  CloseEditor();
  CancelDrags();
  CancelScroll();
  // Geometry is stale for every monitor, so everything on screen is dropped; files and clipboard are already safe.
  decks_.clear();
  SyncHookMode();
  compositor_.Commit();
  if (ticking_) {
    KillTimer(controller_, kTickTimer);
    ticking_ = false;
  }
  active_ = false;
}

void Overlay::OnSettingsChanged() {
  for (auto& deck : decks_) deck->ApplyCaptureVisibility();
}

bool Overlay::IsIdle() const { return !active_; }

bool Overlay::EditorOver(HMONITOR monitor) const { return editor_ != nullptr && editor_->monitor() == monitor && !editor_->finished(); }

HWND Overlay::StageAfter() const {
  return editor_ != nullptr && !editor_->finished() && editor_->window() != nullptr ? editor_->window() : HWND_TOPMOST;
}

Card* Overlay::EditorCard(Deck** owner) const {
  if (!editor_shot_) return nullptr;
  for (const auto& deck : decks_) {
    if (Card* card = deck->CardOf(editor_shot_); card != nullptr) {
      if (owner != nullptr) *owner = deck.get();
      return card;
    }
  }
  return nullptr;
}

bool Overlay::OpenEditor(Deck& deck, Card& card) {
  if (editor_ || session_ || recorder_ || !compositor_.IsHealthy()) return false;
  if (!jobs_) jobs_ = std::make_unique<EditorJobs>(controller_);
  const TimeBase now = compositor_.Now();
  EditorRequest request;
  request.shot = card.shot();
  request.regions = card.regions();
  request.pictures = card.pictures();
  request.long_image = card.long_image();
  request.long_plane = card.long_plane();
  request.insets = card.insets();
  request.selected = card.selected();
  request.document = card.edit;
  request.from = card.RectAt(now.seconds);
  request.from_view = card.edited() && card.edit ? RectF{} : card.SourceRect();
  if (card.edited() && card.edit) {
    const RECT turned = TurnRect(card.edit->crop, card.edit->turns);
    request.from_view = RectF{static_cast<float>(turned.left), static_cast<float>(turned.top), static_cast<float>(turned.right), static_cast<float>(turned.bottom)};
  }
  request.from_radius = config::kCardRadius * deck.scale();
  request.from_border = std::max(std::round(config::kCardBorder * deck.scale()), 1.0f);
  if (const Image* thumbnail = card.thumbnail(); thumbnail != nullptr && *thumbnail) {
    request.preview = CopyRect(*thumbnail, 0, 0, thumbnail->width(), thumbnail->height());
  }
  auto editor = std::make_unique<Editor>(*this, compositor_, store_, *jobs_, deck.monitor(), deck.bounds(), deck.scale());
  if (!editor->ready()) return false;
  deck.CancelPress();
  editor_ = std::move(editor);
  editor_shot_ = card.shot();
  for (auto& each : decks_) each->EditorChanged();
  editor_->Open(std::move(request));
  EnsureTicking();
  SyncHookMode();
  Trace("editor: opened from a thumbnail");
  return true;
}

void Overlay::OpenEditorFromCapture(std::unique_ptr<CaptureResult> capture) {
  Deck* deck = DeckFor(capture->screen.monitor);
  if (deck == nullptr || !compositor_.IsHealthy()) return;
  if (!jobs_) jobs_ = std::make_unique<EditorJobs>(controller_);
  auto shot = std::make_shared<Shot>();
  shot->frame = capture->frame;
  shot->local_time = capture->local_time;
  shot->id = next_shot_id_++;

  EditorRequest request;
  request.shot = shot;
  request.frame = capture->frame;
  request.regions = capture->screen.regions;
  request.insets = capture->screen.insets;
  request.selected = 0;
  request.choose = true;
  const RECT& whole = capture->screen.regions.front().rect;
  request.from = RectF{static_cast<float>(whole.left), static_cast<float>(whole.top), static_cast<float>(whole.right), static_cast<float>(whole.bottom)};
  request.from_view = request.from;
  request.flash = deck->FlashLevel();
  const HWND app = capture->screen.app;
  const RECT bounds = capture->screen.bounds;
  request.capture = std::move(capture);

  auto editor = std::make_unique<Editor>(*this, compositor_, store_, *jobs_, deck->monitor(), deck->bounds(), deck->scale());
  if (!editor->ready()) return;
  editor_ = std::move(editor);
  editor_shot_ = shot;
  for (auto& each : decks_) each->EditorChanged();
  editor_->Open(std::move(request));
  // The scrolling screenshot is looked for as for any shot, and offered in the panel.
  if (app != nullptr && CurrentSettings().offer_scrolling) {
    if (!detector_) detector_ = std::make_unique<ScrollDetector>(controller_);
    detector_->Request(shot->id, app, bounds, deck->scale());
  }
  EnsureTicking();
  SyncHookMode();
  Trace("editor: opened from the capture keys");
}

void Overlay::CloseEditor() {
  if (!editor_) return;
  const bool scroll = scroll_after_editor_ && editor_->finished();
  scroll_after_editor_ = false;
  if (editor_->finished() && editor_->wants_extension()) {
    std::thread([] {
      Sleep(config::kExtensionsPauseMs);
      OpenExtensionsPage();
    }).detach();
  }
  if (!editor_->finished()) editor_->Abort();
  editor_.reset();
  Deck* owner = nullptr;
  Card* card = EditorCard(&owner);
  if (card != nullptr && card->editing) owner->RevealCard(card);
  editor_shot_ = nullptr;
  for (auto& deck : decks_) deck->EditorChanged();
  if (scroll && owner != nullptr && owner->ScrollReady()) StartScroll(*owner);
  SyncHookMode();
  compositor_.Commit();
}

EditorLanding Overlay::EditorLand(Editor& editor, const EditorOutcome& outcome) {
  EditorLanding landing;
  Deck* deck = nullptr;
  Card* card = EditorCard(&deck);
  if (card == nullptr) {
    deck = DeckFor(editor.monitor());
    if (deck == nullptr) return landing;
    std::vector<WindowShot> shots = editor.TakeWindowShots();
    card = deck->AdoptShot(editor.TakeCapture(), editor.shot());
    if (card == nullptr) return landing;
    if (!shots.empty()) card->AttachWindows(shots, compositor_.Now());
    if (editor.scroll_offered()) card->OfferScroll(editor.scroll_hints());
  }
  int region = outcome.region;
  if (outcome.end == EditorEnd::kScroll) {
    for (size_t i = 0; i < card->regions().size(); ++i) {
      if (card->regions()[i].kind == RegionKind::kScroll) region = static_cast<int>(i);
    }
  }
  if (outcome.document) {
    card->edit = outcome.document;
    card->SetEdited(outcome.size);
    ++card->edit_version;
    store_.Expect(card->shot());
  } else {
    card->edit = nullptr;
    deck->ChooseRegion(card, region);
  }
  landing.rect = deck->Settle(card);
  landing.view = card->SourceRect();
  landing.version = card->edit_version;
  compositor_.Commit();
  return landing;
}

void Overlay::EditorCovering(Editor&) {
  Deck* deck = nullptr;
  if (Card* card = EditorCard(&deck); card != nullptr) {
    card->Conceal();
    deck->EditorChanged();
  }
  compositor_.Commit();
}

void Overlay::EditorArrived(Editor&, const EditorOutcome& outcome) {
  Deck* deck = nullptr;
  if (Card* card = EditorCard(&deck); card != nullptr) deck->RevealCard(card);
  // The recording starts once the panel has gone and let go of the keys, some of which it takes.
  scroll_after_editor_ = outcome.end == EditorEnd::kScroll;
}

void Overlay::EditorDeleted(Editor& editor) {
  Deck* deck = nullptr;
  if (Card* card = EditorCard(&deck); card != nullptr) deck->RemoveCard(card);
  if (editor.shot() && store_.Discard(editor.shot())) PostMessageW(controller_, kMsgClearClipboard, 0, 0);
  editor_shot_ = nullptr;
}

void Overlay::OnEditorKey(UINT key, LPARAM flags) {
  if (editor_) editor_->OnKey(key, flags);
}

void Overlay::OnEditorWheel(POINT point, int delta, LPARAM flags) {
  if (editor_) editor_->OnWheel(point, delta, flags);
}

void Overlay::OnEditorJob(std::unique_ptr<EditorJobResult> result) {
  if (result->kind == EditorJobResult::Kind::kSharp || result->kind == EditorJobResult::Kind::kErase ||
      result->kind == EditorJobResult::Kind::kEraseProgress) {
    if (editor_) editor_->OnJob(*result);
    return;
  }
  const TimeBase now = compositor_.Now();
  Card* card = nullptr;
  for (const auto& deck : decks_) {
    if ((card = deck->CardOf(result->shot)) != nullptr) break;
  }
  if (card == nullptr && session_ && session_->shot() == result->shot) card = session_->card();
  const bool current = card == nullptr || card->edit_version == result->ticket;
  if (result->kind == EditorJobResult::Kind::kThumbnail) {
    if (card != nullptr && current) card->SetEditedThumbnail(std::move(result->pixels), now);
    if (editor_ && editor_->shot() == result->shot) editor_->ThumbnailReady();
  } else if (current && result->picture) {
    if (card != nullptr) card->SetEditedPicture(result->picture);
    store_.Submit(result->shot, RECT{0, 0, result->picture->width(), result->picture->height()}, result->picture);
  }
  compositor_.Commit();
}

}  // namespace sstk
