#include "sstk/setup/settingspanel.h"

#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/extension.h"
#include "sstk/config/layout.h"
#include "sstk/erase/client.h"
#include "sstk/extension/model.h"
#include "sstk/extension/state.h"
#include "sstk/graphics/image.h"
#include "sstk/service/service.h"

#include <knownfolders.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include <iterator>

namespace sstk {

namespace {

struct SectionSpec {
  const wchar_t* name;
  SettingsIcon icon;
};

constexpr SectionSpec kSections[] = {
    {config::kSectionGeneral, SettingsIcon::kGeneral},
    {config::kSectionCapture, SettingsIcon::kCapture},
    {config::kSectionEditor, SettingsIcon::kEditor},
    {config::kSectionHotkeys, SettingsIcon::kHotkeys},
    {config::kSectionExtensions, SettingsIcon::kExtensions},
};

constexpr int kGeneralPage = 0;
constexpr int kCapturePage = 1;
constexpr int kEditorPage = 2;
constexpr int kHotkeysPage = 3;
static_assert(SettingsPanel::kExtensionsPage == 4);

uint32_t Argb(uint32_t rgb, float alpha = 1.0f) {
  return (static_cast<uint32_t>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f)) << 24) | (rgb & 0xFFFFFF);
}

// Light ink on a dark face is drawn a little heavier, as the selector's labels are.
float InkPower(uint32_t ink) {
  const uint32_t sum = ((ink >> 16) & 0xFF) + ((ink >> 8) & 0xFF) + (ink & 0xFF);
  return sum > 384 ? config::kLabelWeight : 1.0f;
}

TextStyle TextFace(uint32_t color) {
  return TextStyle{config::kSetupTextFaces, ARRAYSIZE(config::kSetupTextFaces), FW_NORMAL, false, InkPower(color)};
}

TextStyle LabelFace(uint32_t color) {
  return TextStyle{config::kLabelFaces, ARRAYSIZE(config::kLabelFaces), FW_NORMAL, false, InkPower(color)};
}

std::wstring Number(double value) {
  wchar_t text[32];
  swprintf_s(text, L"%g", value);
  return text;
}

// Thousands set apart, as 30,000.
std::wstring Grouped(double value) {
  std::wstring digits = std::to_wstring(std::lround(value));
  for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) digits.insert(static_cast<size_t>(at), 1, L',');
  return digits;
}

const wchar_t* Flag(bool on) { return on ? L"1" : L"0"; }

// What a picture is drawn from, as the key it is kept under once drawn.
std::wstring Key(const wchar_t* what, std::initializer_list<long long> values) {
  std::wstring key = what;
  for (long long value : values) key += L' ' + std::to_wstring(value);
  return key;
}

template <size_t N>
std::vector<std::wstring> Spelled(const wchar_t* const (&words)[N]) {
  return std::vector<std::wstring>(std::begin(words), std::end(words));
}

template <typename T, size_t N>
std::vector<double> Listed(const T (&numbers)[N]) {
  return std::vector<double>(std::begin(numbers), std::end(numbers));
}

std::vector<std::wstring> Words(std::initializer_list<const wchar_t*> words) { return std::vector<std::wstring>(words.begin(), words.end()); }

// A pattern with each {} filled in, in order.
std::wstring Fill(const wchar_t* pattern, std::initializer_list<std::wstring> values) {
  std::wstring text = pattern;
  size_t at = 0;
  for (const std::wstring& value : values) {
    at = text.find(L"{}", at);
    if (at == std::wstring::npos) break;
    text.replace(at, 2, value);
    at += value.size();
  }
  return text;
}

// Bytes in gigabytes to a tenth, as Windows counts them.
std::wstring Tenths(uint64_t bytes) {
  wchar_t text[32];
  swprintf_s(text, L"%.1f", static_cast<double>(bytes) / static_cast<double>(uint64_t{1} << 30));
  return text;
}

std::wstring Gigabytes(uint64_t bytes) { return Fill(config::kGigabytes, {Tenths(bytes)}); }

std::wstring Speed(uint64_t bytes) {
  const double megabytes = static_cast<double>(bytes) / static_cast<double>(1 << 20);
  wchar_t text[32];
  swprintf_s(text, megabytes < 10.0 ? L"%.1f" : L"%.0f", megabytes);
  return Fill(config::kMegabytesASecond, {text});
}

std::wstring TimeLeft(uint64_t left, uint64_t speed) {
  const double minutes = static_cast<double>(left) / static_cast<double>(speed) / 60.0;
  if (minutes < 1.5) return config::kDescMinuteLeft;
  if (minutes < 90.0) return Fill(config::kDescMinutesLeft, {std::to_wstring(std::lround(minutes))});
  return Fill(config::kDescHoursLeft, {std::to_wstring(std::lround(minutes / 60.0))});
}

float Fraction(uint64_t done, uint64_t total) {
  return total == 0 ? 0.0f : static_cast<float>(std::min(static_cast<double>(done) / static_cast<double>(total), 1.0));
}

uint64_t RuntimeBytes() {
  uint64_t total = 0;
  for (const config::RuntimeFile& file : config::kRuntimeFiles) total += file.size;
  return total;
}

uint64_t FileBytes(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
  return static_cast<uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow;
}

bool Exists(const std::wstring& path) { return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool SamePath(const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) == 0; }

std::wstring FolderOf(const std::wstring& path) { return path.substr(0, path.find_last_of(L'\\')); }

// A drive's root, as C:\, named as C:.
std::wstring DriveName(std::wstring root) {
  if (root.size() > 1 && root.back() == L'\\') root.pop_back();
  return root;
}

// The model the download makes in a folder, which an empty EraseModel means in the default one.
std::wstring ModelIn(const std::wstring& folder) { return folder + L"\\" + config::kModel.file; }

std::wstring ModelSetting(const std::wstring& path) { return SamePath(path, ModelIn(DefaultModelFolder())) ? std::wstring() : path; }

// What a file picked is, by how it begins rather than by its name.
enum class Picked { kOther, kPackage, kModel };

Picked Recognize(const std::wstring& path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file == INVALID_HANDLE_VALUE) return Picked::kOther;
  char magic[4] = {};
  DWORD read = 0;
  const bool whole = ReadFile(file, magic, sizeof(magic), &read, nullptr) && read == sizeof(magic);
  CloseHandle(file);
  if (whole && std::memcmp(magic, "MSCF", 4) == 0) return Picked::kPackage;
  if (whole && std::memcmp(magic, "GGUF", 4) == 0) return Picked::kModel;
  return Picked::kOther;
}

std::wstring KeyActionText(config::KeyAction action, const wchar_t* key) {
  switch (action) {
    case config::KeyAction::kQuick: return config::kDescKeyQuick;
    case config::KeyAction::kEditor: return config::kDescKeyEditor;
    default: return Fill(config::kDescKeyOff, {key});
  }
}

const wchar_t* LockedText(config::KeyAction action) {
  switch (action) {
    case config::KeyAction::kQuick: return config::kDescLockedQuick;
    case config::KeyAction::kEditor: return config::kDescLockedEditor;
    default: return config::kDescLockedOff;
  }
}

// What a hotkey does, and what else does it as its key stands.
std::wstring HotkeyText(const Settings& settings, int which) {
  std::wstring text = config::kHotkeyTexts[which];
  const config::Chord& chord = settings.hotkeys[static_cast<size_t>(which)];
  if (which == static_cast<int>(config::Hotkey::kUndo) && !chord.modifiers.shift) text += config::kDescUndoShift;
  if (which == static_cast<int>(config::Hotkey::kDelete) && chord.key == VK_DELETE) text += config::kDescDeleteBack;
  return text;
}

// A path too long for its room keeps its drive and as much of its end as fits.
std::wstring Fit(const std::wstring& text, float width, int pixels, const TextStyle& style) {
  if (text.empty() || MeasureText(text.c_str(), pixels, style) <= width) return text;
  const size_t head = std::min<size_t>(3, text.size());
  const std::wstring start = text.substr(0, head) + L"\x2026";
  size_t low = 0;
  size_t high = text.size() - head;
  while (low < high) {
    const size_t middle = (low + high + 1) / 2;
    const std::wstring candidate = start + text.substr(text.size() - middle);
    if (MeasureText(candidate.c_str(), pixels, style) <= width) {
      low = middle;
    } else {
      high = middle - 1;
    }
  }
  return start + text.substr(text.size() - low);
}

// A folder, or with `files` any number of files, chosen in Windows' own dialog.
std::vector<std::wstring> Pick(HWND owner, bool files, const std::wstring& start, const wchar_t* title) {
  const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  std::vector<std::wstring> chosen;
  {
    ComPtr<IFileOpenDialog> dialog;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
      DWORD options = 0;
      dialog->GetOptions(&options);
      dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (files ? FOS_FILEMUSTEXIST | FOS_ALLOWMULTISELECT : FOS_PICKFOLDERS));
      dialog->SetTitle(title);
      if (files) {
        const COMDLG_FILTERSPEC types[] = {{config::kPickLocalTypes, L"*.cab;*.gguf"}, {config::kPickAllTypes, L"*.*"}};
        dialog->SetFileTypes(ARRAYSIZE(types), types);
      }
      ComPtr<IShellItem> place;
      if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&place)))) {
        dialog->SetFolder(place.Get());
      }
      ComPtr<IShellItemArray> items;
      DWORD count = 0;
      if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResults(&items)) && SUCCEEDED(items->GetCount(&count))) {
        for (DWORD i = 0; i < count; ++i) {
          ComPtr<IShellItem> item;
          PWSTR path = nullptr;
          if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) chosen.emplace_back(path);
          CoTaskMemFree(path);
        }
      }
    }
  }
  if (SUCCEEDED(com)) CoUninitialize();
  return chosen;
}

std::wstring PickFolder(HWND owner, const std::wstring& start, const wchar_t* title) {
  std::vector<std::wstring> chosen = Pick(owner, false, start, title);
  return chosen.empty() ? std::wstring() : chosen.front();
}

const config::SetupPalette& Body(bool light) { return light ? config::kSetupLight : config::kSetupDark; }
const config::SettingsPalette& Colors(bool light) { return light ? config::kSettingsLight : config::kSettingsDark; }

// While a hotkey waits for keys, every key goes to the window and nowhere else, its release too. Modifiers already
// down when it began are left alone, so that Windows sees them come up.
HHOOK g_record_hook = nullptr;
HWND g_record_window = nullptr;
bool g_record_taken[256] = {};
bool g_record_earlier[256] = {};
constexpr DWORD kModifierKeys[] = {VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LWIN, VK_RWIN};

bool RecordHeld(std::initializer_list<DWORD> keys) {
  for (DWORD key : keys) {
    if (g_record_taken[key] || g_record_earlier[key]) return true;
  }
  return false;
}

bool RecordKeysHeld() { return std::find(std::begin(g_record_taken), std::end(g_record_taken), true) != std::end(g_record_taken); }

LRESULT CALLBACK RecordProc(int code, WPARAM wparam, LPARAM lparam) {
  if (code == HC_ACTION) {
    const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);
    const DWORD key = info->vkCode & 0xFF;
    const bool down = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
    if (g_record_earlier[key]) {
      if (!down) g_record_earlier[key] = false;
    } else if ((info->flags & LLKHF_INJECTED) == 0 && (down || g_record_taken[key])) {
      const bool again = down && g_record_taken[key];
      g_record_taken[key] = down;
      const LPARAM state = (down ? 1 : 0) | (RecordHeld({VK_LWIN, VK_RWIN}) ? 2 : 0) | (RecordHeld({VK_SHIFT, VK_LSHIFT, VK_RSHIFT}) ? 4 : 0) |
                           (RecordHeld({VK_CONTROL, VK_LCONTROL, VK_RCONTROL}) ? 8 : 0) | (RecordHeld({VK_MENU, VK_LMENU, VK_RMENU}) ? 16 : 0) |
                           (again ? 32 : 0);
      PostMessageW(g_record_window, SettingsPanel::kMsgRecordKey, key, state);
      return 1;
    }
  }
  return CallNextHookEx(nullptr, code, wparam, lparam);
}

}  // namespace

SettingsPanel::SettingsPanel(Compositor& compositor, Host& host) : compositor_(compositor), host_(host) {}

SettingsPanel::~SettingsPanel() { Unhook(); }

float SettingsPanel::Px(float dip) const { return std::round(dip * scale_); }

const SettingsPanel::Drawn& SettingsPanel::Text(const std::wstring& text, float dip, uint32_t color, bool label) const {
  const int pixels = static_cast<int>(Px(dip));
  std::wstring key = text;
  key += L'\x1f';
  key += std::to_wstring(pixels) + L' ' + std::to_wstring(color) + (label ? L" label" : L" text");
  auto [entry, fresh] = drawn_.try_emplace(std::move(key));
  Drawn& drawn = entry->second;
  drawn.used = true;
  if (fresh) {
    const TextStyle style = label ? LabelFace(color) : TextFace(color);
    const TextLine line = RenderText(text.c_str(), pixels, color, style);
    if (line.image) drawn.surface = compositor_.CreateSurface(line.image, false);
    drawn.width = line.image.width();
    drawn.height = line.image.height();
    drawn.baseline = line.baseline;
    drawn.cap_height = line.cap_height;
    drawn.origin = line.origin;
    drawn.advance = line.advance;
    drawn.carets = MeasureCarets(text.c_str(), pixels, style);
  }
  return drawn;
}

const SettingsPanel::Drawn& SettingsPanel::Picture(const std::wstring& key, const std::function<Image()>& draw) const {
  auto [entry, fresh] = drawn_.try_emplace(L'\x1e' + key);
  Drawn& drawn = entry->second;
  drawn.used = true;
  if (fresh) {
    const Image image = draw();
    if (image) drawn.surface = compositor_.CreateSurface(image, false);
    drawn.width = image.width();
    drawn.height = image.height();
  }
  return drawn;
}

SettingsPanel::Run SettingsPanel::MakeRun(const std::wstring& text, float dip, uint32_t color, bool label, IDCompositionVisual* parent,
                                          IDCompositionVisual* ink, float left, float center, float line) const {
  Run run;
  run.text = text;
  run.parent = parent;
  run.ink = ink;
  run.left = std::round(left);
  run.top = std::round(center - line * 0.5f);
  run.bottom = run.top + std::round(line);
  run.carets = Text(text, dip, color, label).carets;
  return run;
}

void SettingsPanel::AddText(std::vector<Run>& runs, IDCompositionVisual* parent, const std::wstring& text, float dip, uint32_t color,
                            bool label, float left, float center, float line, int heading) {
  ComPtr<IDCompositionVisual> ink = AddLine(parent, Text(text, dip, color, label), left, center);
  runs.push_back(MakeRun(text, dip, color, label, parent, ink.Get(), left, center, line));
  runs.back().heading = heading;
}

ComPtr<IDCompositionVisual> SettingsPanel::AddImage(IDCompositionVisual* parent, const Image& image, float left, float top) {
  ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
  if (image) visual->SetContent(compositor_.CreateSurface(image, false).Get());
  visual->SetOffsetX(std::round(left));
  visual->SetOffsetY(std::round(top));
  parent->AddVisual(visual.Get(), FALSE, nullptr);
  return visual;
}

ComPtr<IDCompositionVisual> SettingsPanel::AddDrawn(IDCompositionVisual* parent, const Drawn& drawn, float left, float top) {
  ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
  visual->SetContent(drawn.surface.Get());
  visual->SetOffsetX(std::round(left));
  visual->SetOffsetY(std::round(top));
  parent->AddVisual(visual.Get(), FALSE, nullptr);
  return visual;
}

// Set by its pen's start, with its capitals centered on `center`.
ComPtr<IDCompositionVisual> SettingsPanel::AddLine(IDCompositionVisual* parent, const Drawn& line, float left, float center) {
  return AddDrawn(parent, line, left - line.origin, center - (line.baseline - line.cap_height * 0.5f));
}

