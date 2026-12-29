// preflight.h – whether a packaged pipeline can run on this computer.
// Secret: what that takes: the package's own files, a library that loads and
// holds the pipeline's element, the elements the pipeline is made of, NVIDIA's
// where they are needed, and the videos, models and settings it reads. Writes
// nothing.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_PREFLIGHT_PREFLIGHT_H_
#define GPS_SHIP_PREFLIGHT_PREFLIGHT_H_

#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "os/packages/packages.h"

namespace gps::ship {

struct PackageCheck {
  bool ready = false;
  std::string name;
  std::string library;
  bool nvidia_required = false;
  bool nvidia_present = true;
  std::vector<std::string> missing_artifacts;
  std::string library_problem;  // why the library that is there does not load
  std::vector<os::Absent> missing_elements;
  std::vector<std::string> missing_files;
  std::string install_command;
};

// The string: folder holds no package. The catalog knows this computer's
// elements and those in the package's plugins/.
std::variant<PackageCheck, std::string> CheckPackage(engine::Catalog& catalog,
                                                     const std::string& folder);

}  // namespace gps::ship

#endif  // GPS_SHIP_PREFLIGHT_PREFLIGHT_H_
