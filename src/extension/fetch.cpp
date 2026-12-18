#include "sstk/extension/fetch.h"

#include "sstk/base/platform.h"
#include "sstk/base/settings.h"
#include "sstk/config/extension.h"
#include "sstk/extension/model.h"
#include "sstk/extension/state.h"
#include "sstk/update/http.h"

#include <winioctl.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sstk {

namespace {

constexpr DWORD kHashPiece = 4u << 20;
constexpr ULONGLONG kPowerCheckMs = 30000;
constexpr double kSpeedWeight = 0.2;  // Of each half second's speed, against the speed so far.

std::wstring ModelUrl() {
  return std::wstring(L"https://huggingface.co/") + config::kModelRepository + L"/resolve/" + config::kModelCommit + L"/" + config::kModel.file;
}

std::wstring FolderOf(const std::wstring& path) { return path.substr(0, path.find_last_of(L"\\/")); }

bool SameVolume(const std::wstring& a, const std::wstring& b) {
  wchar_t first[MAX_PATH] = {};
  wchar_t second[MAX_PATH] = {};
  return GetVolumePathNameW(a.c_str(), first, MAX_PATH) && GetVolumePathNameW(FolderOf(b).c_str(), second, MAX_PATH) &&
         _wcsicmp(first, second) == 0;
}

bool SetSparse(HANDLE file, bool sparse) {
  FILE_SET_SPARSE_BUFFER buffer{static_cast<BOOLEAN>(sparse ? TRUE : FALSE)};
  DWORD returned = 0;
  return DeviceIoControl(file, FSCTL_SET_SPARSE, &buffer, sizeof(buffer), nullptr, 0, &returned, nullptr) != FALSE;
}

uint64_t FileSize(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
  return static_cast<uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow;
}

// The model's file becomes this user's EraseModel, left empty where it is the default.
void UseModel(const std::wstring& path) {
  const std::wstring default_path = DefaultModelFolder() + L"\\" + config::kModel.file;
  SaveUserSetting(kKeyEraseModel, _wcsicmp(path.c_str(), default_path.c_str()) == 0 ? std::wstring() : path);
  AnnounceSettingsChanged();
}

std::wstring RetryText(unsigned seconds) {
  if (seconds < 60) return L"No connection. Trying again in " + std::to_wstring(seconds) + L" seconds.";
  const unsigned minutes = (seconds + 59) / 60;
  return L"No connection. Trying again in " + std::to_wstring(minutes) + (minutes == 1 ? L" minute." : L" minutes.");
}

enum class Ending { kDone, kPaused, kCancelled, kFailed };

class Download {
 public:
  Download(const std::wstring& target, HANDLE control) : target_(target), part_(target + L".part"), journal_(target + L".part.done"), control_(control) {
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  }
  ~Download() {
    if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
    if (stop_event_ != nullptr) CloseHandle(stop_event_);
  }

