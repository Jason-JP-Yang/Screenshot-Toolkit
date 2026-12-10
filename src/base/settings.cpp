#include "sstk/base/settings.h"

#include "sstk/base/product.h"
#include "sstk/config/core.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <iterator>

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

  // Held between `least` and `most`.
  double Number(const wchar_t* key, double fallback, double least, double most) const {
    std::wstring text;
    if (!Find(key, &text) || text.empty()) return fallback;
    wchar_t* end = nullptr;
    const double value = std::wcstod(text.c_str(), &end);
    return end != text.c_str() && std::isfinite(value) ? std::clamp(value, least, most) : fallback;
  }

  // The place among `words` of the one the files have, in any case, or -1.
  template <size_t N>
  int Word(const wchar_t* key, const wchar_t* const (&words)[N]) const {
    std::wstring text;
    if (!Find(key, &text)) return -1;
    for (size_t i = 0; i < N; ++i) {
      if (_wcsicmp(text.c_str(), words[i]) == 0) return static_cast<int>(i);
    }
    return -1;
  }

  template <typename Choice, size_t N>
  Choice Pick(const wchar_t* key, const wchar_t* const (&words)[N], Choice fallback) const {
    const int found = Word(key, words);
    return found >= 0 ? static_cast<Choice>(found) : fallback;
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

struct KeyName {
  DWORD key;
  const wchar_t* name;  // As settings.ini spells it,
  const wchar_t* face;  // and as a keycap shows it, where that differs.
};

constexpr KeyName kKeyNames[] = {
    {VK_BACK, L"Backspace", nullptr},  {VK_TAB, L"Tab", nullptr},           {VK_RETURN, L"Enter", nullptr},
    {VK_PAUSE, L"Pause", nullptr},     {VK_ESCAPE, L"Esc", nullptr},        {VK_SPACE, L"Space", nullptr},
    {VK_PRIOR, L"PageUp", L"PgUp"},    {VK_NEXT, L"PageDown", L"PgDn"},     {VK_END, L"End", nullptr},
    {VK_HOME, L"Home", nullptr},       {VK_LEFT, L"Left", L"\x2190"},       {VK_UP, L"Up", L"\x2191"},
    {VK_RIGHT, L"Right", L"\x2192"},   {VK_DOWN, L"Down", L"\x2193"},       {VK_SNAPSHOT, L"PrintScreen", L"PrtSc"},
    {VK_INSERT, L"Insert", L"Ins"},    {VK_DELETE, L"Delete", L"Del"},      {VK_APPS, L"Menu", nullptr},
    {VK_MULTIPLY, L"NumMultiply", L"Num *"}, {VK_ADD, L"NumPlus", L"Num +"}, {VK_SUBTRACT, L"NumMinus", L"Num -"},
    {VK_DECIMAL, L"NumPeriod", L"Num ."},    {VK_DIVIDE, L"NumSlash", L"Num /"},
    {VK_OEM_1, L"Semicolon", L";"},    {VK_OEM_PLUS, L"Plus", L"+"},        {VK_OEM_COMMA, L"Comma", L","},
    {VK_OEM_MINUS, L"Minus", L"-"},    {VK_OEM_PERIOD, L"Period", L"."},    {VK_OEM_2, L"Slash", L"/"},
    {VK_OEM_3, L"Backquote", L"`"},    {VK_OEM_4, L"LeftBracket", L"["},    {VK_OEM_5, L"Backslash", L"\\"},
    {VK_OEM_6, L"RightBracket", L"]"}, {VK_OEM_7, L"Quote", L"'"},
};

// A key's name, as settings.ini spells it or as its keycap shows it.
std::wstring KeyText(DWORD key, bool face) {
  if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z')) return std::wstring(1, static_cast<wchar_t>(key));
  if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return (face ? L"Num " : L"Num") + std::to_wstring(key - VK_NUMPAD0);
  if (key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
  for (const KeyName& entry : kKeyNames) {
    if (entry.key == key) return face && entry.face != nullptr ? entry.face : entry.name;
  }
  wchar_t text[16];
  swprintf_s(text, L"0x%02X", static_cast<unsigned>(key));
  return text;
}

bool ParseKey(const std::wstring& text, DWORD* key) {
  if (text.size() == 1 && iswalnum(text[0])) {
    *key = static_cast<DWORD>(towupper(text[0]));
    return true;
  }
  if (text.size() > 3 && _wcsnicmp(text.c_str(), L"Num", 3) == 0 && iswdigit(text[3]) && text.size() == 4) {
    *key = VK_NUMPAD0 + (text[3] - L'0');
    return true;
  }
  if (text.size() >= 2 && (text[0] == L'F' || text[0] == L'f') && iswdigit(text[1])) {
    const int number = _wtoi(text.c_str() + 1);
    if (number >= 1 && number <= 24) {
      *key = VK_F1 + number - 1;
      return true;
    }
  }
  for (const KeyName& entry : kKeyNames) {
    if (_wcsicmp(text.c_str(), entry.name) == 0) {
      *key = entry.key;
      return true;
    }
  }
  if (text.size() > 2 && text[0] == L'0' && (text[1] == L'x' || text[1] == L'X')) {
    const unsigned long value = std::wcstoul(text.c_str() + 2, nullptr, 16);
    if (value > 0 && value < 0xFF && !IsModifierKey(value)) {
      *key = value;
      return true;
    }
  }
  return false;
}

// A comma-separated list of tool words, each place in `words` once at most.
std::vector<int> ToolList(const std::wstring& text) {
  std::vector<int> tools;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find(L',', start);
    if (end == std::wstring::npos) end = text.size();
    std::wstring word = text.substr(start, end - start);
    const size_t first = word.find_first_not_of(L" \t");
    const size_t last = word.find_last_not_of(L" \t");
    word = first == std::wstring::npos ? std::wstring() : word.substr(first, last - first + 1);
    for (int i = 0; i < config::kMarkupTools; ++i) {
      if (_wcsicmp(word.c_str(), kToolWords[i]) == 0 && std::find(tools.begin(), tools.end(), i) == tools.end()) tools.push_back(i);
    }
    start = end + 1;
  }
  return tools;
}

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
  Settings settings;
  const Layers layers;
  settings.theme = layers.Pick(kKeyTheme, kThemeWords, settings.theme);
  settings.print_screen = layers.Pick(kKeyPrintScreen, kKeyActionWords, settings.print_screen);
  settings.win_shift_s = layers.Pick(kKeyWinShiftS, kKeyActionWords, settings.win_shift_s);
  settings.capture_delay = layers.Number(kKeyCaptureDelay, settings.capture_delay, 0.0, kMaximumCaptureDelay);
  if (const int flash = layers.Word(kKeyCaptureFlash, kFlashWords); flash >= 0) {
    settings.flash = static_cast<config::FlashStrength>(flash);
  } else if (!layers.Flag(kKeyCaptureFlash, true)) {
    settings.flash = config::FlashStrength::kOff;  // Once a switch, whose 0 still means off.
  }
  settings.capture_pointer = layers.Flag(kKeyCapturePointer, settings.capture_pointer);
  settings.capture_includes_thumbnails = layers.Flag(kKeyCaptureIncludesThumbnails, settings.capture_includes_thumbnails);
  settings.offer_no_taskbar = layers.Flag(kKeyOfferNoTaskbar, settings.offer_no_taskbar);
  settings.card_size = layers.Pick(kKeyThumbnailSize, kCardSizeWords, settings.card_size);
  settings.dwell_seconds = layers.Number(kKeyDwellSeconds, settings.dwell_seconds, kMinimumDwell, kMaximumDwell);
  settings.thumbnail_click = layers.Pick(kKeyThumbnailClick, kClickWords, settings.thumbnail_click);
  settings.offer_scrolling = layers.Flag(kKeyOfferScrolling, settings.offer_scrolling);
  settings.scroll_start_seconds = layers.Number(kKeyScrollStartSeconds, settings.scroll_start_seconds, kMinimumScrollSeconds, kMaximumScrollSeconds);
  settings.scroll_idle_seconds = layers.Number(kKeyScrollIdleSeconds, settings.scroll_idle_seconds, kMinimumScrollSeconds, kMaximumScrollSeconds);
  const double height = layers.Number(kKeyScrollMaxHeight, settings.scroll_max_height, kMinimumScrollHeight, config::kScrollMaxHeight);
  settings.scroll_max_height = static_cast<int>(std::lround(height));
  settings.gallery_folder = layers.Path(kKeyGalleryFolder);
  settings.file_format = layers.Pick(kKeyFileFormat, kFileFormatWords, settings.file_format);
  std::wstring format;
  if (layers.Find(kKeyFileFormat, &format) && _wcsicmp(format.c_str(), L"JPG") == 0) settings.file_format = config::FileFormat::kJpeg;
  settings.file_naming = layers.Pick(kKeyFileName, kFileNameWords, settings.file_naming);
  settings.copy_to_clipboard = layers.Flag(kKeyCopyToClipboard, settings.copy_to_clipboard);
  settings.delete_to_recycle_bin = layers.Flag(kKeyDeleteToRecycleBin, settings.delete_to_recycle_bin);
  // Tools the order leaves out keep their places after the ones it names.
  std::wstring text;
  if (layers.Find(kKeyToolOrder, &text)) {
    std::vector<int> order = ToolList(text);
    for (int tool : config::kToolOrder) {
      if (std::find(order.begin(), order.end(), tool) == order.end()) order.push_back(tool);
    }
    std::copy(order.begin(), order.end(), settings.tool_order.begin());
  }
  if (layers.Find(kKeyHiddenTools, &text)) {
    for (int tool : ToolList(text)) settings.tools_shown[static_cast<size_t>(tool)] = false;
    bool ink = false;
    for (int i = 0; i < config::kMarkupInkTools; ++i) ink = ink || settings.tools_shown[static_cast<size_t>(i)];
    if (!ink) settings.tools_shown[0] = true;
  }
  settings.erase_on_processor = layers.Flag(kKeyEraseOnProcessor, settings.erase_on_processor);
  settings.erase_model = layers.Path(kKeyEraseModel);
  // The editing panel never sees Win, and panning takes no modifiers.
  for (int i = 0; i < config::kHotkeyCount; ++i) {
    config::Chord& chord = settings.hotkeys[static_cast<size_t>(i)];
    if (layers.Find(kHotkeyKeys[i], &text)) ParseChord(text, &chord);
    if (i >= config::kEditorHotkeys) chord.modifiers.win = false;
  }
  settings.hotkeys[static_cast<size_t>(config::Hotkey::kPan)].modifiers = {};
  settings.auto_update = layers.Flag(kKeyAutoUpdate, settings.auto_update, true);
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

std::wstring ShotFileName(const SYSTEMTIME& time, config::FileNaming naming) {
  const int last = static_cast<int>(std::size(config::kFileNameFormats)) - 1;
  wchar_t name[64];
  swprintf_s(name, config::kFileNameFormats[std::clamp(static_cast<int>(naming), 0, last)], time.wYear, time.wMonth, time.wDay, time.wHour,
             time.wMinute, time.wSecond);
  return name;
}

const wchar_t* ShotFileExtension(config::FileFormat format) { return format == config::FileFormat::kJpeg ? L".jpg" : L".png"; }

bool IsModifierKey(DWORD virtual_key) {
  switch (virtual_key) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
    case VK_CAPITAL: case VK_NUMLOCK: case VK_SCROLL:
      return true;
    default:
      return false;
  }
}

