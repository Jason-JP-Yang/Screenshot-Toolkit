// Settings, as the About window opens into it: five sections down the left, and the chosen one's page. A page's title
// stands in the band along the top; below it the page scrolls, its rows on cards under subheadings. Each row has a
// title, most a few grey lines saying what it does, and at its right a switch, a choice, buttons, or a hotkey's keys.
// The markup tools' rows also carry a grip to drag them into another order by. Every choice is saved to this user's
// settings.ini the moment it is made, and the application running in this session takes it up at once. The window
// around it keeps the heading, the frame, and two rows' titles and buttons of its own on General: the update line with
// Check for Updates, and the running line with Quit or Quick Restart. Its text can be selected with the pointer and
// copied, and is read out to a screen reader.
#pragma once

#include "sstk/base/settings.h"
#include "sstk/graphics/compositor.h"
#include "sstk/setup/access.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sstk {

class SettingsPanel {
 public:
  // Where the window puts its own lines and buttons.
  enum class Place { kUpdateLine, kUpdateButton, kStatusLine, kStatusButton };

  class Host {
   public:
    virtual HWND owner() const = 0;
    // Draw the window again, as for a theme chosen; `always` also when the theme stays, as after a reset.
    virtual void Redraw(bool always) = 0;
    // Show a few words on the update line.
    virtual void Note(const wchar_t* text) = 0;
    // What one of the window's lines says, and the visual it is drawn in, which a selection's mark goes under.
    virtual std::wstring PlaceText(Place place) const = 0;
    virtual IDCompositionVisual* PlaceInk(Place place) const = 0;

   protected:
    ~Host() = default;
  };

  // While a hotkey waits for new keys, every key pressed comes to the owner window as this, for OnRecordKey, and goes no
  // further.
  static constexpr UINT kMsgRecordKey = WM_APP + 72;
  static constexpr int kExtensionsPage = 4;

  SettingsPanel(Compositor& compositor, Host& host);
  ~SettingsPanel();
  SettingsPanel(const SettingsPanel&) = delete;
  SettingsPanel& operator=(const SettingsPanel&) = delete;

  // Lays everything out afresh for a client area of `size` pixels, under `parent`, from the settings as they are now.
  // The page shown, and how far each page is scrolled, stay. Hidden, it waits for Arrive. Live, as the window's edge is
  // dragged, only the page shown is laid out, from text and pictures drawn before, and a Build that is not live then
  // lays out the rest and lets go of what is no longer shown.
  void Build(IDCompositionVisual* parent, SIZE size, float scale, bool light, bool shown, bool live);
  bool BuiltFor(SIZE size, float scale, bool light) const;
  // The sections and page rise in, one after another.
  void Arrive(const TimeBase& now);
  // The page shown once it is first built.
  void StartAt(int page) { page_ = page; }
  // Where the AI eraser extension stands, read again on the window's timer: its page follows a download, and is laid out
  // again when what it offers changes.
  void Poll();

  // A place's rect is in the page's content, which scrolls: ToContent turns a client point into it, and a point outside
  // the page's view far away. A line's rect is its row's title, its text going at the row's left inset, its capitals
  // centered.
  IDCompositionVisual* PlaceParent(Place place) const;
  RECT PlaceRect(Place place) const;
  bool PlaceShown(Place place) const;
  POINT ToContent(POINT point) const;

  // Input, in client pixels. Down and Key return true when they were taken; a press taken holds the pointer until Up.
  void OnMove(POINT point);
  void OnLeave();
  bool OnDown(POINT point);
  void OnUp(POINT point);
  void OnCancel();
  bool OnKey(WPARAM key);
  void OnWheel(POINT point, int delta);
  void OnRecordKey(WPARAM key, LPARAM state);
  // A hotkey waiting for keys stops waiting, as when the window loses the keyboard.
  void StopRecording();

  // Text under the point that a press would start selecting, or a selection being drawn out.
  bool OverText(POINT point) const;
  bool Selecting() const { return selecting_; }
  // One of the window's lines says something else.
  void TextChanged();
  // The sections and the page's text, as a screen reader is to find them.
  std::vector<ReadableText> Readable() const;

 private:
  enum class Action {
    kOpenGallery, kChangeGallery, kDefaultGallery, kReset, kRestoreHotkeys,
    kUseLocal, kDownload, kPause, kResume, kCancel, kRetry,
    kOpenFolder, kChangeFolder, kDefaultFolder, kLicense,
    kOpenModel, kTransferModel, kDefaultModel, kRemove,
  };
  enum class Kind { kSection, kSwitch, kChoice, kButton, kHotkey, kTool };

