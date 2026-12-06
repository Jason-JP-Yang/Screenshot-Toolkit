// AI erase for the editor: OSOR-FLUX object removal, run by this program in an --erase child process so that the
// model's memory and DLLs never live in the application.
#pragma once

#include "sstk/graphics/image.h"

#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace sstk {

inline constexpr wchar_t kEraseModelFile[] = L"osor-flux-phase2-f8.gguf";

// The runtime is built in, its DLLs are in ai\ beside the program, and the weights are in place.
bool EraseAvailable();

// settings.ini's EraseModel, or models\ beside the program.
std::wstring EraseModelPath();

// The folder of the runtime's DLLs.
std::wstring EraseRuntimeDirectory();

class EraseProcess {
 public:
  EraseProcess() = default;
  ~EraseProcess();
  EraseProcess(const EraseProcess&) = delete;
  EraseProcess& operator=(const EraseProcess&) = delete;

  // `picture` is BGRA and `mask` has a byte per pixel, nonzero where to clear. The result has the model's colors and,
  // in alpha, how much of each pixel they replace. Empty when it failed or was cancelled. Blocks; progress runs from
  // 0 to 1 on the calling thread.
  Image Run(const Image& picture, const std::vector<uint8_t>& mask, const std::function<void(float)>& progress);

  // From any thread, before or during Run.
  void Cancel();

 private:
  enum class Outcome { kDone, kFailed, kFailedOnCard, kCancelled };
  Outcome Attempt(bool cpu, const Image& picture, const std::vector<uint8_t>& mask,
                  const std::function<void(float)>& progress, Image& result);

  std::mutex mutex_;
  HANDLE process_ = nullptr;
  bool cancelled_ = false;
};

}  // namespace sstk
