// found.cc – see found.h.
// SPDX-License-Identifier: MIT
#include "doc/found/found.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "doc/trend/trend.h"
#include "model/meter/meter.h"

namespace gps::doc {
namespace {

constexpr std::size_t kToldOneByOne = 4;

using Counts = std::map<std::string, std::int64_t>;

std::string Written(const Counts& counts) {
  std::string out;
  for (const auto& [label, count] : counts) {
    if (count == 0) continue;
    out += (out.empty() ? "" : ", ") + std::to_string(count) + " × " + label;
  }
  return out.empty() ? "nothing now" : out;
}

}  // namespace

std::string Together(const std::vector<model::Tally>& found) {
  Counts all;
  for (const model::Tally& t : found) all[t.label] += t.count;
  return all.empty() ? "" : Written(all);
}

std::string ByCamera(const std::vector<model::Tally>& found) {
  std::map<std::int64_t, Counts> cameras;
  for (const model::Tally& t : found) cameras[t.camera][t.label] += t.count;
  if (cameras.size() < 2) return Together(found);
  if (cameras.size() > kToldOneByOne) {
    return Together(found) + " on " + std::to_string(cameras.size()) +
           " cameras";
  }
  std::string out;
  for (const auto& [camera, counts] : cameras) {
    out += (out.empty() ? "" : "; ") + Written(counts) + " on camera " +
           std::to_string(camera);
  }
  return out;
}

std::string FoundNow(const Trend& trend) {
  std::string out;
  for (const Row& row : trend.rows()) {
    if (row.found.empty()) continue;
    out += (out.empty() ? "" : "\n") + row.element + " finds " +
           ByCamera(row.found);
  }
  return out;
}

}  // namespace gps::doc
