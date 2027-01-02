// reading.cc – see reading.h.
// SPDX-License-Identifier: MIT
#include "detector/reading/reading.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gps::detector {
namespace {

constexpr double kNearlyAll = 0.99, kMost = 0.9, kHalf = 0.5;
constexpr double kParts = 2;       // a part of the picture is hardly more
constexpr int kOnePerSpot = 1000;  // a model that looks at every spot of the
                                   // picture gives more things than this
constexpr double kSame = 0.45;     // how much two boxes of one thing share
constexpr double kNear = 0.25;     // of the picture, from a spot to its thing

// A tensor as things with some numbers each.
struct Table {
  Place place;
  int things = 0, numbers = 0;
};

const Tensor* Find(const Answer& answer, const std::string& name) {
  const auto it = std::ranges::find(answer, name, &Tensor::name);
  return it == answer.end() ? nullptr : &*it;
}

// The numbers of a place in one answer.
class Numbers {
 public:
  Numbers(const Answer& answer, const Place& place)
      : place_(place), tensors_{Find(answer, place.tensor)} {
    for (const Place::Next& next : place.next) {
      tensors_.push_back(Find(answer, next.tensor));
    }
  }
  bool There() const {
    return std::ranges::find(tensors_, nullptr) == tensors_.end();
  }
  float operator()(int thing, int number) const {
    std::size_t part = 0;
    while (part < place_.next.size() && thing >= place_.next[part].from) ++part;
    if (part > 0) thing -= place_.next[part - 1].from;
    return tensors_[part]->values[static_cast<std::size_t>(
        place_.first + thing * place_.thing + number * place_.number)];
  }

