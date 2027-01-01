// explain_test.cc – which sentence which numbers give, and which edit helps.
// SPDX-License-Identifier: MIT
#include "engine/explain/explain.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

using gps::engine::ElementMetrics;
using gps::engine::Explainer;
using gps::engine::Explanation;
using gps::engine::MetricsSample;
using gps::engine::QueueAfter;
using gps::engine::SetProperty;
using gps::model::Plan;
using Kind = gps::engine::Explanation::Kind;

namespace {

// "a=x264enc" is an element; each leads to the next.
Plan Chain(const std::vector<std::string>& elements) {
  Plan plan;
  for (const std::string& e : elements) {
    const std::size_t is = e.find('=');
    plan.elements.push_back({e.substr(0, is), e.substr(is + 1), {}, {}});
    if (plan.elements.size() > 1) {
      plan.links.push_back(
          {{plan.elements[plan.elements.size() - 2].name, "src", -1},
           {plan.elements.back().name, "sink"},
           "",
           {}});
    }
  }
  return plan;
}

// One that works ms for each of n pictures in a quarter of a second.
ElementMetrics Works(const std::string& name, double ms, std::uint64_t n,
                     int thread = 1) {
  ElementMetrics m;
  m.element = name;
  m.processing_ms = ms;
  m.processing_cycles = m.input_buffers = m.output_buffers = n;
  m.in_thread = m.out_thread = thread;
  return m;
}
ElementMetrics Source(const std::string& name, std::uint64_t n,
                      bool live = false) {
  ElementMetrics m;
  m.element = name;
  m.output_buffers = n;
  m.out_thread = 1;
  if (live) m.age_ms = 2;
  return m;
}
ElementMetrics Sink(const std::string& name, std::uint64_t n) {
  ElementMetrics m;
  m.element = name;
  m.input_buffers = n;
  m.in_thread = 1;
  return m;
}
ElementMetrics Queue(const std::string& name, std::uint64_t in,
                     std::uint64_t lost, double full) {
  ElementMetrics m;
  m.element = name;
  m.input_buffers = in;
  m.output_buffers = in - lost;
  m.lost_buffers = lost;
  m.queue_full = full;
  m.in_thread = 1;
  m.out_thread = 2;
  return m;
}

std::optional<Explanation> After(const Plan& plan, double seconds,
                                 const std::vector<ElementMetrics>& each) {
  Explainer explainer(plan);
  for (double ms = 250; ms <= 1000 * seconds; ms += 250) {
    explainer.Add(MetricsSample{ms, each});
  }
  return explainer.Now();
}

// Network cameras that play until `ms`, each with its pictures in a quarter of
// a second.
struct Cameras {
  explicit Cameras(const Plan& plan) : explainer(plan) {}
  void Until(double ms, const std::vector<std::uint64_t>& each) {
    ElementMetrics cams = Source("cams", 0, true);
    for (const std::uint64_t n : each) {
      cams.cameras.push_back(
          {static_cast<std::int64_t>(cams.cameras.size()), n});
      cams.output_buffers = std::max(cams.output_buffers, n);
    }
    while (now < ms) {
      now += 250;
      explainer.Add({now, {cams, Sink("out", cams.output_buffers)}});
    }
  }
  Explainer explainer;
  double now = 0;
};

void Show(const std::optional<Explanation>& said) {
  std::printf("   %s | %s\n", said ? said->what.c_str() : "(nothing yet)",
              said ? said->help.c_str() : "");
}

bool Says(const std::optional<Explanation>& said, Kind kind,
          const std::string& element, const std::string& what) {
  Show(said);
  return said && said->kind == kind && said->element == element &&
         said->what.find(what) != std::string::npos &&
         said->mark.empty() == element.empty();
}

}  // namespace

