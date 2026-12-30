// mismatch.h – finds the link at which a pipeline's formats did not meet.
// Secret: how it is traced. GStreamer only says "not-negotiated", in the name
// of the element whose thread it was, often far before the place: the caps that
// were sent and not taken are followed on, through what cannot change them, to
// the link that refuses them. A decoder that takes nothing at all only says
// that nothing behind it takes what it makes; a tee that takes nothing, that
// its branches have no format in common.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_MISMATCH_MISMATCH_H_
#define GPS_GST_MISMATCH_MISMATCH_H_

#include <memory>
#include <optional>
#include <vector>

#include "gst/base/gst.h"
#include "model/caps/caps.h"

namespace gps::gst {

struct PadUnref {
  void operator()(GstPad* pad) const { gst_object_unref(pad); }
};

// Another branch of the element that gives the same to both. What is given in
// the one that holds this is what is asked for here.
struct Beside {
  std::unique_ptr<GstPad, PadUnref> fork;  // where it comes into that element
  std::unique_ptr<GstPad, PadUnref> src, sink;
};

struct BadLink {
  std::unique_ptr<GstPad, PadUnref> src, sink;
  std::vector<model::CapsStructure> given, asked;
  // No format is on both sides. false: it was not taken, and why nobody says.
  bool apart = false;
  // An element on the way (a decoder) made this format itself: the place is
  // behind that one, and a converter in front of it would not help.
  bool of_its_own = false;
  std::optional<Beside> beside{};  // each branch alone would do; so here too
};

// Whether the message says that formats did not meet.
bool SaysNotNegotiated(GstMessage* error);

// The pads need not be linked yet: who it is, behind sink, that does not take
// what src gives.
BadLink WhoRefuses(GstPad* src, GstPad* sink, GstCaps* given);

// Follows what flows out of the element. nullopt: every link after it agreed,
// or nothing was sent yet. The pipeline is not stopped yet: its pads lose their
// caps then. only_apart: no error says so; a link counts that no format can
// pass.
std::optional<BadLink> FindBadLink(GstElement* element,
                                   bool only_apart = false);

}  // namespace gps::gst

#endif  // GPS_GST_MISMATCH_MISMATCH_H_
