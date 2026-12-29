// fingerprint_test.cc – the texts are those that files users have hold.
// SPDX-License-Identifier: MIT
#include "fingerprint/fingerprint.h"

#include <string>

#include "testing/check.h"

int main() {
  // FNV-1a's published values.
  GPS_CHECK_EQ(gps::fingerprint::Of(""), std::string("cbf29ce484222325"));
  GPS_CHECK_EQ(gps::fingerprint::Of("a"), std::string("af63dc4c8601ec8c"));
  GPS_CHECK_EQ(gps::fingerprint::Of("foobar"), std::string("85944171f73967e8"));

  gps::fingerprint::Hash in_parts;
  in_parts.Add("foo");
  in_parts.Add("bar");
  GPS_CHECK_EQ(in_parts.text(), gps::fingerprint::Of("foobar"));
  return gps::testing::Finish("fingerprint_test");
}
