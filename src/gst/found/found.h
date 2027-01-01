// found.h – what is written on a buffer about its pictures.
// Secret: where it is written: GStreamer's regions of interest, and
// DeepStream's batch metadata, which is read without its headers, so that a
// program built where DeepStream is not reads it too. The places of its fields
// were measured with the headers of 6.4, 9.0 and 9.2; DeepStream says itself
// how big one of its objects is, and a size that was not measured is not read.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_FOUND_FOUND_H_
#define GPS_GST_FOUND_FOUND_H_

#include <cstdint>
#include <string>
#include <vector>

struct _GstBuffer;

namespace gps::gst {

struct FoundObject {
  std::string label;       // "person"; its class's number when it has no name
  double confidence = -1;  // 0 to 1; negative: not said
  std::int64_t id = -1;    // the same from picture to picture; -1: not followed
  std::int64_t left = 0, top = 0, width = 0, height = 0;
  std::int64_t class_id = -1;
};

struct FoundPicture {
  std::int64_t camera = 0;  // in a batch of several
  bool looked_at = false;   // by a model, also when it found nothing
  std::vector<FoundObject> objects;
};

// Each camera's picture in a batch; of any other, one with regions of interest.
std::vector<FoundPicture> FoundIn(_GstBuffer* buffer);

}  // namespace gps::gst

#endif  // GPS_GST_FOUND_FOUND_H_
