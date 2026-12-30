// planning_test.cc – which part of a document runs.
// SPDX-License-Identifier: MIT
#include "doc/planning/planning.h"

#include <cstddef>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
using gps::testing::Contains;

namespace {

model::Graph Document() {
  model::Graph g;
  g.SetHeader({"demo", true, 3, 2, ""});
  g.Add(model::Graph::Element{"src",
                              "videotestsrc",
                              "t1",
                              {{"num-buffers", "3"}},
                              {},
                              {{"sink_%u", 2}}});
  g.Add(model::Graph::Element{"out", "fakesink", "", {}, {}, {}});
  g.Add(model::Graph::Link{{"src", "src"}, {"out", "sink"}, "video/x-raw", {}});
  g.Add(model::Graph::Expose{"frames", "src", "num-buffers"});
  g.Add(model::Graph::Template{"t1",
                               {{"template", "Source"}, {"revision", "1"}}});
  return g;
}

}  // namespace

int main() {
  // Presentation goes, the rest stays as it is; a copy whose members are
  // present is bookkeeping only.
  auto r = doc::PlanOf(Document());
  GPS_CHECK(std::holds_alternative<model::Plan>(r));
  const model::Plan p = std::get<model::Plan>(r);
  GPS_CHECK_EQ(p.elements.size(), size_t(2));
  GPS_CHECK_EQ(p.elements[0].props.at("num-buffers"), std::string("3"));
  GPS_CHECK(p.links[0].src == (model::SrcPadKey{"src", "src"}));
  GPS_CHECK_EQ(p.links[0].caps, std::string("video/x-raw"));
  GPS_CHECK(p.params[0] ==
            (model::Plan::Param{"frames", "src", "num-buffers"}));

  // A template copy with no members is a reference: PlanOf refuses it until
  // doc.templates opened it.
  model::Graph ref = Document();
  ref.Add(model::Graph::Template{"t2", {{"template", "Blur"}}});
  auto refused = doc::PlanOf(ref);
  GPS_CHECK(
      std::holds_alternative<model::PlanError>(refused) &&
      Contains(std::get<model::PlanError>(refused).message, "template Blur"));

  // The structure rules are applied.
  model::Graph cyc = Document();
  cyc.Add(model::Graph::Link{{"out", "src"}, {"src", "sink"}, "", {}});
  auto bad = doc::PlanOf(cyc);
  GPS_CHECK(std::holds_alternative<model::PlanError>(bad) &&
            Contains(std::get<model::PlanError>(bad).message, "cycle"));

  // An unsaved document has no folder: references are looked for in the
  // libraries only.
  auto open = doc::PlanOfDocument(ref, "", {"/nowhere"});
  GPS_CHECK(std::holds_alternative<std::string>(open) &&
            Contains(std::get<std::string>(open),
                     "template Blur: not found in /nowhere"));
  GPS_CHECK(std::holds_alternative<model::Plan>(
      doc::PlanOfDocument(Document(), "", {})));

  // A file named without its folder is the one beside the document; what is
  // written, a folder and any other text stay as they are.
  const gps::os::TempFolder dir("gps-planning");
  for (const char* name : {"model.txt", "in.mp4", "out.mp4"}) {
    GPS_CHECK(!gps::os::WriteFileAtomic(dir.path() + "/" + name, "x"));
  }
  GPS_CHECK(!gps::os::MakeFolder(dir.path() + "/labels"));
  model::Plan files;
  files.elements = {{"in", "filesrc", {{"location", "in.mp4"}}, {}},
                    {"find",
                     "nvinfer",
                     {{"config-file-path", "model.txt"},
                      {"labels", "labels"},
                      {"other", "/x/model.txt"}},
                     {}},
                    {"out", "filesink", {{"location", "out.mp4"}}, {}}};
  files.links = {{{"in", "src"}, {"find", "sink"}, "", {}},
                 {{"find", "src"}, {"out", "sink"}, "", {}}};
  model::Plan placed = doc::Placed(files, dir.path());
  GPS_CHECK_EQ(placed.elements[0].props.at("location"), dir.path() + "/in.mp4");
  GPS_CHECK_EQ(placed.elements[1].props.at("config-file-path"),
               dir.path() + "/model.txt");
  placed.elements[0].props = files.elements[0].props;
  placed.elements[1].props["config-file-path"] = "model.txt";
  GPS_CHECK(placed == files);
  GPS_CHECK(doc::Placed(files, "") == files);

  // What a source leads to: the rest goes, with its links and parameters.
  model::Graph loose = Document();
  loose.Add(model::Graph::Element{"mix", "compositor", "", {}, {}, {}});
  loose.Add(model::Graph::Element{"far", "fakesink", "", {}, {}, {}});
  loose.Add(model::Graph::Link{{"mix", "src"}, {"far", "sink"}, "", {}});
  loose.Add(model::Graph::Expose{"drop", "far", "sync"});
  const auto is_source = [](const std::string& factory) {
    return factory == "videotestsrc";
  };
  GPS_CHECK(
      doc::Reached(std::get<model::Plan>(doc::PlanOf(loose)), is_source) == p);
  GPS_CHECK(doc::Reached(p, [](const std::string&) { return false; }) ==
            model::Plan{});

  // SelectPlayed keeps the source-reached subgraph and names what was left out,
  // or keeps a sourceless part whole.
  const model::Plan loose_plan = std::get<model::Plan>(doc::PlanOf(loose));
  const doc::SelectedPlan played = doc::SelectPlayed(loose_plan, is_source);
  GPS_CHECK(played.plan == p);
  GPS_CHECK(played.left == std::vector<std::string>({"mix", "far"}));
  const doc::SelectedPlan part =
      doc::SelectPlayed(p, [](const std::string&) { return false; });
  GPS_CHECK(part.plan == p && part.left.empty());

  // SelectOnly extracts an explicit subgraph, its internal links and params,
  // and refuses missing or empty selections.
  model::Graph harness;
  harness.Add(model::Graph::Element{"s", "videotestsrc", "", {}, {}, {}});
  harness.Add(model::Graph::Element{"f", "identity", "", {}, {}, {}});
  harness.Add(model::Graph::Element{"k", "fakesink", "", {}, {}, {}});
  harness.Add(model::Graph::Link{{"s", "src"}, {"f", "sink"}, "", {}});
  harness.Add(model::Graph::Link{{"f", "src"}, {"k", "sink"}, "", {}});
  harness.Add(model::Graph::Expose{"silent", "f", "silent"});
  harness.Add(model::Graph::Expose{"frames", "s", "num-buffers"});
  const model::Plan harness_plan = std::get<model::Plan>(doc::PlanOf(harness));
  const auto only_filter = doc::SelectOnly(harness_plan, {"f"});
  GPS_CHECK(std::holds_alternative<doc::SelectedPlan>(only_filter));
  const auto& sel = std::get<doc::SelectedPlan>(only_filter);
  GPS_CHECK_EQ(sel.plan.elements.size(), size_t(1));
  GPS_CHECK_EQ(sel.plan.elements[0].name, std::string("f"));
  GPS_CHECK(sel.plan.links.empty());
  GPS_CHECK_EQ(sel.plan.params.size(), size_t(1));
  GPS_CHECK_EQ(sel.plan.params[0].name, std::string("silent"));
  GPS_CHECK(sel.left == std::vector<std::string>({"s", "k"}));
  const auto two = doc::SelectOnly(harness_plan, {"s,f"});
  GPS_CHECK(std::holds_alternative<doc::SelectedPlan>(two));
  GPS_CHECK_EQ(std::get<doc::SelectedPlan>(two).plan.links.size(), size_t(1));
  GPS_CHECK(std::holds_alternative<std::string>(
      doc::SelectOnly(harness_plan, {"missing"})));
  GPS_CHECK(
      std::holds_alternative<std::string>(doc::SelectOnly(harness_plan, {""})));

  // SelectTarget dispatches --played, --only, and whole via engine::Catalog.
  gps::testing::FakeEngine fake;
  fake.Knows("videotestsrc", "<src");
  fake.Knows("compositor", "sink|<src");
  fake.Knows("fakesink", "sink|");
  const auto via_played = doc::SelectTarget(loose_plan, fake, true, {});
  GPS_CHECK(std::holds_alternative<doc::SelectedPlan>(via_played));
  GPS_CHECK(std::get<doc::SelectedPlan>(via_played).plan == p);
  GPS_CHECK(std::get<doc::SelectedPlan>(via_played).left ==
            std::vector<std::string>({"mix", "far"}));
  const auto via_only = doc::SelectTarget(harness_plan, fake, false, {"f"});
  GPS_CHECK(std::holds_alternative<doc::SelectedPlan>(via_only) &&
            std::get<doc::SelectedPlan>(via_only).plan.elements.size() == 1U);
  const auto whole_target = doc::SelectTarget(harness_plan, fake, false, {});
  GPS_CHECK(std::holds_alternative<doc::SelectedPlan>(whole_target) &&
            std::get<doc::SelectedPlan>(whole_target).plan == harness_plan);
  return gps::testing::Finish("planning_test");
}
