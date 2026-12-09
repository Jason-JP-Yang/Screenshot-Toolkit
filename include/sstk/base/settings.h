// Runtime settings. The headers in include/sstk/config/ hold the defaults. Two files override them, key by key:
//   %ProgramData%\Screenshot Toolkit\settings.ini   for everyone on the PC, written by setup, edited by administrators
//   %LOCALAPPDATA%\Screenshot Toolkit\settings.ini  each user's own choices from the Settings window, which win
// AutoUpdate is read from the first alone, since the service acts on it for everyone. Neither file is touched by an
// update, and a key a file lacks keeps its default, so settings added later need no migration.
#pragma once

#include <string>

namespace sstk {

enum class Theme { kSystem, kLight, kDark };

struct Settings {
  std::wstring gallery_folder;  // Empty for Pictures\Screenshots.
  double dwell_seconds;
  bool capture_includes_thumbnails;
  bool delete_to_recycle_bin;
  bool auto_update;
  std::wstring erase_model;  // Empty for models\ beside the program.
  bool capture_key;          // PrintScreen takes a screenshot.
  bool editor_key;           // Win+Shift+S opens one in the editing panel.
  bool capture_flash;
  bool copy_to_clipboard;
  bool erase_on_processor;   // The AI eraser runs on the processor even where there is a graphics card.
  Theme theme;
};

// The keys, as both files spell them.
inline constexpr wchar_t kKeyGalleryFolder[] = L"GalleryFolder";
inline constexpr wchar_t kKeyDwellSeconds[] = L"DwellSeconds";
inline constexpr wchar_t kKeyCaptureIncludesThumbnails[] = L"CaptureIncludesThumbnails";
inline constexpr wchar_t kKeyDeleteToRecycleBin[] = L"DeleteToRecycleBin";
inline constexpr wchar_t kKeyAutoUpdate[] = L"AutoUpdate";
inline constexpr wchar_t kKeyEraseModel[] = L"EraseModel";
inline constexpr wchar_t kKeyCaptureKey[] = L"CaptureKey";
inline constexpr wchar_t kKeyEditorKey[] = L"EditorKey";
inline constexpr wchar_t kKeyCaptureFlash[] = L"CaptureFlash";
inline constexpr wchar_t kKeyCopyToClipboard[] = L"CopyToClipboard";
inline constexpr wchar_t kKeyEraseOnProcessor[] = L"EraseOnProcessor";
inline constexpr wchar_t kKeyTheme[] = L"Theme";

inline constexpr double kMinimumDwell = 0.5;
inline constexpr double kMaximumDwell = 120.0;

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
const wchar_t* ThemeName(Theme theme);  // As the files spell it.

}  // namespace sstk
