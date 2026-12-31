// culprit.h – finds the element that failed and did not say so.
// Secret: how it is traced, and when. By GStreamer's rule an element that fails
// says why itself; some of NVIDIA's do not, and all that is heard is "Internal
// data stream error" from the one whose thread it was, often the camera. The
// culprit is where an error came back from, and to which none came back. The
// pads forget it a moment later, when the end is sent behind the error.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_CULPRIT_CULPRIT_H_
#define GPS_GST_CULPRIT_CULPRIT_H_

#include <optional>

#include "gst/base/gst.h"

namespace gps::gst {

struct Culprit {
  GstElement* element = nullptr;  // a reference of the caller's
  // One that mixes several sends an end at once: whether it failed itself, or
  // an element behind it, cannot be told any more.
  bool or_behind = false;
};

// Once, before the pipeline plays: from then on each error is traced while it
// is said, and carries what was found.
void WatchForCulprits(GstBus* bus);

// Whom an error taken from that bus is about; nullopt: it says more than that
// something behind it failed.
std::optional<Culprit> CulpritOf(GstMessage* error);

}  // namespace gps::gst

#endif  // GPS_GST_CULPRIT_CULPRIT_H_