// A color under a rounded clip, as a visual that what is added to it shares the clip with.
ComPtr<IDCompositionVisual> SettingsPanel::AddRounded(IDCompositionVisual* parent, uint32_t argb, float left, float top, float width,
                                                      float height, float radius) {
  ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
  ComPtr<IDCompositionRectangleClip> clip = compositor_.CreateClip();
  clip->SetLeft(0.0f);
  clip->SetTop(0.0f);
  clip->SetRight(width);
  clip->SetBottom(height);
  SetClipRadii(clip.Get(), radius, nullptr);
  visual->SetClip(clip.Get());
  visual->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  visual->SetOffsetX(left);
  visual->SetOffsetY(top);
  visual->AddVisual(compositor_.CreateSolidVisual(argb, width, height).Get(), FALSE, nullptr);
  parent->AddVisual(visual.Get(), FALSE, nullptr);
  return visual;
}

// Broken between words to fit `width`, in the face and size of a row's description.
std::vector<std::wstring> SettingsPanel::Wrap(const std::wstring& text, float width) const {
  const TextMeasurer& measure = *measure_;
  std::vector<std::wstring> lines;
  std::wstring line;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find(L' ', start);
    if (end == std::wstring::npos) end = text.size();
    const std::wstring word = text.substr(start, end - start);
    std::wstring longer = line.empty() ? word : line + L' ' + word;
    if (!line.empty() && measure(longer) > width) {
      lines.push_back(std::move(line));
      line = word;
    } else {
      line = std::move(longer);
    }
    start = end + 1;
  }
  if (!line.empty()) lines.push_back(std::move(line));
  return lines;
}

// The sections reach at least as far as the heading's title does, and the page starts past them.
float SettingsPanel::ColumnRight() const {
  const float logo = Px(config::kHeaderLogo);
  const float pen = Px(config::kSectionsLeft) - LogoInset(static_cast<int>(logo)) + logo + Px(config::kHeaderGap);
  const int pixels = static_cast<int>(Px(config::kHeaderTitleSize));
  TextStyle face{config::kSetupTitleFaces, ARRAYSIZE(config::kSetupTitleFaces), FW_NORMAL, false, 1.0f};
  float title = MeasureText(config::kSetupTitleUpright, pixels, face);
  face.italic = true;
  title += MeasureText(config::kSetupTitleItalic, pixels, face);
  return std::max(Px(config::kSectionsLeft + config::kSectionsWidth), std::ceil(pen + title));
}

float SettingsPanel::ChoiceWidth(const std::vector<std::wstring>& labels) const {
  const uint32_t ink = Body(light_).title;
  float total = Px(config::kChoicePadding) * 2.0f;
  for (const std::wstring& label : labels) total += std::round(Text(label, config::kControlFontSize, ink, true).advance + Px(config::kChoiceInset) * 2.0f);
  return total;
}

bool SettingsPanel::BuiltFor(SIZE size, float scale, bool light) const {
  return built_ && size.cx == size_.cx && size.cy == size_.cy && scale == scale_ && light == light_;
}

void SettingsPanel::Build(IDCompositionVisual* parent, SIZE size, float scale, bool light, bool shown, bool live) {
  recording_ = -1;
  taken_ = false;
  Unhook();
  carried_ = -1;
  size_ = size;
  scale_ = scale;
  light_ = light;
  built_ = true;
  if (!live) {
    ReloadSettings();
    settings_ = CurrentSettings();
    for (auto& entry : drawn_) entry.second.used = false;
    measure_ = std::make_unique<TextMeasurer>(static_cast<int>(Px(config::kRowTextSize)), TextFace(Body(light_).text));
  }
  hover_ = -1;
  pressed_ = -1;
  selecting_ = false;
  anchor_ = Spot{};
  focus_ = Spot{};
  marks_.clear();
  runs_.clear();
  runs_stale_ = true;
  targets_.clear();
  sections_.clear();
  pages_.clear();
  switches_.clear();
  choices_.clear();
  buttons_.clear();
  notes_.clear();
  hotkeys_.clear();
  tools_.clear();
  tool_list_.clear();
  tool_holder_.Reset();
  tool_page_ = -1;
  extension_note_ = -1;
  bar_clip_.Reset();
  bar_right_ = AnimFloat{};
  for (PlaceSpot& place : places_) place = PlaceSpot{};
  page_count_ = ARRAYSIZE(kSections);
  page_ = std::clamp(page_, 0, page_count_ - 1);
  scrolls_.resize(static_cast<size_t>(page_count_), 0.0f);
  if (!live) {
    column_right_ = ColumnRight();
    divider_ = std::round(column_right_ + Px(config::kPageGap) * 0.5f);

    // Every button, the window's own too, is as wide as the longest label needs.
    const wchar_t* const labels[] = {
        config::kButtonOpen,     config::kButtonChange,   config::kButtonDefault,         config::kButtonReset,    config::kButtonConfirm,
        config::kButtonRestore,  config::kButtonUseLocal, config::kButtonDownload,        config::kButtonDownloadMissing,
        config::kButtonUpdate,   config::kButtonPause,    config::kButtonResume,          config::kButtonCancel,   config::kButtonRetry,
        config::kButtonView,     config::kButtonTransfer, config::kButtonRemove,          config::kSetupCheckUpdates,
        config::kSetupQuit,      config::kSetupRestart};
    const int label_pixels = static_cast<int>(Px(config::kControlFontSize));
    const TextStyle label_face = LabelFace(Body(light).title);
    float widest = 0.0f;
    for (const wchar_t* label : labels) widest = std::max(widest, MeasureText(label, label_pixels, label_face));
    button_width_ = std::max(Px(config::kButtonWidth), std::ceil(widest + Px(config::kButtonInset) * 2.0f));
  }

  // Laid out again in the same place, the old layout goes; under a new parent it stays with the old one, which may
  // still be fading out.
  if (root_ != nullptr && parent_.Get() == parent) parent->RemoveVisual(root_.Get());
  parent_ = parent;
  root_ = compositor_.CreateVisual();
  parent->AddVisual(root_.Get(), FALSE, nullptr);
  BuildSections(root_.Get());

  // A hairline the window's height parts the sections and the heading from the page.
  const config::SettingsPalette& colors = Colors(light_);
  ComPtr<IDCompositionVisual> divider =
      compositor_.CreateSolidVisual(Argb(colors.hairline, colors.hairline_alpha), 1.0f, static_cast<float>(size_.cy));
  divider->SetOffsetX(divider_);
  divider_effect_ = compositor_.CreateEffectGroup();
  divider->SetEffect(divider_effect_.Get());
  root_->AddVisual(divider.Get(), FALSE, nullptr);
  divider_alpha_ = AnimFloat{};
  divider_alpha_.Bind(divider_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));

  BuildPages(root_.Get(), live);
  if (!live) std::erase_if(drawn_, [](const auto& entry) { return !entry.second.used; });

  const float rise = Px(config::kSettingsRise);
  for (Section& section : sections_) {
    section.alpha.Snap(shown ? 1.0f : 0.0f);
    section.rise.Snap(shown ? 0.0f : rise);
  }
  divider_alpha_.Snap(shown ? 1.0f : 0.0f);
  chosen_alpha_.Snap(shown ? 1.0f : 0.0f);
  chosen_rise_.Snap(shown ? 0.0f : rise);
  for (int i = 0; i < page_count_; ++i) {
    pages_[i].alpha.Snap(shown && i == page_ ? 1.0f : 0.0f);
    pages_[i].rise.Snap(shown || i != page_ ? 0.0f : rise);
  }
}

void SettingsPanel::Arrive(const TimeBase& now) {
  for (size_t i = 0; i < sections_.size(); ++i) {
    const double delay = config::kSettingsArriveDelay + config::kSettingsStagger * static_cast<double>(i);
    sections_[i].alpha.To(device(), now, 1.0f, config::kSettingsArrive, delay);
    sections_[i].rise.To(device(), now, 0.0f, config::kSettingsArrive, delay);
  }
  divider_alpha_.To(device(), now, 1.0f, config::kSettingsArrive, config::kSettingsArriveDelay);
  const double chosen_delay = config::kSettingsArriveDelay + config::kSettingsStagger * page_;
  chosen_alpha_.To(device(), now, 1.0f, config::kSettingsArrive, chosen_delay);
  chosen_rise_.To(device(), now, 0.0f, config::kSettingsArrive, chosen_delay);
  const double page_delay = config::kSettingsArriveDelay + config::kSettingsPageDelay;
  pages_[page_].alpha.To(device(), now, 1.0f, config::kSettingsArrive, page_delay);
  pages_[page_].rise.To(device(), now, 0.0f, config::kSettingsArrive, page_delay);
}

void SettingsPanel::BuildSections(IDCompositionVisual* parent) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float left = Px(config::kSectionsLeft);
  const float width = column_right_ - left;
  const float height = Px(config::kSectionHeight);
  const float radius = Px(config::kSectionRadius);
  const float icon_size = Px(config::kSectionIcon);
  const float icon_left = left + Px(config::kSectionIconLeft);
  const float text_left = icon_left + icon_size + Px(config::kSectionTextGap);

  // The chosen section's pill lies under them all, and slides from one to the next.
  chosen_ = compositor_.CreateVisual();
  chosen_clip_ = compositor_.CreateClip();
  chosen_clip_->SetLeft(left);
  chosen_clip_->SetRight(left + width);
  SetClipRadii(chosen_clip_.Get(), radius, nullptr);
  chosen_->SetClip(chosen_clip_.Get());
  chosen_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  chosen_effect_ = compositor_.CreateEffectGroup();
  chosen_->SetEffect(chosen_effect_.Get());
  chosen_->AddVisual(compositor_.CreateSolidVisual(Argb(colors.chosen), static_cast<float>(size_.cx), static_cast<float>(size_.cy)).Get(), FALSE,
                     nullptr);
  parent->AddVisual(chosen_.Get(), FALSE, nullptr);
  chosen_top_ = AnimFloat{};
  chosen_bottom_ = AnimFloat{};
  chosen_alpha_ = AnimFloat{};
  chosen_rise_ = AnimFloat{};
  chosen_top_.Bind(chosen_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetTop));
  chosen_bottom_.Bind(chosen_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetBottom));
  chosen_alpha_.Bind(chosen_effect_.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  chosen_rise_.Bind(chosen_.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));

  sections_.resize(page_count_);
  float top = Px(config::kSectionsTop);
  for (int i = 0; i < page_count_; ++i) {
    Section& section = sections_[i];
    section.rect = RECT{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + width), static_cast<LONG>(top + height)};
    section.root = compositor_.CreateVisual();
    section.effect = compositor_.CreateEffectGroup();
    section.root->SetEffect(section.effect.Get());
    parent->AddVisual(section.root.Get(), FALSE, nullptr);
    section.alpha.Bind(section.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    section.rise.Bind(section.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));

    ComPtr<IDCompositionVisual> veil = AddRounded(section.root.Get(), Argb(colors.hover), left, top, width, height, radius);
    section.veil_effect = compositor_.CreateEffectGroup();
    veil->SetEffect(section.veil_effect.Get());
    section.veil.Bind(section.veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    section.veil.Snap(0.0f);

    const SettingsIcon icon = kSections[i].icon;
    const Drawn& picture = Picture(Key(L"icon", {static_cast<long long>(icon), std::lround(icon_size), body.title}),
                                   [&] { return RenderSettingsIcon(icon, static_cast<int>(icon_size), body.title); });
    AddDrawn(section.root.Get(), picture, icon_left, top + std::round((height - icon_size) * 0.5f));
    AddLine(section.root.Get(), Text(kSections[i].name, config::kSectionFontSize, body.title, false), text_left, top + height * 0.5f);
    targets_.push_back(Target{section.rect, -1, Kind::kSection, i, 0});
    if (i == page_) {
      chosen_top_.Snap(top);
      chosen_bottom_.Snap(top + height);
    }
    top += height + Px(config::kSectionGap);
  }
}

// A card: a hairline edge, deep red for the danger zone, around the surface, parted between rows unless they part
// themselves.
float SettingsPanel::AddGroup(IDCompositionVisual* parent, float top, const std::vector<float>& heights, bool parted, bool danger) {
  const config::SettingsPalette& colors = Colors(light_);
  float height = 0.0f;
  for (float row : heights) height += row;
  const float width = page_right_ - page_left_;
  const float radius = Px(config::kGroupRadius);
  const uint32_t hairline = Argb(colors.hairline, colors.hairline_alpha);
  AddRounded(parent, danger ? Argb(colors.danger, colors.danger_alpha) : hairline, page_left_, top, width, height, radius);
  AddRounded(parent, Argb(colors.surface), page_left_ + 1.0f, top + 1.0f, width - 2.0f, height - 2.0f, radius - 1.0f);
  if (parted) {
    const float inset = Px(config::kRowInset);
    float y = top;
    for (size_t i = 0; i + 1 < heights.size(); ++i) {
      y += heights[i];
      AddRounded(parent, hairline, page_left_ + inset, std::round(y), width - inset * 2.0f, 1.0f, 0.0f);
    }
  }
  return top + height;
}

// Each row is as tall as its title and the most lines its description may take, its control in the middle.
float SettingsPanel::AddCard(int page, float top, std::vector<Row>& rows, bool danger) {
  const config::SetupPalette& body = Body(light_);
  IDCompositionVisual* content = pages_[page].content.Get();
  const float inner_left = page_left_ + Px(config::kRowInset);
  const float inner_right = page_right_ - Px(config::kRowInset);
  const float pad = Px(config::kRowPadding);
  const float title_line = Px(config::kRowTitleLine);
  const float text_line = Px(config::kRowTextLine);
  std::vector<float> heights;
  std::vector<int> counts;
  std::vector<float> widths;
  for (const Row& row : rows) {
    const float width = inner_right - row.control - Px(config::kRowTextGap) - inner_left;
    int lines = 0;
    if (row.path) {
      const std::wstring text = row.text();
      lines = 1 + static_cast<int>(std::count(text.begin(), text.end(), L'\n'));
    } else if (row.text) {
      const std::vector<std::wstring> texts = row.variants.empty() ? std::vector<std::wstring>{row.text()} : row.variants;
      for (const std::wstring& text : texts) lines = std::max(lines, static_cast<int>(Wrap(text, width).size()));
    }
    widths.push_back(width);
    counts.push_back(lines);
    heights.push_back(lines > 0 ? pad * 2.0f + title_line + text_line * static_cast<float>(lines) : Px(config::kRowHeight));
  }
  const float bottom = AddGroup(content, top, heights, true, danger);

  float y = top;
  for (size_t i = 0; i < rows.size(); ++i) {
    const Row& row = rows[i];
    const RECT rect{static_cast<LONG>(page_left_), static_cast<LONG>(y), static_cast<LONG>(page_right_), static_cast<LONG>(y + heights[i])};
    const float title_center = counts[i] > 0 ? y + pad + title_line * 0.5f : y + heights[i] * 0.5f;
    if (row.title != nullptr) {
      AddText(pages_[page].runs, content, row.title, config::kRowFontSize, body.title, false, inner_left, title_center, title_line, 0);
    } else if (row.line_place >= 0) {
      places_[row.line_place] =
          PlaceSpot{page, RECT{static_cast<LONG>(page_left_), static_cast<LONG>(std::round(title_center - title_line * 0.5f)),
                               static_cast<LONG>(page_right_), static_cast<LONG>(std::round(title_center + title_line * 0.5f))}};
    }
    if (counts[i] > 0) AddNote(page, row, inner_left, y + pad + title_line + text_line * 0.5f, widths[i], counts[i]);
    if (row.place) row.place(rect);
    y += heights[i];
  }
  return bottom;
}

