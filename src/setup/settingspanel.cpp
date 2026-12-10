#include "sstk/setup/settingspanel.h"

#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/layout.h"
#include "sstk/erase/client.h"
#include "sstk/service/service.h"

#include <knownfolders.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <iterator>

namespace sstk {

namespace {

struct SectionSpec {
  const wchar_t* name;
  SettingsIcon icon;
};

// Between General and Updates, in the order a screenshot meets them: taken, shown, scrolled, saved, and erased in.
constexpr SectionSpec kSections[] = {
    {config::kSectionGeneral, SettingsIcon::kGeneral},
    {config::kSectionCapture, SettingsIcon::kCapture},
    {config::kSectionThumbnails, SettingsIcon::kThumbnails},
    {config::kSectionScrolling, SettingsIcon::kScrolling},
    {config::kSectionFiles, SettingsIcon::kSaving},
#ifdef SSTK_AI_ERASER
    {config::kSectionEraser, SettingsIcon::kEraser},
#endif
    {config::kSectionUpdates, SettingsIcon::kUpdates},
};

constexpr int kGeneralPage = 0;
constexpr int kCapturePage = 1;
constexpr int kThumbnailsPage = 2;
constexpr int kScrollingPage = 3;
constexpr int kFilesPage = 4;
#ifdef SSTK_AI_ERASER
constexpr int kEraserPage = 5;
constexpr int kUpdatesPage = 6;
#else
constexpr int kUpdatesPage = 5;
#endif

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

template <size_t N>
std::vector<std::wstring> Spelled(const wchar_t* const (&words)[N]) {
  return std::vector<std::wstring>(std::begin(words), std::end(words));
}

template <typename T, size_t N>
std::vector<double> Listed(const T (&numbers)[N]) {
  return std::vector<double>(std::begin(numbers), std::end(numbers));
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

std::wstring Pick(HWND owner, bool folder, const std::wstring& current, const wchar_t* title) {
  const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  std::wstring chosen;
  {
    ComPtr<IFileOpenDialog> dialog;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
      DWORD options = 0;
      dialog->GetOptions(&options);
      dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
      dialog->SetTitle(title);
      if (!folder) {
        const COMDLG_FILTERSPEC types[] = {{L"GGUF", L"*.gguf"}};
        dialog->SetFileTypes(ARRAYSIZE(types), types);
      }
      const std::wstring start = folder ? current : current.substr(0, current.find_last_of(L'\\'));
      ComPtr<IShellItem> place;
      if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&place)))) {
        dialog->SetFolder(place.Get());
      }
      ComPtr<IShellItem> item;
      PWSTR path = nullptr;
      if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        chosen = path;
      }
      CoTaskMemFree(path);
    }
  }
  if (SUCCEEDED(com)) CoUninitialize();
  return chosen;
}

const config::SetupPalette& Body(bool light) { return light ? config::kSetupLight : config::kSetupDark; }
const config::SettingsPalette& Colors(bool light) { return light ? config::kSettingsLight : config::kSettingsDark; }

}  // namespace

SettingsPanel::SettingsPanel(Compositor& compositor, Host& host) : compositor_(compositor), host_(host) {}

SettingsPanel::~SettingsPanel() = default;

float SettingsPanel::Px(float dip) const { return std::round(dip * scale_); }

TextLine SettingsPanel::Text(const std::wstring& text, float dip, uint32_t color, bool label) const {
  return RenderText(text.c_str(), static_cast<int>(Px(dip)), color, label ? LabelFace(color) : TextFace(color));
}

ComPtr<IDCompositionVisual> SettingsPanel::AddImage(IDCompositionVisual* parent, const Image& image, float left, float top) {
  ComPtr<IDCompositionVisual> visual = compositor_.CreateVisual();
  if (image) visual->SetContent(compositor_.CreateSurface(image, false).Get());
  visual->SetOffsetX(std::round(left));
  visual->SetOffsetY(std::round(top));
  parent->AddVisual(visual.Get(), FALSE, nullptr);
  return visual;
}

