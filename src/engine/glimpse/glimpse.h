// glimpse.h – pictures of what goes through a playing pipeline.
// Secret: how a picture is got out without disturbing it: a branch beside the
// place looked at that drops what it cannot take, and takes a copy before the
// next element may draw into it, whose memory the pictures are in, how several
// cameras in one buffer are laid side by side, and that nothing is shown,
// written or sent meanwhile: each end of the pipeline only counts the time.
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

// The outputs Inspect() can look at, by the names it wants: "filter.src".
std::vector<std::string> VideoOutputs(Catalog& catalog,
                                      const std::vector<PadReport>& pads);
// Which of those to look at first, in the order of the flow. One element: what
// goes into it and what comes out. One output: that, and what the element
// behind it makes of it. Several: theirs. None: where pictures begin and where
// they end.
std::vector<std::string> Around(const model::Plan& plan,
                                const std::vector<std::string>& outputs,
                                const std::vector<std::string>& chosen);
struct Inspection {
  model::Plan plan;
  RunOptions options;
};
// What to run to see one to four of them together, in small: the observer's
// samples bring the pictures (MetricsSample::pictures; a view is the place in
// outputs). As with Look(), nothing is shown, written or sent. The string: why
// not.
std::variant<Inspection, std::string> Inspect(
    Catalog& catalog, const model::Plan& plan,
    const std::vector<PadReport>& pads,
    const std::vector<std::string>& outputs);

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
