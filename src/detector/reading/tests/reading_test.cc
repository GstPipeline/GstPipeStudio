// reading_test.cc – detector.reading: the shapes detectors have, each with the
// same two things in it; what is no detector's answer.
// SPDX-License-Identifier: MIT
#include "detector/reading/reading.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

#include "detector/reading/tests/answers.h"
#include "testing/check.h"

namespace {

using gps::detector::Answer;
using gps::detector::InWords;
using gps::detector::Place;
using gps::detector::Reading;
using gps::detector::ReadingOf;
using gps::detector::Tensor;
using gps::detector::Thing;
using gps::detector::ThingsIn;
using namespace gps::detector::testing;  // NOLINT(google-build-using-namespace)

bool Near(double a, double b) { return std::abs(a - b) < 0.01; }

// The dog and the car, where they are, and nothing else.
bool FindsBoth(const Answer& answer, const Reading& reading) {
  const std::vector<Thing> found = ThingsIn(answer, reading, kPicture, 0.25);
  if (found.size() != 2) return false;
  for (std::size_t i = 0; i < 2; ++i) {
    const Seen& s = Things()[i];
    const Thing& t = found[i];
    if (t.of_class != s.of_class || !Near(t.score, s.score) ||
        !Near(t.left, s.left) || !Near(t.top, s.top) ||
        !Near(t.width, s.width) || !Near(t.height, s.height)) {
      return false;
    }
  }
  return true;
}

std::string Why(const Answer& answer, int classes) {
  const auto r = ReadingOf({answer}, classes, kPicture);
  const auto* why = std::get_if<std::string>(&r);
  return why ? *why : "read: " + InWords(std::get<Reading>(r));
}

}  // namespace

