// onnx.h – what an ONNX file says of its model.
// Secret: the file's format, read without a library: a protobuf message, which
// of its numbered fields say what goes in and what comes out, that the weights
// are passed over, and in which note an exporter leaves the names of the
// classes and the picture's size.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_ONNX_ONNX_H_
#define GPS_DETECTOR_ONNX_ONNX_H_

#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gps::detector {

struct Onnx {
  struct Slot {  // one input or output
    std::string name;
    std::string type;       // "float32", "int64"
    std::vector<int> dims;  // the batch too; 0: free, any number fits
    bool operator==(const Slot&) const = default;
  };
  std::vector<Slot> inputs, outputs;
  std::vector<std::string> names;  // of its classes; empty: it does not say
  int width = 0, height = 0;       // of its picture; 0: it does not say
  std::string author;              // whose program wrote it: "Ultralytics"
};

// bytes: the whole file's. The string says why it is none.
std::variant<Onnx, std::string> ReadOnnx(std::string_view bytes);

// "images: float32, 1 × 3 × 640 × 640"; a free one is written as ?.
std::string InWords(const Onnx::Slot& slot);

}  // namespace gps::detector

#endif  // GPS_DETECTOR_ONNX_ONNX_H_
