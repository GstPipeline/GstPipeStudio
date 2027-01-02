// main.cc – gps-monitor: runs a .conf and tells what flows through it.
//   gps-monitor <pipeline.conf> [--timeout-ms N] [--json] [--gst-*]
//   gps-monitor <pipeline.conf> --picture <file> [--at <element>]
// One JSON sample per line on stdout while it runs, the run's result as the
// last line; for a person a table that is drawn anew. Logs on stderr. Exit: 0
// eos/interrupted/timeout, 1 error/refused, 2 usage, a bad file, or GStreamer
// cannot start. It reads arguments, wires the modules and turns their answer
// into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/answer/answer.h"
#include "doc/peek/peek.h"
#include "doc/planning/planning.h"
#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "engine/comparison/comparison.h"
#include "engine/explain/explain.h"
#include "engine/glimpse/glimpse.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/catalog/catalog.h"
#include "model/everyday/everyday.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "programs/refusal/refusal.h"
#include "programs/start/start.h"
#include "programs/target/target.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace wire = gps::wire;
using gps::programs::Target;
using gps::programs::TargetOf;
using gps::programs::Usage;
using gps::programs::Values;

const char* const kHelp =
    R"(Usage: gps-monitor <pipeline.conf> [--timeout-ms <N>]
                   [--played | --only <elements>] [--element <name>] [--json]
       gps-monitor <pipeline.conf> --inspect <output> [--inspect <output> ...]
                   [--matched]
       gps-monitor <pipeline.conf> --picture <file.jpg> [--at <element>]
                   [--after-ms <N>]

Plays a pipeline and measures every element while it plays: how long it takes,
what waits, what is dropped. After a few seconds it says what sets the pace and
what would help. Ctrl+C ends it.

--timeout-ms <N>   Ends it after this long
--played           Monitor only the part a source leads to
--only <elements>  Monitor only these elements (comma-separated or repeated)
--element <name>   All of it plays, and only this element is told of: what comes
                   in, what goes out, how long it takes
--json             The answer for a program, in a terminal too

--inspect <output> Small pictures of an output, such as videoconvert_3.src, up
                   to four of them in one run, as JSON lines. Nothing is
                   shown, written or sent meanwhile
--matched          Only pictures of the same frame, one of every output
--picture <file>   Writes one picture of what the pipeline shows into this file
                   instead. Nothing is shown, written or sent meanwhile
--at <element>     The picture that comes out of this element
--after-ms <N>     This long after the first picture; 1000 when not given

In a terminal the answer is a table; a program that reads it gets one line of
JSON on stdout for each measurement, and one for how it ended, with what set the
pace in "explanation". The log of what
happens meanwhile is on stderr; in a terminal it is left out, and 2> log.txt
keeps it.
Exit: 0 ended or stopped, 1 failed, 2 wrong arguments or a bad file. With
--picture: 0 it is written, 1 there is none.
)";

const char* const kUsage =
    "gps-monitor <pipeline.conf> [--timeout-ms N] [--json]";
constexpr double kDrawEveryMs = 1000;  // faster than that nobody reads

std::string Summary(const os::JsonOut& out, const engine::RunResult& result,
                    const std::optional<engine::Explanation>& why,
                    const std::vector<engine::Explanation>& findings = {},
                    const std::vector<engine::Incident>& incidents = {}) {
  return out.ForPerson()
             ? doc::Said(result)
             : wire::ToJson(wire::RunSummary{result, why, findings, incidents});
}

int ExitCode(const engine::RunResult& result) {
  using End = engine::RunResult::End;
  return result.end == End::kError || result.end == End::kRefused ? 1 : 0;
}

// Its samples come on the run's thread, one after another.
struct Print : engine::RunObserver {
  // alone: the only element that is told of; "": all are.
  Print(os::JsonOut& out, std::string title, std::string alone,
        const model::Plan& plan)
      : out(out),
        title(std::move(title)),
        alone(std::move(alone)),
        explainer(plan) {}
  os::JsonOut& out;
  const std::string title;
  const std::string alone;
  std::string about;  // what that one does
  doc::Trend trend;
  engine::Explainer explainer;
  // The last there were: while it ends, nothing moves and nothing is said.
  std::vector<engine::Explanation> findings;
  double drawn_ms = -kDrawEveryMs;
  std::string table, words;

