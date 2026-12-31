// copies_test.cc – GPU-to-CPU-to-GPU round-trip detection without false
// positives on encode/decode or final downloads.
// SPDX-License-Identifier: MIT
#include "engine/copies/copies.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

using gps::engine::Diagnostic;
using gps::engine::PadReport;
using gps::model::Plan;
using gps::testing::Contains;

PadReport SrcPad(const std::string& elem, const std::string& caps) {
  PadReport p;
  p.element = elem;
  p.pad = p.identity = "src";
  p.is_src = p.linked = true;
  p.caps = caps;
  return p;
}

Plan Chain(const std::vector<std::string>& names) {
  Plan plan;
  for (const std::string& n : names) plan.elements.push_back({n, n, {}, {}});
  for (std::size_t i = 0; i + 1 < names.size(); ++i) {
    plan.links.push_back(
        {{names[i], "src", -1}, {names[i + 1], "sink"}, "", {}});
  }
  return plan;
}

}  // namespace

int main() {
  const std::string nvmm = "video/x-raw(memory:NVMM), format=(string)NV12";
  const std::string cpu = "video/x-raw, format=(string)I420";
  const std::string h264 = "video/x-h264, stream-format=(string)byte-stream";

  std::puts("-- GPU -> CPU -> GPU raw video detour is flagged");
  const Plan detour = Chain({"dec", "down", "cpu_filter", "up", "mux"});
  const std::vector<PadReport> detour_pads = {
      SrcPad("dec", nvmm), SrcPad("down", cpu), SrcPad("cpu_filter", cpu),
      SrcPad("up", nvmm)};
  const std::vector<Diagnostic> found =
      gps::engine::RedundantCopies(detour, detour_pads);
  GPS_CHECK_EQ(found.size(), 1U);
  if (!found.empty()) {
    GPS_CHECK(!found[0].is_error);
    GPS_CHECK_EQ(found[0].element, std::string("cpu_filter"));
    GPS_CHECK(Contains(found[0].message, "NVMM") &&
              Contains(found[0].message, "SystemMemory") &&
              Contains(found[0].message, "mux"));
  }

  std::puts("-- CPU -> GPU -> CPU (upload once, download at sink) is fine");
  const Plan upload_download = Chain({"src", "up", "down", "sink"});
  const std::vector<PadReport> ud_pads = {
      SrcPad("src", cpu), SrcPad("up", nvmm), SrcPad("down", cpu)};
  GPS_CHECK(gps::engine::RedundantCopies(upload_download, ud_pads).empty());

  std::puts("-- GPU -> compressed H.264 -> GPU decoder is NOT a raw copy");
  const Plan codec = Chain({"up", "enc", "parse", "dec", "sink"});
  const std::vector<PadReport> codec_pads = {
      SrcPad("up", nvmm), SrcPad("enc", h264), SrcPad("parse", h264),
      SrcPad("dec", nvmm)};
  GPS_CHECK(gps::engine::RedundantCopies(codec, codec_pads).empty());

  std::puts("-- what a program is to take must be where it can read it");
  Plan taken;
  taken.elements = {{"infer", "nvinfer", {}, {}},
                    {"mine", "appsink", {}, {}},
                    {"screen", "nveglglessink", {}, {}}};
  taken.links = {{{"infer", "src", -1}, {"mine", "sink"}, "", {}}};
  const auto mine = [&taken](const std::string& caps) {
    PadReport in;
    in.element = "mine";
    in.pad = in.identity = "sink";
    in.linked = true;
    in.caps = caps;
    PadReport shown = in;
    shown.element = "screen";
    return gps::engine::OutOfReach(taken, {SrcPad("infer", caps), in, shown});
  };
  const auto far = mine(nvmm);
  GPS_CHECK_EQ(far.size(), 1U);
  if (!far.empty()) {
    GPS_CHECK(far[0].element == "mine" && !far[0].is_error);
    GPS_CHECK(Contains(far[0].message, "your program cannot read them"));
    GPS_CHECK(far[0].behind == taken.links[0].src);
    GPS_CHECK(far[0].between == std::vector<std::string>{"nvvideoconvert"});
    GPS_CHECK_EQ(far[0].caps, std::string("video/x-raw,format=BGR"));
  }
  GPS_CHECK(mine(cpu).empty() && mine(h264).empty() && mine("").empty());
  const auto gl = mine("video/x-raw(memory:GLMemory), format=(string)RGBA");
  GPS_CHECK(gl.size() == 1 && gl[0].between.empty());  // told all the same

  return gps::testing::Finish("copies_test");
}
