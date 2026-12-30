// ownsource.cc – see ownsource.h.
// SPDX-License-Identifier: MIT
#include "doc/ownsource/ownsource.h"

#include <string>

#include "engine/api/api.h"
#include "os/files/files.h"
#include "os/packages/packages.h"

namespace gps::doc {

engine::Report WithSources(engine::Report report, const std::string& folder) {
  if (folder.empty()) return report;
  for (os::Absent& a : report.absent) {
    const std::string source = os::AbsolutePath(folder) + "/" + a.element;
    if (!os::Exists(source + "/plugin.json")) continue;
    const std::string was = os::Say({a});
    a.similar.clear();
    a.text = a.element +
             " is an element of this pipeline's own. Its source lies beside "
             "it, and it is built once.";
    a.command = "gps-element import \"" + source + "\" && gps-element build " +
                a.element + " && gps-element install " + a.element;
    for (engine::Diagnostic& d : report.diagnostics) {
      if (d.message == was) d.message = os::Say({a});
    }
  }
  if (!report.absent.empty()) report.message = os::Say(report.absent);
  return report;
}

}  // namespace gps::doc