 private:
  const Place& place_;
  std::vector<const Tensor*> tensors_;
};

// Both ways round: things after things, or the first numbers of all, then the
// second ones.
std::vector<Table> TablesOf(const Tensor& tensor) {
  std::vector<int> dims = tensor.dims;
  std::erase(dims, 1);
  const auto size = static_cast<int>(tensor.values.size());
  if (dims.size() == 1) {
    return {{{tensor.name, 0, 1, 1}, size, 1},
            {{tensor.name, 0, size, 1}, 1, size}};
  }
  if (dims.size() != 2) return {};
  return {{{tensor.name, 0, dims[1], 1}, dims[0], dims[1]},
          {{tensor.name, 0, 1, dims[1]}, dims[1], dims[0]}};
}

Place From(Place place, int number) {
  place.first += number * place.number;
  return place;
}

int SpotsIn(Size picture, int size) {
  return (picture.width / size) * (picture.height / size);
}

int SpotsIn(Size picture) {
  int all = 0;
  for (const int size : kSpots) all += SpotsIn(picture, size);
  return all;
}

// Tables that belong together as one: as many things as there are spots of the
// first size, of the second and of the third, with the same numbers for each.
// Of several kinds with as many numbers, the first ones belong together.
std::vector<Table> Joined(const std::vector<Table>& tables, Size picture) {
  std::vector<Table> all;
  const auto at = [&](int size, int numbers, std::size_t nth) -> const Table* {
    for (const Table& t : tables) {
      if (t.things == SpotsIn(picture, size) && t.numbers == numbers &&
          t.place.thing == numbers && nth-- == 0) {
        return &t;
      }
    }
    return nullptr;
  };
  std::map<int, std::size_t> seen;  // numbers: how many such kinds so far
  for (const Table& first : tables) {
    if (at(kSpots[0], first.numbers, seen[first.numbers]) != &first) continue;
    Table whole = first;
    const std::size_t nth = seen[first.numbers]++;
    for (std::size_t s = 1; s < kSpots.size(); ++s) {
      const Table* next = at(kSpots[s], first.numbers, nth);
      if (next == nullptr) break;
      whole.place.next.push_back({next->place.tensor, whole.things});
      whole.things += next->things;
    }
    if (whole.place.next.size() + 1 == kSpots.size()) all.push_back(whole);
  }
  return all;
}

// Every way to read the shapes, the one that says most first.
std::vector<Reading> ByShape(const Answer& answer, int classes, Size picture) {
  std::vector<Table> tables;
  for (const Tensor& t : answer) {
    for (Table& table : TablesOf(t)) tables.push_back(std::move(table));
  }
  // One size alone would be a part of what it finds, and say nothing of that.
  const std::vector<Table> joined = Joined(tables, picture);
  if (!joined.empty()) tables = joined;
  std::vector<Reading> all;
  const auto add = [&](int things, const Place& box, const Place& scores,
                       std::optional<Place> any, std::optional<Place> which) {
    Reading r;
    r.things = things;
    r.classes = classes;
    r.box = box;
    r.scores = scores;
    r.any = std::move(any);
    r.which = std::move(which);
    all.push_back(r);
  };
  for (const Table& t : tables) {  // all in one
    if (t.numbers == 6) {
      add(t.things, t.place, From(t.place, 4), {}, From(t.place, 5));
    }
  }
  for (const Table& box : tables) {  // each for itself
    if (box.numbers != 4) continue;
    for (const Table& scores : tables) {
      if (scores.things != box.things ||
          scores.place.tensor == box.place.tensor) {
        continue;
      }
      for (const Table& which : tables) {
        if (scores.numbers == 1 && which.numbers == 1 &&
            which.things == box.things &&
            which.place.tensor != scores.place.tensor) {
          add(box.things, box.place, scores.place, {}, which.place);
        }
      }
      for (const Table& any : joined) {
        if (scores.numbers == classes && any.numbers == 1 &&
            any.place.tensor != scores.place.tensor) {
          add(box.things, box.place, scores.place, any.place, {});
        }
      }
      if (scores.numbers == classes) {
        add(box.things, box.place, scores.place, {}, {});
      }
    }
  }
  for (const Table& t : tables) {
    if (t.numbers == 4 + classes) {
      add(t.things, t.place, From(t.place, 4), {}, {});
    } else if (t.numbers == 5 + classes) {
      add(t.things, t.place, From(t.place, 5), From(t.place, 4), {});
    }
  }
  return all;
}

// For how many of its numbers something holds, 0 to 1; a row of zeros stands
// for nothing and is passed over.
template <class Holds>
double Share(const std::vector<Answer>& answers, const Reading& r,
             const Holds& holds) {
  double all = 0, good = 0;
  for (const Answer& answer : answers) {
    const Numbers box(answer, r.box);
    if (!box.There()) return 0;
    for (int t = 0; t < r.things; ++t) {
      const float b[] = {box(t, 0), box(t, 1), box(t, 2), box(t, 3)};
      if (b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0) continue;
      ++all;
      if (holds(answer, t, b)) ++good;
    }
  }
  return all > 0 ? good / all : 0;
}

double Sigmoid(double x) { return 1 / (1 + std::exp(-x)); }

struct Spot {
  int column = 0, row = 0, size = 0;
};

// The one that this thing tells of.
Spot SpotOf(int thing, Size picture) {
  for (const int size : kSpots) {
    const int across = picture.width / size;
    const int all = across * (picture.height / size);
    if (thing < all) return {thing % across, thing / across, size};
    thing -= all;
  }
  return {};
}

// Four numbers as a box in pixels.
Thing BoxOf(const float* b, const Reading& r, int thing, Size picture) {
  double x = b[0], y = b[1], wide = b[2], high = b[3];
  if (r.from_spot) {
    const Spot spot = SpotOf(thing, picture);
    x = (x + spot.column) * spot.size;
    y = (y + spot.row) * spot.size;
    wide = std::exp(wide) * spot.size;
    high = std::exp(high) * spot.size;
  }
  Thing t;
  t.left = r.corners ? x : x - wide / 2;
  t.top = r.corners ? y : y - high / 2;
  t.width = r.corners ? wide - x : wide;
  t.height = r.corners ? high - y : high;
  if (r.relative) {
    t.left *= picture.width;
    t.width *= picture.width;
    t.top *= picture.height;
    t.height *= picture.height;
  }
  return t;
}

// How many boxes are near the spot that tells of them, 0 to 1.
double Near(const std::vector<Answer>& answers, const Reading& r,
            Size picture) {
  return Share(answers, r, [&](const Answer&, int thing, const float* b) {
    const Thing box = BoxOf(b, r, thing, picture);
    const Spot spot = SpotOf(thing, picture);
    const double x = (spot.column + 0.5) * spot.size;
    const double y = (spot.row + 0.5) * spot.size;
    return box.width > 0 && box.height > 0 && box.width < 2 * picture.width &&
           box.height < 2 * picture.height &&
           std::abs(box.left + box.width / 2 - x) < kNear * picture.width &&
           std::abs(box.top + box.height / 2 - y) < kNear * picture.height;
  });
}

// Whether the numbers are what the shapes promised; what they mean is then
// known too.
bool Settled(const std::vector<Answer>& answers, Size picture, Reading& r) {
  if (r.which) {
    const double whole = Share(
        answers, r, [&r](const Answer& answer, int t, const float* /*box*/) {
          const Numbers which(answer, *r.which);
          const float c = which.There() ? which(t, 0) : -1;
          return c >= 0 && c < static_cast<float>(r.classes) &&
                 c == std::floor(c);
        });
    if (whole < kNearlyAll) return false;
  }
  r.corners = Share(answers, r, [](const Answer&, int, const float* b) {
                return b[2] >= b[0] && b[3] >= b[1];
              }) >= kNearlyAll;
  r.relative = Share(answers, r, [](const Answer&, int, const float* b) {
                 return std::all_of(
                     b, b + 4, [](float n) { return std::abs(n) <= kParts; });
               }) >= kNearlyAll;
  const auto in_picture = [&](const Answer&, int thing, const float* b) {
    const Thing box = BoxOf(b, r, thing, picture);
    const double x = box.left + box.width / 2, y = box.top + box.height / 2;
    return box.width > 0 && box.height > 0 && x >= -picture.width * 0.1 &&
           x <= picture.width * 1.1 && y >= -picture.height * 0.1 &&
           y <= picture.height * 1.1;
  };
  if (r.things == SpotsIn(picture) && Near(answers, r, picture) < kHalf) {
    Reading spots = r;
    spots.corners = spots.relative = false;
    spots.from_spot = true;
    if (Near(answers, spots, picture) >= kMost) r = spots;
  }
  if (Share(answers, r, in_picture) < kMost) return false;
  r.raw = Share(answers, r, [&r](const Answer& answer, int t, const float*) {
            const Numbers scores(answer, r.scores);
            const int each = r.which ? 1 : r.classes;
            for (int c = 0; scores.There() && c < each; ++c) {
              const float s = scores(t, c);
              if (s < 0 || s > 1) return false;
            }
            return true;
          }) < 1;
  r.repeated = r.things > kOnePerSpot;
  return true;
}

double Shared(const Thing& a, const Thing& b) {
  const double w =
      std::min(a.left + a.width, b.left + b.width) - std::max(a.left, b.left);
  const double h =
      std::min(a.top + a.height, b.top + b.height) - std::max(a.top, b.top);
  if (w <= 0 || h <= 0) return 0;
  return w * h / (a.width * a.height + b.width * b.height - w * h);
}

std::string ShapeOf(const Tensor& tensor) {
  std::string dims;
  for (const int d : tensor.dims) {
    dims += (dims.empty() ? "" : " × ") + std::to_string(d);
  }
  return tensor.name + " (" + dims + ")";
}

}  // namespace

