// ownsource_test.cc – an element whose source lies beside the pipeline.
// SPDX-License-Identifier: MIT
#include "doc/ownsource/ownsource.h"

#include "engine/api/api.h"
#include "os/files/files.h"
#include "os/packages/packages.h"
#include "testing/check.h"

namespace doc = gps::doc;
using gps::testing::Contains;

int main() {
  const gps::os::TempFolder dir("gps-ownsource");
  GPS_CHECK(!gps::os::MakeFolder(dir.path() + "/eyes"));
  GPS_CHECK(!gps::os::WriteFileAtomic(dir.path() + "/eyes/plugin.json", "{}"));
  gps::engine::Report report;
  report.absent = gps::os::NotInstalled({"eyes", "nose"}, {});
  for (const gps::os::Absent& a : report.absent) {
    report.diagnostics.push_back({a.element, "", gps::os::Say({a})});
  }
  const gps::engine::Report told = doc::WithSources(report, dir.path());
  GPS_CHECK(Contains(told.absent[0].command, "gps-element build eyes") &&
            told.diagnostics[0].message == gps::os::Say({told.absent[0]}) &&
            told.message == gps::os::Say(told.absent));
  GPS_CHECK(told.absent[1] == report.absent[1] &&
            told.diagnostics[1].message == report.diagnostics[1].message);
  GPS_CHECK(doc::WithSources(report, "").absent == report.absent);
  return gps::testing::Finish("ownsource_test");
}
