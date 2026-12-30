// unset.cc – see unset.h.
// SPDX-License-Identifier: MIT
#include "engine/unset/unset.h"

#include <algorithm>
#include <optional>
#include <string>

#include "model/catalog/catalog.h"
#include "model/filesetting/filesetting.h"
#include "model/plan/plan.h"

namespace gps::engine {

std::optional<std::string> UnsetOf(const model::Plan::Element& element,
                                   const model::FactoryInfo& factory) {
  const auto first =
      std::ranges::find_if(factory.properties, [](const auto& p) {
        return p.default_value.empty() &&
               model::FileUseOf(p) != model::FileUse::kNone;
      });
  if (first == factory.properties.end()) return std::nullopt;
  const auto set = element.props.find(first->name);
  if (set != element.props.end() && !set->second.empty()) return std::nullopt;
  return first->name;
}

}  // namespace gps::engine