void SettingsPanel::BuildPages(IDCompositionVisual* parent, bool live) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float least_left = column_right_ + Px(config::kPageGap);
  const float most_right = size_.cx - Px(config::kPageRight);
  const float width = std::min(most_right - least_left, Px(config::kPageMaxWidth));
  page_left_ = std::round(least_left + (most_right - least_left - width) * 0.5f);
  page_right_ = page_left_ + std::round(width);
  const float inner_right = page_right_ - Px(config::kRowInset);
  const float band = Px(config::kHeaderBand);
  const float gap = Px(config::kButtonGap);

  // The pages' titles, their capitals level with the middle of the icon's tile.
  const float title_center = Px(config::kHeaderTop) + Px(config::kHeaderLogo) * 0.5f;
  const float title_line = std::round(Px(config::kPageTitleSize) * 1.4f);
  const float heading_line = std::round(Px(config::kSubheadingSize) * 1.4f);
  const float fade = Px(config::kScrollFade);

  SYSTEMTIME now{};
  GetLocalTime(&now);

  // Numbers chosen by name. One set by hand in settings.ini joins them as Custom while it is the one chosen.
  struct Numbers {
    Options options;
    std::vector<double> values;
  };
  const auto numbers = [](std::vector<double> values, std::vector<std::wstring> names, double current) {
    auto found = std::find_if(values.begin(), values.end(), [&](double value) { return std::fabs(value - current) < 1e-6; });
    if (found == values.end()) {
      const auto at = std::lower_bound(values.begin(), values.end(), current) - values.begin();
      values.insert(values.begin() + at, current);
      names.insert(names.begin() + at, config::kChoiceCustom);
      found = values.begin() + at;
    }
    Numbers result;
    result.options.chosen = static_cast<int>(found - values.begin());
    result.options.labels = std::move(names);
    for (double value : values) result.options.values.push_back(Number(value));
    result.values = std::move(values);
    return result;
  };
  const auto each = [](const std::vector<double>& values, auto text) {
    std::vector<std::wstring> variants;
    for (double value : values) variants.push_back(text(value));
    return variants;
  };
  const auto fixed = [](const wchar_t* text) { return std::function<std::wstring()>([text] { return std::wstring(text); }); };
  const auto chord = [this](config::Hotkey which) { return ChordText(settings_.hotkey(which)); };

  // The rows, each as its control and the text that says what it does.
  const auto toggle = [&](int p, const wchar_t* title, const wchar_t* key, bool on, std::function<std::wstring()> text) {
    Row row;
    row.title = title;
    row.text = std::move(text);
    row.control = Px(config::kSwitchWidth);
    row.place = [=, this](const RECT& r) { AddSwitch(pages_[p].content.Get(), p, key, -1, on, (r.top + r.bottom) * 0.5f, inner_right, r); };
    return row;
  };
  const auto choose = [&](int p, const wchar_t* title, const wchar_t* key, Options options, std::function<std::wstring()> text,
                          std::vector<std::wstring> variants) {
    Row row;
    row.title = title;
    row.text = std::move(text);
    row.variants = std::move(variants);
    row.control = ChoiceWidth(options.labels);
    row.place = [=, this](const RECT& r) { AddChoice(p, key, options, inner_right, (r.top + r.bottom) * 0.5f); };
    return row;
  };
  const auto button = [&](int p, const wchar_t* title, const wchar_t* text, Action action, const wchar_t* label, const wchar_t* confirm,
                          bool danger) {
    Row row;
    row.title = title;
    row.text = fixed(text);
    row.control = button_width_;
    row.place = [=, this](const RECT& r) { AddButton(p, action, label, confirm, inner_right, (r.top + r.bottom) * 0.5f, true, danger); };
    return row;
  };
  // One of the window's own: its line stands where the title would, and its button at the end.
  const auto window_row = [&](int p, Place line, Place button_place, const wchar_t* text) {
    Row row;
    row.text = fixed(text);
    row.control = button_width_;
    row.line_place = static_cast<int>(line);
    row.place = [=, this](const RECT& r) {
      const float height = Px(config::kControlHeight);
      const float top = std::round((r.top + r.bottom - height) * 0.5f);
      places_[static_cast<int>(button_place)] =
          PlaceSpot{p, RECT{static_cast<LONG>(inner_right - button_width_), static_cast<LONG>(top), static_cast<LONG>(inner_right),
                            static_cast<LONG>(top + height)}};
    };
    return row;
  };
  const auto path = [&](int p, const wchar_t* title, bool model) {
    Row row;
    row.title = title;
    row.path = true;
    row.text = [this, model] { return PathText(model); };
    row.control = button_width_ * 3.0f + gap * 2.0f;
    row.place = [=, this](const RECT& r) { AddPathButtons(p, model, inner_right, (r.top + r.bottom) * 0.5f); };
    return row;
  };
  const auto hotkey = [&](int p, int which) {
    Row row;
    row.title = config::kHotkeyNames[which];
    row.text = [this, which] { return HotkeyText(settings_, which); };
    const std::wstring plain = config::kHotkeyTexts[which];
    row.variants = {plain};
    if (which == static_cast<int>(config::Hotkey::kUndo)) row.variants.push_back(plain + config::kDescUndoShift);
    if (which == static_cast<int>(config::Hotkey::kDelete)) row.variants.push_back(plain + config::kDescDeleteBack);
    row.control = Px(config::kHotkeyWidth);
    row.place = [=, this](const RECT& r) { AddHotkey(p, which, inner_right, (r.top + r.bottom) * 0.5f); };
    return row;
  };
  const auto locked = [&](int p, const wchar_t* title, int field) {
    Row row;
    row.title = title;
    row.text = [this, field] { return std::wstring(LockedText(field == kPrintScreenField ? settings_.print_screen : settings_.win_shift_s)); };
    row.variants = Words({config::kDescLockedQuick, config::kDescLockedEditor, config::kDescLockedOff});
    row.control = Px(config::kHotkeyWidth);
    row.place = [=, this](const RECT& r) { AddHotkey(p, field, inner_right, (r.top + r.bottom) * 0.5f); };
    return row;
  };

  pages_.resize(page_count_);
  for (int p = 0; p < page_count_; ++p) {
    if (live && p != page_) continue;
    Page& page = pages_[p];
    page.root = compositor_.CreateVisual();
    page.effect = compositor_.CreateEffectGroup();
    page.root->SetEffect(page.effect.Get());
    parent->AddVisual(page.root.Get(), FALSE, nullptr);
    page.alpha.Bind(page.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    page.rise.Bind(page.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));

    AddText(page.runs, page.root.Get(), kSections[p].name, config::kPageTitleSize, body.title, true, page_left_, title_center, title_line, 1);
    page.runs.back().fixed = true;

    // Below the band the page scrolls, under a clip that stays, and once scrolled it fades out going under the band.
    ComPtr<IDCompositionVisual> view = compositor_.CreateVisual();
    ComPtr<IDCompositionRectangleClip> clip = compositor_.CreateClip();
    clip->SetLeft(0.0f);
    clip->SetTop(band);
    clip->SetRight(static_cast<float>(size_.cx));
    clip->SetBottom(static_cast<float>(size_.cy));
    view->SetClip(clip.Get());
    page.root->AddVisual(view.Get(), FALSE, nullptr);
    page.content = compositor_.CreateVisual();
    view->AddVisual(page.content.Get(), FALSE, nullptr);
    page.offset.Bind(page.content.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));
    IDCompositionVisual* content = page.content.Get();
    ComPtr<IDCompositionVisual> shade =
        AddImage(view.Get(), RenderFade(size_.cx - static_cast<int>(divider_) - 1, static_cast<int>(fade), body.body), divider_ + 1.0f, band);
    page.fade_effect = compositor_.CreateEffectGroup();
    shade->SetEffect(page.fade_effect.Get());
    page.fade.Bind(page.fade_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));

    float y = Px(config::kPageTop);
    float bottom = y;
    const auto heading = [&](const wchar_t* text, bool danger) {
      AddText(page.runs, content, text, config::kSubheadingSize, danger ? colors.danger : body.title, true, page_left_,
              y + Px(config::kSubheadingHeight) * 0.5f, heading_line, 2);
      y += Px(config::kSubheadingHeight);
    };
    const auto card = [&](std::vector<Row> rows, bool danger) {
      bottom = AddCard(p, y, rows, danger);
      y = bottom + Px(config::kGroupGap);
    };

    switch (p) {
      case kGeneralPage:
        heading(config::kHeadAppearance, false);
        card({choose(p, config::kRowTheme, kKeyTheme,
                     Options{Words({config::kChoiceSystem, config::kChoiceLight, config::kChoiceDark}), Spelled(kThemeWords),
                             static_cast<int>(settings_.theme)},
                     fixed(config::kDescTheme), {})},
             false);
        heading(config::kHeadRunning, false);
        card({window_row(p, Place::kStatusLine, Place::kStatusButton, config::kDescRunning)}, false);
        heading(config::kHeadUpdates, false);
        card({window_row(p, Place::kUpdateLine, Place::kUpdateButton, config::kDescUpdates),
              toggle(p, config::kRowAutoUpdate, kKeyAutoUpdate, settings_.auto_update, fixed(config::kDescAutoUpdate))},
             false);
        heading(config::kHeadDanger, true);
        card({button(p, config::kRowReset, config::kDescReset, Action::kReset, config::kButtonReset, config::kButtonConfirm, true)}, true);
        break;

      case kCapturePage: {
        const std::vector<std::wstring> actions = Words({config::kChoiceQuick, config::kChoiceEditor, config::kChoiceOff});
        const auto action_texts = [](const wchar_t* key) {
          return std::vector<std::wstring>{config::kDescKeyQuick, config::kDescKeyEditor, Fill(config::kDescKeyOff, {key})};
        };
        heading(config::kHeadKeys, false);
        card({choose(p, config::kRowPrintScreen, kKeyPrintScreen, Options{actions, Spelled(kKeyActionWords), static_cast<int>(settings_.print_screen)},
                     [this] { return KeyActionText(settings_.print_screen, config::kRowPrintScreen); }, action_texts(config::kRowPrintScreen)),
              choose(p, config::kRowWinShiftS, kKeyWinShiftS, Options{actions, Spelled(kKeyActionWords), static_cast<int>(settings_.win_shift_s)},
                     [this] { return KeyActionText(settings_.win_shift_s, config::kRowWinShiftS); }, action_texts(config::kRowWinShiftS))},
             false);

        heading(config::kHeadTaking, false);
        const Numbers delay = numbers(Listed(config::kCaptureDelayChoices),
                                      Words({config::kChoiceOff, config::kChoiceShort, config::kChoiceMedium, config::kChoiceLong}), settings_.capture_delay);
        const auto delay_text = [](double seconds) {
          return seconds <= 0.0 ? std::wstring(config::kDescDelayOff) : Fill(config::kDescDelay, {Number(seconds)});
        };
        card({choose(p, config::kRowDelay, kKeyCaptureDelay, delay.options, [this, delay_text] { return delay_text(settings_.capture_delay); },
                     each(delay.values, delay_text)),
              choose(p, config::kRowFlash, kKeyCaptureFlash,
                     Options{Words({config::kChoiceOff, config::kChoiceSoft, config::kChoiceNormal, config::kChoiceBright}), Spelled(kFlashWords),
                             static_cast<int>(settings_.flash)},
                     fixed(config::kDescFlash), {}),
              toggle(p, config::kRowPointer, kKeyCapturePointer, settings_.capture_pointer, fixed(config::kDescPointer)),
              toggle(p, config::kRowShowInShots, kKeyCaptureIncludesThumbnails, settings_.capture_includes_thumbnails,
                     fixed(config::kDescShowInShots))},
             false);

        heading(config::kHeadThumbnails, false);
        const Numbers dwell = numbers(Listed(config::kDwellChoices),
                                      Words({config::kChoiceShort, config::kChoiceMedium, config::kChoiceLong, config::kChoiceVeryLong}),
                                      settings_.dwell_seconds);
        const auto dwell_text = [](double seconds) { return Fill(config::kDescDwell, {Number(seconds)}); };
        const auto click_text = [](config::ClickAction click) {
          return std::wstring(click == config::ClickAction::kEditor ? config::kDescClickEditor : config::kDescClickViewer);
        };
        card({choose(p, config::kRowCardSize, kKeyThumbnailSize,
                     Options{Words({config::kChoiceSmall, config::kChoiceMedium, config::kChoiceLarge}), Spelled(kCardSizeWords),
                             static_cast<int>(settings_.card_size)},
                     fixed(config::kDescCardSize), {}),
              choose(p, config::kRowDwell, kKeyDwellSeconds, dwell.options, [this, dwell_text] { return dwell_text(settings_.dwell_seconds); },
                     each(dwell.values, dwell_text)),
              choose(p, config::kRowClick, kKeyThumbnailClick,
                     Options{Words({config::kChoiceEditor, config::kChoiceViewer}), Spelled(kClickWords), static_cast<int>(settings_.thumbnail_click)},
                     [this, click_text] { return click_text(settings_.thumbnail_click); }, Words({config::kDescClickEditor, config::kDescClickViewer}))},
             false);

        heading(config::kHeadParts, false);
        card({toggle(p, config::kRowNoTaskbar, kKeyOfferNoTaskbar, settings_.offer_no_taskbar,
                     [chord] { return Fill(config::kDescNoTaskbar, {chord(config::Hotkey::kPreviousPart), chord(config::Hotkey::kNextPart)}); })},
             false);

        heading(config::kHeadScrolling, false);
        const std::vector<std::wstring> lengths = Words({config::kChoiceShort, config::kChoiceMedium, config::kChoiceLong});
        const Numbers start = numbers(Listed(config::kScrollStartChoices), lengths, settings_.scroll_start_seconds);
        const Numbers idle = numbers(Listed(config::kScrollIdleChoices), lengths, settings_.scroll_idle_seconds);
        const Numbers height = numbers(Listed(config::kScrollHeightChoices), lengths, settings_.scroll_max_height);
        const auto start_text = [](double seconds) { return Fill(config::kDescScrollStart, {Number(seconds)}); };
        const auto idle_text = [chord](double seconds) { return Fill(config::kDescScrollIdle, {Number(seconds), chord(config::Hotkey::kScroll)}); };
        const auto height_text = [](double pixels) { return Fill(config::kDescScrollHeight, {Grouped(pixels)}); };
        card({toggle(p, config::kRowOfferScrolling, kKeyOfferScrolling, settings_.offer_scrolling,
                     [chord] { return Fill(config::kDescOfferScrolling, {chord(config::Hotkey::kScroll)}); }),
              choose(p, config::kRowScrollStart, kKeyScrollStartSeconds, start.options,
                     [this, start_text] { return start_text(settings_.scroll_start_seconds); }, each(start.values, start_text)),
              choose(p, config::kRowScrollIdle, kKeyScrollIdleSeconds, idle.options,
                     [this, idle_text] { return idle_text(settings_.scroll_idle_seconds); }, each(idle.values, idle_text)),
              choose(p, config::kRowScrollHeight, kKeyScrollMaxHeight, height.options,
                     [this, height_text] { return height_text(settings_.scroll_max_height); }, each(height.values, height_text))},
             false);

        heading(config::kHeadSaving, false);
        const auto format_text = [](config::FileFormat format) {
          return std::wstring(format == config::FileFormat::kPng ? config::kDescPng : config::kDescJpeg);
        };
        const auto name_text = [now](config::FileNaming naming, config::FileFormat format) {
          return Fill(config::kDescFileName, {ShotFileName(now, naming) + ShotFileExtension(format)});
        };
        std::vector<std::wstring> names;
        for (size_t i = 0; i < std::size(kFileNameWords); ++i) names.push_back(name_text(static_cast<config::FileNaming>(i), settings_.file_format));
        const auto bin_text = [](bool recycle) { return std::wstring(recycle ? config::kDescRecycle : config::kDescDelete); };
        card({path(p, config::kRowGallery, false),
              choose(p, config::kRowFormat, kKeyFileFormat,
                     Options{Words({config::kChoicePng, config::kChoiceJpeg}), Spelled(kFileFormatWords), static_cast<int>(settings_.file_format)},
                     [this, format_text] { return format_text(settings_.file_format); }, Words({config::kDescPng, config::kDescJpeg})),
              choose(p, config::kRowFileName, kKeyFileName,
                     Options{Words({config::kChoiceStandard, config::kChoiceDateOnly, config::kChoiceCompact}), Spelled(kFileNameWords),
                             static_cast<int>(settings_.file_naming)},
                     [this, name_text] { return name_text(settings_.file_naming, settings_.file_format); }, names),
              toggle(p, config::kRowClipboard, kKeyCopyToClipboard, settings_.copy_to_clipboard, fixed(config::kDescClipboard)),
              choose(p, config::kRowBin, kKeyDeleteToRecycleBin,
                     Options{Words({config::kChoiceRecycle, config::kChoiceDelete}), {Flag(true), Flag(false)}, settings_.delete_to_recycle_bin ? 0 : 1},
                     [this, bin_text] { return bin_text(settings_.delete_to_recycle_bin); }, Words({config::kDescRecycle, config::kDescDelete}))},
             false);
        break;
      }

      case kEditorPage:
        heading(config::kHeadTools, false);
        bottom = AddTools(p, y);
        y = bottom + Px(config::kGroupGap);
        break;

      case kHotkeysPage: {
        const auto at = [](config::Hotkey which) { return static_cast<int>(which); };
        heading(config::kHeadKeys, false);
        card({locked(p, config::kRowPrintScreen, kPrintScreenField), locked(p, config::kRowWinShiftS, kWinShiftSField)}, false);
        heading(config::kHeadParts, false);
        card({hotkey(p, at(config::Hotkey::kPreviousPart)), hotkey(p, at(config::Hotkey::kNextPart))}, false);
        heading(config::kHeadScrolling, false);
        card({hotkey(p, at(config::Hotkey::kScroll))}, false);
        heading(config::kHeadThumbnails, false);
        card({hotkey(p, at(config::Hotkey::kCancelDrag))}, false);
        heading(config::kHeadEditor, false);
        std::vector<Row> editor;
        for (int which = config::kEditorHotkeys; which < config::kHotkeyCount; ++which) editor.push_back(hotkey(p, which));
        card(std::move(editor), false);
        card({button(p, config::kRowRestoreHotkeys, config::kDescRestoreHotkeys, Action::kRestoreHotkeys, config::kButtonRestore, nullptr, false)},
             false);
        break;
      }

      // One card, its rows as the extension stands: what it offers first, then either what getting the model takes or
      // how it runs.
      case kExtensionsPage: {
        look_ = Observe();
        if (card_text_.empty()) {
          const GraphicsCard best = BestCard();
          card_text_ = best.memory >= config::kEraseCardMemory ? Fill(config::kDescCard, {best.name}) : std::wstring(config::kDescNoCard);
        }
        heading(config::kHeadEraser, false);
        std::vector<Row> rows;
        Row first;
        first.title = config::kRowExtension;
        first.text = [this] { return look_.text; };
        first.variants = {look_.text, Fill(config::kDescFetched, {Tenths(config::kModel.size), Gigabytes(config::kModel.size)}) +
                                          L" \x00B7 " + Speed(uint64_t{888} << 20) + L" \x00B7 " + Fill(config::kDescMinutesLeft, {L"88"})};
        first.control = look_.stage == Stage::kReady ? 0.0f : button_width_ * 2.0f + gap;
        first.place = [=, this](const RECT& r) { AddStageButtons(p, inner_right, (r.top + r.bottom) * 0.5f); };
        rows.push_back(std::move(first));
        if (look_.setup) {
          Row machine;
          machine.title = config::kRowThisPc;
          machine.text = [this] { return card_text_; };
          rows.push_back(std::move(machine));
          Row folder;
          folder.title = config::kRowModelFolder;
          folder.path = true;
          folder.text = [] {
            const std::wstring at = FolderOf(EraseModelPath());
            const Volume volume = ExamineVolume(at);
            if (volume.root.empty()) return at;
            return at + L"\n" + Fill(config::kDescFree, {Gigabytes(volume.free), DriveName(volume.root)}) + (volume.spinning ? config::kDescSpinning : L"");
          };
          folder.control = button_width_ * 3.0f + gap * 2.0f;
          folder.place = [=, this](const RECT& r) {
            const float middle = (r.top + r.bottom) * 0.5f;
            float x = AddButton(p, Action::kChangeFolder, config::kButtonChange, nullptr, inner_right, middle, true, false) - gap;
            x = AddButton(p, Action::kOpenFolder, config::kButtonOpen, nullptr, x, middle, true, false) - gap;
            AddButton(p, Action::kDefaultFolder, config::kButtonDefault, nullptr, x, middle, !settings_.erase_model.empty(), false);
          };
          rows.push_back(std::move(folder));
          rows.push_back(button(p, config::kRowLicense, config::kDescLicense, Action::kLicense, config::kButtonView, nullptr, false));
        } else {
          rows.push_back(choose(p, config::kRowEraseOn, kKeyEraseOnProcessor,
                                Options{Words({config::kChoiceCard, config::kChoiceProcessor}), {Flag(false), Flag(true)}, settings_.erase_on_processor ? 1 : 0},
                                [this] { return std::wstring(settings_.erase_on_processor ? config::kDescEraseProcessor : config::kDescEraseCard); },
                                Words({config::kDescEraseCard, config::kDescEraseProcessor})));
          rows.push_back(path(p, config::kRowEraseModel, true));
        }
        extension_note_ = static_cast<int>(notes_.size());
        card(std::move(rows), false);
        if (!look_.setup) {
          heading(config::kHeadDanger, true);
          Row remove;
          remove.title = config::kRowRemoveExtension;
          const std::wstring freed = Fill(config::kDescRemoveExtension, {Gigabytes(RuntimeBytes() + FileBytes(ReadModelText(kValueModelOurs)))});
          remove.text = [freed] { return freed; };
          remove.control = button_width_;
          remove.place = [=, this](const RECT& r) {
            AddButton(p, Action::kRemove, config::kButtonRemove, config::kButtonConfirm, inner_right, (r.top + r.bottom) * 0.5f, true, true);
          };
          card({std::move(remove)}, true);
        }
        break;
      }

      default:
        break;
    }

    // A thumb along the window's right edge shows how far a page too long for the window is scrolled.
    page.reach = std::max(0.0f, bottom + Px(config::kPageBottom) - static_cast<float>(size_.cy));
    if (page.reach > 0.0f) {
      const float view_height = size_.cy - band;
      const float track_top = band + Px(config::kScrollThumbInset);
      const float track = size_.cy - Px(config::kScrollThumbInset) - track_top;
      const float thumb_width = Px(config::kScrollThumbWidth);
      const float thumb_height = std::max(Px(config::kScrollThumbLeast), std::round(track * view_height / (view_height + page.reach)));
      page.thumb = AddRounded(page.root.Get(), Argb(colors.hairline, colors.thumb_alpha), size_.cx - Px(config::kScrollThumbInset) - thumb_width,
                              track_top, thumb_width, thumb_height, thumb_width * 0.5f);
      page.thumb_top_least = track_top;
      page.thumb_room = track - thumb_height;
      page.thumb_top.Bind(page.thumb.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));
    }
    ScrollTo(p, scrolls_[p], false);
  }
}

