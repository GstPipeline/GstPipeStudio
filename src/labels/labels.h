// labels.h – where the words of a link stand.
// Secret: which of the places above its line is taken: the longest level piece
// first, its middle, then its ends; one where they lie over nothing, so that
// they are read with their own link and no other.
// SPDX-License-Identifier: MIT
#ifndef GPS_LABELS_LABELS_H_
#define GPS_LABELS_LABELS_H_

#include <cstddef>
#include <optional>
#include <vector>

#include "routing/routing.h"

namespace gps::labels {

struct Size {
  double width = 0;
  double height = 0;
};
struct Words {
  std::size_t way = 0;      // the number of its link's
  std::vector<Size> sizes;  // all of them, then shorter ones that would do
};
struct Label {
  routing::Rect at;
  std::size_t size = 0;  // which of the sizes it is
};

// Where each of the words stands, in their order; nullopt: there is no room.
// above: how far over the line their foot is.
std::vector<std::optional<Label>> Place(const std::vector<routing::Rect>& boxes,
                                        const std::vector<routing::Way>& ways,
                                        const std::vector<Words>& words,
                                        double above);

}  // namespace gps::labels

#endif  // GPS_LABELS_LABELS_H_
