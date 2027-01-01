// shape.cc – see shape.h.
// SPDX-License-Identifier: MIT
#include "engine/shape/shape.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/capswords/capswords.h"
#include "model/plan/plan.h"

namespace gps::engine {
namespace {

// Measured with DeepStream 6.4: it brings every input to its own width and
// height, and only with the setting puts black beside the picture instead.
constexpr const char* kPullsFactory = "nvstreammux";
constexpr const char* kKeepsShape = "enable-padding";
// 4:3 on 16:9 is 1.33 and worth a word; 16:10 on 16:9 is 1.11 and is not.
constexpr double kWorthSaying = 1.25;

struct Size {
  int width = 0, height = 0;
  double shape = 0;  // width to height, as seen; 0: not known
};

Size SizeOf(const std::string& caps) {
  Size size;
  int across = 1, down = 1;  // of one pixel
  std::sscanf(model::FieldOf(caps, "width").c_str(), "%d", &size.width);
  std::sscanf(model::FieldOf(caps, "height").c_str(), "%d", &size.height);
  std::sscanf(model::FieldOf(caps, "pixel-aspect-ratio").c_str(), "%d/%d",
              &across, &down);
  if (size.width > 0 && size.height > 0 && across > 0 && down > 0) {
    size.shape = 1.0 * size.width * across / (1.0 * size.height * down);
  }
  return size;
}

std::string Said(const Size& size) {
  return std::to_string(size.width) + "×" + std::to_string(size.height);
}

bool IsOn(const model::Plan::Element& element, const std::string& setting) {
  const auto set = element.props.find(setting);
  return set != element.props.end() &&
         (set->second == "1" || set->second == "true" || set->second == "TRUE");
}

}  // namespace

std::vector<Diagnostic> OutOfShape(const model::Plan& plan,
                                   const std::vector<PadReport>& pads) {
  std::vector<Diagnostic> found;
  for (const model::Plan::Element& e : plan.elements) {
    if (e.factory != kPullsFactory || IsOn(e, kKeepsShape)) continue;
    const auto out = std::ranges::find_if(pads, [&e](const PadReport& p) {
      return p.element == e.name && p.is_src;
    });
    if (out == pads.end()) continue;
    const Size made = SizeOf(out->caps);
    for (const PadReport& in : pads) {
      if (in.element != e.name || in.is_src) continue;
      const Size came = SizeOf(in.caps);
      if (made.shape <= 0 || came.shape <= 0) continue;
      const double wider = made.shape / came.shape;
      const double times = std::max(wider, 1 / wider);
      if (times < kWorthSaying) continue;
      char how_much[16];
      std::snprintf(how_much, sizeof how_much, "%.1f", times);
      Diagnostic d{e.name, in.identity,
                   "It pulls " + Said(came) + " pictures to " + Said(made) +
                       ": everything on them gets " + how_much + " times as " +
                       (wider > 1 ? "wide" : "tall") +
                       ", and a model may not know it any more. " +
                       kKeepsShape + " keeps their shape.",
                   false};
      d.settings = {{kKeepsShape, "true"}};
      found.push_back(d);
      break;
    }
  }
  return found;
}

}  // namespace gps::engine
