// Settings, as the About window opens into it: the sections down the left, and the chosen one's page of rows on cards.
// Every row is set with a switch, a choice, or buttons, all buttons one size. Every choice is saved to this user's
// settings.ini the moment it is made, and the application running in this session takes it up at once. The window
// around it keeps the heading, the frame, and two rows' worth of its own: the update line and button on Updates, and the
// running line and Quit or Quick Restart on General.
#pragma once

#include "sstk/base/settings.h"
#include "sstk/graphics/compositor.h"

#include <string>
#include <vector>

namespace sstk {

class SettingsPanel {
 public:
  class Host {
   public:
    virtual HWND owner() const = 0;
    // Draw the window again, as for a theme chosen; `always` also when the theme stays, as after a reset.
    virtual void Redraw(bool always) = 0;
    // Show a few words on the update line.
    virtual void Note(const wchar_t* text) = 0;

   protected:
    ~Host() = default;
  };

  // Where the window puts its own lines and buttons.
  enum class Place { kUpdateLine, kUpdateButton, kStatusLine, kStatusButton };

  SettingsPanel(Compositor& compositor, Host& host);
  ~SettingsPanel();
  SettingsPanel(const SettingsPanel&) = delete;
  SettingsPanel& operator=(const SettingsPanel&) = delete;

  // Lays everything out afresh for a client area of `size` pixels, under `parent`, from the settings as they are now.
  // The page shown stays. Hidden, it waits for Arrive.
  void Build(IDCompositionVisual* parent, SIZE size, float scale, bool light, bool shown);
  bool BuiltFor(SIZE size, float scale, bool light) const;
  // The sections and page rise in, one after another.
  void Arrive(const TimeBase& now);

  // In client coordinates. A line's rect is its row; its text goes at the row's left inset, its capitals centered.
  IDCompositionVisual* PlaceParent(Place place) const;
  RECT PlaceRect(Place place) const;
  bool PlaceShown(Place place) const;

  // Input, in client pixels. Down and Key return true when they were taken; a press taken holds the pointer until Up.
  void OnMove(POINT point);
  void OnLeave();
  bool OnDown(POINT point);
  void OnUp(POINT point);
  void OnCancel();
  bool OnKey(WPARAM key);

 private:
  enum class Action { kOpenGallery, kChangeGallery, kDefaultGallery, kOpenModel, kChangeModel, kDefaultModel, kReset };
  enum class Kind { kSection, kSwitch, kChoice, kButton };

  struct Fader {
    ComPtr<IDCompositionVisual> visual[2];
    ComPtr<IDCompositionEffectGroup> effect[2];
    AnimFloat alpha[2];
    int active = 0;
  };

  struct Section {
    RECT rect{};
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha;
    AnimFloat rise;
    ComPtr<IDCompositionEffectGroup> veil_effect;
    AnimFloat veil;
  };

  struct Page {
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha;
    AnimFloat rise;
  };

  // A choice's options: how each is shown, how settings.ini spells it, and which is chosen.
  struct Options {
    std::vector<std::wstring> labels;
    std::vector<std::wstring> values;
    int chosen = 0;
  };

  struct Switch {
    const wchar_t* key = nullptr;
    bool on = false;
    float rest_left[2] = {};
    float rest_right[2] = {};
    float stretch = 0.0f;
    ComPtr<IDCompositionRectangleClip> knob_clip;
    ComPtr<IDCompositionEffectGroup> on_effect[2];
    AnimFloat on_alpha;
    AnimFloat left;
    AnimFloat right;
  };

  struct Choice {
    const wchar_t* key = nullptr;
    std::vector<std::wstring> values;
    int chosen = 0;
    std::vector<float> lefts;  // Of each option's pill, in the choice's own coordinates,
    std::vector<float> rights;
    std::vector<RECT> cells;   // and each option in client coordinates.
    ComPtr<IDCompositionRectangleClip> pill_clip;
    AnimFloat pill_left;
    AnimFloat pill_right;
    std::vector<ComPtr<IDCompositionEffectGroup>> veil_effects;
    std::vector<AnimFloat> veils;
  };

