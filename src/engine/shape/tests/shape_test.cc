// shape_test.cc – a picture pulled wide or tall is told, one that keeps its
// shape is not.
// SPDX-License-Identifier: MIT
#include "engine/shape/shape.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

using gps::engine::Diagnostic;
using gps::engine::PadReport;
using gps::model::Plan;
using gps::testing::Contains;

PadReport Pad(const std::string& name, bool is_src, const std::string& size) {
  PadReport p;
  p.element = "mux";
  p.pad = p.identity = name;
  p.is_src = is_src;
  p.linked = true;
  p.caps = "video/x-raw(memory:NVMM), format=(string)NV12, " + size;
  return p;
}
const char* const kWide = "width=(int)1280, height=(int)720";

// What a mux of 1280x720 says of inputs like these.
std::vector<Diagnostic> Of(const std::vector<std::string>& inputs,
                           Plan::Element mux = {"mux", "nvstreammux", {}, {}}) {
  Plan plan;
  plan.elements = {std::move(mux)};
  std::vector<PadReport> pads = {Pad("src", true, kWide)};
  for (const std::string& size : inputs) {
    pads.push_back(Pad("sink_" + std::to_string(pads.size() - 1), false, size));
  }
  return gps::engine::OutOfShape(plan, pads);
}

}  // namespace

int main() {
  std::puts("-- a phone's upright film on a wide picture");
  const auto phone = Of({kWide, "width=(int)720, height=(int)1280"});
  GPS_CHECK_EQ(phone.size(), 1U);
  if (!phone.empty()) {
    GPS_CHECK(!phone[0].is_error && phone[0].element == "mux" &&
              phone[0].pad == "sink_1");
    GPS_CHECK(Contains(phone[0].message, "720×1280 pictures to 1280×720") &&
              Contains(phone[0].message, "3.2 times as wide"));
    GPS_CHECK_EQ(phone[0].settings.size(), 1U);
    GPS_CHECK(phone[0].settings[0].property == "enable-padding" &&
              phone[0].settings[0].value == "true");
  }

  std::puts("-- an old 4:3 camera; a panorama gets taller");
  GPS_CHECK_EQ(Of({"width=(int)640, height=(int)480"}).size(), 1U);
  const auto panorama = Of({"width=(int)3840, height=(int)1080"});
  GPS_CHECK(panorama.size() == 1 &&
            Contains(panorama[0].message, "2.0 times as tall"));

  std::puts("-- said once, not for every camera");
  GPS_CHECK_EQ(Of({"width=(int)720, height=(int)1280",
                   "width=(int)720, height=(int)1280"})
                   .size(),
               1U);

  std::puts("-- the same shape, nearly the same, pixels that are not square");
  GPS_CHECK(Of({"width=(int)1920, height=(int)1080"}).empty());
  GPS_CHECK(Of({"width=(int)1920, height=(int)1200"}).empty());
  GPS_CHECK(Of({"width=(int)1440, height=(int)1080, "
                "pixel-aspect-ratio=(fraction)4/3"})
                .empty());

  std::puts("-- kept by the setting, not known, another element");
  const std::string upright = "width=(int)720, height=(int)1280";
  GPS_CHECK(
      Of({upright}, {"mux", "nvstreammux", {{"enable-padding", "true"}}, {}})
          .empty());
  GPS_CHECK(Of({upright}, {"mux", "nvstreammux", {{"enable-padding", "1"}}, {}})
                .empty());
  GPS_CHECK(Of({"width=(int)[ 1, 4096 ]"}).empty());
  GPS_CHECK(Of({upright}, {"mux", "videoscale", {}, {}}).empty());

  return gps::testing::Finish("shape");
}
