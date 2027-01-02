// local.cc – see local.h. The numbers are engine.policy's.
// SPDX-License-Identifier: MIT
#include "engine/local/local.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "base64/base64.h"
#include "engine/api/api.h"
#include "engine/chroma/chroma.h"
#include "engine/copies/copies.h"
#include "engine/deepstream/deepstream.h"
#include "engine/metadata/metadata.h"
#include "engine/metrics/metrics.h"
#include "engine/policy/policy.h"
#include "engine/shape/shape.h"
#include "engine/silence/silence.h"
#include "engine/unset/unset.h"
#include "engine/verdict/verdict.h"
#include "gst/crash/crash.h"
#include "gst/parse/parse.h"
#include "gst/pipeline/pipeline.h"
#include "gst/pretend/pretend.h"
#include "gst/registry/registry.h"
#include "gst/standin/standin.h"
#include "gst/unseen/unseen.h"
#include "gst/value/caps.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/clock/clock.h"
#include "os/packages/packages.h"

namespace gps::engine {
namespace {

using End = RunResult::End;

constexpr int kBusPollMs = 50;  // how long one look at the bus waits
constexpr int kLateLooks = 50;  // messages read when the time is up
constexpr size_t kMaxQueuedLines =
    10000;  // log lines held for the observer; beyond that the oldest go

// Lines may come from GStreamer's streaming threads; the observer hears them on
// the run's thread only.
class LineQueue {
 public:
  void Push(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (lines_.size() >= kMaxQueuedLines) {
      lines_.pop_front();
      ++dropped_;
    }
    lines_.push_back(line);
  }
  template <class Fn>
  void Drain(const Fn& log) {
    std::deque<std::string> lines;
    size_t dropped = 0;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      lines.swap(lines_);
      std::swap(dropped, dropped_);
    }
    if (dropped) log("(" + std::to_string(dropped) + " log lines dropped)");
    for (const std::string& l : lines) log(l);
  }
  void DrainTo(RunObserver& observer) {
    Drain([&](const std::string& l) { observer.Log(l); });
  }