  Ending Run() {
    const uint64_t total = config::kModel.size;
    const size_t count = static_cast<size_t>((total + config::kFetchChunk - 1) / config::kFetchChunk);
    file_ = CreateFileW(part_.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_ == INVALID_HANDLE_VALUE) return Fail(L"Couldn\x2019t save the download. Choose another folder.");
    const bool fresh = GetLastError() != ERROR_ALREADY_EXISTS;
    done_.assign(count, false);
    if (!fresh) LoadJournal();
    SetSparse(file_, true);
    FILE_END_OF_FILE_INFO end{};
    end.EndOfFile.QuadPart = static_cast<LONGLONG>(total);
    if (!SetFileInformationByHandle(file_, FileEndOfFileInfo, &end, sizeof(end))) {
      return Fail(L"There isn\x2019t room for the model on this drive. Choose another folder.");
    }
    for (size_t i = 0; i < count; ++i) {
      if (done_[i]) bytes_ += Length(i);
    }
    WriteModelState(ModelState::kDownloading);
    WriteModelProgress(bytes_, 0);

    std::vector<std::thread> workers;
    for (int i = 0; i < config::kFetchConnections; ++i) workers.emplace_back([this] { Work(); });
    Ending ending = Ending::kDone;
    uint64_t last_bytes = bytes_;
    double speed = 0.0;
    ULONGLONG last = GetTickCount64();
    ULONGLONG power_at = 0;
    for (;;) {
      const ULONGLONG now = GetTickCount64();
      if (now >= power_at) {
        SYSTEM_POWER_STATUS power{};
        const bool plugged = GetSystemPowerStatus(&power) && power.ACLineStatus == 1;
        SetThreadExecutionState(ES_CONTINUOUS | (plugged ? ES_SYSTEM_REQUIRED : 0));
        power_at = now + kPowerCheckMs;
      }
      const DWORD wait = WaitForSingleObject(control_, config::kFetchReportMs);
      if (wait == WAIT_OBJECT_0) {
        const ModelState state = ReadModelStatus().state;
        if (state == ModelState::kPaused || state == ModelState::kIdle) {
          ending = state == ModelState::kPaused ? Ending::kPaused : Ending::kCancelled;
          break;
        }
      }
      if (Finished()) break;
      const ULONGLONG at = GetTickCount64();
      const uint64_t bytes = bytes_.load();
      const double instant = static_cast<double>(bytes - last_bytes) * 1000.0 / static_cast<double>(std::max<ULONGLONG>(at - last, 1));
      speed = speed <= 0.0 ? instant : speed + (instant - speed) * kSpeedWeight;
      last_bytes = bytes;
      last = at;
      WriteModelProgress(bytes, static_cast<uint64_t>(speed));
      const unsigned waiting = waiting_.load();
      if (waiting != shown_waiting_) {
        shown_waiting_ = waiting;
        WriteModelState(waiting > 0 ? ModelState::kWaiting : ModelState::kDownloading, waiting > 0 ? RetryText(waiting) : std::wstring());
      }
    }
    Stop();
    for (std::thread& worker : workers) worker.join();
    SetThreadExecutionState(ES_CONTINUOUS);
    if (ending == Ending::kDone && !failed_.empty()) return Fail(failed_);
    if (ending == Ending::kCancelled) {
      CloseHandle(file_);
      file_ = INVALID_HANDLE_VALUE;
      DeleteFileW(part_.c_str());
      DeleteFileW(journal_.c_str());
      return ending;
    }
    if (ending == Ending::kPaused) return ending;
    return Check();
  }

 private:
  uint64_t Length(size_t chunk) const {
    const uint64_t from = chunk * config::kFetchChunk;
    return std::min<uint64_t>(config::kFetchChunk, config::kModel.size - from);
  }

  void LoadJournal() {
    HANDLE file = CreateFileW(journal_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    std::string text(done_.size(), '0');
    DWORD read = 0;
    if (ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr) && read == text.size()) {
      for (size_t i = 0; i < done_.size(); ++i) done_[i] = text[i] == '1';
    }
    CloseHandle(file);
  }

