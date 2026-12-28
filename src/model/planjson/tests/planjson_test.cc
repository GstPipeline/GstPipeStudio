// planjson_test.cc – Plan JSON round-trips through model.planjson.
// SPDX-License-Identifier: MIT
#include "model/planjson/planjson.h"

#include <cstdio>
#include <optional>
#include <string>

#include "model/plan/plan.h"
#include "testing/check.h"

int main() {
  using gps::model::Plan;
  std::puts("-- round trip: elements, links with request/caps/props, params");
  Plan plan;
  plan.elements = {
      {"cam", "videotestsrc", {{"is-live", "true"}}, {}},
      {"t", "tee", {}, {{"src_%u", 1}}},
      {"out", "fakesink", {{"sync", "false"}}, {}},
  };
  plan.links = {
      {{"cam", "src", -1}, {"t", "sink"}, "video/x-raw,format=NV12", {}},
      {{"t", "src_%u", 0}, {"out", "sink"}, "", {{"qos", "false"}}},
  };
  plan.params = {{"live", "cam", "is-live"}};

  const std::string text = gps::model::ToJson(plan);
  const std::optional<Plan> back = gps::model::PlanOf(text);
  GPS_CHECK(back.has_value());
  if (back) GPS_CHECK(*back == plan);

  std::puts("-- invalid JSON or non-object returns nullopt");
  GPS_CHECK(!gps::model::PlanOf("{").has_value());
  GPS_CHECK(!gps::model::PlanOf("[]").has_value());
  return gps::testing::Finish("planjson_test");
}