  // What the extension's first row offers. Each stage has its own buttons, so a new one lays the page out again.
  enum class Stage {
    kAbsent,           // Use local files, Download
    kRuntimeMissing,   // Use local files, Download missing
    kModelMissing,     // Use local files, Download missing
    kNewer,            // Use local files, Update
    kDownloading,      // Pause, and the bar
    kWorking,          // Cancel, and the bar: the runtime alone, or a Transfer
    kPaused,           // Cancel, Resume
    kWaiting,          // Cancel, Retry
    kChecking,         // The bar
    kReady,
  };
  struct Look {
    Stage stage = Stage::kAbsent;
    bool setup = true;       // Rows for getting the model, rather than for using it.
    std::wstring text;       // The first row's.
    float progress = -1.0f;  // Of the bar, where there is one.
  };
  // The model in use, read as far as its header once for each path, size, and time.
  struct ModelFacts {
    std::wstring key;
    std::wstring name;
    bool good = false;
    bool pinned = false;
  };

  // A line of text or a picture as uploaded, with a line's metrics as its TextLine had them and where its carets fall.
  struct Drawn {
    ComPtr<IDCompositionSurface> surface;
    int width = 0;
    int height = 0;
    float baseline = 0.0f;
    float cap_height = 0.0f;
    float origin = 0.0f;
    float advance = 0.0f;
    std::vector<float> carets;
    bool used = false;  // By the Build under way, or since the last.
  };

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

  // A line of text that can be selected, copied, and read out.
  struct Run {
    std::wstring text;
    std::wstring whole;                  // All of it, when what shows is cut short.
    ComPtr<IDCompositionVisual> parent;  // What it is drawn in, and a mark on it goes in,
    ComPtr<IDCompositionVisual> ink;     // under this.
    float left = 0.0f;                   // Where its pen starts, and its line's top and bottom, in the parent.
    float top = 0.0f;
    float bottom = 0.0f;
    std::vector<float> carets;           // From the pen's start, before each character and after the last.
    int tool = -1;                       // A markup tool's row, which moves: the parent is that row.
    bool fixed = false;                  // In the band, which doesn't scroll.
    bool joins = false;                  // It goes on from the one before, as a line wrapped onto the next does.
    int heading = 0;
  };
  // A place in the page's text: a run, and a caret in it.
  struct Spot {
    int run = 0;
    int at = 0;
  };

  struct Page {
    ComPtr<IDCompositionVisual> root;  // Fades and rises, with the title.
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha;
    AnimFloat rise;
    ComPtr<IDCompositionVisual> content;  // Scrolls, under the band.
    AnimFloat offset;                     // Minus how far it is scrolled.
    float reach = 0.0f;                   // How far it can be.
    ComPtr<IDCompositionEffectGroup> fade_effect;  // Over the top of the content, once it is scrolled.
    AnimFloat fade;
    ComPtr<IDCompositionVisual> thumb;
    AnimFloat thumb_top;
    float thumb_top_least = 0.0f;
    float thumb_room = 0.0f;
    std::vector<Run> runs;  // The title, subheadings, and rows' titles.
  };

  // A choice's options: how each is shown, how settings.ini spells it, and which is chosen.
  struct Options {
    std::vector<std::wstring> labels;
    std::vector<std::wstring> values;
    int chosen = 0;
  };

  struct Switch {
    const wchar_t* key = nullptr;
    int tool = -1;  // A markup tool's, which has no key of its own.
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
    std::vector<RECT> cells;   // and each option in the page's content.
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
    float hover_alpha = 0.0f;
    ComPtr<IDCompositionVisual> root;
    ComPtr<IDCompositionEffectGroup> effect;
    AnimFloat alpha;
    ComPtr<IDCompositionScaleTransform> scale;
    AnimFloat press;
    ComPtr<IDCompositionEffectGroup> veil_effect;
    AnimFloat veil;
    ComPtr<IDCompositionEffectGroup> confirm_effect;  // The face and label that ask for a second press.
    AnimFloat confirm;
  };

  // What a row says it does. It may change with the setting, a hotkey, or a path, and then cross-fades.
  struct Note {
    int page = 0;
    float left = 0.0f;
    float center = 0.0f;  // Of the first line's capitals.
    float width = 0.0f;
    int lines = 0;        // The room it has.
    bool path = false;    // One line, cut short in the middle where too long, and what follows a \n on the next.
    std::function<std::wstring()> text;
    std::wstring shown;
    Fader fader;
    std::vector<Run> runs;
  };

