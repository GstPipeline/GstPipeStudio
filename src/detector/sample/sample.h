// sample.h – what DeepStream brings to try things with, where it can be used.
// Secret: where DeepStream keeps its video of a street and its detector, and
// what that detector's settings name. The detector is copied: DeepStream keeps
// what it makes of a model beside it, and where it is installed only root may
// write.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_SAMPLE_SAMPLE_H_
#define GPS_DETECTOR_SAMPLE_SAMPLE_H_

#include <string>
#include <variant>

#include "detector/nvinfer/nvinfer.h"

namespace gps::detector {

struct Sample {
  std::string settings;  // nvinfer's config-file-path
  std::string video;     // an address: cars, people, bicycles, road signs
};
// Whether it is here.
bool HasSample(const std::string& deepstream = kDeepStream);
// The video alone.
std::string StreetOf(const std::string& deepstream = kDeepStream);
// Its detector, copied into a folder in this one, for each version its own. A
// copy that is there stays as it is: whoever owns it may have changed it. The
// string says why there is none.
std::variant<Sample, std::string> SampleIn(
    const std::string& folder, const std::string& deepstream = kDeepStream);

}  // namespace gps::detector

#endif  // GPS_DETECTOR_SAMPLE_SAMPLE_H_
