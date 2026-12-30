// blanks.h – ship.native's own part: a text whose blanks are filled in.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_NATIVE_BLANKS_H_
#define GPS_SHIP_NATIVE_BLANKS_H_

#include <cstddef>
#include <string>

namespace gps::ship {

// text with `with` wherever `blank` stands.
inline std::string Filled(std::string text, const std::string& blank,
                          const std::string& with) {
  for (std::size_t at = 0; (at = text.find(blank, at)) != std::string::npos;
       at += with.size()) {
    text.replace(at, blank.size(), with);
  }
  return text;
}

}  // namespace gps::ship

#endif  // GPS_SHIP_NATIVE_BLANKS_H_
