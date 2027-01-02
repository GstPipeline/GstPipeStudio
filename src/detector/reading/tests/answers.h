// answers.h – what detectors of several shapes would give for one picture of
// 640 × 480: always a dog at 100, 50 and a car at 300, 200.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_READING_TESTS_ANSWERS_H_
#define GPS_DETECTOR_READING_TESTS_ANSWERS_H_

#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "detector/reading/reading.h"

namespace gps::detector::testing {

inline constexpr Size kPicture{640, 480};
inline constexpr int kClasses = 3;  // 0 person, 1 car, 2 dog
struct Seen {
  int of_class;
  float score, left, top, width, height;
};
inline const std::vector<Seen>& Things() {
  static const std::vector<Seen> kThings{{2, 0.9F, 100, 50, 60, 80},
                                         {1, 0.7F, 300, 200, 120, 40},
                                         {0, 0.02F, 10, 10, 20, 20},
                                         {1, 0.01F, 400, 300, 50, 50},
                                         {2, 0.03F, 200, 400, 30, 30}};
  return kThings;
}

inline float Logit(float p) { return std::log(p / (1 - p)); }

// As most give it: the centre and the size, then a score for each class; the
// first numbers of all things, then the second ones. things: that many, made
// of the same ones over and over.
inline Answer NumbersFirst(int things) {
  const auto n = static_cast<std::size_t>(things);
  Tensor t{"output0", {4 + kClasses, things}, {}};
  t.values.assign((4 + kClasses) * n, 0.001F);
  for (std::size_t i = 0; i < n; ++i) {
    const Seen& s = Things()[i % Things().size()];
    t.values[i] = s.left + s.width / 2;
    t.values[n + i] = s.top + s.height / 2;
    t.values[2 * n + i] = s.width;
    t.values[3 * n + i] = s.height;
    t.values[(4 + static_cast<std::size_t>(s.of_class)) * n + i] = s.score;
  }
  return {t};
}

// Left, top, right, bottom, the score and the number of the class.
inline Answer OnceEach() {
  Tensor t{"boxes", {static_cast<int>(Things().size()), 6}, {}};
  for (const Seen& s : Things()) {
    t.values.insert(t.values.end(),
                    {s.left, s.top, s.left + s.width, s.top + s.height, s.score,
                     static_cast<float>(s.of_class)});
  }
  return {t};
}

// Boxes as parts of the picture, and scores that still need the sigmoid.
inline Answer TwoTables() {
  const int n = static_cast<int>(Things().size());
  Tensor scores{"logits", {n, kClasses}, {}}, boxes{"where", {n, 4}, {}};
  for (const Seen& s : Things()) {
    boxes.values.insert(boxes.values.end(), {(s.left + s.width / 2) / 640,
                                             (s.top + s.height / 2) / 480,
                                             s.width / 640, s.height / 480});
    for (int c = 0; c < kClasses; ++c) {
      scores.values.push_back(Logit(c == s.of_class ? s.score : 0.001F));
    }
  }
  return {scores, boxes};
}

// Each in a table of its own.
inline Answer ThreeTables() {
  const int n = static_cast<int>(Things().size());
  Tensor boxes{"boxes", {n, 4}, {}}, scores{"scores", {n}, {}},
      labels{"labels", {n}, {}};
  for (const Seen& s : Things()) {
    boxes.values.insert(boxes.values.end(),
                        {s.left, s.top, s.left + s.width, s.top + s.height});
    scores.values.push_back(s.score);
    labels.values.push_back(static_cast<float>(s.of_class));
  }
  return {labels, boxes, scores};
}

// How sure it is that there is a thing, then of which class.
inline Answer ThingThenClass() {
  Tensor t{"out", {static_cast<int>(Things().size()), 5 + kClasses}, {}};
  for (const Seen& s : Things()) {
    t.values.insert(t.values.end(), {s.left + s.width / 2, s.top + s.height / 2,
                                     s.width, s.height, s.score / 0.95F});
    for (int c = 0; c < kClasses; ++c) {
      t.values.push_back(c == s.of_class ? 0.95F : 0.01F);
    }
  }
  return {t};
}

// As it leaves a model that looks at every spot of the picture, when nobody
// counted it into pixels: a thing for each square of 8, 16 and 32, told from
// the square's corner; then as above. Our two things are where they are.
inline Answer FromSpots() {
  Tensor t{"output", {0, 5 + kClasses}, {}};
  for (const int size : kSpots) {
    for (int at = 0; at < (640 / size) * (480 / size); ++at) {
      const int column = at % (640 / size), row = at / (640 / size);
      const float some = static_cast<float>(t.dims[0]++ % 10) / 10;
      std::vector<float> numbers{some, 1 - some, 2 * some - 0.5F, some, 0.001F};
      numbers.resize(5 + kClasses, 0.3F);
      for (std::size_t i = 0; size == 16 && i < 2; ++i) {
        const Seen& s = Things()[i];
        const float x = (s.left + s.width / 2) / 16;
        const float y = (s.top + s.height / 2) / 16;
        if (static_cast<int>(x) != column || static_cast<int>(y) != row) {
          continue;
        }
        numbers = {x - static_cast<float>(column), y - static_cast<float>(row),
                   std::log(s.width / 16), std::log(s.height / 16),
                   s.score / 0.95F};
        numbers.resize(5 + kClasses, 0.01F);
        numbers[5 + static_cast<std::size_t>(s.of_class)] = 0.95F;
      }
      t.values.insert(t.values.end(), numbers.begin(), numbers.end());
    }
  }
  return {t};
}

// The same, but each size of square in outputs of its own, and the kinds of
// numbers apart: twelve in all, with some points that are no boxes.
inline Answer SizesApart() {
  const Tensor whole = FromSpots().front();
  constexpr int kAll = 5 + kClasses;
  Answer answer;
  struct Kind {
    const char* name;
    int first, numbers;
  };
  for (const auto& [name, first, numbers] :
       {Kind{"cls_", 5, kClasses}, Kind{"obj_", 4, 1}, Kind{"bbox_", 0, 4},
        Kind{"kps_", 0, 2}}) {
    std::size_t at = 0;
    for (const int size : kSpots) {
      const int things = (640 / size) * (480 / size);
      Tensor t{name + std::to_string(size), {things, numbers}, {}};
      for (int i = 0; i < things; ++i, at += kAll) {
        for (int n = first; n < first + numbers; ++n) {
          t.values.push_back(whole.values[at + static_cast<std::size_t>(n)]);
        }
      }
      answer.push_back(t);
    }
  }
  return answer;
}

}  // namespace gps::detector::testing

#endif  // GPS_DETECTOR_READING_TESTS_ANSWERS_H_
