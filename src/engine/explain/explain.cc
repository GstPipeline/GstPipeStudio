// explain.cc – see explain.h.
// SPDX-License-Identifier: MIT
#include "engine/explain/explain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "engine/policy/policy.h"
#include "model/capswords/capswords.h"
#include "model/meter/meter.h"
#include "model/plan/plan.h"
#include "spoken/spoken.h"

namespace gps::engine {
namespace {

constexpr double kWindowMs = 5000;  // what is looked at
constexpr double kSureMs = 2000;    // less says nothing yet
constexpr double kStillMs = 1000;   // nothing for so long: no word of a pace
constexpr double kSilentMs = policy::kTellSilenceMs;
constexpr double kAtLimit = 0.95;  // of its time a thread can work: no more
constexpr double kPressed = 0.8;   // enough when pictures wait for it or are
                                   // lost before it
constexpr double kFull = 0.9;      // of what a queue may hold
constexpr double kLost = 0.01;     // of the pictures; less is not worth a word
constexpr double kAllOfThem =
    0.95;                       // of the promised: a second may cut one off
constexpr double kAlone = 0.7;  // one with this much of a thread's work is
                                // the slow one, not the company
constexpr double kWorthwhile = 0.8;  // a queue is advised when what is left in
                                     // one thread is no more than this

bool Has(std::string_view text, std::initializer_list<std::string_view> any) {
  return std::ranges::any_of(any, [&](std::string_view word) {
    return text.find(word) != std::string_view::npos;
  });
}

// Its time from an input to an output is spent waiting for the other inputs or
// for the clock, not working.
bool Waits(const model::Plan::Element& e) {
  if (Has(e.factory, {"demux"})) return false;
  if (Has(e.factory, {"mux", "mixer", "compositor", "funnel", "selector",
                      "interleave", "clocksync"})) {
    return true;
  }
  const auto sync = e.props.find("sync");
  return e.factory == "identity" && sync != e.props.end() &&
         sync->second != "false";
}

// A sink that shows each picture at its moment, so what leads to it waits.
// Those named here do so only when they are told to (measured, 1.20).
bool KeepsToTheClock(const model::Plan::Element& e) {
  const auto sync = e.props.find("sync");
  if (sync != e.props.end()) return sync->second != "false";
  return !Has("|" + e.factory + "|",
              {"|fakesink|", "|filesink|", "|multifilesink|", "|fdsink|",
               "|giosink|", "|giostreamsink|", "|checksumsink|"});
}

// What goes through it, in one word.
std::string_view Thing(std::string_view factory) {
  return Has(factory, {"audio", "aac", "opus", "vorbis", "mp3", "flac", "speex",
                       "wav", "alsa", "pulse", "volume"})
             ? "piece of sound"
             : "picture";
}

// "48", "4.8": no more figures than anyone reads.
std::string Figure(double value) {
  if (value >= 9.95) return std::to_string(std::llround(value));
  const std::int64_t tenths = std::llround(value * 10);
  const std::string whole = std::to_string(tenths / 10);
  return tenths % 10 ? whole + "." + std::to_string(tenths % 10) : whole;
}

// "6 seconds", "4 minutes", "3 hours"
std::string Lasting(double ms) {
  constexpr double kMinute = 60'000, kHour = 60 * kMinute;
  const auto in = [ms](double unit) {
    return std::to_string(std::llround(ms / unit));
  };
  return ms < 2 * kMinute ? in(1000) + " seconds"
         : ms < 2 * kHour ? in(kMinute) + " minutes"
                          : in(kHour) + " hours";
}

std::string NothingFrom(const std::string& who, double ms) {
  return "Nothing has come from " + who + " for " + Lasting(ms);
}

std::string Percent(double part) {
  return std::to_string(std::llround(100 * part)) + " %";
}

// A setting that makes an element faster; each was measured (1.20, a picture of
// 1080p or 720p). The first one that is not set yet is advised.
struct Setting {
  std::string_view factory;
  std::string_view property;
  std::string_view value;
  std::string_view enough;  // values that are as fast already, "|" around each
  std::string_view words;
};
constexpr std::array kSettings = {
    Setting{"x264enc", "speed-preset", "ultrafast", "|1|ultrafast|",
            "it then takes about a third of the time, and the video more room"},
    Setting{"x265enc", "speed-preset", "ultrafast", "|1|ultrafast|",
            "it then takes about a third of the time, and the video more room"},
    Setting{"vp8enc", "deadline", "1", "|1|", "it then works in real time"},
    Setting{"vp9enc", "cpu-used", "8", "|8|",
            "it then takes a fraction of the time, and the video more room"},
    Setting{"openh264enc", "complexity", "low", "|0|low|",
            "it then looks less far, and the video takes more room"},
    Setting{"videoconvert", "n-threads", "4", "|2|3|4|6|8|",
            "four threads then share its work"},
    Setting{"videoscale", "n-threads", "4", "|2|3|4|6|8|",
            "four threads then share its work"},
    Setting{"videoconvertscale", "n-threads", "4", "|2|3|4|6|8|",
            "four threads then share its work"},
    Setting{"nvinfer", "interval", "1", "|1|2|3|4|5|",
            "it then looks at every second picture"},
};

// ---- what the last seconds were like

struct Sum {
  std::uint64_t in = 0;
  std::uint64_t out = 0;
  std::uint64_t cycles = 0;
  std::uint64_t lost = 0;   // thrown away in a queue
  std::uint64_t late = 0;   // left out by a sink
  std::uint64_t shown = 0;  // and not left out
  double work_ms = 0;
  bool live = false;
  double full = -1;
  double promised = 0;  // pictures a second, by what comes in; 0: not said
  int in_thread = 0;
  int out_thread = 0;
};

// One thread's work, or that of an element with threads of its own.
struct Load {
  std::vector<std::string> elements;  // in the stream's order
  std::vector<double> work_ms;        // of each, in the whole time
  double share = 0;                   // of the time, 0 to 1
  bool own = false;                   // an element that hands on in a thread
                                      // of its own
};

class Look {
 public:
  Look(const model::Plan& plan, const std::deque<MetricsSample>& samples,
       double ms)
      : plan_(plan), ms_(ms), order_(model::FlowOrder(plan)) {
    for (const MetricsSample& s : samples) {
      for (const ElementMetrics& m : s.elements) {
        Sum& sum = sums_[m.element];
        sum.in += m.input_buffers;
        sum.out += m.output_buffers;
        sum.cycles += m.processing_cycles;
        if (m.lost_buffers > 0) sum.lost += m.lost_buffers;
        sum.late += m.qos_dropped;
        sum.shown += m.qos_processed;
        if (m.processing_ms > 0) {
          sum.work_ms += m.processing_ms * m.processing_cycles;
        }
        sum.live = sum.live || m.age_ms >= 0;
        if (m.queue_full >= 0) {
          sum.full = std::max(sum.full, 0.0) + m.queue_full / samples.size();
        }
        for (const model::Passage& p : m.passages) {
          if (!p.out) sum.promised = model::FrameRateOf(p.caps);
        }
        if (m.in_thread) sum.in_thread = m.in_thread;
        if (m.out_thread) sum.out_thread = m.out_thread;
      }
    }
  }