 private:
  std::mutex mutex_;
  std::deque<std::string> lines_;
  size_t dropped_ = 0;
};

// The setting that an element which does not start is waiting for.
std::optional<std::string> Unset(const model::Plan& plan,
                                 const std::string& element) {
  const model::Plan::Element* e = plan.Find(element);
  if (e == nullptr) return std::nullopt;
  const auto factory = gst::Factory(e->factory);
  const auto* there = std::get_if<model::FactoryInfo>(&factory);
  return there ? UnsetOf(*e, *there) : std::nullopt;
}

// What keeps an element from starting, with what it lacks.
Diagnostic WhyNot(const model::Plan& plan, const gst::Refusal& refusal) {
  const auto& [element, said, of_setting] = refusal;
  if (auto asks = AsksFor(plan, element, said)) return *asks;
  Diagnostic d{element, {}, said, true};
  const auto unset =
      said.empty() || of_setting ? Unset(plan, element) : std::nullopt;
  if (unset) d.settings = {{*unset, ""}};
  if (said.empty()) {
    d.message = "It could not be started, and does not say why.";
    if (unset) d.message += " Its " + *unset + " is not set; that may be it.";
  }
  return d;
}

// What an element reads beside a picture though nobody wrote it.
std::vector<Diagnostic> UnwrittenIn(const model::Plan& plan) {
  std::set<std::string> strangers;
  for (const model::Plan::Element& e : plan.elements) {
    if (!gst::IsGStreamers(e.factory)) strangers.insert(e.factory);
  }
  std::vector<Diagnostic> out = Unwritten(plan, ReadingsAsSet(plan), strangers);
  for (Diagnostic& d : out) {
    if (!d.between.empty()) d.settings = NeededBy(d.between.front());
  }
  return out;
}

// What is known of it before it is started.
std::vector<Diagnostic> KnownOf(const model::Plan& plan) {
  std::vector<Diagnostic> known = UnwrittenIn(plan);
  std::ranges::move(CheckDeepStream(plan), std::back_inserter(known));
  return known;
}

// Why it is not started at all: DeepStream says nothing one understands of a
// model whose file is not there, and ends the whole program without a batch.
std::optional<Diagnostic> WhyNotStarted(const std::vector<Diagnostic>& known) {
  const auto it = std::ranges::find(known, true, &Diagnostic::is_error);
  return it == known.end() ? std::nullopt : std::optional(*it);
}

std::vector<std::string> NamesIn(const model::Plan& plan) {
  std::vector<std::string> names;
  for (const model::Plan::Element& e : plan.elements) names.push_back(e.name);
  return names;
}

PadReport ReportOf(const gst::PadState& p);

std::vector<PadReport> ReportsOf(const gst::LivePipeline& pipe) {
  std::vector<PadReport> reports;
  for (const gst::PadState& p : pipe.pads()) reports.push_back(ReportOf(p));
  return reports;
}

// Of a crash in this element; one the pipeline put in itself is nobody's.
Diagnostic CrashIn(const model::Plan& plan, const std::string& element) {
  if (!plan.Find(element)) {
    return {"",
            {},
            "The program crashed, and GStreamer cannot tell in which element.",
            true};
  }
  if (auto why = WhyItCrashed(plan, element)) return *std::move(why);
  return {element, {}, "It crashed, and took the whole program with it.", true};
}

// What the bus holds; of an element that does not say why it failed, why.
std::optional<gst::BusEvent> Next(const model::Plan& plan,
                                  gst::LivePipeline& pipe, int timeout_ms) {
  auto event = pipe.PollBus(timeout_ms);
  if (!event || event->kind != gst::BusEvent::Kind::kError) return event;
  std::string why = WhyNotDecoded(event->factory, event->given);
  if (why.empty()) {
    const auto known =
        WhyItFailed(plan, event->element, ReportsOf(pipe), event->address);
    if (known) why = known->message;
  }
  if (!why.empty()) {
    event->text = why;
    event->message = event->element + ": " + why;
  }
  return event;
}

Diagnostic At(const gst::Disagreement& d) {
  return {d.src.element, model::PadText(d.src), d.message, true,
          d.between,     d.before_caps};
}

Silence SilenceBehind(const gst::Disagreement& d) {
  return {d.src.element, d.message, {At(d)}};
}

// What a pipeline waits for in vain: a link that no format can pass is a
// proof, what came through the pads tells the rest.
Silence WaitsFor(const gst::LivePipeline& pipe, const model::Plan& plan,
                 const std::vector<model::FactoryEntry>& factories,
                 double waited_ms, bool ended = false) {
  if (const auto untold = pipe.UntoldDisagreement()) {
    return SilenceBehind(*untold);
  }
  return SilenceOf(plan, pipe.pads(), factories,
                   static_cast<std::int64_t>(waited_ms), ended);
}

class LocalRun : public RunControl {
 public:
  LocalRun(model::Plan plan, model::ParamValues values, RunOptions options,
           std::shared_ptr<RunObserver> observer)
      : plan_(std::move(plan)),
        values_(std::move(values)),
        options_(options),
        observer_(std::move(observer)) {
    ended_ = std::async(std::launch::async, [this] { return Work(); });
  }
  LocalRun(const LocalRun&) = delete;
  LocalRun& operator=(const LocalRun&) = delete;
  ~LocalRun() override {
    Stop();
    Wait();
  }
  void Stop() override {
    if (stopRequested_.exchange(true)) cut_off_ = true;
  }
  bool WaitFor(std::int64_t ms) override {
    return ended_.wait_for(std::chrono::milliseconds(ms)) ==
           std::future_status::ready;
  }
  RunResult Wait() override { return ended_.get(); }

 private:
  bool GaveNothing(const std::string& element,
                   const std::vector<gst::PadState>& pads) const {
    return std::ranges::none_of(
               plan_.links,
               [&](const auto& l) { return l.sink.element == element; }) &&
           std::ranges::none_of(pads, [&](const gst::PadState& p) {
             return p.element == element && p.passed > 0;
           });
  }
  RunResult Work() {
    const os::Moment begin = os::Now();
    RunResult result = Execute(begin);
    result.ms = os::MsSince(begin);
    lines_.DrainTo(*observer_);
    observer_->Finished(result);
    return result;
  }

