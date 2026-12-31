// remedy_test.cc – what the engine says of a trouble becomes an edit of the
// document that is its own.
// SPDX-License-Identifier: MIT
#include "doc/remedy/remedy.h"

#include <cstdio>
#include <optional>
#include <string>

#include "doc/editrules/editrules.h"
#include "engine/api/api.h"
#include "engine/api/tests/fake.h"
#include "engine/explain/explain.h"
#include "model/graph/graph.h"
#include "testing/check.h"

using gps::doc::Editor;
using gps::doc::PutBehind;
using gps::doc::Remedy;
using gps::doc::RemedyOf;
using gps::doc::RemedyOfMissing;
using gps::doc::SetTo;
using gps::model::Graph;

int main() {
  gps::testing::FakeEngine engine;
  engine.Knows("v1", "<src");
  engine.Knows("queue", "sink|<src", {"leaky"});
  engine.Knows("identity", "sink|<src");
  Graph g;
  for (const char* name : {"v1", "queue"}) {
    g.Add(Graph::Element{name, name, "", {}, {}, {}});
  }
  g.Add(Graph::Link{{"v1", "src", -1}, {"queue", "sink"}, "video/x-raw", {}});

  std::puts("-- two formats that do not meet: the element that makes them");
  gps::engine::Diagnostic d{
      "v1", "src", "v1 gives I420, but …", true, {"identity", "tee"}, true};
  const std::optional<Remedy> between = RemedyOf(d);
  GPS_CHECK(between == Remedy(PutBehind{"identity", {"v1", "src", -1}, true}));
  GPS_CHECK_EQ(WordOf(*between), "Put identity behind v1");
  GPS_CHECK_EQ(WordBeside(*between, "v1"), "Put identity there");
  GPS_CHECK_EQ(WordBeside(*between, "sink"), "Put identity behind v1");
  GPS_CHECK(Fits(*between, g));
  Editor editor(g, engine);
  GPS_CHECK(!Do(editor, *between));
  GPS_CHECK(g.links().size() == 2 && g.links()[0].src.element == "identity_0" &&
            g.links()[0].caps == "video/x-raw" && g.links()[1].caps.empty());

  std::puts("-- one that does not start as it is brings what it needs along");
  const gps::engine::Diagnostic needs{"queue",
                                      "sink",
                                      "It waits for …",
                                      false,
                                      {"queue"},
                                      false,
                                      {{"leaky", "downstream"}},
                                      {{"identity_0", "src", -1}}};
  const std::optional<Remedy> with = RemedyOf(needs);
  GPS_CHECK(with ==
            Remedy(PutBehind{
                "queue", {"identity_0", "src", -1}, false, needs.settings}));
  GPS_CHECK_EQ(WordOf(*with), "Put queue behind identity_0");
  {
    Graph h = g;
    Editor other(h, engine);
    GPS_CHECK(!Do(other, *with));
    const Graph::Element& put = h.elements().back();
    GPS_CHECK(put.factory == "queue" && put.props.size() == 1 &&
              put.props.at("leaky") == "downstream");
  }

  std::puts("-- one that must give something certain is asked for it");
  gps::engine::Diagnostic far{
      "queue", "sink", "Its pictures …", false, {"queue"}};
  far.behind = {"identity_0", "src", -1};
  far.caps = "video/x-raw,format=BGR";
  const std::optional<Remedy> out = RemedyOf(far);
  GPS_CHECK(out ==
            Remedy(PutBehind{
                "queue", {"identity_0", "src", -1}, false, {}, far.caps}));
  {
    Graph h = g;
    Editor other(h, engine);
    GPS_CHECK(!Do(other, *out));
    const std::string put = h.elements().back().name;
    for (const Graph::Link& l : h.links()) {
      if (l.src.element == put) GPS_CHECK_EQ(l.caps, far.caps);
      if (l.sink.element == put) GPS_CHECK(l.caps != far.caps);
    }
  }

  std::puts("-- what a link is to ask for");
  gps::engine::Diagnostic ask{"queue", "src", "It writes …", false};
  ask.caps = "video/x-h264,profile=high";
  const std::optional<Remedy> asks = RemedyOf(ask);
  GPS_CHECK(asks == Remedy(gps::doc::AskFor{ask.caps, {"queue", "src", -1}}));
  GPS_CHECK_EQ(WordOf(*asks), "Put video/x-h264,profile=high behind queue");
  GPS_CHECK_EQ(WordBeside(*asks, "queue"),
               "Put video/x-h264,profile=high there");
  GPS_CHECK(!Fits(*asks, g));  // nothing is behind it
  const Remedy linked = gps::doc::AskFor{ask.caps, {"v1", "src", -1}};
  GPS_CHECK(Fits(linked, g) && !Do(editor, linked) &&
            g.links()[1].caps == ask.caps);

  std::puts("-- several outputs of one element: one of them behind each");
  Graph f;
  for (const char* name : {"v1", "v2", "queue"}) {
    f.Add(Graph::Element{
        name, name == std::string("queue") ? name : "v1", "", {}, {}, {}});
  }
  f.Add(Graph::Link{{"v1", "src", -1}, {"queue", "sink"}, "", {}});
  const Remedy one = PutBehind{"queue", {"v1", "src", -1}};
  const Remedy two = PutBehind{"queue", {"v1", "other", -1}};
  GPS_CHECK(Together(one, one) == one && Together(one, std::nullopt) == one);
  GPS_CHECK(Together(one, PutBehind{"queue", {"v2", "src", -1}}) == one);
  const Remedy both = *Together(one, two);
  GPS_CHECK_EQ(WordOf(both), "Put a queue in each branch of v1");
  GPS_CHECK_EQ(WordBeside(both, "v1"), "Put a queue in each");
  GPS_CHECK(!Fits(both, f));  // v1 has no link at "other"
  GPS_CHECK_EQ(FactoriesOf(both).size(), 1u);

  std::puts("-- a link from an output that never came: it goes");
  Graph lost;
  lost.Add(Graph::Element{"v1", "v1", "", {}, {}, {}});
  lost.Add(Graph::Element{"queue", "queue", "", {}, {}, {}});
  lost.Add(Graph::Link{{"v1", "sub_%u", 0}, {"queue", "sink"}, "", {}});
  const Remedy off = RemedyOfMissing({"v1", "sub_%u", 0});
  GPS_CHECK_EQ(WordOf(off), "Remove the link from v1.sub_0");
  GPS_CHECK_EQ(WordBeside(off, "v1"), "Remove the link");
  GPS_CHECK(Fits(off, lost) && !Fits(off, f) && FactoriesOf(off).empty());
  Editor there(lost, engine);
  GPS_CHECK(!Do(there, off));
  GPS_CHECK(lost.links().empty() && lost.elements().size() == 2);

  std::puts("-- nothing is known to help, or it is not in this document");
  d.between.clear();
  GPS_CHECK(!RemedyOf(d));
  d.settings = {{"leaky", "2"}, {"silent", "true"}, {"max-size-bytes", "0"}};
  const auto several = RemedyOf(d);
  GPS_CHECK(several == Remedy(SetTo{d.element, d.settings}));
  GPS_CHECK_EQ(WordOf(*several),
               "Set leaky to 2, silent to true and max-size-bytes to 0");
  d.settings[1].value.clear();  // only the user knows it
  GPS_CHECK(!RemedyOf(d));
  GPS_CHECK(!RemedyOf(gps::engine::Explanation{}));
  GPS_CHECK(!Fits(PutBehind{"queue", {"in_a_template", "src", -1}}, g));
  GPS_CHECK(!Fits(SetTo{"in_a_template", {{"sync", "false"}}}, g));

  std::puts("-- what holds a run up");
  gps::engine::Explanation slow;
  slow.remedy = gps::engine::QueueAfter{{"v1", "src", -1}};
  GPS_CHECK(RemedyOf(slow) == Remedy(PutBehind{"queue", {"v1", "src", -1}}));
  slow.remedy = gps::engine::SetProperty{"queue", "leaky", "downstream"};
  const std::optional<Remedy> set = RemedyOf(slow);
  GPS_CHECK_EQ(WordOf(*set), "Set leaky to downstream");
  GPS_CHECK_EQ(WordBeside(*set, "queue"), "Set leaky to downstream");
  const Remedy file = SetTo{"queue", {{"ll-lib-file", "/opt/lib/libone.so"}}};
  GPS_CHECK_EQ(WordOf(file), "Set ll-lib-file to /opt/lib/libone.so");
  GPS_CHECK_EQ(WordBeside(file, "queue"), "Set ll-lib-file to libone.so");
  GPS_CHECK(Fits(*set, g));
  GPS_CHECK(!Do(editor, *set));
  GPS_CHECK_EQ(g.Find("queue")->props.at("leaky"), "downstream");
  return gps::testing::Finish("remedy_test");
}
