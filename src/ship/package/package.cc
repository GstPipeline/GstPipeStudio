// package.cc – see package.h.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "doc/privacy/privacy.h"
#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "identifier/identifier.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "model/planjson/planjson.h"
#include "os/files/files.h"
#include "os/toolchain/toolchain.h"
#include "ship/manifest/manifest.h"
#include "ship/package/description.h"
#include "ship/package/documents.h"
#include "ship/package/written.h"
#include "wire/wire.h"

namespace gps::ship {
namespace {

const char* const kRuntime[] = {"cpp/CMakeLists.txt",
                                "include/gps_runtime/abi.h",
                                "include/gps_runtime/opencv.hpp",
                                "include/gps_runtime/pipeline.hpp",
                                "python/README.md",
                                "python/example_host.py",
                                "python/gps_runtime/__init__.py",
                                "python/gps_runtime/_abi.py",
                                "python/gps_runtime/_video.py",
                                "python/pyproject.toml",
                                "src/pipeline.cpp"};

std::string FileName(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

std::optional<std::string> NameProblem(const std::string& name) {
  if (name.empty()) return "Module name cannot be empty.";
  const auto lower = [](char c) { return c >= 'a' && c <= 'z'; };
  if (!lower(name[0]) || !std::all_of(name.begin(), name.end(), [&](char c) {
        return lower(c) || (c >= '0' && c <= '9') || c == '_';
      })) {
    return "Module name must start with a lowercase letter and contain only "
           "lowercase letters, digits, and underscores.";
  }
  if (name.rfind("gst", 0) == 0) {
    return "Module name must not start with \"gst\".";  // GStreamer's loader
  }
  // takes it off
  // lib<name>.so
  return std::nullopt;
}

}  // namespace

std::string NameFor(std::string_view text) {
  const std::string name = Identifier(text, "pipeline_");
  if (name.empty()) return "pipeline";
  return name.starts_with("gst") ? "pipeline_" + name : name;
}

Suggestion SuggestFor(const std::string& conf_path) {
  if (conf_path.empty()) return {NameFor("pipeline"), ""};
  const std::size_t slash = conf_path.rfind('/');
  const std::string file =
      slash == std::string::npos ? conf_path : conf_path.substr(slash + 1);
  return {NameFor(file.substr(0, file.rfind('.'))),
          slash == std::string::npos ? "" : conf_path.substr(0, slash)};
}

namespace {

// What can be said without starting a program.
std::optional<std::string> Problem(const Order& order) {
  if (auto why = NameProblem(order.name)) return why;
  if (order.plan.elements.empty()) return "Cannot export an empty pipeline.";
  if (auto why = model::Check(order.plan)) return why->message;
  return std::nullopt;
}

std::optional<std::string> Problem(const Places& places) {
  if (places.folder.empty()) return "Output directory cannot be empty.";
  if (os::Exists(places.folder) && !os::IsFolder(places.folder)) {
    return places.folder + " is not a folder. Export to a fresh folder.";
  }
  std::vector<std::string> kit{"package.cmake"};
  for (const char* file : kRuntime) {
    kit.push_back(std::string("runtime/") + file);
  }
  for (const std::string& file : kit) {
    if (!os::Exists(places.kit + "/" + file)) {
      return "The package kit was not found. Reinstall GstPipeStudio or set "
             "GPS_PACKAGE_KIT_DIR to the kit directory.";
    }
  }
  return std::nullopt;
}

// The package's texts that its user may change: place in the package -> bytes.
std::map<std::string, std::string> TextsOf(const std::string& kit,
                                           const std::string& name) {
  std::map<std::string, std::string> texts{{kExample, ExampleText(name)}};
  for (const char* file : kRuntime) {
    texts[file] = os::ReadFile(kit + "/runtime/" + file).value_or("");
  }
  return texts;
}

// The folder may be somebody's project, and a package's files may have been
// changed: only what an export wrote is written over.
std::optional<std::string> ChangedByOthers(
    const std::string& folder, const Written& earlier,
    const std::map<std::string, std::string>& texts) {
  for (const auto& [file, bytes] : texts) {
    const std::string path = folder + "/" + file;
    const auto current = os::ReadFile(path);
    if (os::IsFolder(path) ||
        (current && *current != bytes && !earlier.Has(file, *current))) {
      return path +
             " is not as GstPipeStudio wrote it. Move it away or "
             "export to a fresh folder.";
    }
  }
  return std::nullopt;
}

std::optional<std::string> ConflictsInFreshFolder(
    const std::string& folder, const Written& earlier,
    const std::vector<std::string>& relative) {
  if (earlier.IsPackage()) return std::nullopt;
  for (const std::string& rel : relative) {
    const std::string path = folder + "/" + rel;
    if (os::Exists(path)) {
      return path + " already exists. Export to a fresh folder.";
    }
  }
  return std::nullopt;
}

// Publishes staged package files into folder without leaving partial output on
// failure. Existing unrelated files in folder stay untouched.
std::optional<std::string> Publish(const std::string& staged,
                                   const std::vector<std::string>& relative,
                                   const std::string& folder) {
  if (!os::Exists(folder)) {
    const std::string target = os::AbsolutePath(folder);
    const std::string parent = os::FolderOf(target);
    if (auto why = os::MakeFolder(parent)) return why;
    os::TempFolder beside(".gps-ship", parent);
    if (beside.path().empty()) return "cannot make " + folder;
    for (const std::string& rel : relative) {
      if (auto why =
              os::CopyFile(staged + "/" + rel, beside.path() + "/" + rel)) {
        return why;
      }
    }
    return beside.KeepAs(target);
  }

  struct Saved {
    std::string path;
    std::optional<std::string> bytes;
    mode_t mode = 0644;
  };
  std::vector<Saved> saved;
  std::vector<std::string> made_dirs;
  std::set<std::string> seen_dirs;
  const auto record_dirs = [&](const std::string& rel) {
    std::string cur = folder;
    for (std::size_t at = 0;;) {
      const std::size_t slash = rel.find('/', at);
      if (slash == std::string::npos) break;
      cur += "/" + rel.substr(at, slash - at);
      if (!os::Exists(cur) && seen_dirs.insert(cur).second) {
        made_dirs.push_back(cur);
      }
      at = slash + 1;
    }
  };
  const auto rollback = [&] {
    for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
      if (it->bytes) {
        os::WriteFileAtomic(it->path, *it->bytes);
        ::chmod(it->path.c_str(), it->mode);
      } else {
        os::Remove(it->path);
      }
    }
    for (auto it = made_dirs.rbegin(); it != made_dirs.rend(); ++it) {
      ::rmdir(it->c_str());
    }
  };

