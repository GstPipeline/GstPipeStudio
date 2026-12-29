// preflight.cc – see preflight.h.
// SPDX-License-Identifier: MIT
#include "ship/preflight/preflight.h"

#include <algorithm>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "os/files/files.h"
#include "os/packages/packages.h"
#include "ship/manifest/manifest.h"

namespace gps::ship {
namespace {

bool FilePresent(const std::string& folder, const std::string& path) {
  if (path.empty()) return true;
  if (path[0] == '/') return os::Exists(path);
  return os::Exists(path) || os::Exists(folder + "/" + path);
}

// Why the library cannot be used; "": it loads and holds the element.
std::string ProblemOf(engine::Catalog& catalog, const std::string& library,
                      const std::string& element) {
  const auto loaded = catalog.PluginFile(os::AbsolutePath(library));
  if (const auto* why = std::get_if<std::string>(&loaded)) return *why;
  const auto& holds = std::get<std::vector<model::FactoryEntry>>(loaded);
  if (std::ranges::any_of(holds, [&](const model::FactoryEntry& e) {
        return e.factory == element;
      })) {
    return "";
  }
  return "It does not hold the element " + element + ".";
}

}  // namespace

std::variant<PackageCheck, std::string> CheckPackage(
    engine::Catalog& catalog, const std::string& folder) {
  const std::string manifest_path = folder + "/gps/manifest.json";
  const auto manifest_text = os::ReadFile(manifest_path);
  if (!manifest_text) return "cannot read " + manifest_path;
  const auto manifest = ManifestOf(*manifest_text);
  if (!manifest) return "not a packaged pipeline: " + manifest_path;

  const std::string deps_path = folder + "/gps/dependencies.json";
  const auto deps_text = os::ReadFile(deps_path);
  if (!deps_text) return "cannot read " + deps_path;
  const auto deps = DependenciesOf(*deps_text);
  if (!deps) return "not a packaged pipeline: " + deps_path;

  PackageCheck out;
  out.name = manifest->name;
  out.library = "lib" + manifest->name + ".so";
  if (!os::Exists(folder + "/" + out.library)) {
    out.missing_artifacts.push_back(out.library);
  } else {
    out.library_problem =
        ProblemOf(catalog, folder + "/" + out.library, manifest->name);
  }
  for (const std::string& rel : deps->bundled_plugins) {
    if (!os::Exists(folder + "/" + rel)) {
      out.missing_artifacts.push_back(rel);
    }
  }

  const std::vector<std::string> needed(deps->factories.begin(),
                                        deps->factories.end());
  std::vector<std::string> installed;
  for (const model::FactoryEntry& entry : catalog.Factories()) {
    installed.push_back(entry.factory);
  }
  out.missing_elements = os::NotInstalled(needed, installed);
  out.install_command = os::InstallCommand(out.missing_elements);

  out.nvidia_required = deps->nvidia;
  out.nvidia_present = !deps->nvidia || catalog.Version().nvidia.elements > 0;

  for (const std::string& file : deps->files) {
    if (!FilePresent(folder, file)) out.missing_files.push_back(file);
  }

  out.ready = out.missing_artifacts.empty() && out.library_problem.empty() &&
              out.missing_elements.empty() && out.missing_files.empty() &&
              out.nvidia_present;
  return out;
}

}  // namespace gps::ship
