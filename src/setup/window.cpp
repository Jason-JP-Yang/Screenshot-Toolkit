#include "sstk/setup/window.h"

#include "sstk/base/product.h"
#include "sstk/base/settings.h"
#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/layout.h"
#include "sstk/graphics/compositor.h"
#include "sstk/service/service.h"
#include "sstk/setup/installer.h"
#include "sstk/setup/settingspanel.h"
#include "sstk/update/state.h"
#include "sstk/version.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <initializer_list>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace sstk {

namespace {

constexpr wchar_t kWindowClass[] = L"ScreenshotToolkit.Setup";
constexpr wchar_t kStageClass[] = L"ScreenshotToolkit.SetupStage";
constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
constexpr DWORD kExStyle = WS_EX_NOREDIRECTIONBITMAP;
// The stage the window grows into Settings on: see-through, and never in the way of the pointer or the keyboard.
constexpr DWORD kStageExStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
// Over the window's outline on the stage while the window itself is hidden: drawn by nothing, but taking the pointer.
constexpr wchar_t kShieldClass[] = L"ScreenshotToolkit.SetupShield";
constexpr DWORD kShieldExStyle = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
constexpr double kShieldLead = 1.0 / 60.0;  // Where the outline will be by the next frame is covered too.
constexpr UINT kMsgStarted = WM_APP + 65;     // wParam: 1 once the elevated steps run. lParam: 1 if the prompt was declined.
constexpr UINT kMsgFinished = WM_APP + 66;    // wParam: the steps' exit code.
constexpr UINT kMsgActionDone = WM_APP + 67;  // An About window's restart or quit is over.
constexpr UINT kMsgPrepare = WM_APP + 68;     // Settings is laid out ahead, while the About window is read.
constexpr UINT_PTR kStatusTimer = 1;
constexpr UINT_PTR kFinishTimer = 2;
constexpr UINT_PTR kPaceTimer = 3;
constexpr UINT_PTR kStageTimer = 4;   // The stage is up: it takes the window's place, and the move starts.
constexpr UINT_PTR kLandTimer = 6;    // The move is over: the window comes back at its new size,
constexpr UINT_PTR kSwapTimer = 7;    // and takes its content back from the stage,
constexpr UINT_PTR kClearTimer = 8;   // which then goes.
constexpr UINT_PTR kFadeTimer = 9;    // The window as drawn before a theme was chosen has faded out.
constexpr UINT_PTR kRedrawTimer = 10;
constexpr UINT_PTR kShieldTimer = 11;
constexpr UINT kStatusPollMs = 500;
constexpr UINT kFrameWaitMs = 34;  // Two frames, for DWM to take up a window shown or hidden.
constexpr UINT kClearWaitMs = 100;
constexpr DWORD kRestartWaitMs = 8000;
// Window attributes from newer SDKs.
constexpr DWORD kDarkModeAttribute = 20;
constexpr DWORD kCornerAttribute = 33;
constexpr DWORD kBorderColorAttribute = 34;
constexpr DWORD kRoundCorners = 2;

enum class Look { kPrimary, kSecondary, kDanger };

uint32_t Argb(uint32_t rgb) { return 0xFF000000u | rgb; }

COLORREF ToColorRef(uint32_t rgb) { return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF); }

UINT Milliseconds(double seconds) { return static_cast<UINT>(std::max(1.0, std::ceil(seconds * 1000.0))); }

// A press on the shield goes nowhere, and never takes the foreground from the window.
LRESULT CALLBACK ShieldProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
  return DefWindowProcW(window, message, wparam, lparam);
}

bool IsWindows11() {
  static const bool eleven = [] {
    using GetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto get = ntdll != nullptr ? reinterpret_cast<GetVersion>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion"))) : nullptr;
    OSVERSIONINFOW info{sizeof(info)};
    return get != nullptr && get(&info) == 0 && info.dwBuildNumber >= 22000;
  }();
  return eleven;
}

// Off when the person has asked Windows for less motion.
bool MotionWanted() {
  BOOL animate = TRUE;
  SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
  return animate != FALSE;
}

// Light ink on a dark face is drawn a little heavier, as the selector's labels are.
float InkPower(uint32_t ink) {
  const uint32_t sum = ((ink >> 16) & 0xFF) + ((ink >> 8) & 0xFF) + (ink & 0xFF);
  return sum > 384 ? config::kLabelWeight : 1.0f;
}

TextStyle TextFace(uint32_t color) {
  return TextStyle{config::kSetupTextFaces, ARRAYSIZE(config::kSetupTextFaces), FW_NORMAL, false, InkPower(color)};
}

std::wstring VersionText() { return std::wstring(L"Version ") + SSTK_VERSION_WIDE; }

void DrawOver(Image& target, const Image& source, int left, int top) {
  for (int y = 0; y < source.height(); ++y) {
    const int ty = top + y;
    if (ty < 0 || ty >= target.height()) continue;
    for (int x = 0; x < source.width(); ++x) {
      const int tx = left + x;
      if (tx < 0 || tx >= target.width()) continue;
      const uint8_t* s = source.data() + (static_cast<size_t>(y) * source.width() + x) * 4;
      uint8_t* d = target.data() + (static_cast<size_t>(ty) * target.width() + tx) * 4;
      const int keep = 255 - s[3];
      for (int c = 0; c < 4; ++c) d[c] = static_cast<uint8_t>(s[c] + (d[c] * keep + 127) / 255);
    }
  }
}

// "Screenshot Toolkit", the second word in italics, set on one baseline.
TextLine RenderTitle(int pixels, uint32_t color) {
  const TextStyle upright{config::kSetupTitleFaces, ARRAYSIZE(config::kSetupTitleFaces), FW_NORMAL, false, InkPower(color)};
  TextStyle italic = upright;
  italic.italic = true;
  TextLine first = RenderText(config::kSetupTitleUpright, pixels, color, upright);
  TextLine second = RenderText(config::kSetupTitleItalic, pixels, color, italic);
  if (!first.image || !second.image) return first;
  const int second_left = static_cast<int>(std::lround(first.origin + first.advance - second.origin));
  const float baseline = std::max(first.baseline, second.baseline);
  const int first_top = static_cast<int>(std::lround(baseline - first.baseline));
  const int second_top = static_cast<int>(std::lround(baseline - second.baseline));
  TextLine title;
  title.image = Image::Allocate(std::max(first.image.width(), second_left + second.image.width()),
                                std::max(first_top + first.image.height(), second_top + second.image.height()));
  if (!title.image) return first;
  DrawOver(title.image, first.image, 0, first_top);
  DrawOver(title.image, second.image, second_left, second_top);
  title.baseline = baseline;
  title.cap_height = first.cap_height;
  title.origin = first.origin;
  title.advance = second_left + second.origin + second.advance - first.origin;
  return title;
}

