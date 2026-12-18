// The service's half of the AI eraser extension: the runtime, which the editor's --erase process loads, so it goes
// where only administrators write, Program Files\Screenshot Toolkit\ggml.
//
// It comes as one CAB, downloaded from this project's release or picked by a user with Use local files, which the
// service reads as that user so that it never opens a file they couldn't. Either way the package is unpacked into
// ggml.new\, every file pinned in config/extension.h is checked by size and SHA-256 and nothing else is kept, and only
// then does ggml.new\ become ggml\, with runtime.txt naming its revision. A build that pins another revision downloads
// its own once it starts, where the extension was installed.
#pragma once

#include "sstk/base/platform.h"

#include <atomic>
#include <string>
#include <thread>

namespace sstk {

class RuntimeInstaller {
 public:
  RuntimeInstaller() = default;
  ~RuntimeInstaller();
  RuntimeInstaller(const RuntimeInstaller&) = delete;
  RuntimeInstaller& operator=(const RuntimeInstaller&) = delete;

  // Takes up a ggml\ an earlier version put in place, and replaces one of another revision.
  void Begin();
  HANDLE done() const { return done_; }  // Set when the worker ends; then call Finish.
  void Finish();

  void Download();
  void InstallPicked();
  void Cancel();
  void Remove();

 private:
  enum class Job { kNone, kAdopt, kDownload, kPicked, kRemove };

  void Start(Job job);
  void Work(Job job);
  bool Fetch(const std::wstring& package);
  bool CopyPicked(const std::wstring& package);
  bool Install(const std::wstring& staging, const std::wstring& package);

  std::thread worker_;
  HANDLE done_ = nullptr;
  std::atomic<bool> stop_{false};
  bool running_ = false;
  Job next_ = Job::kNone;
};

}  // namespace sstk
