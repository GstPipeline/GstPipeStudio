// main.cc – gps-check: checks a .conf: its elements, links and formats.
//   gps-check <pipeline.conf> [--timeout-ms N] [--json] [--gst-*]
// One JSON line on stdout, or words for a person; logs on stderr. Exit: 0
// whatever it found, also in a file that makes no pipeline; 2 usage, a file
// that cannot be read, or GStreamer cannot start.
// SIGINT and SIGTERM cancel the validation (status error). It reads arguments,
// wires the modules and prints their answer; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/answer/answer.h"
#include "doc/planning/planning.h"
#include "engine/api/api.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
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
    R"(Usage: gps-check <pipeline.conf> [--timeout-ms <N>]
                 [--played | --only <elements>] [--json]

Checks a pipeline without showing anything: that every part is there and fits
the next, and what flows between them.

--timeout-ms <N>   How long all of it may take. Without it the elements get 10
                   minutes to start, as one that loads a model needs the first
                   time, and then 10 seconds for the first buffers
--played           Check only the part a source leads to (as the editor does)
--only <elements>  Check only these elements (comma-separated or repeated)
--json             The answer for a program, in a terminal too

In a terminal the answer is in words; a program that reads it gets one line of
JSON on stdout. The log of what happens meanwhile is on stderr; in a terminal
it is left out, and 2> log.txt keeps it.
Exit: 0 checked, also when it found a problem or the file holds no pipeline: its
answer says so; 2 wrong arguments or a file that cannot be read.
)";

const char* const kUsage =
    "gps-check <pipeline.conf> [--timeout-ms N] [--json]";

int Usage(os::JsonOut& out, const std::string& message) {
  out.Log(message);
  out.Line(out.ForPerson() ? message : wire::ToJson(wire::ErrorReply{message}));
  return 2;
}

std::string Words(const os::JsonOut& out, const engine::Report& report,
                  const model::Plan& plan,
                  const std::vector<std::string>& left = {}) {
  return out.ForPerson() ? doc::Said(report, plan, left) : wire::ToJson(report);
}

void Answer(os::JsonOut& out, const engine::Report& report,
            const model::Plan& plan,
            const std::vector<std::string>& left = {}) {
  out.Line(Words(out, report, plan, left));
}

// There is no plan to check. The answer is a report too, for whoever reads its
// status.
void Failed(os::JsonOut& out, const std::string& message) {
  out.Log(message);
  engine::Report r;
  r.status = engine::Report::Status::kError;
  r.message = message;
  Answer(out, r, {});
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  gst::ScanPlugins(forge::Binaries(os::places().plugins));  // the user's own

  std::vector<std::string> args(argv + 1, argv + argc);
  engine::ValidateOptions options;
  options.log = [&out](const std::string& line) { out.Log(line); };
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
      if (i + 1 >= args.size()) {
        return Usage(out, "--only needs element names");
      }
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
  if (auto* bad = std::get_if<std::string>(&planned)) {
    const bool named = bad->find(path) != std::string::npos;
    Failed(out, named ? *bad : path + ": " + *bad);
    return os::ReadFile(path) ? 0 : 2;
  }

  os::CatchStopSignals(engine::policy::kStopForceKillMs);
  engine::LocalEngine engine;
  const engine::CancelToken cancel(os::StopRequested);
  doc::SelectedPlan selected{std::move(std::get<model::Plan>(planned)), {}};
  if (played) {
    selected = doc::SelectPlayed(
        selected.plan, [&, known = std::map<std::string, bool>()](
                           const std::string& factory) mutable {
          const auto it = known.find(factory);
          if (it != known.end()) return it->second;
          const auto answer = engine.Factory(factory);
          const auto* info = std::get_if<model::FactoryInfo>(&answer);
          return known[factory] = !info || info->entry.is_source;
        });
  } else if (!only.empty()) {
    auto picked = doc::SelectOnly(selected.plan, only);
    if (auto* bad = std::get_if<std::string>(&picked)) {
      Failed(out, *bad);
      return 0;
    }
    selected = std::move(std::get<doc::SelectedPlan>(picked));
  }
  const model::Plan& plan = selected.plan;
  engine::Report hangs;  // an element may, as it starts and as it ends
  hangs.status = engine::Report::Status::kTimeout;
  hangs.message = engine::Hangs().message;
  os::ForceEndSays(out, Words(out, hangs, plan, selected.left));
  os::ForceEndIn(engine::policy::ValidateLimitMs(options.timeout_ms) +
                 engine::policy::kStopForceKillMs);
  options.found = [&](engine::Report r) {
    if (!selected.left.empty()) r.complete = false;
    os::AnswerFound(out, Words(out, r, plan, selected.left), 0,
                    engine::policy::kStopForceKillMs);
  };
  engine::Report report = engine.Validate(plan, options, cancel);
  if (!selected.left.empty()) report.complete = false;
  return os::LastLine(out, Words(out, report, plan, selected.left), 0,
                      engine::policy::kStopForceKillMs);
}
