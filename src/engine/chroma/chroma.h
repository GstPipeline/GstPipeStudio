// chroma.h – compressed pictures that NVIDIA's decoder cannot open.
// Secret: what the caps of H.264 and H.265 say of their colours, which of them
// the decoder refuses (measured with DeepStream 6.4 on a GTX 1650, where it
// speaks of "not enough memory or failing driver"; NVIDIA's table of decoders
// has 4:2:2 and 10 bits of H.264 for the newest cards only), and what asks an
// encoder for others.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_CHROMA_CHROMA_H_
#define GPS_ENGINE_CHROMA_CHROMA_H_

#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {

// Of every encoder in a checked pipeline that writes such. None is an error:
// other programs open them.
std::vector<Diagnostic> Undecodable(const model::Plan& plan,
                                    const std::vector<PadReport>& pads);

// Why this element could not decode what it was given; "": that is not why.
std::string WhyNotDecoded(const std::string& factory, const std::string& caps);

}  // namespace gps::engine

#endif  // GPS_ENGINE_CHROMA_CHROMA_H_