  bool live() const {
    return std::ranges::any_of(sums_,
                               [](const auto& s) { return s.second.live; });
  }
  const Sum& of(const std::string& element) const {
    static const Sum kNone;
    const auto it = sums_.find(element);
    return it == sums_.end() ? kNone : it->second;
  }
  double PerSecond(double count) const { return count * 1000 / ms_; }

  // The elements in the stream's order: each after those that lead to it.
  const std::vector<std::string>& Order() const { return order_; }

  // The busiest first.
  std::vector<Load> Loads() const {
    std::map<int, Load> threads;
    std::vector<Load> loads;
    for (const std::string& name : Order()) {
      const Sum& s = of(name);
      if (s.cycles == 0 || Waits(*plan_.Find(name))) continue;
      const bool own = s.in_thread != s.out_thread || s.in_thread == 0;
      Load& load = own ? loads.emplace_back() : threads[s.in_thread];
      load.own = own;
      load.elements.push_back(name);
      load.work_ms.push_back(s.work_ms);
      load.share += s.work_ms / ms_;
    }
    for (auto& [thread, load] : threads) loads.push_back(std::move(load));
    std::ranges::stable_sort(loads, std::ranges::greater{}, &Load::share);
    return loads;
  }

  // The queue pictures wait in before they come to it; empty: none.
  std::string QueueBefore(const std::string& element) const {
    std::string at = element;
    for (std::size_t steps = plan_.links.size(); steps > 0; --steps) {
      const auto link = std::ranges::find_if(
          plan_.links, [&](const auto& l) { return l.sink.element == at; });
      if (link == plan_.links.end()) return "";
      at = link->src.element;
      if (of(at).full >= 0) return at;
    }
    return "";
  }