std::wstring ChordText(const config::Chord& chord) {
  std::wstring text;
  if (chord.modifiers.win) text += L"Win+";
  if (chord.modifiers.control) text += L"Ctrl+";
  if (chord.modifiers.alt) text += L"Alt+";
  if (chord.modifiers.shift) text += L"Shift+";
  return text + KeyText(chord.key, false);
}

bool ParseChord(const std::wstring& text, config::Chord* chord) {
  config::Chord parsed{0, {}};
  size_t start = 0;
  for (;;) {
    const size_t end = text.find(L'+', start);
    std::wstring part = text.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
    const size_t first = part.find_first_not_of(L" \t");
    const size_t last = part.find_last_not_of(L" \t");
    part = first == std::wstring::npos ? std::wstring() : part.substr(first, last - first + 1);
    if (end == std::wstring::npos) {
      if (!ParseKey(part, &parsed.key)) return false;
      *chord = parsed;
      return true;
    }
    if (_wcsicmp(part.c_str(), L"Win") == 0) {
      parsed.modifiers.win = true;
    } else if (_wcsicmp(part.c_str(), L"Ctrl") == 0 || _wcsicmp(part.c_str(), L"Control") == 0) {
      parsed.modifiers.control = true;
    } else if (_wcsicmp(part.c_str(), L"Alt") == 0) {
      parsed.modifiers.alt = true;
    } else if (_wcsicmp(part.c_str(), L"Shift") == 0) {
      parsed.modifiers.shift = true;
    } else {
      return false;
    }
    start = end + 1;
  }
}

