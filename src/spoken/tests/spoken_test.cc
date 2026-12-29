// spoken_test.cc – none, one, two and three names.
// SPDX-License-Identifier: MIT
#include "spoken/spoken.h"

#include <string>

#include "testing/check.h"

int main() {
  GPS_CHECK_EQ(gps::Spoken({}), std::string());
  GPS_CHECK_EQ(gps::Spoken({"a"}), std::string("a"));
  GPS_CHECK_EQ(gps::Spoken({"a", "b"}), std::string("a and b"));
  GPS_CHECK_EQ(gps::Spoken({"a", "b", "c"}), std::string("a, b and c"));
  return gps::testing::Finish("spoken_test");
}