// Set by its pen's start, with its capitals centered on `center`.
ComPtr<IDCompositionVisual> SettingsPanel::AddLine(IDCompositionVisual* parent, const TextLine& line, float left, float center) {
  return AddImage(parent, line.image, left - line.origin, center - (line.baseline - line.cap_height * 0.5f));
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

bool SettingsPanel::BuiltFor(SIZE size, float scale, bool light) const {
  return built_ && size.cx == size_.cx && size.cy == size_.cy && scale == scale_ && light == light_;
}

void SettingsPanel::Build(IDCompositionVisual* parent, SIZE size, float scale, bool light, bool shown) {
  size_ = size;
  scale_ = scale;
  light_ = light;
  built_ = true;
  ReloadSettings();
  settings_ = CurrentSettings();
  hover_ = -1;
  pressed_ = -1;
  targets_.clear();
  sections_.clear();
  pages_.clear();
  switches_.clear();
  choices_.clear();
  buttons_.clear();
  paths_.clear();
  page_count_ = ARRAYSIZE(kSections);
  page_ = std::clamp(page_, 0, page_count_ - 1);

  // Every button, the window's own too, is as wide as the longest label needs.
  const wchar_t* const labels[] = {config::kButtonOpen, config::kButtonChange, config::kButtonDefault, config::kButtonReset,
                                   config::kButtonConfirm, config::kSetupCheckUpdates, config::kSetupQuit, config::kSetupRestart};
  const int label_pixels = static_cast<int>(Px(config::kControlFontSize));
  const TextStyle label_face = LabelFace(Body(light).title);
  float widest = 0.0f;
  for (const wchar_t* label : labels) widest = std::max(widest, MeasureText(label, label_pixels, label_face));
  button_width_ = std::max(Px(config::kButtonWidth), std::ceil(widest + Px(config::kButtonInset) * 2.0f));

  // Laid out again in the same place, the old layout goes; under a new parent it stays with the old one, which may
  // still be fading out.
  if (root_ != nullptr && parent_.Get() == parent) parent->RemoveVisual(root_.Get());
  parent_ = parent;
  root_ = compositor_.CreateVisual();
  parent->AddVisual(root_.Get(), FALSE, nullptr);
  BuildSections(root_.Get());
  BuildPages(root_.Get());

  const float rise = Px(config::kSettingsRise);
  for (Section& section : sections_) {
    section.alpha.Snap(shown ? 1.0f : 0.0f);
    section.rise.Snap(shown ? 0.0f : rise);
  }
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
  const float width = Px(config::kSectionsWidth);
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

    AddImage(section.root.Get(), RenderSettingsIcon(kSections[i].icon, static_cast<int>(icon_size), body.title), icon_left,
             top + std::round((height - icon_size) * 0.5f));
    AddLine(section.root.Get(), Text(kSections[i].name, config::kSectionFontSize, body.title, false), text_left, top + height * 0.5f);
    targets_.push_back(Target{section.rect, -1, Kind::kSection, i, 0});
    if (i == page_) {
      chosen_top_.Snap(top);
      chosen_bottom_.Snap(top + height);
    }
    top += height + Px(config::kSectionGap);
  }
}

float SettingsPanel::AddGroup(IDCompositionVisual* page, float top, int rows, float left, float right) {
  const config::SettingsPalette& colors = Colors(light_);
  const float row = Px(config::kRowHeight);
  const float height = row * rows;
  const float width = right - left;
  const float radius = Px(config::kGroupRadius);
  const uint32_t hairline = Argb(colors.hairline, colors.hairline_alpha);
  AddRounded(page, hairline, left, top, width, height, radius);
  AddRounded(page, Argb(colors.surface), left + 1.0f, top + 1.0f, width - 2.0f, height - 2.0f, radius - 1.0f);
  const float inset = Px(config::kRowInset);
  for (int i = 1; i < rows; ++i) AddRounded(page, hairline, left + inset, std::round(top + row * i), width - inset * 2.0f, 1.0f, 0.0f);
  return top + height;
}

float SettingsPanel::AddLabel(IDCompositionVisual* page, const wchar_t* text, float left, float center) {
  const TextLine line = Text(text, config::kRowFontSize, Body(light_).title, false);
  AddLine(page, line, left, center);
  return left + line.advance;
}

