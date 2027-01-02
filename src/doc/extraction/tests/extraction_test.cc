// extraction_test.cc – a template made of some boxes, and used in their place.
// SPDX-License-Identifier: MIT
#include "doc/extraction/extraction.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "doc/editrules/editrules.h"
#include "doc/session/session.h"
#include "engine/api/tests/fake.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

namespace doc = gps::doc;
namespace model = gps::model;
namespace os = gps::os;
using doc::Session;
using gps::testing::Contains;
using model::Graph;

namespace {

gps::testing::FakeEngine g_engine;

struct Place {
  os::TempFolder home{"gps-extraction"};
  std::string library = home.path() + "/library";
  std::string project = home.path() + "/project";
};

// Two cameras into a muxer, a detector with its file, a tee: to the screen and
// to a recording.
const char* const kWall = R"([gstpipestudio]
version=1
next=20

[element:a]
factory=camera

[element:b]
factory=camera

[element:mux]
factory=mux

[element:find]
factory=nvinfer
prop.config-file-path=detector.txt
prop.interval=2

[element:tee]
factory=tee
request.src_%u=2

[element:show]
factory=sink

[element:q]
factory=queue

[element:keep]
factory=sink

[link:0]
src=a
srcpad=src
sink=mux
sinkpad=sink_%u

[link:1]
src=b
srcpad=src
sink=mux
sinkpad=sink_%u

[link:2]
src=mux
srcpad=src
sink=find
sinkpad=sink
caps=video/x-raw(memory:NVMM)

[link:3]
src=find
srcpad=src
sink=tee
sinkpad=sink

[link:4]
src=tee
srcpad=src_%u#0
sink=show
sinkpad=sink

[link:5]
src=tee
srcpad=src_%u#1
sink=q
sinkpad=sink

[link:6]
src=q
srcpad=src
sink=keep
sinkpad=sink

[expose:skip]
target=find.interval
)";

// What is played, without the elements' names: each link by the factories at
// its ends, and which of a muxer's inputs it is.
std::string Played(const Session& session) {
  const auto answer = session.Plan();
  const auto* plan = std::get_if<model::Plan>(&answer);
  if (!plan) return std::get<std::string>(answer);
  std::map<model::SinkPadKey, int> given;
  std::multiset<std::string> links;
  for (const model::Plan::Link& l : plan->links) {
    const auto* from = plan->Find(l.src.element);
    std::string camera;
    for (const auto& [name, value] : from->props) camera += value;
    links.insert(from->factory + camera + "." +
                 model::PadText({"", l.src.template_name, l.src.ordinal}) +
                 ">" + plan->Find(l.sink.element)->factory + "." + l.sink.name +
                 std::to_string(given[l.sink]++) + " " + l.caps);
  }
  for (const auto& p : plan->params) {
    links.insert(p.name + "=" + plan->Find(p.element)->factory + "." +
                 p.property);
  }
  std::string text;
  for (const std::string& l : links) text += l + "\n";
  return text;
}

std::string Joined(const std::vector<std::string>& all) {
  std::string text;
  for (const std::string& one : all) text += (text.empty() ? "" : " ") + one;
  return text;
}

// The wall, open, from a file of its own.
void Begin(const Place& at, Session& session) {
  const std::string file = at.project + "/wall.conf";
  GPS_CHECK(!os::WriteFileAtomic(file, kWall));
  const auto why = session.Open(file);
  GPS_CHECK(!why);
  if (why) std::puts(why->c_str());
}

std::string Said(const std::variant<doc::Extracted, std::string>& answer) {
  const auto* why = std::get_if<std::string>(&answer);
  return why ? *why : "";
}

