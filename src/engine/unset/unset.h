// unset.h – the setting that an element which does not start is waiting for.
// Secret: that it is the first, in its author's order, which names a file or a
// place on the network and has neither a value nor a default. What such an
// element says is in its author's words, or nothing at all; that one of these
// is not set is true whatever it says.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_UNSET_UNSET_H_
#define GPS_ENGINE_UNSET_UNSET_H_

#include <optional>
#include <string>

#include "model/catalog/catalog.h"
#include "model/plan/plan.h"

namespace gps::engine {

// Its name; nullopt: all that it needs to know is set.
std::optional<std::string> UnsetOf(const model::Plan::Element& element,
                                   const model::FactoryInfo& factory);

}  // namespace gps::engine

#endif  // GPS_ENGINE_UNSET_UNSET_H_
