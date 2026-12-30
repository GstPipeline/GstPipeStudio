// base64.cc – see base64.h.
// SPDX-License-Identifier: MIT
#include "base64/base64.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace gps::base64 {
namespace {

constexpr std::string_view kText =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr std::string_view kLink =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string Letters(std::string_view bytes, std::string_view alphabet) {
  std::string out;
  out.reserve(bytes.size() * 4 / 3 + 4);
  unsigned bits = 0;
  int have = 0;
  for (const char c : bytes) {
    bits = (bits << 8U | static_cast<unsigned char>(c)) & 0xFFFFU;
    for (have += 8; have >= 6; have -= 6) {
      out += alphabet[bits >> static_cast<unsigned>(have - 6) & 63U];
    }
  }
  if (have > 0) out += alphabet[bits << static_cast<unsigned>(6 - have) & 63U];
  return out;
}

}  // namespace

std::string ForText(std::string_view bytes) {
  std::string out = Letters(bytes, kText);
  while (out.size() % 4 != 0) out += '=';
  return out;
}

std::string ForLink(std::string_view bytes) { return Letters(bytes, kLink); }

std::string FromLink(std::string_view letters) {
  std::string out;
  unsigned bits = 0;
  int have = 0;
  for (const char c : letters) {
    const std::size_t value = kLink.find(c);
    if (value == std::string_view::npos) break;
    bits = (bits << 6U | static_cast<unsigned>(value)) & 0xFFFFU;
    have += 6;
    if (have < 8) continue;
    have -= 8;
    out += static_cast<char>(bits >> static_cast<unsigned>(have) & 0xFFU);
  }
  return out;
}

}  // namespace gps::base64