void SettingsPanel::BuildPages(IDCompositionVisual* parent) {
  const config::SetupPalette& body = Body(light_);
  const float least_left = Px(config::kSectionsLeft + config::kSectionsWidth + config::kPageGap);
  const float most_right = size_.cx - Px(config::kPageRight);
  const float width = std::min(most_right - least_left, Px(config::kPageMaxWidth));
  page_left_ = std::round(least_left + (most_right - least_left - width) * 0.5f);
  page_right_ = page_left_ + std::round(width);
  const float row = Px(config::kRowHeight);
  const float inset = Px(config::kRowInset);
  const float inner_left = page_left_ + inset;
  const float inner_right = page_right_ - inset;
  const float group_gap = Px(config::kGroupGap);
  // Each page's title is set as the heading's title is, on the same baseline.
  const TextStyle title_face{config::kSetupTitleFaces, ARRAYSIZE(config::kSetupTitleFaces), FW_NORMAL, false, InkPower(body.title)};
  const int title_pixels = static_cast<int>(Px(config::kHeaderTitleSize));
  const float title_baseline = Px(config::kHeaderTop) + Px(config::kHeaderTitleBaseline);
  auto center = [&](float top, int index) { return top + row * index + row * 0.5f; };
  auto row_rect = [&](float top, int index) {
    return RECT{static_cast<LONG>(page_left_), static_cast<LONG>(top + row * index), static_cast<LONG>(page_right_),
                static_cast<LONG>(top + row * (index + 1))};
  };
  auto button_rect = [&](float middle) {
    const float height = Px(config::kControlHeight);
    const float top = std::round(middle - height * 0.5f);
    return RECT{static_cast<LONG>(inner_right - button_width_), static_cast<LONG>(top), static_cast<LONG>(inner_right),
                static_cast<LONG>(top + height)};
  };
  // Numbers to choose from. One set by hand in settings.ini joins them while it is the one chosen.
  auto numbers = [](std::vector<double> choices, double current, auto label) {
    auto found = std::find_if(choices.begin(), choices.end(), [&](double choice) { return std::fabs(choice - current) < 1e-6; });
    if (found == choices.end()) found = choices.insert(std::lower_bound(choices.begin(), choices.end(), current), current);
    Options options;
    options.chosen = static_cast<int>(found - choices.begin());
    for (double choice : choices) {
      options.labels.push_back(label(choice));
      options.values.push_back(Number(choice));
    }
    return options;
  };
  auto seconds = [](double value) { return Number(value) + config::kUnitSeconds; };
  auto pixels = [](double value) { return Grouped(value) + config::kUnitPixels; };
  SYSTEMTIME now{};
  GetLocalTime(&now);
  std::vector<std::wstring> file_names;
  for (size_t i = 0; i < std::size(kFileNameWords); ++i) file_names.push_back(ShotFileName(now, static_cast<config::FileNaming>(i)));

  pages_.resize(page_count_);
  for (int p = 0; p < page_count_; ++p) {
    Page& page = pages_[p];
    page.root = compositor_.CreateVisual();
    page.effect = compositor_.CreateEffectGroup();
    page.root->SetEffect(page.effect.Get());
    parent->AddVisual(page.root.Get(), FALSE, nullptr);
    page.alpha.Bind(page.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    page.rise.Bind(page.root.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetY));
    IDCompositionVisual* v = page.root.Get();

    const TextLine title = RenderText(kSections[p].name, title_pixels, body.title, title_face);
    AddImage(v, title.image, page_left_ - title.origin, title_baseline - title.baseline);

    // Rows go one under another on the card begun last, and each card under the one before.
    float next_card = Px(config::kPageTop);
    float card_top = next_card;
    int next_row = 0;
    auto card = [&](int rows) {
      card_top = next_card;
      AddGroup(v, card_top, rows, page_left_, page_right_);
      next_card = card_top + row * rows + group_gap;
      next_row = 0;
    };
    // The next row, with its label if it has one. Returns its place on the card.
    auto line = [&](const wchar_t* label) {
      if (label != nullptr) AddLabel(v, label, inner_left, center(card_top, next_row));
      return next_row++;
    };
    auto toggle = [&](const wchar_t* label, const wchar_t* key, bool on) {
      AddSwitch(p, key, on, row_rect(card_top, line(label)), inner_right);
    };
    auto choose = [&](const wchar_t* label, const wchar_t* key, Options options) {
      AddChoice(p, key, std::move(options), inner_right, center(card_top, line(label)));
    };
    auto path = [&](const wchar_t* label, bool model) {
      const int at = next_row;
      const float label_right = AddLabel(v, label, inner_left, center(card_top, at));
      AddPath(p, model, label_right + Px(config::kPathGap), inner_right, center(card_top, at));
      ++next_row;
    };
    // A row of the window's own: a line, and a button at its end.
    auto place = [&](Place line_place, Place button_place) {
      const int at = line(nullptr);
      places_[static_cast<int>(line_place)] = PlaceSpot{p, row_rect(card_top, at)};
      places_[static_cast<int>(button_place)] = PlaceSpot{p, button_rect(center(card_top, at))};
    };

    switch (p) {
      case kGeneralPage:
        card(1);
        choose(config::kRowAppearance, kKeyTheme,
               Options{{config::kChoiceSystem, config::kChoiceLight, config::kChoiceDark}, Spelled(kThemeWords), static_cast<int>(settings_.theme)});
        card(2);
        place(Place::kStatusLine, Place::kStatusButton);
        AddButton(p, Action::kReset, config::kButtonReset, config::kButtonConfirm, inner_right, center(card_top, line(config::kRowReset)), true);
        break;
      case kCapturePage: {
        const std::vector<std::wstring> actions = {config::kChoiceQuick, config::kChoiceEditor, config::kChoiceOff};
        card(2);
        choose(config::kRowPrintScreen, kKeyPrintScreen, Options{actions, Spelled(kKeyActionWords), static_cast<int>(settings_.print_screen)});
        choose(config::kRowWinShiftS, kKeyWinShiftS, Options{actions, Spelled(kKeyActionWords), static_cast<int>(settings_.win_shift_s)});
        card(3);
        choose(config::kRowFlash, kKeyCaptureFlash,
               Options{{config::kChoiceOff, config::kChoiceSoft, config::kChoiceNormal, config::kChoiceBright}, Spelled(kFlashWords),
                       static_cast<int>(settings_.flash)});
        toggle(config::kRowPointer, kKeyCapturePointer, settings_.capture_pointer);
        toggle(config::kRowShowInShots, kKeyCaptureIncludesThumbnails, settings_.capture_includes_thumbnails);
        card(1);
        toggle(config::kRowNoTaskbar, kKeyOfferNoTaskbar, settings_.offer_no_taskbar);
        break;
      }
      case kThumbnailsPage:
        card(3);
        choose(config::kRowCardSize, kKeyThumbnailSize,
               Options{{config::kChoiceSmall, config::kChoiceMedium, config::kChoiceLarge}, Spelled(kCardSizeWords),
                       static_cast<int>(settings_.card_size)});
        choose(config::kRowDwell, kKeyDwellSeconds, numbers(Listed(config::kDwellChoices), settings_.dwell_seconds, seconds));
        choose(config::kRowClick, kKeyThumbnailClick,
               Options{{config::kChoiceEditor, config::kChoiceViewer}, Spelled(kClickWords), static_cast<int>(settings_.thumbnail_click)});
        break;
      case kScrollingPage:
        card(1);
        toggle(config::kRowOfferScrolling, kKeyOfferScrolling, settings_.offer_scrolling);
        card(3);
        choose(config::kRowScrollStart, kKeyScrollStartSeconds, numbers(Listed(config::kScrollStartChoices), settings_.scroll_start_seconds, seconds));
        choose(config::kRowScrollIdle, kKeyScrollIdleSeconds, numbers(Listed(config::kScrollIdleChoices), settings_.scroll_idle_seconds, seconds));
        choose(config::kRowScrollHeight, kKeyScrollMaxHeight, numbers(Listed(config::kScrollHeightChoices), settings_.scroll_max_height, pixels));
        break;
      case kFilesPage:
        card(1);
        path(config::kRowGallery, false);
        card(2);
        choose(config::kRowFormat, kKeyFileFormat,
               Options{{config::kChoicePng, config::kChoiceJpeg}, Spelled(kFileFormatWords), static_cast<int>(settings_.file_format)});
        choose(config::kRowFileName, kKeyFileName, Options{file_names, Spelled(kFileNameWords), static_cast<int>(settings_.file_naming)});
        card(2);
        toggle(config::kRowClipboard, kKeyCopyToClipboard, settings_.copy_to_clipboard);
        choose(config::kRowBin, kKeyDeleteToRecycleBin,
               Options{{config::kChoiceRecycle, config::kChoiceDelete}, {Flag(true), Flag(false)}, settings_.delete_to_recycle_bin ? 0 : 1});
        break;
#ifdef SSTK_AI_ERASER
      case kEraserPage:
        card(2);
        choose(config::kRowEraseOn, kKeyEraseOnProcessor,
               Options{{config::kChoiceCard, config::kChoiceProcessor}, {Flag(false), Flag(true)}, settings_.erase_on_processor ? 1 : 0});
        path(config::kRowEraseModel, true);
        break;
#endif
      case kUpdatesPage:
        card(2);
        place(Place::kUpdateLine, Place::kUpdateButton);
        toggle(config::kRowAutoUpdate, kKeyAutoUpdate, settings_.auto_update);
        break;
      default:
        break;
    }
  }
}

