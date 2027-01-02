// glimpse.cc – see glimpse.h.
// SPDX-License-Identifier: MIT
#include "engine/glimpse/glimpse.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "engine/metadata/metadata.h"
#include "engine/policy/policy.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "os/files/files.h"

namespace gps::engine {
namespace {

constexpr int kLongestSide = 1024;      // enough to read a label
constexpr double kNoneMs = 60'000;      // no picture for so long: there is none
constexpr std::size_t kMostPlaces = 4;  // at once
constexpr const char* kPerSecond = "4";
constexpr const char* kJpegEnd = "\xFF\xD9";

struct Size {
  int width = 0, height = 0;
};

struct Place {
  model::SrcPadKey pad;
  std::string memory;  // "memory:NVMM"; "": the computer's
  Size size;           // of one camera
  int cameras = 1;     // in one buffer
};

int NumberIn(const model::CapsStructure& caps, const std::string& field) {
  for (const model::CapsField& f : caps.fields) {
    if (f.name == field && f.kind == "fixed" && !f.values.empty()) {
      return std::atoi(f.values.front().c_str());
    }
  }
  return 0;
}

// The pictures that leave this pad; nullopt: none do.
std::optional<Place> PicturesAt(Catalog& catalog, const PadReport& pad) {
  const auto key = model::SrcFromText(pad.element, pad.identity);
  if (!pad.is_src || !key || !pad.caps.starts_with("video/x-raw")) {
    return std::nullopt;
  }
  const auto read = catalog.Caps(pad.caps);
  const auto* caps = std::get_if<model::ParsedCaps>(&read);
  if (!caps || caps->structures.empty()) return std::nullopt;
  const model::CapsStructure& first = caps->structures.front();
  Place place{*key, "", {NumberIn(first, "width"), NumberIn(first, "height")}};
  if (place.size.width <= 0 || place.size.height <= 0) return std::nullopt;
  if (!first.features.empty()) place.memory = first.features.front();
  if (place.memory == "memory:SystemMemory") place.memory.clear();
  place.cameras = std::max(1, NumberIn(first, "batch-size"));
  return place;
}

std::variant<Place, std::string> PlaceOf(Catalog& catalog,
                                         const model::Plan& plan,
                                         const std::vector<PadReport>& pads,
                                         const std::string& element) {
  std::map<model::SrcPadKey, Place> places;
  for (const PadReport& pad : pads) {
    if (const auto place = PicturesAt(catalog, pad)) {
      places.emplace(place->pad, *place);
    }
  }
  const auto out_of = [&](const std::string& name) -> const Place* {
    for (const auto& [pad, place] : places) {
      if (pad.element == name) return &place;
    }
    return nullptr;
  };
  const auto into = [&](const std::string& name) -> const Place* {
    for (const model::Plan::Link& link : plan.links) {
      const auto at = places.find(link.src);
      if (link.sink.element == name && at != places.end()) return &at->second;
    }
    return nullptr;
  };
  if (!element.empty()) {
    if (!plan.Find(element)) return "there is no element " + element;
    if (const Place* out = out_of(element)) return *out;
    if (const Place* in = into(element)) return *in;
    return "no pictures go through " + element +
           ": they are packed, or it is no video";
  }
  const std::vector<std::string> order = model::FlowOrder(plan);
  for (auto name = order.rbegin(); name != order.rend(); ++name) {
    if (const Place* out = out_of(*name)) return *out;
    if (const Place* in = into(*name)) return *in;
  }
  return std::string("no pictures go through this pipeline");
}

// No side longer than kLongestSide, and even, as JPEG's colours want it.
Size Shrunk(Size size, int limit = kLongestSide) {
  const double by = std::min(
      1.0, static_cast<double>(limit) / std::max(size.width, size.height));
  const auto side = [&](int of) {
    return std::max(2, static_cast<int>(std::lround(of * by / 2)) * 2);
  };
  return {side(size.width), side(size.height)};
}

std::string SizeCaps(Size size) {
  return "video/x-raw,width=" + std::to_string(size.width) +
         ",height=" + std::to_string(size.height);
}

// The plan with other ends and a branch more.
class Changed {
 public:
  explicit Changed(model::Plan plan) : plan_(std::move(plan)) {}

  std::string Add(const std::string& factory,
                  std::map<std::string, std::string> props = {}) {
    std::string name = "glimpse_" + factory;
    while (plan_.Find(name)) name += "x";
    plan_.elements.push_back({name, factory, std::move(props), {}});
    return name;
  }

  void Connect(const model::SrcPadKey& from, const std::string& to,
               const std::string& caps = "") {
    plan_.links.push_back({from, {to, "sink"}, caps, {}});
  }

