// shape.h – pictures that a checked pipeline pulls out of their shape.
// Secret: which element does that without a word, from how much on it is worth
// saying, and the setting of it that keeps the shape.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_SHAPE_SHAPE_H_
#define GPS_ENGINE_SHAPE_SHAPE_H_

#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {

// At most one for each element, never an error: the pipeline plays. A detector
// finds little or nothing on such pictures.
std::vector<Diagnostic> OutOfShape(const model::Plan& plan,
                                   const std::vector<PadReport>& pads);

}  // namespace gps::engine

#endif  // GPS_ENGINE_SHAPE_SHAPE_H_
