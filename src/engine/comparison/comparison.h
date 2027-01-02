// comparison.h – puts the pictures of one inspection side by side.
// Secret: which of them belong together when a branch lags or loses a frame:
// the same number is the same frame; without one, or from another camera, the
// nearest in time within half a frame, which proves nothing. A picture that
// never came is never stood in for.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_COMPARISON_COMPARISON_H_
#define GPS_ENGINE_COMPARISON_COMPARISON_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "engine/api/api.h"

namespace gps::engine {

struct Comparison {
  std::uint64_t pts = 0;             // of the one that came first
  std::vector<std::uint64_t> marks;  // of each view; 0: not known
  std::vector<std::string> images;   // of each view; "": none came
  bool ambiguous = false;            // one view gave the same frame twice

  bool Complete() const;  // every view has a picture
  bool Matched() const;   // and they are certainly the same frame
  Comparison Pair(std::size_t left, std::size_t right) const;
};

class Comparisons {  // one for each run
 public:
  explicit Comparisons(std::size_t views) : views_(views) {}
  // The row that this picture made Matched(), valid until the next call;
  // nullptr: none.
  const Comparison* Add(const Preview& picture);
  const std::deque<Comparison>& rows() const { return rows_; }  // the last few

 private:
  Comparison* RowFor(const Preview& picture);

  std::size_t views_;
  std::deque<Comparison> rows_;
};

}  // namespace gps::engine

#endif  // GPS_ENGINE_COMPARISON_COMPARISON_H_