  for (const std::string& rel : relative) {
    const std::string target = folder + "/" + rel;
    record_dirs(rel);
    if (!os::IsFolder(target)) {
      if (auto bytes = os::ReadFile(target)) {
        struct stat st{};
        const mode_t mode =
            ::stat(target.c_str(), &st) == 0 ? (st.st_mode & 07777) : 0644;
        saved.push_back({target, std::move(*bytes), mode});
      } else if (!os::Exists(target)) {
        saved.push_back({target, std::nullopt, 0});
      }
    }
    if (auto why = os::CopyFile(staged + "/" + rel, target)) {
      rollback();
      return why;
    }
  }
  return std::nullopt;
}

std::string Failure(os::BuildResult::End end) {
  using End = os::BuildResult::End;
  switch (end) {
    case End::kOk:
      return "";
    case End::kMissingTool:
      return std::string(
                 "Packaging needs CMake, a C++ compiler and pkg-config.\n") +
             os::kInstallTools;
    case End::kMissingPackages:
      return std::string("The GStreamer development packages are missing.\n") +
             os::kInstallTools;
    case End::kConfigureFailed:
      return "CMake configuration failed.";
    case End::kCompileFailed:
      return "Module compilation failed.";
    case End::kStopped:
      return "The packaging was stopped.";
  }
  return "";
}

// The module's source and its CMake project, in folder.
std::optional<std::string> WriteSources(const std::string& folder,
                                        const Manifest& m,
                                        const model::Plan& plan) {
  if (auto why = os::WriteFileAtomic(
          folder + "/" + m.name + ".cpp",
          "#include \"module.h\"\n\nGPS_PACKAGED_PIPELINE(" + m.name +
              ",\n    " + CppLiteral(ToJson(m)) + ",\n    " +
              CppLiteral(model::ToJson(plan)) + ")\n")) {
    return why;
  }
  return os::WriteFileAtomic(
      folder + "/CMakeLists.txt",
      "cmake_minimum_required(VERSION 3.16)\n"
      "project(" +
          m.name +
          " LANGUAGES CXX)\n"
          "include(${GPS_PACKAGE_KIT_DIR}/package.cmake)\n"
          "gps_packaged_pipeline(" +
          m.name + " " + m.name + ".cpp)\n");
}

bool IsExternalFileProp(std::string_view prop) {
  for (const std::string_view name :
       {"config-file", "config-file-path", "model-engine-file", "onnx-file",
        "model-file", "ll-lib-file", "ll-config-file", "msg-broker-config",
        "msg-broker-proto-lib", "msg-conv-config", "msg-conv-msg2p-lib",
        "postprocesslib-config-file"}) {
    if (prop == name) return true;
  }
  return false;
}

// The path of "file:///x/a.mp4", or of a source's plain file name; "" for an
// address elsewhere and for a pattern (door-%05d.mp4, *.ts), which names no
// single file.
std::string MediaFile(engine::Catalog& catalog,
                      const model::Plan::Element& element) {
  const auto location = element.props.find("location");
  if (location == element.props.end() ||
      location->second.find("://") != std::string::npos ||
      location->second.find_first_of("%*?") != std::string::npos) {
    return "";
  }
  const auto known = catalog.Factory(element.factory);
  const auto* info = std::get_if<model::FactoryInfo>(&known);
  return info && info->entry.is_source ? location->second : "";
}

// The files an element reads, by the property that names them.
std::vector<std::pair<std::string, std::string>> FilesReadBy(
    engine::Catalog& catalog, const model::Plan::Element& element) {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& [prop, value] : element.props) {
    if (IsExternalFileProp(prop)) out.emplace_back(prop, value);
  }
  out.emplace_back("location", MediaFile(catalog, element));
  for (const char* prop : {"uri", "uri-list"}) {
    for (const std::string& uri : engine::UrisOf(element, prop)) {
      out.emplace_back(prop, os::PathOfFileUri(uri));
    }
  }
  std::erase_if(out, [](const auto& one) { return one.second.empty(); });
  return out;
}

PackageDependencies DependenciesOf(engine::Catalog& catalog, const Order& order,
                                   const Manifest& manifest) {
  PackageDependencies deps;
  std::set<std::pair<std::string, std::string>> exposed;
  for (const Param& p : manifest.params) {
    exposed.insert({p.element, p.property});
  }
  for (const auto& element : order.plan.elements) {
    deps.factories.insert(element.factory);
    if (element.factory.starts_with("nv") ||
        element.factory.starts_with("cuda")) {
      deps.nvidia = true;
    }
    if (const auto module = order.modules.find(element.factory);
        module != order.modules.end()) {
      deps.bundled_plugins.insert("plugins/" + FileName(module->second));
    }
    for (const auto& [prop, file] : FilesReadBy(catalog, element)) {
      if (!exposed.contains({element.name, prop})) deps.files.insert(file);
    }
  }
  for (const auto& link : order.plan.links) {
    if (link.caps.find("memory:NVMM") != std::string::npos ||
        link.caps.find("memory:CUDAMemory") != std::string::npos) {
      deps.nvidia = true;
    }
  }
  return deps;
}

}  // namespace

