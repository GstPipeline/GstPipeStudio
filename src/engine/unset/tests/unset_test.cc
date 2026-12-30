// unset_test.cc – what elements there are wait for, as the installed ones
// describe themselves.
// SPDX-License-Identifier: MIT
#include "engine/unset/unset.h"

#include <cstdio>
#include <map>
#include <string>
#include <variant>

#include <gst/gst.h>

#include "gst/registry/registry.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace model = gps::model;

namespace {

std::string Waits(const std::string& factory,
                  const std::map<std::string, std::string>& props = {}) {
  const auto info = gps::gst::Factory(factory);
  const auto* there = std::get_if<model::FactoryInfo>(&info);
  if (there == nullptr) return "not installed";
  const model::Plan::Element element{"e", factory, props, {}};
  return gps::engine::UnsetOf(element, *there).value_or("nothing");
}

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  std::puts("-- the first that names a file or a place, while it has no value");
  GPS_CHECK_EQ(Waits("filesrc"), "location");
  GPS_CHECK_EQ(Waits("filesrc", {{"location", "a.mp4"}}), "nothing");
  GPS_CHECK_EQ(Waits("uridecodebin"), "uri");
  GPS_CHECK_EQ(Waits("rtspsrc"), "location");
  GPS_CHECK_EQ(Waits("rtspsrc", {{"location", "rtsp://door"}}), "nothing");
  GPS_CHECK_EQ(Waits("filesink"), "location");
  GPS_CHECK_EQ(Waits("videotestsrc"), "nothing");
  GPS_CHECK_EQ(Waits("v4l2src"), "nothing");  // it has a device of its own
  return gps::testing::Finish("unset_test");
}
