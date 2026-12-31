// metadata.h – what elements write beside a picture, for those that read it.
// Secret: which of DeepStream's elements write and which read what: that the
// pictures came in a batch, what a model found in them, who is who from one to
// the next; and who cannot take a picture that has any of it. One that is
// neither known here nor GStreamer's own may write any of it.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_METADATA_METADATA_H_
#define GPS_ENGINE_METADATA_METADATA_H_

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::engine {

enum class Mark { kBatch, kFound, kFollowed };

// What an element reads because of how it is set, besides what its kind does.
struct Reading {
  std::string element;
  Mark mark = Mark::kFound;
  std::string verb, what;  // "counts" "who crosses a line"
};

// The elements that read what none before them writes. GStreamer sees nothing
// of it: DeepStream plays, and finds, follows or draws nothing without a word;
// without a batch it stops, which is an error here, or ends the whole program.
// Told once a way, at the first that misses it. strangers: the factories of the
// plan that are not GStreamer's own; behind one that is not known, nothing is
// told. (Measured with 6.4.)
std::vector<Diagnostic> Unwritten(const model::Plan& plan,
                                  const std::vector<Reading>& as_set = {},
                                  const std::set<std::string>& strangers = {});

// Whether something of DeepStream's is beside the pictures this element gives:
// it stays on them to the end, on the graphics card or not.
bool IsMarked(const model::Plan& plan, const std::string& element);

// Why this element crashed, when that is what upset it, with what does its work
// instead; nullopt: not that is known.
std::optional<Diagnostic> WhyItCrashed(const model::Plan& plan,
                                       const std::string& element);

// Behind which elements everything the models find is on the picture: the last
// one of each way that finds or follows. Empty: there is no model.
std::vector<std::string> FoundBehind(const model::Plan& plan);

}  // namespace gps::engine

#endif  // GPS_ENGINE_METADATA_METADATA_H_
