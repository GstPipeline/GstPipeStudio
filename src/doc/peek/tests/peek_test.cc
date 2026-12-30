// peek_test.cc – what is told of one box: what comes in, what goes out, how
// long it takes.
// SPDX-License-Identifier: MIT
#include "doc/peek/peek.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "model/meter/meter.h"
#include "testing/check.h"

using gps::doc::Fact;
using gps::doc::Peek;
using gps::doc::PeekOf;
using gps::doc::Side;
using gps::doc::Trend;
using gps::engine::ElementMetrics;
using gps::engine::MetricsSample;
using gps::model::Passage;

namespace {

const std::string kFile =
    "video/x-h264, stream-format=(string)byte-stream, width=(int)1920, "
    "height=(int)1080, framerate=(fraction)25/1";
const std::string kCard =
    "video/x-raw(memory:NVMM), width=(int)1920, height=(int)1080, "
    "framerate=(fraction)25/1, format=(string)NV12";
const std::string kSmall =
    "video/x-raw, width=(int)640, height=(int)360, framerate=(fraction)25/1, "
    "format=(string)RGBA";

ElementMetrics Of(const std::string& name, double works,
                  std::vector<Passage> pads) {
  ElementMetrics m;
  m.element = name;
  m.processing_ms = works;
  for (const Passage& p : pads) {
    (p.out ? m.output_buffers : m.input_buffers) += p.buffers;
  }
  m.passages = std::move(pads);
  return m;
}

std::string Said(const Side& side) {
  std::string text = side.with + ": " + side.kind;
  for (const auto& trait : side.traits) {
    text += ", " + trait.text + (trait.changed ? "*" : "");
  }
  return text + (side.same ? " (same)" : "") +
         (side.rate.empty() ? "" : " – " + side.rate);
}
std::string Said(const std::vector<Fact>& facts) {
  std::string text;
  for (const Fact& f : facts) {
    text += (text.empty() ? "" : "; ") + f.name + "=" + f.value +
            (f.more.empty() ? "" : " (" + f.more + ")");
  }
  return text;
}

}  // namespace

