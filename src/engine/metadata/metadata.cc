// metadata.cc – see metadata.h.
// SPDX-License-Identifier: MIT
#include "engine/metadata/metadata.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {
namespace {

using Element = model::Plan::Element;

struct Kind {
  std::string_view factory;
  std::optional<Mark> writes = {};
  bool in_batches = false;       // it reads the batch
  std::string_view verb = {};    // it reads what was found, and does this
  std::string_view unless = {};  // set, it has something to do without
};
constexpr Kind kKinds[] = {
    {"nvstreammux", Mark::kBatch},
    {"nvmultiurisrcbin", Mark::kBatch},
    {"nvinfer", Mark::kFound, true},
    {"nvinferserver", Mark::kFound, true},
    {"nvtracker", Mark::kFollowed, true, "follows"},
    {"nvdsanalytics", {}, true, "counts"},
    {"nvsegvisual", {}, true, "paints"},
    {"nvdsosd", {}, false, "draws", "display-clock"},
    {"nvmsgconv", {}, false, "reports"},
    {"nvmultistreamtiler", {}, true},
    {"nvstreamdemux", {}, true},
    {"nvdspreprocess", {}, true},
    {"nvof", {}, true},
    {"nvofvisual", {}, true},
    // Not GStreamer's own, and nothing to do with any of it.
    {"nvurisrcbin"},
    {"nvarguscamerasrc"},
    {"nvv4l2camerasrc"},
    {"nvvideotestsrc"},
    {"nvv4l2decoder"},
    {"nvjpegdec"},
    {"nvimagedec"},
    {"nvdewarper"},
    {"nvvideoconvert"},
    {"nvvidconv"},
    {"nvdslogger"},
    {"nvdsmetamux"},
};

const Kind* KindOf(const std::string& factory) {
  const auto it = std::ranges::find(kKinds, factory, &Kind::factory);
  return it == std::ranges::end(kKinds) ? nullptr : it;
}

bool Writes(const Element* e, Mark mark) {
  const Kind* kind = KindOf(e->factory);
  return kind && kind->writes == mark;
}

std::vector<Reading> ReadingsOf(const Element& e,
                                const std::vector<Reading>& as_set) {
  std::vector<Reading> out;
  if (const Kind* kind = KindOf(e.factory)) {
    if (kind->in_batches) out.push_back({e.name, Mark::kBatch, "", ""});
    if (!kind->verb.empty() && !e.props.contains(std::string(kind->unless))) {
      out.push_back({e.name, Mark::kFound, std::string(kind->verb),
                     "what a model finds"});
    }
  }
  std::ranges::copy_if(as_set, std::back_inserter(out),
                       [&e](const Reading& r) { return r.element == e.name; });
  return out;
}

std::string Words(const Reading& r, const std::string& later) {
  if (r.mark == Mark::kBatch) {
    return r.element +
           " takes its pictures in batches, even those of one camera, and "
           "nothing before it makes a batch: DeepStream stops there.";
  }
  const std::string missing =
      !later.empty() ? later + " comes only after it"
      : r.mark == Mark::kFound
          ? "there is no model before it"
          : "nothing before it follows each of them from picture to picture";
  return r.element + " " + r.verb + " " + r.what + ", but " + missing +
         ". It plays, and " + r.verb + " nothing.";
}

const char* WriterOf(Mark mark) {
  return mark == Mark::kBatch   ? "nvstreammux"
         : mark == Mark::kFound ? "nvinfer"
                                : "nvtracker";
}

// The link a missing writer goes into: a model right behind the batch, where
// every camera's picture still is whole; else before the one that misses it.
const model::Plan::Link* PlaceFor(const Reading& r, const model::Plan& plan,
                                  const std::vector<const Element*>& before) {
  if (r.mark == Mark::kFound) {
    for (const Element* e : before) {
      if (!Writes(e, Mark::kBatch)) continue;
      const auto out = std::ranges::find(
          plan.links, e->name, [](const auto& l) { return l.src.element; });
      if (out != plan.links.end()) return &*out;
    }
  }
  const auto in = std::ranges::find(
      plan.links, r.element, [](const auto& l) { return l.sink.element; });
  return in == plan.links.end() ? nullptr : &*in;
}

}  // namespace

