// The --erase mode: reads one picture and its mask from standard input, removes what the mask covers with OSOR-FLUX
// on the best graphics card ggml finds, or on the processor when `cpu` is set or no card works, and writes progress
// and the result to standard output. See erase/protocol.h.
#pragma once

namespace sstk {

int RunEraseWorker(bool cpu);

}  // namespace sstk
