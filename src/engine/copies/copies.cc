// copies.cc – see copies.h.
// SPDX-License-Identifier: MIT
#include "engine/copies/copies.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/api/api.h"
#include "model/capswords/capswords.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::engine {
namespace {

// A DMABuf a program can read, slowly; elements go on with it on the card.
bool IsDeviceMemory(const std::string& mem) {
  return model::IsOnCard(mem) || mem == "DMABuf";
}

bool IsRawVideo(std::string_view caps) {
  return caps.starts_with("video/x-raw");
}

struct PathState {
  std::string device_mem;   // non-empty if contiguous raw video was on device
  std::string detour_elem;  // first element receiving SystemMemory after device
  std::string detour_from;  // device memory before dropping to SystemMemory
};

}  // namespace

std::vector<Diagnostic> RedundantCopies(const model::Plan& plan,
                                        const std::vector<PadReport>& pads) {
  std::map<std::pair<std::string, std::string>, std::string> pad_caps;
  for (const PadReport& p : pads) {
    if (p.is_src && !p.caps.empty()) {
      pad_caps[{p.element, p.identity}] = p.caps;
    }
  }
  if (pad_caps.empty()) return {};

  std::map<std::string, std::vector<const model::Plan::Link*>> outgoing;
  for (const model::Plan::Link& l : plan.links) {
    outgoing[l.src.element].push_back(&l);
  }

  std::map<std::string, PathState> state;
  std::set<std::string> reported;
  std::vector<Diagnostic> found;

  for (const std::string& elem : model::FlowOrder(plan)) {
    const PathState cur = state[elem];
    const auto it = outgoing.find(elem);
    if (it == outgoing.end()) continue;
    for (const model::Plan::Link* link : it->second) {
      const auto cap =
          pad_caps.find({link->src.element, model::PadText(link->src)});
      if (cap == pad_caps.end() || !IsRawVideo(cap->second)) continue;
      const std::string mem = model::MemoryOf(cap->second);
      if (mem.empty()) continue;

      PathState& next = state[link->sink.element];
      if (IsDeviceMemory(mem)) {
        if (!cur.detour_elem.empty() &&
            reported.insert(cur.detour_elem).second) {
          found.push_back(
              {cur.detour_elem, "",
               "Frames copy from " + cur.detour_from +
                   " memory to SystemMemory at " + cur.detour_elem +
                   " and back to " + mem + " memory at " + link->sink.element +
                   ". Use a GPU filter or converter to stay on the GPU.",
               false});
        }
        if (next.device_mem.empty()) next.device_mem = mem;
      } else if (mem == "SystemMemory") {
        if (!cur.detour_elem.empty()) {
          if (next.detour_elem.empty()) {
            next.detour_elem = cur.detour_elem;
            next.detour_from = cur.detour_from;
          }
        } else if (!cur.device_mem.empty() && next.detour_elem.empty()) {
          next.detour_elem = link->sink.element;
          next.detour_from = cur.device_mem;
        }
      }
    }
  }
  return found;
}

std::vector<Diagnostic> OutOfReach(const model::Plan& plan,
                                   const std::vector<PadReport>& pads) {
  std::vector<Diagnostic> found;
  for (const PadReport& in : pads) {
    const model::Plan::Element* end =
        in.is_src ? nullptr : plan.Find(in.element);
    if (end == nullptr || end->factory != "appsink") continue;
    const std::string memory = model::MemoryOf(in.caps);
    const auto link = std::ranges::find(
        plan.links, end->name, [](const auto& l) { return l.sink.element; });
    if (!model::IsOnCard(memory) || link == plan.links.end()) continue;
    Diagnostic d{end->name, in.identity,
                 "Its pictures stay on the graphics card (" + memory +
                     "), where your program cannot read them.",
                 false};
    if (memory == "NVMM") {
      d.message +=
          " nvvideoconvert before it brings them out, as BGR for OpenCV.";
      d.between = {"nvvideoconvert"};
      d.behind = link->src;
      d.caps = "video/x-raw,format=BGR";
    }
    found.push_back(d);
  }
  return found;
}

}  // namespace gps::engine
