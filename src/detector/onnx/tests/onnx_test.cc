// onnx_test.cc – what an ONNX file says of its model, from files written here
// byte by byte.
// SPDX-License-Identifier: MIT
#include "detector/onnx/onnx.h"

#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "detector/onnx/tests/written.h"
#include "testing/check.h"

using gps::detector::Onnx;
using gps::detector::ReadOnnx;
using namespace gps::detector::testing;  // NOLINT(google-build-using-namespace)

namespace {

Onnx Read(const std::string& bytes) {
  const auto r = ReadOnnx(bytes);
  GPS_CHECK(std::holds_alternative<Onnx>(r));
  return std::holds_alternative<Onnx>(r) ? std::get<Onnx>(r) : Onnx{};
}

std::string Words(const std::vector<Onnx::Slot>& slots) {
  std::string all;
  for (const Onnx::Slot& s : slots) {
    all += (all.empty() ? "" : "; ") + InWords(s);
  }
  return all;
}

}  // namespace

int main() {
  std::puts("-- in, out, its names and its size; the weights are no input");
  const std::string weight = Bytes(5, Value(1, 1000) + Bytes(8, "conv.weight") +
                                          Bytes(9, std::string(4000, '\xFF')));
  const std::string graph = Bytes(1, "a node") + weight +
                            Slot(11, "images", 1, {1, 3, 480, 640}) +
                            Slot(11, "conv.weight", 1, {16, 3, 3, 3}) +
                            Slot(12, "output0", 1, {1, 6, 8400});
  Onnx m = Read(Value(1, 8) + Bytes(2, "pytorch") + Bytes(7, graph) +
                Note("names", "{0: 'person', 1: \"hard hat's\"}") +
                Note("author", "Ultralytics") + Note("imgsz", "[32, 32]"));
  GPS_CHECK_EQ(m.author, std::string("Ultralytics"));
  GPS_CHECK_EQ(Words(m.inputs), "images: float32, 1 × 3 × 480 × 640");
  GPS_CHECK_EQ(Words(m.outputs), "output0: float32, 1 × 6 × 8400");
  GPS_CHECK(m.names == (std::vector<std::string>{"person", "hard hat's"}));
  GPS_CHECK(m.width == 640 && m.height == 480);  // what it takes, not the note

  std::puts("-- a free size: its maker's note says which it was made with");
  const std::string free = Slot(11, "x", 1, {0, 3, 0, 0}) +
                           Slot(11, "sizes", 7, {0, 2}) +
                           Slot(12, "boxes", 1, {0, 300, 4});
  m = Read(Bytes(7, free) + Note("imgsz", "[480, 640]"));
  GPS_CHECK(m.width == 640 && m.height == 480 && m.names.empty());
  GPS_CHECK_EQ(Words(m.inputs),
               "x: float32, ? × 3 × ? × ?; sizes: int64, ? × 2");
  m = Read(Bytes(7, free));
  GPS_CHECK(m.width == 0 && m.height == 0);

  std::puts("-- what is no model is said to be none, cut short anywhere too");
  const std::string whole = Bytes(7, graph);
  for (const std::string& other :
       {std::string(), std::string("[property]\nonnx-file=x\n"),
        std::string("\x08"), whole.substr(0, 40),
        whole.substr(0, whole.size() - 1)}) {
    GPS_CHECK(std::holds_alternative<std::string>(ReadOnnx(other)));
  }
  return gps::testing::Finish("onnx_test");
}