Outcome package(engine::Catalog& catalog, const Order& order,
                const Places& places,
                const std::function<void(const std::string&)>& line,
                const std::function<bool()>& stop) {
  Outcome out;
  const auto failed = [&](const std::string& why) {
    out.message = why;
    return out;
  };
  if (auto why = Problem(order)) return failed(*why);
  if (auto why = Problem(places)) return failed(*why);
  const auto described = Describe(catalog, order);
  if (auto* why = std::get_if<std::string>(&described)) return failed(*why);
  const Manifest& manifest = std::get<Manifest>(described);

  // Built in a folder of its own, where it lies as it will in the package:
  // plugins/ beside the library.
  const os::TempFolder work("gps-ship");
  if (work.path().empty()) return failed("cannot make a temporary folder");
  const std::string source = work.path() + "/source",
                    made = work.path() + "/build",
                    staged = work.path() + "/package",
                    library = "lib" + manifest.name + ".so";
  const std::map<std::string, std::string> texts =
      TextsOf(places.kit, manifest.name);
  const Written earlier(places.folder);
  if (auto why = ChangedByOthers(places.folder, earlier, texts)) {
    return failed(*why);
  }
  std::vector<std::string> non_runtime = {
      "gps/manifest.json", "gps/dependencies.json", kWritten, kGuide, kExample};
  for (const auto& element : order.plan.elements) {
    const auto module = order.modules.find(element.factory);
    if (module == order.modules.end()) continue;
    non_runtime.push_back("plugins/" + FileName(module->second));
  }
  non_runtime.push_back(library);
  if (auto why = ConflictsInFreshFolder(places.folder, earlier, non_runtime)) {
    return failed(*why);
  }
  if (auto why = WriteSources(source, manifest, order.plan)) {
    return failed(*why);
  }
  std::vector<std::pair<std::string, std::string>>
      files;  // from -> its place in the package
  for (const char* file : kRuntime) {
    files.push_back({places.kit + "/runtime/" + file, file});
  }
  for (const auto& element : order.plan.elements) {
    const auto module = order.modules.find(element.factory);
    if (module == order.modules.end()) continue;
    files.push_back({module->second, "plugins/" + FileName(module->second)});
    if (auto why = os::CopyFile(files.back().first,
                                made + "/" + files.back().second)) {
      return failed(*why);
    }
  }
  const auto built = os::Build(
      {source,
       made,
       {{"GPS_PACKAGE_KIT_DIR", places.kit}},
       {"gstreamer-1.0", "gstreamer-base-1.0", "gstreamer-video-1.0"}},
      line, stop);
  out.diagnostics = built.diagnostics;
  if (built.end != os::BuildResult::End::kOk) {
    return failed(Failure(built.end) + os::Unexplained(built));
  }
  files.push_back({made + "/" + library,
                   library});  // the last one: who sees it sees all it needs

  const auto loaded = catalog.PluginFile(files.back().first);
  if (auto* why = std::get_if<std::string>(&loaded)) return failed(*why);
  const auto& elements = std::get<std::vector<model::FactoryEntry>>(loaded);
  if (std::none_of(elements.begin(), elements.end(),
                   [&](const model::FactoryEntry& e) {
                     return e.factory == manifest.name;
                   })) {
    return failed("The module did not register the element " + manifest.name +
                  ".");
  }

  if (stop && stop()) return failed(Failure(os::BuildResult::End::kStopped));
  const doc::Shareable shown = ShownOf(order.plan);
  const PackageDependencies deps = DependenciesOf(catalog, order, manifest);
  std::vector<std::string> relative = {
      "gps/manifest.json", "gps/dependencies.json", kWritten, kGuide, kExample};
  if (auto why =
          os::WriteFileAtomic(staged + "/gps/manifest.json",
                              ToJson(VisibleManifest(manifest, shown)))) {
    return failed(*why);
  }
  if (auto why = os::WriteFileAtomic(staged + "/gps/dependencies.json",
                                     Dependencies(deps))) {
    return failed(*why);
  }
  if (auto why =
          os::WriteFileAtomic(staged + "/" + kWritten, RecordOf(texts))) {
    return failed(*why);
  }
  Package result{places.folder + "/" + library, places.folder + "/" + kGuide,
                 places.folder + "/" + kExample, manifest, shown.taken_out};
  if (auto why = os::WriteFileAtomic(staged + "/" + kGuide,
                                     GuideText(manifest, shown))) {
    return failed(*why);
  }
  if (auto why =
          os::WriteFileAtomic(staged + "/" + kExample, texts.at(kExample))) {
    return failed(*why);
  }
  for (const auto& [from, place] : files) {
    if (auto why = os::CopyFile(from, staged + "/" + place)) {
      return failed(*why);
    }
    relative.push_back(place);
  }
  if (auto why = Publish(staged, relative, places.folder)) {
    return failed(*why);
  }
  out.package = std::move(result);
  return out;
}

