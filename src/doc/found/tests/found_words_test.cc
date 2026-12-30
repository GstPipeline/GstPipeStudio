// found_words_test.cc – what models see, as it is told.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>
#include <vector>

#include "doc/found/found.h"
#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "model/meter/meter.h"
#include "testing/check.h"

using gps::doc::ByCamera;
using gps::doc::FoundNow;
using gps::doc::Together;
using gps::model::Tally;

int main() {
  std::puts("-- one camera has no number");
  GPS_CHECK_EQ(Together({}), std::string());
  GPS_CHECK_EQ(ByCamera({{0, "bag", 0}, {0, "person", 3}}),
               std::string("3 × person"));
  GPS_CHECK_EQ(ByCamera({{0, "person", 0}}), std::string("nothing now"));
  GPS_CHECK_EQ(Together({{0, "", 0}}), std::string("nothing now"));

  std::puts("-- several, one by one and together");
  const std::vector<Tally> two{
      {0, "bag", 1}, {0, "person", 3}, {4, "person", 0}};
  GPS_CHECK_EQ(ByCamera(two),
               std::string("1 × bag, 3 × person on camera 0; nothing now on "
                           "camera 4"));
  GPS_CHECK_EQ(Together(two), std::string("1 × bag, 3 × person"));

  std::puts("-- many: only the sum");
  std::vector<Tally> many;
  for (int camera = 0; camera < 16; ++camera) {
    many.push_back({camera, "car", 2});
  }
  GPS_CHECK_EQ(ByCamera(many), std::string("32 × car on 16 cameras"));

  std::puts("-- a line for each element that finds something");
  gps::engine::ElementMetrics cam, model, second;
  cam.element = "cam";
  model.element = "detector";
  model.found = {{0, "person", 3}};
  second.element = "plates";
  second.found = {{0, "plate", 0}};
  gps::doc::Trend trend;
  trend.Add({500, {cam, model, second}});
  GPS_CHECK_EQ(FoundNow(trend), std::string("detector finds 3 × person\n"
                                            "plates finds nothing now"));
  return gps::testing::Finish("found_words_test");
}
