// labels.cc – see labels.h.
// SPDX-License-Identifier: MIT
#include "labels/labels.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "routing/routing.h"

namespace gps::labels {
namespace {

using routing::Rect;
using routing::Way;

struct Piece {
  double left = 0;
  double right = 0;
  double y = 0;
  bool to_the_right = true;
  double Length() const { return right - left; }
};

bool Meet(const Rect& a, const Rect& b) {
  return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
         b.y < a.y + a.height;
}

// A line is thin: a little room round it.
std::vector<Rect> Round(const Way& way) {
  constexpr double kRoom = 1;
  std::vector<Rect> pieces;
  for (std::size_t i = 1; i < way.size(); ++i) {
    const auto [left, right] = std::minmax(way[i - 1].x, way[i].x);
    const auto [top, bottom] = std::minmax(way[i - 1].y, way[i].y);
    pieces.push_back({left - kRoom, top - kRoom, right - left + (2 * kRoom),
                      bottom - top + (2 * kRoom)});
  }
  return pieces;
}

std::vector<Piece> LevelOf(const Way& way) {
  std::vector<Piece> pieces;
  for (std::size_t i = 1; i < way.size(); ++i) {
    const auto& [a, b] = std::pair(way[i - 1], way[i]);
    if (a.y != b.y || a.x == b.x) continue;
    pieces.push_back({std::min(a.x, b.x), std::max(a.x, b.x), a.y, b.x > a.x});
  }
  std::ranges::stable_sort(pieces, [](const Piece& a, const Piece& b) {
    return a.Length() > b.Length();
  });
  return pieces;
}

// Over its middle; then where it arrives, then where it begins.
std::vector<Rect> PlacesOver(const Piece& piece, const Size& size,
                             double above) {
  constexpr double kFromEnd = 8;  // of the box or the corner there
  const double y = piece.y - above - size.height;
  const auto at = [&](double x) { return Rect{x, y, size.width, size.height}; };
  std::vector<Rect> places{at((piece.left + piece.right - size.width) / 2)};
  if (piece.Length() < size.width + (2 * kFromEnd)) return places;
  const double left = piece.left + kFromEnd;
  const double right = piece.right - kFromEnd - size.width;
  places.push_back(at(piece.to_the_right ? right : left));
  places.push_back(at(piece.to_the_right ? left : right));
  return places;
}

}  // namespace

std::vector<std::optional<Label>> Place(const std::vector<Rect>& boxes,
                                        const std::vector<Way>& ways,
                                        const std::vector<Words>& words,
                                        double above) {
  std::vector<Rect> taken = boxes;
  for (const Way& way : ways) {
    for (const Rect& piece : Round(way)) taken.push_back(piece);
  }
  const auto free = [&taken](const Rect& at) {
    return std::ranges::none_of(
        taken, [&at](const Rect& other) { return Meet(at, other); });
  };
  const auto place = [&](const Words& w) -> std::optional<Label> {
    const std::vector<Piece> pieces = LevelOf(ways[w.way]);
    for (std::size_t size = 0; size < w.sizes.size(); ++size) {
      for (const Piece& piece : pieces) {
        for (const Rect& at : PlacesOver(piece, w.sizes[size], above)) {
          if (free(at)) return Label{at, size};
        }
      }
    }
    return std::nullopt;
  };
  std::vector<std::optional<Label>> labels;
  for (const Words& w : words) {
    labels.push_back(place(w));
    if (labels.back()) taken.push_back(labels.back()->at);
  }
  return labels;
}

}  // namespace gps::labels
