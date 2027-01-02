// comparison_test.cc – views that lag, lose a frame or repeat one, and a
// picture that got a new number on its way.
// SPDX-License-Identifier: MIT
#include "engine/comparison/comparison.h"

#include <cstdint>

#include "testing/check.h"

int main() {
  constexpr std::uint64_t kFrame = 33'000'000;
  gps::engine::Comparisons frames(2);
  // Two frames at one time (a stream that began again): the number tells.
  frames.Add({0, 0, 7, "left"});
  frames.Add({0, 0, 8, "next"});
  GPS_CHECK(frames.Add({1, 0, 7, "right"}) == &frames.rows().front());
  GPS_CHECK(frames.rows().front().Matched());
  GPS_CHECK(!frames.rows().back().Complete());
  GPS_CHECK(frames.rows().back().images[1].empty());

  // Without a number, or with a new one: together, but not certain.
  frames.Add({0, 3 * kFrame, 0, "a"});
  GPS_CHECK(!frames.Add({1, 3 * kFrame, 0, "b"}));
  GPS_CHECK(frames.rows().back().Complete());
  GPS_CHECK(!frames.rows().back().Matched());
  frames.Add({0, 5 * kFrame, 20, "camera"});
  GPS_CHECK(!frames.Add({1, 5 * kFrame, 21, "mixed"}));
  GPS_CHECK(frames.rows().back().Complete());
  GPS_CHECK(!frames.rows().back().Matched());

  // The same frame twice: which one is meant is not known.
  frames.Add({0, 7 * kFrame, 9, "one"});
  frames.Add({0, 7 * kFrame, 9, "repeated"});
  GPS_CHECK(!frames.Add({1, 7 * kFrame, 9, "other"}));
  GPS_CHECK(!frames.rows().back().Matched());

  // Two cameras are a little apart; the nearest in time goes with it.
  gps::engine::Comparisons cameras(2);
  cameras.Add({0, kFrame, 1, "first"});
  cameras.Add({0, 2 * kFrame, 3, "second"});
  cameras.Add({1, 2 * kFrame + 5'000'000, 4, "second too"});
  GPS_CHECK_EQ(cameras.rows().size(), 2U);
  GPS_CHECK(!cameras.rows().front().Complete());
  GPS_CHECK(cameras.rows().back().Complete());
  GPS_CHECK(!cameras.rows().back().Matched());

  // Only the last ones are kept, enough for a view that lags by a second.
  for (std::uint64_t i = 10; i < 90; ++i) {
    frames.Add({0, i * kFrame, i, "new"});
  }
  GPS_CHECK_EQ(frames.rows().size(), 64U);
  GPS_CHECK(frames.Add({1, 62 * kFrame, 62, "delayed by 27 frames"}));

  // Of three, two may be the same frame though the third is not known to be.
  gps::engine::Comparisons three(3);
  three.Add({0, 1, 5, "a"});
  three.Add({1, 1, 6, "mixed"});
  three.Add({2, 1, 5, "c"});
  GPS_CHECK_EQ(three.rows().size(), 1U);
  GPS_CHECK(!three.rows().back().Matched());
  GPS_CHECK(three.rows().back().Pair(0, 2).Matched());
  GPS_CHECK(!three.rows().back().Pair(0, 1).Matched());
  return gps::testing::Finish("comparison_test");
}
