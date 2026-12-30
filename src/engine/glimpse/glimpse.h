// glimpse.h – one picture of what goes through a playing pipeline.
// Secret: how a picture is got out without disturbing it: a branch beside the
// place looked at that drops what it cannot take, whose memory the pictures are
// in, how several cameras in one buffer are laid side by side, and that nothing
// is shown, written or sent meanwhile: each end of the pipeline only counts the
// time.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_GLIMPSE_GLIMPSE_H_
#define GPS_ENGINE_GLIMPSE_GLIMPSE_H_

#include <functional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {

struct Sight {
  // Whose picture: what comes out of it, of an end what goes in. "": the last
  // place with a picture, what the pipeline shows.
  std::string element;
  double after_ms = 0;  // since the first picture
};
struct Glimpse {
  std::string jpeg;     // the file's bytes
  std::string element;  // the one it comes out of
  int width = 0, height = 0;
  int cameras = 1;  // side by side in it
};

// Plays the plan until the picture is there, or `stop`; the string says why
// there is none. pads: a validation's of this plan. An output that leads
// nowhere is no hindrance.
std::variant<Glimpse, std::string> Look(Engine& engine, const model::Plan& plan,
                                        const std::vector<PadReport>& pads,
                                        const Sight& sight,
                                        const std::function<bool()>& stop);

}  // namespace gps::engine

#endif  // GPS_ENGINE_GLIMPSE_GLIMPSE_H_