  // Where the pipeline ends, only the time is kept.
  void EndQuietly(Catalog& catalog, const std::vector<PadReport>& pads,
                  bool inspecting = false) {
    std::vector<model::Plan::Element> kept, ends;
    for (const model::Plan::Element& e : plan_.elements) {
      const auto info = catalog.Factory(e.factory);
      const auto* known = std::get_if<model::FactoryInfo>(&info);
      (known && known->entry.is_sink ? ends : kept).push_back(e);
    }
    plan_.elements = std::move(kept);
    for (const model::Plan::Element& end : ends) {
      std::map<std::string, std::string> props{{"sync", "true"}};
      for (const char* same : {"sync", "async"}) {
        const auto set = end.props.find(same);
        if (set != end.props.end()) props[same] = set->second;
      }
      // At its own speed: of a film that runs through as fast as it can, each
      // place would show other frames.
      if (inspecting) props = {{"sync", "true"}, {"async", "false"}};
      for (model::Plan::Link& link : plan_.links) {
        if (link.sink.element != end.name) continue;
        link.sink = {Add("fakesink", props), "sink"};
        link.sink_pad_props.clear();
      }
    }
    for (const PadReport& pad : pads) {
      const auto key = model::SrcFromText(pad.element, pad.identity);
      if (inspecting && pad.spare) continue;
      if (pad.is_src && !pad.linked && key && plan_.Find(pad.element)) {
        Connect(*key,
                Add("fakesink", {{"sync", "true"},
                                 {"async", inspecting ? "false" : "true"}}));
      }
    }
    std::erase_if(plan_.params, [&](const model::Plan::Param& p) {
      return !plan_.Find(p.element);
    });
  }

  // Everything goes on as it did; a second way leads to the files.
  std::string Branch(const Place& place, Size picture,
                     const std::string& files) {
    const std::string tee = Add("tee");
    plan_.elements.back().request_src = {{"src_%u", 2}};
    const auto link =
        std::find_if(plan_.links.begin(), plan_.links.end(),
                     [&](const auto& l) { return l.src == place.pad; });
    if (link == plan_.links.end()) return {};  // each output has one by now
    const std::string caps = std::exchange(link->caps, "");
    // Behind DeepStream videoscale may crash, off the card too.
    const bool by_card =
        place.memory == "memory:NVMM" ||
        (place.memory.empty() && IsMarked(plan_, place.pad.element));
    // The look comes first, and by the card in the same step: what follows may
    // draw into this very picture, as nvdsosd does.
    link->src = {tee, "src_%u", 1};
    Connect(place.pad, tee, caps);
    at_ = {tee, "src_%u", 0};
    const auto wait = [&] {
      Then("queue", {{"leaky", "downstream"},
                     {"max-size-buffers", files.empty() ? "4" : "1"},
                     {"max-size-bytes", "0"},
                     {"max-size-time", "0"}});
    };
    if (!by_card) wait();
    if (!files.empty()) {
      Then("videorate", {{"drop-only", "true"}, {"max-rate", kPerSecond}});
    }
    if (by_card) {
      if (place.cameras > 1) {
        const Grid grid = GridFor(place.cameras);
        Then("nvmultistreamtiler",
             {{"columns", std::to_string(grid.columns)},
              {"rows", std::to_string(grid.rows)},
              {"width", std::to_string(picture.width)},
              {"height", std::to_string(picture.height)}});
      }
      Then("nvvideoconvert");
      next_ = SizeCaps(picture);
      wait();
    } else if (place.memory == "memory:GLMemory") {
      Then("gldownload");
    } else if (place.memory == "memory:CUDAMemory") {
      Then("cudadownload");
    }
    Then("videoconvert");
    if (!by_card && picture.width != place.size.width) {
      Then("videoscale");
      next_ = SizeCaps(picture);
    }
    Then("jpegenc");
    if (files.empty()) return at_.element;
    Then("multifilesink", {{"location", files},
                           {"max-files", "3"},
                           {"async", "false"},
                           {"sync", "false"}});
    return {};
  }

  const model::Plan& Made() const { return plan_; }

 private:
  void Then(const std::string& factory,
            std::map<std::string, std::string> props = {}) {
    const std::string name = Add(factory, std::move(props));
    Connect(at_, name, std::exchange(next_, ""));
    at_ = {name, "src", -1};
  }

