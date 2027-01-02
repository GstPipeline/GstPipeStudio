// glimpse_test.cc – pictures out of pipelines that really play: the last place
// with one, a place by name, an output that leads nowhere, several at once; and
// that the file the pipeline would write is not there afterwards.
// SPDX-License-Identifier: MIT
#include "engine/glimpse/glimpse.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/local/local.h"
#include "gst/base/init.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace engine = gps::engine;
namespace os = gps::os;
using gps::model::Plan;

namespace {

// Each leads to the next.
Plan Row(std::vector<Plan::Element> elements) {
  Plan plan;
  for (Plan::Element& e : elements) {
    if (!plan.elements.empty()) {
      plan.links.push_back(
          {{plan.elements.back().name, "src", -1}, {e.name, "sink"}, "", {}});
    }
    plan.elements.push_back(std::move(e));
  }
  return plan;
}

std::variant<engine::Glimpse, std::string> See(engine::Engine& played,
                                               const Plan& plan,
                                               const engine::Sight& sight) {
  const engine::Report report =
      played.Validate(plan, {}, engine::CancelToken());
  return engine::Look(played, plan, report.pads, sight, [] { return false; });
}

void Is(const std::variant<engine::Glimpse, std::string>& seen,
        const std::string& element, int width, int height) {
  const auto* picture = std::get_if<engine::Glimpse>(&seen);
  GPS_CHECK(picture != nullptr);
  if (picture == nullptr) {
    std::printf("   %s\n", std::get<std::string>(seen).c_str());
    return;
  }
  GPS_CHECK(picture->jpeg.starts_with("\xFF\xD8") &&
            picture->jpeg.size() > 1000);
  GPS_CHECK_EQ(picture->element, element);
  GPS_CHECK_EQ(picture->width, width);
  GPS_CHECK_EQ(picture->height, height);
}

}  // namespace

int main(int argc, char** argv) {
  std::string why;
  if (!gps::gst::Init(&argc, &argv, &why)) return 1;
  engine::LocalEngine engine;
  const os::TempFolder folder("glimpse-test");
  const std::string file = folder.path() + "/out.avi";

  std::puts("-- the last place with pictures is before they are packed");
  Plan record = Row({{"camera", "videotestsrc", {{"is-live", "true"}}, {}},
                     {"turn", "videoflip", {{"method", "clockwise"}}, {}},
                     {"pack", "jpegenc", {}, {}},
                     {"box", "avimux", {}, {}},
                     {"file", "filesink", {{"location", file}}, {}}});
  record.links[0].caps = "video/x-raw,width=2048,height=1024";
  record.links[3].src = {"box", "src", -1};
  record.links[2].sink = {"box", "video_%u"};
  record.params = {{"where", "file", "location"}};
  Is(See(engine, record, {"", 300}), "turn", 512, 1024);
  GPS_CHECK(!os::Exists(file));

  std::puts("-- a place by its name; of an end, what goes in");
  Is(See(engine, record, {"camera", 0}), "camera", 1024, 512);
  const Plan shown = Row({{"camera", "videotestsrc", {}, {}},
                          {"screen", "fakesink", {{"sync", "true"}}, {}}});
  Is(See(engine, shown, {"screen", 0}), "camera", 320, 240);

  std::puts("-- not finished yet: the output leads nowhere");
  Is(See(engine, Row({{"camera", "videotestsrc", {}, {}}}), {"", 0}), "camera",
     320, 240);

  std::puts("-- a short one: its last picture");
  const Plan brief =
      Row({{"camera", "videotestsrc", {{"num-buffers", "3"}}, {}},
           {"screen", "fakesink", {}, {}}});
  Is(See(engine, brief, {"", 30'000}), "camera", 320, 240);

  std::puts("-- there is none, and why");
  const auto no = [&](const Plan& plan, const std::string& element) {
    const auto seen = See(engine, plan, {element, 0});
    const auto* said = std::get_if<std::string>(&seen);
    return said ? *said : "";
  };
  GPS_CHECK_EQ(no(record, "box"),
               std::string("no pictures go through box: they are packed, or it "
                           "is no video"));
  GPS_CHECK_EQ(no(record, "other"), std::string("there is no element other"));
  GPS_CHECK_EQ(no(Row({{"tone", "audiotestsrc", {{"num-buffers", "9"}}, {}},
                       {"end", "fakesink", {}, {}}}),
                  ""),
               std::string("no pictures go through this pipeline"));

  std::puts("-- several places at once: nothing is written, at its own speed");
  record.elements.back().props["sync"] = "false";
  const auto pads = engine.Validate(record, {}, engine::CancelToken()).pads;
  GPS_CHECK(engine::VideoOutputs(engine, pads) ==
            (std::vector<std::string>{"camera.src", "turn.src"}));
  const auto around = [&](const std::vector<std::string>& chosen) {
    return engine::Around(record, {"turn.src", "camera.src"}, chosen);
  };
  const std::vector<std::string> both{"camera.src", "turn.src"};
  GPS_CHECK(around({"turn"}) == both && around({"camera.src"}) == both);
  GPS_CHECK(around({}) == both && around({"file"}) == both);
  GPS_CHECK(around({"turn", "file"}) == std::vector<std::string>{"turn.src"});
  GPS_CHECK(around({"camera"}) == std::vector<std::string>{"camera.src"});
  const auto made =
      engine::Inspect(engine, record, pads, {"turn.src", "camera.src"});
  const auto* all = std::get_if<engine::Inspection>(&made);
  GPS_CHECK(all && all->options.previews.size() == 2);
  for (const Plan::Element& e : all ? all->plan.elements : record.elements) {
    GPS_CHECK(e.factory != "filesink");
    GPS_CHECK(e.factory != "fakesink" || e.props.at("sync") == "true");
  }
  const auto refused = [&](const std::vector<std::string>& outputs) {
    const auto answer = engine::Inspect(engine, record, pads, outputs);
    const auto* said = std::get_if<std::string>(&answer);
    return said ? *said : "";
  };
  GPS_CHECK_EQ(refused({}), std::string("Choose one to four video outputs."));
  GPS_CHECK_EQ(refused({"turn.src", "turn.src"}),
               std::string("Choose turn.src only once."));
  GPS_CHECK_EQ(refused({"pack.src"}),
               std::string("pack.src gives no unpacked video. These do: "
                           "camera.src, turn.src"));
  return gps::testing::Finish("glimpse_test");
}