  void Log(const std::string& line) override {
    os::StillEnding();
    out.Log(line);
  }
  void Sample(const engine::MetricsSample& s) override {
    os::StillEnding();
    explainer.Add(s);
    if (auto now = explainer.AllNow(); !now.empty()) findings = std::move(now);
    if (!out.ForPerson()) {
      engine::MetricsSample told = s;
      std::erase_if(told.elements, [this](const engine::ElementMetrics& e) {
        return !alone.empty() && e.element != alone;
      });
      out.Line(wire::ToJson(told));
      return;
    }
    trend.Add(s);
    if (s.elapsed_ms - drawn_ms < kDrawEveryMs) return;
    drawn_ms = s.elapsed_ms;
    if (alone.empty()) {
      table = doc::Said(trend);
    } else {
      doc::Peek peek = doc::PeekOf(alone, trend, {});
      peek.about = about;
      table = doc::Said(peek);
    }
    words = doc::Said(explainer.AllNow(), explainer.Incidents());
    out.Draw(title + ", " + os::InWords(drawn_ms) + ". Ctrl+C ends it.", table,
             words);
  }
  std::string Answer(const engine::RunResult& result) const {
    return Summary(out, result,
                   findings.empty()
                       ? std::nullopt
                       : std::optional<engine::Explanation>(findings.front()),
                   findings, explainer.Incidents());
  }
  void Ending(const engine::RunResult& result) override {
    os::AnswerFound(out, Answer(result), ExitCode(result),
                    engine::policy::kStopForceKillMs);
  }
  // The table stays: the last whole second, without the end's own pause.
  void Finished(const engine::RunResult&) override {
    if (!table.empty()) out.Draw(title, table, words);
  }
};

// What stands behind name, taken out of the words; nullopt: it is not there.
// "" stands for one that is there with nothing behind it.
std::optional<std::string> Taken(std::vector<std::string>& words,
                                 const std::string& name) {
  const auto at = std::find(words.begin(), words.end(), name);
  if (at == words.end()) return std::nullopt;
  const auto value = at + 1;
  const std::string text = value == words.end() ? "" : *value;
  words.erase(at, value == words.end() ? value : value + 1);
  return text;
}

struct Wanted {  // a picture
  std::string file;
  engine::Sight sight{"", 1000};
};

int Picture(os::JsonOut& out, const model::Plan& plan, const Wanted& wanted) {
  // It plays twice, and an element that hangs at the end of the first time must
  // not keep the second from coming: each has a process of its own.
  const os::Places& own = os::places();
  engine::SupervisorEngine engine(
      engine::SupervisorOptions{own.worker, {forge::Binaries(own.plugins)}});
  wire::Seen said;
  const engine::Report report =
      engine.Validate(plan, {}, engine::CancelToken(os::StopRequested));
  auto seen =
      engine::Look(engine, plan, report.pads, wanted.sight, os::StopRequested);
  if (const auto* why = std::get_if<std::string>(&seen)) {
    said.message = report.pads.empty() ? report.message : *why;
  } else {
    const auto& picture = std::get<engine::Glimpse>(seen);
    said = {os::WriteFileAtomic(wanted.file, picture.jpeg).value_or(""),
            wanted.file,
            picture.element,
            picture.width,
            picture.height,
            picture.cameras};
  }
  const bool ok = said.message.empty();
  const std::string words = ok ? "The picture that comes out of " +
                                     said.element + " is in " + said.file + "."
                               : said.message;
  return os::LastLine(out, out.ForPerson() ? words : wire::ToJson(said),
                      ok ? 0 : 1, engine::policy::kStopForceKillMs);
}

// The pictures of an inspection, line by line.
struct Stream final : engine::RunObserver {
  Stream(os::JsonOut& output, std::size_t count, bool matched)
      : output(output), rows(count), matched(matched) {}
  os::JsonOut& output;
  engine::Comparisons rows;
  bool matched;
  void Sample(const engine::MetricsSample& sample) override {
    if (!matched) {
      output.Line(wire::ToJson(sample));
      return;
    }
    for (const auto& p : sample.pictures) {
      const auto* row = rows.Add(p);
      if (!row) continue;
      engine::MetricsSample group;
      group.elapsed_ms = sample.elapsed_ms;
      int index = 0;
      for (const auto& image : row->images) {
        group.pictures.push_back(
            {index++, row->pts, row->marks.front(), image});
      }
      output.Line(wire::ToJson(group));
    }
  }
  void Log(const std::string& line) override { output.Log(line); }
  void Finished(const engine::RunResult&) override {}
};

