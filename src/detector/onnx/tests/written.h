// written.h – ONNX files as tests need them: a few fields, written by hand.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_ONNX_TESTS_WRITTEN_H_
#define GPS_DETECTOR_ONNX_TESTS_WRITTEN_H_

#include <cstdint>
#include <string>
#include <vector>

namespace gps::detector::testing {

inline std::string Number(std::uint64_t n) {
  std::string out;
  for (; n > 0x7F; n >>= 7U) out += static_cast<char>((n & 0x7FU) | 0x80U);
  return out + static_cast<char>(n);
}
inline std::string Value(int field, std::uint64_t n) {
  return Number(static_cast<std::uint64_t>(field) << 3U) + Number(n);
}
inline std::string Bytes(int field, const std::string& bytes) {
  return Number((static_cast<std::uint64_t>(field) << 3U) | 2U) +
         Number(bytes.size()) + bytes;
}

// 0: a free one, with a name.
inline std::string Slot(int field, const std::string& name, int type,
                        const std::vector<int>& dims) {
  std::string shape;
  for (const int d : dims) {
    shape += Bytes(
        1, d > 0 ? Value(1, static_cast<std::uint64_t>(d)) : Bytes(2, "any"));
  }
  const std::string tensor =
      Value(1, static_cast<std::uint64_t>(type)) + Bytes(2, shape);
  return Bytes(field, Bytes(1, name) + Bytes(2, Bytes(1, tensor)));
}
inline std::string Note(const std::string& key, const std::string& text) {
  return Bytes(14, Bytes(1, key) + Bytes(2, text));
}

}  // namespace gps::detector::testing

#endif  // GPS_DETECTOR_ONNX_TESTS_WRITTEN_H_
