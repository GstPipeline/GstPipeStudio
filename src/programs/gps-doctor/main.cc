// main.cc – gps-doctor: whether the studio can run here, and a problem report
// to send.
//   gps-doctor check [--json]
//   gps-doctor report [--title <text>] [--action <text>]
//                     [--validation <text>] [--log <file>]
// One JSON line. check: words for a person; exit 0 ready, 1 not; what most
// people need and is not here. report: the issue's title, body and link,
// nothing private in them; it opens nothing. 2: usage. It reads arguments and
// the computer, wires the modules and holds no rule.
// SPDX-License-Identifier: MIT
#include <cstddef>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/environment/environment.h"
#include "doc/support/support.h"
#include "engine/supervisor/supervisor.h"
#include "forge/store/store.h"
#include "gst/base/init.h"
#include "json/json.h"
#include "model/catalog/catalog.h"
#include "os/cli/cli.h"
#include "os/files/files.h"
#include "os/machine/machine.h"
#include "os/packages/packages.h"
#include "os/places/places.h"
#include "os/toolchain/toolchain.h"
#include "ship/preflight/preflight.h"
#include "wire/wire.h"

namespace {

namespace doc = gps::doc;
namespace os = gps::os;
namespace ship = gps::ship;

const char* const kHelp = R"(Usage: gps-doctor check [--json]
       gps-doctor check-package <folder> [--json]
       gps-doctor report [--title <text>] [--action <text>]
                         [--validation <text>] [--log <file>]

check          Whether the studio can run on this computer, and if not, why;
               which usual parts are not installed, and how to install them
check-package  Whether a packaged pipeline in <folder> can run on this computer
report         A problem report to send, without your name, folders or
               computer's name; nothing is sent

--json         The answer of a check for a program, in a terminal too

In a terminal a check answers in words; a program that reads it, and whoever
asks for a report, gets one line of JSON on stdout. What happens meanwhile is
on stderr.
Exit: 0 ready, 1 not, 2 wrong arguments.
)";

const char* const kUsage =
    "gps-doctor check [--json] | check-package <folder> [--json] | report "
    "[--title <text>] [--action <text>] [--validation <text>] [--log <file>]";

int Usage(os::JsonOut& out) {
  out.Log(kUsage);
  out.Line(out.ForPerson() ? kUsage
                           : gps::wire::ToJson(gps::wire::ErrorReply{kUsage}));
  return 2;
}

struct Found {
  doc::Readiness readiness;
  gps::model::VersionInfo version;
  std::vector<doc::Lack> lacking;
};

Found Ask() {
  std::string init_error;
  gps::gst::Init(nullptr, nullptr, &init_error);
  const os::Places places = os::places();
  gps::engine::SupervisorEngine engine(
      {places.worker, {gps::forge::Binaries(places.plugins)}});
  Found found;
  if (init_error.empty()) {
    found.version = engine.Version();
    found.lacking =
        doc::Lacking(engine.Factories(), os::CanBuild({"gstreamer-1.0"}));
  }
  found.readiness = doc::Check(init_error, found.version);
  return found;
}

std::string InWords(const Found& found) {
  const auto& [ready, text] = found.readiness;
  std::string said = ready ? "✓ Pipelines can play here: " + text + "."
                           : "✗ Pipelines cannot play here. " + text + ".";
  if (!ready) return said;
  if (found.lacking.empty()) {
    return said + "\nEverything most people need is installed.";
  }
  said += "\n\nNot installed, and most people need it sooner or later:";
  for (const doc::Lack& lack : found.lacking) {
    said += "\n  " + lack.purpose;
    if (!lack.part.element.empty()) said += " (" + lack.part.element + ")";
  }
  const std::string command = doc::InstallCommand(found.lacking);
  return command.empty() ? said : said + "\n\nThis installs it:\n" + command;
}

int Check(os::JsonOut& out) {
  const Found found = Ask();
  const int code = found.readiness.ready ? 0 : 1;
  if (out.ForPerson()) {
    out.Line(InWords(found));
    return code;
  }
  const os::Machine m = os::ReadMachine();
  gps::json::Writer w;
  w.BeginObject()
      .Key("ok")
      .Boolean(true)
      .Key("ready")
      .Boolean(found.readiness.ready)
      .Key("text")
      .String(found.readiness.text)
      .Key("app")
      .String(os::Version())
      .Key("system")
      .String(m.system)
      .Key("arch")
      .String(m.arch)
      .Key("driver")
      .String(m.driver)
      .Key("gstreamer")
      .String(found.version.gstreamer.version)
      .Key("minimum")
      .String(std::to_string(doc::kMinGst.major) + "." +
              std::to_string(doc::kMinGst.minor))
      .Key("nvidia_elements")
      .Integer(found.version.nvidia.elements)
      .Key("missing")
      .BeginArray();
  for (const doc::Lack& lack : found.lacking) {
    w.BeginObject()
        .Key("purpose")
        .String(lack.purpose)
        .Key("element")
        .String(lack.part.element)
        .Key("text")
        .String(lack.part.text)
        .Key("command")
        .String(lack.part.command)
        .End();
  }
  w.End().Key("install").String(doc::InstallCommand(found.lacking)).End();
  out.Line(w.str());
  return code;
}

