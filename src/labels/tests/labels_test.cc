// labels_test.cc – labels: over the middle, beside what is there, shorter, or
// nowhere.
// SPDX-License-Identifier: MIT
#include "labels/labels.h"

#include <cstdio>
#include <vector>

#include "routing/routing.h"
#include "testing/check.h"

using gps::labels::Place;
using gps::routing::Rect;
using gps::routing::Way;

int main() {
  constexpr double kAbove = 5;
  const Way straight = {{100, 50}, {300, 50}};

  std::puts("-- over the middle of its line");
  auto at = Place({}, {straight}, {{0, {{60, 20}}}}, kAbove);
  GPS_CHECK(at.size() == 1 && at[0] && at[0]->at.x == 170 &&
            at[0]->at.y == 25 && at[0]->size == 0);

  std::puts("-- another link goes through there: at the end, beside its own");
  const Way through = {{0, 0}, {200, 0}, {200, 200}, {400, 200}};
  at = Place({}, {straight, through}, {{0, {{60, 20}}}}, kAbove);
  GPS_CHECK(at[0] && at[0]->at.x == 232 && at[0]->at.y == 25);

  std::puts("-- two links one below the other: each has its own, or a shorter");
  const Way below = {{100, 70}, {300, 70}};
  at = Place({}, {straight, below},
             {{0, {{60, 26}}}, {1, {{60, 26}, {60, 13}}}}, kAbove);
  GPS_CHECK(at[0] && at[0]->size == 0 && at[1] && at[1]->size == 1 &&
            at[1]->at.y == 52);

  std::puts("-- no room between two boxes: nowhere");
  const std::vector<Rect> boxes = {{0, 0, 100, 100}, {130, 0, 100, 100}};
  at = Place(boxes, {{{100, 50}, {130, 50}}}, {{0, {{60, 20}}}}, kAbove);
  GPS_CHECK(at.size() == 1 && !at[0]);
  GPS_CHECK(!Place({}, {{}}, {{0, {{60, 20}}}}, kAbove)[0]);  // no way
  return gps::testing::Finish("labels_test");
}