std::string Warning(const Package& package) {
  if (package.readable.empty()) return "";
  std::string what;
  for (const std::string& one : package.readable) {
    what += (what.empty() ? "" : ", ") + one;
  }
  return "Anyone who gets " + FileName(package.library) +
         " can read in it: " + what +
         ".\nTo keep that out, save the pipeline without it, make the property "
         "a parameter if it is none yet, and let the program give the whole "
         "value before it starts: setParam(\"address\", \"...\").";
}

wire::ShipReply ReplyTo(const Outcome& outcome) {
  wire::ShipReply reply;
  reply.status = outcome.package ? "ok" : "error";
  reply.message = outcome.message;
  for (const os::Diagnostic& d : outcome.diagnostics) {
    reply.diagnostics.push_back(
        {d.file, d.line, d.column, d.severity, d.message});
  }
  if (!outcome.package) return reply;
  const Manifest& m = outcome.package->manifest;
  reply.name = m.name;
  reply.library = outcome.package->library;
  reply.guide = outcome.package->guide;
  reply.example = outcome.package->example;
  for (const Param& p : m.params) {
    reply.params.push_back(
        {p.name, p.element, p.property, NameOf(p.type), p.default_value});
  }
  for (const Port& p : m.ports) {
    reply.ports.push_back({p.name, p.element, p.pad, p.caps, p.is_src});
  }
  reply.readable = outcome.package->readable;
  return reply;
}

std::variant<Guide, std::string> GuideOf(engine::Catalog& catalog,
                                         const Order& order) {
  if (auto why = Problem(order)) return *why;
  const auto described = Describe(catalog, order);
  if (auto* why = std::get_if<std::string>(&described)) return *why;
  return Guide{GuideText(std::get<Manifest>(described), ShownOf(order.plan))};
}

}  // namespace gps::ship
