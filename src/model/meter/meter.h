// meter.h – the raw counts of what flowed through one plan element between two
// readings.
// Secret: their representation. gst.pipeline counts them; engine.metrics makes
// numbers people read of them.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_METER_METER_H_
#define GPS_MODEL_METER_METER_H_

#include <cstdint>
#include <string>
#include <vector>

namespace gps::model {

// So many of one label on the last picture of one camera.
struct Tally {
  std::int64_t camera = 0;
  std::string label;
  std::int64_t count = 0;
  bool operator==(const Tally&) const = default;
};

// So many pictures came from one camera.
struct FromCamera {
  std::int64_t camera = 0;
  std::uint64_t pictures = 0;
  bool operator==(const FromCamera&) const = default;
};

// What went through one of an element's pads between two readings.
struct Passage {
  std::string pad;    // its name while it plays: "src_0"
  bool out = false;   // it goes out of the element
  std::string other;  // the element at its other end; "": none that is known
  std::string caps;   // what flows, as GStreamer writes it; "": not known yet
  std::uint64_t buffers = 0;
  std::uint64_t bytes = 0;  // of pictures on a graphics card: not theirs
  bool operator==(const Passage&) const = default;
};

struct MeterReading {
  std::string element;
  std::uint64_t in = 0, out = 0;  // buffers through its sink pads, its src pads
  std::uint64_t cycles = 0;  // an input followed by an output; not of a queue,
                             // which only keeps what it is given
  std::int64_t processing_total_us = 0;  // of those cycles
  std::uint64_t waited_count = 0;        // buffers that left a queue
  std::int64_t waited_total_us = 0;      // how long they were in it
  std::int64_t lost = -1;  // buffers a queue threw away; negative: no queue
  // Outgoing buffers whose age is known: how long ago the source stamped the
  // buffer. A live source stamps it when it arrives here.
  std::uint64_t age_count = 0;
  std::int64_t age_total_us = 0;
  std::uint64_t qos_processed = 0,
                qos_dropped = 0;  // buffers its QoS messages told about
  double pending_ms =
      -1;  // an input waiting for its output now; negative: none, or a queue
  double queue_ms = -1;    // what a queue holds now; negative: not a queue
  double queue_full = -1;  // of what it may hold, 0 to 1; negative: no queue
  // Which thread brought the last buffer in and took the last one out: a number
  // of its own for each thread, 0 when there was none.
  int in_thread = 0, out_thread = 0;
  // What it found itself: labels that go out of it and never came in. One that
  // is gone from the picture stays, with a count of 0. A model that has found
  // nothing yet has a label "" with a count of 0.
  std::vector<Tally> found{};
  std::vector<Passage> passages{};  // a pad each, in the order they came
  // Of a source of several cameras: what each gave. One that has given stays,
  // with 0 when nothing comes from it any more.
  std::vector<FromCamera> cameras{};
};

}  // namespace gps::model

#endif  // GPS_MODEL_METER_METER_H_
