// chroma_test.cc – which H.264 and H.265 the graphics card's decoder refuses,
// told where it is written and where it is read.
// SPDX-License-Identifier: MIT
#include "engine/chroma/chroma.h"

#include <cstdio>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "testing/check.h"

namespace {

using gps::engine::PadReport;
using gps::engine::Undecodable;
using gps::engine::WhyNotDecoded;
using gps::testing::Contains;

PadReport Pad(const std::string& element, bool is_src,
              const std::string& caps) {
  PadReport p;
  p.element = element;
  p.pad = p.identity = is_src ? "src" : "sink";
  p.is_src = is_src;
  p.linked = true;
  p.caps = caps;
  return p;
}

std::string H264(const std::string& profile) {
  return "video/x-h264, stream-format=(string)avc, profile=(string)" + profile +
         ", width=(int)640";
}

}  // namespace

int main() {
  gps::model::Plan plan;
  plan.elements = {{"enc", "x264enc", {}, {}}, {"mux", "mp4mux", {}, {}}};
  plan.links = {{{"enc", "src", -1}, {"mux", "video_0"}, "", {}}};
  const PadReport in = Pad("enc", false, "video/x-raw, format=(string)Y42B");

  std::puts("-- a recording that DeepStream could not open, and the cure");
  const auto found =
      Undecodable(plan, {in, Pad("enc", true, H264("high-4:2:2")),
                         Pad("mux", false, H264("high-4:2:2"))});
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(!found[0].is_error && found[0].element == "enc" &&
            found[0].pad == "src");
  GPS_CHECK_EQ(found[0].caps, "video/x-h264,profile=high");
  GPS_CHECK(Contains(found[0].message, "H.264 with 4:2:2 colours"));

  std::puts("-- caps of one's own stay: it is only said");
  plan.links[0].caps = "video/x-h264,stream-format=avc";
  const auto own = Undecodable(plan, {in, Pad("enc", true, H264("high-10"))});
  GPS_CHECK(own.size() == 1 && own[0].caps.empty() &&
            Contains(own[0].message, "10 bits a colour"));

  std::puts("-- one it takes; one that only passes through; no word of it");
  GPS_CHECK(Undecodable(plan, {in, Pad("enc", true, H264("high"))}).empty());
  GPS_CHECK(Undecodable(plan, {Pad("enc", false, H264("high-4:4:4")),
                               Pad("enc", true, H264("high-4:4:4"))})
                .empty());
  GPS_CHECK(Undecodable(plan, {in, Pad("enc", true, "video/x-h264")}).empty());

  std::puts("-- why the decoder failed, in its own case only");
  GPS_CHECK(Contains(WhyNotDecoded("nvv4l2decoder", H264("high-4:4:4")),
                     "H.264 with 4:4:4 colours"));
  GPS_CHECK(Contains(WhyNotDecoded("nvv4l2decoder",
                                   "video/x-h265, profile=(string)main-422-10"),
                     "H.265 with 4:2:2 colours"));
  for (const char* fine :
       {"video/x-h265, profile=(string)main-444",
        "video/x-h265, profile=(string)main-10", "video/x-vp9", ""}) {
    GPS_CHECK_EQ(WhyNotDecoded("nvv4l2decoder", fine), "");
  }
  GPS_CHECK_EQ(WhyNotDecoded("nvv4l2decoder", H264("high")), "");
  GPS_CHECK_EQ(WhyNotDecoded("avdec_h264", H264("high-4:4:4")), "");
  return gps::testing::Finish("chroma_test");
}
