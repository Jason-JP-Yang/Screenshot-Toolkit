#include "sstk/erase/client.h"

#include "sstk/base/product.h"
#include "sstk/base/settings.h"
#include "sstk/erase/protocol.h"

#include <algorithm>

namespace sstk {

namespace {

constexpr DWORD kExitWaitMs = 5000;
constexpr size_t kPipeChunk = size_t{1} << 20;

std::wstring ProgramDirectory() {
  const std::wstring path = ExecutablePath();
  const size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool WriteAll(HANDLE handle, const void* data, size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  while (size > 0) {
    DWORD written = 0;
    if (!WriteFile(handle, bytes, static_cast<DWORD>(std::min(size, kPipeChunk)), &written, nullptr) || written == 0) return false;
    bytes += written;
    size -= written;
  }
  return true;
}

bool ReadAll(HANDLE handle, void* data, size_t size) {
  auto* bytes = static_cast<uint8_t*>(data);
  while (size > 0) {
    DWORD read = 0;
    if (!ReadFile(handle, bytes, static_cast<DWORD>(std::min(size, kPipeChunk)), &read, nullptr) || read == 0) return false;
    bytes += read;
    size -= read;
  }
  return true;
}

void Close(HANDLE& handle) {
  if (handle != nullptr) CloseHandle(handle);
  handle = nullptr;
}

}  // namespace

bool EraseAvailable() {
#ifdef SSTK_AI_ERASE
  static const bool available = Exists(EraseRuntimeDirectory() + L"\\ggml.dll") && Exists(EraseModelPath());
  return available;
#else
  return false;
#endif
}

std::wstring EraseModelPath() {
  const std::wstring& chosen = CurrentSettings().erase_model;
  return chosen.empty() ? ProgramDirectory() + L"\\models\\" + kEraseModelFile : chosen;
}

std::wstring EraseRuntimeDirectory() { return ProgramDirectory() + L"\\ai"; }

EraseProcess::~EraseProcess() = default;

void EraseProcess::Cancel() {
  std::lock_guard lock(mutex_);
  cancelled_ = true;
  if (process_ != nullptr) TerminateProcess(process_, 1);
}

Image EraseProcess::Run(const Image& picture, const std::vector<uint8_t>& mask, const std::function<void(float)>& progress) {
  Image result;
  if (!picture || mask.size() != static_cast<size_t>(picture.width()) * picture.height()) return result;
  // A card can fail where the processor would not, short of memory most often.
  if (Attempt(false, picture, mask, progress, result) == Outcome::kFailedOnCard) {
    Trace("erase: the graphics card failed, trying the processor");
    Attempt(true, picture, mask, progress, result);
  }
  return result;
}

EraseProcess::Outcome EraseProcess::Attempt(bool cpu, const Image& picture, const std::vector<uint8_t>& mask,
                                            const std::function<void(float)>& progress, Image& result) {
  const int width = picture.width();
  const int height = picture.height();
  const size_t pixels = static_cast<size_t>(width) * height;

  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE input_read = nullptr, input_write = nullptr, output_read = nullptr, output_write = nullptr;
  if (!CreatePipe(&input_read, &input_write, &inherit, 1 << 16)) return Outcome::kFailed;
  if (!CreatePipe(&output_read, &output_write, &inherit, 1 << 16)) {
    Close(input_read);
    Close(input_write);
    return Outcome::kFailed;
  }
  SetHandleInformation(input_write, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(output_read, HANDLE_FLAG_INHERIT, 0);

  // Only the two pipe ends go to the worker.
  SIZE_T list_size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &list_size);
  std::vector<uint8_t> list_memory(list_size);
  auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(list_memory.data());
  HANDLE inherited[] = {input_read, output_write};
  const bool listed = InitializeProcThreadAttributeList(list, 1, 0, &list_size) != FALSE;
  bool started = listed && UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited), nullptr, nullptr);
  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = input_read;
  startup.StartupInfo.hStdOutput = output_write;
  startup.lpAttributeList = list;
  std::wstring command = L"\"" + ExecutablePath() + L"\" --erase" + (cpu ? L" cpu" : L"");
  PROCESS_INFORMATION info{};
  started = started && CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE,
                                      EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr,
                                      &startup.StartupInfo, &info);
  if (listed) DeleteProcThreadAttributeList(list);
  Close(input_read);
  Close(output_write);
  if (!started) {
    Trace("erase: the worker did not start (%lu)", GetLastError());
    Close(input_write);
    Close(output_read);
    return Outcome::kFailed;
  }

  // The worker goes with this program, however it ends.
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job != nullptr) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    AssignProcessToJobObject(job, info.hProcess);
  }
  {
    std::lock_guard lock(mutex_);
    if (cancelled_) TerminateProcess(info.hProcess, 1);
    process_ = info.hProcess;
  }
  ResumeThread(info.hThread);
  CloseHandle(info.hThread);

  Outcome outcome = Outcome::kFailed;
  bool on_card = false;
  {
    std::vector<uint8_t> request(pixels * 3);
    const uint8_t* source = picture.data();
    for (size_t i = 0; i < pixels; ++i) {
      request[i * 3 + 0] = source[i * 4 + 2];
      request[i * 3 + 1] = source[i * 4 + 1];
      request[i * 3 + 2] = source[i * 4 + 0];
    }
    const EraseRequestHeader header{kEraseMagic, width, height};
    const bool sent = WriteAll(input_write, &header, sizeof(header)) && WriteAll(input_write, request.data(), request.size()) &&
                      WriteAll(input_write, mask.data(), mask.size());
    Close(input_write);
    while (sent) {
      EraseRecordHeader record;
      if (!ReadAll(output_read, &record, sizeof(record))) break;
      if (record.kind == EraseRecord::kStarted) {
        on_card = record.width == 1;
        Trace("erase: %dx%d on the %s", width, height, on_card ? "graphics card" : "processor");
      } else if (record.kind == EraseRecord::kProgress) {
        if (progress) progress(std::clamp(record.progress, 0.0f, 1.0f));
      } else if (record.kind == EraseRecord::kResult) {
        if (record.width != width || record.height != height) break;
        std::vector<uint8_t> colors(pixels * 3), weights(pixels);
        if (!ReadAll(output_read, colors.data(), colors.size()) || !ReadAll(output_read, weights.data(), weights.size())) break;
        Image made = Image::Allocate(width, height);
        if (!made) break;
        uint8_t* out = made.data();
        for (size_t i = 0; i < pixels; ++i) {
          out[i * 4 + 0] = colors[i * 3 + 2];
          out[i * 4 + 1] = colors[i * 3 + 1];
          out[i * 4 + 2] = colors[i * 3 + 0];
          out[i * 4 + 3] = weights[i];
        }
        result = std::move(made);
        outcome = Outcome::kDone;
        break;
      }
    }
  }
  Close(output_read);
  if (WaitForSingleObject(info.hProcess, kExitWaitMs) != WAIT_OBJECT_0) TerminateProcess(info.hProcess, 1);
  DWORD code = 0;
  GetExitCodeProcess(info.hProcess, &code);
  bool cancelled = false;
  {
    std::lock_guard lock(mutex_);
    process_ = nullptr;
    cancelled = cancelled_;
  }
  CloseHandle(info.hProcess);
  if (job != nullptr) CloseHandle(job);
  if (cancelled) {
    result = Image();
    return Outcome::kCancelled;
  }
  if (outcome == Outcome::kDone) return outcome;
  Trace("erase: the worker ended without a result (exit %lu)", code);
  return on_card ? Outcome::kFailedOnCard : Outcome::kFailed;
}

}  // namespace sstk
