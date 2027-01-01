// culprit_test.cc – an element fails and says nothing, in every place one can
// be at: it is found, not the one that says "Internal data stream error".
// SPDX-License-Identifier: MIT
#include "gst/culprit/culprit.h"

#include <cstdio>
#include <string>

#include <gst/gst.h>

#include "testing/check.h"

namespace {

// Takes its first two and fails at the third, as nvvideoconvert does when the
// card gives it an error: the word is only in the log.
GstPadProbeReturn FailsAtTheThird(GstPad*, GstPadProbeInfo* info,
                                  gpointer count) {
  if (++*static_cast<int*>(count) < 3) return GST_PAD_PROBE_OK;
  gst_buffer_unref(GST_PAD_PROBE_INFO_BUFFER(info));
  GST_PAD_PROBE_INFO_DATA(info) = nullptr;
  GST_PAD_PROBE_INFO_FLOW_RETURN(info) = GST_FLOW_ERROR;
  return GST_PAD_PROBE_HANDLED;
}

struct Found {
  std::string told, culprit;  // who spoke; who it was
  bool or_behind = false;
};

Found Play(const char* text) {
  GstElement* const pipeline = gst_parse_launch(text, nullptr);
  GstElement* const bad = gst_bin_get_by_name(GST_BIN(pipeline), "bad");
  int count = 0;
  if (bad) {
    GstPad* const sink = gst_element_get_static_pad(bad, "sink");
    gst_pad_add_probe(sink, GST_PAD_PROBE_TYPE_BUFFER, FailsAtTheThird, &count,
                      nullptr);
    gst_object_unref(sink);
    gst_object_unref(bad);
  }
  GstBus* const bus = gst_element_get_bus(pipeline);
  gps::gst::WatchForCulprits(bus);
  gst_element_set_state(pipeline, GST_STATE_PLAYING);
  GstMessage* const error =
      gst_bus_timed_pop_filtered(bus, 10 * GST_SECOND, GST_MESSAGE_ERROR);
  Found found;
  if (error) {
    found.told = GST_OBJECT_NAME(GST_MESSAGE_SRC(error));
    if (const auto culprit = gps::gst::CulpritOf(error)) {
      found.culprit = GST_OBJECT_NAME(culprit->element);
      found.or_behind = culprit->or_behind;
      gst_object_unref(culprit->element);
    }
    gst_message_unref(error);
  }
  gst_element_set_state(pipeline, GST_STATE_NULL);
  gst_object_unref(bus);
  gst_object_unref(pipeline);
  return found;
}

}  // namespace

int main() {
  gst_init(nullptr, nullptr);

  std::puts("-- in the source's own thread: the source is heard");
  Found f = Play(
      "fakesrc name=camera num-buffers=9 ! identity ! identity name=bad ! "
      "identity ! fakesink sync=false");
  GPS_CHECK_EQ(f.told, "camera");
  GPS_CHECK_EQ(f.culprit, "bad");
  GPS_CHECK(!f.or_behind);

  // Who is heard is GStreamer's race: the queue, once it has all the camera
  // gives, and the camera while it still gives. The culprit is the same.
  const auto either = [&f] { return f.told == "q" || f.told == "camera"; };
  std::puts("-- behind a queue: the queue is heard, or the source");
  f = Play(
      "fakesrc name=camera num-buffers=9 ! queue name=q ! identity ! identity "
      "name=bad ! fakesink sync=false");
  GPS_CHECK(either());
  GPS_CHECK_EQ(f.culprit, "bad");

  std::puts("-- in one branch, while another holds on to what it got");
  f = Play(
      "fakesrc name=camera num-buffers=9 ! tee name=t t. ! queue ! valve "
      "drop=true ! fakesink sync=false async=false t. ! queue name=q ! "
      "identity name=bad ! fakesink sync=false");
  GPS_CHECK(either());
  GPS_CHECK_EQ(f.culprit, "bad");

  std::puts("-- inside a bin, and behind one");
  f = Play(
      "fakesrc name=camera num-buffers=9 ! identity ! ( identity ! identity "
      "name=bad ) ! fakesink sync=false");
  GPS_CHECK_EQ(f.culprit, "bad");
  f = Play(
      "fakesrc name=camera num-buffers=9 ! ( identity ! identity ) ! identity "
      "name=bad ! fakesink sync=false");
  GPS_CHECK_EQ(f.culprit, "bad");

  std::puts("-- behind what mixes several, which has sent an end since");
  f = Play(
      "audiotestsrc name=camera num-buffers=9 ! audiomixer name=m ! identity "
      "name=bad ! fakesink sync=false");
  GPS_CHECK_EQ(f.culprit, "m");
  GPS_CHECK(f.or_behind);

  std::puts("-- one that says why itself is not looked for");
  f = Play("fakesrc ! identity error-after=2 name=says ! fakesink");
  GPS_CHECK_EQ(f.told, "says");
  GPS_CHECK_EQ(f.culprit, "");
  return gps::testing::Finish("culprit_test");
}