int main() {
  const auto read = [](const Answer& answer) {
    const auto r = ReadingOf({answer}, kClasses, kPicture);
    const auto* found = std::get_if<Reading>(&r);
    GPS_CHECK(found != nullptr);
    return found ? *found : Reading{};
  };

  {  // the numbers of one thing lie far apart
    const Answer answer = NumbersFirst(5);
    const Reading r = read(answer);
    GPS_CHECK((r.box == Place{"output0", 0, 1, 5}));
    GPS_CHECK((r.scores == Place{"output0", 20, 1, 5}));
    GPS_CHECK(!r.corners && !r.relative && !r.raw && !r.repeated && !r.which);
    GPS_CHECK(FindsBoth(answer, r));
    GPS_CHECK_EQ(InWords(r),
                 std::string("5 boxes in output0, each with 3 scores. A box is "
                             "its centre and its size, in pixels"));
  }
  {  // a model that looks everywhere says one thing many times over
    const Answer answer = NumbersFirst(8400);
    const Reading r = read(answer);
    GPS_CHECK(r.repeated && r.things == 8400);
    GPS_CHECK(FindsBoth(answer, r));
  }
  {
    const Answer answer = OnceEach();
    const Reading r = read(answer);
    GPS_CHECK(r.corners && !r.relative && !r.raw);
    GPS_CHECK((r.which == Place{"boxes", 5, 6, 1}));
    GPS_CHECK(FindsBoth(answer, r));
  }
  {  // 4 + 2 numbers: two classes, or a score and the number of the class
    Answer answer = OnceEach();
    GPS_CHECK(Why(answer, 3).find("the number of its class") !=
              std::string::npos);
    for (std::size_t i = 5; i < answer[0].values.size(); i += 6) {
      answer[0].values[i] = 0.3F;
    }
    GPS_CHECK(Why(answer, 2).find("each with 2 scores") != std::string::npos);
  }
  {  // rows of zeros stand for nothing
    Answer answer = OnceEach();
    answer[0].dims[0] = 300;
    answer[0].values.resize(300UL * 6);
    const Reading r = read(answer);
    GPS_CHECK(r.corners && FindsBoth(answer, r));
  }
  {
    const Answer answer = TwoTables();
    const Reading r = read(answer);
    GPS_CHECK(!r.corners && r.relative && r.raw);
    GPS_CHECK(r.box.tensor == "where" && r.scores.tensor == "logits");
    GPS_CHECK(FindsBoth(answer, r));
  }
  {
    const Answer answer = ThreeTables();
    const Reading r = read(answer);
    GPS_CHECK(r.corners && r.which && r.which->tensor == "labels" &&
              r.scores.tensor == "scores");
    GPS_CHECK(FindsBoth(answer, r));
  }
  {
    const Answer answer = ThingThenClass();
    const Reading r = read(answer);
    GPS_CHECK((r.any == Place{"out", 4, 8, 1}));
    GPS_CHECK(FindsBoth(answer, r));
  }
  {  // boxes that are far from where the model looked are told from there
    const Answer answer = FromSpots();
    const Reading r = read(answer);
    GPS_CHECK(r.from_spot && r.any && r.repeated && !r.relative && !r.corners);
    GPS_CHECK(FindsBoth(answer, r));
    GPS_CHECK_EQ(InWords(r),
                 std::string("6300 boxes in output, each with 3 scores and how "
                             "sure it is of any thing. A box is its centre and "
                             "its size, in squares of the picture, from the "
                             "box's own square on"));
  }
  {  // an output for each size: all of them are read, never one alone
    Answer answer = SizesApart();
    const Reading r = read(answer);
    GPS_CHECK(r.things == 6300 && r.from_spot && r.any && !r.which);
    GPS_CHECK(r.box.next ==
              (std::vector<Place::Next>{{"bbox_16", 4800}, {"bbox_32", 6000}}));
    GPS_CHECK(FindsBoth(answer, r));
    GPS_CHECK(InWords(r).starts_with(
        "6300 boxes in bbox_8, bbox_16, bbox_32, each with 3 scores in cls_8, "
        "cls_16, cls_32 and how sure it is of any thing."));
    std::ranges::reverse(answer);  // in whatever order they come
    GPS_CHECK(FindsBoth(answer, read(answer)));

    for (Tensor& t : answer) {  // of dogs alone: two numbers, each by itself
      if (!t.name.starts_with("cls_")) continue;
      for (std::size_t i = 0; i < t.values.size() / kClasses; ++i) {
        t.values[i] = t.values[(i * kClasses) + 2];
      }
      t.values.resize(t.values.size() / kClasses);
      t.dims[1] = 1;
    }
    const auto dogs = ReadingOf({answer}, 1, kPicture);
    GPS_CHECK(std::holds_alternative<Reading>(dogs));
    const std::vector<Thing> found =
        ThingsIn(answer, std::get<Reading>(dogs), kPicture, 0.25);
    GPS_CHECK(found.size() == 1 && Near(found[0].left, Things()[0].left) &&
              Near(found[0].score, Things()[0].score));
  }
  for (const bool relative : {false, true}) {  // as many, but near their spots
    Answer answer = FromSpots();
    std::vector<float>& v = answer[0].values;
    for (int i = 0; i < answer[0].dims[0]; ++i) {
      const int size = i < 4800 ? 8 : i < 6000 ? 16 : 32;
      const int at = i < 4800 ? i : i < 6000 ? i - 4800 : i - 6000;
      const auto pixels = [size](int n) {
        return (static_cast<float>(n) + 0.5F) * static_cast<float>(size);
      };
      float* const b = &v[static_cast<std::size_t>(i) * (5 + kClasses)];
      b[0] = pixels(at % (640 / size)) / (relative ? 640.0F : 1.0F);
      b[1] = pixels(at / (640 / size)) / (relative ? 480.0F : 1.0F);
      b[2] = b[3] = relative ? 0.1F : 50.0F;
    }
    const Reading r = read(answer);
    GPS_CHECK(!r.from_spot && r.relative == relative);
  }

  GPS_CHECK_EQ(Why({{"embedding", {1, 512}, std::vector<float>(512)}}, 3),
               std::string("No boxes with 3 classes can be read in what it "
                           "gives: embedding (1 × 512)"));
  // Four numbers that are no box in the picture.
  Answer far = OnceEach();
  for (float& v : far[0].values) v += 5000;
  GPS_CHECK(Why(far, 3).rfind("No boxes", 0) == 0);
  GPS_CHECK(std::holds_alternative<std::string>(ReadingOf({}, 3, kPicture)));
  return gps::testing::Finish("reading_test");
}
