#include "sstk/erase/client.h"

#include "sstk/base/product.h"
#include "sstk/base/settings.h"
#include "sstk/erase/protocol.h"

#include <algorithm>

namespace sstk {

namespace {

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

// The worker's turn on the graphics card comes after the panel's and the screen's, so that its loading and its work
// never hold up a frame. D3DKMT_SCHEDULINGPRIORITYCLASS_BELOW_NORMAL, as d3dkmthk.h numbers it.
constexpr int kCardBelowNormal = 1;

void LowerCardPriority(HANDLE process) {
  using Setter = LONG(APIENTRY*)(HANDLE, int);
  static const Setter set = [] {
    const HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
    return gdi != nullptr ? reinterpret_cast<Setter>(reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass"))) : nullptr;
  }();
  if (set != nullptr) set(process, kCardBelowNormal);
}

}  // namespace

bool EraseAvailable() {
#ifdef SSTK_AI_ERASER
  return Exists(EraseRuntimeDirectory() + L"\\ggml.dll") && Exists(EraseModelPath());
#else
  return false;
#endif
}

std::wstring EraseModelPath() {
  const std::wstring chosen = CurrentSettings().erase_model;
  return chosen.empty() ? ProgramDirectory() + L"\\models\\" + kEraseModelFile : chosen;
}

std::wstring EraseRuntimeDirectory() { return ProgramDirectory() + L"\\" + kEraseRuntimeFolder; }

EraseWorker::~EraseWorker() { Unload(); }

bool EraseWorker::running() {
  std::lock_guard lock(mutex_);
  return process_ != nullptr && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT;
}

bool EraseWorker::stopped() {
  std::lock_guard lock(mutex_);
  return stopped_;
}

void EraseWorker::Stop() {
  std::lock_guard lock(mutex_);
  stopped_ = true;
  if (process_ != nullptr) TerminateProcess(process_, 1);
}

void EraseWorker::Unload() {
  Stop();
  Close();
}

void EraseWorker::Close() {
  HANDLE process = nullptr;
  HANDLE job = nullptr;
  {
    std::lock_guard lock(mutex_);
    process = process_;
    job = job_;
    process_ = nullptr;
    job_ = nullptr;
  }
  sstk::Close(input_);
  sstk::Close(output_);
  if (process != nullptr) {
    TerminateProcess(process, 1);
    CloseHandle(process);
  }
  if (job != nullptr) CloseHandle(job);
}

bool EraseWorker::Start() {
  if (running()) return true;
  Close();
  {
    std::lock_guard lock(mutex_);
    stopped_ = false;
  }
  if (!CurrentSettings().erase_on_processor) {
    if (Launch(false)) return true;
    Close();
    if (stopped()) return false;
    Trace("erase: the worker did not start on the graphics card, trying the processor");
  }
  if (Launch(true)) return true;
  Close();
  return false;
}

// The worker starts suspended, goes into a job that ends it with this program, and is let run; it then says whether a
// graphics card runs it.
bool EraseWorker::Launch(bool cpu) {
  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE input_read = nullptr, output_write = nullptr;
  if (!CreatePipe(&input_read, &input_, &inherit, 1 << 16)) return false;
  if (!CreatePipe(&output_, &output_write, &inherit, 1 << 16)) {
    sstk::Close(input_read);
    return false;
  }
  SetHandleInformation(input_, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(output_, HANDLE_FLAG_INHERIT, 0);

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
  sstk::Close(input_read);
  sstk::Close(output_write);
  if (!started) {
    Trace("erase: the worker did not start (%lu)", GetLastError());
    return false;
  }

  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job != nullptr) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    AssignProcessToJobObject(job, info.hProcess);
  }
  {
    std::lock_guard lock(mutex_);
    if (stopped_) TerminateProcess(info.hProcess, 1);
    process_ = info.hProcess;
    job_ = job;
  }
  // Loading and waiting, it yields to the panel; it runs at the usual pace only while an erase is waited on.
  SetPriorityClass(info.hProcess, BELOW_NORMAL_PRIORITY_CLASS);
  LowerCardPriority(info.hProcess);
  ResumeThread(info.hThread);
  CloseHandle(info.hThread);