std::string PackageInWords(const ship::PackageCheck& c) {
  if (c.ready) return "✓ Package " + c.name + " can run here.";
  std::string said = "✗ Package " + c.name + " cannot run here.";
  if (!c.missing_artifacts.empty()) {
    said += "\n\nMissing package files:";
    for (const std::string& file : c.missing_artifacts) said += "\n  " + file;
  }
  if (!c.nvidia_present) {
    said +=
        "\n\nNVIDIA runtime required, but no NVIDIA GStreamer elements are "
        "available on this computer.";
  }
  if (!c.missing_elements.empty()) {
    said += "\n\nMissing GStreamer elements:";
    for (const os::Absent& a : c.missing_elements) said += "\n  " + a.text;
  }
  if (!c.missing_files.empty()) {
    said += "\n\nMissing model or configuration files:";
    for (const std::string& file : c.missing_files) said += "\n  " + file;
  }
  if (!c.install_command.empty()) {
    said += "\n\nThis installs the missing packages:\n" + c.install_command;
  }
  return said;
}

int CheckPackageCmd(os::JsonOut& out, const std::string& folder) {
  std::string init_error;
  gps::gst::Init(nullptr, nullptr, &init_error);
  const os::Places places = os::places();
  std::vector<std::string> plugin_dirs{gps::forge::Binaries(places.plugins)};
  const std::string bundled = folder + "/plugins";
  if (os::IsFolder(bundled)) plugin_dirs.push_back(os::AbsolutePath(bundled));
  gps::engine::SupervisorEngine engine({places.worker, std::move(plugin_dirs)});
  std::vector<std::string> installed;
  int nvidia_elements = 0;
  if (init_error.empty()) {
    nvidia_elements = engine.Version().nvidia.elements;
    for (const gps::model::FactoryEntry& entry : engine.Factories()) {
      installed.push_back(entry.factory);
    }
  }
  const auto checked = ship::CheckPackage(folder, installed, nvidia_elements);
  if (const auto* err = std::get_if<std::string>(&checked)) {
    if (out.ForPerson()) {
      out.Line(*err);
    } else {
      gps::json::Writer w;
      out.Line(w.BeginObject()
                   .Key("ok")
                   .Boolean(false)
                   .Key("error")
                   .String(*err)
                   .End()
                   .str());
    }
    return 1;
  }
  const ship::PackageCheck& c = std::get<ship::PackageCheck>(checked);
  const int code = c.ready ? 0 : 1;
  if (out.ForPerson()) {
    out.Line(PackageInWords(c));
    return code;
  }
  gps::json::Writer w;
  w.BeginObject()
      .Key("ok")
      .Boolean(true)
      .Key("ready")
      .Boolean(c.ready)
      .Key("name")
      .String(c.name)
      .Key("library")
      .String(c.library)
      .Key("nvidiaRequired")
      .Boolean(c.nvidia_required)
      .Key("nvidiaPresent")
      .Boolean(c.nvidia_present)
      .Key("missingArtifacts")
      .BeginArray();
  for (const std::string& file : c.missing_artifacts) w.String(file);
  w.End().Key("missingElements").BeginArray();
  for (const os::Absent& a : c.missing_elements) {
    w.BeginObject()
        .Key("element")
        .String(a.element)
        .Key("package")
        .String(a.package)
        .Key("text")
        .String(a.text)
        .Key("command")
        .String(a.command)
        .End();
  }
  w.End().Key("missingFiles").BeginArray();
  for (const std::string& file : c.missing_files) w.String(file);
  w.End().Key("install").String(c.install_command).End();
  out.Line(w.str());
  return code;
}

int Report(os::JsonOut& out, const std::map<std::string, std::string>& given) {
  const auto value = [&given](const char* key) {
    const auto it = given.find(key);
    return it == given.end() ? std::string() : it->second;
  };
  std::vector<std::string> log;
  if (const std::string file = value("--log"); !file.empty()) {
    const auto text = os::ReadFile(file);
    if (!text) {
      gps::json::Writer w;
      out.Line(w.BeginObject()
                   .Key("ok")
                   .Boolean(false)
                   .Key("error")
                   .String("cannot read " + file)
                   .End()
                   .str());
      return 1;
    }
    std::istringstream lines(*text);
    for (std::string line; std::getline(lines, line);) log.push_back(line);
  }
  const Found found = Ask();
  doc::SupportInfo info =
      doc::ReportFrom(os::ReadMachine(), os::Version(),
                      found.version.gstreamer.version, os::places().home);
  info.title = value("--title");
  info.action = value("--action");
  info.validation = value("--validation");
  info.log = std::move(log);
  if (found.readiness.ready) {
    info.nvidia_elements = found.version.nvidia.elements;
  }
  gps::json::Writer w;
  out.Line(w.BeginObject()
               .Key("ok")
               .Boolean(true)
               .Key("title")
               .String(doc::ReportTitle(info))
               .Key("body")
               .String(doc::ReportBody(info))
               .Key("url")
               .String(doc::ReportUrl(info))
               .End()
               .str());
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (os::Answered(argc, argv, kHelp, gps::gst::LibraryVersion())) return 0;
  os::JsonOut out(&argc, argv);
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.size() == 1 && args[0] == "check") return Check(out);
  if (args.size() == 2 && args[0] == "check-package") {
    return CheckPackageCmd(out, args[1]);
  }
  if (args.empty() || args[0] != "report" || args.size() % 2 == 0) {
    return Usage(out);
  }
  std::map<std::string, std::string> given;
  for (std::size_t i = 1; i < args.size(); i += 2) {
    const std::string& key = args[i];
    if (key != "--title" && key != "--action" && key != "--validation" &&
        key != "--log") {
      return Usage(out);
    }
    given[key] = args[i + 1];
  }
  return Report(out, given);
}
