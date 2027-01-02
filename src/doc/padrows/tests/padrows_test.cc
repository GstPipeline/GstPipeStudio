// padrows_test.cc – doc.padrows: the rows of pads that are always there, that
// come while playing, and that are made when asked for.
// SPDX-License-Identifier: MIT
#include "doc/padrows/padrows.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "testing/check.h"

namespace doc = gps::doc;
using gps::model::Graph;
using gps::model::PadPresence;
using gps::model::PadTemplateInfo;

namespace {

PadTemplateInfo Pad(const std::string& name, bool is_src,
                    PadPresence presence = PadPresence::kAlways) {
  PadTemplateInfo pad;
  pad.name = name;
  pad.is_src = is_src;
  pad.presence = presence;
  return pad;
}

const std::vector<PadTemplateInfo> kDemuxer = {
    Pad("sink", false), Pad("video_%u", true, PadPresence::kSometimes),
    Pad("audio_%u", true, PadPresence::kSometimes),
    Pad("subtitle_%u", true, PadPresence::kSometimes)};
const std::vector<PadTemplateInfo> kTee = {
    Pad("sink", false), Pad("src_%u", true, PadPresence::kRequest)};
const std::vector<PadTemplateInfo> kMixer = {
    Pad("src", true), Pad("sink_%u", false, PadPresence::kRequest)};

// "video_0 audio_0? subtitle_0! src_1+", those linked with a * behind.
std::string Text(const std::vector<doc::PadRow>& rows, bool srcs) {
  std::string text;
  for (const doc::PadRow& row : rows) {
    if (row.is_src != srcs) continue;
    text += (text.empty() ? "" : " ") + row.name;
    if (row.state == doc::PadRow::State::kMaybe) text += "?";
    if (row.state == doc::PadRow::State::kNever) text += "!";
    if (row.state == doc::PadRow::State::kNew) text += "+";
    if (row.linked) text += "*";
  }
  return text;
}

void Link(Graph& g, gps::model::SrcPadKey src, gps::model::SinkPadKey sink) {
  g.Add(Graph::Link{std::move(src), std::move(sink), "", {}});
}

void Coming() {
  std::puts("-- pads that come: possible until a check has seen them");
  Graph g;
  g.Add(Graph::Element{"d", "qtdemux", "", {}, {}, {}});
  g.Add(Graph::Element{"k", "fakesink", "", {}, {}, {}});
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "d", kDemuxer), true),
               "video_0? audio_0? subtitle_0?");
  Link(g, {"d", "video_%u", 0}, {"k", "sink"});
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "d", kDemuxer), true),
               "video_0?* audio_0? subtitle_0?");

  std::puts("-- then those that came, by their names, and no others");
  doc::SeenPads seen;
  seen.names = {{"video_%u#0", "video_0"},
                {"audio_%u#0", "audio_1"},
                {"audio_%u#1", "audio_2"}};
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "d", kDemuxer, seen), true),
               "video_0* audio_1 audio_2 subtitle_0?");
  seen.all = true;
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "d", kDemuxer, seen), true),
               "video_0* audio_1 audio_2");

  std::puts(
      "-- one that a link needs and that did not come stays, and says so");
  Link(g, {"d", "subtitle_%u", 0}, {"k", "sink"});
  seen.missing = {"subtitle_%u#0"};
  const auto rows = doc::RowsOf(g, "d", kDemuxer, seen);
  GPS_CHECK_EQ(Text(rows, true), "video_0* audio_1 audio_2 subtitle_0!*");
  GPS_CHECK(rows.back().id == "subtitle_%u#0" &&
            rows.back().link == rows.back().id);

  std::puts("-- one template for whatever comes: what is linked, and one more");
  Graph any;
  any.Add(Graph::Element{"b", "decodebin", "", {}, {}, {}});
  const std::vector<PadTemplateInfo> bin = {
      Pad("sink", false), Pad("src_%u", true, PadPresence::kSometimes)};
  Link(any, {"b", "src_%u", 0}, {"k", "sink"});
  GPS_CHECK_EQ(Text(doc::RowsOf(any, "b", bin), true), "src_0?* src_1?");
}

void MadeWhenAsked() {
  std::puts("-- outputs that are asked for: one row for each, and the next");
  Graph g;
  g.Add(Graph::Element{"t", "tee", "", {}, {}, {}});
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "t", kTee), true), "src_0+");
  Link(g, {"t", "src_%u", 0}, {"a", "sink"});
  Link(g, {"t", "src_%u", 1}, {"b", "sink"});
  auto rows = doc::RowsOf(g, "t", kTee);
  GPS_CHECK_EQ(Text(rows, true), "src_0* src_1* src_2+");
  GPS_CHECK(rows[1].id == "src_%u#0" && rows[1].link == "src_%u");
  GPS_CHECK(rows[3].id == "src_%u#2" && rows[3].link == "src_%u#2");
  Graph asked;  // three, as a file says, and one of them is linked
  asked.Add(Graph::Element{"t", "tee", "", {}, {{"src_%u", 3}}, {}});
  Link(asked, {"t", "src_%u", 1}, {"a", "sink"});
  GPS_CHECK_EQ(Text(doc::RowsOf(asked, "t", kTee), true),
               "src_0 src_1* src_2 src_3+");

  std::puts("-- and inputs that are");
  Graph mix;
  mix.Add(Graph::Element{"m", "compositor", "", {}, {}, {}});
  GPS_CHECK_EQ(Text(doc::RowsOf(mix, "m", kMixer), false), "sink_0+");
  Link(mix, {"a", "src", -1}, {"m", "sink_%u"});
  Link(mix, {"b", "src", -1}, {"m", "sink_%u"});
  rows = doc::RowsOf(mix, "m", kMixer);
  GPS_CHECK_EQ(Text(rows, false), "sink_0* sink_1* sink_2+");
  GPS_CHECK(rows.back().link == "sink_%u");  // a template takes any number
  const std::vector<PadTemplateInfo> muxer = {
      Pad("video", false, PadPresence::kRequest)};  // there is only one
  GPS_CHECK_EQ(Text(doc::RowsOf(mix, "f", muxer), false), "video+");
  Link(mix, {"a", "src", -1}, {"f", "video"});
  GPS_CHECK_EQ(Text(doc::RowsOf(mix, "f", muxer), false), "video*");

  std::puts("-- which rows each link joins");
  const auto links = doc::RowsOfLinks(mix);
  GPS_CHECK(links.size() == 3 && links[0].src == "src" &&
            links[0].sink == "sink_%u#0" && links[1].sink == "sink_%u#1" &&
            links[2].sink == "video");
}

}  // namespace

int main() {
  std::puts("-- a pad that is always there, and one that only a link names");
  Graph g;
  g.Add(Graph::Element{"q", "queue", "", {}, {}, {}});
  Link(g, {"q", "src", -1}, {"k", "sink"});
  Link(g, {"t", "src_%u", 0}, {"m", "sink_%u"});
  GPS_CHECK_EQ(
      Text(doc::RowsOf(g, "q", {Pad("sink", false), Pad("src", true)}), true),
      "src*");
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "q", {}), true), "src*");
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "t", {}), true), "src_0*");
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "m", {}), false), "sink_0*");
  // A template's output of a tee inside it: that one, by its number.
  GPS_CHECK_EQ(Text(doc::RowsOf(g, "box", {Pad("tee.src_%u#1", true)}), true),
               "tee.src_1");
  Coming();
  MadeWhenAsked();
  return gps::testing::Finish("padrows_test");
}
