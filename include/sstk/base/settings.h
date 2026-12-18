// Runtime settings. The headers in include/sstk/config/ hold the defaults. Two files override them, key by key:
//   %ProgramData%\Screenshot Toolkit\settings.ini   for everyone on the PC, written by setup, edited by administrators
//   %LOCALAPPDATA%\Screenshot Toolkit\settings.ini  each user's own choices from the Settings window, which win
// AutoUpdate is read from the first alone, since the service acts on it for everyone. Neither file is touched by an
// update, and a key a file lacks keeps its default, so settings added later need no migration.
#pragma once

#include "sstk/base/platform.h"
#include "sstk/config/core.h"
#include "sstk/config/hooks.h"

#include <array>
#include <string>
#include <vector>

namespace sstk {

enum class Theme { kSystem, kLight, kDark };

struct Settings {
  Theme theme = Theme::kSystem;
  config::KeyAction print_screen = config::kPrintScreenAction;
  config::KeyAction win_shift_s = config::kWinShiftSAction;
  double capture_delay = config::kCaptureDelay;
  config::FlashStrength flash = config::kFlash;
  bool capture_pointer = config::kCapturePointer;
  bool capture_includes_thumbnails = config::kCaptureIncludesThumbnails;
  bool offer_no_taskbar = config::kOfferNoTaskbar;
  config::CardSize card_size = config::kCardSize;
  double dwell_seconds = config::kDwellSeconds;
  config::ClickAction thumbnail_click = config::kThumbnailClick;
  bool offer_scrolling = config::kOfferScrolling;
  double scroll_start_seconds = config::kScrollStartSeconds;
  double scroll_idle_seconds = config::kScrollIdleSeconds;
  int scroll_max_height = config::kScrollMaxHeight;
  std::wstring gallery_folder;  // Empty for Pictures\Screenshots.
  config::FileFormat file_format = config::kFileFormat;
  config::FileNaming file_naming = config::kFileNaming;
  bool copy_to_clipboard = config::kCopyToClipboard;
  bool delete_to_recycle_bin = config::kDeleteToRecycleBin;
  std::array<int, config::kMarkupTools> tool_order = config::kToolOrder;
  std::array<bool, config::kMarkupTools> tools_shown = config::kToolsShown;
  bool erase_on_processor = config::kEraseOnProcessor;  // The AI eraser runs on the processor even where there is a graphics card.
  std::wstring erase_model;                              // Empty for the downloaded model in its default folder.
  std::array<config::Chord, config::kHotkeyCount> hotkeys = config::kHotkeys;
  bool auto_update = config::kAutoUpdate;

