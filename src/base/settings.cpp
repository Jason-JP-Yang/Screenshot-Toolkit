#include "sstk/base/settings.h"

#include "sstk/base/product.h"
#include "sstk/config/core.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace sstk {

namespace {

constexpr wchar_t kSection[] = L"General";
constexpr wchar_t kAbsent[] = L"\x1";
constexpr wchar_t kUserFileText[] =
    L"; Your own Screenshot Toolkit settings, as chosen in its Settings window. Each line here takes the place of the\r\n"
    L"; same line in %ProgramData%\\Screenshot Toolkit\\settings.ini, which holds everyone's.\r\n\r\n[General]\r\n";

struct Shared {
  SRWLOCK lock = SRWLOCK_INIT;
  Settings value{};
  bool loaded = false;
};

Shared& State() {
  static Shared shared;
  return shared;
}

std::wstring Environment(const wchar_t* name) {
  wchar_t value[MAX_PATH];
  const DWORD length = GetEnvironmentVariableW(name, value, MAX_PATH);
  return length > 0 && length < MAX_PATH ? std::wstring(value) : std::wstring();
}

bool Exists(const std::wstring& path) { return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool IsAbsolute(const std::wstring& path) {
  return (path.size() > 2 && path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) || path.rfind(L"\\\\", 0) == 0;
}

// A key's value in one file, trimmed of spaces and quotes. False when the file does not have the key.
bool ReadValue(const std::wstring& path, const wchar_t* key, std::wstring* value) {
  wchar_t buffer[2048];
  GetPrivateProfileStringW(kSection, key, kAbsent, buffer, ARRAYSIZE(buffer), path.c_str());
  if (wcscmp(buffer, kAbsent) == 0) return false;
  const std::wstring text = buffer;
  const size_t first = text.find_first_not_of(L" \t\"");
  const size_t last = text.find_last_not_of(L" \t\"");
  *value = first == std::wstring::npos ? std::wstring() : text.substr(first, last - first + 1);
  return true;
}

// The user's file over everyone's.
class Layers {
 public:
  Layers() : machine_(SettingsPath()), user_(UserSettingsPath()), has_machine_(Exists(machine_)), has_user_(Exists(user_)) {}

  bool Find(const wchar_t* key, std::wstring* value, bool machine_only = false) const {
    if (!machine_only && has_user_ && ReadValue(user_, key, value)) return true;
    return has_machine_ && ReadValue(machine_, key, value);
  }

  // A blank line counts as left out, except for a path, where it means the default.
  bool Flag(const wchar_t* key, bool fallback, bool machine_only = false) const {
    std::wstring text;
    if (!Find(key, &text, machine_only) || text.empty()) return fallback;
    if (_wcsicmp(text.c_str(), L"true") == 0 || _wcsicmp(text.c_str(), L"on") == 0) return true;
    if (_wcsicmp(text.c_str(), L"false") == 0 || _wcsicmp(text.c_str(), L"off") == 0) return false;
    return _wtoi(text.c_str()) != 0;
  }

  std::wstring Path(const wchar_t* key) const {
    std::wstring text;
    if (!Find(key, &text) || text.empty()) return {};
    wchar_t expanded[2048];
    const DWORD length = ExpandEnvironmentStringsW(text.c_str(), expanded, ARRAYSIZE(expanded));
    return length > 0 && length <= ARRAYSIZE(expanded) && IsAbsolute(expanded) ? std::wstring(expanded) : std::wstring();
  }

 private:
  std::wstring machine_;
  std::wstring user_;
  bool has_machine_;
  bool has_user_;
};

// A new file starts with a byte order mark, so that the profile functions keep it in UTF-16 and any path fits.
bool EnsureFile(const std::wstring& path, const std::wstring& text) {
  if (Exists(path)) return true;
  CreateDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr);
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_EXISTS;
  const std::wstring content = L"\xFEFF" + text;
  DWORD written = 0;
  const BOOL ok = WriteFile(file, content.data(), static_cast<DWORD>(content.size() * sizeof(wchar_t)), &written, nullptr);
  CloseHandle(file);
  return ok && written == content.size() * sizeof(wchar_t);
}

}  // namespace

