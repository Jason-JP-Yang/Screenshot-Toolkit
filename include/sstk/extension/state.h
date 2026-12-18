// Where the AI eraser extension's two downloads stand, kept in the registry rather than settings.ini, which Reset clears.
//   HKLM\SOFTWARE\Screenshot Toolkit\Extension  the runtime, written by the service alone
//   HKCU\Software\Screenshot Toolkit\Extension  the model, written by this user's own processes, and the runtime package
//                                               this user picked for the service to install
// Settings reads both on a timer while its Extensions page shows; the application reads the model's at its start, to
// pick up a download a restart cut short.
#pragma once

#include "sstk/base/platform.h"

#include <cstdint>
#include <string>

namespace sstk {

enum class RuntimeState : DWORD { kIdle, kDownloading, kInstalling, kFailed };

enum class ModelState : DWORD {
  kIdle,
  kDownloading,
  kPaused,    // By the user, the journal kept.
  kWaiting,   // For the network, trying again later.
  kChecking,  // The whole file is being hashed.
  kMoving,    // Transfer, into another folder.
  kFailed,
};

struct RuntimeStatus {
  RuntimeState state = RuntimeState::kIdle;
  DWORD progress = 0;  // Of a download, in thousandths.
  std::wstring message;
};

struct ModelStatus {
  ModelState state = ModelState::kIdle;
  std::wstring path;  // The file being downloaded or moved to.
  uint64_t done = 0;
  uint64_t total = 0;
  uint64_t speed = 0;  // Bytes a second, lately.
  std::wstring message;
};

// The process that fetches or moves the model holds the first; the second wakes it when Settings pauses or cancels.
inline constexpr wchar_t kFetchMutexName[] = L"Local\\ScreenshotToolkit.Fetch";
inline constexpr wchar_t kFetchControlEventName[] = L"Local\\ScreenshotToolkit.FetchControl";

// The user's values beside the model's state.
inline constexpr wchar_t kValueModelSource[] = L"ModelSource";      // What a Transfer moves.
inline constexpr wchar_t kValueModelOurs[] = L"ModelOurs";          // The file the download made, which Remove may delete.
inline constexpr wchar_t kValueRuntimePackage[] = L"RuntimePackage";  // A runtime package picked with Use local files.

RuntimeStatus ReadRuntimeStatus();
void WriteRuntimeState(RuntimeState state, const std::wstring& message = {});
void WriteRuntimeProgress(DWORD progress);

ModelStatus ReadModelStatus();
void WriteModelState(ModelState state, const std::wstring& message = {});
void WriteModelTarget(const std::wstring& path, uint64_t total);
void WriteModelProgress(uint64_t done, uint64_t speed);
std::wstring ReadModelText(const wchar_t* name);
void WriteModelText(const wchar_t* name, const std::wstring& value);

// The runtime package a signed-in user picked, read through their own hive as the service impersonates them.
std::wstring ReadRuntimePackage(HKEY user);

// Starts this program as the process that fetches or moves the model, unless one runs already.
bool StartModelFetch();
// Tells that process the state was changed under it.
void SignalModelFetch();
bool ModelFetchRunning();

}  // namespace sstk