void SettingsPanel::AddSwitch(int page, const wchar_t* key, bool on, const RECT& row, float right) {
  const config::SettingsPalette& colors = Colors(light_);
  const float width = Px(config::kSwitchWidth);
  const float height = Px(config::kSwitchHeight);
  const float knob = Px(config::kSwitchKnob);
  const float inset = std::round((height - knob) * 0.5f);
  const float radius = Px(config::kSwitchRadius);
  const float top = std::round((row.top + row.bottom - height) * 0.5f);

  Switch control;
  control.key = key;
  control.on = on;
  control.rest_left[0] = inset;
  control.rest_right[0] = inset + knob;
  control.rest_left[1] = width - inset - knob;
  control.rest_right[1] = width - inset;
  control.stretch = Px(config::kSwitchStretch);

  ComPtr<IDCompositionVisual> track = AddRounded(pages_[page].root.Get(), Argb(colors.off), right - width, top, width, height, radius);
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

  targets_.push_back(Target{row, page, Kind::kSwitch, static_cast<int>(switches_.size()), 0});
  switches_.push_back(std::move(control));
}

void SettingsPanel::AddChoice(int page, const wchar_t* key, Options options, float right, float center) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float height = Px(config::kControlHeight);
  const float pad = Px(config::kChoicePadding);
  const float inset = Px(config::kChoiceInset);
  const float inner = height - pad * 2.0f;
  const float radius = Px(config::kControlRadius);
  const float inner_radius = std::max(radius - pad, 1.0f);

  std::vector<TextLine> inks;
  std::vector<TextLine> darks;
  std::vector<float> widths;
  float total = pad * 2.0f;
  for (const std::wstring& option : options.labels) {
    inks.push_back(Text(option, config::kControlFontSize, body.title, true));
    darks.push_back(Text(option, config::kControlFontSize, colors.pill_ink, true));
    widths.push_back(std::round(inks.back().advance + inset * 2.0f));
    total += widths.back();
  }
  const float left = std::round(right - total);
  const float top = std::round(center - height * 0.5f);
  ComPtr<IDCompositionVisual> groove = AddRounded(pages_[page].root.Get(), Argb(colors.groove), left, top, total, height, radius);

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
    AddLine(groove.Get(), inks[i], x + std::round((widths[i] - inks[i].advance) * 0.5f), height * 0.5f);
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
    AddLine(pill.Get(), darks[i], choice.lefts[i] + std::round((widths[i] - darks[i].advance) * 0.5f), height * 0.5f);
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

