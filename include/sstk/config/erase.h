// AI erase: the OSOR-FLUX run and the picture the editor sends it.
#pragma once

#include <cstddef>
#include <cstdint>

namespace sstk::config {

// The model's run, as OSOR-FLUX Phase II was trained to be used.
inline constexpr int kEraseLongestSide = 1024;  // The picture is shrunk to this, in multiples of 16.
inline constexpr int kEraseTimestep = 400;      // Of 1000.
inline constexpr float kEraseGuidance = 30.0f;
inline constexpr uint64_t kEraseSeed = 42;

// The 12 GB of weights stream through this much memory, read by this many threads in pieces of this size.
inline constexpr size_t kEraseHostRingBytes = size_t{3} << 30;
inline constexpr int kEraseReadThreads = 6;
inline constexpr size_t kEraseReadChunk = size_t{16} << 20;
inline constexpr int kEraseMaxCardSlots = 4;            // Transformer blocks held on the card at once.
inline constexpr size_t kEraseCardReserve = size_t{512} << 20;  // Card memory left free,
inline constexpr size_t kEraseCardWorking = size_t{2} << 30;    // and what an erase works in, beside the blocks.

// The worker stays loaded between erases: from when the AI eraser starts painting until this long after another tool
// is chosen, or until the editing panel closes.
inline constexpr double kEraseUnloadDelay = 60.0;
// After an erase, the next one's weights start coming in this long after, or as soon as it is asked for.
inline constexpr double kEraseRearmDelay = 3.5;

// What the editor sends: the painted area with this much of the picture around it, so the model sees what to fill
// with. Sides in screenshot pixels.
inline constexpr float kEraseContext = 0.6f;    // Of the painted area's longer side, on each side.
inline constexpr int kEraseMinContext = 48;
inline constexpr int kEraseMinSide = 512;       // Where the screenshot is large enough.
inline constexpr int kEraseMaskGrowth = 3;      // The painted area is widened by this before the model sees it.
inline constexpr float kEraseFeather = 2.5f;    // The edge over which the result fades into the screenshot.
}  // namespace sstk::config
