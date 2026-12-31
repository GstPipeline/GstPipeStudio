// main.cc – gps-import: writes a gst-launch description, or the pipeline in a
// link, as a .conf.
//   gps-import --output <pipeline.conf> [--probe-ms N] <pipeline description>
// One JSON line on stdout; logs on stderr. Exit: 0 written, 1 no pipeline or
// not written, 2 usage or GStreamer cannot start. It reads arguments, wires the
// modules and turns their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/importing/importing.h"
#include "doc/launchtext/launchtext.h"
#include "doc/sharelink/sharelink.h"
#include "doc/versions/versions.h"
#include "engine/api/api.h"
#include "engine/local/local.h"
#include "engine/policy/policy.h"
#include "gst/base/init.h"
#include "gst/registry/registry.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "programs/refusal/refusal.h"
#include "programs/start/start.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace wire = gps::wire;
using gps::programs::Usage;

const char* const kHelp =
    R"help(Usage: gps-import --output <pipeline.conf> [--probe-ms <N>] <description>

Writes a gst-launch-1.0 command's pipeline as a file of the studio. The
description may also be the Python or C++ code that holds the pipeline as a
string, or a link to a pipeline (gps-edit share).

--output <pipeline.conf>   The file to write; one that is there is kept among its
                           earlier versions
--probe-ms <N>             Starts its sources this long at most, to find the
                           pads that come only while they play (decodebin)

An element that is not installed or a link that GStreamer refuses is no
obstacle: the pipeline is written as the command says it, and the answer names
what is wrong. gps-check then says what helps, and gps-edit fix does it.

Examples
  gps-import --output test.conf "videotestsrc ! videoconvert ! autovideosink"
  gps-import --output road.conf "$(cat road.py)"

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 written, 1 not, 2 wrong arguments.
)help";

const char* const kUsage =
    "gps-import --output <pipeline.conf> [--probe-ms N] "
    "\"<pipeline description>\"";

// The command that does what was meant with more than the pipeline's one word.
std::string Meant(std::string path, std::int64_t probe_ms,
                  std::vector<std::string> words) {
  std::string why = "Put the pipeline in quotes, so that all of it arrives";
  if (words.size() == 2 && path.empty()) {
    if (words[0].ends_with(".conf")) std::swap(words[0], words[1]);
    if (words[1].ends_with(".conf")) {
      why = "Say the file to write behind --output";
      path = words[1];
      words.pop_back();
    }
  }
  // A shell hands on "a ! b" without its quotes as three words: what they
  // would mean to gst-launch-1.0.
  std::string typed;
  for (const std::string& word : words) typed += os::InShell(word) + " ";
  return why + ": gps-import --output " +
         os::InShell(path.empty() ? "pipeline.conf" : path) +
         (probe_ms > 0 ? " --probe-ms " + std::to_string(probe_ms) : "") + " " +
         os::InShell(words.size() == 1 ? words[0]
                                       : doc::NormalizeLaunch(typed));
}

// To a person in words alone: in JSON a command cannot be copied.
std::string Refusal(const std::string& message) {
  wire::ImportReply reply;
  reply.status = "error";
  reply.message = message;
  return wire::ToJson(reply);
}

int Failed(os::JsonOut& out, const std::string& message) {
  out.Line(Refusal(message));
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  if (!gps::programs::StartGStreamer(&argc, &argv)) return 2;

  std::string path;
  std::vector<std::string> words;
  std::int64_t probe_ms = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--output" && i + 1 < argc) {
      path = argv[++i];
    } else if (arg == "--probe-ms" && i + 1 < argc) {
      const auto ms = engine::policy::ProbeFromText(argv[++i]);
      if (auto* bad = std::get_if<std::string>(&ms)) return Usage(out, *bad);
      probe_ms = std::get<std::int64_t>(ms);
    } else if (arg.rfind("--", 0) != 0) {
      words.push_back(arg);
    } else {
      return Usage(out, kUsage);
    }
  }
  if (words.size() > 1) return Usage(out, Meant(path, probe_ms, words));
  if (path.empty() || words.empty()) return Usage(out, kUsage);
  const std::string& description = words.front();

  wire::ImportReply reply;
  reply.status = "ok";
  const auto written = [&](const model::Graph& document) {
    const std::string text = doc::WriteConf(document);
    // What it goes over stays among the file's earlier versions.
    if (auto bad = doc::KeepVersion(path, text)) return Failed(out, *bad);
    if (auto bad = os::WriteFileAtomic(path, text)) {
      return Failed(out, *bad);
    }
    reply.elements = static_cast<int>(document.elements().size());
    reply.links = static_cast<int>(document.links().size());
    out.Line(wire::ToJson(reply));
    return 0;
  };
  if (doc::IsLink(description)) {
    const auto shown = doc::FromLink(description);
    if (auto* bad = std::get_if<std::string>(&shown)) return Failed(out, *bad);
    reply.reader = "link";
    return written(std::get<model::Graph>(shown));
  }
  os::ForceEndSays(out, Refusal(engine::Hangs().message));
  os::ForceEndIn(engine::policy::ImportLimitMs(probe_ms));
  engine::LocalEngine engine;
  const auto r = engine.Import(description, probe_ms, engine::CancelToken{});
  os::ForceEndIn(0);  // nothing hung
  if (auto* bad = std::get_if<std::string>(&r)) return Failed(out, *bad);
  const auto& imported = std::get<model::Imported>(r);
  reply.native_name = imported.native_name;
  reply.warnings = imported.warnings;
  reply.reader = imported.as_written ? "text" : "gstreamer";
  reply.absent = gst::NotInstalled(imported.not_installed);
  return written(doc::GraphOf(imported));
}
