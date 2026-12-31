// coco.h – the names of what most published detectors find.
// Secret: the names, and their order: such models were trained on the pictures
// of COCO, and number its 80 classes like this.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_COCO_COCO_H_
#define GPS_DETECTOR_COCO_COCO_H_

#include <string>
#include <vector>

namespace gps::detector {

const std::vector<std::string>& CocoNames();

}  // namespace gps::detector

#endif  // GPS_DETECTOR_COCO_COCO_H_