Settings ReadSettings() {
  Settings settings{L"",
                    config::kDwellSeconds,
                    config::kCaptureIncludesThumbnails,
                    config::kDeleteToRecycleBin,
                    config::kAutoUpdate,
                    L"",
                    config::kCaptureKey,
                    config::kEditorKey,
                    config::kCaptureFlash,
                    config::kCopyToClipboard,
                    config::kEraseOnProcessor,
                    Theme::kSystem};
  const Layers layers;
  settings.gallery_folder = layers.Path(kKeyGalleryFolder);
  std::wstring dwell;
  if (layers.Find(kKeyDwellSeconds, &dwell) && !dwell.empty()) {
    wchar_t* end = nullptr;
    const double seconds = std::wcstod(dwell.c_str(), &end);
    if (end != dwell.c_str() && std::isfinite(seconds)) settings.dwell_seconds = std::clamp(seconds, kMinimumDwell, kMaximumDwell);
  }
  settings.capture_includes_thumbnails = layers.Flag(kKeyCaptureIncludesThumbnails, settings.capture_includes_thumbnails);
  settings.delete_to_recycle_bin = layers.Flag(kKeyDeleteToRecycleBin, settings.delete_to_recycle_bin);
  settings.auto_update = layers.Flag(kKeyAutoUpdate, settings.auto_update, true);
  settings.erase_model = layers.Path(kKeyEraseModel);
  settings.capture_key = layers.Flag(kKeyCaptureKey, settings.capture_key);
  settings.editor_key = layers.Flag(kKeyEditorKey, settings.editor_key);
  settings.capture_flash = layers.Flag(kKeyCaptureFlash, settings.capture_flash);
  settings.copy_to_clipboard = layers.Flag(kKeyCopyToClipboard, settings.copy_to_clipboard);
  settings.erase_on_processor = layers.Flag(kKeyEraseOnProcessor, settings.erase_on_processor);
  std::wstring theme;
  if (layers.Find(kKeyTheme, &theme)) {
    if (_wcsicmp(theme.c_str(), L"Light") == 0) settings.theme = Theme::kLight;
    if (_wcsicmp(theme.c_str(), L"Dark") == 0) settings.theme = Theme::kDark;
  }
  return settings;
}

Settings CurrentSettings() {
  Shared& shared = State();
  AcquireSRWLockShared(&shared.lock);
  const bool loaded = shared.loaded;
  Settings copy = loaded ? shared.value : Settings{};
  ReleaseSRWLockShared(&shared.lock);
  if (loaded) return copy;
  ReloadSettings();
  AcquireSRWLockShared(&shared.lock);
  copy = shared.value;
  ReleaseSRWLockShared(&shared.lock);
  return copy;
}

void ReloadSettings() {
  Settings fresh = ReadSettings();
  Shared& shared = State();
  AcquireSRWLockExclusive(&shared.lock);
  shared.value = std::move(fresh);
  shared.loaded = true;
  ReleaseSRWLockExclusive(&shared.lock);
}

std::wstring SettingsPath() {
  const std::wstring directory = DataDirectory();
  return directory.empty() ? directory : directory + L"\\settings.ini";
}

std::wstring UserSettingsPath() {
  const std::wstring folder = Environment(L"LOCALAPPDATA");
  return folder.empty() ? folder : folder + L"\\" + kProductName + L"\\settings.ini";
}

bool SaveUserSetting(const wchar_t* key, const std::wstring& value) {
  const std::wstring path = UserSettingsPath();
  if (path.empty() || !EnsureFile(path, kUserFileText)) return false;
  return WritePrivateProfileStringW(kSection, key, value.empty() ? nullptr : value.c_str(), path.c_str()) != FALSE;
}

bool ResetUserSettings() {
  const std::wstring path = UserSettingsPath();
  return path.empty() || DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool SaveMachineAutoUpdate(bool on) {
  const std::wstring path = SettingsPath();
  if (path.empty() || !EnsureFile(path, DefaultSettingsText())) return false;
  return WritePrivateProfileStringW(kSection, kKeyAutoUpdate, on ? L"1" : L"0", path.c_str()) != FALSE;
}

void AnnounceSettingsChanged() {
  HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, kSettingsEventName);
  if (event == nullptr) return;
  SetEvent(event);
  CloseHandle(event);
}

