// marks.h – gst.pipeline's own part, not its face: the number by which a
// picture is known again further on, whatever was done to it meanwhile.
// Secret: it travels as GStreamer's reference timestamp, which filters,
// encoders, decoders and DeepStream's elements hand on (measured with 1.20 and
// DeepStream 6.4). What makes a new picture out of several, a compositor or
// nvmultistreamtiler, does not: behind it a picture has a new number.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_PIPELINE_MARKS_H_
#define GPS_GST_PIPELINE_MARKS_H_

#include <cstdint>
#include <memory>

struct _GstBuffer;
struct _GstElement;
struct _GstPad;

namespace gps::gst {

// 0: it has none, or several that differ.
std::uint64_t MarkOf(_GstBuffer* buffer);
// Of a buffer that may be written; false: there was no room.
bool SetMark(_GstBuffer* buffer, std::uint64_t mark);

// Numbers every raw picture that leaves a watched element without a number.
// Destroy it only when the pipeline is at NULL.
class Marks {
 public:
  Marks();
  Marks(const Marks&) = delete;
  Marks& operator=(const Marks&) = delete;
  ~Marks();

  void Watch(_GstElement* element);  // the outputs it has now
  void WatchPad(_GstPad* pad);       // one that came later; an input is ignored

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gps::gst

#endif  // GPS_GST_PIPELINE_MARKS_H_
