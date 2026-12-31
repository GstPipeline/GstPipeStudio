// metadata_test.cc – who reads beside a picture what nobody before it wrote.
// SPDX-License-Identifier: MIT
#include "engine/metadata/metadata.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

using gps::engine::Diagnostic;
using gps::engine::FoundBehind;
using gps::engine::IsMarked;
using gps::engine::Mark;
using gps::engine::Unwritten;
using gps::engine::WhyItCrashed;
using gps::model::Plan;
using gps::model::SrcPadKey;
using gps::testing::Contains;

// One after the other, each named as its factory.
Plan Chain(const std::vector<std::string>& factories) {
  Plan p;
  for (const std::string& factory : factories) {
    if (!p.elements.empty()) {
      p.links.push_back(
          {{p.elements.back().name, "src", -1}, {factory, "sink"}, "", {}});
    }
    p.elements.push_back({factory, factory, {}, {}});
  }
  return p;
}

bool PutsIn(const Diagnostic& d, const std::string& behind,
            const std::string& factory) {
  return d.behind == SrcPadKey{behind, "src", -1} &&
         d.between == std::vector<std::string>{factory};
}

void InOrder() {
  std::puts("-- each finds what it reads: nothing is told");
  GPS_CHECK(Unwritten(Chain({"nvurisrcbin", "nvstreammux", "nvinfer",
                             "nvtracker", "nvdsanalytics", "nvdsosd",
                             "nvmultistreamtiler", "fakesink"}))
                .empty());
  GPS_CHECK(
      Unwritten(Chain({"nvmultiurisrcbin", "nvinfer", "nvdsosd"})).empty());
  GPS_CHECK(Unwritten(Chain({"videotestsrc", "x264enc", "filesink"})).empty());
  GPS_CHECK(Unwritten(Chain({"nvinfer"})).empty());  // led to by nothing yet
}

void NoBatch() {
  std::puts("-- without a batch: told once, at the first that reads it");
  auto found = Unwritten(Chain(
      {"nvurisrcbin", "nvvideoconvert", "nvinfer", "nvtracker", "nvdsosd"}));
  GPS_CHECK_EQ(found.size(), std::size_t{1});
  GPS_CHECK(found[0].is_error &&
            PutsIn(found[0], "nvvideoconvert", "nvstreammux") &&
            found[0].element == "nvinfer" &&
            Contains(found[0].message, "nvinfer takes its pictures in batch"));
  // It does not play so: that nothing is found either comes after it.
  found = Unwritten(Chain({"nvurisrcbin", "nvtracker", "nvdsosd"}));
  GPS_CHECK(found.size() == 1 && found[0].is_error);
}

void NothingFound() {
  std::puts("-- no model: what follows, draws and counts has nothing to do");
  auto found =
      Unwritten(Chain({"nvurisrcbin", "nvstreammux", "nvtracker", "nvdsosd"}));
  GPS_CHECK_EQ(found.size(), std::size_t{1});
  GPS_CHECK(!found[0].is_error && PutsIn(found[0], "nvstreammux", "nvinfer") &&
            Contains(found[0].message,
                     "nvtracker follows what a model finds, but there is no "
                     "model before it. It plays, and follows nothing."));
  // The model goes where each camera's picture is still whole.
  found = Unwritten(Chain({"nvurisrcbin", "nvstreammux", "nvmultistreamtiler",
                           "nvvideoconvert", "nvdsosd"}));
  GPS_CHECK(found.size() == 1 && PutsIn(found[0], "nvstreammux", "nvinfer"));

  std::puts("-- the model comes too late: another one does not help");
  found = Unwritten(
      Chain({"nvurisrcbin", "nvstreammux", "nvtracker", "nvinfer", "nvdsosd"}));
  GPS_CHECK(found.size() == 1 && found[0].element == "nvtracker" &&
            found[0].between.empty() &&
            Contains(found[0].message, "nvinfer comes only after it"));

  std::puts("-- one that draws a clock has something to draw");
  Plan clock = Chain({"nvurisrcbin", "nvstreammux", "nvdsosd"});
  GPS_CHECK_EQ(Unwritten(clock).size(), std::size_t{1});
  clock.elements[2].props["display-clock"] = "true";
  GPS_CHECK(Unwritten(clock).empty());
}

