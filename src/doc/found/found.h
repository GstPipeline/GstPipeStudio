// found.h – what the models of a running pipeline see now, in words.
// Secret: how a count is written ("3 × person": a model's labels have no
// plural), that what is not there is left out, and how many cameras are told
// one by one before only their sum is.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_FOUND_FOUND_H_
#define GPS_DOC_FOUND_FOUND_H_

#include <string>
#include <vector>

#include "doc/trend/trend.h"
#include "model/meter/meter.h"

namespace gps::doc {

// All cameras together: "3 × person, 1 × bag"; "nothing now" when none of it
// is there; "" when the element finds nothing by itself.
std::string Together(const std::vector<model::Tally>& found);
// "3 × person on camera 0; nothing now on camera 1"; of many: "42 × person on
// 16 cameras". One camera has no number.
std::string ByCamera(const std::vector<model::Tally>& found);
// "detector finds 3 × person": a line for each element that finds something.
std::string FoundNow(const Trend& trend);

}  // namespace gps::doc

#endif  // GPS_DOC_FOUND_FOUND_H_
