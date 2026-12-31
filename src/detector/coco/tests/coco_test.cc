// coco_test.cc – detector.coco: eighty names, each once, at the numbers that
// models are known to give them.
// SPDX-License-Identifier: MIT
#include "detector/coco/coco.h"

#include <set>
#include <string>
#include <vector>

#include "testing/check.h"

int main() {
  const std::vector<std::string>& names = gps::detector::CocoNames();
  GPS_CHECK_EQ(names.size(), 80U);
  GPS_CHECK_EQ(std::set<std::string>(names.begin(), names.end()).size(), 80U);
  GPS_CHECK_EQ(names[0], std::string("person"));
  GPS_CHECK_EQ(names[2], std::string("car"));
  GPS_CHECK_EQ(names[16], std::string("dog"));
  GPS_CHECK_EQ(names[56], std::string("chair"));
  GPS_CHECK_EQ(names[79], std::string("toothbrush"));
  return gps::testing::Finish("coco_test");
}