void InTheirPlace(const Place& at) {
  std::puts("-- the detector and the tee become one box: the same is played");
  Session s(g_engine, {at.library});
  Begin(at, s);
  const std::string before = Played(s);

  const auto answer = doc::ExtractOf(s, {"find", "tee"});
  GPS_CHECK(std::holds_alternative<doc::Extract>(answer));
  const auto& extract = std::get<doc::Extract>(answer);
  GPS_CHECK_EQ(Joined(extract.elements), std::string("nvinfer tee"));
  GPS_CHECK_EQ(Joined(extract.inputs), std::string("find.sink"));
  GPS_CHECK_EQ(Joined(extract.outputs), std::string("tee.src_0 tee.src_1"));
  GPS_CHECK_EQ(Joined(extract.parameters), std::string("skip"));
  GPS_CHECK(!extract.not_in_place);

  const auto made = doc::MakeTemplate(
      s, {.boxes = {"find", "tee"}, .name = "Find & split", .in_place = true});
  GPS_CHECK_EQ(Said(made), std::string());
  const std::string box = std::get<doc::Extracted>(made).box;
  GPS_CHECK_EQ(box, std::string("Find___split_20"));
  GPS_CHECK(!s.graph().Find("find") && !s.graph().Find("tee") &&
            s.graph().elements().size() == 6);
  // Only where the detector's file is was written out.
  const std::string file = at.project + "/detector.txt";
  std::string after = Played(s);
  for (size_t i; (i = after.find(file)) != std::string::npos;) {
    after.replace(i, file.size(), "detector.txt");
  }
  GPS_CHECK_EQ(after, before);

  std::puts("-- as it is read back, and one step to undo");
  GPS_CHECK(!s.Save("", false));
  Session again(g_engine, {at.library});
  GPS_CHECK(!again.Open(s.path()));
  GPS_CHECK_EQ(Played(again), Played(s));
  s.Undo();
  GPS_CHECK_EQ(Played(s), before);
  s.Redo();

  std::puts("-- opened again: the elements are the document's own");
  const auto why = s.Edit([&](Graph& g) -> std::optional<std::string> {
    const auto added = doc::Editor(g, g_engine, s.templates()).Open(box);
    if (const auto* no = std::get_if<std::string>(&added)) return *no;
    GPS_CHECK(std::get<doc::Editor::Added>(added).names.size() == 2);
    return std::nullopt;
  });
  GPS_CHECK(!why && s.graph().templates().empty() &&
            s.graph().elements().size() == 8);
  GPS_CHECK_EQ(Played(s), Played(again));
}

void UsedElsewhere(const Place& at) {
  std::puts("-- another pipeline uses it: the file is found, both outputs too");
  Session s(g_engine, {at.library});
  std::string box;
  const auto why = s.Edit([&](Graph& g) -> std::optional<std::string> {
    doc::Editor e(g, g_engine, s.templates());
    const auto camera = std::get<doc::Editor::Added>(e.Add("camera", {}));
    const auto added = e.AddTemplate("Find & split", {{"skip", "7"}});
    if (const auto* no = std::get_if<std::string>(&added)) return *no;
    box = std::get<doc::Editor::Added>(added).names[0];
    if (auto no = e.Connect({camera.names[0], "", box, ""}, "")) return no;
    for (const char* pad : {"tee.src_%u#1", "tee.src_%u#0"}) {
      const auto sink = std::get<doc::Editor::Added>(e.Add("sink", {}));
      if (auto no = e.Connect({box, pad, sink.names[0], ""}, "")) return no;
    }
    const auto third = std::get<doc::Editor::Added>(e.Add("sink", {}));
    const auto no = e.Connect({box, "tee.src_%u#1", third.names[0], ""}, "");
    GPS_CHECK(no && Contains(*no, "linked already"));
    return e.Remove(third.names[0], false);
  });
  GPS_CHECK(!why);
  if (why) std::puts(why->c_str());
  const auto planned = s.Plan();
  const auto& plan = std::get<model::Plan>(planned);
  const auto find = std::ranges::find(plan.elements, std::string("nvinfer"),
                                      &model::Plan::Element::factory);
  GPS_CHECK(find != plan.elements.end());
  GPS_CHECK_EQ(find->props.at("config-file-path"),
               at.project + "/detector.txt");
  GPS_CHECK_EQ(find->props.at("interval"), std::string("7"));
}

void Nested(const Place& at) {
  std::puts("-- a template among the boxes: its elements are in the new one");
  Session s(g_engine, {at.library});
  Begin(at, s);
  GPS_CHECK_EQ(Said(doc::MakeTemplate(
                   s, {.boxes = {"find"}, .name = "inner", .in_place = true})),
               std::string());
  const std::string before = Played(s);
  const std::string inner = s.graph().templates()[0].id;
  GPS_CHECK_EQ(Said(doc::MakeTemplate(s, {.boxes = {inner, "tee", "q"},
                                          .name = "outer",
                                          .in_place = true})),
               std::string());
  GPS_CHECK_EQ(Played(s), before);
  GPS_CHECK(s.graph().templates().size() == 1);
}

