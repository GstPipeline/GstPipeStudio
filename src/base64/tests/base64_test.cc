// base64_test.cc – the examples of RFC 4648, and bytes that come back whole.
// SPDX-License-Identifier: MIT
#include "base64/base64.h"

#include <string>

#include "testing/check.h"

namespace base64 = gps::base64;

int main() {
  GPS_CHECK_EQ(base64::ForText(""), std::string(""));
  GPS_CHECK_EQ(base64::ForText("f"), std::string("Zg=="));
  GPS_CHECK_EQ(base64::ForText("fo"), std::string("Zm8="));
  GPS_CHECK_EQ(base64::ForText("foobar"), std::string("Zm9vYmFy"));
  GPS_CHECK_EQ(base64::ForText("\xFB\xFF"), std::string("+/8="));
  GPS_CHECK_EQ(base64::ForLink("\xFB\xFF"), std::string("-_8"));
  std::string all;
  for (int i = 0; i < 256; ++i) all += static_cast<char>(i);
  GPS_CHECK(base64::FromLink(base64::ForLink(all)) == all);
  GPS_CHECK_EQ(base64::FromLink("Zm9v&more"), std::string("foo"));
  return gps::testing::Finish("base64_test");
}