  EraseRecordHeader record;
  if (!ReadAll(output_, &record, sizeof(record)) || record.kind != EraseRecord::kStarted) return false;
  on_card_ = record.width == 1;
  Trace("erase: the worker started on the %s", on_card_ ? "graphics card" : "processor");
  return true;
}

Image EraseWorker::Run(const Image& picture, const std::vector<uint8_t>& mask, const std::function<void(float)>& progress) {
  Image result;
  if (!picture || mask.size() != static_cast<size_t>(picture.width()) * picture.height()) return result;
  if (!Start()) return result;
  for (int attempt = 0; attempt < 2; ++attempt) {
    Hurry(true);
    const Outcome outcome = Exchange(picture, mask, progress, result);
    Hurry(false);
    if (outcome == Outcome::kDone) return result;
    result = Image();
    if (outcome == Outcome::kStopped) return result;
    // A card can fail where the processor would not, short of memory most often.
    const bool card = on_card_;
    Trace("erase: the worker ended without a result");
    Close();
    if (!card || attempt == 1) break;
    Trace("erase: the graphics card failed, trying the processor");
    if (!Launch(true)) {
      Close();
      break;
    }
  }
  return result;
}

// On the card, the processor's part of an erase runs at the usual pace; on the processor, the whole of it stays below.
void EraseWorker::Hurry(bool hurry) {
  std::lock_guard lock(mutex_);
  if (process_ != nullptr && on_card_) SetPriorityClass(process_, hurry ? NORMAL_PRIORITY_CLASS : BELOW_NORMAL_PRIORITY_CLASS);
}

EraseWorker::Outcome EraseWorker::Exchange(const Image& picture, const std::vector<uint8_t>& mask, const std::function<void(float)>& progress,
                                           Image& result) {
  const int width = picture.width();
  const int height = picture.height();
  const size_t pixels = static_cast<size_t>(width) * height;
  std::vector<uint8_t> request(pixels * 3);
  const uint8_t* source = picture.data();
  for (size_t i = 0; i < pixels; ++i) {
    request[i * 3 + 0] = source[i * 4 + 2];
    request[i * 3 + 1] = source[i * 4 + 1];
    request[i * 3 + 2] = source[i * 4 + 0];
  }
  const EraseRequestHeader header{kEraseMagic, width, height};
  if (!WriteAll(input_, &header, sizeof(header)) || !WriteAll(input_, request.data(), request.size()) || !WriteAll(input_, mask.data(), mask.size())) {
    return stopped() ? Outcome::kStopped : Outcome::kFailed;
  }
  for (;;) {
    EraseRecordHeader record;
    if (!ReadAll(output_, &record, sizeof(record))) return stopped() ? Outcome::kStopped : Outcome::kFailed;
    if (record.kind == EraseRecord::kStarted) {
      on_card_ = record.width == 1;
    } else if (record.kind == EraseRecord::kProgress) {
      if (progress) progress(std::clamp(record.progress, 0.0f, 1.0f));
    } else if (record.kind == EraseRecord::kResult) {
      if (record.width != width || record.height != height) return Outcome::kFailed;
      std::vector<uint8_t> colors(pixels * 3), weights(pixels);
      if (!ReadAll(output_, colors.data(), colors.size()) || !ReadAll(output_, weights.data(), weights.size())) {
        return stopped() ? Outcome::kStopped : Outcome::kFailed;
      }
      Image made = Image::Allocate(width, height);
      if (!made) return Outcome::kFailed;
      uint8_t* out = made.data();
      for (size_t i = 0; i < pixels; ++i) {
        out[i * 4 + 0] = colors[i * 3 + 2];
        out[i * 4 + 1] = colors[i * 3 + 1];
        out[i * 4 + 2] = colors[i * 3 + 0];
        out[i * 4 + 3] = weights[i];
      }
      result = std::move(made);
      return Outcome::kDone;
    }
  }
}

}  // namespace sstk