  void FailedAt(const gst::Refusal& refusal, RunResult& result) const {
    const Diagnostic why = WhyNot(plan_, refusal);
    // In GStreamer's words it is told as every error of a run, by its name.
    const std::string by = refusal.text.empty() ? "" : why.element + ": ";
    result = {End::kError, by + why.message, why.element};
    result.settings = why.settings;
  }
  RunResult Execute(os::Moment begin) {
    if (plan_.elements.empty()) {
      return {End::kRefused, policy::kNothingYet, "", 0};
    }
    if (auto e = model::Check(plan_)) return {End::kError, e->message, "", 0};
    if (auto e = model::CheckValues(plan_, values_)) {
      return {End::kError, e->message, "", 0};
    }
    plan_ = model::With(std::move(plan_), values_);
    if (const auto why = WhyNotStarted(KnownOf(plan_))) {
      return {End::kError, why->element + ": " + why->message, why->element, 0};
    }
    const gst::CrashWatch crash([&](const std::string& element) {
      const Diagnostic why = CrashIn(plan_, element);
      const std::string by = why.element.empty() ? "" : why.element + ": ";
      observer_->Ending(
          {End::kError, by + why.message, why.element, os::MsSince(begin)});
    });
    gst::Options gopts;
    gopts.meter = options_.measure;
    gopts.mark = !options_.previews.empty();
    // Nothing is kept of a run that is only looked at: its end is not waited
    // for, which takes seconds when a film is read ahead.
    if (!options_.previews.empty()) cut_off_ = true;
    // Only bounded, owned JPEGs leave a streaming thread. Never block one on
    // the worker connection. The pipeline dies before its callbacks' storage.
    std::mutex preview_mutex;
    std::vector<std::deque<Preview>> pending(options_.previews.size());
    for (const std::string& name : options_.previews) {
      const auto* encoder = plan_.Find(name);
      if (!encoder || encoder->factory != "jpegenc" ||
          plan_.Find("gps_fakesink_" + name)) {
        return {End::kError, "Invalid preview endpoint", name, 0};
      }
      gopts.host_ports.push_back({name, name, "src", true, "", false});
    }
    auto created = gst::LivePipeline::Create(
        plan_, gopts, [this](const std::string& l) { lines_.Push(l); });
    if (created.error) {
      return {End::kError, created.error->message, created.error->element, 0,
              created.error->absent};
    }
    gst::LivePipeline& pipe = *created.pipeline;
    if (auto problem = ProblemOf(pipe.snapshot(), false)) return *problem;

    for (std::size_t i = 0; i < pending.size(); ++i) {
      pipe.OnFrame(options_.previews[i], [&, i](const gst::Frame& f) {
        if (!f.data || f.size > 512 * 1024) return;
        Preview picture{
            static_cast<int>(i), f.pts_ns, f.request_id,
            std::string(reinterpret_cast<const char*>(f.data), f.size)};
        std::lock_guard<std::mutex> guard(preview_mutex);
        if (pending[i].size() >= 16) pending[i].pop_front();
        pending[i].push_back(std::move(picture));
      });
    }
    auto publish = [&] {
      if (pending.empty()) return;
      MetricsSample frames;
      {
        std::lock_guard<std::mutex> guard(preview_mutex);
        for (auto& queue : pending) {
          while (!queue.empty()) {
            frames.pictures.push_back(std::move(queue.front()));
            queue.pop_front();
          }
        }
      }
      if (frames.pictures.empty()) return;
      for (auto& p : frames.pictures) p.encoded = base64::ForLink(p.encoded);
      frames.elapsed_ms = os::MsSince(begin);
      observer_->Sample(frames);
    };
    RunResult result;
    os::Moment last_sample = begin;
    SilenceWatch watch(plan_);
    std::vector<model::FactoryEntry> factories;  // once something is silent
    Silence silence;
    auto sample = [&] {
      last_sample = os::Now();
      lines_.DrainTo(*observer_);
      MetricsSample now =
          metrics::SampleOf(pipe.ReadMeter(), os::MsSince(begin));
      if (const auto waited = watch.Waited(now)) {
        if (factories.empty()) factories = gst::Factories();
        now.silence =
            WaitsFor(pipe, plan_, factories, static_cast<double>(*waited));
      }
      silence = now.silence;
      observer_->Sample(now);
    };
    const bool refused = !pipe.Play();
    const os::Moment played = os::Now();
    std::optional<End>
        stopping;  // Interrupted or Timeout once EOS has been sent
    bool nothing_came = false;
    bool closed = false;  // the window it was shown in: a stop too
    os::Moment stop_since, arrived_at, said_at;
    std::uint64_t arrived = 0;
    for (;;) {
      publish();
      lines_.DrainTo(*observer_);
      if (options_.measure &&
          os::MsSince(last_sample) >= metrics::kSampleEveryMs) {
        sample();
      }
      if (auto problem = ProblemOf(pipe.snapshot(), true)) {
        result = *problem;
        break;
      }
      if (!stopping) {
        std::optional<End> reason;
        if (stopRequested_ || closed) {
          reason = End::kInterrupted;
        } else if (options_.timeout_ms > 0 &&
                   os::MsSince(begin) > options_.timeout_ms) {
          reason = End::kTimeout;
        }
        if (reason &&
            !pipe.SendEos()) {  // nothing started yet: nothing to finish
          result.end = *reason;
          nothing_came = true;
          break;
        }
        if (reason) {
          stopping = reason;
          stop_since = arrived_at = said_at = os::Now();
          arrived = pipe.ending().arrived;
        }
      } else {
        const gst::Ending ending = pipe.ending();
        if (ending.arrived != arrived) arrived_at = os::Now();
        arrived = ending.arrived;
        if (cut_off_ || (closed && ending.writes.empty()) ||
            !policy::MayFinish(os::MsSince(stop_since), os::MsSince(arrived_at),
                               ending.sources_ended)) {
          result.end = *stopping;
          if (!ending.writes.empty()) {
            result.element = ending.writes;
            result.message =
                "cut off before its end: the file may not be complete";
          }
          break;
        }
        if (os::MsSince(said_at) >= policy::kFinishSayMs) {
          said_at = os::Now();
          observer_->Log(std::string(policy::kFinishSays));
        }
      }
      const auto event = Next(plan_, pipe, kBusPollMs);
      // What the others say then is only that the screen is gone.
      closed = closed || (event && event->window_closed);
      if (closed && event && event->kind == gst::BusEvent::Kind::kError) {
        continue;
      }
      const auto end = event ? EndOf(*event, pipe.snapshot()) : std::nullopt;
      if (!end) {
        if (refused && os::MsSince(played) > policy::kSilentStartMs) {
          const auto silent = pipe.Refusing(NamesIn(plan_));
          FailedAt(silent.empty() ? gst::Refusal{} : silent.front(), result);
          break;
        }
        continue;
      }
      result = *end;
      if (refused && result.end == End::kError && !event->disagreement) {
        FailedAt({event->element, event->text, event->of_setting}, result);
      }
      if (result.end == End::kEos && stopping) result.end = *stopping;
      break;
    }
    publish();
    if (options_.measure) sample();  // what the last interval held
    if (result.end == End::kEos || result.end == End::kInterrupted ||
        result.end == End::kTimeout) {
      // It may have ended before the loop looked.
      pipe.CheckMissing(nothing_came);
      if (auto problem = ProblemOf(pipe.snapshot(), true)) {
        result = *problem;
        // Of a source that gave nothing this is what is to be said, however
        // short the run was.
        if (options_.measure && GaveNothing(result.element, pipe.pads())) {
          const double waited = os::MsSince(played);
          const double start = os::MsSince(begin) - waited;
          if (waited < start && waited < policy::kTellSilenceMs) {
            result.element.clear();
            result.message = "It took " + os::InWords(start) +
                             " to start, and was stopped before anything came. "
                             "Let it play longer.";
          } else {
            const Silence all = WaitsFor(pipe, plan_, gst::Factories(), waited);
            result.element = all.element;
            result.message = all.message;
          }
        }
      } else if (const auto untold = pipe.UntoldDisagreement()) {
        if (result.end == End::kEos) result.end = End::kError;
        result.element = untold->src.element;
        result.message = untold->message;
      }
    }
    if (result.message.empty() &&
        (result.end == End::kInterrupted || result.end == End::kTimeout)) {
      result.message = silence.message;
      result.element = silence.element;
    }
    result.ms = os::MsSince(begin);
    if (options_.measure) {
      for (const gst::PadState& p : pipe.pads()) {
        if (p.is_src && p.linked && !p.caps.empty()) {
          result.pads.push_back(ReportOf(p));
        }
      }
    }
    lines_.DrainTo(*observer_);
    observer_->Ending(result);
    pipe.Stop();
    return result;
  }

