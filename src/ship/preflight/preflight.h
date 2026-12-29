// preflight.h – whether a packaged pipeline can run on this computer.
// Secret: which package artifacts, GStreamer factories, NVIDIA runtime plugins
// and referenced model or configuration files must exist before loading a
// packaged pipeline. Reads the package folder; writes nothing.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_PREFLIGHT_PREFLIGHT_H_
#define GPS_SHIP_PREFLIGHT_PREFLIGHT_H_

#include <string>
#include <variant>
#include <vector>

#include "os/packages/packages.h"

namespace gps::ship {

struct PackageCheck {
  bool ready = false;
  std::string name;
  std::string library;
  bool nvidia_required = false;
  bool nvidia_present = true;
  std::vector<std::string> missing_artifacts;
  std::vector<os::Absent> missing_elements;
  std::vector<std::string> missing_files;
  std::string install_command;
};

// Checks a packaged pipeline folder against the host's installed GStreamer
// factories and NVIDIA element count. Returns an error message when folder does
// not hold a readable package. Never writes any file.
std::variant<PackageCheck, std::string> CheckPackage(
    const std::string& folder,
    const std::vector<std::string>& installed_factories, int nvidia_elements);

}  // namespace gps::ship

#endif  // GPS_SHIP_PREFLIGHT_PREFLIGHT_H_