// The fallback when no service answers: the application then runs without UI Access.
void LaunchDirectly() {
  const std::wstring installed = InstalledExecutablePath();
  const std::wstring image = GetFileAttributesW(installed.c_str()) != INVALID_FILE_ATTRIBUTES ? installed : ExecutablePath();
  std::wstring command_line = L"\"" + image + L"\" --run";
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (CreateProcessW(image.c_str(), command_line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
  }
}

class SetupWindow final : private SettingsPanel::Host {
 public:
  SetupWindow(SetupWindowMode mode, bool extensions) : mode_(mode), extensions_(extensions) {}
  ~SetupWindow();
  SetupWindow(const SetupWindow&) = delete;
  SetupWindow& operator=(const SetupWindow&) = delete;

  int Run();

 private:
  // kUpdating: the About window shows an update under way, whoever started it.
  enum class Phase { kIdle, kWaiting, kWorking, kFinishing, kDone, kBusy, kUpdating };
  // The About window can open into Settings.
  enum class View { kAbout, kSettings };

  // Two layers, so that text changes cross-fade. The text is centered on x with its baseline on y, or with `left`
  // starts at x with its capitals centered on y.
  struct Slot {
    ComPtr<IDCompositionVisual> visual[2];
    ComPtr<IDCompositionEffectGroup> effect[2];
    AnimFloat alpha[2];
    int active = 0;
    float x = 0.0f;
    float y = 0.0f;
    bool left = false;
    int pixels = 0;
    uint32_t color = 0;
  };

  struct ButtonState {
    std::wstring text;
    Look look = Look::kPrimary;
  };

  // A face under a clip that is a soft-cornered rectangle at rest and a thin bar while setup works, with the bar's track
  // and fill, a veil for hover and press, the label, and outside the clip the ring the keyboard's focus puts around it.
  struct ButtonVisuals {
    RECT rect{};
    int label_pixels = 0;
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> root_effect;
    AnimFloat shown;
    ComPtr<IDCompositionScaleTransform> scale;
    ComPtr<IDCompositionRectangleClip> clip;
    ComPtr<IDCompositionVisual> face[2];
    ComPtr<IDCompositionEffectGroup> face_effect[2];
    AnimFloat face_alpha[2];
    int face_active = 0;
    ComPtr<IDCompositionVisual> track;
    ComPtr<IDCompositionEffectGroup> track_effect;
    AnimFloat track_alpha;
    ComPtr<IDCompositionVisual> fill;
    ComPtr<IDCompositionRectangleClip> fill_clip;
    ComPtr<IDCompositionEffectGroup> fill_effect;
    AnimFloat fill_alpha;
    AnimFloat fill_right;
    ComPtr<IDCompositionVisual> veil;
    ComPtr<IDCompositionEffectGroup> veil_effect;
    AnimFloat veil_alpha;
    AnimFloat top;
    AnimFloat bottom;
    AnimFloat radius;
    AnimFloat press;
    Slot label;
    float label_baseline = 0.0f;
    ComPtr<IDCompositionVisual> ring;
    ComPtr<IDCompositionEffectGroup> ring_effect;
    AnimFloat ring_alpha;
  };

  // The icon, the title or the version: placed by its top-left corner, and scaled from there.
  struct Piece {
    ComPtr<IDCompositionVisual> visual;
    ComPtr<IDCompositionEffectGroup> effect;
    ComPtr<IDCompositionScaleTransform> scale;
    AnimFloat x;
    AnimFloat y;
    AnimFloat size;
    AnimFloat alpha;
    float origin = 0.0f;  // Of what is drawn in it now, as for a TextLine; the icon's width goes in advance.
    float baseline = 0.0f;
    float advance = 0.0f;
  };

  // The heading as Settings has it in its corner, drawn at its size there.
  struct Heading {
    Image logo;
    POINT logo_at{};
    TextLine title;
    POINT title_at{};
    TextLine version;
    POINT version_at{};
    float pen = 0.0f;
    float title_baseline = 0.0f;
    float version_baseline = 0.0f;
  };

  // The close button, and beside it in Settings the arrow back to the About window, which moves with it.
  struct Close {
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> face_effect;
    ComPtr<IDCompositionEffectGroup> ink_effect;
    ComPtr<IDCompositionEffectGroup> lit_effect;
    AnimFloat x;
    AnimFloat face;
    AnimFloat ink;
    AnimFloat lit;
    ComPtr<IDCompositionVisual> back;
    ComPtr<IDCompositionEffectGroup> back_effect;
    ComPtr<IDCompositionEffectGroup> back_veil_effect;
    AnimFloat back_shown;
    AnimFloat back_veil;
  };

  // The About window's layout at the current scale.
  struct AboutLayout {
    int width = 0;
    int height = 0;
    int logo_size = 0;
    float logo_top = 0.0f;
    TextLine title;
    float title_baseline = 0.0f;
    float baselines[2] = {};
    RECT rects[2] = {};
    RECT offer{};  // After installing, the row under Done.
  };

  // What in Settings' frame takes the pointer back to the About window.
  enum class Chrome { kNone, kBack, kHeading };

  // What the stage is up for: the About window opening into Settings, Settings going back to it, or the window after
  // installing growing by the row under Done.
  enum class Move { kOpen, kClose, kGrow };

  // That row: what it does, and at its right a switch as Settings has them, which the whole row takes the pointer for.
  struct Offer {
    RECT rect{};
    RECT label{};
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> root_effect;
    AnimFloat shown;
    AnimFloat rise;
    float rest_left[2] = {};
    float rest_right[2] = {};
    float stretch = 0.0f;
    ComPtr<IDCompositionRectangleClip> knob_clip;
    ComPtr<IDCompositionEffectGroup> lit_effect[2];
    AnimFloat lit;
    AnimFloat left;
    AnimFloat right;
    ComPtr<IDCompositionEffectGroup> ring_effect;
    AnimFloat ring;
  };

  // One of the window's two rows in Settings: the holders its line and its button are drawn in, and the page's visual
  // they are in now.
  struct RowHolders {
    ComPtr<IDCompositionVisual> line;
    ComPtr<IDCompositionVisual> button;
    ComPtr<IDCompositionVisual> parent;
  };

  static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
  LRESULT Handle(UINT message, WPARAM wparam, LPARAM lparam);

  // SettingsPanel::Host.
  HWND owner() const override { return window_; }
  void Redraw(bool always) override;
  void Note(const wchar_t* text) override;
  std::wstring PlaceText(SettingsPanel::Place place) const override;
  IDCompositionVisual* PlaceInk(SettingsPanel::Place place) const override;

  const config::SetupPalette& palette() const { return light_ ? config::kSetupLight : config::kSetupDark; }
  const config::SettingsPalette& frame() const { return light_ ? config::kSettingsLight : config::kSettingsDark; }
  const config::SetupButtonColors& Colors(Look look) const;
  float Px(float dip) const { return std::round(dip * scale_); }
  int button_count() const { return mode_ == SetupWindowMode::kAbout ? 2 : 1; }
  bool Interactive() const { return phase_ == Phase::kIdle || phase_ == Phase::kDone; }
  bool Enabled(int index) const;
  bool Reachable(int index) const;
  int NextReachable(int from, int step) const;
  SetupAction action() const { return mode_ == SetupWindowMode::kUninstall ? SetupAction::kUninstall : SetupAction::kInstall; }
  IDCompositionDevice* device() const { return compositor_.device(); }
  float ButtonWidth(int index) const { return static_cast<float>(buttons_visual_[index].rect.right - buttons_visual_[index].rect.left); }
  float ButtonHeight(int index) const { return static_cast<float>(buttons_visual_[index].rect.bottom - buttons_visual_[index].rect.top); }

  const wchar_t* Caption() const;
  void ApplyFrameTheme();
  void LoadIcons();
  void FitWindow(const RECT* work, const POINT* top_left);
  RECT SettingsRect() const;
  void Rebuild(bool fade);
  AboutLayout LayoutAbout() const;
  void BuildAbout();
  void BuildAboutBody(const AboutLayout& layout);
  void BuildSettings();
  void PlaceRows();
  void MoveRows();
  void FillBackground();
  void BuildPiece(Piece& piece, const Image& image, float x, float y);
  void SetPiece(Piece& piece, const Image& image);
  Heading MakeHeading() const;
  void BuildClose();
  bool OverClose(POINT point) const;
  void SetCloseHover(bool over);
  void UpdateClose();
  RECT HeadingRect() const;
  void BuildHeadingVeil();
  Chrome ChromeAt(POINT point) const;
  void SetChromeHover(Chrome over);
  void UpdateChrome();
  int ResizeHit(POINT point) const;
  void SetResizable(bool resizable);
  void OnResized(int width, int height);
  void Relayout(bool live);
  std::vector<ReadableText> Readable() const;
  void BuildSlot(Slot& slot, IDCompositionVisual* parent);
  void ShowText(Slot& slot, const TextLine& line, bool animate);
  TextLine LineText(const Slot& slot, const std::wstring& text) const;
  TextLine ButtonText(const ButtonState& state, int pixels) const;
  void BuildButton(int index, const RECT& rect, IDCompositionVisual* parent, int label_pixels);
  void SetLine(int index, const std::wstring& text, bool animate);
  void SetButton(int index, const std::wstring& text, Look look, bool always);
  void FoldIntoBar();
  void UnfoldFromBar(const std::wstring& text, Look look);
  void SetProgress(float fraction);
  int HitTest(POINT point) const;
  void SetHover(int index);
  void ShowFocus(bool shown);
  void Activate(int index);
  void StartSetup();
  void BeginWorking();
  void ShowStep(int step);
  void Pace();
  void OnStep(int step);
  void OnFinished(int code);
  void Finish();
  void OnFinishTimer();
  void ShowFailure(int code);
  void RunAboutAction(bool restart);
  void RefreshStatus(bool animate);
  void HideButton(int index, bool hidden);
  void CheckForUpdates();
  void BeginUpdateView(DWORD baseline);
  void PollStatus();
  void ShowUpdate(const UpdateStatus& status);
  bool CanClose() const { return phase_ == Phase::kIdle || phase_ == Phase::kDone || phase_ == Phase::kUpdating; }

  // Opening into Settings, and back.
  void Prepare();
  void PrepareShadow();
  void OpenSettings();
  void ShowSettingsNow();
  void CloseSettings();
  void ShowAboutNow();
  bool BeginStage();
  void StartMove();
  void Cloak(bool cloaked);
  void RaiseShield();
  void FollowCard();
  void DropShield();
  void Land();
  void Swap();
  void ClearStage();
  void DropAbout();
  void OnRedrawTimer();

  // After installing.
  bool OverOffer(POINT point) const;
  void BuildOffer(const AboutLayout& layout);
  void SlideOffer(bool down);
  void GrowForOffer();
  void BecomeAbout();

  SetupWindowMode mode_;
  bool extensions_ = false;  // Goes on into Settings at its Extensions page as it opens.
  View view_ = View::kAbout;
  HWND window_ = nullptr;
  HICON icon_big_ = nullptr;
  HICON icon_small_ = nullptr;
  Compositor compositor_;
  ComPtr<IDCompositionTarget> target_;
  // The target's root holds a layer per drawing: a new one fades in over the old when a theme is chosen. A layer holds
  // the background and the scene, which is everything else and which the stage borrows while the window grows.
  ComPtr<IDCompositionVisual> root_;
  ComPtr<IDCompositionVisual> layer_;
  ComPtr<IDCompositionEffectGroup> layer_effect_;
  AnimFloat layer_alpha_;
  ComPtr<IDCompositionVisual> fading_;
  ComPtr<IDCompositionVisual> background_;
  ComPtr<IDCompositionVisual> scene_;
  // What only the About view shows, which gives way as the window opens into Settings.
  ComPtr<IDCompositionVisual> about_;
  ComPtr<IDCompositionEffectGroup> about_effect_;
  ComPtr<IDCompositionScaleTransform> about_scale_;
  AnimFloat about_alpha_;
  AnimFloat about_shrink_;
  AnimFloat about_x_;
  AnimFloat about_y_;
  int about_width_ = 0;
  int about_height_ = 0;
  Piece logo_;
  Piece title_;
  Piece version_;
  Heading heading_;
  bool version_moves_ = false;
  POINT about_spots_[3] = {};  // Where the icon, title, and version end up as Settings gives way to the About window.
  RECT about_title_{};         // The About window's title, as a screen reader finds it.
  Close close_;
  bool close_hover_ = false;
  bool close_pressed_ = false;
  ComPtr<IDCompositionVisual> heading_veil_;
  ComPtr<IDCompositionEffectGroup> heading_veil_effect_;
  AnimFloat heading_veil_alpha_;
  Chrome chrome_hover_ = Chrome::kNone;
  Chrome chrome_pressed_ = Chrome::kNone;
  std::unique_ptr<SettingsPanel> panel_;
  ComPtr<IDCompositionVisual> panel_root_;
  ComPtr<IDCompositionEffectGroup> panel_effect_;  // Fades the page out as Settings gives way.
  AnimFloat panel_alpha_;
  bool panel_ready_ = false;
  bool panel_held_ = false;
  RowHolders rows_[2];
  bool sizing_ = false;         // An edge is being dragged,
  bool laid_out_live_ = false;  // and the page was laid out for it, but not the rest.
  bool redraw_always_ = false;
  RECT settings_rect_{};  // Where Settings was left, and opens again.
  std::unique_ptr<TextAccess> access_;
  // The stage: a see-through window over the old place and the new, on which the window is drawn while it grows.
  HWND stage_ = nullptr;
  HWND shield_ = nullptr;
  ComPtr<IDCompositionTarget> stage_target_;
  ComPtr<IDCompositionVisual> stage_root_;
  ComPtr<IDCompositionVisual> card_;
  ComPtr<IDCompositionVisual> card_inner_;
  ComPtr<IDCompositionVisual> card_shadow_;  // Hung under the card only while the window is hidden.
  AnimFloat card_x_;
  AnimFloat card_y_;
  AnimFloat card_w_;
  AnimFloat card_h_;
  Image stage_shadow_;
  float stage_shadow_scale_ = 0.0f;
  bool stage_shadow_light_ = false;
  int stage_pad_ = 0;
  int stage_core_ = 0;
  RECT stage_bounds_{};
  RECT from_{};
  RECT to_{};
  bool moving_ = false;
  bool cloaked_ = false;
  float scale_ = 1.0f;
  bool light_ = false;
  int client_width_ = 0;
  int client_height_ = 0;
  std::wstring line_text_[2];
  Slot lines_[2];
  ButtonState buttons_[2];
  ButtonVisuals buttons_visual_[2];
  Phase phase_ = Phase::kIdle;
  bool bar_ = false;
  float progress_ = 0.0f;
  // Steps are shown at a steady pace, behind the ones the elevated process has reported.
  int step_count_ = 0;
  int reported_step_ = -1;
  int shown_step_ = -1;
  double step_shown_at_ = 0.0;
  bool has_result_ = false;
  bool succeeded_ = false;
  int last_code_ = 0;
  int exit_code_ = 0;
  int hover_ = -1;
  int pressed_ = -1;
  int focus_ = 0;
  bool focus_shown_ = false;
  bool hidden_[2] = {};
  Offer offer_;
  bool offering_ = false;
  bool open_settings_ = true;  // The row's switch.
  bool offer_pressed_ = false;
  Move move_ = Move::kOpen;
  bool running_ = false;
  // An update the About window follows: the state sequence it started after, when, and the outcome waiting to show.
  DWORD watched_sequence_ = 0;
  double update_started_ = 0.0;
  UpdateStatus update_result_;
  bool tracking_ = false;
  std::thread worker_;
};

SetupWindow::~SetupWindow() {
  if (worker_.joinable()) worker_.join();
  if (icon_big_ != nullptr) DestroyIcon(icon_big_);
  if (icon_small_ != nullptr) DestroyIcon(icon_small_);
}

const config::SetupButtonColors& SetupWindow::Colors(Look look) const {
  const config::SetupPalette& colors = palette();
  return look == Look::kPrimary ? colors.primary : look == Look::kSecondary ? colors.secondary : colors.danger;
}

const wchar_t* SetupWindow::Caption() const {
  if (view_ == View::kSettings) return config::kSettingsCaption;
  switch (mode_) {
    case SetupWindowMode::kInstall: return config::kSetupCaptionInstall;
    case SetupWindowMode::kUninstall: return config::kSetupCaptionUninstall;
    case SetupWindowMode::kAbout: return config::kSetupCaptionAbout;
  }
  return config::kSetupCaptionAbout;
}

// The About window's Settings button works whatever else is going on.
bool SetupWindow::Enabled(int index) const {
  if (moving_) return false;
  if (mode_ == SetupWindowMode::kAbout && view_ == View::kAbout && index == 1) return true;
  return Interactive();
}

// After the buttons, the keyboard reaches the switch under Done.
bool SetupWindow::Reachable(int index) const {
  if (offering_ && index == button_count()) return !moving_;
  if (index < 0 || index >= button_count() || hidden_[index] || !Enabled(index)) return false;
  if (view_ == View::kAbout) return true;
  return panel_->PlaceShown(index == 0 ? SettingsPanel::Place::kUpdateButton : SettingsPanel::Place::kStatusButton);
}

int SetupWindow::NextReachable(int from, int step) const {
  const int count = button_count() + (offering_ ? 1 : 0);
  for (int k = 1; k <= count; ++k) {
    const int index = ((from + step * k) % count + count) % count;
    if (Reachable(index)) return index;
  }
  return from;
}

int SetupWindow::Run() {
  light_ = UseLightTheme(ReadSettings().theme);
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSEXW window_class{sizeof(window_class)};
  window_class.lpfnWndProc = Proc;
  window_class.hInstance = instance;
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.lpszClassName = kWindowClass;
  RegisterClassExW(&window_class);
  WNDCLASSEXW stage_class{sizeof(stage_class)};
  stage_class.lpfnWndProc = DefWindowProcW;
  stage_class.hInstance = instance;
  stage_class.lpszClassName = kStageClass;
  RegisterClassExW(&stage_class);
  WNDCLASSEXW shield_class{sizeof(shield_class)};
  shield_class.lpfnWndProc = ShieldProc;
  shield_class.hInstance = instance;
  shield_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  shield_class.lpszClassName = kShieldClass;
  RegisterClassExW(&shield_class);

  // Created on the monitor under the pointer, so that it starts at that monitor's scale.
  POINT cursor{};
  GetCursorPos(&cursor);
  MONITORINFO monitor{sizeof(monitor)};
  GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor);
  const RECT work = monitor.rcWork;
  window_ = CreateWindowExW(kExStyle, kWindowClass, Caption(), kStyle, (work.left + work.right) / 2, (work.top + work.bottom) / 2, 1, 1,
                            nullptr, nullptr, instance, this);
  if (window_ == nullptr) return 1;
  scale_ = static_cast<float>(GetDpiForWindow(window_)) / USER_DEFAULT_SCREEN_DPI;
  // The frame reaches a pixel into the client area, which keeps the shadow Windows gives a framed window.
  const MARGINS margins{0, 0, 1, 0};
  DwmExtendFrameIntoClientArea(window_, &margins);
  if (IsWindows11()) {
    const DWORD corners = kRoundCorners;
    DwmSetWindowAttribute(window_, kCornerAttribute, &corners, sizeof(corners));
  }
  SetWindowPos(window_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  ApplyFrameTheme();
  LoadIcons();
  if (!compositor_.Initialize() || FAILED(device()->CreateTargetForHwnd(window_, TRUE, &target_))) {
    DestroyWindow(window_);
    return 1;
  }
  root_ = compositor_.CreateVisual();
  target_->SetRoot(root_.Get());

  line_text_[0] = VersionText();
  line_text_[1] = kBuildTime;
  switch (mode_) {
    case SetupWindowMode::kInstall:
      buttons_[0] = {config::kSetupInstall, Look::kPrimary};
      break;
    case SetupWindowMode::kUninstall:
      buttons_[0] = {config::kSetupUninstall, Look::kDanger};
      break;
    case SetupWindowMode::kAbout:
      running_ = IsApplicationRunning();
      buttons_[0] = {config::kSetupCheckUpdates, Look::kPrimary};
      buttons_[1] = {config::kSetupSettings, Look::kSecondary};
      line_text_[1] = running_ ? config::kSetupRunning : config::kSetupStopped;
      panel_ = std::make_unique<SettingsPanel>(compositor_, static_cast<SettingsPanel::Host&>(*this));
      if (extensions_) panel_->StartAt(SettingsPanel::kExtensionsPage);
      SetTimer(window_, kStatusTimer, kStatusPollMs, nullptr);
      break;
  }
  Rebuild(false);
  FitWindow(&work, nullptr);
  access_ = std::make_unique<TextAccess>(window_, [this] { return Readable(); });
  ShowWindow(window_, SW_SHOWNORMAL);
  SetForegroundWindow(window_);
  PollStatus();
  if (extensions_) OpenSettings();

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  if (worker_.joinable()) worker_.join();
  access_.reset();
  ClearStage();
  panel_.reset();
  panel_alpha_ = AnimFloat{};
  heading_veil_alpha_ = AnimFloat{};
  for (ButtonVisuals& button : buttons_visual_) button = ButtonVisuals{};
  for (Slot& slot : lines_) slot = Slot{};
  for (RowHolders& row : rows_) row = RowHolders{};
  offer_ = Offer{};
  logo_ = Piece{};
  title_ = Piece{};
  version_ = Piece{};
  close_ = Close{};
  DropAbout();
  layer_alpha_ = AnimFloat{};
  heading_veil_effect_.Reset();
  heading_veil_.Reset();
  panel_effect_.Reset();
  panel_root_.Reset();
  scene_.Reset();
  background_.Reset();
  fading_.Reset();
  layer_effect_.Reset();
  layer_.Reset();
  root_.Reset();
  target_.Reset();
  compositor_.Shutdown();
  return exit_code_;
}

void SetupWindow::ApplyFrameTheme() {
  const BOOL dark = light_ ? FALSE : TRUE;
  DwmSetWindowAttribute(window_, kDarkModeAttribute, &dark, sizeof(dark));
  if (IsWindows11()) {
    const COLORREF border = ToColorRef(frame().border);
    DwmSetWindowAttribute(window_, kBorderColorAttribute, &border, sizeof(border));
  }
}

void SetupWindow::LoadIcons() {
  const UINT dpi = GetDpiForWindow(window_);
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  HICON large_icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetricsForDpi(SM_CXICON, dpi),
                                                   GetSystemMetricsForDpi(SM_CYICON, dpi), 0));
  HICON small_icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetricsForDpi(SM_CXSMICON, dpi),
                                                   GetSystemMetricsForDpi(SM_CYSMICON, dpi), 0));
  SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(large_icon));
  SendMessageW(window_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small_icon));
  if (icon_big_ != nullptr) DestroyIcon(icon_big_);
  if (icon_small_ != nullptr) DestroyIcon(icon_small_);
  icon_big_ = large_icon;
  icon_small_ = small_icon;
}

// The window is all client area, centered in `work` or kept at `top_left`.
void SetupWindow::FitWindow(const RECT* work, const POINT* top_left) {
  int x = 0;
  int y = 0;
  if (top_left != nullptr) {
    x = top_left->x;
    y = top_left->y;
  } else {
    x = (work->left + work->right - client_width_) / 2;
    y = std::max<int>(work->top, (work->top + work->bottom - client_height_) / 2);
  }
  SetWindowPos(window_, nullptr, x, y, client_width_, client_height_, SWP_NOZORDER | SWP_NOACTIVATE);
}

// Where Settings was last left, while that is on the window's monitor; otherwise a share of the work area there,
// centered.
RECT SetupWindow::SettingsRect() const {
  const HMONITOR here = MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST);
  if (!IsRectEmpty(&settings_rect_) && MonitorFromRect(&settings_rect_, MONITOR_DEFAULTTONULL) == here) return settings_rect_;
  MONITORINFO monitor{sizeof(monitor)};
  GetMonitorInfoW(here, &monitor);
  const RECT& work = monitor.rcWork;
  const float work_width = static_cast<float>(work.right - work.left);
  const float work_height = static_cast<float>(work.bottom - work.top);
  const float height = std::min(std::max(work_height * config::kSettingsHeightShare, config::kSettingsMinHeight * scale_),
                                work_height * config::kSettingsMaxShare);
  float width = std::min(std::max(work_width * config::kSettingsWidthShare, config::kSettingsMinWidth * scale_),
                         work_width * config::kSettingsMaxShare);
  width = std::min(width, height * config::kSettingsMaxAspect);
  const int w = static_cast<int>(std::lround(width));
  const int h = static_cast<int>(std::lround(height));
  const int x = work.left + (work.right - work.left - w) / 2;
  const int y = work.top + (work.bottom - work.top - h) / 2;
  return RECT{x, y, x + w, y + h};
}