  model::Plan plan_;
  model::ParamValues values_;
  RunOptions options_;
  std::shared_ptr<RunObserver> observer_;
  std::atomic<bool> stopRequested_{false};
  std::atomic<bool> cut_off_{false};  // asked to stop a second time
  LineQueue lines_;
  std::shared_future<RunResult> ended_;
};

// ---- validation

PadReport ReportOf(const gst::PadState& p) {
  PadReport r;
  r.element = p.element;
  r.pad = p.pad;
  r.identity = p.identity;
  r.template_name = p.template_name;
  r.presence = p.presence;
  r.is_src = p.is_src;
  r.linked = p.linked;
  r.temporary_end = p.temporary_end;
  r.unknown_data = p.unknown_data;
  r.spare = p.spare;
  r.caps = p.caps;
  r.allowed = p.allowed;
  r.allowed_structures = p.allowed_structures;
  return r;
}

std::string RefusalText(const gst::LinkRefusal& r) {
  return model::SpokenName(r.src) + " -> " + model::DisplayName(r.sink) + ": " +
         r.reason;
}

void SetProblem(Report& r, Report::Status status, const std::string& message,
                const std::string& element = "") {
  r.status = status;
  r.message = message;
  r.error_element = element;
}

// Every element that is not installed, at its place in the plan.
void Mark(const model::Plan& plan, Report& r) {
  for (const model::Plan::Element& e : plan.elements) {
    for (const os::Absent& a : r.absent) {
      if (a.element == e.factory) {
        r.diagnostics.push_back({e.name, {}, os::Say({a}), true});
      }
    }
  }
}

// The outputs of the element that came while it played, by their names.
std::vector<std::string> CameFrom(const std::string& element,
                                  const std::vector<PadReport>& pads) {
  std::vector<std::string> came;
  for (const PadReport& p : pads) {
    if (p.is_src && p.element == element &&
        p.presence == model::PadPresence::kSometimes) {
      came.push_back(p.pad);
    }
  }
  return came;
}

const char* SettledText(policy::Settled s) {
  switch (s) {
    case policy::Settled::kPart:
      return "no element is a source: nothing to wait for";
    case policy::Settled::kUnknownDataGrace:
      return "no ASYNC_DONE expected: an end sees unknown data, the other ends "
             "are ready";
    case policy::Settled::kLiveCaps:
      return "live pipeline: all links and caps negotiated; waiting for live "
             "input";
    case policy::Settled::kLiveIdle:
      return "live pipeline: links ready, waiting for live input";
    case policy::Settled::kNo:
      break;
  }
  return "";
}

// Whether something got to an end of the pipeline: into an element without
// outputs, or out of an output that is still free.
bool Arrived(const std::vector<gst::PadState>& pads) {
  return std::ranges::any_of(pads, [&pads](const gst::PadState& p) {
    if (p.passed <= 0) return false;
    return p.is_src ? p.temporary_end
                    : std::ranges::none_of(pads, [&p](const auto& out) {
                        return out.is_src && out.element == p.element;
                      });
  });
}

void SetProblem(Report& r, Report::Status status, const Silence& silence) {
  SetProblem(r, status, silence.message, silence.element);
  r.diagnostics.insert(r.diagnostics.end(), silence.places.begin(),
                       silence.places.end());
}

// GStreamer stops at the first that does not start. The others that may be
// waiting for a setting are asked too: one round with the user, not one each.
std::vector<gst::Refusal> AllThatRefuse(gst::LivePipeline& pipe,
                                        const model::Plan& plan,
                                        const gst::BusEvent& first) {
  std::vector<std::string> waiting;
  for (const std::string& name : NamesIn(plan)) {
    if (name == first.element || Unset(plan, name)) waiting.push_back(name);
  }
  std::vector<gst::Refusal> all = pipe.Refusing(waiting);
  const auto same =
      std::ranges::find(all, first.element, &gst::Refusal::element);
  const gst::Refusal said{first.element, first.text, first.of_setting};
  if (same == all.end()) {
    all.insert(all.begin(), said);
  } else {
    *same = said;
  }
  return all;
}

// Without being played: the elements only say what they are waiting for.
void AskOnly(gst::LivePipeline& pipe, const model::Plan& plan,
             const std::vector<Diagnostic>& known, Report& r) {
  std::vector<std::string> waiting;
  for (const std::string& name : NamesIn(plan)) {
    if (Unset(plan, name)) waiting.push_back(name);
  }
  std::ranges::copy_if(known, std::back_inserter(r.diagnostics),
                       &Diagnostic::is_error);
  for (const gst::Refusal& refusal : pipe.Refusing(waiting)) {
    r.diagnostics.push_back(WhyNot(plan, refusal));
  }
  const std::vector<std::string> flow = model::FlowOrder(plan);
  std::ranges::stable_sort(r.diagnostics, {}, [&flow](const Diagnostic& d) {
    return std::ranges::find(flow, d.element) - flow.begin();
  });
  const Diagnostic first = r.diagnostics.front();
  SetProblem(r, Report::Status::kError, first.message, first.element);
}

void SetProblems(const model::Plan& plan,
                 const std::vector<gst::Refusal>& refusals, Report& r) {
  for (const gst::Refusal& refusal : refusals) {
    r.diagnostics.push_back(WhyNot(plan, refusal));
  }
  const Diagnostic first =
      refusals.empty() ? WhyNot(plan, {}) : r.diagnostics.front();
  SetProblem(r, Report::Status::kError, first.message, first.element);
}

// The loop: start, then look until the plan settled, failed, timed out or was
// cancelled.
void Settle(gst::LivePipeline& pipe, const model::Plan& plan,
            std::int64_t timeout_ms, const CancelToken& cancel,
            os::Moment begin, LineQueue& lines,
            const std::function<void(const std::string&)>& say, Report& r) {
  using Status = Report::Status;
  // An element that loads a model does it here.
  const bool refused = !pipe.Start();
  const os::Moment started = os::Now();
  const std::int64_t wait_ms =
      policy::WaitAfterStartMs(timeout_ms, os::MsSince(begin));
  const bool fanout = !policy::UnqueuedBranches(plan).empty();
  const std::optional<Silence> part =
      PartOf(plan, pipe.pads(), gst::Factories());
  std::optional<double> unknown_at;
  double progress_at = 0, looked_at = 0;
  int negotiated = 0;
  const auto silence = [&](double waited, bool ended = false) {
    return WaitsFor(pipe, plan, gst::Factories(), waited, ended);
  };
  // Nothing passes a link with no format on both sides, however long one waits.
  const auto disagree = [&] {
    const auto untold = pipe.UntoldDisagreement();
    if (untold) SetProblem(r, Status::kError, SilenceBehind(*untold));
    return untold.has_value();
  };
  for (bool settled = false; !settled;) {
    lines.Drain(say);
    if (cancel.cancelled()) {
      r.status = Status::kError;
      r.message =
          "stopped before the pipeline settled, because the tool was asked to "
          "stop";
      return;
    }
    const gst::Snapshot snap = pipe.snapshot();
    if (snap.failure) {
      SetProblem(r, Status::kError, snap.failure->message,
                 snap.failure->element);
      return;
    }
    if (!snap.missing_pads.empty()) {
      r.status = Status::kPadMissing;
      return;
    }
    const gst::Readiness ready = pipe.readiness();
    const double now = os::MsSince(started);
    if (ready.negotiated != negotiated) {
      negotiated = ready.negotiated;
      progress_at = now;
    }
    const policy::Settled why = policy::settled(
        {now, progress_at, pipe.IsLive(), unknown_at, ready.ends_have_caps,
         ready.all_linked_pads_have_caps, ready.all_planned_links_connected,
         !snap.refused_links.empty(), part.has_value(), fanout});
    // With one that would not start nothing is settled, whatever the rest says.
    if (why != policy::Settled::kNo && !refused) {
      if (say) say(SettledText(why));
      r.part = why == policy::Settled::kPart;
      if (r.part && !part->element.empty()) {
        SetProblem(r, Status::kError, *part);
      } else if (r.part) {
        r.message = part->message;
      } else if (why == policy::Settled::kLiveIdle) {
        r.message = silence(now).message;
      }
      return;
    }
    if (!snap.refused_links.empty() &&
        now - progress_at > static_cast<double>(policy::kRefusedGraceMs)) {
      SetProblem(r, Status::kError, snap.refused_links.front().reason);
      return;
    }
    // Late, it still reads what the bus holds: an element that failed after a
    // long start said why.
    const bool late = now > static_cast<double>(wait_ms);
    if (late || now - std::max(progress_at, looked_at) >
                    static_cast<double>(policy::kRefusedGraceMs)) {
      looked_at = now;
      if (disagree()) return;
    }
    auto event = Next(plan, pipe, late ? 0 : kBusPollMs);
    // No event can also be a message that says nothing: look behind it.
    for (int i = 0; late && !event && i < kLateLooks; ++i) {
      event = Next(plan, pipe, 0);
    }
    if (!event && late) {
      SetProblem(r, Status::kTimeout, silence(static_cast<double>(wait_ms)));
      return;
    }
    if (!event) {
      if (refused && now > static_cast<double>(policy::kSilentStartMs)) {
        SetProblems(plan, pipe.Refusing(NamesIn(plan)), r);
        return;
      }
      continue;
    }
    switch (event->kind) {
      case gst::BusEvent::Kind::kAsyncDone:  // an end makes it ready too
      case gst::BusEvent::Kind::kEos:
        settled = !refused;
        if (settled && disagree()) return;
        if (settled && !Arrived(pipe.pads())) {
          r.message = silence(now, true).message;
        }
        break;
      case gst::BusEvent::Kind::kUnknownData:
        unknown_at = os::MsSince(started);
        break;
      case gst::BusEvent::Kind::kError:
        if (const auto& d = event->disagreement) {
          SetProblem(r, Status::kError, d->message);
          r.diagnostics.push_back(At(*d));
          return;
        }
        if (refused) {
          SetProblems(plan, AllThatRefuse(pipe, plan, *event), r);
        } else {
          SetProblem(r, Status::kError, event->text, event->element);
        }
        return;
      case gst::BusEvent::Kind::kWarning:
        break;
    }
  }
}

// What was found, made ready to be told.
void Conclude(const model::Plan& plan, os::Moment begin, Report& r) {
  if (!r.absent.empty()) {
    Mark(plan, r);
    std::ranges::move(UnwrittenIn(plan), std::back_inserter(r.diagnostics));
  } else if (r.status != Report::Status::kOk && !r.error_element.empty() &&
             std::ranges::none_of(r.diagnostics, [&r](const Diagnostic& d) {
               return d.message == r.message;  // told, and where
             })) {
    r.diagnostics.insert(r.diagnostics.begin(),
                         {r.error_element, {}, r.message, true});
  }
  r.complete = policy::Complete(r);
  r.ms = os::MsSince(begin);
}

}  // namespace