  struct HotkeyField {
    int which = 0;  // A config::Hotkey, or kPrintScreenField and kWinShiftSField, which only show their keys.
    RECT rect{};
    std::wstring shown;  // What it shows: its chord, or the prompt.
    ComPtr<IDCompositionVisual> root;
    Fader face;
    ComPtr<IDCompositionEffectGroup> ring_effect;  // Around it while it waits for keys.
    AnimFloat ring;
    ComPtr<IDCompositionEffectGroup> veil_effect;
    AnimFloat veil;
  };

  struct ToolRow {
    int tool = 0;
    ComPtr<IDCompositionVisual> root;
    AnimFloat top;  // In the page's content.
    ComPtr<IDCompositionEffectGroup> line_effect;  // The hairline under it, but under the last.
    AnimFloat line;
    ComPtr<IDCompositionEffectGroup> lift_effect;  // A veil while it is carried.
    AnimFloat lift;
    int switch_target = -1;
    int row_target = -1;
    std::vector<Run> runs;
  };

  struct Target {
    RECT rect;
    int page;  // -1 for a section, which is always there; otherwise in that page's content.
    Kind kind;
    int index;
    int option;
  };

  struct PlaceSpot {
    int page = 0;
    RECT rect{};
  };

  // A row on a card: its title, what it says it does, and its control, `control` wide at the right, which `place` adds
  // in the row it is given. A row without a title is one of the window's.
  struct Row {
    const wchar_t* title = nullptr;
    std::function<std::wstring()> text;
    std::vector<std::wstring> variants;  // Everything the text may say, for the room it keeps. Empty: what it says now.
    bool path = false;
    float control = 0.0f;
    std::function<void(const RECT& row)> place;
    int line_place = -1;  // The window's Place for its title, if it is one of its rows.
  };

  static constexpr int kPrintScreenField = -1;
  static constexpr int kWinShiftSField = -2;

  float Px(float dip) const;
  // Drawn once and kept until a Build no longer uses it.
  const Drawn& Text(const std::wstring& text, float dip, uint32_t color, bool label) const;
  const Drawn& Picture(const std::wstring& key, const std::function<Image()>& draw) const;
  ComPtr<IDCompositionVisual> AddImage(IDCompositionVisual* parent, const Image& image, float left, float top);
  ComPtr<IDCompositionVisual> AddDrawn(IDCompositionVisual* parent, const Drawn& drawn, float left, float top);
  ComPtr<IDCompositionVisual> AddLine(IDCompositionVisual* parent, const Drawn& line, float left, float center);
  // A run for text set as AddLine sets it, its line `line` tall.
  Run MakeRun(const std::wstring& text, float dip, uint32_t color, bool label, IDCompositionVisual* parent, IDCompositionVisual* ink,
              float left, float center, float line) const;
  // AddLine, keeping the text as a run in `runs`.
  void AddText(std::vector<Run>& runs, IDCompositionVisual* parent, const std::wstring& text, float dip, uint32_t color, bool label,
               float left, float center, float line, int heading);
  ComPtr<IDCompositionVisual> AddRounded(IDCompositionVisual* parent, uint32_t argb, float left, float top, float width,
                                         float height, float radius);
  std::vector<std::wstring> Wrap(const std::wstring& text, float width) const;
  float ColumnRight() const;
  float ChoiceWidth(const std::vector<std::wstring>& labels) const;

  void BuildSections(IDCompositionVisual* parent);
  void BuildPages(IDCompositionVisual* parent, bool live);
  // A card for rows of these heights, parted by hairlines unless they part themselves. Returns its bottom.
  float AddGroup(IDCompositionVisual* parent, float top, const std::vector<float>& heights, bool parted, bool danger);
  // Lays out a card of rows from `top` in page `page`. Returns its bottom.
  float AddCard(int page, float top, std::vector<Row>& rows, bool danger);
  float AddTools(int page, float top);
  int AddSwitch(IDCompositionVisual* parent, int page, const wchar_t* key, int tool, bool on, float middle, float right, const RECT& target);
  void AddChoice(int page, const wchar_t* key, Options options, float right, float middle);
  // Returns its left edge.
  float AddButton(int page, Action action, const wchar_t* label, const wchar_t* confirm, float right, float middle, bool shown, bool danger);
  void AddPathButtons(int page, bool model, float right, float middle);
  void AddStageButtons(int page, float right, float middle);
  void AddBar(int page, float right, float middle);
  void AddNote(int page, const Row& row, float left, float center, float width, int lines);
  void AddHotkey(int page, int which, float right, float middle);

