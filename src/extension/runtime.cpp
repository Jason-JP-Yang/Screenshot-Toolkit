#include "sstk/extension/runtime.h"

#include "sstk/base/product.h"
#include "sstk/config/extension.h"
#include "sstk/extension/cabinet.h"
#include "sstk/extension/state.h"
#include "sstk/update/http.h"

#include <wtsapi32.h>

#include <algorithm>
#include <vector>

namespace sstk {

namespace {

constexpr wchar_t kMismatch[] = L"This runtime package doesn\x2019t match this version of Screenshot Toolkit.";
constexpr int kMoveTries = 20;

std::wstring Target() { return InstallDirectory() + L"\\ggml"; }
std::wstring Staging() { return InstallDirectory() + L"\\ggml.new"; }
std::wstring Retired() { return InstallDirectory() + L"\\ggml.old"; }

const config::RuntimeFile* Pinned(const std::wstring& name) {
  for (const config::RuntimeFile& file : config::kRuntimeFiles) {
    if (_wcsicmp(file.name, name.c_str()) == 0) return &file;
  }
  return nullptr;
}

bool Matches(const std::wstring& folder) {
  for (const config::RuntimeFile& pinned : config::kRuntimeFiles) {
    const std::wstring path = folder + L"\\" + pinned.name;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;
    if ((static_cast<uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow) != pinned.size || FileSha256(path) != pinned.sha256) return false;
  }
  return true;
}

std::string Revision(const std::wstring& folder) {
  HANDLE file = CreateFileW((folder + L"\\runtime.txt").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file == INVALID_HANDLE_VALUE) return {};
  char text[64] = {};
  DWORD read = 0;
  ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
  CloseHandle(file);
  std::string revision(text, read);
  while (!revision.empty() && (revision.back() == '\r' || revision.back() == '\n' || revision.back() == ' ')) revision.pop_back();
  return revision;
}

std::string Narrowed(const wchar_t* text) {
  std::string out;
  for (; *text != L'\0'; ++text) out.push_back(static_cast<char>(*text));
  return out;
}

bool WriteRevision(const std::wstring& folder) {
  HANDLE file = CreateFileW((folder + L"\\runtime.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  const std::string text = Narrowed(config::kRuntimeRevision) + "\r\n";
  DWORD written = 0;
  const bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size() && FlushFileBuffers(file);
  CloseHandle(file);
  return ok;
}

bool Move(const std::wstring& from, const std::wstring& to) {
  for (int attempt = 0; attempt < kMoveTries; ++attempt) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
    Sleep(500);
  }
  return false;
}

// What an erase still holds goes at the next restart.
void DeleteSoonOrLater(const std::wstring& folder) {
  if (DeleteTree(folder)) return;
  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &data);
  if (find != INVALID_HANDLE_VALUE) {
    do {
      if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) MoveFileExW((folder + L"\\" + data.cFileName).c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    } while (FindNextFileW(find, &data));
    FindClose(find);
  }
  MoveFileExW(folder.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

}  // namespace

RuntimeInstaller::~RuntimeInstaller() {
  stop_ = true;
  if (worker_.joinable()) worker_.join();
  if (done_ != nullptr) CloseHandle(done_);
}

void RuntimeInstaller::Begin() {
  done_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  DeleteTree(Staging());
  DeleteTree(Retired());
  const RuntimeStatus status = ReadRuntimeStatus();
  const bool interrupted = status.state == RuntimeState::kDownloading || status.state == RuntimeState::kInstalling;
  WriteRuntimeState(RuntimeState::kIdle);
  if (!Exists(Target())) {
    if (interrupted) Start(Job::kDownload);
    return;
  }
  const std::string revision = Revision(Target());
  if (revision.empty()) {
    Start(Job::kAdopt);
  } else if (revision != Narrowed(config::kRuntimeRevision)) {
    Start(Job::kDownload);
  }
}

void RuntimeInstaller::Start(Job job) {
  if (running_) {
    if (job == Job::kRemove) stop_ = true;
    next_ = job;
    return;
  }
  if (worker_.joinable()) worker_.join();
  running_ = true;
  stop_ = false;
  ResetEvent(done_);
  worker_ = std::thread([this, job] {
    Work(job);
    SetEvent(done_);
  });
}

void RuntimeInstaller::Finish() {
  if (worker_.joinable()) worker_.join();
  ResetEvent(done_);
  running_ = false;
  const Job next = next_;
  next_ = Job::kNone;
  if (next != Job::kNone) Start(next);
}

void RuntimeInstaller::Download() { Start(Job::kDownload); }

void RuntimeInstaller::InstallPicked() { Start(Job::kPicked); }

void RuntimeInstaller::Cancel() {
  next_ = Job::kNone;
  stop_ = true;
}

void RuntimeInstaller::Remove() { Start(Job::kRemove); }

void RuntimeInstaller::Work(Job job) {
  SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
  if (job == Job::kRemove) {
    WriteRuntimeState(RuntimeState::kIdle);
    if (!Exists(Target())) return;
    DeleteTree(Retired());
    if (Move(Target(), Retired())) {
      DeleteSoonOrLater(Retired());
    } else {
      DeleteSoonOrLater(Target());
    }
    return;
  }
  if (job == Job::kAdopt) {
    if (Matches(Target())) WriteRevision(Target());
    return;
  }
  DeleteTree(Staging());
  if (!CreateDirectoryW(Staging().c_str(), nullptr)) {
    WriteRuntimeState(RuntimeState::kFailed, L"Couldn\x2019t write to the program\x2019s folder.");
    return;
  }
  const std::wstring package = Staging() + L"\\package.cab";
  const bool got = job == Job::kDownload ? Fetch(package) : CopyPicked(package);
  if (!got || stop_ || !Install(Staging(), package)) {
    DeleteTree(Staging());
    if (stop_) WriteRuntimeState(RuntimeState::kIdle);
    return;
  }
  WriteRuntimeState(RuntimeState::kIdle);
}

bool RuntimeInstaller::Fetch(const std::wstring& package) {
  WriteRuntimeState(RuntimeState::kDownloading);
  for (const ProxyChoice& choice : ProxyChoices()) {
    if (stop_) return false;
    HANDLE file = CreateFileW(package.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) break;
    HttpClient client(choice);
    Sha256 hash;
    uint64_t written = 0;
    uint64_t length = 0;
    DWORD shown = 0;
    const bool fetched = client.Download(
        config::kRuntimeUrl, file, &hash, &written,
        [&](uint64_t bytes) {
          if (length > 0) {
            const DWORD progress = static_cast<DWORD>(std::min<uint64_t>(bytes * 1000 / length, 1000));
            if (progress >= shown + 10) {
              shown = progress;
              WriteRuntimeProgress(progress);
            }
          }
          return !stop_.load() && bytes <= config::kRuntimePackageLimit;
        },
        &length);
    const bool flushed = FlushFileBuffers(file) != FALSE;
    CloseHandle(file);
    if (fetched && flushed) return true;
  }
  if (!stop_) WriteRuntimeState(RuntimeState::kFailed, L"Couldn\x2019t download the runtime package.");
  return false;
}

// Opened as the user who picked it, in the first signed-in session that has one waiting, then read as SYSTEM.
bool RuntimeInstaller::CopyPicked(const std::wstring& package) {
  WriteRuntimeState(RuntimeState::kInstalling);
  HANDLE source = INVALID_HANDLE_VALUE;
  WTS_SESSION_INFOW* sessions = nullptr;
  DWORD count = 0;
  if (WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &sessions, &count)) {
    for (DWORD i = 0; i < count && source == INVALID_HANDLE_VALUE; ++i) {
      if (sessions[i].State != WTSActive && sessions[i].State != WTSDisconnected) continue;
      HANDLE token = nullptr;
      if (!WTSQueryUserToken(sessions[i].SessionId, &token)) continue;
      if (ImpersonateLoggedOnUser(token)) {
        HKEY user = nullptr;
        if (RegOpenCurrentUser(KEY_QUERY_VALUE | KEY_SET_VALUE, &user) == ERROR_SUCCESS) {
          const std::wstring path = ReadRuntimePackage(user);
          if (!path.empty()) {
            source = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
          }
          RegCloseKey(user);
        }
        RevertToSelf();
      }
      CloseHandle(token);
    }
    WTSFreeMemory(sessions);
  }
  if (source == INVALID_HANDLE_VALUE) {
    WriteRuntimeState(RuntimeState::kFailed, L"That runtime package couldn\x2019t be opened.");
    return false;
  }
  HANDLE target = CreateFileW(package.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  bool ok = target != INVALID_HANDLE_VALUE;
  std::vector<BYTE> buffer(1 << 20);
  uint64_t total = 0;
  while (ok && !stop_) {
    DWORD read = 0;
    DWORD written = 0;
    if (!ReadFile(source, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr)) ok = false;
    else if (read == 0) break;
    else if ((total += read) > config::kRuntimePackageLimit) ok = false;
    else if (!WriteFile(target, buffer.data(), read, &written, nullptr) || written != read) ok = false;
  }
  if (target != INVALID_HANDLE_VALUE) {
    ok = FlushFileBuffers(target) && ok;
    CloseHandle(target);
  }
  CloseHandle(source);
  if (!ok && !stop_) WriteRuntimeState(RuntimeState::kFailed, kMismatch);
  return ok;
}

bool RuntimeInstaller::Install(const std::wstring& staging, const std::wstring& package) {
  WriteRuntimeState(RuntimeState::kInstalling);
  const bool unpacked = IsCabinet(package) && ExtractCabinet(package, staging, [](const std::wstring& name) { return Pinned(name) != nullptr; });
  DeleteFileW(package.c_str());
  if (!unpacked || !Matches(staging)) {
    WriteRuntimeState(RuntimeState::kFailed, kMismatch);
    return false;
  }
  if (!WriteRevision(staging)) {
    WriteRuntimeState(RuntimeState::kFailed, L"Couldn\x2019t write to the program\x2019s folder.");
    return false;
  }
  if (Exists(Target())) {
    DeleteTree(Retired());
    if (!Move(Target(), Retired())) {
      WriteRuntimeState(RuntimeState::kFailed, L"The runtime is in use. Close the editor and try again.");
      return false;
    }
  }
  if (!Move(staging, Target())) {
    WriteRuntimeState(RuntimeState::kFailed, L"Couldn\x2019t write to the program\x2019s folder.");
    return false;
  }
  if (Exists(Retired())) DeleteSoonOrLater(Retired());
  return true;
}

}  // namespace sstk