std::vector<Diagnostic> Unwritten(const model::Plan& plan,
                                  const std::vector<Reading>& as_set,
                                  const std::set<std::string>& strangers) {
  std::vector<Diagnostic> out;
  std::map<Mark, std::set<std::string>> told;  // who misses it
  for (const std::string& name : model::FlowOrder(plan)) {
    const std::vector<const Element*> before = model::Before(plan, name);
    if (before.empty() || std::ranges::any_of(before, [&](const Element* b) {
          return strangers.contains(b->factory) && !KindOf(b->factory);
        })) {
      continue;
    }
    for (const Reading& r : ReadingsOf(*plan.Find(name), as_set)) {
      std::set<std::string>& missed = told[r.mark];
      const auto stops = [&](const std::string& one) {
        return told[Mark::kBatch].contains(one);  // the rest waits
      };
      if (stops(name) || std::ranges::any_of(before, [&](const Element* b) {
            return Writes(b, r.mark) || missed.contains(b->name) ||
                   stops(b->name);
          })) {
        continue;
      }
      missed.insert(name);
      std::string later;  // it is there, and too late
      for (const std::string& behind : model::Behind(plan, {name})) {
        if (Writes(plan.Find(behind), r.mark)) later = behind;
      }
      Diagnostic d;
      d.element = name;
      d.message = Words(r, later);
      d.is_error = r.mark == Mark::kBatch;
      if (const auto* place = PlaceFor(r, plan, before);
          place && later.empty()) {
        d.behind = place->src;
        d.between = {WriterOf(r.mark)};
      }
      out.push_back(std::move(d));
    }
  }
  return out;
}

bool IsMarked(const model::Plan& plan, const std::string& element) {
  const std::vector<const Element*> before = model::Before(plan, element);
  const Element* itself = plan.Find(element);
  const auto marks = [](const Element* e) { return Writes(e, Mark::kBatch); };
  return (itself && marks(itself)) || std::ranges::any_of(before, marks);
}

// GStreamer 1.20.0 to 1.20.4 (Ubuntu 22.04 has 1.20.3) reads past the end of a
// list of its own when videoscale changes the size of a picture that has a
// record beside it which is not GStreamer's. (Seen with 6.4, and read in the
// source; mended in 1.20.5.)
std::optional<Diagnostic> WhyItCrashed(const model::Plan& plan,
                                       const std::string& element) {
  const Element* e = plan.Find(element);
  if (!e || e->factory != "videoscale" || !IsMarked(plan, element)) {
    return std::nullopt;
  }
  Diagnostic d{element, "",
               "It crashed, and took the whole program with it: before "
               "GStreamer 1.20.5, videoscale cannot take a picture that came "
               "through DeepStream. nvvideoconvert before it gives the size "
               "instead.",
               true};
  for (const model::Plan::Link& link : plan.links) {
    if (link.sink.element == element) d.behind = link.src;
    if (link.src.element == element) d.caps = link.caps;
  }
  if (!d.caps.empty()) d.between = {"nvvideoconvert"};  // the size it had to be
  return d;
}

std::vector<std::string> FoundBehind(const model::Plan& plan) {
  std::vector<std::string> out;
  for (const Element& e : plan.elements) {
    const auto finds = [](const Element* one) {
      return Writes(one, Mark::kFound) || Writes(one, Mark::kFollowed);
    };
    if (!finds(&e)) continue;
    if (std::ranges::none_of(model::Behind(plan, {e.name}),
                             [&](const std::string& behind) {
                               return finds(plan.Find(behind));
                             })) {
      out.push_back(e.name);
    }
  }
  return out;
}

}  // namespace gps::engine