void SetupWindow::BuildSlot(Slot& slot, IDCompositionVisual* parent) {
  for (int i = 0; i < 2; ++i) {
    slot.visual[i] = compositor_.CreateVisual();
    slot.effect[i] = compositor_.CreateEffectGroup();
    slot.visual[i]->SetEffect(slot.effect[i].Get());
    parent->AddVisual(slot.visual[i].Get(), FALSE, nullptr);
    slot.alpha[i].Bind(slot.effect[i].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    slot.alpha[i].Snap(0.0f);
  }
  slot.active = 0;
}

void SetupWindow::ShowText(Slot& slot, const TextLine& line, bool animate) {
  const int next = animate ? 1 - slot.active : slot.active;
  IDCompositionVisual* visual = slot.visual[next].Get();
  visual->SetContent(line.image ? compositor_.CreateSurface(line.image, false).Get() : nullptr);
  const float left = slot.left ? slot.x - line.origin : slot.x - line.advance * 0.5f - line.origin;
  const float top = slot.left ? slot.y - (line.baseline - line.cap_height * 0.5f) : slot.y - line.baseline;
  visual->SetOffsetX(std::round(left));
  visual->SetOffsetY(std::round(top));
  if (animate) {
    const TimeBase now = compositor_.Now();
    slot.alpha[next].To(device(), now, 1.0f, config::kSetupFade);
    slot.alpha[slot.active].To(device(), now, 0.0f, config::kSetupFade);
  } else {
    slot.alpha[next].Snap(1.0f);
    slot.alpha[1 - next].Snap(0.0f);
  }
  slot.active = next;
}

TextLine SetupWindow::LineText(const Slot& slot, const std::wstring& text) const {
  return RenderText(text.c_str(), slot.pixels, slot.color, TextFace(slot.color));
}

TextLine SetupWindow::ButtonText(const ButtonState& state, int pixels) const {
  const uint32_t ink = Colors(state.look).ink;
  const TextStyle style{config::kLabelFaces, ARRAYSIZE(config::kLabelFaces), FW_NORMAL, false, InkPower(ink)};
  return RenderText(state.text.c_str(), pixels, ink, style);
}

// Everything is drawn again at the current scale and theme, and placed where the current state has it. With `fade` the
// new drawing fades in over the old.
void SetupWindow::Rebuild(bool fade) {
  hover_ = -1;
  close_hover_ = false;
  close_pressed_ = false;
  chrome_hover_ = Chrome::kNone;
  chrome_pressed_ = Chrome::kNone;
  heading_veil_alpha_ = AnimFloat{};
  heading_veil_effect_.Reset();
  heading_veil_.Reset();
  panel_alpha_ = AnimFloat{};
  panel_effect_.Reset();
  ComPtr<IDCompositionVisual> old = layer_;
  layer_ = compositor_.CreateVisual();
  layer_effect_ = compositor_.CreateEffectGroup();
  layer_->SetEffect(layer_effect_.Get());
  layer_alpha_ = AnimFloat{};
  layer_alpha_.Bind(layer_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  root_->AddVisual(layer_.Get(), FALSE, nullptr);
  background_ = compositor_.CreateVisual();
  layer_->AddVisual(background_.Get(), FALSE, nullptr);
  scene_ = compositor_.CreateVisual();
  layer_->AddVisual(scene_.Get(), FALSE, nullptr);
  panel_ready_ = false;
  if (view_ == View::kAbout) {
    BuildAbout();
  } else {
    BuildSettings();
  }
  FillBackground();
  BuildClose();

  if (fading_ != nullptr) {
    root_->RemoveVisual(fading_.Get());
    fading_.Reset();
  }
  if (old != nullptr && fade) {
    fading_ = old;
    layer_alpha_.Snap(0.0f);
    layer_alpha_.To(device(), compositor_.Now(), 1.0f, config::kSettingsTheme);
    SetTimer(window_, kFadeTimer, Milliseconds(SpringSettleTime(config::kSettingsTheme)), nullptr);
  } else {
    layer_alpha_.Snap(1.0f);
    if (old != nullptr) root_->RemoveVisual(old.Get());
  }
  compositor_.Commit();
  if (view_ == View::kAbout && panel_ != nullptr) PostMessageW(window_, kMsgPrepare, 0, 0);
}

// Larger than the client area, so that no edge shows while the frame catches up with a new size.
void SetupWindow::FillBackground() {
  const float margin = Px(64.0f);
  background_->RemoveAllVisuals();
  background_->AddVisual(compositor_.CreateSolidVisual(Argb(palette().body), client_width_ + margin, client_height_ + margin).Get(), FALSE,
                         nullptr);
}

void SetupWindow::BuildPiece(Piece& piece, const Image& image, float x, float y) {
  piece = Piece{};
  piece.visual = compositor_.CreateVisual();
  piece.visual->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
  piece.effect = compositor_.CreateEffectGroup();
  piece.visual->SetEffect(piece.effect.Get());
  piece.scale = compositor_.CreateScale();
  piece.visual->SetTransform(piece.scale.Get());
  scene_->AddVisual(piece.visual.Get(), FALSE, nullptr);
  piece.x.Bind(piece.visual.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX));
  piece.y.Bind(piece.visual.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));
  piece.size.Bind(piece.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  piece.size.Bind(piece.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));
  piece.alpha.Bind(piece.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  SetPiece(piece, image);
  piece.x.Snap(std::round(x));
  piece.y.Snap(std::round(y));
  piece.size.Snap(1.0f);
  piece.alpha.Snap(1.0f);
}

void SetupWindow::SetPiece(Piece& piece, const Image& image) {
  piece.visual->SetContent(image ? compositor_.CreateSurface(image, false).Get() : nullptr);
}

SetupWindow::Heading SetupWindow::MakeHeading() const {
  const config::SetupPalette& colors = palette();
  Heading heading;
  const float logo = Px(config::kHeaderLogo);
  const float left = Px(config::kSectionsLeft) - LogoInset(static_cast<int>(logo));
  const float top = Px(config::kHeaderTop);
  heading.pen = left + logo + Px(config::kHeaderGap);
  heading.title_baseline = top + Px(config::kHeaderTitleBaseline);
  heading.version_baseline = top + Px(config::kHeaderLineBaseline);
  heading.logo = RenderLogo(static_cast<int>(logo));
  heading.logo_at = POINT{static_cast<LONG>(left), static_cast<LONG>(top)};
  heading.title = RenderTitle(static_cast<int>(Px(config::kHeaderTitleSize)), colors.title);
  heading.title_at = POINT{std::lround(heading.pen - heading.title.origin), std::lround(heading.title_baseline - heading.title.baseline)};
  heading.version = RenderText(VersionText().c_str(), static_cast<int>(Px(config::kHeaderLineSize)), colors.text, TextFace(colors.text));
  heading.version_at = POINT{std::lround(heading.pen - heading.version.origin), std::lround(heading.version_baseline - heading.version.baseline)};
  return heading;
}

// The icon over the title, the two lines, and the buttons, below the band that carries the window.
SetupWindow::AboutLayout SetupWindow::LayoutAbout() const {
  AboutLayout layout;
  const float band = Px(config::kCaptionHeight);
  layout.logo_size = static_cast<int>(Px(config::kSetupLogoSize));
  layout.title = RenderTitle(static_cast<int>(Px(config::kSetupTitleSize)), palette().title);
  layout.width = static_cast<int>(Px(config::kSetupWidth));
  layout.logo_top = band + Px(config::kSetupLogoTop);
  layout.title_baseline = std::round(layout.logo_top + layout.logo_size + Px(config::kSetupTitleGap) + layout.title.cap_height);
  layout.baselines[0] = layout.title_baseline + Px(config::kSetupFirstLineGap);
  layout.baselines[1] = layout.baselines[0] + Px(config::kSetupLineGap);
  const int button_width = static_cast<int>(Px(config::kSetupButtonWidth));
  const int button_height = static_cast<int>(Px(config::kSetupButtonHeight));
  int top = static_cast<int>(layout.baselines[1] + Px(config::kSetupButtonGap));
  const int left = (layout.width - button_width) / 2;
  for (int i = 0; i < button_count(); ++i) {
    layout.rects[i] = RECT{left, top, left + button_width, top + button_height};
    top += button_height + static_cast<int>(Px(config::kSetupButtonSpacing));
  }
  LONG bottom = layout.rects[button_count() - 1].bottom;
  if (offering_) {
    layout.offer = RECT{left, top, left + button_width, top + button_height};
    bottom = layout.offer.bottom;
  }
  layout.height = static_cast<int>(bottom + Px(config::kSetupBottom));
  return layout;
}

void SetupWindow::BuildAbout() {
  const AboutLayout layout = LayoutAbout();
  client_width_ = layout.width;
  client_height_ = layout.height;
  BuildAboutBody(layout);

  if (panel_ != nullptr) {
    panel_root_ = compositor_.CreateVisual();
    scene_->AddVisual(panel_root_.Get(), FALSE, nullptr);
  }

  const TextLine& title = layout.title;
  BuildPiece(logo_, RenderLogo(layout.logo_size), (layout.width - layout.logo_size) * 0.5f, layout.logo_top);
  logo_.advance = static_cast<float>(layout.logo_size);
  BuildPiece(title_, title.image, (layout.width - title.advance) * 0.5f - title.origin, layout.title_baseline - title.baseline);
  title_.origin = title.origin;
  title_.baseline = title.baseline;
  title_.advance = title.advance;
  BuildPiece(version_, Image{}, 0.0f, 0.0f);
  version_.alpha.Snap(0.0f);
  const LONG title_left = std::lround((layout.width - title.advance) * 0.5f);
  about_title_ = RECT{title_left, std::lround(layout.title_baseline - title.cap_height), title_left + std::lround(title.advance),
                      std::lround(layout.title_baseline)};
}

// What only the About view shows: the two lines and the buttons, in a visual that fades and moves as one.
void SetupWindow::BuildAboutBody(const AboutLayout& layout) {
  const config::SetupPalette& colors = palette();
  DropAbout();
  about_ = compositor_.CreateVisual();
  about_effect_ = compositor_.CreateEffectGroup();
  about_->SetEffect(about_effect_.Get());
  about_scale_ = compositor_.CreateScale();
  about_scale_->SetCenterX(layout.width * 0.5f);
  about_scale_->SetCenterY(layout.height * 0.5f);
  about_->SetTransform(about_scale_.Get());
  scene_->AddVisual(about_.Get(), FALSE, nullptr);
  about_alpha_.Bind(about_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  about_shrink_.Bind(about_scale_.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  about_shrink_.Bind(about_scale_.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));
  about_x_.Bind(about_.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX));
  about_y_.Bind(about_.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));
  about_alpha_.Snap(1.0f);
  about_shrink_.Snap(1.0f);
  about_x_.Snap(0.0f);
  about_y_.Snap(0.0f);

  for (int i = 0; i < 2; ++i) {
    lines_[i] = Slot{};
    lines_[i].x = layout.width * 0.5f;
    lines_[i].y = layout.baselines[i];
    lines_[i].pixels = static_cast<int>(Px(config::kSetupLineSize));
    lines_[i].color = colors.text;
    BuildSlot(lines_[i], about_.Get());
    ShowText(lines_[i], LineText(lines_[i], line_text_[i]), false);
  }
  for (int i = 0; i < button_count(); ++i) BuildButton(i, layout.rects[i], about_.Get(), static_cast<int>(Px(config::kSetupButtonFontSize)));
  if (offering_) BuildOffer(layout);
}

