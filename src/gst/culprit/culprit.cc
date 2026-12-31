// culprit.cc – see culprit.h.
// SPDX-License-Identifier: MIT
#include "gst/culprit/culprit.h"

#include <optional>

#include <gst/gst.h>

#include "gst/base/gst.h"

namespace gps::gst {
namespace {

// Where a message carries its culprit.
GQuark Mark() {
  static const GQuark kMark = g_quark_from_static_string("gps-culprit");
  return kMark;
}
GQuark MarkOfLost() {
  static const GQuark kMark = g_quark_from_static_string("gps-culprit-lost");
  return kMark;
}

bool IsBin(GstElement* element) { return GST_IS_BIN(element); }

// What came back to an element at its outputs.
struct Back {
  GstElement* error_from = nullptr;  // a reference; null: no error did
  bool ended = false;                // it has sent an end since
};

Back BackAt(GstElement* element) {
  Back back;
  for (GstPad* src : PadsOf(element, &GstElement::srcpads)) {
    const GstFlowReturn last = gst_pad_get_last_flow_return(src);
    back.ended = back.ended || last == GST_FLOW_EOS;
    if (!back.error_from && last == GST_FLOW_ERROR) {
      if (GstPad* const sink = PeerOf(src, IsBin)) {
        back.error_from = gst_pad_get_parent_element(sink);
        gst_object_unref(sink);
      }
    }
    gst_object_unref(src);
  }
  return back;
}

// On the thread that says it.
void Trace(GstBus*, GstMessage* error, gpointer) {
  if (FlowSaid(error) != GST_FLOW_ERROR ||
      !GST_IS_ELEMENT(GST_MESSAGE_SRC(error))) {
    return;
  }
  auto* at = GST_ELEMENT(gst_object_ref(GST_MESSAGE_SRC(error)));
  Back back = BackAt(at);
  while (back.error_from) {  // links have no cycle
    gst_object_unref(at);
    at = back.error_from;
    back = BackAt(at);
  }
  auto* const said = GST_MINI_OBJECT_CAST(error);
  gst_mini_object_set_qdata(said, Mark(), at, gst_object_unref);
  gst_mini_object_set_qdata(said, MarkOfLost(),
                            GINT_TO_POINTER(back.ended ? 1 : 0), nullptr);
}

}  // namespace

void WatchForCulprits(GstBus* bus) {
  gst_bus_enable_sync_message_emission(bus);
  g_signal_connect(bus, "sync-message::error", G_CALLBACK(Trace), nullptr);
}

std::optional<Culprit> CulpritOf(GstMessage* error) {
  auto* const said = GST_MINI_OBJECT_CAST(error);
  gpointer const found = gst_mini_object_get_qdata(said, Mark());
  if (!found) return std::nullopt;
  return Culprit{GST_ELEMENT(gst_object_ref(found)),
                 gst_mini_object_get_qdata(said, MarkOfLost()) != nullptr};
}

}  // namespace gps::gst