  // Those that can do no more, of the loads. One with threads of its own seems
  // busy too while it waits for what comes after it; so it is none of them when
  // one of those is.
  std::vector<Load> AtTheirLimit(const std::vector<Load>& loads) const {
    std::vector<Load> full;
    std::ranges::copy_if(loads, std::back_inserter(full),
                         [&](const Load& load) { return AtItsLimit(load); });
    std::vector<Load> limits;
    std::ranges::copy_if(
        full, std::back_inserter(limits), [&](const Load& load) {
          if (!load.own) return true;
          const auto after = model::Behind(plan_, {load.elements.front()});
          return std::ranges::none_of(full, [&](const Load& other) {
            return after.contains(other.elements.front());
          });
        });
    return limits;
  }

  // Nearly all its time is gone, and what comes after it is shown at its
  // moment: whether it worked or stood there, its time does not tell.
  bool MayOnlyWait(const Load& load) const {
    return load.share >= kPressed && !live() &&
           LeadsToTheClock(load.elements.front());
  }

  static bool Loses(const Sum& s) {
    return s.in > 0 && static_cast<double>(s.lost) / s.in > kLost;
  }
  static double LatePart(const Sum& s) {
    const double all = static_cast<double>(s.late) + s.shown;
    return all > 0 ? s.late / all : 0;
  }
  // The sink that leaves out most; empty: none does.
  std::string LateAt() const {
    std::string worst;
    for (const auto& e : plan_.elements) {
      const double part = LatePart(of(e.name));
      if (part > kLost && (worst.empty() || part > LatePart(of(worst)))) {
        worst = e.name;
      }
    }
    return worst;
  }
  bool Late() const { return !LateAt().empty(); }

 private:
  bool AtItsLimit(const Load& load) const {
    if (load.elements.empty()) return false;
    const std::string& first = load.elements.front();
    const std::string queue = QueueBefore(first);
    // One with threads of its own may only wait for the clock or for a GPU: a
    // file's pictures that are shown at their moment fill every queue on the
    // way, and nothing is slow.
    const bool for_the_clock = load.own && !live() && LeadsToTheClock(first);
    const bool pressed =
        !queue.empty() &&
        ((of(queue).full >= kFull && !for_the_clock) || Loses(of(queue)));
    // One that hands on into the graphics card's memory waits there for room,
    // in the same thread: only what comes of it tells that from work.
    if (AtItsOwnSpeed(first) && (queue.empty() || !Loses(of(queue)))) {
      return false;
    }
    if (load.share >= kPressed && (pressed || Late())) return true;
    return load.share >= kAtLimit &&
           (!load.own || (queue.empty() && !live() && !for_the_clock));
  }
  bool LeadsToTheClock(const std::string& element) const {
    return !ClocksAfter(element).empty();
  }
  // Every sink after it that shows pictures at their moment gets as many as
  // there are: it cannot be quicker.
  bool AtItsOwnSpeed(const std::string& element) const {
    const std::vector<std::string> sinks = ClocksAfter(element);
    return !sinks.empty() &&
           std::ranges::all_of(sinks, [&](const std::string& sink) {
             const Sum& s = of(sink);
             return s.promised > 0 && LatePart(s) <= kLost &&
                    PerSecond(static_cast<double>(s.in)) >=
                        kAllOfThem * s.promised;
           });
  }
  std::vector<std::string> ClocksAfter(const std::string& element) const {
    const std::set<std::string> after = model::Behind(plan_, {element});
    std::vector<std::string> sinks;
    for (const auto& e : plan_.elements) {
      if (after.contains(e.name) && IsSink(e.name) && KeepsToTheClock(e)) {
        sinks.push_back(e.name);
      }
    }
    return sinks;
  }
  bool IsSink(const std::string& element) const {
    return std::ranges::none_of(
        plan_.links, [&](const auto& l) { return l.src.element == element; });
  }