// The row under Done: its words at Done's left edge, its switch, drawn as Settings draws one, at Done's right.
void SetupWindow::BuildOffer(const AboutLayout& layout) {
  const config::SettingsPalette& colors = frame();
  const RECT& rect = layout.offer;
  const float row_width = static_cast<float>(rect.right - rect.left);
  const float row_height = static_cast<float>(rect.bottom - rect.top);
  const float width = Px(config::kSwitchWidth);
  const float height = Px(config::kSwitchHeight);
  const float knob = Px(config::kSwitchKnob);
  const float inset = std::round((height - knob) * 0.5f);
  const float radius = Px(config::kSwitchRadius);
  const float left = row_width - width;
  const float top = std::round((row_height - height) * 0.5f);

  offer_ = Offer{};
  offer_.rect = rect;
  offer_.root = compositor_.CreateVisual();
  offer_.root->SetOffsetX(static_cast<float>(rect.left));
  offer_.root_effect = compositor_.CreateEffectGroup();
  offer_.root->SetEffect(offer_.root_effect.Get());
  about_->AddVisual(offer_.root.Get(), FALSE, nullptr);
  offer_.shown.Bind(offer_.root_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  offer_.rise.Bind(offer_.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), static_cast<float>(rect.top));

  const TextLine label = RenderText(config::kSetupOpenPanel, static_cast<int>(Px(config::kSetupLineSize)), palette().title, TextFace(palette().title));
  ComPtr<IDCompositionVisual> words = compositor_.CreateVisual();
  words->SetContent(compositor_.CreateSurface(label.image, false).Get());
  words->SetOffsetX(std::round(-label.origin));
  words->SetOffsetY(std::round(row_height * 0.5f - (label.baseline - label.cap_height * 0.5f)));
  offer_.root->AddVisual(words.Get(), FALSE, nullptr);
  const float label_top = std::round(rect.top + (row_height - label.cap_height) * 0.5f);
  offer_.label = RECT{rect.left, std::lround(label_top - label.cap_height * 0.3f), rect.left + std::lround(label.advance),
                      std::lround(label_top + label.cap_height * 1.3f)};

  // The track and its lit face, and in its clip the knob, which stretches while pressed and slides across.
  ComPtr<IDCompositionVisual> track = compositor_.CreateVisual();
  ComPtr<IDCompositionRectangleClip> track_clip = compositor_.CreateClip();
  track_clip->SetLeft(0.0f);
  track_clip->SetTop(0.0f);
  track_clip->SetRight(width);
  track_clip->SetBottom(height);
  SetClipRadii(track_clip.Get(), radius, nullptr);
  track->SetClip(track_clip.Get());
  track->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  track->SetOffsetX(left);
  track->SetOffsetY(top);
  offer_.root->AddVisual(track.Get(), FALSE, nullptr);
  track->AddVisual(compositor_.CreateSolidVisual(Argb(colors.off), width, height).Get(), FALSE, nullptr);
  ComPtr<IDCompositionVisual> lit = compositor_.CreateSolidVisual(Argb(colors.on), width, height);
  offer_.lit_effect[0] = compositor_.CreateEffectGroup();
  lit->SetEffect(offer_.lit_effect[0].Get());
  track->AddVisual(lit.Get(), FALSE, nullptr);
  ComPtr<IDCompositionVisual> knob_visual = compositor_.CreateVisual();
  offer_.knob_clip = compositor_.CreateClip();
  offer_.knob_clip->SetTop(inset);
  offer_.knob_clip->SetBottom(inset + knob);
  SetClipRadii(offer_.knob_clip.Get(), std::max(radius - inset, 1.0f), nullptr);
  knob_visual->SetClip(offer_.knob_clip.Get());
  knob_visual->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  knob_visual->AddVisual(compositor_.CreateSolidVisual(Argb(colors.off_knob), width, height).Get(), FALSE, nullptr);
  ComPtr<IDCompositionVisual> knob_lit = compositor_.CreateSolidVisual(Argb(colors.on_knob), width, height);
  offer_.lit_effect[1] = compositor_.CreateEffectGroup();
  knob_lit->SetEffect(offer_.lit_effect[1].Get());
  knob_visual->AddVisual(knob_lit.Get(), FALSE, nullptr);
  track->AddVisual(knob_visual.Get(), FALSE, nullptr);
  offer_.rest_left[0] = inset;
  offer_.rest_right[0] = inset + knob;
  offer_.rest_left[1] = width - inset - knob;
  offer_.rest_right[1] = width - inset;
  offer_.stretch = Px(config::kSwitchStretch);
  offer_.lit.Bind(offer_.lit_effect[0].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  offer_.lit.Bind(offer_.lit_effect[1].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  offer_.left.Bind(offer_.knob_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetLeft));
  offer_.right.Bind(offer_.knob_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  const int state = open_settings_ ? 1 : 0;
  offer_.lit.Snap(open_settings_ ? 1.0f : 0.0f);
  offer_.left.Snap(offer_.rest_left[state]);
  offer_.right.Snap(offer_.rest_right[state]);

  // The ring the keyboard puts around the switch, as around a button.
  const float gap = Px(config::kSetupFocusGap);
  const float stroke = std::max(Px(config::kSetupFocusStroke), 1.0f);
  ComPtr<IDCompositionVisual> ring = compositor_.CreateVisual();
  ring->SetContent(compositor_.CreateSurface(RenderRoundedOutline(static_cast<int>(width + (gap + stroke) * 2.0f), static_cast<int>(height + (gap + stroke) * 2.0f),
                                                                  radius + gap + stroke, stroke, palette().focus),
                                             false)
                       .Get());
  ring->SetOffsetX(left - gap - stroke);
  ring->SetOffsetY(top - gap - stroke);
  offer_.ring_effect = compositor_.CreateEffectGroup();
  ring->SetEffect(offer_.ring_effect.Get());
  offer_.root->AddVisual(ring.Get(), FALSE, nullptr);
  offer_.ring.Bind(offer_.ring_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  offer_.ring.Snap(focus_shown_ && focus_ == button_count() ? 1.0f : 0.0f);
  offer_.shown.Snap(1.0f);
  offer_.rise.Snap(0.0f);
}

bool SetupWindow::OverOffer(POINT point) const {
  return offering_ && view_ == View::kAbout && !moving_ && PtInRect(&offer_.rect, point) != FALSE;
}

// Held, the knob stretches toward the other end; let go, it rests at the end its state has, lit when on.
void SetupWindow::SlideOffer(bool down) {
  const TimeBase now = compositor_.Now();
  const int state = open_settings_ ? 1 : 0;
  float left = offer_.rest_left[state];
  float right = offer_.rest_right[state];
  if (down && open_settings_) left -= offer_.stretch;
  if (down && !open_settings_) right += offer_.stretch;
  const bool rightward = right > offer_.right.target() || left > offer_.left.target();
  offer_.left.To(device(), now, left, rightward ? config::kSwitchTrailing : config::kSwitchLeading);
  offer_.right.To(device(), now, right, rightward ? config::kSwitchLeading : config::kSwitchTrailing);
  offer_.lit.To(device(), now, open_settings_ ? 1.0f : 0.0f, config::kSwitchColor);
  compositor_.Commit();
}

// Installed, the window grows by the row under Done, which rises in as it does, its top kept where it is unless the
// work area ends first. Settings is laid out ahead, for Done to open it at once.
void SetupWindow::GrowForOffer() {
  offering_ = true;
  open_settings_ = true;
  panel_ = std::make_unique<SettingsPanel>(compositor_, static_cast<SettingsPanel::Host&>(*this));
  panel_root_ = compositor_.CreateVisual();
  scene_->AddVisual(panel_root_.Get(), TRUE, about_.Get());
  const AboutLayout layout = LayoutAbout();
  BuildOffer(layout);
  about_scale_->SetCenterY(layout.height * 0.5f);
  client_height_ = layout.height;
  about_height_ = layout.height;

  GetWindowRect(window_, &from_);
  MONITORINFO monitor{sizeof(monitor)};
  GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor);
  const RECT& work = monitor.rcWork;
  const int top = std::clamp<int>(from_.top, work.top, std::max<int>(work.top, work.bottom - layout.height));
  to_ = RECT{from_.left, top, from_.right, top + layout.height};
  move_ = Move::kGrow;
  moving_ = MotionWanted();
  cloaked_ = false;
  if (moving_ && BeginStage()) {
    offer_.shown.Snap(0.0f);
    offer_.rise.Snap(Px(config::kSettingsRise));
    compositor_.Commit();
    SetTimer(window_, kStageTimer, kFrameWaitMs, nullptr);
    return;
  }
  moving_ = false;
  FillBackground();
  compositor_.Commit();
  SetWindowPos(window_, nullptr, to_.left, to_.top, to_.right - to_.left, to_.bottom - to_.top, SWP_NOZORDER | SWP_NOACTIVATE);
  PostMessageW(window_, kMsgPrepare, 0, 0);
}

// Done, with the row's switch on: the window becomes the About window that Screenshot Toolkit now opens as, and opens
// into Settings from where it is, so that going back finds the About window.
void SetupWindow::BecomeAbout() {
  mode_ = SetupWindowMode::kAbout;
  phase_ = Phase::kIdle;
  offering_ = false;
  focus_ = 0;
  running_ = IsApplicationRunning();
  buttons_[0] = {config::kSetupCheckUpdates, Look::kPrimary};
  SetTimer(window_, kStatusTimer, kStatusPollMs, nullptr);
  OpenSettings();
  SetLine(0, VersionText(), false);
  SetLine(1, running_ ? config::kSetupRunning : config::kSetupStopped, false);
  panel_->TextChanged();
  UpdateClose();
}

// Settings at the window's size: the heading in the corner, the panel, and the window's own rows in it.
void SetupWindow::BuildSettings() {
  DropAbout();
  panel_root_ = compositor_.CreateVisual();
  scene_->AddVisual(panel_root_.Get(), FALSE, nullptr);
  panel_->Build(panel_root_.Get(), SIZE{client_width_, client_height_}, scale_, light_, true, false);
  panel_ready_ = true;
  heading_ = MakeHeading();
  BuildHeadingVeil();
  BuildPiece(logo_, heading_.logo, static_cast<float>(heading_.logo_at.x), static_cast<float>(heading_.logo_at.y));
  BuildPiece(title_, heading_.title.image, static_cast<float>(heading_.title_at.x), static_cast<float>(heading_.title_at.y));
  BuildPiece(version_, heading_.version.image, static_cast<float>(heading_.version_at.x), static_cast<float>(heading_.version_at.y));
  PlaceRows();
}

// The update line and Check for Updates, and the running line and Quit or Quick Restart, both on General as rows'
// titles and buttons. Each is drawn in a holder of its own, at its holder's corner, which MoveRows puts where the page
// has it whenever the page is laid out.
void SetupWindow::PlaceRows() {
  using Place = SettingsPanel::Place;
  const Place button_places[2] = {Place::kUpdateButton, Place::kStatusButton};
  const int pixels = static_cast<int>(Px(config::kRowFontSize));
  const int label_pixels = static_cast<int>(Px(config::kControlFontSize));
  for (int i = 0; i < 2; ++i) {
    RowHolders& row = rows_[i];
    if (row.parent != nullptr) {
      row.parent->RemoveVisual(row.line.Get());
      row.parent->RemoveVisual(row.button.Get());
    }
    row = RowHolders{};
    row.line = compositor_.CreateVisual();
    row.button = compositor_.CreateVisual();
    lines_[i] = Slot{};
    lines_[i].left = true;
    lines_[i].pixels = pixels;
    lines_[i].color = palette().title;
    BuildSlot(lines_[i], row.line.Get());
    ShowText(lines_[i], LineText(lines_[i], line_text_[i]), false);
    const RECT place = panel_->PlaceRect(button_places[i]);
    BuildButton(i, RECT{0, 0, place.right - place.left, place.bottom - place.top}, row.button.Get(), label_pixels);
  }
  MoveRows();
}

// Out of the page as it was and into the page as it is now laid out. While sizing lays out only the page shown, and that
// isn't General, the rows wait outside it.
void SetupWindow::MoveRows() {
  using Place = SettingsPanel::Place;
  const Place line_places[2] = {Place::kUpdateLine, Place::kStatusLine};
  const Place button_places[2] = {Place::kUpdateButton, Place::kStatusButton};
  for (int i = 0; i < 2; ++i) {
    RowHolders& row = rows_[i];
    if (row.parent != nullptr) {
      row.parent->RemoveVisual(row.line.Get());
      row.parent->RemoveVisual(row.button.Get());
    }
    row.parent = panel_->PlaceParent(line_places[i]);
    if (row.parent == nullptr) continue;
    const RECT line = panel_->PlaceRect(line_places[i]);
    row.line->SetOffsetX(line.left + Px(config::kRowInset));
    row.line->SetOffsetY(std::round((line.top + line.bottom) * 0.5f));
    const RECT button = panel_->PlaceRect(button_places[i]);
    row.button->SetOffsetX(static_cast<float>(button.left));
    row.button->SetOffsetY(static_cast<float>(button.top));
    buttons_visual_[i].rect = button;
    row.parent->AddVisual(row.line.Get(), FALSE, nullptr);
    row.parent->AddVisual(row.button.Get(), FALSE, nullptr);
  }
}

void SetupWindow::DropAbout() {
  about_alpha_ = AnimFloat{};
  about_shrink_ = AnimFloat{};
  about_x_ = AnimFloat{};
  about_y_ = AnimFloat{};
  if (about_ != nullptr && scene_ != nullptr) scene_->RemoveVisual(about_.Get());
  about_.Reset();
  about_effect_.Reset();
  about_scale_.Reset();
}

// Drawn as Windows draws its own: red under the pointer, with a white cross.
void SetupWindow::BuildClose() {
  const float width = Px(config::kCloseWidth);
  const float height = Px(config::kCloseHeight);
  close_ = Close{};
  close_.root = compositor_.CreateVisual();
  scene_->AddVisual(close_.root.Get(), FALSE, nullptr);
  close_.x.Bind(close_.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX));

  ComPtr<IDCompositionVisual> face = compositor_.CreateSolidVisual(Argb(config::kCloseHover), width, height);
  close_.face_effect = compositor_.CreateEffectGroup();
  face->SetEffect(close_.face_effect.Get());
  close_.root->AddVisual(face.Get(), FALSE, nullptr);
  const int glyph = static_cast<int>(Px(config::kCloseGlyph));
  const float stroke = std::max(Px(config::kCloseStroke), 1.0f);
  auto cross = [&](uint32_t color, ComPtr<IDCompositionEffectGroup>& effect) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
    visual->SetContent(compositor_.CreateSurface(RenderCloseGlyph(glyph, stroke, color), false).Get());
    visual->SetOffsetX(std::round((width - glyph) * 0.5f));
    visual->SetOffsetY(std::round((height - glyph) * 0.5f));
    effect = compositor_.CreateEffectGroup();
    visual->SetEffect(effect.Get());
    close_.root->AddVisual(visual.Get(), FALSE, nullptr);
  };
  cross(palette().title, close_.ink_effect);
  cross(config::kCloseHoverInk, close_.lit_effect);
  close_.face.Bind(close_.face_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  close_.ink.Bind(close_.ink_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  close_.lit.Bind(close_.lit_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));

  // The arrow back sits just left of the cross, under a veil as a caption button's.
  close_.back = compositor_.CreateVisual();
  close_.back_effect = compositor_.CreateEffectGroup();
  close_.back->SetEffect(close_.back_effect.Get());
  scene_->AddVisual(close_.back.Get(), FALSE, nullptr);
  close_.x.Bind(close_.back.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), -width);
  ComPtr<IDCompositionVisual> veil = compositor_.CreateSolidVisual(Argb(palette().secondary.hover), width, height);
  close_.back_veil_effect = compositor_.CreateEffectGroup();
  veil->SetEffect(close_.back_veil_effect.Get());
  close_.back->AddVisual(veil.Get(), FALSE, nullptr);
  const int arrow = static_cast<int>(Px(config::kBackGlyph));
  ComPtr<IDCompositionVisual> glyph_visual = compositor_.CreateVisual();
  glyph_visual->SetContent(compositor_.CreateSurface(RenderBackGlyph(arrow, stroke, palette().title), false).Get());
  glyph_visual->SetOffsetX(std::round((width - arrow) * 0.5f));
  glyph_visual->SetOffsetY(std::round((height - arrow) * 0.5f));
  close_.back->AddVisual(glyph_visual.Get(), FALSE, nullptr);
  close_.back_shown.Bind(close_.back_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  close_.back_veil.Bind(close_.back_veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));

  close_.x.Snap(client_width_ - width);
  close_.face.Snap(0.0f);
  close_.lit.Snap(0.0f);
  close_.ink.Snap(CanClose() ? 1.0f : config::kCloseDisabledAlpha);
  close_.back_shown.Snap(view_ == View::kSettings ? 1.0f : 0.0f);
  close_.back_veil.Snap(0.0f);
}

// The icon with the title and version beside it, with room around them.
RECT SetupWindow::HeadingRect() const {
  const float pad = Px(config::kHeadingPad);
  const float logo = Px(config::kHeaderLogo);
  const float inset = LogoInset(static_cast<int>(logo));
  const float right = heading_.pen + std::max(heading_.title.advance, heading_.version.advance);
  return RECT{std::lround(heading_.logo_at.x + inset - pad), std::lround(heading_.logo_at.y + inset - pad), std::lround(right + pad),
              std::lround(heading_.logo_at.y + logo - inset + pad)};
}

