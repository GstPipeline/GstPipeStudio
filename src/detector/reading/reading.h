// reading.h – where the boxes stand among the numbers a detector gives.
// Secret: how that is found: from the shapes of what it gives, the number of
// its classes and the numbers themselves, never from the name of a model.
// Every detector gives some number of things, each with four numbers for its
// box and how sure it is of a class; they differ in where these stand, and in
// what the four numbers mean, for which one rule helps: a model that looks at
// every spot of the picture tells of each what is near it. Some give the spots
// of each size in outputs of their own.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_READING_READING_H_
#define GPS_DETECTOR_READING_READING_H_

#include <array>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace gps::detector {

struct Tensor {  // one output, for one picture
  std::string name;
  std::vector<int> dims;  // without the batch
  std::vector<float> values;
};
using Answer = std::vector<Tensor>;  // all it gives for one picture

struct Place {   // number n of thing t: values[first + t * thing + n * number]
  struct Next {  // the things from this one on are in another output, where
                 // they are counted from 0 again
    std::string tensor;
    int from = 0;
    bool operator==(const Next&) const = default;
  };
  std::string tensor;
  int first = 0, thing = 1, number = 1;
  std::vector<Next> next{};
  bool operator==(const Place&) const = default;
};

// Such a model goes through the picture once for each of these, in squares of
// so many pixels, row by row; a thing for each.
inline constexpr std::array kSpots{8, 16, 32};

struct Reading {
  int things = 0, classes = 0;
  Place box, scores;             // one score a class, or with which only one
  std::optional<Place> any{};    // how sure it is that there is a thing at all:
                                 // a score counts times this
  std::optional<Place> which{};  // the number of its class
  bool corners = false;    // left, top, right, bottom; else centre and size
  bool relative = false;   // parts of the picture's size; else its pixels
  bool from_spot = false;  // counted in squares: the centre from the corner of
                           // the thing's own, and the logarithm of the size
  bool raw = false;  // scores of any size: the sigmoid makes 0 to 1 of them
  bool repeated = false;  // one thing is given many times over
  bool operator==(const Reading&) const = default;
};

struct Size {
  int width = 0, height = 0;
};
struct Thing {  // left, top, width, height: pixels of the model's picture
  int of_class = 0;
  double score = 0, left = 0, top = 0, width = 0, height = 0;
};

// answers: what it gave for some pictures, one is enough. The string says what
// it gives and why no boxes can be read there.
std::variant<Reading, std::string> ReadingOf(const std::vector<Answer>& answers,
                                             int classes, Size picture);
// What it found, the surest first, each thing once.
std::vector<Thing> ThingsIn(const Answer& answer, const Reading& reading,
                            Size picture, double least_score);
// "8400 boxes with 80 scores each in output0: centre and size, in pixels".
std::string InWords(const Reading& reading);

}  // namespace gps::detector

#endif  // GPS_DETECTOR_READING_READING_H_
