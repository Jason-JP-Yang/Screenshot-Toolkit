// What the editor and the --erase worker say to each other over the worker's standard handles.
#pragma once

#include <cstdint>

namespace sstk {

inline constexpr uint32_t kEraseMagic = 0x45535354;

// On the worker's input: this, then width * height RGB bytes, then width * height mask bytes, nonzero where to clear.
struct EraseRequestHeader {
  uint32_t magic = kEraseMagic;
  int32_t width = 0;
  int32_t height = 0;
};

enum class EraseRecord : uint32_t {
  kStarted,   // width is 1 when a graphics card runs it.
  kProgress,
  kResult,    // Followed by width * height RGB bytes, then width * height bytes of how much was replaced.
};

// On the worker's output.
struct EraseRecordHeader {
  EraseRecord kind = EraseRecord::kProgress;
  float progress = 0.0f;
  int32_t width = 0;
  int32_t height = 0;
};

}  // namespace sstk