// A veil under the heading while the pointer is on it, in the scene under everything else.
void SetupWindow::BuildHeadingVeil() {
  const RECT rect = HeadingRect();
  const float width = static_cast<float>(rect.right - rect.left);
  const float height = static_cast<float>(rect.bottom - rect.top);
  heading_veil_alpha_ = AnimFloat{};
  heading_veil_ = compositor_.CreateVisual();
  ComPtr<IDCompositionRectangleClip> clip = compositor_.CreateClip();
  clip->SetLeft(0.0f);
  clip->SetTop(0.0f);
  clip->SetRight(width);
  clip->SetBottom(height);
  SetClipRadii(clip.Get(), Px(config::kSectionRadius), nullptr);
  heading_veil_->SetClip(clip.Get());
  heading_veil_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  heading_veil_->SetOffsetX(static_cast<float>(rect.left));
  heading_veil_->SetOffsetY(static_cast<float>(rect.top));
  heading_veil_->AddVisual(compositor_.CreateSolidVisual(Argb(palette().secondary.hover), width, height).Get(), FALSE, nullptr);
  heading_veil_effect_ = compositor_.CreateEffectGroup();
  heading_veil_->SetEffect(heading_veil_effect_.Get());
  heading_veil_alpha_.Bind(heading_veil_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  heading_veil_alpha_.Snap(0.0f);
  scene_->AddVisual(heading_veil_.Get(), TRUE, nullptr);
}

SetupWindow::Chrome SetupWindow::ChromeAt(POINT point) const {
  if (mode_ != SetupWindowMode::kAbout || view_ != View::kSettings || moving_) return Chrome::kNone;
  const LONG width = static_cast<LONG>(Px(config::kCloseWidth));
  const RECT back{client_width_ - width * 2, 0, client_width_ - width, static_cast<LONG>(Px(config::kCloseHeight))};
  if (PtInRect(&back, point)) return Chrome::kBack;
  const RECT heading = HeadingRect();
  return PtInRect(&heading, point) ? Chrome::kHeading : Chrome::kNone;
}

void SetupWindow::SetChromeHover(Chrome over) {
  if (over == chrome_hover_) return;
  chrome_hover_ = over;
  UpdateChrome();
}

void SetupWindow::UpdateChrome() {
  const TimeBase now = compositor_.Now();
  const float hover = palette().secondary.hover_alpha;
  const auto alpha = [&](Chrome which) { return chrome_hover_ == which ? hover * (chrome_pressed_ == which ? 2.0f : 1.0f) : 0.0f; };
  if (close_.back != nullptr) close_.back_veil.To(device(), now, alpha(Chrome::kBack), config::kSetupHover);
  if (heading_veil_ != nullptr) heading_veil_alpha_.To(device(), now, alpha(Chrome::kHeading), config::kSetupHover);
  compositor_.Commit();
}

// Settings is sized by its edges, which take the pointer a few pixels in, the top's fewer, and more at the corners.
int SetupWindow::ResizeHit(POINT point) const {
  if (view_ != View::kSettings || moving_) return HTNOWHERE;
  const LONG edge = static_cast<LONG>(Px(config::kResizeEdge));
  const LONG top_edge = std::max<LONG>(edge / 2, 1);
  const LONG corner = static_cast<LONG>(Px(config::kResizeCorner));
  const bool left = point.x < edge;
  const bool right = point.x >= client_width_ - edge;
  const bool top = point.y < top_edge;
  const bool bottom = point.y >= client_height_ - edge;
  const bool near_left = point.x < corner;
  const bool near_right = point.x >= client_width_ - corner;
  const bool near_top = point.y < corner;
  const bool near_bottom = point.y >= client_height_ - corner;
  if ((top && near_left) || (left && near_top)) return HTTOPLEFT;
  if ((top && near_right) || (right && near_top)) return HTTOPRIGHT;
  if ((bottom && near_left) || (left && near_bottom)) return HTBOTTOMLEFT;
  if ((bottom && near_right) || (right && near_bottom)) return HTBOTTOMRIGHT;
  if (left) return HTLEFT;
  if (right) return HTRIGHT;
  if (top) return HTTOP;
  if (bottom) return HTBOTTOM;
  return HTNOWHERE;
}

// Only Settings has a sizing frame, which Windows needs to size the window by its edges.
void SetupWindow::SetResizable(bool resizable) {
  const LONG_PTR style = GetWindowLongPtrW(window_, GWL_STYLE);
  const LONG_PTR wanted = resizable ? (style | WS_THICKFRAME) : (style & ~static_cast<LONG_PTR>(WS_THICKFRAME));
  if (wanted == style) return;
  SetWindowLongPtrW(window_, GWL_STYLE, wanted);
  SetWindowPos(window_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// Settings follows its frame as it is sized: the background, the close button, and the page laid out again at each new
// size, in the commit that goes with it.
void SetupWindow::OnResized(int width, int height) {
  if (width <= 0 || height <= 0 || (width == client_width_ && height == client_height_)) return;
  client_width_ = width;
  client_height_ = height;
  FillBackground();
  close_.x.Snap(client_width_ - Px(config::kCloseWidth));
  Relayout(sizing_);
}

// Live, while an edge is dragged, only the page shown; once let go, all of it.
void SetupWindow::Relayout(bool live) {
  if (view_ != View::kSettings || moving_) return;
  if (panel_held_) {
    panel_held_ = false;
    panel_->OnCancel();
  }
  panel_->Build(panel_root_.Get(), SIZE{client_width_, client_height_}, scale_, light_, true, live);
  MoveRows();
  laid_out_live_ = live;
  compositor_.Commit();
}

// What a screen reader finds: the heading and the panel's text in Settings, the title and lines in the About window.
std::vector<ReadableText> SetupWindow::Readable() const {
  std::vector<ReadableText> lines;
  if (moving_) return lines;
  if (view_ == View::kSettings && panel_ != nullptr) {
    const auto spot = [](const TextLine& line, POINT at) {
      return RECT{at.x, at.y, at.x + line.image.width(), at.y + line.image.height()};
    };
    lines.push_back(ReadableText{config::kSetupTitleUpright + std::wstring(config::kSetupTitleItalic), spot(heading_.title, heading_.title_at), 0, false});
    lines.push_back(ReadableText{VersionText(), spot(heading_.version, heading_.version_at), 0, false});
    for (ReadableText& line : panel_->Readable()) lines.push_back(std::move(line));
    return lines;
  }
  lines.push_back(ReadableText{config::kSetupTitleUpright + std::wstring(config::kSetupTitleItalic), about_title_, 0, false});
  for (int i = 0; i < 2; ++i) {
    const Slot& slot = lines_[i];
    const std::wstring& text = line_text_[i];
    if (text.empty()) continue;
    const float width = MeasureText(text.c_str(), slot.pixels, TextFace(slot.color));
    lines.push_back(ReadableText{text,
                                 RECT{std::lround(slot.x - width * 0.5f), std::lround(slot.y - slot.pixels), std::lround(slot.x + width * 0.5f),
                                      std::lround(slot.y + slot.pixels * 0.3f)},
                                 0, false});
  }
  if (offering_) lines.push_back(ReadableText{config::kSetupOpenPanel, offer_.label, 0, false});
  return lines;
}

std::wstring SetupWindow::PlaceText(SettingsPanel::Place place) const {
  return line_text_[place == SettingsPanel::Place::kUpdateLine ? 0 : 1];
}

IDCompositionVisual* SetupWindow::PlaceInk(SettingsPanel::Place place) const {
  return rows_[place == SettingsPanel::Place::kUpdateLine ? 0 : 1].line.Get();
}

bool SetupWindow::OverClose(POINT point) const {
  const RECT rect{static_cast<LONG>(client_width_ - Px(config::kCloseWidth)), 0, client_width_, static_cast<LONG>(Px(config::kCloseHeight))};
  return PtInRect(&rect, point) != FALSE;
}

void SetupWindow::SetCloseHover(bool over) {
  if (over == close_hover_) return;
  close_hover_ = over;
  UpdateClose();
}

void SetupWindow::UpdateClose() {
  if (close_.root == nullptr) return;
  const TimeBase now = compositor_.Now();
  const bool lit = close_hover_ && CanClose();
  close_.face.To(device(), now, lit ? (close_pressed_ ? config::kClosePressAlpha : 1.0f) : 0.0f, config::kCloseHoverFade);
  close_.lit.To(device(), now, lit ? 1.0f : 0.0f, config::kCloseHoverFade);
  close_.ink.To(device(), now, lit ? 0.0f : CanClose() ? 1.0f : config::kCloseDisabledAlpha, config::kCloseHoverFade);
  compositor_.Commit();
}

void SetupWindow::BuildButton(int index, const RECT& rect, IDCompositionVisual* parent, int label_pixels) {
  ButtonVisuals& b = buttons_visual_[index];
  b = ButtonVisuals{};
  b.rect = rect;
  b.label_pixels = label_pixels;
  const ButtonState& state = buttons_[index];
  const config::SetupButtonColors& colors = Colors(state.look);
  const float w = ButtonWidth(index);
  const float h = ButtonHeight(index);
  const bool bar = bar_ && index == 0;

  b.root = compositor_.CreateVisual();
  b.root->SetOffsetX(static_cast<float>(rect.left));
  b.root->SetOffsetY(static_cast<float>(rect.top));
  b.root->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  b.root_effect = compositor_.CreateEffectGroup();
  b.root->SetEffect(b.root_effect.Get());
  b.shown.Bind(b.root_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  b.scale = compositor_.CreateScale();
  b.scale->SetCenterX(w * 0.5f);
  b.scale->SetCenterY(h * 0.5f);
  b.root->SetTransform(b.scale.Get());
  b.clip = compositor_.CreateClip();
  b.clip->SetLeft(0.0f);
  b.clip->SetRight(w);
  b.root->SetClip(b.clip.Get());
  parent->AddVisual(b.root.Get(), FALSE, nullptr);

  auto layer = [&](uint32_t color, ComPtr<IDCompositionEffectGroup>& effect, AnimFloat& alpha) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateSolidVisual(Argb(color), w, h);
    effect = compositor_.CreateEffectGroup();
    visual->SetEffect(effect.Get());
    b.root->AddVisual(visual.Get(), FALSE, nullptr);
    alpha.Bind(effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    return visual;
  };
  for (int i = 0; i < 2; ++i) b.face[i] = layer(colors.face, b.face_effect[i], b.face_alpha[i]);
  b.track = layer(palette().track, b.track_effect, b.track_alpha);

  b.fill = compositor_.CreateVisual();
  b.fill_clip = compositor_.CreateClip();
  b.fill_clip->SetLeft(0.0f);
  b.fill_clip->SetTop(0.0f);
  b.fill_clip->SetBottom(h);
  b.fill->SetClip(b.fill_clip.Get());
  b.fill_effect = compositor_.CreateEffectGroup();
  b.fill->SetEffect(b.fill_effect.Get());
  b.fill->AddVisual(compositor_.CreateSolidVisual(Argb(palette().progress), w, h).Get(), FALSE, nullptr);
  b.root->AddVisual(b.fill.Get(), FALSE, nullptr);
  b.fill_alpha.Bind(b.fill_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  b.fill_right.Bind(b.fill_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));

  b.veil = layer(colors.hover, b.veil_effect, b.veil_alpha);
  BuildSlot(b.label, b.root.Get());

  b.top.Bind(b.clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetTop));
  b.bottom.Bind(b.clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom));
  b.radius.Bind(b.clip.Get(), SetClipRadii);
  b.press.Bind(b.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  b.press.Bind(b.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));

  const float gap = Px(config::kSetupFocusGap);
  const float stroke = std::max(Px(config::kSetupFocusStroke), 1.0f);
  const int ring_width = static_cast<int>(w + (gap + stroke) * 2.0f);
  const int ring_height = static_cast<int>(h + (gap + stroke) * 2.0f);
  b.ring = compositor_.CreateVisual();
  const float corner = Px(config::kControlRadius);
  b.ring->SetContent(compositor_.CreateSurface(RenderRoundedOutline(ring_width, ring_height, corner + gap + stroke, stroke, palette().focus), false).Get());
  b.ring->SetOffsetX(rect.left - gap - stroke);
  b.ring->SetOffsetY(rect.top - gap - stroke);
  b.ring_effect = compositor_.CreateEffectGroup();
  b.ring->SetEffect(b.ring_effect.Get());
  parent->AddVisual(b.ring.Get(), FALSE, nullptr);
  b.ring_alpha.Bind(b.ring_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));

  const float thickness = Px(config::kSetupProgressHeight);
  const float bar_top = std::round((h - thickness) * 0.5f);
  b.face_alpha[0].Snap(1.0f);
  b.face_alpha[1].Snap(0.0f);
  b.track_alpha.Snap(bar ? 1.0f : 0.0f);
  b.fill_alpha.Snap(bar ? 1.0f : 0.0f);
  b.fill_right.Snap(bar ? progress_ * w : 0.0f);
  b.veil_alpha.Snap(0.0f);
  b.press.Snap(1.0f);
  b.ring_alpha.Snap(focus_shown_ && focus_ == index && Reachable(index) ? 1.0f : 0.0f);
  b.shown.Snap(hidden_[index] ? 0.0f : 1.0f);
  b.top.Snap(bar ? bar_top : 0.0f);
  b.bottom.Snap(bar ? bar_top + thickness : h);
  b.radius.Snap(bar ? thickness * 0.5f : corner);

  const TextLine label = ButtonText(state, label_pixels);
  b.label_baseline = std::round((h + label.cap_height) * 0.5f);
  b.label.x = w * 0.5f;
  b.label.y = b.label_baseline;
  ShowText(b.label, label, false);
  if (bar) b.label.alpha[b.label.active].Snap(0.0f);
}

void SetupWindow::SetLine(int index, const std::wstring& text, bool animate) {
  if (text == line_text_[index]) return;
  line_text_[index] = text;
  ShowText(lines_[index], LineText(lines_[index], text), animate);
  if (view_ == View::kSettings && !moving_ && panel_ != nullptr) panel_->TextChanged();
  compositor_.Commit();
}

void SetupWindow::SetButton(int index, const std::wstring& text, Look look, bool always) {
  ButtonState& state = buttons_[index];
  ButtonVisuals& b = buttons_visual_[index];
  const bool restyled = look != state.look;
  if (!restyled && text == state.text && !always) return;
  if (restyled) {
    const TimeBase now = compositor_.Now();
    const int next = 1 - b.face_active;
    b.face[next]->SetContent(compositor_.SolidColor(Argb(Colors(look).face)));
    b.face_alpha[next].To(device(), now, 1.0f, config::kSetupFade);
    b.face_alpha[b.face_active].To(device(), now, 0.0f, config::kSetupFade);
    b.face_active = next;
    b.veil->SetContent(compositor_.SolidColor(Argb(Colors(look).hover)));
  }
  state = {text, look};
  ShowText(b.label, ButtonText(state, b.label_pixels), true);
  compositor_.Commit();
}

void SetupWindow::FoldIntoBar() {
  ButtonVisuals& b = buttons_visual_[0];
  const TimeBase now = compositor_.Now();
  const float h = ButtonHeight(0);
  const float thickness = Px(config::kSetupProgressHeight);
  const float bar_top = std::round((h - thickness) * 0.5f);
  bar_ = true;
  progress_ = 0.0f;
  b.top.To(device(), now, bar_top, config::kSetupMorph);
  b.bottom.To(device(), now, bar_top + thickness, config::kSetupMorph);
  b.radius.To(device(), now, thickness * 0.5f, config::kSetupMorph);
  b.track_alpha.To(device(), now, 1.0f, config::kSetupFade);
  b.label.alpha[b.label.active].To(device(), now, 0.0f, config::kSetupFade);
  b.veil_alpha.To(device(), now, 0.0f, config::kSetupHover);
  b.press.To(device(), now, 1.0f, config::kSetupPress);
  b.fill_right.Snap(0.0f);
  b.fill_alpha.Snap(1.0f);
  compositor_.Commit();
}

void SetupWindow::UnfoldFromBar(const std::wstring& text, Look look) {
  ButtonVisuals& b = buttons_visual_[0];
  const TimeBase now = compositor_.Now();
  const float h = ButtonHeight(0);
  bar_ = false;
  b.top.To(device(), now, 0.0f, config::kSetupMorph);
  b.bottom.To(device(), now, h, config::kSetupMorph);
  b.radius.To(device(), now, Px(config::kControlRadius), config::kSetupMorph);
  b.track_alpha.To(device(), now, 0.0f, config::kSetupFade);
  b.fill_alpha.To(device(), now, 0.0f, config::kSetupFade);
  SetButton(0, text, look, true);
}

void SetupWindow::SetProgress(float fraction) {
  progress_ = std::max(progress_, std::clamp(fraction, 0.0f, 1.0f));
  buttons_visual_[0].fill_right.To(device(), compositor_.Now(), progress_ * ButtonWidth(0), config::kSetupProgress);
  compositor_.Commit();
}

// In Settings the window's buttons sit in the page, which scrolls.
int SetupWindow::HitTest(POINT point) const {
  if (view_ == View::kSettings && panel_ != nullptr) point = panel_->ToContent(point);
  for (int i = 0; i < button_count(); ++i) {
    if (Reachable(i) && PtInRect(&buttons_visual_[i].rect, point)) return i;
  }
  return -1;
}

void SetupWindow::HideButton(int index, bool hidden) {
  if (hidden_[index] == hidden) return;
  hidden_[index] = hidden;
  if (hidden && focus_ == index) focus_ = 0;
  if (hidden && hover_ == index) SetHover(-1);
  buttons_visual_[index].shown.To(device(), compositor_.Now(), hidden ? 0.0f : 1.0f, config::kSetupFade);
  compositor_.Commit();
}

void SetupWindow::SetHover(int index) {
  if (index == hover_) return;
  const TimeBase now = compositor_.Now();
  if (hover_ >= 0) buttons_visual_[hover_].veil_alpha.To(device(), now, 0.0f, config::kSetupHover);
  hover_ = index;
  if (hover_ >= 0) {
    const float alpha = Colors(buttons_[hover_].look).hover_alpha * (pressed_ == hover_ ? 2.0f : 1.0f);
    buttons_visual_[hover_].veil_alpha.To(device(), now, alpha, config::kSetupHover);
  }
  compositor_.Commit();
}

void SetupWindow::ShowFocus(bool shown) {
  focus_shown_ = shown;
  const TimeBase now = compositor_.Now();
  for (int i = 0; i < button_count(); ++i) {
    buttons_visual_[i].ring_alpha.To(device(), now, shown && i == focus_ && Reachable(i) ? 1.0f : 0.0f, config::kSetupHover);
  }
  if (offering_) offer_.ring.To(device(), now, shown && focus_ == button_count() && Reachable(focus_) ? 1.0f : 0.0f, config::kSetupHover);
  compositor_.Commit();
}

void SetupWindow::Activate(int index) {
  if (offering_ && index == button_count()) {
    if (moving_) return;
    open_settings_ = !open_settings_;
    SlideOffer(false);
    return;
  }
  if (index < 0 || index >= button_count() || !Enabled(index)) return;
  if (mode_ == SetupWindowMode::kAbout) {
    if (index == 0) {
      CheckForUpdates();
    } else if (view_ == View::kAbout) {
      OpenSettings();
    } else {
      RunAboutAction(!running_);
    }
  } else if (phase_ == Phase::kDone) {
    if (offering_ && open_settings_) {
      BecomeAbout();
    } else {
      DestroyWindow(window_);
    }
  } else {
    StartSetup();
  }
}

void SetupWindow::StartSetup() {
  phase_ = Phase::kWaiting;
  step_count_ = SetupStepCount(action());
  reported_step_ = -1;
  shown_step_ = -1;
  has_result_ = false;
  SetHover(-1);
  ShowFocus(false);
  UpdateClose();
  if (worker_.joinable()) worker_.join();
  const HWND window = window_;
  const SetupAction requested = action();
  worker_ = std::thread([window, requested] {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool declined = false;
    HANDLE process = StartElevatedSetup(requested, window, &declined);
    PostMessageW(window, kMsgStarted, process != nullptr, declined);
    DWORD code = declined ? kSetupCancelled : 1;
    if (process != nullptr) {
      WaitForSingleObject(process, INFINITE);
      GetExitCodeProcess(process, &code);
      CloseHandle(process);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    PostMessageW(window, kMsgFinished, code, 0);
  });
}

void SetupWindow::BeginWorking() {
  phase_ = Phase::kWorking;
  FoldIntoBar();
  SetLine(0, mode_ == SetupWindowMode::kUninstall ? config::kSetupUninstalling : config::kSetupInstalling, true);
  ShowStep(0);
  Pace();
}

void SetupWindow::ShowStep(int step) {
  shown_step_ = step;
  step_shown_at_ = NowSeconds();
  SetLine(1, SetupStepText(action(), step), true);
  SetProgress((step + 0.6f) / std::max(step_count_, 1));
}

// Shows the next reported step, or the result, once the current step has been up long enough.
void SetupWindow::Pace() {
  KillTimer(window_, kPaceTimer);
  if (phase_ != Phase::kWorking || (shown_step_ >= reported_step_ && !has_result_)) return;
  const double wait = step_shown_at_ + config::kSetupStepMinimum - NowSeconds();
  if (wait > 0.0) {
    SetTimer(window_, kPaceTimer, static_cast<UINT>(std::ceil(wait * 1000.0)), nullptr);
  } else if (shown_step_ < reported_step_) {
    ShowStep(shown_step_ + 1);
    Pace();
  } else {
    Finish();
  }
}

void SetupWindow::OnStep(int step) {
  if (phase_ == Phase::kWaiting) BeginWorking();
  if (phase_ != Phase::kWorking) return;
  reported_step_ = std::max(reported_step_, std::min(step, step_count_ - 1));
  Pace();
}

void SetupWindow::OnFinished(int code) {
  last_code_ = code;
  exit_code_ = code;
  if (phase_ == Phase::kWaiting) {
    // It never ran: the prompt was declined, or the program could not start.
    phase_ = Phase::kIdle;
    UpdateClose();
    ShowFailure(code);
    return;
  }
  has_result_ = true;
  Pace();
}

void SetupWindow::Finish() {
  const int code = last_code_;
  phase_ = Phase::kFinishing;
  succeeded_ = code == kSetupDone;
  if (succeeded_) SetProgress(1.0f);
  const double wait = (succeeded_ ? SpringSettleTime(config::kSetupProgress) * 0.6 : 0.0) + config::kSetupFinishHold;
  SetTimer(window_, kFinishTimer, static_cast<UINT>(wait * 1000.0), nullptr);
}

void SetupWindow::OnFinishTimer() {
  KillTimer(window_, kFinishTimer);
  if (phase_ != Phase::kFinishing) return;
  if (mode_ == SetupWindowMode::kAbout) {
    phase_ = Phase::kIdle;
    std::wstring headline = VersionText();
    if (update_result_.state == UpdateState::kUpdated) {
      headline = std::wstring(config::kSetupUpdatedTo) + L" " + update_result_.target;
    } else if (update_result_.state == UpdateState::kUpToDate) {
      headline = config::kSetupUpToDate;
    } else if (update_result_.state == UpdateState::kFailed) {
      headline = update_result_.message.empty() ? std::wstring(config::kSetupUpdateFailed) : update_result_.message;
    }
    SetLine(0, headline, true);
    UnfoldFromBar(config::kSetupCheckUpdates, Look::kPrimary);
    HideButton(1, false);
    RefreshStatus(true);
    UpdateClose();
    return;
  }
  const bool uninstalling = mode_ == SetupWindowMode::kUninstall;
  if (succeeded_) {
    phase_ = Phase::kDone;
    SetLine(0, uninstalling ? std::wstring(config::kSetupUninstalled) : std::wstring(config::kSetupInstalled) + L" " + SSTK_VERSION_WIDE, true);
    SetLine(1, uninstalling ? config::kSetupUninstalledHint : config::kSetupInstalledHint, true);
    UnfoldFromBar(uninstalling ? config::kSetupClose : config::kSetupDone, uninstalling ? Look::kSecondary : Look::kPrimary);
  } else {
    phase_ = Phase::kIdle;
    ShowFailure(last_code_);
    UnfoldFromBar(buttons_[0].text, buttons_[0].look);
  }
  UpdateClose();
  if (succeeded_ && !uninstalling) GrowForOffer();
}

void SetupWindow::ShowFailure(int code) {
  SetLine(0, mode_ == SetupWindowMode::kUninstall ? config::kSetupUninstallFailed : config::kSetupInstallFailed, true);
  SetLine(1, SetupFailureText(code), true);
}

void SetupWindow::RunAboutAction(bool restart) {
  phase_ = Phase::kBusy;
  SetHover(-1);
  ShowFocus(focus_shown_);
  UpdateClose();
  SetLine(1, restart ? config::kSetupRestarting : config::kSetupQuitting, true);
  if (worker_.joinable()) worker_.join();
  const HWND window = window_;
  worker_ = std::thread([window, restart] {
    RequestQuit();
    WaitForApplicationExit(5000);
    if (restart) {
      if (!AskServiceToStart()) LaunchDirectly();
      const ULONGLONG deadline = GetTickCount64() + kRestartWaitMs;
      while (!IsApplicationRunning() && GetTickCount64() < deadline) Sleep(100);
    }
    PostMessageW(window, kMsgActionDone, 0, 0);
  });
}

// In the About view the second button opens Settings; in Settings it quits or restarts.
void SetupWindow::RefreshStatus(bool animate) {
  running_ = IsApplicationRunning();
  SetLine(1, running_ ? config::kSetupRunning : config::kSetupStopped, animate);
  if (phase_ == Phase::kIdle && view_ == View::kSettings) {
    SetButton(1, running_ ? config::kSetupQuit : config::kSetupRestart, Look::kSecondary, false);
  }
}

void SetupWindow::CheckForUpdates() {
  UpdateStatus status;
  ReadUpdateStatus(&status);
  if (!AskServiceToCheck()) {
    SetLine(0, config::kSetupNoService, true);
    return;
  }
  BeginUpdateView(status.sequence);
}

// The check button folds into a bar, and in Settings Quit steps aside until the update is over.
void SetupWindow::BeginUpdateView(DWORD baseline) {
  phase_ = Phase::kUpdating;
  watched_sequence_ = baseline;
  update_started_ = NowSeconds();
  SetHover(-1);
  ShowFocus(false);
  if (view_ == View::kSettings) HideButton(1, true);
  FoldIntoBar();
  SetLine(0, config::kSetupChecking, true);
}

void SetupWindow::PollStatus() {
  if (mode_ != SetupWindowMode::kAbout) return;
  UpdateStatus status;
  const bool known = ReadUpdateStatus(&status);
  // An update the service began by itself shows here too.
  if (phase_ == Phase::kIdle && known &&
      (status.state == UpdateState::kChecking || status.state == UpdateState::kDownloading || status.state == UpdateState::kInstalling)) {
    BeginUpdateView(status.sequence - 1);
  }
  if (phase_ == Phase::kIdle || phase_ == Phase::kUpdating) RefreshStatus(true);
  if (phase_ == Phase::kUpdating && known) ShowUpdate(status);
  if (view_ == View::kSettings && !moving_ && panel_ != nullptr) panel_->Poll();
}

void SetupWindow::ShowUpdate(const UpdateStatus& status) {
  const std::wstring target = L" " + status.target;
  switch (status.state) {
    case UpdateState::kChecking:
      SetLine(0, config::kSetupChecking, true);
      SetProgress(0.1f);
      return;
    case UpdateState::kDownloading:
      SetLine(0, config::kSetupDownloading + target, true);
      SetProgress(0.1f + 0.75f * static_cast<float>(std::min<DWORD>(status.progress, 1000)) / 1000.0f);
      return;
    case UpdateState::kReady:
      // Someone is looking at this window, so this is no moment to wait for: it goes in now.
      AskServiceToApplyUpdate();
      SetLine(0, config::kSetupUpdating + target, true);
      SetProgress(0.88f);
      return;
    case UpdateState::kInstalling:
      SetLine(0, config::kSetupUpdating + target, true);
      SetProgress(0.92f);
      return;
    default:
      break;
  }
  // An outcome, once it is newer than what was there before and the bar has been up for a moment.
  if (status.sequence <= watched_sequence_ || NowSeconds() - update_started_ < config::kSetupStepMinimum * 2.0) return;
  update_result_ = status;
  phase_ = Phase::kFinishing;
  succeeded_ = status.state == UpdateState::kUpdated || status.state == UpdateState::kUpToDate;
  if (succeeded_) SetProgress(1.0f);
  const double wait = (succeeded_ ? SpringSettleTime(config::kSetupProgress) * 0.6 : 0.0) + config::kSetupFinishHold;
  SetTimer(window_, kFinishTimer, static_cast<UINT>(wait * 1000.0), nullptr);
}

void SetupWindow::Redraw(bool always) {
  redraw_always_ = redraw_always_ || always;
  SetTimer(window_, kRedrawTimer, Milliseconds(config::kSettingsRedrawDelay), nullptr);
}

void SetupWindow::Note(const wchar_t* text) { SetLine(0, text, true); }

void SetupWindow::OnRedrawTimer() {
  KillTimer(window_, kRedrawTimer);
  if (moving_) return;
  const bool light = UseLightTheme(ReadSettings().theme);
  if (light == light_ && !redraw_always_) return;
  redraw_always_ = false;
  light_ = light;
  ApplyFrameTheme();
  Rebuild(true);
}

// Settings is laid out, and the stage's shadow drawn, while the About window is read, so that the click finds them ready.
void SetupWindow::Prepare() {
  if (panel_ == nullptr || view_ != View::kAbout || moving_ || panel_root_ == nullptr) return;
  PrepareShadow();
  const RECT to = SettingsRect();
  const SIZE size{to.right - to.left, to.bottom - to.top};
  if (panel_ready_ && panel_->BuiltFor(size, scale_, light_)) return;
  panel_->Build(panel_root_.Get(), size, scale_, light_, false, false);
  panel_ready_ = true;
  compositor_.Commit();
}

// One shadow cut into corners and edges, which then follow the window's size as it grows. Each edge reaches as far out
// as the farthest layer does, and the corners as far in, so that the edges between them are the same all along.
void SetupWindow::PrepareShadow() {
  if (stage_shadow_ && stage_shadow_scale_ == scale_ && stage_shadow_light_ == light_) return;
  constexpr size_t kLayers = std::size(config::kStageShadowLight);
  static_assert(std::size(config::kStageShadowDark) == kLayers);
  const config::ShadowSpec* specs = light_ ? config::kStageShadowLight : config::kStageShadowDark;
  const float radius = IsWindows11() ? Px(config::kWindowRadius) : 0.0f;
  ShadowLayer layers[kLayers] = {};
  float reach = 0.0f;
  for (size_t i = 0; i < kLayers; ++i) {
    const config::ShadowSpec& spec = specs[i];
    layers[i] = ShadowLayer{spec.sigma * scale_, spec.alpha, spec.offset * scale_, spec.spread * scale_};
    reach = std::max(reach, (spec.sigma * 3.0f + std::fabs(spec.offset) + std::fabs(spec.spread)) * scale_);
  }
  stage_pad_ = static_cast<int>(std::ceil(reach));
  stage_core_ = static_cast<int>(std::ceil(radius + reach)) + 1;
  const int box = stage_core_ * 2 + 1;
  stage_shadow_ = RenderShadow(box, box, radius, static_cast<float>(stage_pad_), layers, static_cast<int>(kLayers));
  stage_shadow_scale_ = scale_;
  stage_shadow_light_ = light_;
}

void SetupWindow::OpenSettings() {
  if (mode_ != SetupWindowMode::kAbout || view_ != View::kAbout || moving_) return;
  GetWindowRect(window_, &from_);
  to_ = SettingsRect();
  const SIZE size{to_.right - to_.left, to_.bottom - to_.top};
  SetHover(-1);
  ShowFocus(false);
  SetCloseHover(false);
  focus_ = 0;
  about_width_ = client_width_;
  about_height_ = client_height_;
  view_ = View::kSettings;
  SetWindowTextW(window_, Caption());
  hidden_[1] = phase_ == Phase::kUpdating || phase_ == Phase::kFinishing;
  buttons_[1] = {running_ ? config::kSetupQuit : config::kSetupRestart, Look::kSecondary};
  client_width_ = size.cx;
  client_height_ = size.cy;
  if (!MotionWanted()) {
    ShowSettingsNow();
    return;
  }
  if (!panel_ready_ || !panel_->BuiltFor(size, scale_, light_)) panel_->Build(panel_root_.Get(), size, scale_, light_, false, false);
  panel_ready_ = true;
  heading_ = MakeHeading();
  BuildHeadingVeil();
  // The version line moves up under the title, when the version is what it says.
  version_moves_ = line_text_[0] == VersionText();
  if (version_moves_) {
    const TextLine line = LineText(lines_[0], line_text_[0]);
    SetPiece(version_, line.image);
    version_.x.Snap(std::round(lines_[0].x - line.advance * 0.5f - line.origin));
    version_.y.Snap(std::round(lines_[0].y - line.baseline));
    version_.origin = line.origin;
    version_.baseline = line.baseline;
    version_.advance = line.advance;
    version_.alpha.Snap(1.0f);
    for (AnimFloat& alpha : lines_[0].alpha) alpha.Snap(0.0f);
  } else {
    SetPiece(version_, heading_.version.image);
    version_.x.Snap(static_cast<float>(heading_.version_at.x));
    version_.y.Snap(static_cast<float>(heading_.version_at.y));
    version_.alpha.Snap(0.0f);
  }
  PlaceRows();
  move_ = Move::kOpen;
  moving_ = true;
  cloaked_ = false;
  if (!BeginStage()) {
    moving_ = false;
    ShowSettingsNow();
    return;
  }
  compositor_.Commit();
  SetTimer(window_, kStageTimer, kFrameWaitMs, nullptr);
}

// Without motion: the window is simply drawn as Settings, at its new place and size.
void SetupWindow::ShowSettingsNow() {
  ClearStage();
  moving_ = false;
  Rebuild(false);
  SetWindowPos(window_, nullptr, to_.left, to_.top, to_.right - to_.left, to_.bottom - to_.top, SWP_NOZORDER | SWP_NOACTIVATE);
  SetResizable(true);
}

// Back to the About window, centered where Settings was and kept on its monitor: the page fades out where it is, the
// heading grows back into the icon and title, the version moves down into its line, and the lines and buttons come in
// as the window shrinks around them.
void SetupWindow::CloseSettings() {
  if (mode_ != SetupWindowMode::kAbout || view_ != View::kSettings || moving_) return;
  panel_->StopRecording();
  if (panel_held_) {
    panel_held_ = false;
    panel_->OnCancel();
  }
  if (GetCapture() == window_) ReleaseCapture();
  SetHover(-1);
  ShowFocus(false);
  SetCloseHover(false);
  SetChromeHover(Chrome::kNone);
  focus_ = 0;
  GetWindowRect(window_, &from_);
  settings_rect_ = from_;

  const AboutLayout layout = LayoutAbout();
  MONITORINFO monitor{sizeof(monitor)};
  GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor);
  const RECT& work = monitor.rcWork;
  const int x = std::clamp<int>((from_.left + from_.right - layout.width) / 2, work.left, std::max<int>(work.left, work.right - layout.width));
  const int y = std::clamp<int>((from_.top + from_.bottom - layout.height) / 2, work.top, std::max<int>(work.top, work.bottom - layout.height));
  to_ = RECT{x, y, x + layout.width, y + layout.height};
  view_ = View::kAbout;
  SetWindowTextW(window_, Caption());
  hidden_[1] = false;
  buttons_[1] = {config::kSetupSettings, Look::kSecondary};
  client_width_ = layout.width;
  client_height_ = layout.height;
  about_width_ = layout.width;
  about_height_ = layout.height;
  if (!MotionWanted()) {
    ShowAboutNow();
    return;
  }

  panel_alpha_ = AnimFloat{};
  panel_effect_ = compositor_.CreateEffectGroup();
  panel_root_->SetEffect(panel_effect_.Get());
  panel_alpha_.Bind(panel_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  panel_alpha_.Snap(1.0f);

  // The lines and buttons wait, small and clear, in the middle of where Settings is.
  BuildAboutBody(layout);
  about_alpha_.Snap(0.0f);
  about_shrink_.Snap(config::kSettingsLeaveScale);
  about_x_.Snap(std::round((from_.right - from_.left - layout.width) * 0.5f));
  about_y_.Snap(std::round((from_.bottom - from_.top - layout.height) * 0.5f));

  // The icon and title are drawn at the About window's size, and shrunk to where the heading has them.
  const TextLine& title = layout.title;
  SetPiece(logo_, RenderLogo(layout.logo_size));
  logo_.advance = static_cast<float>(layout.logo_size);
  logo_.size.Snap(heading_.logo.width() / std::max(logo_.advance, 1.0f));
  SetPiece(title_, title.image);
  title_.origin = title.origin;
  title_.baseline = title.baseline;
  title_.advance = title.advance;
  const float title_size = heading_.title.advance / std::max(title.advance, 1.0f);
  title_.x.Snap(heading_.pen - title.origin * title_size);
  title_.y.Snap(heading_.title_baseline - title.baseline * title_size);
  title_.size.Snap(title_size);
  about_spots_[0] = POINT{std::lround((layout.width - layout.logo_size) * 0.5f), std::lround(layout.logo_top)};
  about_spots_[1] = POINT{std::lround((layout.width - title.advance) * 0.5f - title.origin), std::lround(layout.title_baseline - title.baseline)};
  version_moves_ = line_text_[0] == VersionText();
  if (version_moves_) {
    const TextLine line = LineText(lines_[0], line_text_[0]);
    SetPiece(version_, line.image);
    version_.origin = line.origin;
    version_.baseline = line.baseline;
    version_.advance = line.advance;
    const float version_size = heading_.version.advance / std::max(line.advance, 1.0f);
    version_.x.Snap(heading_.pen - line.origin * version_size);
    version_.y.Snap(heading_.version_baseline - line.baseline * version_size);
    version_.size.Snap(version_size);
    about_spots_[2] = POINT{std::lround(lines_[0].x - line.advance * 0.5f - line.origin), std::lround(lines_[0].y - line.baseline)};
    for (AnimFloat& alpha : lines_[0].alpha) alpha.Snap(0.0f);
  }
  move_ = Move::kClose;
  moving_ = true;
  cloaked_ = false;
  if (!BeginStage()) {
    moving_ = false;
    ShowAboutNow();
    return;
  }
  compositor_.Commit();
  SetTimer(window_, kStageTimer, kFrameWaitMs, nullptr);
}

void SetupWindow::ShowAboutNow() {
  ClearStage();
  moving_ = false;
  Rebuild(false);
  SetResizable(false);
  SetWindowPos(window_, nullptr, to_.left, to_.top, to_.right - to_.left, to_.bottom - to_.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

// The stage covers both places and the shadow around them, one pixel short of a whole monitor so that Windows never
// takes it for a fullscreen app. It is shown empty, and the move starts once DWM has taken it up. It has no owner, since
// an owned window is cloaked with its owner.
bool SetupWindow::BeginStage() {
  PrepareShadow();
  if (!stage_shadow_) return false;
  RECT bounds{};
  UnionRect(&bounds, &from_, &to_);
  InflateRect(&bounds, stage_pad_, stage_pad_);
  MONITORINFO monitor{sizeof(monitor)};
  GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor);
  RECT shown{};
  if (!IntersectRect(&shown, &bounds, &monitor.rcMonitor)) return false;
  if (EqualRect(&shown, &monitor.rcMonitor)) shown.right -= 1;
  stage_bounds_ = shown;
  stage_ = CreateWindowExW(kStageExStyle, kStageClass, L"", WS_POPUP, shown.left, shown.top, shown.right - shown.left,
                           shown.bottom - shown.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (stage_ == nullptr) return false;
  SetLayeredWindowAttributes(stage_, 0, 255, LWA_ALPHA);
  if (FAILED(device()->CreateTargetForHwnd(stage_, TRUE, &stage_target_))) {
    DestroyWindow(stage_);
    stage_ = nullptr;
    return false;
  }
  stage_root_ = compositor_.CreateVisual();
  stage_target_->SetRoot(stage_root_.Get());
  SetWindowPos(stage_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
  return true;
}

// The scene moves from the window onto the stage, exactly where it was, and everything sets off: the window's outline
// grows to its new place and size, the heading settles into the corner, the About lines give way, and the sections and
// page rise in. Going back, the outline shrinks and each of these goes the other way. After installing, the outline
// only grows taller, and the row under Done rises in.
void SetupWindow::StartMove() {
  KillTimer(window_, kStageTimer);
  const bool rounded = IsWindows11();
  const float radius = rounded ? Px(config::kWindowRadius) : 0.0f;
  const float edge = rounded ? 1.0f : 0.0f;  // Windows 11 draws a ring around a window, which the stage draws too.
  const float pad = static_cast<float>(stage_pad_);
  const float core = static_cast<float>(stage_core_);
  const int tile = stage_pad_ + stage_core_;
  const float from_width = static_cast<float>(from_.right - from_.left);
  const float from_height = static_cast<float>(from_.bottom - from_.top);
  const float to_width = static_cast<float>(to_.right - to_.left);
  const float to_height = static_cast<float>(to_.bottom - to_.top);
  const float most_width = std::max(from_width, to_width) + 2.0f;
  const float most_height = std::max(from_height, to_height) + 2.0f;

  card_ = compositor_.CreateVisual();
  stage_root_->AddVisual(card_.Get(), FALSE, nullptr);
  card_x_ = AnimFloat{};
  card_y_ = AnimFloat{};
  card_w_ = AnimFloat{};
  card_h_ = AnimFloat{};
  card_x_.Bind(card_.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX));
  card_y_.Bind(card_.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));

  card_shadow_ = compositor_.CreateVisual();
  auto slice = [&](int left, int top, int width, int height, float x, float y) {
    ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
    visual->SetContent(compositor_.CreateSurface(CopyRect(stage_shadow_, left, top, width, height), false).Get());
    visual->SetBorderMode(DCOMPOSITION_BORDER_MODE_HARD);
    visual->SetOffsetX(x);
    visual->SetOffsetY(y);
    card_shadow_->AddVisual(visual.Get(), FALSE, nullptr);
    return visual;
  };
  auto stretch = [&](IDCompositionVisual* visual) {
    ComPtr<IDCompositionScaleTransform> scale = compositor_.CreateScale();
    visual->SetTransform(scale.Get());
    return scale;
  };
  slice(0, 0, tile, tile, -pad, -pad);
  ComPtr<IDCompositionVisual> top_right = slice(tile + 1, 0, tile, tile, 0.0f, -pad);
  ComPtr<IDCompositionVisual> bottom_left = slice(0, tile + 1, tile, tile, -pad, 0.0f);
  ComPtr<IDCompositionVisual> bottom_right = slice(tile + 1, tile + 1, tile, tile, 0.0f, 0.0f);
  ComPtr<IDCompositionVisual> top_edge = slice(tile, 0, 1, tile, core, -pad);
  ComPtr<IDCompositionVisual> bottom_edge = slice(tile, tile + 1, 1, tile, core, 0.0f);
  ComPtr<IDCompositionVisual> left_edge = slice(0, tile, tile, 1, -pad, core);
  ComPtr<IDCompositionVisual> right_edge = slice(tile + 1, tile, tile, 1, 0.0f, core);
  ComPtr<IDCompositionScaleTransform> top_stretch = stretch(top_edge.Get());
  ComPtr<IDCompositionScaleTransform> bottom_stretch = stretch(bottom_edge.Get());
  ComPtr<IDCompositionScaleTransform> left_stretch = stretch(left_edge.Get());
  ComPtr<IDCompositionScaleTransform> right_stretch = stretch(right_edge.Get());

  ComPtr<IDCompositionVisual> outline = compositor_.CreateVisual();
  ComPtr<IDCompositionRectangleClip> outline_clip = compositor_.CreateClip();
  outline_clip->SetLeft(0.0f);
  outline_clip->SetTop(0.0f);
  SetClipRadii(outline_clip.Get(), radius, nullptr);
  outline->SetClip(outline_clip.Get());
  outline->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  card_->AddVisual(outline.Get(), FALSE, nullptr);
  if (rounded) outline->AddVisual(compositor_.CreateSolidVisual(Argb(frame().border), most_width, most_height).Get(), FALSE, nullptr);
  card_inner_ = compositor_.CreateVisual();
  ComPtr<IDCompositionRectangleClip> inner_clip = compositor_.CreateClip();
  inner_clip->SetLeft(edge);
  inner_clip->SetTop(edge);
  SetClipRadii(inner_clip.Get(), std::max(radius - edge, 0.0f), nullptr);
  card_inner_->SetClip(inner_clip.Get());
  card_inner_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  outline->AddVisual(card_inner_.Get(), FALSE, nullptr);
  card_inner_->AddVisual(compositor_.CreateSolidVisual(Argb(palette().body), most_width, most_height).Get(), FALSE, nullptr);

  card_w_.Bind(outline_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  card_w_.Bind(inner_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight), -edge);
  card_w_.Bind(top_right.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), -core);
  card_w_.Bind(bottom_right.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), -core);
  card_w_.Bind(right_edge.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), -core);
  card_w_.Bind(top_stretch.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX), -core * 2.0f);
  card_w_.Bind(bottom_stretch.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX), -core * 2.0f);
  card_h_.Bind(outline_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom));
  card_h_.Bind(inner_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom), -edge);
  card_h_.Bind(bottom_left.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), -core);
  card_h_.Bind(bottom_right.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), -core);
  card_h_.Bind(bottom_edge.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY), -core);
  card_h_.Bind(left_stretch.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY), -core * 2.0f);
  card_h_.Bind(right_stretch.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY), -core * 2.0f);

  card_x_.Snap(static_cast<float>(from_.left - stage_bounds_.left));
  card_y_.Snap(static_cast<float>(from_.top - stage_bounds_.top));
  card_w_.Snap(from_width);
  card_h_.Snap(from_height);

  // The stage takes the scene at rest, over the window and still without a shadow, and once a frame has shown it, the
  // window steps aside as the stage's shadow is hung under the card and everything sets off. Sent together at the start
  // of a frame, the shadow Windows draws and the stage's are never both shown, nor neither. The shadow comes and goes as
  // a visual added and taken away: as an opacity turned from 0 back to 1, it never showed.
  layer_->RemoveVisual(scene_.Get());
  card_inner_->AddVisual(scene_.Get(), FALSE, nullptr);
  compositor_.Commit();
  device()->WaitForCommitCompletion();
  DwmFlush();
  card_->AddVisual(card_shadow_.Get(), FALSE, outline.Get());

  const TimeBase now = compositor_.Now();
  const SpringSpec& open = config::kSettingsOpen;
  card_x_.To(device(), now, static_cast<float>(to_.left - stage_bounds_.left), open);
  card_y_.To(device(), now, static_cast<float>(to_.top - stage_bounds_.top), open);
  card_w_.To(device(), now, to_width, open);
  card_h_.To(device(), now, to_height, open);

  if (move_ == Move::kGrow) {
    offer_.shown.To(device(), now, 1.0f, config::kSettingsArrive, config::kSettingsArriveDelay);
    offer_.rise.To(device(), now, 0.0f, config::kSettingsArrive, config::kSettingsArriveDelay);
  } else if (move_ == Move::kOpen) {
    logo_.x.To(device(), now, static_cast<float>(heading_.logo_at.x), open);
    logo_.y.To(device(), now, static_cast<float>(heading_.logo_at.y), open);
    logo_.size.To(device(), now, heading_.logo.width() / std::max(logo_.advance, 1.0f), open);
    const float title_size = heading_.title.advance / std::max(title_.advance, 1.0f);
    title_.x.To(device(), now, heading_.pen - title_.origin * title_size, open);
    title_.y.To(device(), now, heading_.title_baseline - title_.baseline * title_size, open);
    title_.size.To(device(), now, title_size, open);
    if (version_moves_) {
      const float version_size = heading_.version.advance / std::max(version_.advance, 1.0f);
      version_.x.To(device(), now, heading_.pen - version_.origin * version_size, open);
      version_.y.To(device(), now, heading_.version_baseline - version_.baseline * version_size, open);
      version_.size.To(device(), now, version_size, open);
    } else {
      version_.alpha.To(device(), now, 1.0f, config::kSettingsArrive, config::kSettingsArriveDelay);
    }
    about_alpha_.To(device(), now, 0.0f, config::kSettingsLeave);
    about_shrink_.To(device(), now, config::kSettingsLeaveScale, config::kSettingsLeave);
    about_x_.To(device(), now, (to_width - about_width_) * 0.5f, open);
    about_y_.To(device(), now, (to_height - about_height_) * 0.5f, open);
    close_.back_shown.To(device(), now, 1.0f, config::kSettingsArrive, config::kSettingsArriveDelay);
    panel_->Arrive(now);
  } else {
    // Back to the About window: the same moves the other way.
    Piece* pieces[] = {&logo_, &title_, &version_};
    for (int i = 0; i < 3; ++i) {
      if (i == 2 && !version_moves_) {
        version_.alpha.To(device(), now, 0.0f, config::kSettingsLeave);
        continue;
      }
      pieces[i]->x.To(device(), now, static_cast<float>(about_spots_[i].x), open);
      pieces[i]->y.To(device(), now, static_cast<float>(about_spots_[i].y), open);
      pieces[i]->size.To(device(), now, 1.0f, open);
    }
    about_alpha_.To(device(), now, 1.0f, config::kSettingsArrive, config::kSettingsArriveDelay);
    about_shrink_.To(device(), now, 1.0f, open);
    about_x_.To(device(), now, 0.0f, open);
    about_y_.To(device(), now, 0.0f, open);
    close_.back_shown.To(device(), now, 0.0f, config::kSettingsLeave);
    panel_alpha_.To(device(), now, 0.0f, config::kSettingsLeave);
  }
  close_.x.To(device(), now, to_width - Px(config::kCloseWidth), open);
  RaiseShield();
  Cloak(true);

  // The window comes back once its outline is within half a pixel of where it ends, and stays there.
  const double settle = now.seconds + SpringSettleTime(open);
  double land = settle;
  for (double t = settle; t > now.seconds; t -= 1.0 / 240.0) {
    bool still = true;
    for (const AnimFloat* value : {&card_x_, &card_y_, &card_w_, &card_h_}) {
      if (std::fabs(value->ValueAt(t) - value->target()) > 0.5f) still = false;
    }
    if (!still) break;
    land = t;
  }
  SetTimer(window_, kLandTimer, Milliseconds(land - compositor_.Current().seconds), nullptr);
}

