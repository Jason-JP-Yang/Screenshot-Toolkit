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

namespace sstk {

namespace {

struct SectionSpec {
  const wchar_t* name;
  SettingsIcon icon;
};

constexpr SectionSpec kSections[] = {
    {config::kSectionGeneral, SettingsIcon::kGeneral},
    {config::kSectionCapture, SettingsIcon::kCapture},
    {config::kSectionThumbnails, SettingsIcon::kThumbnails},
    {config::kSectionFiles, SettingsIcon::kSaving},
#ifdef SSTK_AI_ERASER
    {config::kSectionEraser, SettingsIcon::kEraser},
#endif
    {config::kSectionUpdates, SettingsIcon::kUpdates},
};

constexpr int kGeneralPage = 0;
constexpr int kCapturePage = 1;
constexpr int kThumbnailsPage = 2;
constexpr int kFilesPage = 3;
#ifdef SSTK_AI_ERASER
constexpr int kEraserPage = 4;
constexpr int kUpdatesPage = 5;
#else
constexpr int kUpdatesPage = 4;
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

std::wstring Seconds(double value) {
  wchar_t text[32];
  swprintf_s(text, L"%g s", value);
  return text;
}

int DwellSteps() {
  return static_cast<int>(std::lround((config::kDwellSliderMax - config::kDwellSliderMin) / config::kDwellSliderStep)) + 1;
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
  sliding_ = false;
  targets_.clear();
  sections_.clear();
  pages_.clear();
  switches_.clear();
  choices_.clear();
  sliders_.clear();
  pills_.clear();
  paths_.clear();
  page_count_ = ARRAYSIZE(kSections);
  page_ = std::clamp(page_, 0, page_count_ - 1);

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
  const TextStyle title_face{config::kSetupTitleFaces, ARRAYSIZE(config::kSetupTitleFaces), FW_NORMAL, false, InkPower(body.title)};
  const int title_pixels = static_cast<int>(Px(config::kPageTitleSize));
  auto center = [&](float top, int index) { return top + row * index + row * 0.5f; };
  auto row_rect = [&](float top, int index) {
    return RECT{static_cast<LONG>(page_left_), static_cast<LONG>(top + row * index), static_cast<LONG>(page_right_),
                static_cast<LONG>(top + row * (index + 1))};
  };
  auto button_rect = [&](float middle, float button_width) {
    const float height = Px(config::kUpdateButtonHeight);
    const float top = std::round(middle - height * 0.5f);
    return RECT{static_cast<LONG>(inner_right - Px(button_width)), static_cast<LONG>(top), static_cast<LONG>(inner_right),
                static_cast<LONG>(top + height)};
  };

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
    AddImage(v, title.image, page_left_ - title.origin, Px(config::kPageTitleBaseline) - title.baseline);

    float top = Px(config::kPageTop);
    switch (p) {
      case kGeneralPage: {
        AddGroup(v, top, 1, page_left_, page_right_);
        AddLabel(v, config::kRowAppearance, inner_left, center(top, 0));
        AddChoice(p, Field::kTheme, {config::kChoiceSystem, config::kChoiceLight, config::kChoiceDark}, static_cast<int>(settings_.theme),
                  inner_right, center(top, 0));
        top += row + group_gap;
        AddGroup(v, top, 2, page_left_, page_right_);
        places_[static_cast<int>(Place::kStatusLine)] = PlaceSpot{p, row_rect(top, 0)};
        places_[static_cast<int>(Place::kStatusButton)] = PlaceSpot{p, button_rect(center(top, 0), config::kStatusButtonWidth)};
        AddLabel(v, config::kRowReset, inner_left, center(top, 1));
        AddPill(p, Action::kReset, config::kPillReset, config::kPillConfirm, inner_right, center(top, 1), true);
        break;
      }
      case kCapturePage: {
        AddGroup(v, top, 2, page_left_, page_right_);
        AddLabel(v, config::kRowCaptureKey, inner_left, center(top, 0));
        AddSwitch(p, Field::kCaptureKey, settings_.capture_key, row_rect(top, 0), inner_right);
        AddLabel(v, config::kRowEditorKey, inner_left, center(top, 1));
        AddSwitch(p, Field::kEditorKey, settings_.editor_key, row_rect(top, 1), inner_right);
        top += row * 2 + group_gap;
        AddGroup(v, top, 1, page_left_, page_right_);
        AddLabel(v, config::kRowFlash, inner_left, center(top, 0));
        AddSwitch(p, Field::kFlash, settings_.capture_flash, row_rect(top, 0), inner_right);
        break;
      }
      case kThumbnailsPage: {
        AddGroup(v, top, 2, page_left_, page_right_);
        AddLabel(v, config::kRowDwell, inner_left, center(top, 0));
        AddSlider(p, inner_right, center(top, 0));
        AddLabel(v, config::kRowShowInShots, inner_left, center(top, 1));
        AddSwitch(p, Field::kShowInShots, settings_.capture_includes_thumbnails, row_rect(top, 1), inner_right);
        break;
      }
      case kFilesPage: {
        AddGroup(v, top, 1, page_left_, page_right_);
        const float label_right = AddLabel(v, config::kRowGallery, inner_left, center(top, 0));
        AddPath(p, false, label_right + Px(config::kPathGap), inner_right, center(top, 0));
        top += row + group_gap;
        AddGroup(v, top, 2, page_left_, page_right_);
        AddLabel(v, config::kRowClipboard, inner_left, center(top, 0));
        AddSwitch(p, Field::kClipboard, settings_.copy_to_clipboard, row_rect(top, 0), inner_right);
        AddLabel(v, config::kRowBin, inner_left, center(top, 1));
        AddChoice(p, Field::kBin, {config::kChoiceRecycle, config::kChoiceDelete}, settings_.delete_to_recycle_bin ? 0 : 1, inner_right,
                  center(top, 1));
        break;
      }
#ifdef SSTK_AI_ERASER
      case kEraserPage: {
        AddGroup(v, top, 2, page_left_, page_right_);
        AddLabel(v, config::kRowEraseOn, inner_left, center(top, 0));
        AddChoice(p, Field::kEraseOn, {config::kChoiceCard, config::kChoiceProcessor}, settings_.erase_on_processor ? 1 : 0, inner_right,
                  center(top, 0));
        const float label_right = AddLabel(v, config::kRowEraseModel, inner_left, center(top, 1));
        AddPath(p, true, label_right + Px(config::kPathGap), inner_right, center(top, 1));
        break;
      }
#endif
      case kUpdatesPage: {
        AddGroup(v, top, 2, page_left_, page_right_);
        places_[static_cast<int>(Place::kUpdateLine)] = PlaceSpot{p, row_rect(top, 0)};
        places_[static_cast<int>(Place::kUpdateButton)] = PlaceSpot{p, button_rect(center(top, 0), config::kUpdateButtonWidth)};
        AddLabel(v, config::kRowAutoUpdate, inner_left, center(top, 1));
        AddSwitch(p, Field::kAutoUpdate, settings_.auto_update, row_rect(top, 1), inner_right);
        break;
      }
      default:
        break;
    }
  }
}

void SettingsPanel::AddSwitch(int page, Field field, bool on, const RECT& row, float right) {
  const config::SettingsPalette& colors = Colors(light_);
  const float width = Px(config::kSwitchWidth);
  const float height = Px(config::kSwitchHeight);
  const float knob = Px(config::kSwitchKnob);
  const float inset = std::round((height - knob) * 0.5f);
  const float top = std::round((row.top + row.bottom - height) * 0.5f);

  Switch control;
  control.field = field;
  control.on = on;
  control.rest_left[0] = inset;
  control.rest_right[0] = inset + knob;
  control.rest_left[1] = width - inset - knob;
  control.rest_right[1] = width - inset;
  control.stretch = Px(config::kSwitchStretch);

  ComPtr<IDCompositionVisual> track = AddRounded(pages_[page].root.Get(), Argb(colors.off), right - width, top, width, height, height * 0.5f);
  ComPtr<IDCompositionVisual> lit = compositor_.CreateSolidVisual(Argb(colors.on), width, height);
  control.on_effect[0] = compositor_.CreateEffectGroup();
  lit->SetEffect(control.on_effect[0].Get());
  track->AddVisual(lit.Get(), FALSE, nullptr);

  ComPtr<IDCompositionVisual> knob_visual = compositor_.CreateVisual();
  control.knob_clip = compositor_.CreateClip();
  control.knob_clip->SetTop(inset);
  control.knob_clip->SetBottom(inset + knob);
  SetClipRadii(control.knob_clip.Get(), knob * 0.5f, nullptr);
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

void SettingsPanel::AddChoice(int page, Field field, std::initializer_list<const wchar_t*> options, int chosen, float right, float center) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float height = Px(config::kChoiceHeight);
  const float pad = Px(config::kChoicePadding);
  const float inset = Px(config::kChoiceInset);
  const float inner = height - pad * 2.0f;

  std::vector<TextLine> inks;
  std::vector<TextLine> darks;
  std::vector<float> widths;
  float total = pad * 2.0f;
  for (const wchar_t* option : options) {
    inks.push_back(Text(option, config::kControlFontSize, body.title, true));
    darks.push_back(Text(option, config::kControlFontSize, colors.pill_ink, true));
    widths.push_back(std::round(inks.back().advance + inset * 2.0f));
    total += widths.back();
  }
  const float left = std::round(right - total);
  const float top = std::round(center - height * 0.5f);
  ComPtr<IDCompositionVisual> groove = AddRounded(pages_[page].root.Get(), Argb(colors.groove), left, top, total, height, height * 0.5f);

  Choice choice;
  choice.field = field;
  choice.chosen = std::clamp(chosen, 0, static_cast<int>(widths.size()) - 1);
  choice.veils.resize(widths.size());
  float x = pad;
  for (size_t i = 0; i < widths.size(); ++i) {
    choice.lefts.push_back(x);
    choice.rights.push_back(x + widths[i]);
    choice.cells.push_back(RECT{static_cast<LONG>(left + x), static_cast<LONG>(top), static_cast<LONG>(left + x + widths[i]),
                                static_cast<LONG>(top + height)});
    ComPtr<IDCompositionVisual> veil = AddRounded(groove.Get(), Argb(body.secondary.hover), x, pad, widths[i], inner, inner * 0.5f);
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
  SetClipRadii(choice.pill_clip.Get(), inner * 0.5f, nullptr);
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

void SettingsPanel::AddSlider(int page, float right, float center) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float width = Px(config::kSliderWidth);
  const float track = Px(config::kSliderTrack);
  const float thumb = Px(config::kSliderThumb);
  const float radius = thumb * 0.5f;
  const float row = Px(config::kRowHeight);
  const float slider_right = right - Px(config::kSliderValueWidth) - Px(config::kSliderValueGap);
  const float slider_left = std::round(slider_right - width);
  const float top = std::round(center - row * 0.5f);
  const float middle = std::round(row * 0.5f);
  IDCompositionVisual* v = pages_[page].root.Get();

  Slider slider;
  slider.radius = radius;
  slider.local_left = radius;
  slider.track_left = slider_left + radius;
  slider.track_span = width - thumb;

  ComPtr<IDCompositionVisual> root = compositor_.CreateVisual();
  root->SetOffsetX(slider_left);
  root->SetOffsetY(top);
  v->AddVisual(root.Get(), FALSE, nullptr);
  const float track_top = std::round(middle - track * 0.5f);
  AddRounded(root.Get(), Argb(colors.groove), 0.0f, track_top, width, track, track * 0.5f);

  ComPtr<IDCompositionVisual> fill = compositor_.CreateVisual();
  slider.fill_clip = compositor_.CreateClip();
  slider.fill_clip->SetLeft(0.0f);
  slider.fill_clip->SetTop(track_top);
  slider.fill_clip->SetBottom(track_top + track);
  SetClipRadii(slider.fill_clip.Get(), track * 0.5f, nullptr);
  fill->SetClip(slider.fill_clip.Get());
  fill->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
  fill->AddVisual(compositor_.CreateSolidVisual(Argb(colors.pill), width, row).Get(), FALSE, nullptr);
  root->AddVisual(fill.Get(), FALSE, nullptr);

  slider.thumb = compositor_.CreateVisual();
  slider.thumb->SetOffsetY(std::round(middle - radius));
  slider.thumb_scale = compositor_.CreateScale();
  slider.thumb_scale->SetCenterX(radius);
  slider.thumb_scale->SetCenterY(radius);
  slider.thumb->SetTransform(slider.thumb_scale.Get());
  AddRounded(slider.thumb.Get(), Argb(colors.pill), 0.0f, 0.0f, thumb, thumb, radius);
  root->AddVisual(slider.thumb.Get(), FALSE, nullptr);

  slider.position.Bind(slider.thumb.Get(), SSTK_SETTER(IDCompositionVisual, SetOffsetX), -radius);
  slider.position.Bind(slider.fill_clip.Get(), SSTK_SETTER(IDCompositionRectangleClip, SetRight));
  slider.grow.Bind(slider.thumb_scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  slider.grow.Bind(slider.thumb_scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));

  // Every value the slider can stop at is drawn now, so that dragging only swaps one for the next.
  auto place = [&](const TextLine& line) {
    return POINT{static_cast<LONG>(std::round(right - line.advance - line.origin)),
                 static_cast<LONG>(std::round(center - (line.baseline - line.cap_height * 0.5f)))};
  };
  for (int i = 0; i < DwellSteps(); ++i) {
    const TextLine line = Text(Seconds(config::kDwellSliderMin + config::kDwellSliderStep * i), config::kRowFontSize, body.text, false);
    slider.values.push_back(compositor_.CreateSurface(line.image, false));
    slider.value_offsets.push_back(place(line));
  }
  slider.value = settings_.dwell_seconds;
  const TextLine odd = Text(Seconds(slider.value), config::kRowFontSize, body.text, false);
  slider.odd_value = compositor_.CreateSurface(odd.image, false);
  slider.odd_offset = place(odd);
  slider.readout = compositor_.CreateVisual();
  v->AddVisual(slider.readout.Get(), FALSE, nullptr);

  const double fraction = (std::clamp(slider.value, config::kDwellSliderMin, config::kDwellSliderMax) - config::kDwellSliderMin) /
                          (config::kDwellSliderMax - config::kDwellSliderMin);
  slider.position.Snap(slider.local_left + static_cast<float>(fraction) * slider.track_span);
  slider.grow.Snap(1.0f);
  ShowValue(slider);

  const RECT hit{static_cast<LONG>(slider_left - radius), static_cast<LONG>(top), static_cast<LONG>(slider_left + width + radius),
                 static_cast<LONG>(top + row)};
  targets_.push_back(Target{hit, page, Kind::kSlider, static_cast<int>(sliders_.size()), 0});
  sliders_.push_back(std::move(slider));
}

float SettingsPanel::AddPill(int page, Action action, const wchar_t* label, const wchar_t* confirm, float right, float center, bool shown) {
  const config::SetupPalette& body = Body(light_);
  const config::SettingsPalette& colors = Colors(light_);
  const float height = Px(config::kPillHeight);
  const float inset = Px(config::kPillInset);
  const TextLine text = Text(label, config::kControlFontSize, body.title, true);
  TextLine alarm;
  if (confirm != nullptr) alarm = Text(confirm, config::kControlFontSize, body.danger.ink, true);
  const float width = std::round(std::max(text.advance, alarm.advance) + inset * 2.0f);
  const float left = std::round(right - width);
  const float top = std::round(center - height * 0.5f);

  Pill pill;
  pill.action = action;
  pill.rect = RECT{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + width), static_cast<LONG>(top + height)};
  pill.shown = shown;
  pill.root = compositor_.CreateVisual();
  pill.root->SetOffsetX(left);
  pill.root->SetOffsetY(top);
  pill.effect = compositor_.CreateEffectGroup();
  pill.root->SetEffect(pill.effect.Get());
  pill.scale = compositor_.CreateScale();
  pill.scale->SetCenterX(width * 0.5f);
  pill.scale->SetCenterY(height * 0.5f);
  pill.root->SetTransform(pill.scale.Get());
  pages_[page].root->AddVisual(pill.root.Get(), FALSE, nullptr);

  ComPtr<IDCompositionVisual> face = AddRounded(pill.root.Get(), Argb(colors.groove), 0.0f, 0.0f, width, height, height * 0.5f);
  AddLine(face.Get(), text, std::round((width - text.advance) * 0.5f), height * 0.5f);
  if (confirm != nullptr) {
    ComPtr<IDCompositionVisual> danger = compositor_.CreateSolidVisual(Argb(body.danger.face), width, height);
    pill.danger_effect[0] = compositor_.CreateEffectGroup();
    danger->SetEffect(pill.danger_effect[0].Get());
    face->AddVisual(danger.Get(), FALSE, nullptr);
    ComPtr<IDCompositionVisual> words = compositor_.CreateVisual();
    pill.danger_effect[1] = compositor_.CreateEffectGroup();
    words->SetEffect(pill.danger_effect[1].Get());
    face->AddVisual(words.Get(), FALSE, nullptr);
    AddLine(words.Get(), alarm, std::round((width - alarm.advance) * 0.5f), height * 0.5f);
    pill.danger.Bind(pill.danger_effect[0].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    pill.danger.Bind(pill.danger_effect[1].Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
    pill.danger.Snap(0.0f);
  }
  ComPtr<IDCompositionVisual> veil = compositor_.CreateSolidVisual(Argb(body.secondary.hover), width, height);
  pill.veil_effect = compositor_.CreateEffectGroup();
  veil->SetEffect(pill.veil_effect.Get());
  face->AddVisual(veil.Get(), FALSE, nullptr);

  pill.alpha.Bind(pill.effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  pill.press.Bind(pill.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleX));
  pill.press.Bind(pill.scale.Get(), SSTK_SETTER(IDCompositionScaleTransform, SetScaleY));
  pill.veil.Bind(pill.veil_effect.Get(), SSTK_SETTER(IDCompositionEffectGroup, SetOpacity));
  pill.alpha.Snap(shown ? 1.0f : 0.0f);
  pill.press.Snap(1.0f);
  pill.veil.Snap(0.0f);

  targets_.push_back(Target{pill.rect, page, Kind::kPill, static_cast<int>(pills_.size()), 0});
  pills_.push_back(std::move(pill));
  return left;
}

void SettingsPanel::AddPath(int page, bool model, float left, float right, float center) {
  const float gap = Px(config::kPillGap);
  float x = AddPill(page, model ? Action::kChangeModel : Action::kChangeGallery, config::kPillChange, nullptr, right, center, true) - gap;
  x = AddPill(page, model ? Action::kOpenModel : Action::kOpenGallery, config::kPillOpen, nullptr, x, center, true) - gap;
  const bool custom = !(model ? settings_.erase_model : settings_.gallery_folder).empty();
  x = AddPill(page, model ? Action::kDefaultModel : Action::kDefaultGallery, config::kPillDefault, nullptr, x, center, custom);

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
    if (target.kind == Kind::kPill && !pills_[target.index].shown) continue;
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
      case Kind::kPill: {
        Pill& pill = pills_[t.index];
        pill.veil.To(device(), now, on ? body.secondary.hover_alpha * (pressed_ == index ? 2.0f : 1.0f) : 0.0f, config::kSetupHover);
        if (!on && pill.confirming) Confirming(pill, false);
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
    case Kind::kPill: {
      Pill& pill = pills_[t.index];
      pill.press.To(device(), now, down ? config::kSetupPressScale : 1.0f, config::kSetupPress);
      const float hover = Body(light_).secondary.hover_alpha;
      pill.veil.To(device(), now, down ? hover * 2.0f : hover_ == target ? hover : 0.0f, config::kSetupHover);
      break;
    }
    case Kind::kSlider:
      sliders_[t.index].grow.To(device(), now, down ? config::kSliderGrowScale : 1.0f, config::kSliderGrow);
      break;
    default:
      break;
  }
}

void SettingsPanel::OnMove(POINT point) {
  if (sliding_) {
    SlideTo(point);
  } else if (pressed_ >= 0) {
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
  if (targets_[target].kind == Kind::kSlider) {
    sliding_ = true;
    SlideTo(point);
  }
  compositor_.Commit();
  return true;
}

void SettingsPanel::OnUp(POINT point) {
  if (pressed_ < 0) return;
  const int target = pressed_;
  pressed_ = -1;
  const Target& t = targets_[target];
  const bool inside = Find(point) == target;
  if (t.kind == Kind::kSlider) {
    sliding_ = false;
    Press(target, false);
    wchar_t text[32];
    swprintf_s(text, L"%g", sliders_[t.index].value);
    if (std::fabs(sliders_[t.index].value - settings_.dwell_seconds) > 1e-9) Save(kKeyDwellSeconds, text);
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
  if (pressed_ < 0) return;
  const int target = pressed_;
  pressed_ = -1;
  Press(target, false);
  if (sliding_) {
    sliding_ = false;
    wchar_t text[32];
    swprintf_s(text, L"%g", sliders_[targets_[target].index].value);
    Save(kKeyDwellSeconds, text);
  }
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
    case Kind::kPill:
      RunAction(pills_[t.index].action);
      break;
    default:
      break;
  }
}

void SettingsPanel::Toggle(Switch& control) {
  control.on = !control.on;
  const std::wstring flag = control.on ? L"1" : L"0";
  switch (control.field) {
    case Field::kCaptureKey: Save(kKeyCaptureKey, flag); break;
    case Field::kEditorKey: Save(kKeyEditorKey, flag); break;
    case Field::kFlash: Save(kKeyCaptureFlash, flag); break;
    case Field::kShowInShots: Save(kKeyCaptureIncludesThumbnails, flag); break;
    case Field::kClipboard: Save(kKeyCopyToClipboard, flag); break;
    case Field::kAutoUpdate:
      // Everyone's setting, which only the service may write.
      if (!AskServiceToSetAutoUpdate(control.on)) {
        control.on = !control.on;
        host_.Note(config::kSetupNoService);
      }
      break;
    default:
      break;
  }
}

void SettingsPanel::Choose(Choice& choice, int option) {
  const TimeBase now = compositor_.Now();
  const bool rightward = option > choice.chosen;
  choice.chosen = option;
  choice.veils[option].To(device(), now, 0.0f, config::kSetupHover);
  choice.pill_left.To(device(), now, choice.lefts[option], rightward ? config::kPillTrailing : config::kPillLeading);
  choice.pill_right.To(device(), now, choice.rights[option], rightward ? config::kPillLeading : config::kPillTrailing);
  switch (choice.field) {
    case Field::kTheme:
      Save(kKeyTheme, ThemeName(static_cast<Theme>(option)));
      host_.Redraw(false);
      break;
    case Field::kBin:
      Save(kKeyDeleteToRecycleBin, option == 0 ? L"1" : L"0");
      break;
    case Field::kEraseOn:
      Save(kKeyEraseOnProcessor, option == 1 ? L"1" : L"0");
      break;
    default:
      break;
  }
}

void SettingsPanel::SlideTo(POINT point) {
  if (pressed_ < 0 || targets_[pressed_].kind != Kind::kSlider) return;
  Slider& slider = sliders_[targets_[pressed_].index];
  const double range = config::kDwellSliderMax - config::kDwellSliderMin;
  const double fraction = std::clamp((point.x - slider.track_left) / std::max(slider.track_span, 1.0f), 0.0f, 1.0f);
  const double value = config::kDwellSliderMin + std::round(fraction * range / config::kDwellSliderStep) * config::kDwellSliderStep;
  if (std::fabs(value - slider.value) < 1e-9) return;
  slider.value = value;
  const float position = slider.local_left + static_cast<float>((value - config::kDwellSliderMin) / range) * slider.track_span;
  slider.position.To(device(), compositor_.Now(), position, config::kSlider);
  ShowValue(slider);
}

void SettingsPanel::ShowValue(Slider& slider) {
  const double steps = (slider.value - config::kDwellSliderMin) / config::kDwellSliderStep;
  const long step = std::lround(steps);
  if (std::fabs(steps - step) < 1e-6 && step >= 0 && step < static_cast<long>(slider.values.size())) {
    slider.readout->SetContent(slider.values[step].Get());
    slider.readout->SetOffsetX(static_cast<float>(slider.value_offsets[step].x));
    slider.readout->SetOffsetY(static_cast<float>(slider.value_offsets[step].y));
  } else {
    slider.readout->SetContent(slider.odd_value.Get());
    slider.readout->SetOffsetX(static_cast<float>(slider.odd_offset.x));
    slider.readout->SetOffsetY(static_cast<float>(slider.odd_offset.y));
  }
}

SettingsPanel::Pill* SettingsPanel::FindPill(Action action) {
  for (Pill& pill : pills_) {
    if (pill.action == action) return &pill;
  }
  return nullptr;
}

void SettingsPanel::ShowPill(Pill& pill, bool shown) {
  if (pill.shown == shown) return;
  pill.shown = shown;
  pill.alpha.To(device(), compositor_.Now(), shown ? 1.0f : 0.0f, config::kSetupFade);
}

void SettingsPanel::Confirming(Pill& pill, bool on) {
  pill.confirming = on;
  pill.danger.To(device(), compositor_.Now(), on ? 1.0f : 0.0f, config::kSetupFade);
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
      Pill* pill = FindPill(Action::kReset);
      if (pill != nullptr && !pill->confirming) {
        Confirming(*pill, true);
        return;
      }
      if (pill != nullptr) Confirming(*pill, false);
      ResetUserSettings();
      ReloadSettings();
      settings_ = CurrentSettings();
      AnnounceSettingsChanged();
      host_.Redraw(true);
      return;
    }
  }
  for (PathRow& row : paths_) ShowPath(row, true);
  if (Pill* pill = FindPill(Action::kDefaultGallery)) ShowPill(*pill, !settings_.gallery_folder.empty());
  if (Pill* pill = FindPill(Action::kDefaultModel)) ShowPill(*pill, !settings_.erase_model.empty());
}

void SettingsPanel::Save(const wchar_t* key, const std::wstring& value) {
  if (!SaveUserSetting(key, value)) return;
  ReloadSettings();
  settings_ = CurrentSettings();
  AnnounceSettingsChanged();
}

}  // namespace sstk