std::variant<Reading, std::string> ReadingOf(const std::vector<Answer>& answers,
                                             int classes, Size picture) {
  if (answers.empty()) return "The model gave nothing";
  for (Reading& r : ByShape(answers.front(), classes, picture)) {
    if (Settled(answers, picture, r)) return r;
  }
  std::string gives;
  for (const Tensor& t : answers.front()) {
    gives += (gives.empty() ? "" : ", ") + ShapeOf(t);
  }
  return "No boxes with " + std::to_string(classes) +
         " classes can be read in what it gives: " + gives;
}

std::vector<Thing> ThingsIn(const Answer& answer, const Reading& r,
                            Size picture, double least_score) {
  // Without the last two their places are never asked.
  const Numbers box(answer, r.box), scores(answer, r.scores);
  const Numbers any(answer, r.any ? *r.any : r.scores);
  const Numbers which(answer, r.which ? *r.which : r.scores);
  std::vector<Thing> things;
  if (!box.There() || !scores.There() || !any.There() || !which.There()) {
    return things;
  }
  const auto part = [&r](double score) {
    return r.raw ? Sigmoid(score) : score;
  };
  for (int t = 0; t < r.things; ++t) {
    int best = 0;
    for (int c = 1; !r.which && c < r.classes; ++c) {
      if (scores(t, c) > scores(t, best)) best = c;
    }
    const double score = part(scores(t, best)) * (r.any ? part(any(t, 0)) : 1);
    if (score < least_score) continue;
    const float b[] = {box(t, 0), box(t, 1), box(t, 2), box(t, 3)};
    Thing thing = BoxOf(b, r, t, picture);
    thing.score = score;
    thing.of_class = r.which ? static_cast<int>(which(t, 0)) : best;
    things.push_back(thing);
  }
  std::ranges::stable_sort(things, std::ranges::greater{}, &Thing::score);
  if (!r.repeated) return things;
  std::vector<Thing> once;
  for (const Thing& t : things) {
    if (std::ranges::none_of(once, [&t](const Thing& kept) {
          return kept.of_class == t.of_class && Shared(kept, t) > kSame;
        })) {
      once.push_back(t);
    }
  }
  return once;
}

std::string InWords(const Reading& r) {
  const auto named = [](const Place& place) {
    std::string names = place.tensor;
    for (const Place::Next& next : place.next) names += ", " + next.tensor;
    return names;
  };
  std::string words = std::to_string(r.things) + " boxes in " + named(r.box);
  words += r.which ? ", each with a score and the number of its class"
                   : ", each with " + std::to_string(r.classes) +
                         (r.classes == 1 ? " score" : " scores");
  if (r.scores.tensor != r.box.tensor) words += " in " + named(r.scores);
  if (r.any) words += " and how sure it is of any thing";
  words += r.corners ? ". A box is its left, top, right and bottom, in "
                     : ". A box is its centre and its size, in ";
  words += r.from_spot  ? "squares of the picture, from the box's own square on"
           : r.relative ? "parts of the picture"
                        : "pixels";
  if (r.raw) words += "; a score still goes through the sigmoid";
  return words;
}

}  // namespace gps::detector
