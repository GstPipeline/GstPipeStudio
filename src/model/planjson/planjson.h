// planjson.h – a Plan written as JSON, read back from JSON.
// Secret: the JSON shape of an executable Plan embedded inside a packaged
// pipeline module.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_PLANJSON_PLANJSON_H_
#define GPS_MODEL_PLANJSON_PLANJSON_H_

#include <optional>
#include <string>

#include "model/plan/plan.h"

namespace gps::model {

// {"elements":[...],"links":[...],"params":[...]}
std::string ToJson(const Plan& plan);
std::optional<Plan> PlanOf(const std::string& json);  // nullopt: not an object

}  // namespace gps::model

#endif  // GPS_MODEL_PLANJSON_PLANJSON_H_
