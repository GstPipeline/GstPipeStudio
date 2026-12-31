// copies.h – pictures that a checked pipeline has in the wrong memory.
// Secret: which path of uncompressed video leaves the graphics card only to go
// back to it, and who cannot read a picture that is still on it.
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

// Where a program is to take pictures, at an appsink, that stay on the card.
std::vector<Diagnostic> OutOfReach(const model::Plan& plan,
                                   const std::vector<PadReport>& pads);

}  // namespace gps::engine

#endif  // GPS_ENGINE_COPIES_COPIES_H_
