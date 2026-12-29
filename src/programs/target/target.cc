// target.cc – see target.h.
// SPDX-License-Identifier: MIT
#include "programs/target/target.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "engine/policy/policy.h"

namespace gps::programs {

std::variant<Target, std::string> TargetOf(const std::vector<std::string>& args,
                                           Values values,
                                           const std::string& usage) {
  Target out;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& word = args[i];
    const bool last = i + 1 == args.size();
    const std::size_t equals = word.find('=');
    if (word == "--timeout-ms") {
      if (last) return "--timeout-ms needs a number of milliseconds";
      const auto ms = engine::policy::TimeoutFromText(args[++i]);
      if (const auto* bad = std::get_if<std::string>(&ms)) return *bad;
      out.timeout_ms = std::get<std::int64_t>(ms);
    } else if (word == "--played") {
      out.played = true;
    } else if (word == "--only") {
      if (last) return "--only needs element names";
      out.only.push_back(args[++i]);
    } else if (word.starts_with("--")) {
      return usage;
    } else if (values == Values::kTaken && equals != std::string::npos &&
               equals > 0) {
      out.values[word.substr(0, equals)] = word.substr(equals + 1);
    } else if (out.path.empty()) {
      out.path = word;
    } else {
      return usage;
    }
  }
  if (out.path.empty() || (out.played && !out.only.empty())) return usage;
  return out;
}

}  // namespace gps::programs
