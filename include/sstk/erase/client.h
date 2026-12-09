// AI erase for the editor: OSOR-FLUX object removal, run by this program in an --erase child process so that the
// model's memory and DLLs never live in the application. The process stays loaded between erases.
#pragma once

#include "sstk/graphics/image.h"

#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace sstk {

inline constexpr wchar_t kEraseModelFile[] = L"osor-flux-phase2-f8.gguf";
inline constexpr wchar_t kEraseRuntimeFolder[] = L"ggml";

// The runtime is built in, its DLLs are in ggml\ beside the program, and the weights are in place.
bool EraseAvailable();

// settings.ini's EraseModel, or models\ beside the program.
std::wstring EraseModelPath();

// The folder of the runtime's DLLs.
std::wstring EraseRuntimeDirectory();

// The worker, kept between erases: once started it loads what it can ahead of an erase and waits. Started, run, and
// unloaded from one thread; stopped from any.
class EraseWorker {
 public:
  EraseWorker() = default;
  ~EraseWorker();
  EraseWorker(const EraseWorker&) = delete;
  EraseWorker& operator=(const EraseWorker&) = delete;

  bool running();
  // Starts it unless it is running, on the graphics card where there is one. False when it could not start.
  bool Start();

  // `picture` is BGRA and `mask` has a byte per pixel, nonzero where to clear. The result has the model's colors and,
  // in alpha, how much of each pixel they replace. Empty when it failed or was stopped. Starts the worker first if need
  // be, and where the card fails, the processor takes over. Blocks; progress runs from 0 to 1 on the calling thread.
  Image Run(const Image& picture, const std::vector<uint8_t>& mask, const std::function<void(float)>& progress);

  // Ends it, and with it any erase under way.
  void Stop();
  // Ends it and lets go of it.
  void Unload();

 private:
  enum class Outcome { kDone, kFailed, kStopped };
  bool Launch(bool cpu);
  Outcome Exchange(const Image& picture, const std::vector<uint8_t>& mask, const std::function<void(float)>& progress, Image& result);
  void Hurry(bool hurry);
  bool stopped();
  void Close();

  std::mutex mutex_;
  HANDLE process_ = nullptr;
  HANDLE job_ = nullptr;
  HANDLE input_ = nullptr;   // Its standard input, written here.
  HANDLE output_ = nullptr;  // Its standard output, read here.
  bool on_card_ = false;
  bool stopped_ = false;  // Since it was last started.
};

}  // namespace sstk