void AsSet() {
  std::puts("-- what an element reads because of how it is set");
  const Plan lines =
      Chain({"nvurisrcbin", "nvstreammux", "nvinfer", "nvdsanalytics"});
  GPS_CHECK(Unwritten(lines).empty());
  const auto found = Unwritten(lines, {{"nvdsanalytics", Mark::kFollowed,
                                        "counts", "who crosses a line"}});
  GPS_CHECK(found.size() == 1 && PutsIn(found[0], "nvinfer", "nvtracker") &&
            Contains(found[0].message,
                     "counts who crosses a line, but nothing before it follows "
                     "each of them from picture to picture"));
}

void Strangers() {
  std::puts("-- one that nobody here knows may write anything");
  const Plan own = Chain({"nvurisrcbin", "nvstreammux", "myfinder", "nvdsosd"});
  GPS_CHECK_EQ(Unwritten(own).size(), std::size_t{1});
  GPS_CHECK(Unwritten(own, {}, {"myfinder", "nvurisrcbin"}).empty());
  // Behind the one that misses it, it does not help.
  const Plan late = Chain({"nvurisrcbin", "nvstreammux", "nvdsosd", "mine"});
  GPS_CHECK_EQ(Unwritten(late, {}, {"mine"}).size(), std::size_t{1});
}

void LastOnes() {
  std::puts("-- behind what everything that is found is on the picture");
  Plan ways;
  ways.elements = {{"cam", "nvurisrcbin", {}, {}},
                   {"a", "nvinfer", {}, {}},
                   {"follow", "nvtracker", {}, {}},
                   {"kind", "nvinfer", {}, {}},
                   {"t", "tee", {}, {}},
                   {"b", "nvinfer", {}, {}},
                   {"out", "fakesink", {}, {}}};
  const auto link = [&ways](const char* from, const char* to) {
    ways.links.push_back({{from, "src", -1}, {to, "sink"}, "", {}});
  };
  link("cam", "t");
  link("t", "a");
  link("a", "follow");
  link("follow", "kind");
  link("kind", "out");
  link("t", "b");
  GPS_CHECK(FoundBehind(ways) == (std::vector<std::string>{"kind", "b"}));
  GPS_CHECK(FoundBehind(Plan{}).empty());
}

void OffTheCard() {
  std::puts("-- what DeepStream wrote goes along, and who cannot take it");
  Plan p = Chain({"nvurisrcbin", "nvstreammux", "nvvideoconvert", "queue",
                  "videoscale", "fakesink"});
  GPS_CHECK(!IsMarked(p, "nvurisrcbin"));
  GPS_CHECK(IsMarked(p, "nvstreammux") && IsMarked(p, "queue"));
  GPS_CHECK(!WhyItCrashed(p, "queue") && !WhyItCrashed(p, "nobody"));
  auto why = WhyItCrashed(p, "videoscale");
  GPS_CHECK(why && why->is_error && why->element == "videoscale");
  GPS_CHECK(why && why->between.empty());  // nobody says which size
  p.links.back().caps = "video/x-raw,width=320,height=180";
  why = WhyItCrashed(p, "videoscale");
  GPS_CHECK(why && why->between == std::vector<std::string>{"nvvideoconvert"});
  GPS_CHECK(why && why->behind && why->behind->element == "queue");
  GPS_CHECK(why && why->caps == p.links.back().caps);
  // A camera alone, on the card or not, has nothing beside its pictures.
  const Plan plain = Chain({"nvurisrcbin", "nvvideoconvert", "videoscale"});
  GPS_CHECK(!WhyItCrashed(plain, "videoscale"));
}

}  // namespace

int main() {
  InOrder();
  NoBatch();
  NothingFound();
  AsSet();
  Strangers();
  LastOnes();
  OffTheCard();
  return gps::testing::Finish("metadata_test");
}
