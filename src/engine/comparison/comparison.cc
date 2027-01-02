// comparison.cc – see comparison.h.
// SPDX-License-Identifier: MIT
#include "engine/comparison/comparison.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "engine/api/api.h"

namespace gps::engine {
namespace {

// A branch with a model in it may be a second of video behind the others.
constexpr std::size_t kMostRows = 64;
// Cameras of one pipeline are never in step: half a frame of 30 a second.
constexpr std::uint64_t kNearNs = 17'000'000;

}  // namespace

bool Comparison::Complete() const {
  return std::none_of(images.begin(), images.end(),
                      [](const std::string& i) { return i.empty(); });
}

bool Comparison::Matched() const {
  return !ambiguous && Complete() && !marks.empty() && marks.front() != 0 &&
         std::all_of(marks.begin(), marks.end(),
                     [&](std::uint64_t mark) { return mark == marks.front(); });
}

Comparison Comparison::Pair(std::size_t left, std::size_t right) const {
  return {pts,
          {marks[left], marks[right]},
          {images[left], images[right]},
          ambiguous};
}

Comparison* Comparisons::RowFor(const Preview& picture) {
  Comparison* likely = nullptr;
  std::uint64_t nearest = kNearNs;
  for (auto row = rows_.rbegin(); row != rows_.rend(); ++row) {
    const std::uint64_t apart =
        std::max(row->pts, picture.pts) - std::min(row->pts, picture.pts);
    if (apart > kNearNs) continue;
    if (picture.marker != 0 && apart == 0 &&
        std::count(row->marks.begin(), row->marks.end(), picture.marker) > 0) {
      return &*row;
    }
    if (row->images[picture.view].empty() && (!likely || apart < nearest)) {
      likely = &*row;
      nearest = apart;
    }
  }
  if (likely) return likely;
  rows_.push_back({picture.pts, std::vector<std::uint64_t>(views_),
                   std::vector<std::string>(views_)});
  if (rows_.size() > kMostRows) rows_.pop_front();
  return &rows_.back();
}

const Comparison* Comparisons::Add(const Preview& picture) {
  if (picture.view < 0 || static_cast<std::size_t>(picture.view) >= views_ ||
      picture.encoded.empty()) {
    return nullptr;
  }
  Comparison* row = RowFor(picture);
  if (!row->images[picture.view].empty()) {
    row->ambiguous = true;
    return nullptr;
  }
  row->images[picture.view] = picture.encoded;
  row->marks[picture.view] = picture.marker;
  return row->Matched() ? row : nullptr;
}

}  // namespace gps::engine