Report LocalEngine::Validate(const model::Plan& plan,
                             const ValidateOptions& options,
                             const CancelToken& cancel) {
  using Status = Report::Status;
  const os::Moment begin = os::Now();
  LineQueue lines;  // GStreamer's threads speak too; the caller hears every
                    // line on its own thread
  auto say = [&](const std::string& l) {
    if (options.log) options.log(l);
  };
  Report r;
  if (plan.elements.empty()) {
    r.message = policy::kNothingYet;
  } else if (auto e = model::Check(plan)) {
    SetProblem(r, Status::kError, e->message);
  } else {
    gst::Options gopts;
    gopts.free_pads = gst::FreePadMode::kTemporaryEnd;
    gopts.meter = true;              // to tell who was silent
    std::atomic<bool> found{false};  // r is as it will be
    const gst::CrashWatch crash([&](const std::string& element) {
      if (!options.found) return;
      Diagnostic why = CrashIn(plan, element);
      if (found) {  // it only had to come down
        Report known = r;
        why.message =
            "It crashes when the pipeline stops, and takes the whole "
            "program with it.";
        why.is_error = false;
        known.diagnostics.push_back(std::move(why));
        options.found(known);
        return;
      }
      Report crashed;
      SetProblem(crashed, Status::kError, why.message, why.element);
      crashed.diagnostics = {std::move(why)};
      Conclude(plan, begin, crashed);
      options.found(crashed);
    });
    gst::Unseen unseen;  // checked, not watched; both outlive the pipeline
    gst::StandIns stand_ins;
    gopts.with_pipeline = [&](_GstElement* pipeline) {
      unseen.Watch(pipeline);
      stand_ins.Watch(pipeline);
    };
    auto created =
        gst::LivePipeline::Create(WithFreeDoor(plan), gopts,
                                  [&](const std::string& l) { lines.Push(l); });
    if (created.error) {
      SetProblem(r, Status::kError, created.error->message,
                 created.error->element);
      r.absent = created.error->absent;
    } else {
      gst::LivePipeline& pipe = *created.pipeline;
      std::vector<Diagnostic> known = KnownOf(plan);
      if (WhyNotStarted(known)) {
        AskOnly(pipe, plan, known, r);
      } else {
        Settle(pipe, plan, options.timeout_ms, cancel, begin, lines, say, r);
        known = KnownOf(plan);  // by now a model may be prepared
      }
      if (r.status == Status::kOk && !r.part) pipe.CheckMissing();
      // What fails when an output did not come fails for want of it.
      if ((r.status == Status::kOk || r.status == Status::kError) &&
          !pipe.snapshot().missing_pads.empty()) {
        r.status = Status::kPadMissing;
      }
      // A run would stop there before the first picture, so it is told before a
      // picture that did not come.
      const auto places = stand_ins.Problems();
      const bool first =
          r.status == Status::kOk || r.status == Status::kTimeout;
      if (first && !places.empty()) {
        SetProblem(r, Status::kError, places[0].message, places[0].element);
      }
      for (const gst::StandIns::Problem& place : places) {
        Diagnostic d{place.element, {}, place.message, true};
        if (!place.property.empty()) d.settings = {{place.property, ""}};
        r.diagnostics.push_back(d);
      }
      const gst::Snapshot snap = pipe.snapshot();
      r.missing = snap.missing_pads;
      for (const gst::LinkRefusal& f : snap.refused_links) {
        if (f.further_on) {  // told where it is, and once
          const Diagnostic d = At(*f.further_on);
          SetProblem(r, Status::kError, d.message);
          if (std::ranges::find(r.diagnostics, d.message,
                                &Diagnostic::message) == r.diagnostics.end()) {
            r.diagnostics.insert(r.diagnostics.begin(), d);
          }
          continue;
        }
        r.refused.push_back({f.src, f.sink, f.reason});
        r.diagnostics.push_back(
            f.at_sink
                ? Diagnostic{f.sink.element, f.sink.name, RefusalText(f), true}
                : Diagnostic{f.src.element, model::PadText(f.src),
                             RefusalText(f), true, f.between, f.before_caps});
      }
      r.pads = ReportsOf(pipe);  // before NULL: pads and caps go with it
      for (const model::SrcPadKey& m : snap.missing_pads) {
        r.diagnostics.push_back({m.element, model::PadText(m),
                                 MissingText(m, CameFrom(m.element, r.pads)),
                                 false});
      }
      if (r.status == Status::kPadMissing) {
        const model::SrcPadKey& first = r.missing.front();
        r.message = MissingText(first, CameFrom(first.element, r.pads));
        r.error_element.clear();
      }
      if (r.status == Status::kOk) {
        std::ranges::move(RedundantCopies(plan, r.pads),
                          std::back_inserter(r.diagnostics));
        std::ranges::move(Undecodable(plan, r.pads),
                          std::back_inserter(r.diagnostics));
        std::ranges::move(OutOfReach(plan, r.pads),
                          std::back_inserter(r.diagnostics));
        std::ranges::move(OutOfShape(plan, r.pads),
                          std::back_inserter(r.diagnostics));
      } else if (auto why = WhyItFailed(plan, r.error_element, r.pads)) {
        r.diagnostics.push_back(*std::move(why));  // with what mends it
      }
      for (Diagnostic& d : known) {
        const bool dup = std::ranges::any_of(
            r.diagnostics, [&d](const Diagnostic& existing) {
              return existing.element == d.element &&
                     existing.message == d.message;
            });
        if (dup) continue;
        if (d.is_error &&
            (r.status == Status::kOk || r.status == Status::kTimeout)) {
          SetProblem(r, Status::kError, d.message, d.element);
        }
        r.diagnostics.push_back(std::move(d));
      }
      Conclude(plan, begin, r);
      lines.Drain(say);
      found = true;
      if (options.found) options.found(r);
      pipe.Stop();
      lines.Drain(say);
      return r;
    }
  }
  lines.Drain(say);
  Conclude(plan, begin, r);
  return r;
}

