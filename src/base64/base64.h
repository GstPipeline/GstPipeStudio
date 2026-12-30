// base64.h – bytes as letters that a text or a link carries unharmed.
// Secret: the two alphabets of RFC 4648 and how six bits become a letter.
// SPDX-License-Identifier: MIT
#ifndef GPS_BASE64_BASE64_H_
#define GPS_BASE64_BASE64_H_

#include <string>
#include <string_view>

namespace gps::base64 {

// For a text: "+" and "/", and "=" to a whole number of fours.
std::string ForText(std::string_view bytes);
// For an address, where those mean something else: "-" and "_", and no "=".
std::string ForLink(std::string_view bytes);
// What ForLink() wrote; the letters end where another sign stands.
std::string FromLink(std::string_view letters);

}  // namespace gps::base64

#endif  // GPS_BASE64_BASE64_H_
