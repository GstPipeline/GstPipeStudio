// spoken.cc – see spoken.h.
// SPDX-License-Identifier: MIT
#include "spoken/spoken.h"

#include <cstddef>
#include <string>
#include <vector>

namespace gps {

std::string Spoken(const std::vector<std::string>& names) {
  std::string out;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (i > 0) out += i + 1 == names.size() ? " and " : ", ";
    out += names[i];
  }
  return out;
}

}  // namespace gps
