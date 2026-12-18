#include "sstk/extension/state.h"

#include "sstk/base/product.h"

namespace sstk {

namespace {

constexpr wchar_t kMachineKey[] = L"SOFTWARE\\Screenshot Toolkit\\Extension";
constexpr wchar_t kUserKey[] = L"Software\\Screenshot Toolkit\\Extension";

HKEY Open(HKEY root, const wchar_t* path, bool write) {
  HKEY key = nullptr;
  const REGSAM access = KEY_QUERY_VALUE | KEY_WOW64_64KEY | (write ? KEY_SET_VALUE : 0);
  const LSTATUS status = write ? RegCreateKeyExW(root, path, 0, nullptr, 0, access, nullptr, &key, nullptr)
                               : RegOpenKeyExW(root, path, 0, access, &key);
  return status == ERROR_SUCCESS ? key : nullptr;
}

DWORD ReadDword(HKEY key, const wchar_t* name) {
  DWORD value = 0;
  DWORD size = sizeof(value);
  return RegQueryValueExW(key, name, nullptr, nullptr, reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS ? value : 0;
}

uint64_t ReadQword(HKEY key, const wchar_t* name) {
  uint64_t value = 0;
  DWORD size = sizeof(value);
  DWORD type = 0;
  if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS || type != REG_QWORD) return 0;
  return value;
}

std::wstring ReadString(HKEY key, const wchar_t* name) {
  wchar_t buffer[2048];
  DWORD size = sizeof(buffer) - sizeof(wchar_t);
  DWORD type = 0;
  if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer), &size) != ERROR_SUCCESS || type != REG_SZ) return {};
  buffer[size / sizeof(wchar_t)] = L'\0';
  return buffer;
}

void SetDword(HKEY key, const wchar_t* name, DWORD value) {
  RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void SetQword(HKEY key, const wchar_t* name, uint64_t value) {
  RegSetValueExW(key, name, 0, REG_QWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void SetString(HKEY key, const wchar_t* name, const std::wstring& value) {
  RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

}  // namespace

RuntimeStatus ReadRuntimeStatus() {
  RuntimeStatus status;
  if (HKEY key = Open(HKEY_LOCAL_MACHINE, kMachineKey, false)) {
    status.state = static_cast<RuntimeState>(ReadDword(key, L"RuntimeState"));
    status.progress = ReadDword(key, L"RuntimeProgress");
    status.message = ReadString(key, L"RuntimeMessage");
    RegCloseKey(key);
  }
  return status;
}

void WriteRuntimeState(RuntimeState state, const std::wstring& message) {
  if (HKEY key = Open(HKEY_LOCAL_MACHINE, kMachineKey, true)) {
    SetDword(key, L"RuntimeState", static_cast<DWORD>(state));
    SetDword(key, L"RuntimeProgress", 0);
    SetString(key, L"RuntimeMessage", message);
    RegCloseKey(key);
  }
}

void WriteRuntimeProgress(DWORD progress) {
  if (HKEY key = Open(HKEY_LOCAL_MACHINE, kMachineKey, true)) {
    SetDword(key, L"RuntimeProgress", progress);
    RegCloseKey(key);
  }
}

ModelStatus ReadModelStatus() {
  ModelStatus status;
  if (HKEY key = Open(HKEY_CURRENT_USER, kUserKey, false)) {
    status.state = static_cast<ModelState>(ReadDword(key, L"ModelState"));
    status.path = ReadString(key, L"ModelPath");
    status.done = ReadQword(key, L"ModelDone");
    status.total = ReadQword(key, L"ModelTotal");
    status.speed = ReadQword(key, L"ModelSpeed");
    status.message = ReadString(key, L"ModelMessage");
    RegCloseKey(key);
  }
  return status;
}

void WriteModelState(ModelState state, const std::wstring& message) {
  if (HKEY key = Open(HKEY_CURRENT_USER, kUserKey, true)) {
    SetDword(key, L"ModelState", static_cast<DWORD>(state));
    SetString(key, L"ModelMessage", message);
    SetQword(key, L"ModelSpeed", 0);
    RegCloseKey(key);
  }
}

void WriteModelTarget(const std::wstring& path, uint64_t total) {
  if (HKEY key = Open(HKEY_CURRENT_USER, kUserKey, true)) {
    SetString(key, L"ModelPath", path);
    SetQword(key, L"ModelTotal", total);
    SetQword(key, L"ModelDone", 0);
    RegCloseKey(key);
  }
}

void WriteModelProgress(uint64_t done, uint64_t speed) {
  if (HKEY key = Open(HKEY_CURRENT_USER, kUserKey, true)) {
    SetQword(key, L"ModelDone", done);
    SetQword(key, L"ModelSpeed", speed);
    RegCloseKey(key);
  }
}

std::wstring ReadModelText(const wchar_t* name) {
  std::wstring value;
  if (HKEY key = Open(HKEY_CURRENT_USER, kUserKey, false)) {
    value = ReadString(key, name);
    RegCloseKey(key);
  }
  return value;
}

void WriteModelText(const wchar_t* name, const std::wstring& value) {
  if (HKEY key = Open(HKEY_CURRENT_USER, kUserKey, true)) {
    SetString(key, name, value);
    RegCloseKey(key);
  }
}

std::wstring ReadRuntimePackage(HKEY user) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(user, kUserKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) != ERROR_SUCCESS) return {};
  std::wstring path = ReadString(key, kValueRuntimePackage);
  RegDeleteValueW(key, kValueRuntimePackage);
  RegCloseKey(key);
  return path;
}

// From Program Files where it is installed, since a copy in %TEMP% goes once its window closes.
bool StartModelFetch() {
  if (ModelFetchRunning()) return true;
  const std::wstring installed = InstalledExecutablePath();
  const std::wstring image = GetFileAttributesW(installed.c_str()) != INVALID_FILE_ATTRIBUTES ? installed : ExecutablePath();
  std::wstring command_line = L"\"" + image + L"\" --fetch-model";
  const std::wstring system = SystemDirectory();
  STARTUPINFOW startup{sizeof(startup)};
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(image.c_str(), command_line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                      system.c_str(), &startup, &process)) {
    return false;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
}

void SignalModelFetch() {
  if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, kFetchControlEventName)) {
    SetEvent(event);
    CloseHandle(event);
  }
}

bool ModelFetchRunning() {
  HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, kFetchMutexName);
  if (mutex == nullptr) return false;
  CloseHandle(mutex);
  return true;
}

}  // namespace sstk