// Its engine is a worker of its own, which has its own watch: a check before it
// may take minutes, when a model is prepared for the first time.
int Inspected(os::JsonOut& out, const model::Plan& plan,
              const std::vector<std::string>& taps, bool matched,
              std::int64_t timeout_ms) {
  const auto& own = os::places();
  engine::SupervisorEngine worker(
      engine::SupervisorOptions{own.worker, {forge::Binaries(own.plugins)}});
  const auto report =
      worker.Validate(plan, {}, engine::CancelToken(os::StopRequested));
  if (report.status != engine::Report::Status::kOk) {
    return Usage(out, report.message);
  }
  auto variant = engine::Inspect(worker, plan, report.pads, taps);
  if (const auto* error = std::get_if<std::string>(&variant)) {
    return Usage(out, *error);
  }
  auto& job = std::get<engine::Inspection>(variant);
  job.options.timeout_ms = timeout_ms;
  auto run = worker.Run(job.plan, {}, job.options,
                        std::make_shared<Stream>(out, taps.size(), matched));
  const auto result =
      run.WaitUntil(os::StopRequested, engine::policy::kStopPollMs);
  return os::LastLine(out, Summary(out, result, {}), ExitCode(result),
                      engine::policy::kStopForceKillMs);
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  if (!gps::programs::StartGStreamer(&argc, &argv)) return 2;

  std::vector<std::string> given{argv + 1, argv + argc};
  std::vector<std::string> taps;
  while (const auto name = Taken(given, "--inspect")) taps.push_back(*name);
  const auto flag = std::find(given.begin(), given.end(), "--matched");
  const bool matched = flag != given.end();
  if (matched) {
    if (taps.empty()) return Usage(out, "--matched requires --inspect");
    given.erase(flag);
  }
  Wanted wanted;
  if (const auto file = Taken(given, "--picture")) {
    if (file->empty()) return Usage(out, "--picture needs a file to write");
    wanted.file = *file;
    wanted.sight.element = Taken(given, "--at").value_or("");
    if (const auto after = Taken(given, "--after-ms")) {
      const auto ms = engine::policy::TimeoutFromText(*after);
      if (const auto* bad = std::get_if<std::string>(&ms)) {
        return Usage(out, *bad);
      }
      wanted.sight.after_ms = static_cast<double>(std::get<std::int64_t>(ms));
    }
  }
  const std::string alone = Taken(given, "--element").value_or("");
  auto words = TargetOf(given, Values::kNone, kUsage);
  if (const auto* bad = std::get_if<std::string>(&words)) {
    return Usage(out, *bad);
  }
  const auto& [path, played, only, timeout_ms, values] =
      std::get<Target>(words);
  engine::RunOptions options;
  options.measure = true;
  if (timeout_ms) options.timeout_ms = *timeout_ms;

  auto planned = doc::PlanOfFile(path, os::places().template_path);
  if (auto* bad = std::get_if<std::string>(&planned)) return Usage(out, *bad);

  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  os::ForceEndSays(out, Summary(out, engine::Hangs(), {}));
  if (options.timeout_ms > 0 && taps.empty()) {
    // Also while an element blocks at its start.
    os::ForceEndIn(options.timeout_ms + engine::policy::kStopForceKillMs);
  }
  engine::LocalEngine engine;
  auto picked =
      doc::SelectTarget(std::get<model::Plan>(planned), engine, played, only);
  if (auto* bad = std::get_if<std::string>(&picked)) return Usage(out, *bad);
  const model::Plan plan = std::move(std::get<doc::SelectedPlan>(picked).plan);
  if (!alone.empty() && plan.Find(alone) == nullptr) {
    return Usage(out, "--element " + alone + ": it is not in " + path);
  }
  if (!taps.empty()) {
    if (!wanted.file.empty() || !alone.empty()) return Usage(out, kUsage);
    return Inspected(out, plan, taps, matched, options.timeout_ms);
  }
  if (!wanted.file.empty()) return Picture(out, plan, wanted);
  const auto print = std::make_shared<Print>(out, path, alone, plan);
  if (!alone.empty()) {
    print->about = plan.Find(alone)->factory;
    const auto asked = engine.Factory(print->about);
    if (const auto* info = std::get_if<model::FactoryInfo>(&asked)) {
      print->about += ": " + model::WhatItDoes(info->entry);
    }
  }
  engine::RunHandle handle = engine.Run(plan, {}, options, print);
  const engine::RunResult result =
      handle.WaitUntil(os::StopRequested, engine::policy::kStopPollMs);
  return os::LastLine(out, print->Answer(result), ExitCode(result),
                      engine::policy::kStopForceKillMs);
}
