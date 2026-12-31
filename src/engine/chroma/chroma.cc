// chroma.cc – see chroma.h.
// SPDX-License-Identifier: MIT
#include "engine/chroma/chroma.h"

#include <algorithm>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/capswords/capswords.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::engine {
namespace {

constexpr const char* kH264 = "video/x-h264";
constexpr const char* kH265 = "video/x-h265";

std::string MediaOf(const std::string& caps) {
  return caps.substr(0, caps.find_first_of(",("));
}

// "4:2:2 colours" where they are others than the decoder takes; "": they are
// not, or the caps do not say.
std::string Strange(const std::string& caps) {
  const std::string media = MediaOf(caps);
  const std::string profile = model::FieldOf(caps, "profile");
  const auto has = [&profile](const char* part) {
    return profile.find(part) != std::string::npos;
  };
  if (media == kH264 && has("4:2:2")) return "4:2:2 colours";
  if (media == kH264 && has("4:4:4")) return "4:4:4 colours";
  if (media == kH264 && has("high-10")) return "10 bits a colour";
  if (media == kH265 && has("-422-")) return "4:2:2 colours";
  return "";
}

std::string What(const std::string& caps, const std::string& strange) {
  return model::MediaWords(MediaOf(caps)) + " with " + strange;
}

}  // namespace

std::vector<Diagnostic> Undecodable(const model::Plan& plan,
                                    const std::vector<PadReport>& pads) {
  std::vector<Diagnostic> found;
  for (const PadReport& out : pads) {
    const std::string strange = out.is_src ? Strange(out.caps) : "";
    if (strange.empty()) continue;
    const bool encodes = std::ranges::any_of(pads, [&out](const PadReport& in) {
      return !in.is_src && in.element == out.element &&
             in.caps.starts_with("video/x-raw");
    });
    const auto link = std::ranges::find_if(plan.links, [&out](const auto& l) {
      return l.src.element == out.element &&
             model::PadText(l.src) == out.identity;
    });
    if (!encodes || link == plan.links.end()) continue;
    const std::string profile =
        MediaOf(out.caps) == kH264 ? "profile=high" : "profile=main";
    Diagnostic d{out.element, out.identity,
                 "It writes " + What(out.caps, strange) +
                     ". A player on a computer opens that; the decoder of most "
                     "NVIDIA cards does not, and DeepStream uses that one. "
                     "With " +
                     profile + " behind it, all do.",
                 false};
    if (link->caps.empty()) d.caps = MediaOf(out.caps) + "," + profile;
    found.push_back(d);
  }
  return found;
}

std::string WhyNotDecoded(const std::string& factory, const std::string& caps) {
  const std::string strange = factory == "nvv4l2decoder" ? Strange(caps) : "";
  if (strange.empty()) return "";
  return "The video is " + What(caps, strange) +
         ", which NVIDIA's decoder cannot open here. Make a copy that it can: "
         "ffmpeg -i video.mp4 -pix_fmt yuv420p copy.mp4";
}

}  // namespace gps::engine