int SettingsPanel::AddSwitch(IDCompositionVisual* parent, int page, const wchar_t* key, int tool, bool on, float middle, float right,
                             const RECT& target) {
  const config::SettingsPalette& colors = Colors(light_);
  const float width = Px(config::kSwitchWidth);
  const float height = Px(config::kSwitchHeight);
  const float knob = Px(config::kSwitchKnob);
  const float inset = std::round((height - knob) * 0.5f);
  const float radius = Px(config::kSwitchRadius);
  const float top = std::round(middle - height * 0.5f);

  Switch control;
  control.key = key;
  control.tool = tool;
  control.on = on;
  control.rest_left[0] = inset;
  control.rest_right[0] = inset + knob;
  control.rest_left[1] = width - inset - knob;
  control.rest_right[1] = width - inset;
  control.stretch = Px(config::kSwitchStretch);

  ComPtr<IDCompositionVisual> track = AddRounded(parent, Argb(colors.off), right - width, top, width, height, radius);
  ComPtr<IDCompositionVisual> lit = compositor_.CreateSolidVisual(Argb(colors.on), width, height);
  control.on_effect[0] = compositor_.CreateEffectGroup();
  lit->SetEffect(control.on_effect[0].Get());
  track->AddVisual(lit.Get(), FALSE, nullptr);

  ComPtr<IDCompositionVisual> knob_visual = compositor_.CreateVisual();
  control.knob_clip = compositor_.CreateClip();
  control.knob_clip->SetTop(inset);
  control.knob_clip->SetBottom(inset + knob);
  SetClipRadii(control.knob_clip.Get(), std::max(radius - inset, 1.0f), nullptr);
  knob_visual->SetClip(control.knob_clip.Get());
  knob_visual->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  knob_visual->AddVisual(compositor_.CreateSolidVisual(Argb(colors.off_knob), width, height).Get(), FALSE, nullptr);
  ComPtr<IDCompositionVisual> knob_lit = compositor_.CreateSolidVisual(Argb(colors.on_knob), width, height);
  control.on_effect[1] = compositor_.CreateEffectGroup();
  knob_lit->SetEffect(control.on_effect[1].Get());
  knob_visual->AddVisual(knob_lit.Get(), FALSE, nullptr);
  track->AddVisual(knob_visual.Get(), FALSE, nullptr);

  control.on_alpha.Bind(control.on_effect[0].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  control.on_alpha.Bind(control.on_effect[1].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  control.left.Bind(control.knob_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetLeft));
  control.right.Bind(control.knob_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  control.on_alpha.Snap(on ? 1.0f : 0.0f);
  control.left.Snap(control.rest_left[on ? 1 : 0]);
  control.right.Snap(control.rest_right[on ? 1 : 0]);

  const int index = static_cast<int>(targets_.size());
  targets_.push_back(Target{target, page, Kind::kSwitch, static_cast<int>(switches_.size()), 0});
  switches_.push_back(std::move(control));
  return index;
}

void SettingsPanel::AddChoice(int page, const wchar_t* key, Options options, float right, float middle) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float height = Px(config::kControlHeight);
  const float pad = Px(config::kChoicePadding);
  const float inset = Px(config::kChoiceInset);
  const float inner = height - pad * 2.0f;
  const float radius = Px(config::kControlRadius);
  const float inner_radius = std::max(radius - pad, 1.0f);

  std::vector<const Drawn*> inks;
  std::vector<const Drawn*> darks;
  std::vector<float> widths;
  float total = pad * 2.0f;
  for (const std::wstring& option : options.labels) {
    inks.push_back(&Text(option, config::kControlFontSize, body.title, true));
    darks.push_back(&Text(option, config::kControlFontSize, colors.pill_ink, true));
    widths.push_back(std::round(inks.back()->advance + inset * 2.0f));
    total += widths.back();
  }
  const float left = std::round(right - total);
  const float top = std::round(middle - height * 0.5f);
  ComPtr<IDCompositionVisual> groove = AddRounded(pages_[page].content.Get(), Argb(colors.groove), left, top, total, height, radius);

  Choice choice;
  choice.key = key;
  choice.values = std::move(options.values);
  choice.chosen = std::clamp(options.chosen, 0, static_cast<int>(widths.size()) - 1);
  choice.veils.resize(widths.size());
  float x = pad;
  for (size_t i = 0; i < widths.size(); ++i) {
    choice.lefts.push_back(x);
    choice.rights.push_back(x + widths[i]);
    choice.cells.push_back(RECT{static_cast<LONG>(left + x), static_cast<LONG>(top), static_cast<LONG>(left + x + widths[i]),
                                static_cast<LONG>(top + height)});
    ComPtr<IDCompositionVisual> veil = AddRounded(groove.Get(), Argb(body.secondary.hover), x, pad, widths[i], inner, inner_radius);
    choice.veil_effects.push_back(compositor_.CreateEffectGroup());
    veil->SetEffect(choice.veil_effects.back().Get());
    choice.veils[i].Bind(choice.veil_effects.back().Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    choice.veils[i].Snap(0.0f);
    AddLine(groove.Get(), *inks[i], x + std::round((widths[i] - inks[i]->advance) * 0.5f), height * 0.5f);
    x += widths[i];
  }

  // The dark labels live inside the pill's clip, so the sliding pill turns each label over exactly as it passes.
  ComPtr<IDCompositionVisual> pill = compositor_.CreateVisual();
  choice.pill_clip = compositor_.CreateClip();
  choice.pill_clip->SetTop(pad);
  choice.pill_clip->SetBottom(height - pad);
  SetClipRadii(choice.pill_clip.Get(), inner_radius, nullptr);
  pill->SetClip(choice.pill_clip.Get());
  pill->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  pill->AddVisual(compositor_.CreateSolidVisual(Argb(colors.pill), total, height).Get(), FALSE, nullptr);
  for (size_t i = 0; i < widths.size(); ++i) {
    AddLine(pill.Get(), *darks[i], choice.lefts[i] + std::round((widths[i] - darks[i]->advance) * 0.5f), height * 0.5f);
  }
  groove->AddVisual(pill.Get(), FALSE, nullptr);
  choice.pill_left.Bind(choice.pill_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetLeft));
  choice.pill_right.Bind(choice.pill_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  choice.pill_left.Snap(choice.lefts[choice.chosen]);
  choice.pill_right.Snap(choice.rights[choice.chosen]);

  const int index = static_cast<int>(choices_.size());
  for (size_t i = 0; i < widths.size(); ++i) targets_.push_back(Target{choice.cells[i], page, Kind::kChoice, index, static_cast<int>(i)});
  choices_.push_back(std::move(choice));
}

// A danger button is deep red at rest. One that asks for a second press turns, under the pointer, to its other label.
float SettingsPanel::AddButton(int page, Action action, const wchar_t* label, const wchar_t* confirm, float right, float middle, bool shown,
                               bool danger) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const config::SetupButtonColors& look = danger ? body.danger : body.secondary;
  const float height = Px(config::kControlHeight);
  const float width = button_width_;
  const float left = std::round(right - width);
  const float top = std::round(middle - height * 0.5f);
  const Drawn& text = Text(label, config::kControlFontSize, danger ? look.ink : body.title, true);

  Button button;
  button.action = action;
  button.rect = RECT{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + width), static_cast<LONG>(top + height)};
  button.shown = shown;
  button.hover_alpha = look.hover_alpha;
  button.root = compositor_.CreateVisual();
  button.root->SetOffsetX(left);
  button.root->SetOffsetY(top);
  button.effect = compositor_.CreateEffectGroup();
  button.root->SetEffect(button.effect.Get());
  button.scale = compositor_.CreateScale();
  button.scale->SetCenterX(width * 0.5f);
  button.scale->SetCenterY(height * 0.5f);
  button.root->SetTransform(button.scale.Get());
  pages_[page].content->AddVisual(button.root.Get(), FALSE, nullptr);

  ComPtr<IDCompositionVisual> face =
      AddRounded(button.root.Get(), Argb(danger ? look.face : colors.groove), 0.0f, 0.0f, width, height, Px(config::kControlRadius));
  AddLine(face.Get(), text, std::round((width - text.advance) * 0.5f), height * 0.5f);
  if (confirm != nullptr) {
    ComPtr<IDCompositionVisual> asking = compositor_.CreateVisual();
    button.confirm_effect = compositor_.CreateEffectGroup();
    asking->SetEffect(button.confirm_effect.Get());
    asking->AddVisual(compositor_.CreateSolidVisual(Argb(danger ? colors.confirm : body.danger.face), width, height).Get(), FALSE, nullptr);
    const Drawn& words = Text(confirm, config::kControlFontSize, body.danger.ink, true);
    AddLine(asking.Get(), words, std::round((width - words.advance) * 0.5f), height * 0.5f);
    face->AddVisual(asking.Get(), FALSE, nullptr);
    button.confirm.Bind(button.confirm_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    button.confirm.Snap(0.0f);
  }
  ComPtr<IDCompositionVisual> veil = compositor_.CreateSolidVisual(Argb(look.hover), width, height);
  button.veil_effect = compositor_.CreateEffectGroup();
  veil->SetEffect(button.veil_effect.Get());
  face->AddVisual(veil.Get(), FALSE, nullptr);

  button.alpha.Bind(button.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  button.press.Bind(button.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  button.press.Bind(button.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));
  button.veil.Bind(button.veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  button.alpha.Snap(shown ? 1.0f : 0.0f);
  button.press.Snap(1.0f);
  button.veil.Snap(0.0f);

  targets_.push_back(Target{button.rect, page, Kind::kButton, static_cast<int>(buttons_.size()), 0});
  buttons_.push_back(std::move(button));
  return left;
}

// Change, or for the model Transfer, then Open, and while a path of the user's own is set, Default. The model's path is
// the user's own only when it is not the one the download made.
void SettingsPanel::AddPathButtons(int page, bool model, float right, float middle) {
  const float gap = Px(config::kButtonGap);
  float x = AddButton(page, model ? Action::kTransferModel : Action::kChangeGallery, model ? config::kButtonTransfer : config::kButtonChange, nullptr,
                      right, middle, true, false) -
            gap;
  x = AddButton(page, model ? Action::kOpenModel : Action::kOpenGallery, config::kButtonOpen, nullptr, x, middle, true, false) - gap;
  const bool custom = model ? !settings_.erase_model.empty() && !SamePath(settings_.erase_model, ReadModelText(kValueModelOurs))
                            : !settings_.gallery_folder.empty();
  AddButton(page, model ? Action::kDefaultModel : Action::kDefaultGallery, config::kButtonDefault, nullptr, x, middle, custom, false);
}

// What the stage offers, from the right: the bar where a part is on its way, and the buttons.
void SettingsPanel::AddStageButtons(int page, float right, float middle) {
  const float left = right - button_width_ - Px(config::kButtonGap);
  const auto pair = [&](Action action, const wchar_t* label, Action other, const wchar_t* other_label) {
    AddButton(page, action, label, nullptr, right, middle, true, false);
    AddButton(page, other, other_label, nullptr, left, middle, true, false);
  };
  switch (look_.stage) {
    case Stage::kAbsent: pair(Action::kDownload, config::kButtonDownload, Action::kUseLocal, config::kButtonUseLocal); break;
    case Stage::kRuntimeMissing:
    case Stage::kModelMissing: pair(Action::kDownload, config::kButtonDownloadMissing, Action::kUseLocal, config::kButtonUseLocal); break;
    case Stage::kNewer: pair(Action::kDownload, config::kButtonUpdate, Action::kUseLocal, config::kButtonUseLocal); break;
    case Stage::kPaused: pair(Action::kResume, config::kButtonResume, Action::kCancel, config::kButtonCancel); break;
    case Stage::kWaiting: pair(Action::kRetry, config::kButtonRetry, Action::kCancel, config::kButtonCancel); break;
    case Stage::kDownloading:
      AddBar(page, right, middle);
      AddButton(page, Action::kPause, config::kButtonPause, nullptr, left, middle, true, false);
      break;
    case Stage::kWorking:
      AddBar(page, right, middle);
      AddButton(page, Action::kCancel, config::kButtonCancel, nullptr, left, middle, true, false);
      break;
    case Stage::kChecking: AddBar(page, right, middle); break;
    case Stage::kReady: break;
  }
}

// A thin bar a button wide, in the page's ink: the button pressed to start, turned into how far it has come.
void SettingsPanel::AddBar(int page, float right, float middle) {
  const float height = Px(config::kExtensionBar);
  const float width = button_width_;
  ComPtr<IDCompositionVisual> track = AddRounded(pages_[page].content.Get(), Argb(Colors(light_).groove), std::round(right - width),
                                                 std::round(middle - height * 0.5f), width, height, height * 0.5f);
  ComPtr<IDCompositionVisual> fill = compositor_.CreateVisual();
  bar_clip_ = compositor_.CreateClip();
  bar_clip_->SetLeft(0.0f);
  bar_clip_->SetTop(0.0f);
  bar_clip_->SetBottom(height);
  SetClipRadii(bar_clip_.Get(), height * 0.5f, nullptr);
  fill->SetClip(bar_clip_.Get());
  fill->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  fill->AddVisual(compositor_.CreateSolidVisual(Argb(Body(light_).title), width, height).Get(), FALSE, nullptr);
  track->AddVisual(fill.Get(), FALSE, nullptr);
  bar_width_ = width;
  bar_right_ = AnimFloat{};
  bar_right_.Bind(bar_clip_.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  bar_right_.Snap(width * std::max(look_.progress, 0.0f));
}

void SettingsPanel::AddNote(int page, const Row& row, float left, float center, float width, int lines) {
  Note note;
  note.page = page;
  note.left = left;
  note.center = center;
  note.width = width;
  note.lines = lines;
  note.path = row.path;
  note.text = row.text;
  for (int i = 0; i < 2; ++i) {
    note.fader.visual[i] = compositor_.CreateVisual();
    note.fader.effect[i] = compositor_.CreateEffectGroup();
    note.fader.visual[i]->SetEffect(note.fader.effect[i].Get());
    pages_[page].content->AddVisual(note.fader.visual[i].Get(), FALSE, nullptr);
    note.fader.alpha[i].Bind(note.fader.effect[i].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    note.fader.alpha[i].Snap(0.0f);
  }
  notes_.push_back(std::move(note));
  ShowNote(notes_.back(), false);
}

// Locked, a screenshot key's keycaps stand in grey at the row's end. Any other hotkey sits in a field that a click sets
// waiting for new keys.
void SettingsPanel::AddHotkey(int page, int which, float right, float middle) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float width = Px(config::kHotkeyWidth);
  const float height = Px(config::kControlHeight);
  const float radius = Px(config::kControlRadius);
  const float left = std::round(right - width);
  const float top = std::round(middle - height * 0.5f);

  HotkeyField field;
  field.which = which;
  field.rect = RECT{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + width), static_cast<LONG>(top + height)};
  field.root = compositor_.CreateVisual();
  field.root->SetOffsetX(left);
  field.root->SetOffsetY(top);
  pages_[page].content->AddVisual(field.root.Get(), FALSE, nullptr);
  if (which >= 0) {
    ComPtr<IDCompositionVisual> groove = AddRounded(field.root.Get(), Argb(colors.groove), 0.0f, 0.0f, width, height, radius);
    ComPtr<IDCompositionVisual> veil = compositor_.CreateSolidVisual(Argb(body.secondary.hover), width, height);
    field.veil_effect = compositor_.CreateEffectGroup();
    veil->SetEffect(field.veil_effect.Get());
    groove->AddVisual(veil.Get(), FALSE, nullptr);
    field.veil.Bind(field.veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    field.veil.Snap(0.0f);
    const float stroke = Px(config::kSetupFocusStroke);
    const Drawn& outline = Picture(Key(L"ring", {std::lround(width), std::lround(height), std::lround(radius), std::lround(stroke), colors.on}),
                                   [&] { return RenderRoundedOutline(static_cast<int>(width), static_cast<int>(height), radius, stroke, colors.on); });
    ComPtr<IDCompositionVisual> ring = AddDrawn(field.root.Get(), outline, 0.0f, 0.0f);
    field.ring_effect = compositor_.CreateEffectGroup();
    ring->SetEffect(field.ring_effect.Get());
    field.ring.Bind(field.ring_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    field.ring.Snap(0.0f);
  }
  for (int i = 0; i < 2; ++i) {
    field.face.visual[i] = compositor_.CreateVisual();
    field.face.effect[i] = compositor_.CreateEffectGroup();
    field.face.visual[i]->SetEffect(field.face.effect[i].Get());
    field.root->AddVisual(field.face.visual[i].Get(), FALSE, nullptr);
    field.face.alpha[i].Bind(field.face.effect[i].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    field.face.alpha[i].Snap(0.0f);
  }
  const int index = static_cast<int>(hotkeys_.size());
  if (which >= 0) targets_.push_back(Target{field.rect, page, Kind::kHotkey, index, 0});
  hotkeys_.push_back(std::move(field));
  ShowHotkey(hotkeys_.back(), false);
}

// The markup tools, a row each in the toolbar's order, on a card of their own. A row is carried anywhere but by its
// switch, and the others make room; pressed without moving, it turns on or off.
float SettingsPanel::AddTools(int page, float top) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  IDCompositionVisual* content = pages_[page].content.Get();
  const float inset = Px(config::kRowInset);
  const float inner_left = page_left_ + inset;
  const float inner_right = page_right_ - inset;
  const float width = page_right_ - page_left_;
  const float grip = Px(config::kGripSize);
  const float text_left = inner_left + grip + Px(config::kGripGap);
  const float switch_width = Px(config::kSwitchWidth);
  const float text_width = inner_right - switch_width - Px(config::kRowTextGap) - text_left;
  const float pad = Px(config::kRowPadding);
  const float title_line = Px(config::kRowTitleLine);
  const float text_line = Px(config::kRowTextLine);

  tool_list_.assign(settings_.tool_order.begin(), settings_.tool_order.end());
  const int count = static_cast<int>(tool_list_.size());
  std::vector<std::vector<std::wstring>> texts(config::kMarkupTools);
  size_t lines = 1;
  for (int tool : tool_list_) {
    texts[tool] = Wrap(config::kToolTexts[tool], text_width);
    lines = std::max(lines, texts[tool].size());
  }
  tool_page_ = page;
  tool_top_ = top;
  tool_row_ = pad * 2.0f + title_line + text_line * static_cast<float>(lines);
  const float bottom = AddGroup(content, top, std::vector<float>(static_cast<size_t>(count), tool_row_), false, false);

  tool_holder_ = compositor_.CreateVisual();
  ComPtr<IDCompositionRectangleClip> clip = compositor_.CreateClip();
  clip->SetLeft(page_left_ + 1.0f);
  clip->SetTop(top + 1.0f);
  clip->SetRight(page_right_ - 1.0f);
  clip->SetBottom(bottom - 1.0f);
  SetClipRadii(clip.Get(), Px(config::kGroupRadius) - 1.0f, nullptr);
  tool_holder_->SetClip(clip.Get());
  tool_holder_->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  content->AddVisual(tool_holder_.Get(), FALSE, nullptr);

  const Drawn& grip_image = Picture(Key(L"icon", {static_cast<long long>(SettingsIcon::kGrip), std::lround(grip), body.text}),
                                    [&] { return RenderSettingsIcon(SettingsIcon::kGrip, static_cast<int>(grip), body.text); });
  tools_.clear();
  tools_.resize(config::kMarkupTools);
  for (int k = 0; k < count; ++k) {
    const int tool = tool_list_[k];
    const float row_top = top + tool_row_ * static_cast<float>(k);
    ToolRow& row = tools_[tool];
    row.tool = tool;
    row.root = compositor_.CreateVisual();
    tool_holder_->AddVisual(row.root.Get(), FALSE, nullptr);
    row.top.Bind(row.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));
    row.top.Snap(row_top);
    IDCompositionVisual* visual = row.root.Get();

    ComPtr<IDCompositionVisual> surface = compositor_.CreateSolidVisual(Argb(colors.surface), width, tool_row_);
    surface->SetOffsetX(page_left_);
    visual->AddVisual(surface.Get(), FALSE, nullptr);
    ComPtr<IDCompositionVisual> lift = compositor_.CreateSolidVisual(Argb(colors.hover), width, tool_row_);
    lift->SetOffsetX(page_left_);
    row.lift_effect = compositor_.CreateEffectGroup();
    lift->SetEffect(row.lift_effect.Get());
    visual->AddVisual(lift.Get(), FALSE, nullptr);
    row.lift.Bind(row.lift_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    row.lift.Snap(0.0f);
    ComPtr<IDCompositionVisual> line = compositor_.CreateSolidVisual(Argb(colors.hairline, colors.hairline_alpha), inner_right - inner_left, 1.0f);
    line->SetOffsetX(inner_left);
    line->SetOffsetY(tool_row_ - 1.0f);
    row.line_effect = compositor_.CreateEffectGroup();
    line->SetEffect(row.line_effect.Get());
    visual->AddVisual(line.Get(), FALSE, nullptr);
    row.line.Bind(row.line_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    row.line.Snap(k + 1 < count ? 1.0f : 0.0f);

    AddDrawn(visual, grip_image, inner_left, std::round((tool_row_ - grip) * 0.5f));
    row.runs.clear();
    AddText(row.runs, visual, config::kToolNames[tool], config::kRowFontSize, body.title, false, text_left, pad + title_line * 0.5f, title_line, 0);
    for (size_t i = 0; i < texts[tool].size(); ++i) {
      AddText(row.runs, visual, texts[tool][i], config::kRowTextSize, body.text, false, text_left,
              pad + title_line + text_line * (0.5f + static_cast<float>(i)), text_line, 0);
      row.runs.back().joins = i > 0;
    }
    for (Run& run : row.runs) run.tool = tool;

    const RECT rect{static_cast<LONG>(page_left_), static_cast<LONG>(row_top), static_cast<LONG>(page_right_), static_cast<LONG>(row_top + tool_row_)};
    RECT switch_rect = rect;
    switch_rect.left = static_cast<LONG>(inner_right - switch_width - pad);
    row.switch_target = AddSwitch(visual, page, nullptr, tool, settings_.tools_shown[static_cast<size_t>(tool)], tool_row_ * 0.5f, inner_right, switch_rect);
    row.row_target = static_cast<int>(targets_.size());
    targets_.push_back(Target{rect, page, Kind::kTool, tool, 0});
  }
  return bottom;
}

std::wstring SettingsPanel::PathText(bool model) const {
  if (model) return EraseModelPath();
  if (!settings_.gallery_folder.empty()) return settings_.gallery_folder;
  PWSTR folder = nullptr;
  std::wstring result;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Screenshots, KF_FLAG_DONT_VERIFY, nullptr, &folder))) result = folder;
  CoTaskMemFree(folder);
  return result;
}

const SettingsPanel::ModelFacts& SettingsPanel::Facts() {
  const std::wstring path = EraseModelPath();
  WIN32_FILE_ATTRIBUTE_DATA data{};
  std::wstring key;
  if (!path.empty() && GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
    key = path + L'|' + std::to_wstring(static_cast<uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow) + L'|' +
          std::to_wstring(static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime);
  }
  if (key == facts_.key) return facts_;
  facts_ = ModelFacts{key};
  if (!key.empty()) {
    ModelHeader header;
    facts_.good = CheckModelFile(path, &header) == ModelCheck::kGood;
    facts_.name = header.name;
    facts_.pinned = facts_.good && IsPinnedModel(header);
  }
  return facts_;
}

// A part on its way decides the stage; otherwise what is there does. The model's progress counts the runtime's too, by
// bytes, while both come.
SettingsPanel::Look SettingsPanel::Observe() {
  Look look;
  const ModelStatus model = ReadModelStatus();
  const RuntimeStatus runtime = ReadRuntimeStatus();
  const bool has_runtime = RuntimeInstalled();
  const ModelFacts& facts = Facts();
  look.setup = !facts.good;
  const bool runtime_busy = runtime.state == RuntimeState::kDownloading || runtime.state == RuntimeState::kInstalling;
  const float runtime_done = runtime.state == RuntimeState::kDownloading ? std::min(runtime.progress, DWORD{1000}) / 1000.0f : 1.0f;
  const std::wstring got = Tenths(std::min(model.done, model.total));
  bool busy = true;
  switch (model.state) {
    case ModelState::kDownloading: {
      look.stage = Stage::kDownloading;
      look.text = Fill(config::kDescFetched, {got, Gigabytes(model.total)});
      if (model.speed > 0 && model.total > model.done) {
        look.text += L" \x00B7 " + Speed(model.speed) + L" \x00B7 " + TimeLeft(model.total - model.done, model.speed);
      }
      const uint64_t extra = runtime_busy ? RuntimeBytes() : 0;
      look.progress = Fraction(model.done + static_cast<uint64_t>(runtime_done * static_cast<float>(extra)), model.total + extra);
      break;
    }
    case ModelState::kPaused:
      look.stage = Stage::kPaused;
      look.text = Fill(config::kDescPaused, {got, Gigabytes(model.total)});
      break;
    case ModelState::kWaiting:
      look.stage = Stage::kWaiting;
      look.text = model.message;
      break;
    case ModelState::kChecking:
      look.stage = Stage::kChecking;
      look.text = config::kDescChecking;
      look.progress = Fraction(model.done, model.total);
      break;
    case ModelState::kMoving:
      look.stage = Stage::kWorking;
      look.text = Fill(config::kDescMoving, {got, Gigabytes(model.total)});
      look.progress = Fraction(model.done, model.total);
      break;
    default:
      busy = false;
      break;
  }
  if (!busy && runtime_busy) {
    busy = true;
    look.stage = Stage::kWorking;
    look.text = runtime.state == RuntimeState::kDownloading ? config::kDescRuntimeFetching : config::kDescRuntimeInstalling;
    look.progress = runtime_done;
  }
  if (!busy) {
    const std::wstring& model_failed = model.state == ModelState::kFailed ? model.message : std::wstring();
    const std::wstring& runtime_failed = runtime.state == RuntimeState::kFailed && !has_runtime ? runtime.message : std::wstring();
    if (has_runtime && facts.good) {
      const bool ours = SamePath(ReadModelText(kValueModelOurs), EraseModelPath());
      if (ours && !facts.pinned) {
        look.stage = Stage::kNewer;
        look.text = Fill(config::kDescNewer, {Gigabytes(config::kModel.size)});
      } else {
        look.stage = Stage::kReady;
        look.text = facts.pinned ? Fill(config::kDescInstalled, {config::kModel.name}) : Fill(config::kDescCustomModel, {facts.name});
      }
    } else if (!has_runtime && !facts.good) {
      look.stage = Stage::kAbsent;
      look.text = !model_failed.empty() ? model_failed : !runtime_failed.empty() ? runtime_failed : Fill(config::kDescExtension, {Gigabytes(config::kModel.size)});
    } else if (!has_runtime) {
      look.stage = Stage::kRuntimeMissing;
      look.text = !runtime_failed.empty() ? runtime_failed : std::wstring(config::kDescRuntimeMissing);
    } else {
      look.stage = Stage::kModelMissing;
      look.text = !model_failed.empty() ? model_failed : std::wstring(config::kDescModelMissing);
    }
  }
  if (!notice_.empty() && notice_stage_ == look.stage) {
    look.text = notice_;
  } else {
    notice_.clear();
  }
  return look;
}

void SettingsPanel::ShowLook(bool animate) {
  if (extension_note_ >= 0 && extension_note_ < static_cast<int>(notes_.size())) ShowNote(notes_[static_cast<size_t>(extension_note_)], animate);
  if (bar_clip_ != nullptr && look_.progress >= 0.0f) bar_right_.To(device(), compositor_.Now(), bar_width_ * look_.progress, config::kSetupProgress);
}

void SettingsPanel::Notice(const std::wstring& text) {
  notice_ = text;
  notice_stage_ = look_.stage;
  look_.text = text;
  ShowLook(true);
}

void SettingsPanel::Poll() {
  if (!built_) return;
  // A download or a move the process behind it left, as when it was ended, takes up again.
  const ModelState state = ReadModelStatus().state;
  if ((state == ModelState::kDownloading || state == ModelState::kWaiting || state == ModelState::kChecking || state == ModelState::kMoving) &&
      !ModelFetchRunning()) {
    StartModelFetch();
  }
  // That process sets the model's path as it finishes.
  if (static_cast<int>(state) != polled_model_) {
    polled_model_ = static_cast<int>(state);
    ReloadSettings();
    settings_ = CurrentSettings();
  }
  Look look = Observe();
  const bool relaid = look.stage != look_.stage || look.setup != look_.setup;
  look_ = std::move(look);
  if (relaid) {
    host_.Redraw(true);
    return;
  }
  ShowLook(true);
  compositor_.Commit();
}

// Runtime packages and models, told apart by how they begin, each dealt with as it comes: a package goes to the
// service, which takes only the one pinned; a model is used where it is, once its header reads right.
void SettingsPanel::UseLocalFiles() {
  const std::vector<std::wstring> files = Pick(host_.owner(), true, FolderOf(EraseModelPath()), config::kPickLocal);
  if (files.empty()) return;
  std::wstring package;
  std::wstring model;
  int models = 0;
  for (const std::wstring& file : files) {
    switch (Recognize(file)) {
      case Picked::kPackage: package = file; break;
      case Picked::kModel: model = file; ++models; break;
      default: Notice(config::kNoticeNeither); return;
    }
  }
  if (models > 1) {
    Notice(config::kNoticeTwoModels);
    return;
  }
  std::wstring problem;
  if (!package.empty()) {
    if (FileBytes(package) > config::kRuntimePackageLimit) {
      problem = config::kNoticePackage;
    } else {
      WriteModelText(kValueRuntimePackage, package);
      if (!AskServiceToInstallRuntime()) problem = config::kSetupNoService;
    }
  }
  if (!model.empty()) {
    ModelHeader header;
    const ModelCheck check = CheckModelFile(model, &header);
    if (check == ModelCheck::kGood) {
      if (ReadModelStatus().state == ModelState::kFailed) WriteModelState(ModelState::kIdle);
      Save(kKeyEraseModel, ModelSetting(model));
    } else {
      problem = ModelCheckText(check);
    }
  }
  Poll();
  if (!problem.empty()) Notice(problem);
}

// What is missing comes at once: the runtime through the service, the model through a process of this user's own,
// into the folder chosen.
void SettingsPanel::Download() {
  const RuntimeStatus runtime = ReadRuntimeStatus();
  const bool need_runtime = !RuntimeInstalled() && runtime.state != RuntimeState::kDownloading && runtime.state != RuntimeState::kInstalling;
  if (look_.stage == Stage::kNewer || !Facts().good) {
    const std::wstring folder = FolderOf(EraseModelPath());
    const std::wstring target = ModelIn(folder);
    if (!FolderTakes(folder, Exists(target + L".part") ? 0 : config::kModel.size)) return;
    WriteModelTarget(target, config::kModel.size);
    WriteModelState(ModelState::kDownloading);
    StartModelFetch();
  }
  if (need_runtime && !AskServiceToDownloadRuntime()) Notice(config::kSetupNoService);
}

bool SettingsPanel::FolderTakes(const std::wstring& folder, uint64_t size) {
  if (!FolderWritable(folder)) {
    Notice(config::kNoticeWritable);
    return false;
  }
  const Volume volume = ExamineVolume(folder);
  if (volume.fat) {
    Notice(config::kNoticeFat);
    return false;
  }
  if (size > 0 && volume.free < size + config::kFetchSpare) {
    Notice(Fill(config::kNoticeRoom, {Gigabytes(size), DriveName(volume.root), Gigabytes(volume.free)}));
    return false;
  }
  return true;
}

// The model in use goes into another folder under its own name, by the process that fetches it, which renames it on
// the same drive and otherwise copies it there and checks the copy.
void SettingsPanel::TransferModel() {
  const std::wstring source = EraseModelPath();
  const std::wstring folder = PickFolder(host_.owner(), FolderOf(source), config::kPickTransfer);
  if (folder.empty() || SamePath(folder, FolderOf(source))) return;
  const std::wstring target = folder + source.substr(source.find_last_of(L'\\'));
  const uint64_t size = FileBytes(source);
  const bool same_drive = SamePath(ExamineVolume(folder).root, ExamineVolume(FolderOf(source)).root);
  if (!FolderTakes(folder, same_drive ? 0 : size)) return;
  WriteModelText(kValueModelSource, source);
  WriteModelTarget(target, size);
  WriteModelState(ModelState::kMoving);
  StartModelFetch();
}

// The runtime goes through the service; the model only when it is the one the download made. A model the user linked
// stays where it is, and is only let go of.
void SettingsPanel::RemoveExtension() {
  const ModelState state = ReadModelStatus().state;
  if (state != ModelState::kIdle && state != ModelState::kFailed) {
    WriteModelState(ModelState::kIdle);
    SignalModelFetch();
  }
  const bool service = AskServiceToRemoveRuntime();
  const std::wstring ours = ReadModelText(kValueModelOurs);
  if (!ours.empty()) {
    DeleteFileW(ours.c_str());
    WriteModelText(kValueModelOurs, L"");
  }
  WriteModelState(ModelState::kIdle);
  Save(kKeyEraseModel, L"");
  Poll();
  if (!service) Notice(config::kSetupNoService);
}

// Drawn afresh as the setting it speaks of changes, and cross-faded. A path keeps to one line, cut short in the middle.
void SettingsPanel::ShowNote(Note& note, bool animate) {
  const std::wstring text = note.text();
  if (animate && text == note.shown) return;
  note.shown = text;
  const uint32_t color = Body(light_).text;
  const TextStyle style = TextFace(color);
  const int pixels = static_cast<int>(Px(config::kRowTextSize));
  const float step = Px(config::kRowTextLine);
  const size_t cut = note.path ? text.find(L'\n') : std::wstring::npos;
  const std::wstring whole = text.substr(0, cut);
  std::vector<std::wstring> lines = note.path ? std::vector<std::wstring>{Fit(whole, note.width, pixels, style)} : Wrap(text, note.width);
  if (cut != std::wstring::npos) lines.push_back(text.substr(cut + 1));
  // Longer than the room kept for it, as with a long hotkey, it is laid out again.
  if (static_cast<int>(lines.size()) > note.lines) host_.Redraw(true);
  const int next = animate ? 1 - note.fader.active : note.fader.active;
  IDCompositionVisual* visual = note.fader.visual[next].Get();
  visual->RemoveAllVisuals();
  // Its runs are in the page's content, under both of its layers.
  IDCompositionVisual* content = pages_[note.page].content.Get();
  note.runs.clear();
  for (size_t i = 0; i < lines.size(); ++i) {
    if (lines[i].empty()) continue;
    const float center = note.center + step * static_cast<float>(i);
    AddLine(visual, Text(lines[i], config::kRowTextSize, color, false), note.left, center);
    note.runs.push_back(MakeRun(lines[i], config::kRowTextSize, color, false, content, note.fader.visual[0].Get(), note.left, center, step));
    note.runs.back().joins = i > 0;
    if (note.path && i == 0 && lines[i] != whole) note.runs.back().whole = whole;
  }
  if (selecting_ || HasSelection()) ClearSelection();
  runs_stale_ = true;
  if (animate) {
    const TimeBase now = compositor_.Now();
    note.fader.alpha[next].To(device(), now, 1.0f, config::kPathFade);
    note.fader.alpha[note.fader.active].To(device(), now, 0.0f, config::kPathFade);
  } else {
    note.fader.alpha[next].Snap(1.0f);
    note.fader.alpha[1 - next].Snap(0.0f);
  }
  note.fader.active = next;
}

void SettingsPanel::ShowNotes() {
  for (Note& note : notes_) ShowNote(note, true);
}

// A field shows its hotkey's keycaps, or while it waits for keys, what to do.
void SettingsPanel::ShowHotkey(HotkeyField& field, bool animate) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float width = static_cast<float>(field.rect.right - field.rect.left);
  const float height = static_cast<float>(field.rect.bottom - field.rect.top);
  const bool waiting = recording_ >= 0 && &hotkeys_[recording_] == &field;
  std::wstring shown;
  const Drawn* drawn = nullptr;
  float x = 0.0f;
  float y = 0.0f;
  if (waiting) {
    const wchar_t* text = taken_ ? config::kHotkeyTaken : config::kHotkeyPrompt;
    shown = std::wstring(L"\n") + text;
    const Drawn& line = Text(text, config::kControlFontSize, taken_ ? colors.danger : body.text, false);
    x = (width - line.advance) * 0.5f - line.origin;
    y = height * 0.5f - (line.baseline - line.cap_height * 0.5f);
    drawn = &line;
  } else {
    const config::Chord chord = field.which == kPrintScreenField ? config::kPrintScreenChord
                                : field.which == kWinShiftSField ? config::kWinShiftSChord
                                                                 : settings_.hotkeys[static_cast<size_t>(field.which)];
    shown = ChordText(chord);
    const int cap = static_cast<int>(Px(config::kHotkeyCap));
    const uint32_t ink = field.which < 0 ? body.text : body.title;
    const float gap = Px(config::kHotkeyCapGap);
    const Drawn& keys = Picture(L"keys " + shown + Key(L"", {cap, std::lround(scale_ * 100.0f), ink, std::lround(gap)}),
                               [&] { return RenderKeycaps(ChordKeyNames(chord), cap, scale_, ink, gap); });
    x = field.which < 0 ? width - keys.width : (width - keys.width) * 0.5f;
    y = (height - keys.height) * 0.5f;
    drawn = &keys;
  }
  if (animate && shown == field.shown) return;
  field.shown = shown;
  const int next = animate ? 1 - field.face.active : field.face.active;
  IDCompositionVisual* visual = field.face.visual[next].Get();
  visual->SetContent(drawn->surface.Get());
  visual->SetOffsetX(std::round(x));
  visual->SetOffsetY(std::round(y));
  if (animate) {
    const TimeBase now = compositor_.Now();
    field.face.alpha[next].To(device(), now, 1.0f, config::kPathFade);
    field.face.alpha[field.face.active].To(device(), now, 0.0f, config::kPathFade);
  } else {
    field.face.alpha[next].Snap(1.0f);
    field.face.alpha[1 - next].Snap(0.0f);
  }
  field.face.active = next;
}

IDCompositionVisual* SettingsPanel::PlaceParent(Place place) const { return pages_[places_[static_cast<int>(place)].page].content.Get(); }

RECT SettingsPanel::PlaceRect(Place place) const { return places_[static_cast<int>(place)].rect; }

bool SettingsPanel::PlaceShown(Place place) const { return built_ && places_[static_cast<int>(place)].page == page_; }

POINT SettingsPanel::ToContent(POINT point) const {
  if (!built_ || point.x < column_right_ || point.y < Px(config::kHeaderBand)) return POINT{-32768, -32768};
  return POINT{point.x, point.y + std::lround(scrolls_[static_cast<size_t>(page_)])};
}

int SettingsPanel::Find(POINT point) const {
  const POINT content = ToContent(point);
  for (size_t i = 0; i < targets_.size(); ++i) {
    const Target& target = targets_[i];
    if (target.page >= 0 && target.page != page_) continue;
    if (target.kind == Kind::kButton && !buttons_[target.index].shown) continue;
    if (PtInRect(&target.rect, target.page < 0 ? point : content)) return static_cast<int>(i);
  }
  return -1;
}

void SettingsPanel::SetHover(int target) {
  if (target == hover_) return;
  const TimeBase now = compositor_.Now();
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  auto veil = [&](int index, bool on) {
    if (index < 0) return;
    const Target& t = targets_[index];
    const float twice = pressed_ == index ? 2.0f : 1.0f;
    switch (t.kind) {
      case Kind::kSection:
        sections_[t.index].veil.To(device(), now, on && t.index != page_ ? colors.hover_alpha : 0.0f, config::kSetupHover);
        break;
      case Kind::kChoice: {
        Choice& choice = choices_[t.index];
        choice.veils[t.option].To(device(), now, on && t.option != choice.chosen ? body.secondary.hover_alpha : 0.0f, config::kSetupHover);
        break;
      }
      case Kind::kButton: {
        Button& button = buttons_[t.index];
        button.veil.To(device(), now, on ? button.hover_alpha * twice : 0.0f, config::kSetupHover);
        if (!on && button.confirming) Confirming(button, false);
        break;
      }
      case Kind::kHotkey:
        hotkeys_[t.index].veil.To(device(), now, on ? body.secondary.hover_alpha * twice : 0.0f, config::kSetupHover);
        break;
      default:
        break;
    }
  };
  veil(hover_, false);
  hover_ = target;
  veil(hover_, true);
}

void SettingsPanel::ShowPage(int page, bool animate) {
  if (page < 0 || page >= page_count_ || page == page_) return;
  StopRecording();
  SetHover(-1);
  ClearSelection();
  const int old = page_;
  page_ = page;
  runs_stale_ = true;
  const Section& section = sections_[page];
  const float top = static_cast<float>(section.rect.top);
  const float bottom = static_cast<float>(section.rect.bottom);
  sections_[page].veil.Snap(0.0f);
  if (!animate) {
    chosen_top_.Snap(top);
    chosen_bottom_.Snap(bottom);
    pages_[old].alpha.Snap(0.0f);
    pages_[page].alpha.Snap(1.0f);
    pages_[page].rise.Snap(0.0f);
    return;
  }
  const TimeBase now = compositor_.Now();
  const bool down = page > old;
  chosen_top_.To(device(), now, top, down ? config::kSectionTrailing : config::kSectionLeading);
  chosen_bottom_.To(device(), now, bottom, down ? config::kSectionLeading : config::kSectionTrailing);
  pages_[old].alpha.To(device(), now, 0.0f, config::kPageFade);
  pages_[page].alpha.Snap(0.0f);
  pages_[page].alpha.To(device(), now, 1.0f, config::kPageFade, config::kPageFade.response * 0.25);
  pages_[page].rise.Snap(Px(config::kPageRise) * (down ? 1.0f : -1.0f));
  pages_[page].rise.To(device(), now, 0.0f, config::kPageEnter);
}

// Held to whole pixels, within what the page has to show.
void SettingsPanel::ScrollTo(int page, float to, bool animate) {
  Page& target = pages_[page];
  to = std::round(std::clamp(to, 0.0f, target.reach));
  scrolls_[static_cast<size_t>(page)] = to;
  const float thumb = target.thumb_top_least + (target.reach > 0.0f ? target.thumb_room * to / target.reach : 0.0f);
  const float fade = std::min(to / std::max(Px(config::kScrollFade), 1.0f), 1.0f);
  if (animate) {
    const TimeBase now = compositor_.Now();
    target.offset.To(device(), now, -to, config::kPageScroll);
    target.fade.To(device(), now, fade, config::kPageScroll);
    if (target.thumb != nullptr) target.thumb_top.To(device(), now, thumb, config::kPageScroll);
  } else {
    target.offset.Snap(-to);
    target.fade.Snap(fade);
    if (target.thumb != nullptr) target.thumb_top.Snap(thumb);
  }
}

// The look of a control held down, or let go of.
void SettingsPanel::Press(int target, bool down) {
  const TimeBase now = compositor_.Now();
  const Target& t = targets_[target];
  switch (t.kind) {
    case Kind::kSwitch: {
      Switch& control = switches_[t.index];
      const int state = control.on ? 1 : 0;
      float left = control.rest_left[state];
      float right = control.rest_right[state];
      if (down && control.on) left -= control.stretch;
      if (down && !control.on) right += control.stretch;
      const bool rightward = right > control.right.target() || left > control.left.target();
      control.left.To(device(), now, left, rightward ? config::kSwitchTrailing : config::kSwitchLeading);
      control.right.To(device(), now, right, rightward ? config::kSwitchLeading : config::kSwitchTrailing);
      control.on_alpha.To(device(), now, control.on ? 1.0f : 0.0f, config::kSwitchColor);
      break;
    }
    case Kind::kButton: {
      Button& button = buttons_[t.index];
      button.press.To(device(), now, down ? config::kSetupPressScale : 1.0f, config::kSetupPress);
      button.veil.To(device(), now, down ? button.hover_alpha * 2.0f : hover_ == target ? button.hover_alpha : 0.0f, config::kSetupHover);
      break;
    }
    case Kind::kHotkey: {
      const float hover = Body(light_).secondary.hover_alpha;
      hotkeys_[t.index].veil.To(device(), now, down ? hover * 2.0f : hover_ == target ? hover : 0.0f, config::kSetupHover);
      break;
    }
    default:
      break;
  }
}

void SettingsPanel::OnMove(POINT point) {
  last_point_ = point;
  if (selecting_) {
    Select(anchor_, SpotAt(point));
  } else if (pressed_ >= 0 && targets_[pressed_].kind == Kind::kTool) {
    const float y = point.y + scrolls_[static_cast<size_t>(page_)];
    if (carried_ >= 0 || std::fabs(y - press_y_) >= Px(config::kToolDragSlop)) CarryTool(POINT{point.x, std::lround(y)});
  } else if (pressed_ >= 0) {
    SetHover(Find(point) == pressed_ ? pressed_ : -1);
  } else {
    SetHover(Find(point));
  }
  compositor_.Commit();
}

void SettingsPanel::OnLeave() {
  if (pressed_ >= 0 || selecting_) return;
  SetHover(-1);
  compositor_.Commit();
}

// A press on the page that no control takes, or on a markup tool's text, starts a selection there.
bool SettingsPanel::OnDown(POINT point) {
  last_point_ = point;
  const int target = Find(point);
  // A press anywhere but on the field waiting for keys calls the wait off.
  if (target < 0 || targets_[target].kind != Kind::kHotkey || targets_[target].index != recording_) StopRecording();
  ClearSelection();
  if (built_ && point.x >= divider_ && !Runs().empty() && (target < 0 || (targets_[target].kind == Kind::kTool && OverText(point)))) {
    SetHover(-1);
    const Spot spot = SpotAt(point);
    selecting_ = true;
    Select(spot, spot);
    compositor_.Commit();
    return true;
  }
  if (target < 0) {
    compositor_.Commit();
    return false;
  }
  pressed_ = target;
  const Target& t = targets_[target];
  if (t.kind == Kind::kTool) {
    press_y_ = point.y + scrolls_[static_cast<size_t>(page_)];
    grab_ = press_y_ - tools_[t.index].top.target();
  }
  hover_ = -1;
  SetHover(target);
  Press(target, true);
  compositor_.Commit();
  return true;
}

void SettingsPanel::OnUp(POINT point) {
  last_point_ = point;
  if (selecting_) {
    selecting_ = false;
    SetHover(Find(point));
    compositor_.Commit();
    return;
  }
  if (pressed_ < 0) return;
  const int target = pressed_;
  pressed_ = -1;
  const Target& t = targets_[target];
  const bool inside = Find(point) == target;
  if (t.kind == Kind::kTool) {
    if (carried_ >= 0) {
      SettleTool();
    } else if (inside) {
      const int lever = tools_[t.index].switch_target;
      Toggle(switches_[targets_[lever].index]);
      Press(lever, false);
    }
  } else if (t.kind == Kind::kSwitch) {
    if (inside) Toggle(switches_[t.index]);
    Press(target, false);
  } else {
    Press(target, false);
    if (inside) Activate(target);
  }
  hover_ = -1;
  SetHover(Find(point));
  compositor_.Commit();
}

void SettingsPanel::OnCancel() {
  selecting_ = false;
  if (pressed_ < 0) return;
  const int target = pressed_;
  pressed_ = -1;
  if (carried_ >= 0) SettleTool();
  Press(target, false);
  SetHover(-1);
  compositor_.Commit();
}

// Up and Down go through the sections; Page Up, Page Down, Home, and End scroll the page. Ctrl+A selects the page's
// text and Ctrl+C copies what is selected; Esc lets a selection go before it closes the window.
bool SettingsPanel::OnKey(WPARAM key) {
  if (!built_ || pressed_ >= 0) return false;
  const float view = (size_.cy - Px(config::kHeaderBand)) * 0.85f;
  const float scroll = scrolls_[static_cast<size_t>(page_)];
  if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
    if (key == 'C') {
      Copy();
      return true;
    }
    if (key == 'A' && !selecting_ && !Runs().empty()) {
      const Run& last = runs_.back();
      Select(Spot{0, 0}, Spot{static_cast<int>(runs_.size()) - 1, static_cast<int>(last.carets.size()) - 1});
      compositor_.Commit();
      return true;
    }
    return false;
  }
  if (key == VK_ESCAPE && HasSelection() && !selecting_) {
    ClearSelection();
    compositor_.Commit();
    return true;
  }
  switch (key) {
    case VK_UP: ShowPage(std::max(page_ - 1, 0), true); break;
    case VK_DOWN: ShowPage(std::min(page_ + 1, page_count_ - 1), true); break;
    case VK_PRIOR: ScrollTo(page_, scroll - view, true); break;
    case VK_NEXT: ScrollTo(page_, scroll + view, true); break;
    case VK_HOME: ScrollTo(page_, 0.0f, true); break;
    case VK_END: ScrollTo(page_, pages_[page_].reach, true); break;
    default: return false;
  }
  SetHover(Find(last_point_));
  compositor_.Commit();
  return true;
}

void SettingsPanel::OnWheel(POINT point, int delta) {
  if (!built_ || pressed_ >= 0 || point.x < column_right_) return;
  last_point_ = point;
  ScrollTo(page_, scrolls_[static_cast<size_t>(page_)] - static_cast<float>(delta) / WHEEL_DELTA * Px(config::kWheelStep), true);
  if (selecting_) {
    Select(anchor_, SpotAt(point));
  } else {
    SetHover(Find(point));
  }
  compositor_.Commit();
}

// A key taken while a field waits: modifiers alone, releases, and repeats wait for more.
void SettingsPanel::OnRecordKey(WPARAM key, LPARAM state) {
  if (recording_ < 0) {
    if (!RecordKeysHeld()) Unhook();
    return;
  }
  if ((state & 1) == 0 || (state & 32) != 0 || IsModifierKey(static_cast<DWORD>(key))) return;
  config::Chord chord{static_cast<DWORD>(key), {}};
  chord.modifiers.win = (state & 2) != 0;
  chord.modifiers.shift = (state & 4) != 0;
  chord.modifiers.control = (state & 8) != 0;
  chord.modifiers.alt = (state & 16) != 0;
  Record(chord);
  compositor_.Commit();
}

void SettingsPanel::StartRecording(int field) {
  if (recording_ == field) return;
  if (recording_ >= 0) {
    HotkeyField& old = hotkeys_[recording_];
    recording_ = -1;
    old.ring.To(device(), compositor_.Now(), 0.0f, config::kSetupFade);
    ShowHotkey(old, true);
  }
  if (g_record_hook == nullptr) {
    std::fill(std::begin(g_record_taken), std::end(g_record_taken), false);
    std::fill(std::begin(g_record_earlier), std::end(g_record_earlier), false);
    for (DWORD key : kModifierKeys) g_record_earlier[key] = (GetAsyncKeyState(static_cast<int>(key)) & 0x8000) != 0;
    g_record_window = host_.owner();
    g_record_hook = SetWindowsHookExW(WH_KEYBOARD_LL, RecordProc, GetModuleHandleW(nullptr), 0);
    if (g_record_hook == nullptr) return;
  }
  recording_ = field;
  taken_ = false;
  hotkeys_[field].ring.To(device(), compositor_.Now(), 1.0f, config::kSetupFade);
  ShowHotkey(hotkeys_[field], true);
}

void SettingsPanel::StopRecording() {
  if (recording_ >= 0) {
    HotkeyField& field = hotkeys_[recording_];
    recording_ = -1;
    taken_ = false;
    field.ring.To(device(), compositor_.Now(), 0.0f, config::kSetupFade);
    ShowHotkey(field, true);
    compositor_.Commit();
  }
  Unhook();
}

// The keys pressed become the hotkey's. A thumbnail's hotkey can't be a screenshot key, and a hotkey already using
// them in the same place trades keys with this one.
void SettingsPanel::Record(config::Chord chord) {
  HotkeyField& field = hotkeys_[recording_];
  const int which = field.which;
  const int pan = static_cast<int>(config::Hotkey::kPan);
  const bool editor = which >= config::kEditorHotkeys;
  if (editor) chord.modifiers.win = false;
  if (which == pan) chord.modifiers = {};
  if (!editor && (chord == config::kPrintScreenChord || chord == config::kWinShiftSChord)) {
    taken_ = true;
    ShowHotkey(field, true);
    return;
  }
  recording_ = -1;
  taken_ = false;
  field.ring.To(device(), compositor_.Now(), 0.0f, config::kSetupFade);
  const config::Chord old = settings_.hotkeys[static_cast<size_t>(which)];
  if (chord != old) {
    const int first = editor ? config::kEditorHotkeys : 0;
    const int end = editor ? config::kHotkeyCount : config::kEditorHotkeys;
    for (int other = first; other < end; ++other) {
      if (other == which || settings_.hotkeys[static_cast<size_t>(other)] != chord) continue;
      config::Chord given = old;
      if (other == pan) given.modifiers = {};
      SaveUserSetting(kHotkeyKeys[other], ChordText(given));
    }
    SaveUserSetting(kHotkeyKeys[which], ChordText(chord));
    ReloadSettings();
    settings_ = CurrentSettings();
    AnnounceSettingsChanged();
    ShowNotes();
  }
  for (HotkeyField& each : hotkeys_) ShowHotkey(each, true);
}

void SettingsPanel::Unhook() {
  if (g_record_hook != nullptr) UnhookWindowsHookEx(g_record_hook);
  g_record_hook = nullptr;
  std::fill(std::begin(g_record_taken), std::end(g_record_taken), false);
  std::fill(std::begin(g_record_earlier), std::end(g_record_earlier), false);
}

// The rows slide to their places in the list, but the one carried, which follows the pointer. A hairline parts each
// from the next.
void SettingsPanel::PlaceTools(bool animate) {
  if (HasSelection()) ClearSelection();
  runs_stale_ = true;
  const TimeBase now = compositor_.Now();
  const int count = static_cast<int>(tool_list_.size());
  for (int k = 0; k < count; ++k) {
    ToolRow& row = tools_[tool_list_[k]];
    const float top = tool_top_ + tool_row_ * static_cast<float>(k);
    const bool carried = row.tool == carried_;
    if (!carried) {
      if (animate) {
        row.top.To(device(), now, top, config::kToolSlide);
      } else {
        row.top.Snap(top);
      }
    }
    const float line = k + 1 < count && !carried ? 1.0f : 0.0f;
    if (animate) {
      row.line.To(device(), now, line, config::kSetupFade);
    } else {
      row.line.Snap(line);
    }
    for (int index : {row.switch_target, row.row_target}) {
      RECT& rect = targets_[index].rect;
      rect.top = static_cast<LONG>(top);
      rect.bottom = static_cast<LONG>(top + tool_row_);
    }
  }
}

void SettingsPanel::CarryTool(POINT content) {
  const int tool = targets_[pressed_].index;
  ToolRow& row = tools_[tool];
  const int count = static_cast<int>(tool_list_.size());
  if (carried_ < 0) {
    carried_ = tool;
    tool_holder_->RemoveVisual(row.root.Get());
    tool_holder_->AddVisual(row.root.Get(), FALSE, nullptr);
    row.lift.To(device(), compositor_.Now(), Colors(light_).lift_alpha, config::kSetupHover);
  }
  const float top = std::clamp(static_cast<float>(content.y) - grab_, tool_top_, tool_top_ + tool_row_ * static_cast<float>(count - 1));
  row.top.Snap(top);
  const int slot = std::clamp(static_cast<int>(std::lround((top - tool_top_) / tool_row_)), 0, count - 1);
  const auto at = std::find(tool_list_.begin(), tool_list_.end(), tool);
  if (at - tool_list_.begin() != slot) {
    tool_list_.erase(at);
    tool_list_.insert(tool_list_.begin() + slot, tool);
  }
  PlaceTools(true);
}

// Let go, the row settles in its place, and the order is kept: the tools shown here fill the places of the tools shown
// here, in their new order, and any other keeps its own.
void SettingsPanel::SettleTool() {
  const int tool = carried_;
  carried_ = -1;
  ToolRow& row = tools_[tool];
  const TimeBase now = compositor_.Now();
  const int slot = static_cast<int>(std::find(tool_list_.begin(), tool_list_.end(), tool) - tool_list_.begin());
  row.top.To(device(), now, tool_top_ + tool_row_ * static_cast<float>(slot), config::kToolSettle);
  row.lift.To(device(), now, 0.0f, config::kSetupHover);
  PlaceTools(true);
  std::array<int, config::kMarkupTools> order = settings_.tool_order;
  size_t next = 0;
  for (int& place : order) {
    if (tools_[static_cast<size_t>(place)].root != nullptr) place = tool_list_[next++];
  }
  if (order != settings_.tool_order) Save(kKeyToolOrder, ToolOrderText(order));
}

void SettingsPanel::Activate(int target) {
  const Target& t = targets_[target];
  switch (t.kind) {
    case Kind::kSection:
      ShowPage(t.index, true);
      break;
    case Kind::kChoice:
      if (t.option != choices_[t.index].chosen) Choose(choices_[t.index], t.option);
      break;
    case Kind::kButton:
      RunAction(buttons_[t.index].action);
      break;
    case Kind::kHotkey:
      if (recording_ == t.index) {
        StopRecording();
      } else {
        StartRecording(t.index);
      }
      break;
    default:
      break;
  }
}

// A markup tool's switch won't hide the last tool that lays down ink.
void SettingsPanel::Toggle(Switch& control) {
  control.on = !control.on;
  if (control.tool >= 0) {
    std::array<bool, config::kMarkupTools> shown = settings_.tools_shown;
    shown[static_cast<size_t>(control.tool)] = control.on;
    bool ink = false;
    for (int i = 0; i < config::kMarkupInkTools; ++i) ink = ink || shown[static_cast<size_t>(i)];
    if (!ink) {
      control.on = true;
      return;
    }
    const std::wstring hidden = HiddenToolsText(shown);
    Save(kKeyHiddenTools, hidden.empty() ? std::wstring(kNoToolsWord) : hidden);
  } else if (wcscmp(control.key, kKeyAutoUpdate) != 0) {
    Save(control.key, Flag(control.on));
  } else if (!AskServiceToSetAutoUpdate(control.on)) {
    // Everyone's setting, which only the service may write.
    control.on = !control.on;
    host_.Note(config::kSetupNoService);
  }
}

void SettingsPanel::Choose(Choice& choice, int option) {
  const TimeBase now = compositor_.Now();
  const bool rightward = option > choice.chosen;
  choice.chosen = option;
  choice.veils[option].To(device(), now, 0.0f, config::kSetupHover);
  choice.pill_left.To(device(), now, choice.lefts[option], rightward ? config::kPillTrailing : config::kPillLeading);
  choice.pill_right.To(device(), now, choice.rights[option], rightward ? config::kPillLeading : config::kPillTrailing);
  Save(choice.key, choice.values[option]);
  if (wcscmp(choice.key, kKeyTheme) == 0) host_.Redraw(false);
}

SettingsPanel::Button* SettingsPanel::FindButton(Action action) {
  for (Button& button : buttons_) {
    if (button.action == action) return &button;
  }
  return nullptr;
}

void SettingsPanel::ShowButton(Button& button, bool shown) {
  if (button.shown == shown) return;
  button.shown = shown;
  button.alpha.To(device(), compositor_.Now(), shown ? 1.0f : 0.0f, config::kSetupFade);
}

void SettingsPanel::Confirming(Button& button, bool on) {
  button.confirming = on;
  button.confirm.To(device(), compositor_.Now(), on ? 1.0f : 0.0f, config::kSetupFade);
}

void SettingsPanel::RunAction(Action action) {
  const HWND owner = host_.owner();
  switch (action) {
    case Action::kOpenGallery: {
      const std::wstring folder = PathText(false);
      SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
      ShellExecuteW(owner, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      return;
    }
    case Action::kOpenModel: {
      const std::wstring file = PathText(true);
      if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) {
        const std::wstring arguments = L"/select,\"" + file + L"\"";
        ShellExecuteW(owner, nullptr, L"explorer.exe", arguments.c_str(), nullptr, SW_SHOWNORMAL);
      } else {
        ShellExecuteW(owner, L"open", file.substr(0, file.find_last_of(L'\\')).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      }
      return;
    }
    case Action::kChangeGallery: {
      const std::wstring chosen = PickFolder(owner, PathText(false), config::kPickFolder);
      if (chosen.empty()) return;
      Save(kKeyGalleryFolder, chosen);
      break;
    }
    case Action::kDefaultGallery:
      Save(kKeyGalleryFolder, L"");
      break;
    case Action::kOpenFolder: {
      const std::wstring folder = FolderOf(EraseModelPath());
      SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
      ShellExecuteW(owner, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      return;
    }
    case Action::kLicense:
      ShellExecuteW(owner, L"open", config::kModelLicenseUrl, nullptr, nullptr, SW_SHOWNORMAL);
      return;
    case Action::kUseLocal:
      UseLocalFiles();
      break;
    case Action::kDownload:
      Download();
      Poll();
      return;
    case Action::kPause:
      WriteModelState(ModelState::kPaused);
      SignalModelFetch();
      Poll();
      return;
    case Action::kResume:
    case Action::kRetry:
      WriteModelState(ModelState::kDownloading);
      SignalModelFetch();
      StartModelFetch();
      Poll();
      return;
    case Action::kCancel: {
      const ModelStatus model = ReadModelStatus();
      if (model.state != ModelState::kIdle && model.state != ModelState::kFailed) {
        WriteModelState(ModelState::kIdle);
        if (ModelFetchRunning()) {
          SignalModelFetch();
        } else if (model.state != ModelState::kMoving) {
          DeleteFileW((model.path + L".part").c_str());
          DeleteFileW((model.path + L".part.done").c_str());
        }
      }
      const RuntimeState runtime = ReadRuntimeStatus().state;
      if (runtime == RuntimeState::kDownloading || runtime == RuntimeState::kInstalling) AskServiceToCancelRuntime();
      Poll();
      return;
    }
    case Action::kRemove: {
      Button* button = FindButton(Action::kRemove);
      if (button != nullptr && !button->confirming) {
        Confirming(*button, true);
        return;
      }
      if (button != nullptr) Confirming(*button, false);
      RemoveExtension();
      return;
    }
    // While a part is on its way, where it goes stays as it is.
    case Action::kChangeFolder:
    case Action::kDefaultFolder:
    case Action::kTransferModel:
    case Action::kDefaultModel: {
      const ModelState state = ReadModelStatus().state;
      if (state != ModelState::kIdle && state != ModelState::kFailed) return;
      if (action == Action::kTransferModel) {
        TransferModel();
        Poll();
        return;
      }
      if (action == Action::kChangeFolder) {
        const std::wstring chosen = PickFolder(owner, FolderOf(EraseModelPath()), config::kPickModelFolder);
        if (chosen.empty()) return;
        Save(kKeyEraseModel, ModelSetting(ModelIn(chosen)));
      } else {
        Save(kKeyEraseModel, L"");
      }
      Poll();
      break;
    }
    case Action::kReset: {
      Button* button = FindButton(Action::kReset);
      if (button != nullptr && !button->confirming) {
        Confirming(*button, true);
        return;
      }
      if (button != nullptr) Confirming(*button, false);
      ResetUserSettings();
      ReloadSettings();
      settings_ = CurrentSettings();
      AnnounceSettingsChanged();
      host_.Redraw(true);
      return;
    }
    case Action::kRestoreHotkeys:
      for (const wchar_t* key : kHotkeyKeys) SaveUserSetting(key, L"");
      ReloadSettings();
      settings_ = CurrentSettings();
      AnnounceSettingsChanged();
      ShowNotes();
      for (HotkeyField& field : hotkeys_) ShowHotkey(field, true);
      return;
  }
  if (Button* button = FindButton(Action::kDefaultGallery)) ShowButton(*button, !settings_.gallery_folder.empty());
  if (Button* button = FindButton(Action::kDefaultFolder)) ShowButton(*button, !settings_.erase_model.empty());
  if (Button* button = FindButton(Action::kDefaultModel)) {
    ShowButton(*button, !settings_.erase_model.empty() && !SamePath(settings_.erase_model, ReadModelText(kValueModelOurs)));
  }
}

void SettingsPanel::Save(const wchar_t* key, const std::wstring& value) {
  if (!SaveUserSetting(key, value)) return;
  ReloadSettings();
  settings_ = CurrentSettings();
  AnnounceSettingsChanged();
  ShowNotes();
}

void SettingsPanel::TextChanged() {
  if (selecting_ || HasSelection()) {
    ClearSelection();
    compositor_.Commit();
  }
  runs_stale_ = true;
}

// The title, then the content's text by where it stands: each row's title over what it says, the window's lines among
// them.
const std::vector<SettingsPanel::Run>& SettingsPanel::Runs() const {
  if (!runs_stale_) return runs_;
  runs_stale_ = false;
  runs_.clear();
  if (!built_) return runs_;
  const Page& page = pages_[static_cast<size_t>(page_)];
  runs_ = page.runs;
  for (const Note& note : notes_) {
    if (note.page == page_) runs_.insert(runs_.end(), note.runs.begin(), note.runs.end());
  }
  if (tool_page_ == page_) {
    for (int tool : tool_list_) runs_.insert(runs_.end(), tools_[static_cast<size_t>(tool)].runs.begin(), tools_[static_cast<size_t>(tool)].runs.end());
  }
  const config::SetupPalette& body = Body(light_);
  for (const Place place : {Place::kUpdateLine, Place::kStatusLine}) {
    const PlaceSpot& spot = places_[static_cast<int>(place)];
    if (spot.page != page_ || spot.rect.bottom <= spot.rect.top) continue;
    const std::wstring text = host_.PlaceText(place);
    if (text.empty()) continue;
    runs_.push_back(MakeRun(text, config::kRowFontSize, body.title, false, page.content.Get(), host_.PlaceInk(place),
                            spot.rect.left + Px(config::kRowInset), (spot.rect.top + spot.rect.bottom) * 0.5f,
                            static_cast<float>(spot.rect.bottom - spot.rect.top)));
  }
  std::stable_sort(runs_.begin(), runs_.end(), [this](const Run& a, const Run& b) {
    if (a.fixed != b.fixed) return a.fixed;
    const float a_top = RunTop(a);
    const float b_top = RunTop(b);
    return a_top != b_top ? a_top < b_top : a.left < b.left;
  });
  return runs_;
}

float SettingsPanel::RunTop(const Run& run) const {
  return run.top + (run.tool >= 0 ? tools_[static_cast<size_t>(run.tool)].top.target() : 0.0f);
}

// The run nearest the point, in the band or below it, and the caret nearest it there.
SettingsPanel::Spot SettingsPanel::SpotAt(POINT point) const {
  const std::vector<Run>& runs = Runs();
  if (runs.empty()) return Spot{};
  const bool above = point.y < Px(config::kHeaderBand);
  const float y = above ? static_cast<float>(point.y) : point.y + scrolls_[static_cast<size_t>(page_)];
  int best = -1;
  float nearest = 0.0f;
  for (size_t i = 0; i < runs.size(); ++i) {
    if (runs[i].fixed != above) continue;
    const float top = RunTop(runs[i]);
    const float bottom = top + runs[i].bottom - runs[i].top;
    const float distance = y < top ? top - y : y > bottom ? y - bottom : 0.0f;
    if (best < 0 || distance < nearest) {
      best = static_cast<int>(i);
      nearest = distance;
    }
  }
  if (best < 0) return above ? Spot{} : Spot{static_cast<int>(runs.size()) - 1, static_cast<int>(runs.back().carets.size()) - 1};
  const Run& run = runs[static_cast<size_t>(best)];
  const float x = point.x - run.left;
  int at = 0;
  for (size_t c = 1; c < run.carets.size(); ++c) {
    if (std::fabs(run.carets[c] - x) < std::fabs(run.carets[static_cast<size_t>(at)] - x)) at = static_cast<int>(c);
  }
  return Spot{best, at};
}

bool SettingsPanel::OverText(POINT point) const {
  if (!built_ || point.x < divider_) return false;
  const bool above = point.y < Px(config::kHeaderBand);
  const float y = above ? static_cast<float>(point.y) : point.y + scrolls_[static_cast<size_t>(page_)];
  for (const Run& run : Runs()) {
    if (run.fixed != above) continue;
    const float top = RunTop(run);
    if (y >= top && y < top + run.bottom - run.top && point.x >= run.left && point.x < run.left + run.carets.back()) return true;
  }
  return false;
}

bool SettingsPanel::HasSelection() const { return anchor_.run != focus_.run || anchor_.at != focus_.at; }

void SettingsPanel::Select(Spot anchor, Spot focus) {
  if (anchor.run == anchor_.run && anchor.at == anchor_.at && focus.run == focus_.run && focus.at == focus_.at && !marks_.empty()) return;
  anchor_ = anchor;
  focus_ = focus;
  ShowMarks();
}

void SettingsPanel::ClearSelection() {
  selecting_ = false;
  anchor_ = Spot{};
  focus_ = Spot{};
  ShowMarks();
}

// A mark in the text's ink under each run's selected part, drawn in what the run is drawn in, so that it scrolls and
// moves with it.
void SettingsPanel::ShowMarks() {
  for (auto& [parent, mark] : marks_) parent->RemoveVisual(mark.Get());
  marks_.clear();
  if (!HasSelection() || runs_stale_) return;
  const bool forward = anchor_.run < focus_.run || (anchor_.run == focus_.run && anchor_.at < focus_.at);
  const Spot from = forward ? anchor_ : focus_;
  const Spot to = forward ? focus_ : anchor_;
  const uint32_t argb = Argb(Body(light_).title, Colors(light_).mark_alpha);
  for (int i = from.run; i <= to.run && i < static_cast<int>(runs_.size()); ++i) {
    const Run& run = runs_[static_cast<size_t>(i)];
    const int last = static_cast<int>(run.carets.size()) - 1;
    const int start = i == from.run ? std::min(from.at, last) : 0;
    const int end = i == to.run ? std::min(to.at, last) : last;
    if (end <= start) continue;
    const float left = std::round(run.left + run.carets[static_cast<size_t>(start)]);
    const float right = std::round(run.left + run.carets[static_cast<size_t>(end)]);
    ComPtr<IDCompositionVisual> mark = compositor_.CreateSolidVisual(argb, std::max(right - left, 1.0f), run.bottom - run.top);
    mark->SetOffsetX(left);
    mark->SetOffsetY(run.top);
    run.parent->AddVisual(mark.Get(), FALSE, run.ink.Get());
    marks_.emplace_back(run.parent, mark);
  }
}

// Lines wrapped from one text go back together with spaces; anything else starts a line of its own.
std::wstring SettingsPanel::SelectedText() const {
  std::wstring text;
  if (!HasSelection() || runs_stale_) return text;
  const bool forward = anchor_.run < focus_.run || (anchor_.run == focus_.run && anchor_.at < focus_.at);
  const Spot from = forward ? anchor_ : focus_;
  const Spot to = forward ? focus_ : anchor_;
  for (int i = from.run; i <= to.run && i < static_cast<int>(runs_.size()); ++i) {
    const Run& run = runs_[static_cast<size_t>(i)];
    const int last = static_cast<int>(run.carets.size()) - 1;
    const int start = i == from.run ? std::min(from.at, last) : 0;
    const int end = i == to.run ? std::min(to.at, last) : last;
    if (i > from.run) text += run.joins ? L" " : L"\r\n";
    text += start == 0 && end == last && !run.whole.empty() ? run.whole : run.text.substr(static_cast<size_t>(start), static_cast<size_t>(end - start));
  }
  return text;
}

void SettingsPanel::Copy() const {
  const std::wstring text = SelectedText();
  if (text.empty() || !OpenClipboard(host_.owner())) return;
  EmptyClipboard();
  const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
    if (void* data = GlobalLock(memory)) {
      std::memcpy(data, text.c_str(), bytes);
      GlobalUnlock(memory);
      if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr) GlobalFree(memory);
    } else {
      GlobalFree(memory);
    }
  }
  CloseClipboard();
}

// The sections, then the page's text, a wrapped text as one piece, where each shows in the window.
std::vector<ReadableText> SettingsPanel::Readable() const {
  std::vector<ReadableText> lines;
  if (!built_) return lines;
  for (int i = 0; i < page_count_; ++i) lines.push_back(ReadableText{kSections[i].name, sections_[static_cast<size_t>(i)].rect, 0, false});
  const float band = Px(config::kHeaderBand);
  const float scroll = scrolls_[static_cast<size_t>(page_)];
  for (const Run& run : Runs()) {
    const float top = run.fixed ? run.top : RunTop(run) - scroll;
    const RECT rect{static_cast<LONG>(run.left), static_cast<LONG>(top), static_cast<LONG>(run.left + run.carets.back()),
                    static_cast<LONG>(top + run.bottom - run.top)};
    const std::wstring& text = run.whole.empty() ? run.text : run.whole;
    if (run.joins && !lines.empty()) {
      ReadableText& line = lines.back();
      line.text += L" " + text;
      UnionRect(&line.rect, &line.rect, &rect);
      continue;
    }
    lines.push_back(ReadableText{text, rect, run.heading, !run.fixed && (rect.bottom <= band || rect.top >= size_.cy)});
  }
  return lines;
}

}  // namespace sstk
