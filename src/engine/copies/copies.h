// copies.h – unnecessary GPU-to-CPU memory round-trips across a validated
// pipeline.
// Secret: which memory domains live on an accelerator (NVMM, CUDAMemory,
// GLMemory, DMABuf) versus host RAM (SystemMemory), and when a contiguous
// uncompressed video path downloads to host memory only to re-upload later.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_COPIES_COPIES_H_
#define GPS_ENGINE_COPIES_COPIES_H_

#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {

// Non-blocking advisory diagnostics (is_error = false) for any GPU -> CPU ->
// GPU raw-video round-trip found in pads.
std::vector<Diagnostic> RedundantCopies(const model::Plan& plan,
                                        const std::vector<PadReport>& pads);

}  // namespace gps::engine

#endif  // GPS_ENGINE_COPIES_COPIES_H_
