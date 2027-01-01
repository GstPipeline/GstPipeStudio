// found_test.cc – regions of interest, and a batch laid out as DeepStream lays
// it out; tests/deepstream compares with DeepStream's own.
// SPDX-License-Identifier: MIT
#include "gst/found/found.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>

#include <gst/gst.h>
#include <gst/video/gstvideometa.h>

#include "gst/found/tests/batch.h"
#include "testing/check.h"

using gps::gst::FoundIn;
using gps::testing::Batch;

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  std::puts("-- nothing there");
  GPS_CHECK(FoundIn(nullptr).empty());
  GstBuffer* plain = gst_buffer_new();
  GPS_CHECK(FoundIn(plain).empty());

  std::puts("-- GStreamer's regions of interest");
  auto* region =
      gst_buffer_add_video_region_of_interest_meta(plain, "car", 1, 2, 3, 4);
  gst_video_region_of_interest_meta_add_param(
      region, gst_structure_new("detection", "confidence", G_TYPE_DOUBLE, 0.75,
                                "object_id", G_TYPE_INT, 9, nullptr));
  auto found = FoundIn(plain);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(found[0].looked_at && found[0].objects.size() == 1);
  GPS_CHECK(found[0].objects[0].label == "car" && found[0].objects[0].id == 9);
  GPS_CHECK_EQ(found[0].objects[0].confidence, 0.75);
  gst_buffer_unref(plain);

  std::puts("-- DeepStream's batch, as 6.4 and as 9 lay it out");
  for (const auto& [size, label_at] :
       {std::pair<guint, std::size_t>{544, 336},
        std::pair<guint, std::size_t>{552, 344}}) {
    // Nothing on the first; the last is let pass, when the interval says so.
    Batch three({{4, true, false}, {5, false, true}, {6, false, false}}, size,
                label_at);
    GstBuffer* buffer = three.Buffer();
    found = FoundIn(buffer);
    gst_buffer_unref(buffer);
    GPS_CHECK_EQ(found.size(), 3U);
    GPS_CHECK(found[0].camera == 4 && found[0].looked_at &&
              found[0].objects.empty());
    GPS_CHECK(found[1].camera == 5 && found[1].looked_at &&
              found[1].objects.size() == 1);
    GPS_CHECK(found[2].camera == 6 && !found[2].looked_at);
    const auto& one = found[1].objects.at(0);
    GPS_CHECK_EQ(one.label, std::string("person"));
    GPS_CHECK(one.id == 7 && one.class_id == 2 && one.confidence == 0.5);
    GPS_CHECK(one.left == 10 && one.top == 21 && one.width == 30 &&
              one.height == 40);
  }

  std::puts("-- one that was never measured is not read");
  Batch strange({{0, true, true}}, 560, 344);
  GstBuffer* buffer = strange.Buffer();
  GPS_CHECK(FoundIn(buffer).empty());
  gst_buffer_unref(buffer);
  return gps::testing::Finish("found_test");
}
