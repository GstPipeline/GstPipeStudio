// pace.cc – see pace.h.
// SPDX-License-Identifier: MIT
#include "doc/pace/pace.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "doc/found/found.h"
#include "doc/trend/trend.h"
#include "model/meter/meter.h"

namespace gps::doc {
namespace {

struct Load {
  double works = -1;
  double waits = -1;  // a queue's pictures, not its work
  double rate = -1;

  double Share() const {
    return works < 0 || rate <= 0 ? -1 : std::min(works * rate / 1000, 1.0);
  }
};

Load LoadOf(const Trend& trend, const std::string& element) {
  Load load;
  const double out = trend.Lately(element, Metric::kOutputRate);
  load.rate = std::max(out, trend.Lately(element, Metric::kInputRate));
  load.waits = trend.Lately(element, Metric::kWaiting);
  if (load.waits < 0) load.works = trend.Lately(element, Metric::kProcessing);
  return load;
}

// More to tell: the busier one, then the one that is known at all.
bool Before(const Load& a, const Load& b) {
  if (a.Share() != b.Share()) return a.Share() > b.Share();
  if (a.works != b.works) return a.works > b.works;
  return a.rate > b.rate;
}

Pace Told(const Load& load) {
  Pace pace;
  pace.works = load.waits >= 0 ? "waits " + Said(Metric::kWaiting, load.waits)
                               : Said(Metric::kProcessing, load.works);
  if (pace.works.empty()) pace.works = "–";
  // Whole pictures: a tenth of one is noise.
  const double rate = load.rate < 10 ? load.rate : std::round(load.rate);
  pace.rate = Said(Metric::kOutputRate, rate);
  pace.share = load.Share();
  return pace;
}

}  // namespace

std::map<std::string, Pace> PacesOf(
    const Trend& trend, const std::map<std::string, std::string>& owners) {
  std::map<std::string, Load> boxes;
  std::map<std::string, std::vector<model::Tally>> found;
  for (const Row& row : trend.rows()) {
    const auto owner = owners.find(row.element);
    const std::string& box =
        owner == owners.end() ? row.element : owner->second;
    found[box].insert(found[box].end(), row.found.begin(), row.found.end());
    const Load load = LoadOf(trend, row.element);
    const auto [it, first] = boxes.try_emplace(box, load);
    if (!first && Before(load, it->second)) it->second = load;
  }
  std::map<std::string, Pace> paces;
  for (const auto& [box, load] : boxes) {
    paces[box] = Told(load);
    paces[box].found = Together(found[box]);
  }
  return paces;
}

std::string Telling(const Trend& trend,
                    const std::vector<std::string>& elements) {
  std::string telling;
  Load most;
  for (const std::string& element : elements) {
    const Load load = LoadOf(trend, element);
    if (!telling.empty() && !Before(load, most)) continue;
    telling = element;
    most = load;
  }
  return telling;
}

}  // namespace gps::doc
