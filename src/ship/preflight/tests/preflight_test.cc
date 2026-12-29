// preflight_test.cc – ship.preflight: ready packages, missing artifacts,
// elements, GPU runtime and external model/config files.
// SPDX-License-Identifier: MIT
#include "ship/preflight/preflight.h"

#include <string>
#include <variant>
#include <vector>

#include "engine/api/tests/fake.h"
#include "os/files/files.h"
#include "ship/manifest/manifest.h"
#include "testing/check.h"

namespace os = gps::os;
namespace testing = gps::testing;
using gps::ship::CheckPackage;
using gps::ship::Dependencies;
using gps::ship::Manifest;
using gps::ship::PackageCheck;
using gps::ship::PackageDependencies;
using gps::ship::ToJson;
using gps::testing::Contains;

int main() {
  os::TempFolder tmp("gps-preflight");
  const std::string pkg = tmp.path() + "/demo";
  Manifest m;
  m.name = "demo";
  m.version = "1.0.0";
  PackageDependencies deps;
  deps.factories = {"videotestsrc", "fakesink"};
  deps.bundled_plugins = {"plugins/libgstcustom.so"};
  deps.files = {"models/config.txt"};
  deps.nvidia = false;

  GPS_CHECK(!os::WriteFileAtomic(pkg + "/gps/manifest.json", ToJson(m)));
  GPS_CHECK(
      !os::WriteFileAtomic(pkg + "/gps/dependencies.json", Dependencies(deps)));
  GPS_CHECK(!os::WriteFileAtomic(pkg + "/libdemo.so", "so"));
  GPS_CHECK(!os::WriteFileAtomic(pkg + "/plugins/libgstcustom.so", "plugin"));
  GPS_CHECK(!os::WriteFileAtomic(pkg + "/models/config.txt", "[property]\n"));

  gps::testing::FakeEngine here;
  for (const char* one : {"videotestsrc", "fakesink", "identity"}) {
    here.Knows(one, "<src");
  }
  here.plugin_files[pkg + "/libdemo.so"] = "demo";
  const auto ready = CheckPackage(here, pkg);
  GPS_CHECK(std::holds_alternative<PackageCheck>(ready));
  if (const auto* c = std::get_if<PackageCheck>(&ready)) {
    GPS_CHECK(c->ready && c->name == "demo" && c->library == "libdemo.so" &&
              !c->nvidia_required && c->nvidia_present &&
              c->missing_artifacts.empty() && c->missing_elements.empty() &&
              c->missing_files.empty() && c->install_command.empty() &&
              c->library_problem.empty());
  }

  // A library that is there and cannot be used.
  here.plugin_files[pkg + "/libdemo.so"] = "other";
  const auto other = CheckPackage(here, pkg);
  if (const auto* c = std::get_if<PackageCheck>(&other)) {
    GPS_CHECK(!c->ready && c->missing_artifacts.empty() &&
              Contains(c->library_problem, "does not hold the element demo"));
  }
  here.plugin_files.clear();
  const auto unloadable = CheckPackage(here, pkg);
  if (const auto* c = std::get_if<PackageCheck>(&unloadable)) {
    GPS_CHECK(!c->ready && Contains(c->library_problem, "cannot load "));
  }

  // Missing artifacts, missing GStreamer element, missing NVIDIA runtime and
  // missing absolute model file.
  os::Remove(pkg + "/libdemo.so");
  os::Remove(pkg + "/plugins/libgstcustom.so");
  const std::string missing_model = tmp.path() + "/missing.engine";
  deps.factories.insert("x264enc");
  deps.files.insert(missing_model);
  deps.nvidia = true;
  GPS_CHECK(
      !os::WriteFileAtomic(pkg + "/gps/dependencies.json", Dependencies(deps)));

  const auto broken = CheckPackage(here, pkg);
  GPS_CHECK(std::holds_alternative<PackageCheck>(broken));
  if (const auto* c = std::get_if<PackageCheck>(&broken)) {
    GPS_CHECK(!c->ready && c->nvidia_required && !c->nvidia_present);
    GPS_CHECK_EQ(c->missing_artifacts.size(), 2U);
    GPS_CHECK_EQ(c->missing_elements.size(), 1U);
    GPS_CHECK_EQ(c->missing_elements[0].element, std::string("x264enc"));
    GPS_CHECK(Contains(c->install_command, "gstreamer1.0-plugins-ugly"));
    GPS_CHECK_EQ(c->missing_files.size(), 1U);
    GPS_CHECK_EQ(c->missing_files[0], missing_model);
    GPS_CHECK(c->library_problem.empty());  // it is not there: said once
  }

  // Unreadable / non-package folder returns error and creates nothing.
  const std::string empty_dir = tmp.path() + "/not_a_package";
  const auto missing_dir = CheckPackage(here, empty_dir);
  GPS_CHECK(std::holds_alternative<std::string>(missing_dir) &&
            !os::Exists(empty_dir));

  const std::string bad_dir = tmp.path() + "/bad";
  GPS_CHECK(!os::WriteFileAtomic(bad_dir + "/gps/manifest.json", "{}"));
  const auto bad_pkg = CheckPackage(here, bad_dir);
  GPS_CHECK(
      std::holds_alternative<std::string>(bad_pkg) &&
      Contains(std::get<std::string>(bad_pkg), "not a packaged pipeline"));

  return testing::Finish("preflight_test");
}