int main() {
  const Plan encode = Chain(
      {"src=videotestsrc", "conv=videoconvert", "enc=x264enc", "out=fakesink"});

  std::puts("-- too early; then it keeps up, and which is the busiest");
  const std::vector<ElementMetrics> easy = {
      Source("src", 8), Works("conv", 2, 8), Works("enc", 10, 8),
      Sink("out", 8)};
  GPS_CHECK(!After(encode, 1, easy));
  auto said = After(encode, 5, easy);
  GPS_CHECK(Says(said, Kind::kFine, "", "The busiest is enc"));
  GPS_CHECK(said->what.find("38 %") != std::string::npos);
  GPS_CHECK(said->help.empty() && said->remedy.index() == 0);

  std::puts("-- nothing is lost: what sets the pace, and a faster setting");
  said = After(encode, 5,
               {Source("src", 5), Works("conv", 2, 5), Works("enc", 47, 5),
                Sink("out", 5)});
  GPS_CHECK(
      Says(said, Kind::kPace, "enc", "enc sets the pace: it needs 47 ms"));
  GPS_CHECK_EQ(said->mark, std::string("slowest"));
  GPS_CHECK(said->what.find("so 21 a second") != std::string::npos);
  GPS_CHECK(said->remedy == gps::engine::Remedy(SetProperty{
                                "enc", "speed-preset", "ultrafast"}));
  Plan faster = encode;
  faster.elements[2].props["speed-preset"] = "ultrafast";
  said = After(faster, 5,
               {Source("src", 5), Works("conv", 2, 5), Works("enc", 47, 5),
                Sink("out", 5)});
  Show(said);
  GPS_CHECK(said && said->remedy.index() == 0 &&
            said->help.find("Smaller pictures") == 0);

  std::puts("-- one that waits on purpose: smaller pictures would not help");
  Plan waits = Chain({"src=videotestsrc", "slow=identity", "out=fakesink"});
  waits.elements[1].props["sleep-time"] = "80000";
  const std::vector<ElementMetrics> slowed = {
      Source("src", 3, true), Works("slow", 80, 3), Sink("out", 3)};
  said = After(waits, 5, slowed);
  GPS_CHECK(Says(said, Kind::kTrouble, "slow", "it needs 80 ms"));
  GPS_CHECK(said->help.find("on purpose") != std::string::npos);
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(SetProperty{"slow", "sleep-time", "0"}));

  std::puts("-- two that share a thread: a queue between them");
  const Plan two = Chain({"src=v4l2src", "scale=videoscale",
                          "conv=videoconvert", "enc=x264enc", "out=fakesink"});
  said = After(two, 5,
               {Source("src", 5, true), Works("scale", 3, 5),
                Works("conv", 24, 5), Works("enc", 23, 5), Sink("out", 5)});
  GPS_CHECK(Says(said, Kind::kTrouble, "conv",
                 "conv and enc cannot keep up: they share a thread and need "
                 "50 ms together"));
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(QueueAfter{{"conv", "src", -1}}));
  GPS_CHECK(said->help.find("about 37 a second") != std::string::npos);

  std::puts("-- the same two in threads of their own: each keeps up");
  said = After(two, 5,
               {Source("src", 7, true), Works("scale", 3, 7),
                Works("conv", 24, 7), Works("enc", 23, 7, 2), Sink("out", 7)});
  GPS_CHECK(Says(said, Kind::kFine, "", "The busiest is conv"));

  std::puts("-- a leaky queue throws away what the next one cannot take");
  const Plan leaky =
      Chain({"src=v4l2src", "q=queue", "infer=nvinfer", "out=fakesink"});
  const auto infer = [](int in, int out) {
    ElementMetrics m = Works("infer", 55, 4, 2);
    m.in_thread = in;
    m.out_thread = out;
    return m;
  };
  said = After(leaky, 5,
               {Source("src", 8, true), Queue("q", 8, 4, 0.5), infer(2, 2),
                Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kTrouble, "infer", "q throws 16 a second away"));
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(SetProperty{"infer", "interval", "1"}));

  std::puts("-- threads of its own: blamed only when something waits for it");
  said = After(leaky, 5,
               {Source("src", 4, true), Queue("q", 4, 0, 0), infer(2, 3),
                Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kFine, "", "It keeps up"));
  said = After(leaky, 5,
               {Source("src", 4, true), Queue("q", 4, 0, 1), infer(2, 3),
                Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kTrouble, "infer", "infer cannot keep up"));

  std::puts(
      "-- threads of its own, and a sink that shows a file's pictures at");
  std::puts("   their moment: it waits for the clock");
  const auto own = [](const std::string& name, double ms, std::uint64_t n,
                      int thread) {
    ElementMetrics m = Works(name, ms, n, thread);
    m.out_thread = thread + 1;
    return m;
  };
  const Plan shown = Chain(
      {"src=filesrc", "dec=nvv4l2decoder", "infer=nvinfer", "out=ximagesink"});
  const std::vector<ElementMetrics> file = {
      Source("src", 8), own("dec", 33.4, 8, 1), own("infer", 20, 8, 2),
      Sink("out", 8)};
  said = After(shown, 5, file);
  GPS_CHECK(Says(said, Kind::kFine, "", "It keeps up."));
  GPS_CHECK(said->what.find("dec") == std::string::npos);  // who knows
  Plan at_once = shown;
  at_once.elements[3].props["sync"] = "false";
  GPS_CHECK(Says(After(at_once, 5, file), Kind::kPace, "dec", "sets the pace"));

  std::puts("-- and the queue before it, which is full for the same reason");
  const Plan wall = Chain({"src=filesrc", "q=queue", "wall=nvmultistreamtiler",
                           "enc=nvv4l2h264enc", "out=ximagesink"});
  const std::vector<ElementMetrics> paced = {
      Source("src", 6), Queue("q", 6, 0, 1), own("wall", 39.7, 6, 2),
      own("enc", 38.7, 6, 3), Sink("out", 6)};
  GPS_CHECK(Says(After(wall, 5, paced), Kind::kFine, "", "It keeps up."));
  Plan unpaced = wall;
  unpaced.elements[4].props["sync"] = "false";
  GPS_CHECK(After(unpaced, 5, paced)->kind == Kind::kPace);

  std::puts("-- one that waits for room in the card's memory, in one thread:");
  std::puts("   as many pictures are shown as there are, so none is slow");
  const auto shows = [](std::uint64_t n) {
    ElementMetrics m = Sink("out", n);
    m.passages = {
        {"sink", false, "enc", "video/x-h264, framerate=(fraction)25/1", n, 0}};
    return m;
  };
  const std::vector<ElementMetrics> full = {
      Source("src", 6), Queue("q", 6, 0, 1), Works("wall", 41.6, 6, 2),
      own("enc", 38.7, 6, 3), shows(6)};
  GPS_CHECK(Says(After(wall, 5, full), Kind::kFine, "", "It keeps up."));
  GPS_CHECK_EQ(After(wall, 5, full)->what, std::string("It keeps up."));
  const std::vector<ElementMetrics> slower = {
      Source("src", 5), Queue("q", 5, 0, 1), Works("wall", 49.7, 5, 2),
      own("enc", 48, 5, 3), shows(5)};
  GPS_CHECK(Says(After(wall, 5, slower), Kind::kPace, "wall", "sets the pace"));

  std::puts("-- threads of its own, before one that works all the time");
  const Plan before =
      Chain({"src=filesrc", "dec=nvv4l2decoder", "infer=nvinfer", "q=queue",
             "slow=videoconvert", "out=ximagesink"});
  ElementMetrics behind = Sink("out", 3);
  behind.qos_dropped = 2;
  behind.qos_processed = 1;
  said = After(before, 5,
               {Source("src", 3), own("dec", 83, 3, 1), own("infer", 82, 3, 2),
                Queue("q", 3, 0, 1), Works("slow", 75, 3, 4), behind});
  GPS_CHECK(Says(said, Kind::kTrouble, "slow", "slow cannot keep up"));

  std::puts("-- lost, but nothing measured is slow; the sink leaves out");
  said = After(leaky, 5,
               {Source("src", 8, true), Queue("q", 8, 4, 0.5),
                Works("infer", 1, 4, 2), Sink("out", 4)});
  GPS_CHECK(Says(said, Kind::kTrouble, "q", "q throws away 16 of 32 a second"));
  GPS_CHECK_EQ(said->mark, std::string("throws some away"));
  ElementMetrics late = Sink("out", 8);
  late.qos_dropped = 2;
  late.qos_processed = 6;
  said =
      After(encode, 5,
            {Source("src", 8), Works("conv", 2, 8), Works("enc", 3, 8), late});
  GPS_CHECK(Says(said, Kind::kTrouble, "out", "out leaves out 25 %"));
  GPS_CHECK_EQ(said->mark, std::string("too late"));
  GPS_CHECK(said->remedy ==
            gps::engine::Remedy(SetProperty{"out", "sync", "false"}));

  std::puts("-- one that waits for others or for the clock is not slow");
  said = After(Chain({"src=v4l2src", "mix=compositor", "out=fakesink"}), 5,
               {Source("src", 8, true), Works("mix", 31, 8), Sink("out", 8)});
  GPS_CHECK(Says(said, Kind::kFine, "", "It keeps up."));

  std::puts("-- nothing came since it began: the engine's own sentence");
  const Plan camera = Chain({"cam=rtspsrc", "infer=nvinfer", "out=fakesink"});
  const std::vector<ElementMetrics> nothing = {
      Source("cam", 0), Works("infer", -1, 0), Sink("out", 0)};
  GPS_CHECK(!After(camera, 4, nothing));
  Explainer silent(camera);
  silent.Add({5250, nothing, {"cam", "Nothing came from cam in 5 s."}});
  GPS_CHECK(Says(silent.Now(), Kind::kTrouble, "cam", "Nothing came from cam"));
  GPS_CHECK_EQ(silent.Now()->mark, std::string("gives nothing"));

  std::puts("-- it came and comes no longer");
  Explainer gone(camera);
  for (double ms = 250; ms <= 9000; ms += 250) {
    const std::uint64_t n = ms <= 3000 ? 8 : 0;
    ElementMetrics cam = Source("cam", n, true);
    gone.Add({ms, {cam, Works("infer", 5, n), Sink("out", n)}});
  }
  GPS_CHECK(Says(gone.Now(), Kind::kTrouble, "cam",
                 "Nothing has come from cam for 6 seconds"));

  std::puts("-- without a picture it is never said to keep up");
  Explainer still(encode);
  for (double ms = 250; ms <= 9000; ms += 250) {
    const std::uint64_t n = ms <= 250 ? 1 : 0;
    still.Add({ms, {Source("src", n), Works("enc", 5, n), Sink("out", n)}});
    const auto now = still.Now();
    GPS_CHECK(!now || now->kind == Kind::kTrouble);
  }
  GPS_CHECK(
      Says(still.Now(), Kind::kTrouble, "", "Nothing has moved for 9 seconds"));

  std::puts("-- sound is no picture; an element the plan does not know");
  said = After(Chain({"src=audiotestsrc", "enc=opusenc", "out=fakesink"}), 5,
               {Source("src", 50), Works("enc", 4.96, 50), Sink("out", 50),
                Works("nobody", 9, 9)});
  GPS_CHECK(Says(said, Kind::kPace, "enc", "5 ms for each piece of sound"));
  GPS_CHECK(!Explainer(Plan{}).Now());

  std::puts("-- five branches: two independent bottlenecks are both reported");
  {
    Plan five;
    for (int i = 1; i <= 5; ++i) {
      const std::string s = "src" + std::to_string(i);
      const std::string q = "q" + std::to_string(i);
      const std::string w = "work" + std::to_string(i);
      const std::string k = "sink" + std::to_string(i);
      five.elements.push_back({s, "videotestsrc", {{"is-live", "true"}}, {}});
      five.elements.push_back({q, "queue", {}, {}});
      five.elements.push_back({w, "identity", {}, {}});
      five.elements.push_back({k, "fakesink", {}, {}});
      five.links.push_back({{s, "src", -1}, {q, "sink"}, "", {}});
      five.links.push_back({{q, "src", -1}, {w, "sink"}, "", {}});
      five.links.push_back({{w, "src", -1}, {k, "sink"}, "", {}});
    }
    auto run_five = [&](bool slow2, bool slow4) {
      Explainer ex(five);
      for (double ms = 250; ms <= 5000; ms += 250) {
        std::vector<ElementMetrics> row;
        for (int i = 1; i <= 5; ++i) {
          const std::string id = std::to_string(i);
          const bool slow = (i == 2 && slow2) || (i == 4 && slow4);
          const int th = 10 + i;
          row.push_back(Source("src" + id, 8, true));
          row.push_back(Queue("q" + id, 8, slow ? 5 : 0, slow ? 1.0 : 0.1));
          const double work_ms = i == 4 && slow4 ? 80.0 : slow ? 75.0 : 1.0;
          const std::uint64_t out_n = slow ? 3 : 8;
          row.push_back(Works("work" + id, work_ms, out_n, th));
          row.push_back(Sink("sink" + id, out_n));
        }
        ex.Add({ms, row});
      }
      return ex.AllNow();
    };
    const auto both = run_five(true, true);
    GPS_CHECK_EQ(both.size(), size_t(2));
    GPS_CHECK(both[0].kind == Kind::kTrouble && both[0].element == "work4");
    GPS_CHECK(both[1].kind == Kind::kTrouble && both[1].element == "work2");
    const auto one = run_five(true, false);
    GPS_CHECK_EQ(one.size(), size_t(1));
    GPS_CHECK(one[0].kind == Kind::kTrouble && one[0].element == "work2");
    const auto none = run_five(false, false);
    GPS_CHECK_EQ(none.size(), size_t(1));
    GPS_CHECK(none[0].kind == Kind::kFine);
  }

  std::puts("-- five cameras: a temporary outage is kept after recovery");
  {
    Plan cams;
    cams.elements.push_back({"mux", "nvstreammux", {}, {}});
    cams.elements.push_back({"out", "fakesink", {}, {}});
    cams.links.push_back({{"mux", "src", -1}, {"out", "sink"}, "", {}});
    for (int i = 1; i <= 5; ++i) {
      const std::string c = "cam" + std::to_string(i);
      cams.elements.push_back({c, "rtspsrc", {}, {}});
      cams.links.push_back({{c, "src", -1}, {"mux", "sink_%u"}, "", {}});
    }
    Explainer ex(cams);
    for (double ms = 250; ms <= 16000; ms += 250) {
      std::vector<ElementMetrics> row;
      for (int i = 1; i <= 5; ++i) {
        const bool silent = (i == 3 && ms > 4000 && ms <= 10250);
        row.push_back(Source("cam" + std::to_string(i), silent ? 0 : 4, true));
      }
      row.push_back(Works("mux", 1, 4));
      row.push_back(Sink("out", 4));
      ex.Add({ms, row});
      if (ms == 10000) {
        const auto during = ex.Now();
        GPS_CHECK(Says(during, Kind::kTrouble, "cam3",
                       "Nothing has come from cam3 for 6 seconds"));
      }
    }
    GPS_CHECK(Says(ex.Now(), Kind::kFine, "", "It keeps up."));
    const auto incidents = ex.Incidents();
    GPS_CHECK_EQ(incidents.size(), size_t(1));
    GPS_CHECK(
        incidents[0].element == "cam3" && incidents[0].recovered &&
        incidents[0].from_ms == 4000 && incidents[0].duration_ms == 6500 &&
        incidents[0].what == "cam3 gave nothing for 7 seconds and came back.");
  }

  std::puts("-- one network camera of several goes, and comes back");
  {
    using News = std::vector<std::string>;
    Plan wall = Chain({"cams=nvmultiurisrcbin", "out=fakesink"});
    wall.elements[0].props = {
        {"uri-list",
         "rtsp://hall/live,rtsp://ana:geheim@lobby/live,rtsp://door/live"},
        {"rtsp-reconnect-interval", "5"}};
    Cameras three(wall);
    three.Until(20000, {0, 0, 0});  // a model is loading
    GPS_CHECK(three.explainer.News().empty());
    three.Until(23000, {8, 8, 8});
    GPS_CHECK(Says(three.explainer.Now(), Kind::kFine, "", "It keeps up."));
    three.Until(27750, {8, 0, 8});
    GPS_CHECK(three.explainer.News().empty());
    three.Until(29000, {8, 0, 8});
    GPS_CHECK(Says(three.explainer.Now(), Kind::kTrouble, "cams",
                   "Nothing has come from rtsp://lobby/live for 6 seconds. "
                   "The other 2 cameras play on."));
    GPS_CHECK_EQ(three.explainer.Now()->mark, std::string("camera gone"));
    GPS_CHECK(three.explainer.Now()->help.find("asks it again") !=
              std::string::npos);
    GPS_CHECK(three.explainer.News() ==
              News{"Nothing has come from rtsp://lobby/live for 5 seconds."});
    GPS_CHECK(three.explainer.News().empty());  // told once
    three.Until(33000, {8, 0, 0});
    three.Until(200000, {8, 0, 0});
    GPS_CHECK(Says(three.explainer.Now(), Kind::kTrouble, "cams",
                   "Nothing has come from rtsp://lobby/live for 3 minutes, "
                   "from rtsp://door/live for 3 minutes. The other camera "
                   "plays on."));
    GPS_CHECK_EQ(three.explainer.Now()->mark, std::string("2 cameras gone"));
    three.Until(201000, {8, 8, 8});
    GPS_CHECK(Says(three.explainer.Now(), Kind::kFine, "", "It keeps up."));
    GPS_CHECK(
        three.explainer.News() ==
        (News{"Nothing has come from rtsp://door/live for 5 seconds.",
              "rtsp://lobby/live gave nothing for 3 minutes and came back.",
              "rtsp://door/live gave nothing for 3 minutes and came back."}));
    const auto incidents = three.explainer.Incidents();
    GPS_CHECK(incidents.size() == 2 && incidents[0].recovered &&
              incidents[0].element == "cams" && incidents[0].from_ms == 23000);
    three.Until(210000, {0, 0, 0});  // all of them: nothing plays on
    GPS_CHECK(Says(three.explainer.Now(), Kind::kTrouble, "cams",
                   "from rtsp://hall/live for 9 seconds, from "
                   "rtsp://lobby/live for 9 seconds, from rtsp://door/live "
                   "for 9 seconds."));
    GPS_CHECK_EQ(three.explainer.AllNow().size(), size_t(1));
  }

  std::puts("-- one is off from the start; a file that ends is not gone");
  {
    Plan mixed = Chain({"cams=nvmultiurisrcbin", "out=fakesink"});
    mixed.elements[0].props = {
        {"uri-list", "file:///a.mp4,rtsp://hall/live,rtsp://lobby/live"}};
    Cameras three(mixed);
    three.Until(3000, {8, 8});
    three.Until(9000, {0, 8});
    GPS_CHECK(Says(three.explainer.Now(), Kind::kTrouble, "cams",
                   "Nothing has come from rtsp://lobby/live for 9 seconds. "
                   "The other camera plays on."));
    GPS_CHECK(three.explainer.Now()->help.empty());  // nobody asks it again
    three.Until(10000, {0, 8, 8});
    GPS_CHECK_EQ(three.explainer.News().back(),
                 std::string("rtsp://lobby/live gave nothing for 9 seconds "
                             "and then came."));
  }

  std::puts("-- a box for each camera; many at once; numbers nobody can read");
  {
    Plan boxes = Chain({"hall=nvurisrcbin", "mux=nvstreammux", "out=fakesink"});
    boxes.elements.push_back(
        {"lobby", "nvurisrcbin", {{"uri", "rtsp://lobby/live"}}, {}});
    boxes.elements[0].props = {{"uri", "rtsp://hall/live"}};
    boxes.links.push_back({{"lobby", "src", -1}, {"mux", "sink_1"}, "", {}});
    Explainer two(boxes);
    for (double ms = 250; ms <= 12000; ms += 250) {
      two.Add({ms,
               {Source("hall", 8, true), Source("lobby", ms < 3000 ? 8 : 0),
                Works("mux", 1, 8), Sink("out", 8)}});
    }
    GPS_CHECK(Says(two.Now(), Kind::kTrouble, "lobby",
                   "Nothing has come from rtsp://lobby/live for 9 seconds. "
                   "The other camera plays on."));
    GPS_CHECK_EQ(two.Incidents().size(), size_t(1));

    Plan many = Chain({"cams=nvmultiurisrcbin", "out=fakesink"});
    std::string& list = many.elements[0].props["uri-list"];
    for (int i = 0; i < 9; ++i) {
      list += "rtsp://10.0.0." + std::to_string(i) + ",";
    }
    Cameras nine(many);
    nine.Until(3000, {8, 8, 8, 8, 8, 8, 8, 8, 8});
    nine.Until(9000, {8, 8, 8, 8, 0, 0, 0, 0, 0});
    GPS_CHECK(Says(nine.explainer.Now(), Kind::kTrouble, "cams",
                   "from rtsp://10.0.0.6 for 6 seconds, nor from 2 more. The "
                   "other 4 cameras play on."));
    Explainer untold(many);
    for (double ms = 250; ms <= 9000; ms += 250) {
      untold.Add({ms, {Source("cams", 8, true), Sink("out", 8)}});
    }
    GPS_CHECK(Says(untold.Now(), Kind::kFine, "", "It keeps up."));
  }
  return gps::testing::Finish("explain_test");
}
