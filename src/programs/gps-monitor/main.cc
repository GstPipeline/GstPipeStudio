// main.cc – gps-monitor: runs a .conf and tells what flows through it.
//   gps-monitor <pipeline.conf> [--timeout-ms N] [--json] [--gst-*]
// One JSON sample per line on stdout while it runs, the run's result as the
// last line; for a person a table that is drawn anew. Logs on stderr. Exit: 0
// eos/interrupted/timeout, 1 error/refused, 2 usage, a bad file, or GStreamer
// cannot start. It reads arguments, wires the modules and turns their answer
// into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/answer/answer.h"
#include "doc/planning/planning.h"
#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/clock/clock.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace wire = gps::wire;

const char* const kHelp =
    R"(Usage: gps-monitor <pipeline.conf> [--timeout-ms <N>]
                   [--played | --only <elements>] [--json]

Plays a pipeline and measures every element while it plays: how long it takes,
what waits, what is dropped. After a few seconds it says what sets the pace and
what would help. Ctrl+C ends it.

--timeout-ms <N>   Ends it after this long
--played           Monitor only the part a source leads to
--only <elements>  Monitor only these elements (comma-separated or repeated)
--json             The answer for a program, in a terminal too

In a terminal the answer is a table; a program that reads it gets one line of
JSON on stdout for each measurement, and one for how it ended, with what set the
pace in "explanation". The log of what
happens meanwhile is on stderr; in a terminal it is left out, and 2> log.txt
keeps it.
Exit: 0 ended or stopped, 1 failed, 2 wrong arguments or a bad file.
)";

const char* const kUsage =
    "gps-monitor <pipeline.conf> [--timeout-ms N] [--json]";
constexpr double kDrawEveryMs = 1000;  // faster than that nobody reads

int Usage(os::JsonOut& out, const std::string& message) {
  out.Log(message);
  out.Line(out.ForPerson() ? message : wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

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
  Print(os::JsonOut& out, std::string title, const model::Plan& plan)
      : out(out), title(std::move(title)), explainer(plan) {}
  os::JsonOut& out;
  const std::string title;
  doc::Trend trend;
  engine::Explainer explainer;
  double drawn_ms = -kDrawEveryMs;
  std::string table, words;

  void Log(const std::string& line) override {
    os::StillEnding();
    out.Log(line);
  }
  void Sample(const engine::MetricsSample& s) override {
    os::StillEnding();
    explainer.Add(s);
    if (!out.ForPerson()) {
      out.Line(wire::ToJson(s));
      return;
    }
    trend.Add(s);
    if (s.elapsed_ms - drawn_ms < kDrawEveryMs) return;
    drawn_ms = s.elapsed_ms;
    table = doc::Said(trend);
    words = doc::Said(explainer.AllNow(), explainer.Incidents());
    out.Draw(title + ", " + os::InWords(drawn_ms) + ". Ctrl+C ends it.", table,
             words);
  }
  void Ending(const engine::RunResult& result) override {
    os::AnswerFound(out,
                    Summary(out, result, explainer.Now(), explainer.AllNow(),
                            explainer.Incidents()),
                    ExitCode(result), engine::policy::kStopForceKillMs);
  }
  // The table stays: the last whole second, without the end's own pause.
  void Finished(const engine::RunResult&) override {
    if (!table.empty()) out.Draw(title, table, words);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  gst::NameWindows("GstPipeStudio");
  gst::ScanPlugins(forge::Binaries(os::places().plugins));  // the user's own

  const std::vector<std::string> args(argv + 1, argv + argc);
  engine::RunOptions options;
  options.measure = true;
  std::string path;
  bool played = false;
  std::vector<std::string> only;
  for (size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--timeout-ms") {
      if (i + 1 >= args.size()) {
        return Usage(out, "--timeout-ms needs a number of milliseconds");
      }
      const auto ms = engine::policy::TimeoutFromText(args[++i]);
      if (auto* bad = std::get_if<std::string>(&ms)) return Usage(out, *bad);
      options.timeout_ms = std::get<std::int64_t>(ms);
    } else if (args[i] == "--played") {
      played = true;
    } else if (args[i] == "--only") {
      if (i + 1 >= args.size()) return Usage(out, "--only needs element names");
      only.push_back(args[++i]);
    } else if (path.empty() && args[i].rfind("--", 0) != 0) {
      path = args[i];
    } else {
      return Usage(out, kUsage);
    }
  }
  if (path.empty() || (played && !only.empty())) return Usage(out, kUsage);

  const char* library =
      std::getenv("GPS_TEMPLATE_PATH");  // the process's own setting: read
                                         // here, passed down
  auto planned = doc::PlanOfFile(path, os::PathList(library ? library : ""));
  if (auto* bad = std::get_if<std::string>(&planned)) return Usage(out, *bad);

  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  os::ForceEndSays(out, Summary(out, engine::Hangs(), {}));
  if (options.timeout_ms > 0) {  // also while an element blocks at its start
    os::ForceEndIn(options.timeout_ms + engine::policy::kStopForceKillMs);
  }
  engine::LocalEngine engine;
  model::Plan plan = std::move(std::get<model::Plan>(planned));
  if (played) {
    plan = doc::SelectPlayed(plan, [&, known = std::map<std::string, bool>()](
                                       const std::string& factory) mutable {
             const auto it = known.find(factory);
             if (it != known.end()) return it->second;
             const auto answer = engine.Factory(factory);
             const auto* info = std::get_if<model::FactoryInfo>(&answer);
             return known[factory] = !info || info->entry.is_source;
           }).plan;
  } else if (!only.empty()) {
    auto picked = doc::SelectOnly(plan, only);
    if (auto* bad = std::get_if<std::string>(&picked)) return Usage(out, *bad);
    plan = std::move(std::get<doc::SelectedPlan>(picked).plan);
  }
  const auto print = std::make_shared<Print>(out, path, plan);
  engine::RunHandle handle = engine.Run(plan, {}, options, print);
  const engine::RunResult result =
      handle.WaitUntil(os::StopRequested, engine::policy::kStopPollMs);
  return os::LastLine(
      out,
      Summary(out, result, print->explainer.Now(), print->explainer.AllNow(),
              print->explainer.Incidents()),
      ExitCode(result), engine::policy::kStopForceKillMs);
}