  model::Plan plan_;
  model::SrcPadKey at_;  // the branch's end so far
  std::string next_;     // caps for the link that leaves it
};

struct Quiet : RunObserver {
  void Log(const std::string&) override {}
  void Finished(const RunResult&) override {}
};

// The last one that is written to its end.
std::string LastIn(const std::string& folder) {
  std::vector<std::string> files = os::FilesIn(folder, ".jpg");
  while (!files.empty()) {
    std::string bytes = os::ReadFile(files.back()).value_or("");
    if (bytes.ends_with(kJpegEnd)) return bytes;
    files.pop_back();
  }
  return "";
}

}  // namespace

std::vector<std::string> VideoOutputs(Catalog& catalog,
                                      const std::vector<PadReport>& pads) {
  std::vector<std::string> names;
  for (const auto& pad : pads) {
    if (const auto place = PicturesAt(catalog, pad)) {
      names.push_back(model::DisplayName(place->pad));
    }
  }
  return names;
}

std::vector<std::string> Around(const model::Plan& plan,
                                const std::vector<std::string>& outputs,
                                const std::vector<std::string>& chosen) {
  const auto of = [](const std::string& output, const std::string& element) {
    return output.starts_with(element + ".");
  };
  std::set<std::string> wanted;
  for (const std::string& one : chosen) {
    for (const std::string& output : outputs) {
      if (output == one || of(output, one)) wanted.insert(output);
    }
    if (chosen.size() > 1) continue;  // these, and no others
    for (const model::Plan::Link& link : plan.links) {
      const std::string from = model::DisplayName(link.src);
      if (link.sink.element == one) wanted.insert(from);
      if (from != one) continue;
      for (const std::string& output : outputs) {
        if (of(output, link.sink.element)) wanted.insert(output);
      }
    }
  }
  std::vector<std::string> in_order;
  for (const std::string& element : model::FlowOrder(plan)) {
    std::ranges::copy_if(
        outputs, std::back_inserter(in_order),
        [&](const auto& output) { return of(output, element); });
  }
  std::vector<std::string> first;
  std::ranges::copy_if(
      in_order, std::back_inserter(first),
      [&](const auto& output) { return wanted.contains(output); });
  if (first.empty() && !in_order.empty()) {
    first = {in_order.front()};
    if (in_order.size() > 1) first.push_back(in_order.back());
  }
  if (first.size() > kMostPlaces) first.resize(kMostPlaces);
  return first;
}

std::variant<Inspection, std::string> Inspect(
    Catalog& catalog, const model::Plan& plan,
    const std::vector<PadReport>& pads,
    const std::vector<std::string>& outputs) {
  if (outputs.empty() || outputs.size() > kMostPlaces) {
    return "Choose one to four video outputs.";
  }
  Changed changed(plan);
  changed.EndQuietly(catalog, pads, true);
  RunOptions options;
  std::map<std::string, Place> choices;
  for (const auto& pad : pads) {
    if (const auto at = PicturesAt(catalog, pad)) {
      choices.emplace(model::DisplayName(at->pad), *at);
    }
  }
  std::string all;
  for (const auto& [name, place] : choices) {
    all += (all.empty() ? "" : ", ") + name;
  }
  for (const auto& name : outputs) {
    if (std::count(outputs.begin(), outputs.end(), name) > 1) {
      return "Choose " + name + " only once.";
    }
    const auto it = choices.find(name);
    if (it == choices.end()) {
      return name + " gives no unpacked video. " +
             (all.empty() ? "No output of this pipeline does."
                          : "These do: " + all);
    }
    const Place& at = it->second;
    const Grid grid = GridFor(at.cameras);
    const auto size =
        Shrunk({at.size.width * grid.columns, at.size.height * grid.rows}, 480);
    auto end = changed.Branch(at, size, "");
    if (end.empty()) return "No video link at " + name;
    options.previews.push_back(end);
  }
  return Inspection{changed.Made(), options};
}

std::variant<Glimpse, std::string> Look(Engine& engine, const model::Plan& plan,
                                        const std::vector<PadReport>& pads,
                                        const Sight& sight,
                                        const std::function<bool()>& stop) {
  const auto found = PlaceOf(engine, plan, pads, sight.element);
  if (const auto* why = std::get_if<std::string>(&found)) return *why;
  const Place& place = std::get<Place>(found);
  const Grid grid = GridFor(place.cameras);
  const Size picture =
      Shrunk({place.size.width * grid.columns, place.size.height * grid.rows});

  const os::TempFolder folder("gps-glimpse");
  if (folder.path().empty()) {
    return std::string("there is no room for a temporary file");
  }
  Changed changed(plan);
  changed.EndQuietly(engine, pads);
  changed.Branch(place, picture, folder.path() + "/%08d.jpg");

  const os::Moment began = os::Now();
  std::optional<os::Moment> first;
  RunHandle run =
      engine.Run(changed.Made(), {}, RunOptions{}, std::make_shared<Quiet>());
  const auto enough = [&] {
    if (stop()) return true;
    if (first) return os::MsSince(*first) >= sight.after_ms;
    if (!os::FilesIn(folder.path(), ".jpg").empty()) first = os::Now();
    return !first && os::MsSince(began) >= kNoneMs;
  };
  const RunResult result = run.WaitUntil(
      [&] {
        if (!enough()) return false;
        run.Stop();  // and once more by WaitUntil(): it is cut off where it
                     // is, for nothing it does is kept
        return true;
      },
      policy::kStopPollMs);

  Glimpse out{LastIn(folder.path()), place.pad.element, picture.width,
              picture.height, place.cameras};
  if (!out.jpeg.empty()) return out;
  if (!result.message.empty()) return result.message;
  return "no picture came out of " + place.pad.element;
}

}  // namespace gps::engine