// Hidden, the window takes its new place, size and frame, out of sight even if Windows draws the frame afresh; it is
// still drawn by DWM, so it shows again at once. Hiding commits whatever was set going with it.
void SetupWindow::Cloak(bool cloaked) {
  if (cloaked == cloaked_) return;
  cloaked_ = cloaked;
  const BOOL value = cloaked ? TRUE : FALSE;
  DwmSetWindowAttribute(window_, DWMWA_CLOAK, &value, sizeof(value));
  if (cloaked) {
    SetResizable(view_ == View::kSettings);
    SetWindowPos(window_, nullptr, to_.left, to_.top, to_.right - to_.left, to_.bottom - to_.top, SWP_NOZORDER | SWP_NOACTIVATE);
    FillBackground();
    compositor_.Commit();
  }
}

// The window comes back as the stage's shadow goes, sent together at the start of a frame, as when it stepped aside.
void SetupWindow::Land() {
  KillTimer(window_, kLandTimer);
  DwmFlush();
  Cloak(false);
  card_->RemoveVisual(card_shadow_.Get());
  compositor_.Commit();
  DropShield();
  SetTimer(window_, kSwapTimer, kFrameWaitMs, nullptr);
}

// While the window is hidden, its outline on the stage takes the pointer as the window would, so that a press there
// never reaches what is under it. Windows' own shadow lets the pointer through, and so does the stage's.
void SetupWindow::RaiseShield() {
  shield_ = CreateWindowExW(kShieldExStyle, kShieldClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (shield_ == nullptr) return;
  if (IsWindows11()) {
    const DWORD square = 1;
    DwmSetWindowAttribute(shield_, kCornerAttribute, &square, sizeof(square));
    const COLORREF none = 0xFFFFFFFE;
    DwmSetWindowAttribute(shield_, kBorderColorAttribute, &none, sizeof(none));
  }
  FollowCard();
  SetWindowPos(shield_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
  SetTimer(window_, kShieldTimer, USER_TIMER_MINIMUM, nullptr);
}

// The outline where it is now and where it will be by the next frame, read from the same springs the stage runs.
void SetupWindow::FollowCard() {
  if (shield_ == nullptr) return;
  const auto at = [this](double time) {
    const LONG left = stage_bounds_.left + std::lround(card_x_.ValueAt(time));
    const LONG top = stage_bounds_.top + std::lround(card_y_.ValueAt(time));
    return RECT{left, top, left + std::lround(card_w_.ValueAt(time)), top + std::lround(card_h_.ValueAt(time))};
  };
  const double now = compositor_.Current().seconds;
  const RECT here = at(now);
  const RECT next = at(now + kShieldLead);
  RECT cover{};
  UnionRect(&cover, &here, &next);
  SetWindowPos(shield_, nullptr, cover.left, cover.top, cover.right - cover.left, cover.bottom - cover.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void SetupWindow::DropShield() {
  KillTimer(window_, kShieldTimer);
  if (shield_ != nullptr) {
    DestroyWindow(shield_);
    shield_ = nullptr;
  }
}

// In one commit the scene goes back into the window, under its own frame and shadow now, and the stage is left empty.
// The heading is drawn sharp at its new size. Back as the About window, it is drawn afresh, at rest just as the stage
// shows it.
void SetupWindow::Swap() {
  KillTimer(window_, kSwapTimer);
  if (move_ == Move::kClose) {
    stage_root_->RemoveAllVisuals();
    moving_ = false;
    Rebuild(false);
    SetTimer(window_, kClearTimer, kClearWaitMs, nullptr);
    return;
  }
  card_inner_->RemoveVisual(scene_.Get());
  layer_->AddVisual(scene_.Get(), FALSE, nullptr);
  if (move_ == Move::kGrow) {
    stage_root_->RemoveAllVisuals();
    moving_ = false;
    compositor_.Commit();
    SetTimer(window_, kClearTimer, kClearWaitMs, nullptr);
    PostMessageW(window_, kMsgPrepare, 0, 0);
    return;
  }
  stage_root_->RemoveAllVisuals();
  SetPiece(logo_, heading_.logo);
  SetPiece(title_, heading_.title.image);
  SetPiece(version_, heading_.version.image);
  Piece* pieces[] = {&logo_, &title_, &version_};
  const POINT spots[] = {heading_.logo_at, heading_.title_at, heading_.version_at};
  for (int i = 0; i < 3; ++i) {
    Piece& piece = *pieces[i];
    piece.x.Snap(static_cast<float>(spots[i].x));
    piece.y.Snap(static_cast<float>(spots[i].y));
    piece.size.Snap(1.0f);
    piece.alpha.Snap(1.0f);
  }
  DropAbout();
  close_.x.Snap(client_width_ - Px(config::kCloseWidth));
  close_.back_shown.Snap(1.0f);
  moving_ = false;
  compositor_.Commit();
  SetTimer(window_, kClearTimer, kClearWaitMs, nullptr);
}

void SetupWindow::ClearStage() {
  KillTimer(window_, kClearTimer);
  DropShield();
  card_x_ = AnimFloat{};
  card_y_ = AnimFloat{};
  card_w_ = AnimFloat{};
  card_h_ = AnimFloat{};
  card_shadow_.Reset();
  card_inner_.Reset();
  card_.Reset();
  stage_root_.Reset();
  stage_target_.Reset();
  if (stage_ != nullptr) {
    DestroyWindow(stage_);
    stage_ = nullptr;
  }
}

LRESULT CALLBACK SetupWindow::Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_NCCREATE) {
    auto* self = static_cast<SetupWindow*>(reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
    self->window_ = window;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  // The client area is the whole window, which draws its own frame.
  if (message == WM_NCCALCSIZE) return 0;
  auto* self = reinterpret_cast<SetupWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  return self != nullptr && self->root_ != nullptr ? self->Handle(message, wparam, lparam) : DefWindowProcW(window, message, wparam, lparam);
}

LRESULT SetupWindow::Handle(UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_NCHITTEST: {
      // Settings is sized by its edges, and its band carries the window but where the heading, the arrow back, or the
      // page's title take the pointer. In the About window all but its buttons, and the row under Done, carry it.
      POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      ScreenToClient(window_, &point);
      if (moving_) return HTCLIENT;
      const int edge = ResizeHit(point);
      if (edge != HTNOWHERE) return edge;
      if (OverClose(point)) return HTCLIENT;
      if (view_ == View::kSettings) {
        if (point.y >= Px(config::kHeaderBand) || ChromeAt(point) != Chrome::kNone || panel_->Selecting() || panel_->OverText(point)) return HTCLIENT;
        return HTCAPTION;
      }
      return HitTest(point) >= 0 || OverOffer(point) ? HTCLIENT : HTCAPTION;
    }
    case WM_NCACTIVATE:
      return DefWindowProcW(window_, message, wparam, -1);
    case WM_SETCURSOR:
      // Over text the page would select, an I-beam.
      if (LOWORD(lparam) == HTCLIENT && view_ == View::kSettings && !moving_ && panel_ != nullptr) {
        POINT point{};
        GetCursorPos(&point);
        ScreenToClient(window_, &point);
        if (panel_->Selecting() || (pressed_ < 0 && !panel_held_ && HitTest(point) < 0 && ChromeAt(point) == Chrome::kNone && !OverClose(point) &&
                                    panel_->OverText(point))) {
          SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
          return TRUE;
        }
      }
      return DefWindowProcW(window_, message, wparam, lparam);
    case WM_GETOBJECT:
      if (access_ != nullptr) {
        if (const LRESULT result = access_->OnGetObject(wparam, lparam)) return result;
      }
      return DefWindowProcW(window_, message, wparam, lparam);
    case WM_GETMINMAXINFO:
      // Settings can be made smaller than it opens, down to a least size, or the work area if that is smaller.
      if (view_ == View::kSettings && !moving_) {
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor);
        auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
        info->ptMinTrackSize.x = std::min<LONG>(std::lround(config::kSettingsLeastWidth * scale_), monitor.rcWork.right - monitor.rcWork.left);
        info->ptMinTrackSize.y = std::min<LONG>(std::lround(config::kSettingsLeastHeight * scale_), monitor.rcWork.bottom - monitor.rcWork.top);
      }
      return 0;
    case WM_SIZE:
      if (view_ == View::kSettings && !moving_ && wparam != SIZE_MINIMIZED) OnResized(LOWORD(lparam), HIWORD(lparam));
      return 0;
    case WM_ENTERSIZEMOVE:
      sizing_ = true;
      return 0;
    case WM_EXITSIZEMOVE:
      sizing_ = false;
      if (laid_out_live_) Relayout(false);
      return 0;
    case WM_MOUSEMOVE: {
      if (!tracking_) {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
        tracking_ = TrackMouseEvent(&track) != FALSE;
      }
      const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      if (moving_) return 0;
      if (close_pressed_) {
        SetCloseHover(OverClose(point));
        return 0;
      }
      if (chrome_pressed_ != Chrome::kNone) {
        SetChromeHover(ChromeAt(point) == chrome_pressed_ ? chrome_pressed_ : Chrome::kNone);
        return 0;
      }
      if (panel_held_) {
        panel_->OnMove(point);
        return 0;
      }
      if (offer_pressed_) return 0;
      if (pressed_ >= 0) {
        SetHover(HitTest(point) == pressed_ ? pressed_ : -1);
        return 0;
      }
      SetCloseHover(OverClose(point));
      SetChromeHover(ChromeAt(point));
      SetHover(HitTest(point));
      if (view_ == View::kSettings) panel_->OnMove(point);
      return 0;
    }
    case WM_MOUSELEAVE:
      tracking_ = false;
      if (pressed_ < 0) SetHover(-1);
      if (!close_pressed_) SetCloseHover(false);
      if (chrome_pressed_ == Chrome::kNone) SetChromeHover(Chrome::kNone);
      if (view_ == View::kSettings && !panel_held_) panel_->OnLeave();
      return 0;
    case WM_LBUTTONDOWN: {
      const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      if (moving_) return 0;
      if (OverClose(point)) {
        if (CanClose()) {
          close_pressed_ = true;
          close_hover_ = true;
          SetCapture(window_);
          UpdateClose();
        }
        return 0;
      }
      if (const Chrome chrome = ChromeAt(point); chrome != Chrome::kNone) {
        panel_->StopRecording();
        chrome_pressed_ = chrome;
        chrome_hover_ = chrome;
        SetCapture(window_);
        UpdateChrome();
        return 0;
      }
      if (OverOffer(point)) {
        offer_pressed_ = true;
        focus_ = button_count();
        SetCapture(window_);
        ShowFocus(false);
        SlideOffer(true);
        return 0;
      }
      const int index = HitTest(point);
      if (index < 0) {
        if (view_ == View::kSettings && panel_->OnDown(point)) {
          panel_held_ = true;
          SetCapture(window_);
        }
        return 0;
      }
      if (view_ == View::kSettings) panel_->StopRecording();
      pressed_ = index;
      focus_ = index;
      SetCapture(window_);
      ShowFocus(false);
      ButtonVisuals& b = buttons_visual_[index];
      const TimeBase now = compositor_.Now();
      b.press.To(device(), now, config::kSetupPressScale, config::kSetupPress);
      b.veil_alpha.To(device(), now, Colors(buttons_[index].look).hover_alpha * 2.0f, config::kSetupHover);
      hover_ = index;
      compositor_.Commit();
      return 0;
    }
    case WM_LBUTTONUP: {
      const POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      if (close_pressed_) {
        close_pressed_ = false;
        ReleaseCapture();
        close_hover_ = OverClose(point);
        UpdateClose();
        if (close_hover_) PostMessageW(window_, WM_CLOSE, 0, 0);
        return 0;
      }
      if (chrome_pressed_ != Chrome::kNone) {
        const Chrome pressed = chrome_pressed_;
        chrome_pressed_ = Chrome::kNone;
        ReleaseCapture();
        const bool inside = ChromeAt(point) == pressed;
        chrome_hover_ = inside ? pressed : Chrome::kNone;
        UpdateChrome();
        if (inside) CloseSettings();
        return 0;
      }
      if (panel_held_) {
        panel_held_ = false;
        ReleaseCapture();
        panel_->OnUp(point);
        return 0;
      }
      if (offer_pressed_) {
        offer_pressed_ = false;
        ReleaseCapture();
        if (OverOffer(point)) open_settings_ = !open_settings_;
        SlideOffer(false);
        return 0;
      }
      if (pressed_ < 0) return 0;
      const int index = pressed_;
      pressed_ = -1;
      ReleaseCapture();
      const bool inside = HitTest(point) == index;
      ButtonVisuals& b = buttons_visual_[index];
      const TimeBase now = compositor_.Now();
      b.press.To(device(), now, 1.0f, config::kSetupPress);
      b.veil_alpha.To(device(), now, inside ? Colors(buttons_[index].look).hover_alpha : 0.0f, config::kSetupHover);
      hover_ = inside ? index : -1;
      compositor_.Commit();
      if (inside) Activate(index);
      return 0;
    }
    case WM_CAPTURECHANGED:
      if (reinterpret_cast<HWND>(lparam) == window_) return 0;
      if (close_pressed_) {
        close_pressed_ = false;
        close_hover_ = false;
        UpdateClose();
      }
      if (chrome_pressed_ != Chrome::kNone) {
        chrome_pressed_ = Chrome::kNone;
        chrome_hover_ = Chrome::kNone;
        UpdateChrome();
      }
      if (panel_held_) {
        panel_held_ = false;
        panel_->OnCancel();
      }
      if (offer_pressed_) {
        offer_pressed_ = false;
        SlideOffer(false);
      }
      if (pressed_ >= 0) {
        ButtonVisuals& b = buttons_visual_[pressed_];
        const TimeBase now = compositor_.Now();
        b.press.To(device(), now, 1.0f, config::kSetupPress);
        b.veil_alpha.To(device(), now, 0.0f, config::kSetupHover);
        pressed_ = -1;
        hover_ = -1;
        compositor_.Commit();
      }
      return 0;
    case WM_MOUSEWHEEL: {
      if (moving_ || view_ != View::kSettings) return 0;
      POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
      ScreenToClient(window_, &point);
      panel_->OnWheel(point, GET_WHEEL_DELTA_WPARAM(wparam));
      if (pressed_ < 0 && !panel_held_) SetHover(HitTest(point));
      return 0;
    }
    case SettingsPanel::kMsgRecordKey:
      if (panel_ != nullptr) panel_->OnRecordKey(wparam, lparam);
      return 0;
    case WM_ACTIVATE:
      if (LOWORD(wparam) == WA_INACTIVE && panel_ != nullptr) panel_->StopRecording();
      return DefWindowProcW(window_, message, wparam, lparam);
    case WM_KEYDOWN:
      if (moving_) return 0;
      if (view_ == View::kSettings && panel_->OnKey(wparam)) return 0;
      if (wparam == VK_BACK && view_ == View::kSettings) {
        CloseSettings();
      } else if (wparam == VK_TAB) {
        if (focus_shown_ || !Reachable(focus_)) focus_ = NextReachable(focus_, (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        ShowFocus(Reachable(focus_));
      } else if (wparam == VK_RETURN || wparam == VK_SPACE) {
        if (Reachable(focus_)) Activate(focus_);
      } else if (wparam == VK_ESCAPE) {
        PostMessageW(window_, WM_CLOSE, 0, 0);
      }
      return 0;
    // Alt+Left and the mouse's back button go back to the About window too.
    case WM_SYSKEYDOWN:
      if (wparam == VK_LEFT && view_ == View::kSettings && !moving_) {
        CloseSettings();
        return 0;
      }
      return DefWindowProcW(window_, message, wparam, lparam);
    case WM_XBUTTONUP:
      if (GET_XBUTTON_WPARAM(wparam) == XBUTTON1 && view_ == View::kSettings && !moving_) CloseSettings();
      return TRUE;
    case kMsgSetupStep:
      OnStep(static_cast<int>(wparam));
      return 0;
    case kMsgStarted:
      if (wparam != 0 && phase_ == Phase::kWaiting) BeginWorking();
      return 0;
    case kMsgFinished:
      OnFinished(static_cast<int>(wparam));
      return 0;
    case kMsgActionDone:
      phase_ = Phase::kIdle;
      RefreshStatus(true);
      ShowFocus(focus_shown_);
      UpdateClose();
      return 0;
    case kMsgPrepare:
      Prepare();
      return 0;
    case WM_TIMER:
      switch (wparam) {
        case kFinishTimer: OnFinishTimer(); break;
        case kPaceTimer: Pace(); break;
        case kStatusTimer: PollStatus(); break;
        case kStageTimer: StartMove(); break;
        case kLandTimer: Land(); break;
        case kSwapTimer: Swap(); break;
        case kClearTimer: ClearStage(); break;
        case kRedrawTimer: OnRedrawTimer(); break;
        case kShieldTimer: FollowCard(); break;
        case kFadeTimer:
          KillTimer(window_, kFadeTimer);
          if (fading_ != nullptr) {
            root_->RemoveVisual(fading_.Get());
            fading_.Reset();
            compositor_.Commit();
          }
          break;
        default: break;
      }
      return 0;
    case WM_SETTINGCHANGE:
      if (lparam != 0 && wcscmp(reinterpret_cast<const wchar_t*>(lparam), L"ImmersiveColorSet") == 0 && !moving_) {
        const bool light = UseLightTheme(ReadSettings().theme);
        if (light != light_) {
          light_ = light;
          ApplyFrameTheme();
          Rebuild(view_ == View::kSettings);
        }
      }
      return 0;
    case WM_DPICHANGED: {
      if (moving_) return 0;
      scale_ = static_cast<float>(HIWORD(wparam)) / USER_DEFAULT_SCREEN_DPI;
      const RECT* suggested = reinterpret_cast<const RECT*>(lparam);
      if (view_ == View::kSettings) {
        client_width_ = suggested->right - suggested->left;
        client_height_ = suggested->bottom - suggested->top;
        Rebuild(false);
        LoadIcons();
        SetWindowPos(window_, nullptr, suggested->left, suggested->top, client_width_, client_height_, SWP_NOZORDER | SWP_NOACTIVATE);
      } else {
        const POINT top_left{suggested->left, suggested->top};
        Rebuild(false);
        LoadIcons();
        FitWindow(nullptr, &top_left);
      }
      return 0;
    }
    case WM_CLOSE:
      if (CanClose()) DestroyWindow(window_);  // Setup under way cannot be left; an update goes on without the window.
      return 0;
    case WM_DESTROY:
      for (UINT_PTR timer : {kStatusTimer, kFinishTimer, kPaceTimer, kStageTimer, kLandTimer, kSwapTimer, kClearTimer, kFadeTimer,
                             kRedrawTimer, kShieldTimer}) {
        KillTimer(window_, timer);
      }
      if (access_ != nullptr) access_->Disconnect();
      ClearStage();
      PostQuitMessage(0);
      return 0;
    default:
      return DefWindowProcW(window_, message, wparam, lparam);
  }
}

}  // namespace

int RunSetupWindow(SetupWindowMode mode, bool extensions) {
  SetupWindow window(mode, extensions);
  return window.Run();
}

}  // namespace sstk