  int Find(POINT point) const;
  void SetHover(int target);
  void ShowPage(int page, bool animate);
  void ScrollTo(int page, float to, bool animate);
  void Press(int target, bool down);
  void Activate(int target);
  void Toggle(Switch& control);
  void Choose(Choice& choice, int option);
  void ShowButton(Button& button, bool shown);
  void Confirming(Button& button, bool on);
  void ShowNote(Note& note, bool animate);
  void ShowNotes();
  void ShowHotkey(HotkeyField& field, bool animate);
  void StartRecording(int field);
  void Record(config::Chord chord);
  void Unhook();
  void PlaceTools(bool animate);
  void CarryTool(POINT content);
  void SettleTool();
  std::wstring PathText(bool model) const;
  Look Observe();
  const ModelFacts& Facts();
  void ShowLook(bool animate);
  // A few words on the first row in place of what it says, until the stage changes.
  void Notice(const std::wstring& text);
  void UseLocalFiles();
  void Download();
  // Room on the folder's drive for `size` more bytes, a file that large allowed, and leave to write there.
  bool FolderTakes(const std::wstring& folder, uint64_t size);
  void TransferModel();
  void RemoveExtension();
  void RunAction(Action action);
  void Save(const wchar_t* key, const std::wstring& value);
  Button* FindButton(Action action);

  // The page's text in reading order, the band's first.
  const std::vector<Run>& Runs() const;
  float RunTop(const Run& run) const;  // In the client for one in the band, otherwise in the content.
  Spot SpotAt(POINT point) const;
  bool HasSelection() const;
  void Select(Spot anchor, Spot focus);
  void ClearSelection();
  void ShowMarks();
  std::wstring SelectedText() const;
  void Copy() const;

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
  float column_right_ = 0.0f;
  float divider_ = 0.0f;  // The hairline between the sections and the page.
  float page_left_ = 0.0f;
  float page_right_ = 0.0f;
  float button_width_ = 0.0f;
  std::vector<float> scrolls_;
  mutable std::unordered_map<std::wstring, Drawn> drawn_;
  std::unique_ptr<TextMeasurer> measure_;  // In a row's description's face, for Wrap.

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
  ComPtr<IDCompositionEffectGroup> divider_effect_;
  AnimFloat divider_alpha_;
  std::vector<Page> pages_;
  std::vector<Switch> switches_;
  std::vector<Choice> choices_;
  std::vector<Button> buttons_;
  std::vector<Note> notes_;
  std::vector<HotkeyField> hotkeys_;
  std::vector<Target> targets_;
  PlaceSpot places_[4];
  int hover_ = -1;
  int pressed_ = -1;
  POINT last_point_{-1, -1};

  // The markup tools: a row each, by tool, and the tools as the list stands, top to bottom.
  std::vector<ToolRow> tools_;
  std::vector<int> tool_list_;
  ComPtr<IDCompositionVisual> tool_holder_;  // Inside the card's edge.
  int tool_page_ = -1;
  float tool_top_ = 0.0f;
  float tool_row_ = 0.0f;
  int carried_ = -1;
  float grab_ = 0.0f;
  float press_y_ = 0.0f;

  // The extension's page, as last laid out and shown.
  Look look_;
  ModelFacts facts_;
  std::wstring notice_;
  Stage notice_stage_ = Stage::kAbsent;
  std::wstring card_text_;  // This PC's, found once.
  int extension_note_ = -1;
  int polled_model_ = -1;  // The model's state at the last Poll.
  ComPtr<IDCompositionRectangleClip> bar_clip_;
  AnimFloat bar_right_;
  float bar_width_ = 0.0f;

  int recording_ = -1;  // The hotkey field waiting for keys.
  bool taken_ = false;  // It was offered a screenshot key.

  // The selection: where it was started and where it reaches, in the runs as collected, which go stale when the page or
  // its text changes; the marks drawn under it, each with its parent.
  mutable std::vector<Run> runs_;
  mutable bool runs_stale_ = true;
  Spot anchor_;
  Spot focus_;
  bool selecting_ = false;
  std::vector<std::pair<ComPtr<IDCompositionVisual>, ComPtr<IDCompositionVisual>>> marks_;
};

}  // namespace sstk