LocalEngine::LocalEngine() { gst::AddPretendDetector(); }

model::VersionInfo LocalEngine::Version() { return gst::Version(); }
std::vector<model::FactoryEntry> LocalEngine::Factories() {
  return gst::Factories();
}
std::variant<model::FactoryInfo, std::string> LocalEngine::Factory(
    const std::string& name) {
  return gst::Factory(name);
}
std::variant<std::vector<std::string>, std::string> LocalEngine::Compatible(
    const std::string& caps) {
  return gst::Compatible(caps);
}
std::variant<model::ParsedCaps, std::string> LocalEngine::Caps(
    const std::string& text) {
  return gst::ParseCaps(text);
}
std::variant<std::vector<model::FactoryEntry>, std::string>
LocalEngine::PluginFile(const std::string& path) {
  return gst::PluginFile(path);
}
void LocalEngine::Refresh() { gst::Refresh(); }

RunHandle LocalEngine::Run(const model::Plan& plan,
                           const model::ParamValues& values,
                           const RunOptions& options,
                           std::shared_ptr<RunObserver> observer) {
  return RunHandle(
      std::make_unique<LocalRun>(plan, values, options, std::move(observer)));
}

std::variant<model::Imported, std::string> LocalEngine::Import(
    const std::string& launch_text, std::int64_t probe_ms,
    const CancelToken& cancel) {
  if (auto why = policy::CheckProbe(probe_ms)) return *why;
  auto imported = gst::ParseLaunch(launch_text, 0);
  const auto* read = std::get_if<model::Imported>(&imported);
  if (probe_ms > 0 && read && !WhyNotStarted(KnownOf(read->plan))) {
    imported = gst::ParseLaunch(launch_text, probe_ms,
                                [&cancel] { return cancel.cancelled(); });
  }
  if (cancel.cancelled()) return kCancelled;
  if (const auto* it = std::get_if<model::Imported>(&imported)) {
    if (auto e = model::Check(it->plan)) return e->message;
  }
  return imported;
}

}  // namespace gps::engine