  const model::Plan& plan_;
  double ms_;
  std::vector<std::string> order_;
  std::map<std::string, Sum> sums_;
};

// ---- what helps

struct Help {
  std::string words;
  Remedy remedy;
};

// A queue where the thread's work parts best; nullopt: it would not help much.
std::optional<Help> Part(const model::Plan& plan, const Load& load,
                         double pictures) {
  double all = 0;
  for (double ms : load.work_ms) all += ms;
  double best = kWorthwhile * all;
  const model::Plan::Link* at = nullptr;
  for (std::size_t i = 1; i < load.elements.size(); ++i) {
    const auto after = model::Behind(plan, {load.elements[i]});
    double behind = 0;
    for (std::size_t j = 0; j < load.elements.size(); ++j) {
      if (j == i || after.contains(load.elements[j])) behind += load.work_ms[j];
    }
    const double most = std::max(behind, all - behind);
    if (most >= best) continue;
    const model::Plan::Link* in = nullptr;
    int links = 0;
    for (const auto& l : plan.links) {
      if (l.sink.element != load.elements[i]) continue;
      in = &l;
      ++links;
    }
    if (links != 1) continue;
    best = most;
    at = in;
  }
  if (!at) return std::nullopt;
  return Help{"Put a queue between " + at->src.element + " and " +
                  at->sink.element +
                  ": both sides of it then work at the same time, and about " +
                  Figure(1000 * pictures / best) + " a second get through.",
              QueueAfter{at->src}};
}

Help Faster(const model::Plan::Element& e) {
  if (const auto wait = e.props.find("sleep-time");
      e.factory == "identity" && wait != e.props.end() && wait->second != "0") {
    return {
        "It waits that long on purpose: that is its sleep-time. Set it to 0.",
        SetProperty{e.name, "sleep-time", "0"}};
  }
  for (const Setting& s : kSettings) {
    if (s.factory != e.factory) continue;
    const auto now = e.props.find(std::string(s.property));
    if (now != e.props.end() &&
        s.enough.find("|" + now->second + "|") != std::string_view::npos) {
      continue;
    }
    return {"Set its " + std::string(s.property) + " to " +
                std::string(s.value) + ": " + std::string(s.words) + ".",
            SetProperty{e.name, std::string(s.property), std::string(s.value)}};
  }
  if (Thing(e.factory) != "picture") return {};
  if (Has(e.factory, {"avdec_"})) {
    return {
        "A decoder that uses the graphics card is faster; decodebin takes "
        "one when it is installed.",
        {}};
  }
  return {
      "Smaller pictures help: put a videoscale before it, with a smaller "
      "size on its link.",
      {}};
}

// ---- what is said

// The thread that can do no more.
Explanation Limited(const model::Plan& plan, const Look& look,
                    const Load& load) {
  double all = 0;
  std::size_t most = 0;
  for (std::size_t i = 0; i < load.work_ms.size(); ++i) {
    all += load.work_ms[i];
    if (load.work_ms[i] > load.work_ms[most]) most = i;
  }
  const std::string slowest = load.elements[most];
  const model::Plan::Element& e = *plan.Find(slowest);
  const double pictures = static_cast<double>(look.of(slowest).cycles);
  std::vector<std::string> heavy;  // those that matter
  for (std::size_t i = 0; i < load.elements.size(); ++i) {
    if (load.work_ms[i] >= 0.15 * all) heavy.push_back(load.elements[i]);
  }
  const bool alone = load.work_ms[most] >= kAlone * all || heavy.size() < 2;
  const double each_ms = (alone ? load.work_ms[most] : all) / pictures;

  Explanation said;
  said.element = slowest;
  said.mark = "slowest";
  const std::string queue = look.QueueBefore(load.elements.front());
  const bool loses = !queue.empty() && Look::Loses(look.of(queue));
  const std::string late = look.LateAt();
  said.kind = look.live() || loses || !late.empty()
                  ? Explanation::Kind::kTrouble
                  : Explanation::Kind::kPace;
  const bool trouble = said.kind == Explanation::Kind::kTrouble;
  const std::string who = alone ? slowest : Spoken(heavy);
  said.what = who +
              (trouble ? " cannot keep up: "
                       : (alone ? " sets the pace: " : " set the pace: ")) +
              (alone ? "it needs " : "they share a thread and need ") +
              Figure(each_ms) + " ms " + (alone ? "" : "together ") +
              "for each " + std::string(Thing(e.factory)) + ", so " +
              (trouble ? "at most " : "") + Figure(1000 / each_ms) +
              " a second get through.";
  if (loses) {
    said.what += " " + queue + " throws " +
                 Figure(look.PerSecond(look.of(queue).lost)) +
                 " a second away.";
  } else if (!late.empty()) {
    said.what += " " + late + " leaves out " +
                 Percent(Look::LatePart(look.of(late))) + " of them.";
  }
  std::optional<Help> help;
  if (!alone) help = Part(plan, load, pictures);
  if (!help) help = Faster(e);
  said.help = std::move(help->words);
  said.remedy = std::move(help->remedy);
  return said;
}

Explanation Fine(const model::Plan& plan, const Look& look,
                 const std::vector<Load>& loads) {
  Explanation said;
  said.what = "It keeps up.";
  // One with threads of its own may only have waited.
  const auto busiest = std::ranges::find(loads, false, &Load::own);
  if (busiest == loads.end()) return said;
  const Load& load = *busiest;
  if (look.MayOnlyWait(load)) return said;
  const auto most = std::ranges::max_element(load.work_ms);
  const std::string& name =
      load.elements[static_cast<std::size_t>(most - load.work_ms.begin())];
  if (!plan.Find(name) || load.share < 0.01) return said;
  said.what += " The busiest is " + name + ": its thread works " +
               Percent(std::min(load.share, 1.0)) + " of the time.";
  return said;
}

bool IsSource(const model::Plan& plan, const std::string& element) {
  return std::ranges::none_of(
      plan.links, [&](const auto& l) { return l.sink.element == element; });
}

// Whether a picture of the source's camera came since the sample before. A
// source that tells them not apart has one, or cannot be read: then no camera
// of it is said to be gone.
bool Gave(const MetricsSample& sample, const std::string& source,
          std::int64_t camera) {
  const auto m =
      std::ranges::find(sample.elements, source, &ElementMetrics::element);
  if (m == sample.elements.end()) return false;
  if (m->cameras.empty()) return m->output_buffers > 0;
  return std::ranges::any_of(m->cameras, [&](const model::FromCamera& from) {
    return from.camera == camera && from.pictures > 0;
  });
}

}  // namespace

Explainer::Explainer(model::Plan plan) : plan_(std::move(plan)) {
  for (const model::Plan::Element& e : plan_.elements) {
    for (const auto& [number, address] : NetworkCamerasOf(e)) {
      cameras_.push_back({e.name, number, address, {}});
    }
  }
}

bool Explainer::HoldsCameras(const std::string& element) const {
  return std::ranges::find(cameras_, element, &Camera::element) !=
         cameras_.end();
}

void Explainer::Hear(Giver& giver, bool gave, const std::string& element,
                     const std::string& who) {
  const double now = last_sample_ms_;
  double& since = giver.silent_since_ms;
  if (!gave) {
    if (giver.last_ms >= 0 && since < 0 && now - giver.last_ms >= kSilentMs) {
      since = giver.last_ms;
    }
    return;
  }
  if (since >= 0) {
    const double gap = now - since;
    incidents_.push_back(
        {element, since, gap, true,
         who + " gave nothing for " + Lasting(gap) +
             (giver.gave ? " and came back." : " and then came.")});
    since = -1;
  }
  giver.last_ms = now;
  giver.gave = true;
}

void Explainer::HearCameras(const MetricsSample& sample) {
  const auto gave = [&](const Camera& c) {
    return Gave(sample, c.element, c.number);
  };
  // Before the first picture of any of them a model may still be loading.
  if (std::ranges::none_of(cameras_, [&](const Camera& c) {
        return c.giver.last_ms >= 0 || gave(c);
      })) {
    return;
  }
  for (Camera& c : cameras_) {
    if (c.giver.last_ms < 0) c.giver.last_ms = sample.elapsed_ms;
    const bool was_silent = c.giver.silent_since_ms >= 0;
    Hear(c.giver, gave(c), c.element, c.address);
    const double since = c.giver.silent_since_ms;
    if (was_silent && since < 0) news_.push_back(incidents_.back().what);
    if (!was_silent && since >= 0) {
      news_.push_back(NothingFrom(c.address, sample.elapsed_ms - since) + ".");
    }
  }
}

std::vector<std::string> Explainer::News() { return std::exchange(news_, {}); }

void Explainer::Add(const MetricsSample& sample) {
  last_sample_ms_ = sample.elapsed_ms;
  for (const ElementMetrics& m : sample.elements) {
    if (m.age_ms >= 0) live_seen_ = true;
  }
  for (const ElementMetrics& m : sample.elements) {
    Seen& seen = seen_[m.element];
    if (m.input_buffers && seen.first_in_ms < 0) {
      seen.first_in_ms = sample.elapsed_ms;
    }
    const bool gave = m.output_buffers > 0;
    if (gave || (live_seen_ && IsSource(plan_, m.element) &&
                 !HoldsCameras(m.element))) {
      Hear(seen.out, gave, m.element, m.element);
    }
    if (m.input_buffers || gave) moved_ms_ = sample.elapsed_ms;
  }
  HearCameras(sample);
  kept_.push_back(sample);
  while (kept_.size() > 1 &&
         kept_.back().elapsed_ms - kept_.front().elapsed_ms >= kWindowMs) {
    begin_ms_ = kept_.front().elapsed_ms;
    kept_.pop_front();
  }
}

std::optional<Explanation> Explainer::GoneCameras() const {
  constexpr std::size_t kNamed = 3;
  Explanation said;
  said.kind = Explanation::Kind::kTrouble;
  std::size_t gone = 0;
  std::size_t here = 0;  // of one element
  for (const Camera& c : cameras_) {
    if (c.giver.silent_since_ms < 0) continue;
    if (gone == 0 || c.element == said.element) ++here;
    if (++gone > kNamed) continue;
    const double ms = last_sample_ms_ - c.giver.silent_since_ms;
    if (gone == 1) {
      said.element = c.element;
      said.what = NothingFrom(c.address, ms);
    } else {
      said.what += ", from " + c.address + " for " + Lasting(ms);
    }
  }
  if (gone == 0) return std::nullopt;
  if (gone > kNamed) {
    said.what += ", nor from " + std::to_string(gone - kNamed) + " more";
  }
  said.what += ".";
  said.mark =
      here == 1 ? "camera gone" : std::to_string(here) + " cameras gone";
  const std::size_t others = cameras_.size() - gone;
  if (others == 1) said.what += " The other camera plays on.";
  if (others > 1) {
    said.what += " The other " + std::to_string(others) + " cameras play on.";
  }
  const std::vector<std::string> asking = AskingAgain(plan_);
  if (std::ranges::find(asking, said.element) != asking.end()) {
    said.help = "DeepStream asks it again, about once a minute.";
  }
  return said;
}

std::vector<Explanation> Explainer::AllNow() const {
  if (kept_.empty()) return {};
  const double now = kept_.back().elapsed_ms;
  const Look look(plan_, kept_, std::max(now - begin_ms_, 1.0));
  const auto trouble = [](const std::string& element, std::string what,
                          std::string help, std::string mark) {
    return Explanation{Explanation::Kind::kTrouble,
                       element,
                       std::move(what),
                       std::move(help),
                       {},
                       std::move(mark)};
  };
  constexpr const char* kNothing = "gives nothing";

  // Nothing came since the run began, as a check would say it.
  if (const Silence& silence = kept_.back().silence; !silence.message.empty()) {
    return {trouble(silence.element, silence.message, "", kNothing)};
  }
  // Nothing comes yet, or no longer.
  bool flows = false;
  std::vector<Explanation> findings;
  for (const std::string& name : look.Order()) {
    const auto it = seen_.find(name);
    if (it == seen_.end()) continue;
    const Seen& seen = it->second;
    const auto leads = [&](bool out) {
      return std::ranges::any_of(plan_.links, [&](const auto& l) {
        return (out ? l.src.element : l.sink.element) == name;
      });
    };
    if (!leads(true)) {
      flows = flows || seen.first_in_ms >= 0;
      continue;
    }
    const bool source = !leads(false);
    if (seen.out.last_ms < 0) {
      const double since = source ? 0 : seen.first_in_ms;
      if (since >= 0 && now - since < kSilentMs) return {};
    } else if (const double ms = now - seen.out.last_ms;
               source && look.live() && ms >= kSilentMs &&
               !HoldsCameras(name)) {
      findings.push_back(
          trouble(name, NothingFrom(name, ms) + ".", "", kNothing));
    }
  }
  const bool silent = !findings.empty();
  if (auto gone = GoneCameras()) findings.push_back(*std::move(gone));
  if (silent) return findings;
  if (findings.empty() && flows && now - moved_ms_ >= kSilentMs) {
    return {trouble("",
                    "Nothing has moved for " + Lasting(now - moved_ms_) + ".",
                    "The log may say what it waits for.", "")};
  }
  if (!flows || now - begin_ms_ < kSureMs || now - moved_ms_ >= kStillMs) {
    return findings;
  }

  std::set<std::string> explained_queues;
  bool explained_late = false;
  const std::vector<Load> loads = look.Loads();
  for (const Load& load : look.AtTheirLimit(loads)) {
    const std::string queue = look.QueueBefore(load.elements.front());
    const bool loses = !queue.empty() && Look::Loses(look.of(queue));
    if (loses) explained_queues.insert(queue);
    if (!loses && !look.LateAt().empty()) explained_late = true;
    findings.push_back(Limited(plan_, look, load));
  }
  // Lost, though nothing measured is at its limit.
  for (const std::string& name : look.Order()) {
    if (explained_queues.contains(name)) continue;
    const Sum& s = look.of(name);
    if (!Look::Loses(s)) continue;
    findings.push_back(
        trouble(name,
                name + " throws away " + Figure(look.PerSecond(s.lost)) +
                    " of " + Figure(look.PerSecond(s.in)) +
                    " a second: what comes after it takes too few.",
                "When that happens only at times, a longer queue helps: "
                "raise its max-size-buffers.",
                "throws some away"));
  }
  if (!explained_late) {
    std::vector<std::pair<double, std::string>> late_sinks;
    for (const std::string& name : look.Order()) {
      const double part = Look::LatePart(look.of(name));
      if (part > kLost) late_sinks.emplace_back(part, name);
    }
    std::ranges::stable_sort(late_sinks, std::ranges::greater{},
                             &std::pair<double, std::string>::first);
    for (const auto& [part, late] : late_sinks) {
      Explanation said =
          trouble(late,
                  late + " leaves out " + Percent(part) +
                      " of the pictures: they come too late to be shown.",
                  "When every picture matters more than the right moment, set "
                  "its sync to false.",
                  "too late");
      said.remedy = SetProperty{late, "sync", "false"};
      findings.push_back(std::move(said));
    }
  }
  if (findings.empty()) findings.push_back(Fine(plan_, look, loads));
  return findings;
}

std::optional<Explanation> Explainer::Now() const {
  const std::vector<Explanation> all = AllNow();
  return all.empty() ? std::nullopt : std::optional<Explanation>(all.front());
}

std::vector<Incident> Explainer::Incidents() const {
  std::vector<Incident> out = incidents_;
  const auto still = [&](const Giver& giver, const std::string& element,
                         const std::string& who) {
    const double since = giver.silent_since_ms;
    if (since < 0) return;
    const double gap = last_sample_ms_ - since;
    out.push_back({element, since, gap, false, NothingFrom(who, gap) + "."});
  };
  for (const std::string& name : model::FlowOrder(plan_)) {
    if (!IsSource(plan_, name)) continue;
    const auto it = seen_.find(name);
    if (it != seen_.end()) still(it->second.out, name, name);
  }
  for (const Camera& c : cameras_) still(c.giver, c.element, c.address);
  return out;
}

}  // namespace gps::engine
