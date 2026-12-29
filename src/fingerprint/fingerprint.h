// fingerprint.h – a short text that tells whether bytes are the same as before.
// Secret: how it is made (FNV-1a, 64 bits). It tells a change apart; it does
// not guard against someone who looks for the same one. Files users have hold
// such texts: another way of making them would take every one of them for
// changed.
// SPDX-License-Identifier: MIT
#ifndef GPS_FINGERPRINT_FINGERPRINT_H_
#define GPS_FINGERPRINT_FINGERPRINT_H_

#include <cstdint>
#include <string>
#include <string_view>

namespace gps::fingerprint {

class Hash {
 public:
  void Add(std::string_view bytes);
  std::string text() const;  // 16 digits, 0-9 and a-f

 private:
  std::uint64_t value_ = 14695981039346656037ULL;
};

std::string Of(std::string_view bytes);

}  // namespace gps::fingerprint

#endif  // GPS_FINGERPRINT_FINGERPRINT_H_