int main() {
  // 25 pictures a second, for two and a half seconds.
  Trend trend;
  for (int i = 1; i <= 10; ++i) {
    const std::uint64_t n = i % 4 == 0 ? 7 : 6;
    ElementMetrics queue = Of("wait", -1,
                              {{"sink", false, "scale", kSmall, n, n * 900},
                               {"src", true, "split", kSmall, n, n * 900}});
    queue.waiting_ms = 80;
    queue.queue_ms = 120;
    ElementMetrics model = Of("eyes", 10,
                              {{"sink", false, "open", kCard, n, n * 64},
                               {"src", true, "scale", kCard, n, n * 64}});
    model.found = {{0, "person", 3}};
    model.in_thread = 2;
    model.out_thread = 3;
    trend.Add(MetricsSample{
        250.0 * i,
        {Of("cam", -1, {{"src", true, "open", kFile, n, n * 20'000}}),
         Of("open", i == 5 ? 30 : 5 + i % 2,
            {{"sink", false, "cam", kFile, n, n * 20'000},
             {"src", true, "eyes", kCard, n, n * 64}}),
         model,
         Of("scale", 39.5,
            {{"sink", false, "eyes", kCard, n, n * 64},
             {"src", true, "wait", kSmall, n, n * 900}}),
         queue,
         Of("split", 0.01,
            {{"sink", false, "wait", kSmall, n, n * 900},
             {"src_0", true, "a", kSmall, n, n * 900},
             {"src_1", true, "b", kSmall, n, n * 900},
             {"src_2", true, "c", kSmall, n, n * 900},
             {"src_3", true, "d", kSmall, n, n * 900},
             {"src_4", true, "", "", 0, 0}})}});
  }

  std::puts("-- what comes in and goes out, and what it changed of it");
  const Peek open = PeekOf("open", trend, {});
  GPS_CHECK_EQ(Said(open.in.at(0)),
               std::string("cam: Pictures, compressed (H.264), 1920×1080, 25 "
                           "fps – 25 pictures a second, 4 Mbit/s"));
  GPS_CHECK_EQ(Said(open.out.at(0)),
               std::string("eyes: Pictures, not compressed, 1920×1080, NV12, "
                           "25 fps, on the graphics card (NVMM) – 25 pictures "
                           "a second"));
  const Peek scale = PeekOf("scale", trend, {});
  GPS_CHECK_EQ(Said(scale.out.at(0)),
               std::string("wait: Pictures, not compressed, 640×360*, RGBA*, "
                           "25 fps, in the computer's memory* – 25 pictures a "
                           "second"));

  std::puts("-- how long it takes, what is usual, and whether it keeps up");
  GPS_CHECK_EQ(Said(open.facts),
               std::string("Works on each picture=5.5 ms (mostly 5 to 6 ms); "
                           "Busy=14 % (of the time until the next one comes); "
                           "Changes=compression"));
  GPS_CHECK_EQ(open.course.size(), 10U);
  GPS_CHECK_EQ(Said(scale.facts),
               std::string("Works on each picture=39.5 ms; Busy=99 % (of the "
                           "time until the next one comes: it works, or waits "
                           "for what comes after it); Changes=size, format, "
                           "place"));

  std::puts("-- a queue keeps, a model finds, a source is given nothing");
  const Peek wait = PeekOf("wait", trend, {});
  GPS_CHECK(wait.out.at(0).same);
  GPS_CHECK_EQ(Said(wait.facts), std::string("Keeps each picture=80 ms; Holds "
                                             "now=120 ms (of playing time)"));
  GPS_CHECK_EQ(Said(PeekOf("eyes", trend, {}).facts),
               std::string("Has each picture for=10 ms (On a thread of its "
                           "own: it may also wait then); Finds now=3 × "
                           "person"));
  GPS_CHECK_EQ(PeekOf("eyes", trend, {}).facts.back().value,
               std::string("3 × person"));
  const Peek cam = PeekOf("cam", trend, {});
  GPS_CHECK(cam.in.empty() && cam.facts.empty() && cam.course.empty());

  std::puts("-- those that give the same are told together");
  const Peek split = PeekOf("split", trend, {});
  GPS_CHECK_EQ(split.out.size(), 1U);
  GPS_CHECK_EQ(split.out.at(0).with, std::string("a, b and 2 more"));
  GPS_CHECK_EQ(split.out.at(0).rate, std::string("25 pictures a second each"));

  std::puts("-- a template's box: only what passes its edge, and its busiest");
  const std::map<std::string, std::string> owners{{"open", "part"},
                                                  {"eyes", "part"}};
  const Peek part = PeekOf("part", trend, owners);
  GPS_CHECK(part.in.size() == 1 && part.in[0].with == "cam");
  GPS_CHECK(part.out.size() == 1 && part.out[0].with == "scale");
  GPS_CHECK_EQ(part.facts.at(0).name,
               std::string("eyes: Has each picture for"));
  GPS_CHECK_EQ(PeekOf("scale", trend, owners).in.at(0).with,
               std::string("part"));

  std::puts("-- before a run: what the check saw, and what tells more");
  const Peek checked =
      PeekOf("scale", {{"eyes", "scale", kCard}, {"scale", "wait", kSmall}});
  GPS_CHECK(checked.in.size() == 1 && checked.out.at(0).traits[0].changed);
  GPS_CHECK_EQ(checked.hint,
               std::string("Press Run to see how long it takes."));
  GPS_CHECK_EQ(PeekOf("a", {{"a", "b", ""}}).hint,
               std::string("Press Check to see what flows through it."));
  GPS_CHECK(PeekOf("nobody", trend, {}).in.empty());
  return gps::testing::Finish("peek_test");
}