  const config::Chord& hotkey(config::Hotkey which) const { return hotkeys[static_cast<size_t>(which)]; }
};

// The keys, as both files spell them.
inline constexpr wchar_t kKeyTheme[] = L"Theme";
inline constexpr wchar_t kKeyPrintScreen[] = L"PrintScreen";
inline constexpr wchar_t kKeyWinShiftS[] = L"WinShiftS";
inline constexpr wchar_t kKeyCaptureDelay[] = L"CaptureDelay";
inline constexpr wchar_t kKeyCaptureFlash[] = L"CaptureFlash";
inline constexpr wchar_t kKeyCapturePointer[] = L"CapturePointer";
inline constexpr wchar_t kKeyCaptureIncludesThumbnails[] = L"CaptureIncludesThumbnails";
inline constexpr wchar_t kKeyOfferNoTaskbar[] = L"OfferNoTaskbar";
inline constexpr wchar_t kKeyThumbnailSize[] = L"ThumbnailSize";
inline constexpr wchar_t kKeyDwellSeconds[] = L"DwellSeconds";
inline constexpr wchar_t kKeyThumbnailClick[] = L"ThumbnailClick";
inline constexpr wchar_t kKeyOfferScrolling[] = L"OfferScrolling";
inline constexpr wchar_t kKeyScrollStartSeconds[] = L"ScrollStartSeconds";
inline constexpr wchar_t kKeyScrollIdleSeconds[] = L"ScrollIdleSeconds";
inline constexpr wchar_t kKeyScrollMaxHeight[] = L"ScrollMaxHeight";
inline constexpr wchar_t kKeyGalleryFolder[] = L"GalleryFolder";
inline constexpr wchar_t kKeyFileFormat[] = L"FileFormat";
inline constexpr wchar_t kKeyFileName[] = L"FileName";
inline constexpr wchar_t kKeyCopyToClipboard[] = L"CopyToClipboard";
inline constexpr wchar_t kKeyDeleteToRecycleBin[] = L"DeleteToRecycleBin";
inline constexpr wchar_t kKeyToolOrder[] = L"ToolOrder";
inline constexpr wchar_t kKeyHiddenTools[] = L"HiddenTools";
inline constexpr wchar_t kKeyEraseOnProcessor[] = L"EraseOnProcessor";
inline constexpr wchar_t kKeyEraseModel[] = L"EraseModel";
inline constexpr wchar_t kKeyAutoUpdate[] = L"AutoUpdate";
// Each hotkey's, in the order of config::Hotkey.
inline constexpr const wchar_t* kHotkeyKeys[] = {L"PreviousPartKey", L"NextPartKey", L"ScrollingKey", L"CancelDragKey",
                                                 L"DoneKey",         L"BackKey",     L"UndoKey",      L"RedoKey",
                                                 L"ZoomInKey",       L"ZoomOutKey",  L"FitKey",       L"DeleteKey",
                                                 L"PanKey"};

// The words both files spell a choice with, in the order of its options.
inline constexpr const wchar_t* kThemeWords[] = {L"System", L"Light", L"Dark"};
inline constexpr const wchar_t* kKeyActionWords[] = {L"Quick", L"Editor", L"Off"};
inline constexpr const wchar_t* kFlashWords[] = {L"Off", L"Soft", L"Normal", L"Bright"};
inline constexpr const wchar_t* kCardSizeWords[] = {L"Small", L"Medium", L"Large"};
inline constexpr const wchar_t* kClickWords[] = {L"Editor", L"Viewer"};
inline constexpr const wchar_t* kFileFormatWords[] = {L"PNG", L"JPEG"};
inline constexpr const wchar_t* kFileNameWords[] = {L"Screenshot", L"Date", L"Compact"};
// The markup tools, as ToolOrder and HiddenTools list them, comma between.
inline constexpr const wchar_t* kToolWords[] = {L"Pen",    L"Monoline",  L"Highlighter", L"Pencil", L"Crayon",
                                                L"Brush",  L"Eraser",    L"AIEraser",    L"Lasso",  L"Ruler"};
// HiddenTools with none hidden, which an empty value can't say over everyone's file.
inline constexpr wchar_t kNoToolsWord[] = L"None";

// What a time or height set by hand is held to.
inline constexpr double kMaximumCaptureDelay = 60.0;
inline constexpr double kMinimumDwell = 0.5;
inline constexpr double kMaximumDwell = 120.0;
inline constexpr double kMinimumScrollSeconds = 1.0;
inline constexpr double kMaximumScrollSeconds = 60.0;
inline constexpr int kMinimumScrollHeight = 2000;

// As last read: when the program started, or at the last ReloadSettings. Safe from any thread.
Settings CurrentSettings();
void ReloadSettings();

// Read now.
Settings ReadSettings();

std::wstring SettingsPath();      // Everyone's.
std::wstring UserSettingsPath();  // This user's.

// What setup writes when there is no file for everyone yet: every setting at its default, each with a note.
std::wstring DefaultSettingsText();

// Records one of this user's choices, or with an empty value takes it back to everyone's. False when it could not.
bool SaveUserSetting(const wchar_t* key, const std::wstring& value);
// Takes back all of this user's choices.
bool ResetUserSettings();
// Sets AutoUpdate for everyone. Needs administrator rights or SYSTEM, as the service has.
bool SaveMachineAutoUpdate(bool on);

// Asks the application in this session to read the settings again.
void AnnounceSettingsChanged();

// Whether windows are drawn light: the theme chosen, or for kSystem the Windows app theme.
bool UseLightTheme(Theme theme);

// The name of a screenshot's file taken at `time`, without its folder or extension, and the extension it is saved with.
std::wstring ShotFileName(const SYSTEMTIME& time, config::FileNaming naming);
const wchar_t* ShotFileExtension(config::FileFormat format);

// A chord as settings.ini spells it, modifiers first: "Win+Shift+Left". Parsing takes any case, and false leaves
// `chord` alone.
std::wstring ChordText(const config::Chord& chord);
bool ParseChord(const std::wstring& text, config::Chord* chord);
// What each of a chord's keycaps shows, modifiers first. Win and Enter are named so, to be drawn as their symbols.
std::vector<std::wstring> ChordKeyNames(const config::Chord& chord);
// Whether a key only modifies others, which no chord ends with.
bool IsModifierKey(DWORD virtual_key);

// The markup tools in order, and the hidden ones, as ToolOrder and HiddenTools spell them.
std::wstring ToolOrderText(const std::array<int, config::kMarkupTools>& order);
std::wstring HiddenToolsText(const std::array<bool, config::kMarkupTools>& shown);

}  // namespace sstk