void Kept(const Place& at) {
  std::puts("-- only kept: the document stays; none chosen is all of it");
  Session s(g_engine, {at.library});
  Begin(at, s);
  GPS_CHECK_EQ(
      Said(doc::MakeTemplate(s, {.boxes = {"mux", "find"}, .name = "part"})),
      std::string());
  GPS_CHECK(!s.modified());
  GPS_CHECK_EQ(Said(doc::MakeTemplate(s, {.boxes = {}, .name = "whole"})),
               std::string());
  const auto whole = s.templates()("whole");
  GPS_CHECK(std::get<Graph>(whole).elements().size() == 8);
  GPS_CHECK(!s.modified());
}

void Forgotten(const Place& at) {
  std::puts("-- a box between two of them: it is said; the same is played");
  Session s(g_engine, {at.library});
  Begin(at, s);
  const auto extract =
      std::get<doc::Extract>(doc::ExtractOf(s, {"mux", "tee"}));
  GPS_CHECK_EQ(Joined(extract.between), std::string("find"));
  GPS_CHECK(!extract.not_in_place);
  GPS_CHECK(std::get<doc::Extract>(doc::ExtractOf(s, {"mux", "find", "tee"}))
                .between.empty());
  const std::string before = Played(s);
  GPS_CHECK_EQ(
      Said(doc::MakeTemplate(
          s, {.boxes = {"mux", "tee"}, .name = "around", .in_place = true})),
      std::string());
  GPS_CHECK_EQ(Played(s), before);
}

void Refused(const Place& at) {
  std::puts("-- what cannot be, and nothing changed");
  Session s(g_engine, {at.library});
  Begin(at, s);
  // b would be the first of the muxer's inputs.
  const auto extract = std::get<doc::Extract>(doc::ExtractOf(s, {"b", "mux"}));
  GPS_CHECK(extract.not_in_place &&
            Contains(*extract.not_in_place, "the inputs of mux"));
  GPS_CHECK(Contains(
      Said(doc::MakeTemplate(
          s, {.boxes = {"b", "mux"}, .name = "late", .in_place = true})),
      "numbered another way"));
  GPS_CHECK(!os::Exists(at.library + "/late.conf") && !s.modified());
  const std::string before = Played(s);
  GPS_CHECK_EQ(
      Said(doc::MakeTemplate(
          s, {.boxes = {"a", "mux"}, .name = "early", .in_place = true})),
      std::string());
  GPS_CHECK_EQ(Played(s), before);
  s.Undo();

  GPS_CHECK(
      Contains(Said(doc::MakeTemplate(s, {.boxes = {"a"}, .name = "early"})),
               "already"));
  GPS_CHECK_EQ(Said(doc::MakeTemplate(
                   s, {.boxes = {"a"}, .name = "early", .overwrite = true})),
               std::string());
  GPS_CHECK(Contains(Said(doc::MakeTemplate(s, {.boxes = {"a"}, .name = ""})),
                     "no name"));
  GPS_CHECK(Contains(
      Said(doc::MakeTemplate(s, {.boxes = {"nobody"}, .name = "none"})),
      "nothing"));

  std::puts("-- a project's own copy of that name would be used instead");
  GPS_CHECK(!os::WriteFileAtomic(at.project + "/templates/own.conf", kWall));
  const auto own = Said(doc::MakeTemplate(
      s, {.boxes = {"a"}, .name = "own", .overwrite = true, .in_place = true}));
  GPS_CHECK(Contains(own, "choose another name"));
}

}  // namespace

int main() {
  const Place at;
  g_engine.Knows("camera", "<src");
  g_engine.Knows("sink", "sink");
  g_engine.Knows("queue", "sink|<src");
  g_engine.Knows("mux", "sink_%u?|<src");
  g_engine.Knows("nvinfer", "sink|<src", {"config-file-path", "interval"});
  g_engine.Knows("tee", "sink|<src_%u?");
  GPS_CHECK(!os::WriteFileAtomic(at.project + "/detector.txt", "[property]\n"));
  InTheirPlace(at);
  UsedElsewhere(at);
  Nested(at);
  Kept(at);
  Forgotten(at);
  Refused(at);
  return gps::testing::Finish("extraction_test");
}
