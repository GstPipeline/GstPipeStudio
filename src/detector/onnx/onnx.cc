// onnx.cc – see onnx.h.
// SPDX-License-Identifier: MIT
#include "detector/onnx/onnx.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace gps::detector {
namespace {

// One field of a protobuf message: its number, and a number or bytes.
struct Field {
  int number = 0;
  std::uint64_t value = 0;
  std::string_view bytes;
};

// The fields of a message, one after the other. ok turns false where the bytes
// are no message.
class Message {
 public:
  explicit Message(std::string_view bytes) : left_(bytes) {}

  std::optional<Field> Next() {
    if (left_.empty() || !ok_) return std::nullopt;
    const std::uint64_t key = Number();
    Field f;
    f.number = static_cast<int>(key >> 3U);
    switch (key & 7U) {
      case 0:
        f.value = Number();
        break;
      case 1:
        f.bytes = Take(8);
        break;
      case 2:
        f.bytes = Take(Number());
        break;
      case 5:
        f.bytes = Take(4);
        break;
      default:
        ok_ = false;
    }
    if (f.number == 0) ok_ = false;
    return ok_ ? std::optional(f) : std::nullopt;
  }
  bool Ok() const { return ok_; }

 private:
  std::uint64_t Number() {
    std::uint64_t n = 0;
    for (unsigned shift = 0; shift < 64; shift += 7) {
      if (left_.empty()) break;
      const auto byte = static_cast<unsigned char>(left_.front());
      left_.remove_prefix(1);
      n |= static_cast<std::uint64_t>(byte & 0x7FU) << shift;
      if ((byte & 0x80U) == 0) return n;
    }
    ok_ = false;
    return 0;
  }
  std::string_view Take(std::uint64_t size) {
    if (size > left_.size()) {
      ok_ = false;
      return {};
    }
    const std::string_view taken = left_.substr(0, size);
    left_.remove_prefix(size);
    return taken;
  }

  std::string_view left_;
  bool ok_ = true;
};

// The first field with this number; "" when it has none.
std::string_view BytesOf(std::string_view message, int number) {
  Message m(message);
  while (const auto f = m.Next()) {
    if (f->number == number) return f->bytes;
  }
  return {};
}

std::string TypeName(std::uint64_t type) {
  static const std::map<std::uint64_t, std::string> kNames{
      {1, "float32"}, {2, "uint8"}, {3, "int8"},     {6, "int32"},
      {7, "int64"},   {9, "bool"},  {10, "float16"}, {11, "float64"}};
  const auto it = kNames.find(type);
  return it == kNames.end() ? "type " + std::to_string(type) : it->second;
}

Onnx::Slot SlotOf(std::string_view info) {
  Onnx::Slot slot;
  slot.name = BytesOf(info, 1);
  Message tensor(BytesOf(BytesOf(info, 2), 1));
  while (const auto f = tensor.Next()) {
    if (f->number == 1) slot.type = TypeName(f->value);
    if (f->number != 2) continue;
    Message shape(f->bytes);
    while (const auto dim = shape.Next()) {
      int size = 0;
      Message one(dim->bytes);
      while (const auto d = one.Next()) {
        if (d->number == 1) size = static_cast<int>(d->value);
      }
      slot.dims.push_back(size);
    }
  }
  return slot;
}

// "{0: 'person', 1: 'traffic light'}", as a Python dictionary is printed.
std::vector<std::string> NamesIn(const std::string& note) {
  std::vector<std::string> names;
  for (std::size_t at = note.find(": "); at != std::string::npos;
       at = note.find(": ", at)) {
    at += 2;
    if (at >= note.size() || (note[at] != '\'' && note[at] != '"')) return {};
    const std::size_t end = note.find(note[at], at + 1);
    if (end == std::string::npos) return {};
    names.push_back(note.substr(at + 1, end - at - 1));
    at = end + 1;
  }
  return names;
}

// "[640, 480]": the height, then the width.
void SizeIn(const std::string& note, Onnx& onnx) {
  const std::size_t comma = note.find(',');
  if (!note.starts_with('[') || comma == std::string::npos) return;
  onnx.height = std::atoi(note.c_str() + 1);
  onnx.width = std::atoi(note.c_str() + comma + 1);
}

void ReadGraph(std::string_view graph, Onnx& onnx) {
  std::set<std::string_view> weights;  // old files list them as inputs too
  Message fields(graph);
  while (const auto f = fields.Next()) {
    if (f->number == 5) weights.insert(BytesOf(f->bytes, 8));
    if (f->number == 11) onnx.inputs.push_back(SlotOf(f->bytes));
    if (f->number == 12) onnx.outputs.push_back(SlotOf(f->bytes));
  }
  std::erase_if(onnx.inputs, [&weights](const Onnx::Slot& slot) {
    return weights.contains(slot.name);
  });
}

}  // namespace

std::variant<Onnx, std::string> ReadOnnx(std::string_view bytes) {
  Onnx onnx;
  Message model(bytes);
  while (const auto f = model.Next()) {
    if (f->number == 7) ReadGraph(f->bytes, onnx);
    if (f->number != 14) continue;
    const std::string_view key = BytesOf(f->bytes, 1);
    const std::string note(BytesOf(f->bytes, 2));
    if (key == "names") onnx.names = NamesIn(note);
    if (key == "imgsz") SizeIn(note, onnx);
    if (key == "author") onnx.author = note;
  }
  if (!model.Ok() || onnx.inputs.empty() || onnx.outputs.empty()) {
    return "This is no ONNX model";
  }
  for (const Onnx::Slot& in : onnx.inputs) {
    if (in.dims.size() != 4 || in.dims[2] == 0 || in.dims[3] == 0) continue;
    onnx.height = in.dims[2];
    onnx.width = in.dims[3];
  }
  return onnx;
}

std::string InWords(const Onnx::Slot& slot) {
  std::string dims;
  for (const int d : slot.dims) {
    dims += (dims.empty() ? "" : " × ") + (d == 0 ? "?" : std::to_string(d));
  }
  return slot.name + ": " + slot.type + ", " + dims;
}

}  // namespace gps::detector