std::vector<std::wstring> ChordKeyNames(const config::Chord& chord) {
  std::vector<std::wstring> names;
  if (chord.modifiers.win) names.push_back(L"Win");
  if (chord.modifiers.control) names.push_back(L"Ctrl");
  if (chord.modifiers.alt) names.push_back(L"Alt");
  if (chord.modifiers.shift) names.push_back(L"Shift");
  names.push_back(KeyText(chord.key, true));
  return names;
}

std::wstring ToolOrderText(const std::array<int, config::kMarkupTools>& order) {
  std::wstring text;
  for (int tool : order) text += (text.empty() ? L"" : L",") + std::wstring(kToolWords[tool]);
  return text;
}

std::wstring HiddenToolsText(const std::array<bool, config::kMarkupTools>& shown) {
  std::wstring text;
  for (int i = 0; i < config::kMarkupTools; ++i) {
    if (!shown[static_cast<size_t>(i)]) text += (text.empty() ? L"" : L",") + std::wstring(kToolWords[i]);
  }
  return text;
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
  auto line = [](const wchar_t* key, const std::wstring& value) { return std::wstring(key) + L"=" + value + L"\r\n"; };
  auto flag = [](bool on) { return std::wstring(on ? L"1" : L"0"); };
  auto number = [](double value) {
    wchar_t text[32];
    swprintf_s(text, L"%g", value);
    return std::wstring(text);
  };
  const SYSTEMTIME sample{2026, 1, 6, 31, 9, 30, 15, 0};
  std::wstring text;
  text += L"; Screenshot Toolkit settings for everyone on this PC. A line left out keeps its default.\r\n";
  text += L"; Each user's choices in the Settings window are kept in %LOCALAPPDATA%\\Screenshot Toolkit\\settings.ini and\r\n";
  text += L"; take the place of these. After a change here, choose Quit and then Quick Restart under General in Settings.\r\n\r\n";
  text += L"[General]\r\n";
  text += L"; System follows the Windows app theme; Light or Dark keeps to one.\r\n";
  text += line(kKeyTheme, kThemeWords[static_cast<int>(Theme::kSystem)]);
  text += L"; What PrintScreen and Win+Shift+S each do. Quick takes a screenshot, Editor opens it in the editor, and Off\r\n";
  text += L"; leaves the key to Windows.\r\n";
  text += line(kKeyPrintScreen, kKeyActionWords[static_cast<int>(config::kPrintScreenAction)]);
  text += line(kKeyWinShiftS, kKeyActionWords[static_cast<int>(config::kWinShiftSAction)]);
  text += L"; Seconds between the key and the screenshot, so that a menu can be opened first. 0 takes it at once.\r\n";
  text += line(kKeyCaptureDelay, number(config::kCaptureDelay));
  text += L"; How brightly the screen flashes as a screenshot is taken: Off, Soft, Normal, or Bright.\r\n";
  text += line(kKeyCaptureFlash, kFlashWords[static_cast<int>(config::kFlash)]);
  text += L"; 1 shows the pointer in screenshots.\r\n";
  text += line(kKeyCapturePointer, flag(config::kCapturePointer));
  text += L"; 1 lets screenshots show Screenshot Toolkit's own thumbnails, 0 keeps them out.\r\n";
  text += line(kKeyCaptureIncludesThumbnails, flag(config::kCaptureIncludesThumbnails));
  text += L"; 1 offers the screen without its taskbar among the parts to keep.\r\n";
  text += line(kKeyOfferNoTaskbar, flag(config::kOfferNoTaskbar));
  text += L"; Small, Medium, or Large thumbnails.\r\n";
  text += line(kKeyThumbnailSize, kCardSizeWords[static_cast<int>(config::kCardSize)]);
  text += L"; Seconds a thumbnail stays on screen.\r\n";
  text += line(kKeyDwellSeconds, number(config::kDwellSeconds));
  text += L"; What a click on a thumbnail opens: Editor, or Viewer for the saved file in the Windows viewer.\r\n";
  text += line(kKeyThumbnailClick, kClickWords[static_cast<int>(config::kThumbnailClick)]);
  text += L"; 1 offers a scrolling screenshot of a window that scrolls.\r\n";
  text += line(kKeyOfferScrolling, flag(config::kOfferScrolling));
  text += L"; Seconds a scrolling screenshot waits for the first scroll, and seconds without scrolling that finish it.\r\n";
  text += line(kKeyScrollStartSeconds, number(config::kScrollStartSeconds));
  text += line(kKeyScrollIdleSeconds, number(config::kScrollIdleSeconds));
  text += L"; The tallest a scrolling screenshot grows, in pixels, up to " + number(config::kScrollMaxHeight) + L".\r\n";
  text += line(kKeyScrollMaxHeight, number(config::kScrollMaxHeight));
  text += L"; Where screenshots are saved. Empty means Pictures\\Screenshots. Variables such as %USERPROFILE% work.\r\n";
  text += line(kKeyGalleryFolder, L"");
  text += L"; PNG keeps every pixel. JPEG makes smaller files.\r\n";
  text += line(kKeyFileFormat, kFileFormatWords[static_cast<int>(config::kFileFormat)]);
  text += L"; How files are named. ";
  for (size_t i = 0; i < std::size(kFileNameWords); ++i) {
    text += std::wstring(i == 0 ? L"" : L", ") + kFileNameWords[i] + L" for \"" + ShotFileName(sample, static_cast<config::FileNaming>(i)) + L"\"";
  }
  text += L".\r\n";
  text += line(kKeyFileName, kFileNameWords[static_cast<int>(config::kFileNaming)]);
  text += L"; 1 puts each screenshot on the clipboard as well.\r\n";
  text += line(kKeyCopyToClipboard, flag(config::kCopyToClipboard));
  text += L"; 1 sends screenshots dropped on the rubbish bin to the Recycle Bin, 0 deletes them for good.\r\n";
  text += line(kKeyDeleteToRecycleBin, flag(config::kDeleteToRecycleBin));
  text += L"; The markup toolbar's tools in order, and those it leaves out. At least one of the six that draw stays.\r\n";
  text += line(kKeyToolOrder, ToolOrderText(config::kToolOrder));
  text += line(kKeyHiddenTools, HiddenToolsText(config::kToolsShown));
  text += L"; 1 runs the AI eraser on the processor even where there is a graphics card.\r\n";
  text += line(kKeyEraseOnProcessor, flag(config::kEraseOnProcessor));
  text += L"; Hotkeys, as modifiers and a key joined by +, such as Win+Shift+Left or Ctrl+Z. The first four work while a\r\n";
  text += L"; thumbnail is on screen, the rest in the editor, which never sees Win. Panning is a key held, with no modifiers.\r\n";
  for (int i = 0; i < config::kHotkeyCount; ++i) text += line(kHotkeyKeys[i], ChordText(config::kHotkeys[static_cast<size_t>(i)]));
  text += L"; 1 checks GitHub for a newer build every 12 hours and at each start, and installs it while you are away.\r\n";
  text += L"; 0 checks only when you choose Check for Updates.\r\n";
  text += line(kKeyAutoUpdate, flag(config::kAutoUpdate));
  return text;
}

}  // namespace sstk
