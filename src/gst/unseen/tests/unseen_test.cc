// unseen_test.cc – a video sink plays in a window that is never shown. Without
// a display there is nothing to see: only that it does no harm.
// SPDX-License-Identifier: MIT
#include "gst/unseen/unseen.h"

#include <cstdio>

#include <gst/gst.h>

#include "testing/check.h"

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  for (const char* sink : {"ximagesink", "xvimagesink", "fakesink"}) {
    std::printf("-- %s\n", sink);
    GstElement* pipeline = gst_pipeline_new("p");
    GstElement* source = gst_element_factory_make("videotestsrc", nullptr);
    GstElement* convert = gst_element_factory_make("videoconvert", nullptr);
    GstElement* end = gst_element_factory_make(sink, nullptr);
    if (source == nullptr || convert == nullptr || end == nullptr) {
      std::puts("   (not installed)");
      continue;
    }
    gst_bin_add_many(GST_BIN(pipeline), source, convert, end, nullptr);
    GPS_CHECK(gst_element_link_many(source, convert, end, nullptr));
    {
      gps::gst::Unseen unseen;
      unseen.Watch(pipeline);
      gst_element_set_state(pipeline, GST_STATE_PAUSED);
      const bool showed =
          gst_element_get_state(pipeline, nullptr, nullptr, 5 * GST_SECOND) ==
          GST_STATE_CHANGE_SUCCESS;
      std::printf("   %s, windows given: %d\n",
                  showed ? "played" : "no display", unseen.Windows());
      const bool draws = *sink == 'x';
      GPS_CHECK_EQ(unseen.Windows(), showed && draws ? 1 : 0);
      gst_element_set_state(pipeline, GST_STATE_NULL);
    }
    gst_object_unref(pipeline);
  }

  // Hidden 320x240 window must not make an upstream videoscale shrink 1280x720.
  std::puts("-- videoscale before ximagesink keeps upstream size");
  {
    GstElement* pipeline = gst_pipeline_new("scale-check");
    GstElement* source = gst_element_factory_make("videotestsrc", nullptr);
    GstElement* capsfilter = gst_element_factory_make("capsfilter", nullptr);
    GstElement* convert = gst_element_factory_make("videoconvert", nullptr);
    GstElement* scale = gst_element_factory_make("videoscale", nullptr);
    GstElement* end = gst_element_factory_make("ximagesink", nullptr);
    if (source && capsfilter && convert && scale && end) {
      GstCaps* want = gst_caps_from_string(
          "video/x-raw,format=RGB,width=1280,height=720");
      g_object_set(capsfilter, "caps", want, nullptr);
      gst_caps_unref(want);
      gst_bin_add_many(GST_BIN(pipeline), source, capsfilter, convert, scale,
                       end, nullptr);
      GPS_CHECK(gst_element_link_many(source, capsfilter, convert, scale, end,
                                      nullptr));
      {
        gps::gst::Unseen unseen;
        unseen.Watch(pipeline);
        gst_element_set_state(pipeline, GST_STATE_PAUSED);
        const bool showed =
            gst_element_get_state(pipeline, nullptr, nullptr, 5 * GST_SECOND) ==
            GST_STATE_CHANGE_SUCCESS;
        if (showed) {
          GstPad* pad = gst_element_get_static_pad(scale, "src");
          GstCaps* caps = gst_pad_get_current_caps(pad);
          GPS_CHECK(caps != nullptr);
          int width = 0, height = 0;
          if (caps != nullptr) {
            const GstStructure* s = gst_caps_get_structure(caps, 0);
            gst_structure_get_int(s, "width", &width);
            gst_structure_get_int(s, "height", &height);
            gst_caps_unref(caps);
          }
          gst_object_unref(pad);
          std::printf("   negotiated %dx%d\n", width, height);
          GPS_CHECK_EQ(width, 1280);
          GPS_CHECK_EQ(height, 720);
        }
        gst_element_set_state(pipeline, GST_STATE_NULL);
      }
    }
    gst_object_unref(pipeline);
  }
  return gps::testing::Finish("unseen_test");
}