float SettingsPanel::AddButton(int page, Action action, const wchar_t* label, const wchar_t* confirm, float right, float center, bool shown) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float height = Px(config::kControlHeight);
  const float width = button_width_;
  const TextLine text = Text(label, config::kControlFontSize, body.title, true);
  TextLine alarm;
  if (confirm != nullptr) alarm = Text(confirm, config::kControlFontSize, body.danger.ink, true);
  const float left = std::round(right - width);
  const float top = std::round(center - height * 0.5f);

  Button button;
  button.action = action;
  button.rect = RECT{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + width), static_cast<LONG>(top + height)};
  button.shown = shown;
  button.root = compositor_.CreateVisual();
  button.root->SetOffsetX(left);
  button.root->SetOffsetY(top);
  button.effect = compositor_.CreateEffectGroup();
  button.root->SetEffect(button.effect.Get());
  button.scale = compositor_.CreateScale();
  button.scale->SetCenterX(width * 0.5f);
  button.scale->SetCenterY(height * 0.5f);
  button.root->SetTransform(button.scale.Get());
  pages_[page].root->AddVisual(button.root.Get(), FALSE, nullptr);

  ComPtr<IDCompositionVisual> face = AddRounded(button.root.Get(), Argb(colors.groove), 0.0f, 0.0f, width, height, Px(config::kControlRadius));
  AddLine(face.Get(), text, std::round((width - text.advance) * 0.5f), height * 0.5f);
  if (confirm != nullptr) {
    ComPtr<IDCompositionVisual> danger = compositor_.CreateSolidVisual(Argb(body.danger.face), width, height);
    button.danger_effect[0] = compositor_.CreateEffectGroup();
    danger->SetEffect(button.danger_effect[0].Get());
    face->AddVisual(danger.Get(), FALSE, nullptr);
    ComPtr<IDCompositionVisual> words = compositor_.CreateVisual();
    button.danger_effect[1] = compositor_.CreateEffectGroup();
    words->SetEffect(button.danger_effect[1].Get());
    face->AddVisual(words.Get(), FALSE, nullptr);
    AddLine(words.Get(), alarm, std::round((width - alarm.advance) * 0.5f), height * 0.5f);
    button.danger.Bind(button.danger_effect[0].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    button.danger.Bind(button.danger_effect[1].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    button.danger.Snap(0.0f);
  }
  ComPtr<IDCompositionVisual> veil = compositor_.CreateSolidVisual(Argb(body.secondary.hover), width, height);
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

void SettingsPanel::AddPath(int page, bool model, float left, float right, float center) {
  const float gap = Px(config::kButtonGap);
  float x = AddButton(page, model ? Action::kChangeModel : Action::kChangeGallery, config::kButtonChange, nullptr, right, center, true) - gap;
  x = AddButton(page, model ? Action::kOpenModel : Action::kOpenGallery, config::kButtonOpen, nullptr, x, center, true) - gap;
  const bool custom = !(model ? settings_.erase_model : settings_.gallery_folder).empty();
  x = AddButton(page, model ? Action::kDefaultModel : Action::kDefaultGallery, config::kButtonDefault, nullptr, x, center, custom);

  PathRow row;
  row.model = model;
  row.text_left = left;
  row.text_right = x - Px(config::kPathGap);
  row.center = center;
  for (int i = 0; i < 2; ++i) {
    row.text.visual[i] = compositor_.CreateVisual();
    row.text.effect[i] = compositor_.CreateEffectGroup();
    row.text.visual[i]->SetEffect(row.text.effect[i].Get());
    pages_[page].root->AddVisual(row.text.visual[i].Get(), FALSE, nullptr);
    row.text.alpha[i].Bind(row.text.effect[i].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    row.text.alpha[i].Snap(0.0f);
  }
  paths_.push_back(std::move(row));
  ShowPath(paths_.back(), false);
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

// Set against the buttons beside it, and cut short in the middle where it is too long for its room.
void SettingsPanel::ShowPath(PathRow& row, bool animate) {
  const uint32_t color = Body(light_).text;
  const TextStyle style = TextFace(color);
  const int pixels = static_cast<int>(Px(config::kRowFontSize));
  const std::wstring text = Fit(PathText(row.model), row.text_right - row.text_left, pixels, style);
  const TextLine line = RenderText(text.c_str(), pixels, color, style);
  const int next = animate ? 1 - row.text.active : row.text.active;
  IDCompositionVisual* visual = row.text.visual[next].Get();
  visual->SetContent(line.image ? compositor_.CreateSurface(line.image, false).Get() : nullptr);
  visual->SetOffsetX(std::round(row.text_right - line.advance - line.origin));
  visual->SetOffsetY(std::round(row.center - (line.baseline - line.cap_height * 0.5f)));
  if (animate) {
    const TimeBase now = compositor_.Now();
    row.text.alpha[next].To(device(), now, 1.0f, config::kPathFade);
    row.text.alpha[row.text.active].To(device(), now, 0.0f, config::kPathFade);
  } else {
    row.text.alpha[next].Snap(1.0f);
    row.text.alpha[1 - next].Snap(0.0f);
  }
  row.text.active = next;
}

IDCompositionVisual* SettingsPanel::PlaceParent(Place place) const { return pages_[places_[static_cast<int>(place)].page].root.Get(); }

RECT SettingsPanel::PlaceRect(Place place) const { return places_[static_cast<int>(place)].rect; }

bool SettingsPanel::PlaceShown(Place place) const { return built_ && places_[static_cast<int>(place)].page == page_; }

int SettingsPanel::Find(POINT point) const {
  for (size_t i = 0; i < targets_.size(); ++i) {
    const Target& target = targets_[i];
    if (target.page >= 0 && target.page != page_) continue;
    if (target.kind == Kind::kButton && !buttons_[target.index].shown) continue;
    if (PtInRect(&target.rect, point)) return static_cast<int>(i);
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
        button.veil.To(device(), now, on ? body.secondary.hover_alpha * (pressed_ == index ? 2.0f : 1.0f) : 0.0f, config::kSetupHover);
        if (!on && button.confirming) Confirming(button, false);
        break;
      }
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
  SetHover(-1);
  const int old = page_;
  page_ = page;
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
      const float hover = Body(light_).secondary.hover_alpha;
      button.veil.To(device(), now, down ? hover * 2.0f : hover_ == target ? hover : 0.0f, config::kSetupHover);
      break;
    }
    default:
      break;
  }
}

void SettingsPanel::OnMove(POINT point) {
  if (pressed_ >= 0) {
    SetHover(Find(point) == pressed_ ? pressed_ : -1);
  } else {
    SetHover(Find(point));
  }
  compositor_.Commit();
}

void SettingsPanel::OnLeave() {
  if (pressed_ >= 0) return;
  SetHover(-1);
  compositor_.Commit();
}

bool SettingsPanel::OnDown(POINT point) {
  const int target = Find(point);
  if (target < 0) return false;
  pressed_ = target;
  hover_ = -1;
  SetHover(target);
  Press(target, true);
  compositor_.Commit();
  return true;
}

void SettingsPanel::OnUp(POINT point) {
  if (pressed_ < 0) return;
  const int target = pressed_;
  pressed_ = -1;
  const Target& t = targets_[target];
  const bool inside = Find(point) == target;
  if (t.kind == Kind::kSwitch) {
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
  if (pressed_ < 0) return;
  const int target = pressed_;
  pressed_ = -1;
  Press(target, false);
  SetHover(-1);
  compositor_.Commit();
}

bool SettingsPanel::OnKey(WPARAM key) {
  if (pressed_ >= 0) return false;
  int page = page_;
  if (key == VK_UP || key == VK_PRIOR) page = page_ - 1;
  else if (key == VK_DOWN || key == VK_NEXT) page = page_ + 1;
  else if (key == VK_HOME) page = 0;
  else if (key == VK_END) page = page_count_ - 1;
  else return false;
  ShowPage(std::clamp(page, 0, page_count_ - 1), true);
  compositor_.Commit();
  return true;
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
    default:
      break;
  }
}

void SettingsPanel::Toggle(Switch& control) {
  control.on = !control.on;
  if (wcscmp(control.key, kKeyAutoUpdate) != 0) {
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
  button.danger.To(device(), compositor_.Now(), on ? 1.0f : 0.0f, config::kSetupFade);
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
    case Action::kChangeGallery:
    case Action::kChangeModel: {
      const bool model = action == Action::kChangeModel;
      const std::wstring chosen = Pick(owner, !model, PathText(model), model ? config::kPickModel : config::kPickFolder);
      if (chosen.empty()) return;
      Save(model ? kKeyEraseModel : kKeyGalleryFolder, chosen);
      break;
    }
    case Action::kDefaultGallery:
      Save(kKeyGalleryFolder, L"");
      break;
    case Action::kDefaultModel:
      Save(kKeyEraseModel, L"");
      break;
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
  }
  for (PathRow& row : paths_) ShowPath(row, true);
  if (Button* button = FindButton(Action::kDefaultGallery)) ShowButton(*button, !settings_.gallery_folder.empty());
  if (Button* button = FindButton(Action::kDefaultModel)) ShowButton(*button, !settings_.erase_model.empty());
}

void SettingsPanel::Save(const wchar_t* key, const std::wstring& value) {
  if (!SaveUserSetting(key, value)) return;
  ReloadSettings();
  settings_ = CurrentSettings();
  AnnounceSettingsChanged();
}

}  // namespace sstk