  // Written after the range itself is flushed, so the journal never claims what the disk lacks.
  void SaveJournal() {
    std::string text(done_.size(), '0');
    for (size_t i = 0; i < done_.size(); ++i) text[i] = done_[i] ? '1' : '0';
    HANDLE file = CreateFileW(journal_.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    FlushFileBuffers(file);
    CloseHandle(file);
  }

  bool Finished() {
    std::lock_guard lock(mutex_);
    if (!failed_.empty()) return true;
    return std::all_of(done_.begin(), done_.end(), [](bool done) { return done; });
  }

  void Stop() {
    stopping_ = true;
    SetEvent(stop_event_);
  }

  // Each worker takes the next range no one has, and on a failure waits as long as the failures so far call for.
  void Work() {
    std::unique_ptr<HttpClient> client;
    size_t route = 0;
    const std::vector<ProxyChoice> routes = ProxyChoices();
    while (!stopping_) {
      size_t chunk = done_.size();
      {
        std::lock_guard lock(mutex_);
        for (size_t i = 0; i < done_.size(); ++i) {
          if (!done_[i] && std::find(taken_.begin(), taken_.end(), i) == taken_.end()) {
            chunk = i;
            taken_.push_back(i);
            break;
          }
        }
      }
      if (chunk == done_.size()) return;
      const uint64_t from = chunk * config::kFetchChunk;
      const uint64_t length = Length(chunk);
      uint64_t got = 0;
      if (client == nullptr) client = std::make_unique<HttpClient>(routes[route]);
      uint64_t whole = 0;
      const bool fetched = client->Range(
          ModelUrl(), from, length,
          [&](const void* data, size_t size) {
            OVERLAPPED at{};
            at.Offset = static_cast<DWORD>(from + got);
            at.OffsetHigh = static_cast<DWORD>((from + got) >> 32);
            DWORD written = 0;
            if (!WriteFile(file_, data, static_cast<DWORD>(size), &written, &at) || written != size) {
              std::lock_guard lock(mutex_);
              if (failed_.empty()) failed_ = L"Couldn\x2019t save the download. Check the drive and try again.";
              return false;
            }
            got += size;
            bytes_ += size;
            return !stopping_.load();
          },
          &whole);
      bool landed = fetched && whole == config::kModel.size && FlushFileBuffers(file_);
      {
        std::lock_guard lock(mutex_);
        taken_.erase(std::find(taken_.begin(), taken_.end(), chunk));
        if (landed) {
          done_[chunk] = true;
          SaveJournal();
          failures_ = 0;
        }
      }
      if (landed) {
        waiting_ = 0;
        continue;
      }
      bytes_ -= got;
      if (stopping_) return;
      if (fetched && whole != config::kModel.size) {
        std::lock_guard lock(mutex_);
        if (failed_.empty()) failed_ = L"The model on Hugging Face isn\x2019t the one this version expects.";
        return;
      }
      client.reset();
      route = (route + 1) % routes.size();
      unsigned delay = 0;
      {
        std::lock_guard lock(mutex_);
        const size_t step = std::min<size_t>(failures_++, std::size(config::kFetchRetrySeconds) - 1);
        delay = config::kFetchRetrySeconds[step];
      }
      waiting_ = delay;
      if (WaitForSingleObject(stop_event_, delay * 1000) == WAIT_OBJECT_0) return;
    }
  }

  // The whole file, read once more and hashed, before it takes its name. A damaged one goes, and is fetched once again.
  Ending Check() {
    WriteModelState(ModelState::kChecking);
    Sha256 hash;
    std::vector<uint8_t> buffer(kHashPiece);
    LARGE_INTEGER start{};
    SetFilePointerEx(file_, start, nullptr, FILE_BEGIN);
    uint64_t read_total = 0;
    for (;;) {
      if (WaitForSingleObject(control_, 0) == WAIT_OBJECT_0) {
        const ModelState state = ReadModelStatus().state;
        if (state == ModelState::kIdle) {
          CloseHandle(file_);
          file_ = INVALID_HANDLE_VALUE;
          DeleteFileW(part_.c_str());
          DeleteFileW(journal_.c_str());
          return Ending::kCancelled;
        }
        if (state == ModelState::kPaused) return Ending::kPaused;
      }
      DWORD read = 0;
      if (!ReadFile(file_, buffer.data(), kHashPiece, &read, nullptr)) return Fail(L"Couldn\x2019t read the download back.");
      if (read == 0) break;
      hash.Add(buffer.data(), read);
      read_total += read;
    }
    const bool good = read_total == config::kModel.size && hash.Finish() == config::kModel.sha256;
    if (good) SetSparse(file_, false);
    CloseHandle(file_);
    file_ = INVALID_HANDLE_VALUE;
    DeleteFileW(journal_.c_str());
    if (!good) {
      DeleteFileW(part_.c_str());
      return Ending::kFailed;
    }
    if (!MoveFileExW(part_.c_str(), target_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      return Fail(L"Couldn\x2019t save the download. Check the drive and try again.");
    }
    return Ending::kDone;
  }

  Ending Fail(const std::wstring& message) {
    WriteModelState(ModelState::kFailed, message);
    return Ending::kCancelled;
  }

  std::wstring target_;
  std::wstring part_;
  std::wstring journal_;
  HANDLE control_;
  HANDLE stop_event_ = nullptr;
  HANDLE file_ = INVALID_HANDLE_VALUE;
  std::mutex mutex_;
  std::vector<bool> done_;
  std::vector<size_t> taken_;
  size_t failures_ = 0;
  std::wstring failed_;
  std::atomic<uint64_t> bytes_{0};
  std::atomic<unsigned> waiting_{0};
  unsigned shown_waiting_ = 0;
  std::atomic<bool> stopping_{false};
};

// Damaged twice running, it stops and waits for the user.
void Fetch(const std::wstring& target, HANDLE control) {
  for (int attempt = 0; attempt < 2; ++attempt) {
    Download download(target, control);
    const Ending ending = download.Run();
    if (ending == Ending::kDone) {
      // A model this replaces, which an earlier download made, goes.
      const std::wstring earlier = ReadModelText(kValueModelOurs);
      if (!earlier.empty() && _wcsicmp(earlier.c_str(), target.c_str()) != 0) DeleteFileW(earlier.c_str());
      WriteModelText(kValueModelOurs, target);
      WriteModelState(ModelState::kIdle);
      UseModel(target);
      return;
    }
    if (ending != Ending::kFailed) return;
  }
  WriteModelState(ModelState::kFailed, L"The download was damaged and has been removed.");
}

struct Copying {
  HANDLE control;
  bool cancelled = false;
  ULONGLONG reported = 0;
};

DWORD CALLBACK CopyProgress(LARGE_INTEGER total, LARGE_INTEGER copied, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE, void* data) {
  auto* copying = static_cast<Copying*>(data);
  if (WaitForSingleObject(copying->control, 0) == WAIT_OBJECT_0 && ReadModelStatus().state != ModelState::kMoving) {
    copying->cancelled = true;
    return PROGRESS_CANCEL;
  }
  const ULONGLONG now = GetTickCount64();
  if (now - copying->reported >= config::kFetchReportMs || copied.QuadPart == total.QuadPart) {
    copying->reported = now;
    WriteModelProgress(static_cast<uint64_t>(copied.QuadPart), 0);
  }
  return PROGRESS_CONTINUE;
}

// On one drive, a rename. Across drives, a copy checked by size, and for the pinned model by its hash, before the
// original goes; a file the user linked stays where it was.
void Transfer(const std::wstring& target, HANDLE control) {
  const std::wstring source = ReadModelText(kValueModelSource);
  const bool ours = _wcsicmp(ReadModelText(kValueModelOurs).c_str(), source.c_str()) == 0;
  const uint64_t size = FileSize(source);
  if (source.empty() || size == 0) {
    WriteModelState(ModelState::kFailed, L"The model couldn\x2019t be found.");
    return;
  }
  CreateDirectoryW(FolderOf(target).c_str(), nullptr);
  WriteModelTarget(target, size);
  bool moved = false;
  if (SameVolume(source, target)) {
    moved = MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
  } else {
    Copying copying{control};
    BOOL cancel = FALSE;
    moved = CopyFileExW(source.c_str(), target.c_str(), CopyProgress, &copying, &cancel, COPY_FILE_FAIL_IF_EXISTS) != FALSE;
    if (copying.cancelled) {
      DeleteFileW(target.c_str());
      return;
    }
    if (moved) {
      ModelHeader header;
      const bool pinned = CheckModelFile(source, &header) == ModelCheck::kGood && IsPinnedModel(header);
      moved = FileSize(target) == size && (!pinned || FileSha256(target) == config::kModel.sha256);
      if (!moved) DeleteFileW(target.c_str());
    }
    if (moved && ours) DeleteFileW(source.c_str());
  }
  if (!moved) {
    WriteModelState(ModelState::kFailed, L"The model couldn\x2019t be moved there.");
    return;
  }
  if (ours) WriteModelText(kValueModelOurs, target);
  WriteModelState(ModelState::kIdle);
  UseModel(target);
}

}  // namespace

int RunModelFetch() {
  HANDLE mutex = CreateMutexW(nullptr, TRUE, kFetchMutexName);
  if (mutex == nullptr) return 1;
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(mutex);
    return 0;
  }
  HANDLE control = CreateEventW(nullptr, FALSE, FALSE, kFetchControlEventName);
  SetPriorityClass(GetCurrentProcess(), PROCESS_MODE_BACKGROUND_BEGIN);
  const ModelStatus status = ReadModelStatus();
  if (control != nullptr && !status.path.empty()) {
    if (status.state == ModelState::kMoving) {
      Transfer(status.path, control);
    } else if (status.state == ModelState::kDownloading || status.state == ModelState::kWaiting || status.state == ModelState::kChecking) {
      Fetch(status.path, control);
    }
  }
  if (control != nullptr) CloseHandle(control);
  ReleaseMutex(mutex);
  CloseHandle(mutex);
  return 0;
}

}  // namespace sstk
