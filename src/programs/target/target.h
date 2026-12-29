// target.h – what a command line asks to be played: a file, which part of it,
// for how long.
// Secret: the words for it (--played, --only, --timeout-ms, <name>=<value>),
// the same in every program that plays a file.
// SPDX-License-Identifier: MIT
#ifndef GPS_PROGRAMS_TARGET_TARGET_H_
#define GPS_PROGRAMS_TARGET_TARGET_H_

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "model/plan/plan.h"

namespace gps::programs {

struct Target {
  std::string path;               // the .conf
  bool played = false;            // only what a source leads to
  std::vector<std::string> only;  // only these elements; none: all of them
  std::optional<std::int64_t> timeout_ms;
  model::ParamValues values;
};

enum class Values { kTaken, kNone };  // whether <name>=<value> is understood

// The string: what is wrong with the words. usage stands for all but a value
// that is missing or bad.
std::variant<Target, std::string> TargetOf(const std::vector<std::string>& args,
                                           Values values,
                                           const std::string& usage);

}  // namespace gps::programs

#endif  // GPS_PROGRAMS_TARGET_TARGET_H_
