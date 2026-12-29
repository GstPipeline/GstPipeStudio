// fingerprint.cc – see fingerprint.h.
// SPDX-License-Identifier: MIT
#include "fingerprint/fingerprint.h"

#include <string>
#include <string_view>

namespace gps::fingerprint {

void Hash::Add(std::string_view bytes) {
  for (const char c : bytes) {
    value_ = (value_ ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
  }
}

std::string Hash::text() const {
  std::string out;
  for (int shift = 60; shift >= 0; shift -= 4) {
    out += "0123456789abcdef"[value_ >> shift & 15];
  }
  return out;
}

std::string Of(std::string_view bytes) {
  Hash hash;
  hash.Add(bytes);
  return hash.text();
}

}  // namespace gps::fingerprint
