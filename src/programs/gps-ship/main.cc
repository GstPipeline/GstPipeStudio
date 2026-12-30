// main.cc – gps-ship: makes a .conf into something other programs use: the
// source of a class, or a shared library.
//   gps-ship <pipeline.conf> <name> <folder> [--code python|cpp] [--version
//   <text>] [--description <text>] [--plugins <folder>]
// --plugins: the custom elements' folder (gps-element's), otherwise the user's
// own; those the pipeline uses go into the package. One JSON line on stdout;
// the compiler's output and logs on stderr. Exit: 0 done, 1 not done, 2 usage.
// SIGINT and SIGTERM stop it; the folder is then as it was. It reads arguments,
// wires the modules and turns their answer into an exit code; it holds no rule.
// SPDX-License-Identifier: MIT
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/planning/planning.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "model/plan/plan.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/places/places.h"
#include "ship/native/native.h"
#include "ship/package/package.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace engine = gps::engine;
namespace forge = gps::forge;
namespace gst = gps::gst;
namespace model = gps::model;
namespace os = gps::os;
namespace ship = gps::ship;
namespace wire = gps::wire;

const char* const kHelp =
    R"(Usage: gps-ship <pipeline.conf> <name> <folder> [--code python|cpp]
                [--version <text>] [--description <text>] [--plugins <folder>]
                [--only <element[,element...]>]

Makes the pipeline into something your program uses.

--code python        Writes <name>.py: a class that needs GStreamer and nothing
                     of ours. Read it, change it, keep it.
--code cpp           Writes <name>.hpp, with a main.cpp and a CMakeLists.txt
Without --code       Makes a shared library, lib<name>.so, with Python and C++
                     examples and a guide

<name>               What it is called
<folder>             Where it goes
--only <elements>    Package only these elements (comma-separated or repeated)
--port <element.pad=name>   Name an open runtime port. Repeat for each pad.
--plugins <folder>   Where your own elements are; otherwise your own folder.
                     Those the pipeline uses go with it

The answer is one line of JSON on stdout; what happens meanwhile is on stderr.
Exit: 0 made, 1 not made and the folder is as it was, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-ship <pipeline.conf> <name> <folder> [--code python|cpp] "
    "[--version <text>] [--description <text>] [--plugins <folder>]";
// How long stopping may take: the compiler 2 s, then the line on stdout.
constexpr std::int64_t kForceEndMs = 5000;

struct Reply {
  int exit = 0;
  std::string json;
};

Reply Usage() {
  std::fprintf(stderr, "%s\n", kUsage);
  return {2, wire::ToJson(wire::ErrorReply{kUsage})};
}

Reply Said(const ship::Outcome& outcome) {
  return {outcome.package ? 0 : 1, wire::ToJson(ship::ReplyTo(outcome))};
}

Reply answer(const std::vector<std::string>& arguments) {
  std::vector<std::string> words;
  std::vector<std::string> only;
  std::map<std::string, std::string> ports;
  std::map<std::string, std::string> options{{"--code", ""},
                                             {"--version", ""},
                                             {"--description", ""},
                                             {"--plugins", ""}};
  for (size_t i = 0; i < arguments.size(); ++i) {
    if (arguments[i] == "--port" && i + 1 < arguments.size()) {
      const auto& spec = arguments[++i];
      const auto eq = spec.find('=');
      if (eq == std::string::npos || !eq ||
          !ports.emplace(spec.substr(0, eq), spec.substr(eq + 1)).second) {
        return Usage();
      }
    } else if (arguments[i] == "--only" && i + 1 < arguments.size()) {
      only.push_back(arguments[++i]);
    } else if (options.count(arguments[i]) && i + 1 < arguments.size()) {
      const std::string& option = arguments[i++];
      options[option] = arguments[i];
    } else if (arguments[i].rfind("--", 0) == 0) {
      return Usage();
    } else {
      words.push_back(arguments[i]);
    }
  }
  const auto language = ship::LanguageOf(options["--code"]);
  if (words.size() != 3 || (!options["--code"].empty() && !language)) {
    return Usage();
  }

  const os::Places own = os::places();
  // Not PlanOfFile: a package names its files as the pipeline does.
  const std::string folder = os::FolderOf(os::AbsolutePath(words[0]));
  const auto text = os::ReadFile(words[0]);
  auto planned = text ? doc::PlanOfConf(*text, folder, own.template_path)
                      : std::string("cannot read the file");
  if (auto* why = std::get_if<std::string>(&planned)) {
    return Said({std::nullopt, words[0] + ": " + *why, {}});
  }
  model::Plan plan = std::move(std::get<model::Plan>(planned));
  if (!only.empty()) {
    auto selected = doc::SelectOnly(plan, only);
    if (auto* why = std::get_if<std::string>(&selected)) {
      return Said({std::nullopt, *why, {}});
    }
    plan = std::move(std::get<doc::SelectedPlan>(selected).plan);
  }
  ship::Order order{words[1],
                    options["--version"],
                    options["--description"],
                    std::move(plan),
                    {}};

  const std::string root = options["--plugins"].empty()
                               ? own.plugins
                               : os::AbsolutePath(options["--plugins"]);
  const engine::SupervisorOptions engine_options{own.worker,
                                                 {forge::Binaries(root)}};
  order.port_names = std::move(ports);
  order.folder = folder;
  order.modules = forge::Store(root).InstalledModules();
  const ship::Places places{own.package_kit, os::AbsolutePath(words[2])};
  os::CatchStopSignals(kForceEndMs);
  engine::SupervisorEngine engine(engine_options);
  if (language) {
    const wire::ShipReply reply =
        ship::WriteCode(engine, order, *language, places.folder);
    return {reply.status == "ok" ? 0 : 1, wire::ToJson(reply)};
  }
  const ship::Outcome outcome = ship::package(
      engine, order, places,
      [](const std::string& line) {
        std::fprintf(stderr, "%s\n", line.c_str());
      },
      os::StopRequested);
  if (const std::string warning =
          outcome.package ? ship::Warning(*outcome.package) : "";
      !warning.empty()) {
    std::fprintf(stderr, "%s\n", warning.c_str());
  }
  return Said(outcome);
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gst::LibraryVersion())) return 0;
  os::JsonOut out;
  std::string why;
  if (!gst::Init(&argc, &argv, &why)) {  // doc.templates reads caps with it
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return 2;
  }
  const Reply reply = answer(std::vector<std::string>(argv + 1, argv + argc));
  out.Line(reply.json);
  return reply.exit;
}