  struct Button {
    Action action;
    RECT rect{};
    bool shown = true;
    bool confirming = false;
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha;
    ComPtr<IDCompositionScaleTransform> scale;
    AnimFloat press;
    ComPtr<IDCompositionEffectGroup> veil_effect;
    AnimFloat veil;
    ComPtr<IDCompositionEffectGroup> danger_effect[2];  // The face and the label that ask for a second press.
    AnimFloat danger;
  };

  struct PathRow {
    bool model = false;
    float text_left = 0.0f;
    float text_right = 0.0f;
    float center = 0.0f;
    Fader text;
  };

  struct Target {
    RECT rect;
    int page;  // -1 for a section, which is always there.
    Kind kind;
    int index;
    int option;
  };

  struct PlaceSpot {
    int page = 0;
    RECT rect{};
  };

  float Px(float dip) const;
  TextLine Text(const std::wstring& text, float dip, uint32_t color, bool label) const;
  ComPtr<IDCompositionVisual> AddImage(IDCompositionVisual* parent, const Image& image, float left, float top);
  ComPtr<IDCompositionVisual> AddLine(IDCompositionVisual* parent, const TextLine& line, float left, float center);
  ComPtr<IDCompositionVisual> AddRounded(IDCompositionVisual* parent, uint32_t argb, float left, float top, float width,
                                         float height, float radius);

  void BuildSections(IDCompositionVisual* parent);
  void BuildPages(IDCompositionVisual* parent);
  // A card for `rows` rows, parted by hairlines. Returns its bottom.
  float AddGroup(IDCompositionVisual* page, float top, int rows, float left, float right);
  // Returns where the label ends.
  float AddLabel(IDCompositionVisual* page, const wchar_t* text, float left, float center);
  void AddSwitch(int page, const wchar_t* key, bool on, const RECT& row, float right);
  void AddChoice(int page, const wchar_t* key, Options options, float right, float center);
  // Returns its left edge.
  float AddButton(int page, Action action, const wchar_t* label, const wchar_t* confirm, float right, float center, bool shown);
  void AddPath(int page, bool model, float left, float right, float center);

  int Find(POINT point) const;
  void SetHover(int target);
  void ShowPage(int page, bool animate);
  void Press(int target, bool down);
  void Activate(int target);
  void Toggle(Switch& control);
  void Choose(Choice& choice, int option);
  void ShowButton(Button& button, bool shown);
  void Confirming(Button& button, bool on);
  void ShowPath(PathRow& row, bool animate);
  std::wstring PathText(bool model) const;
  void RunAction(Action action);
  void Save(const wchar_t* key, const std::wstring& value);
  Button* FindButton(Action action);

  Compositor& compositor_;
  Host& host_;
  IDCompositionDevice* device() const { return compositor_.device(); }

  SIZE size_{};
  float scale_ = 1.0f;
  bool light_ = false;
  bool built_ = false;
  Settings settings_{};
  int page_ = 0;
  int page_count_ = 0;
  float page_left_ = 0.0f;
  float page_right_ = 0.0f;
  float button_width_ = 0.0f;

  ComPtr<IDCompositionVisual> parent_;
  ComPtr<IDCompositionVisual> root_;
  std::vector<Section> sections_;
  ComPtr<IDCompositionVisual> chosen_;
  ComPtr<IDCompositionRectangleClip> chosen_clip_;
  ComPtr<IDCompositionEffectGroup> chosen_effect_;
  AnimFloat chosen_top_;
  AnimFloat chosen_bottom_;
  AnimFloat chosen_alpha_;
  AnimFloat chosen_rise_;
  std::vector<Page> pages_;
  std::vector<Switch> switches_;
  std::vector<Choice> choices_;
  std::vector<Button> buttons_;
  std::vector<PathRow> paths_;
  std::vector<Target> targets_;
  PlaceSpot places_[4];
  int hover_ = -1;
  int pressed_ = -1;
};

}  // namespace sstk