const wchar_t* ThemeName(Theme theme) {
  switch (theme) {
    case Theme::kLight: return L"Light";
    case Theme::kDark: return L"Dark";
    case Theme::kSystem: break;
  }
  return L"System";
}

bool UseLightTheme(Theme theme) {
  if (theme != Theme::kSystem) return theme == Theme::kLight;
  DWORD value = 1;
  DWORD size = sizeof(value);
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
               RRF_RT_REG_DWORD, nullptr, &value, &size);
  return value != 0;
}

std::wstring DefaultSettingsText() {
  auto flag = [](bool on) { return std::wstring(on ? L"1" : L"0"); };
  wchar_t dwell[32];
  swprintf_s(dwell, L"%g", config::kDwellSeconds);
  std::wstring text;
  text += L"; Screenshot Toolkit settings for everyone on this PC. A line left out keeps its default.\r\n";
  text += L"; Each user's choices in the Settings window are kept in %LOCALAPPDATA%\\Screenshot Toolkit\\settings.ini and\r\n";
  text += L"; take the place of these. After a change here, choose Quit and then Quick Restart under General in Settings.\r\n\r\n";
  text += L"[General]\r\n";
  text += L"; Where screenshots are saved. Empty means Pictures\\Screenshots. Variables such as %USERPROFILE% work.\r\n";
  text += std::wstring(kKeyGalleryFolder) + L"=\r\n";
  text += L"; Seconds a thumbnail stays on screen.\r\n";
  text += std::wstring(kKeyDwellSeconds) + L"=" + dwell + L"\r\n";
  text += L"; 1 lets screenshots show Screenshot Toolkit's own thumbnails, 0 keeps them out.\r\n";
  text += std::wstring(kKeyCaptureIncludesThumbnails) + L"=" + flag(config::kCaptureIncludesThumbnails) + L"\r\n";
  text += L"; 1 sends screenshots dropped on the rubbish bin to the Recycle Bin, 0 deletes them for good.\r\n";
  text += std::wstring(kKeyDeleteToRecycleBin) + L"=" + flag(config::kDeleteToRecycleBin) + L"\r\n";
  text += L"; 1 checks GitHub for a newer build every 12 hours and at each start, and installs it while you are away.\r\n";
  text += L"; 0 checks only when you choose Check for Updates.\r\n";
  text += std::wstring(kKeyAutoUpdate) + L"=" + flag(config::kAutoUpdate) + L"\r\n";
  text += L"; 1 lets PrintScreen take a screenshot, 0 leaves it to Windows.\r\n";
  text += std::wstring(kKeyCaptureKey) + L"=" + flag(config::kCaptureKey) + L"\r\n";
  text += L"; 1 lets Win+Shift+S open a screenshot in the editor, 0 leaves it to Windows.\r\n";
  text += std::wstring(kKeyEditorKey) + L"=" + flag(config::kEditorKey) + L"\r\n";
  text += L"; 1 flashes the screen as a screenshot is taken.\r\n";
  text += std::wstring(kKeyCaptureFlash) + L"=" + flag(config::kCaptureFlash) + L"\r\n";
  text += L"; 1 puts each screenshot on the clipboard as well.\r\n";
  text += std::wstring(kKeyCopyToClipboard) + L"=" + flag(config::kCopyToClipboard) + L"\r\n";
  text += L"; 1 runs the AI eraser on the processor even where there is a graphics card.\r\n";
  text += std::wstring(kKeyEraseOnProcessor) + L"=" + flag(config::kEraseOnProcessor) + L"\r\n";
  text += L"; System follows the Windows app theme; Light or Dark keeps to one.\r\n";
  text += std::wstring(kKeyTheme) + L"=" + ThemeName(Theme::kSystem) + L"\r\n";
  return text;
}

}  // namespace sstk
