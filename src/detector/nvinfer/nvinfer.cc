// nvinfer.cc – see nvinfer.h.
// SPDX-License-Identifier: MIT
#include "detector/nvinfer/nvinfer.h"

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <istream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "detector/reading/reading.h"
#include "os/files/files.h"

namespace gps::detector {
namespace {

// Of DeepStream's numbers for what a tensor holds (nvdsinfer.h).
constexpr int kFloat = 0, kInt32 = 3;

std::string Exactly(double number) {
  std::array<char, 32> text{};
  std::snprintf(text.data(), text.size(), "%.12g", number);
  return text.data();
}

std::string N(int number) { return std::to_string(number); }

// Its beginning, in every file made here.
constexpr char kIncludes[] = R"(
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include <nvdsinfer_custom_impl.h>

)";

constexpr char kSignature[] =
    R"((const std::vector<NvDsInferLayerInfo>& layers, const NvDsInferNetworkInfo& network,
    const NvDsInferParseDetectionParams& params, std::vector<NvDsInferObjectDetectionInfo>& objects) {
)";

// How the C++ finds a number when all things are in one output,
constexpr char kInOne[] = R"(
  Numbers(const std::vector<NvDsInferLayerInfo>& layers, const std::string& name, int first, int thing, int number)
      : first(first), thing(thing), number(number) {
    for (const NvDsInferLayerInfo& one : layers) {
      if (one.layerName == name) layer = &one;
    }
    if (layer == nullptr) std::fprintf(stderr, "The model gives no %s.\n", name.c_str());
  }
  float operator()(int t, int n) const {
    const int at = first + t * thing + n * number;
)";
// and when those of each size of square are in one of their own.
constexpr char kInSeveral[] = R"(
  struct Part {  // an output, and the first thing that is in it
    std::string name;
    int from;
    const NvDsInferLayerInfo* layer = nullptr;
  };
  std::vector<Part> parts;

  Numbers(const std::vector<NvDsInferLayerInfo>& layers, std::vector<Part> all, int first, int thing, int number)
      : first(first), thing(thing), number(number), parts(std::move(all)) {
    for (Part& part : parts) {
      for (const NvDsInferLayerInfo& one : layers) {
        if (one.layerName == part.name) part.layer = &one;
      }
      layer = part.layer;
      if (layer == nullptr) {
        std::fprintf(stderr, "The model gives no %s.\n", part.name.c_str());
        return;
      }
    }
  }
  float operator()(int t, int n) const {
    std::size_t in = parts.size() - 1;
    while (t < parts[in].from) --in;
    const NvDsInferLayerInfo* const layer = parts[in].layer;
    const int at = first + (t - parts[in].from) * thing + n * number;
)";

// One set of numbers as a line of the function: where number n of thing t is.
std::string Line(const char* name, const Place& place, const char* about) {
  std::string where = CppLiteral(place.tensor);
  if (!place.next.empty()) {
    where = "{{" + where + ", 0}";
    for (const Place::Next& next : place.next) {
      where += ", {" + CppLiteral(next.tensor) + ", " + N(next.from) + "}";
    }
    where += "}";
  }
  return std::string("  const Numbers ") + name + "{layers, " + where + ", " +
         N(place.first) + ", " + N(place.thing) + ", " + N(place.number) +
         "};  // " + about + "\n";
}

}  // namespace

std::string WithoutDeepStream(const std::string& file) {
  return "This needs NVIDIA DeepStream, which is not on this computer: " +
         file + " is missing";
}

const std::vector<Preparation>& Preparations() {
  static const std::vector<Preparation> kAll{
      {"0 to 1, red first", 1 / 255.0, {}, false},
      {"ImageNet's average taken away, red first",
       1 / (255 * 0.226),
       {123.675, 116.28, 103.53},
       false},
      {"0 to 1, blue first", 1 / 255.0, {}, true},
      {"0 to 255, blue first", 1, {}, true}};
  return kAll;
}

bool IsLarge(const Preparation& preparation) { return preparation.times >= 1; }

bool IsModel(const std::string& file) { return file.ends_with(".onnx"); }

std::string EngineOf(const std::string& model, int batch, int gpu, int mode) {
  return os::RealPath(model) + "_b" + N(batch) + "_gpu" + N(gpu) +
         (mode == 0   ? "_fp32"
          : mode == 1 ? "_int8"
                      : "_fp16") +
         ".engine";
}

std::string SettingsText(const Setup& s) {
  std::string text = "# What nvinfer reads (config-file-path). " + s.words +
                     R"(
# Files are looked for from this file's folder. All of it is yours to change.
[property]
gpu-id=0
gie-unique-id=1
process-mode=1
onnx-file=)" + s.onnx +
                     R"(
# DeepStream makes this of it at the first start, for this graphics card; that takes minutes. Remove it when the model
# changes. The name is DeepStream's own: b1 is batch-size, fp16 network-mode 2.
model-engine-file=)" +
                     s.engine +
                     R"(
network-mode=2
batch-size=1

# The picture as the model was trained to see it: )" +
                     s.preparation.words + R"(.
infer-dims=3;)" + N(s.picture.height) +
                     ";" + N(s.picture.width) + R"(
net-scale-factor=)" + Exactly(s.preparation.times) +
                     "\n";
  if (s.preparation.less != std::array<double, 3>{}) {
    text += "offsets=";
    for (const double one : s.preparation.less) text += Exactly(one) + ";";
    text.back() = '\n';
  }
  text += "model-color-format=" + N(s.preparation.blue_first ? 1 : 0) + R"(
maintain-aspect-ratio=1
symmetric-padding=1

)";
  text += "num-detected-classes=" + N(s.classes) + "\n";
  if (!s.labels.empty()) text += "labelfile-path=" + s.labels + "\n";
  text += "custom-lib-path=" + s.library +
          "\nparse-bbox-func-name=" + s.function + "\n" +
          (s.repeated ? "# 2: of boxes that share much only the surest stays.\n"
                        "cluster-mode=2\n"
                      : "# 4: every box stays, the model gives each thing "
                        "once.\ncluster-mode=4\n") +
          R"(
# How sure it has to be of a thing, for all classes; a group [class-attrs-0] is for the first class alone.
[class-attrs-all]
pre-cluster-threshold=)" +
          Exactly(kLeastScore) + "\n";
  if (s.repeated) text += "nms-iou-threshold=0.45\n";
  return text + "topk=300\n";
}

std::string FunctionOf(const std::string& name) {
  std::string function = "GpsParse";
  bool first = true;
  for (const char c : name) {
    if (c == '_') {
      first = true;
      continue;
    }
    function +=
        first ? static_cast<char>(std::toupper(static_cast<unsigned char>(c)))
              : c;
    first = false;
  }
  return function;
}

std::string ParserText(const std::string& name, const Reading& r,
                       const std::string& words) {
  // Its scores are gone through as they lie in memory, one after the other:
  // many times faster than across.
  const bool class_after_class = r.scores.number > r.scores.thing;
  const std::string things = "for (int t = 0; t < kThings; ++t)";
  const std::string classes = "for (int c = 1; c < kClasses; ++c)";
  const std::string score = std::string(r.raw ? "Sigmoid(top[t])" : "top[t]") +
                            (!r.any  ? ""
                             : r.raw ? " * Sigmoid(any(t, 0))"
                                     : " * any(t, 0)");

  std::string text =
      "// " + name +
      ".cpp – reads the boxes in what the model gives, for "
      "DeepStream's nvinfer\n// (custom-lib-path, "
      "parse-bbox-func-name). " +
      words +
      "\n// Written by GstPipeStudio from the model's own "
      "numbers; it is yours to change.\n// Build it: cmake -S . "
      "-B build && cmake --build build\n" +
      kIncludes + "namespace {\n\nconstexpr int kThings = " + N(r.things) +
      ", kClasses = " + N(r.classes) + ";\n" + R"(
// The numbers of one kind in what the model gives: n of thing t is at first + t * thing + n * number.
struct Numbers {
  const NvDsInferLayerInfo* layer = nullptr;
  int first, thing, number;
)" + std::string(r.box.next.empty() ? kInOne : kInSeveral) +
      std::string(
          r.which
              ? R"(    if (layer->dataType == INT32) return static_cast<float>(static_cast<const int*>(layer->buffer)[at]);
)"
              : "") +
      R"(    return static_cast<const float*>(layer->buffer)[at];
  }
};
)";
  if (r.raw) {
    text +=
        "\nfloat Sigmoid(float x) { return 1.0F / (1.0F + std::exp(-x)); }\n";
  }
  if (r.from_spot) {
    std::string sizes;
    for (const int size : kSpots) {
      sizes += (sizes.empty() ? "" : ", ") + N(size);
    }
    text += R"(
// The square of the picture that thing t tells of. The model goes through the picture once for each of these sizes, row
// by row.
struct Square {
  int column = 0, row = 0;
  float size = 0;
};
Square SquareOf(int t, const NvDsInferNetworkInfo& network) {
  for (const int size : {)" +
            sizes +
            R"(}) {
    const int across = static_cast<int>(network.width) / size;
    const int all = across * (static_cast<int>(network.height) / size);
    if (t < all) return {t % across, t / across, static_cast<float>(size)};
    t -= all;
  }
  return {};
}
)";
  }
  text +=
      "\n}  // namespace\n\nextern \"C\" bool " + FunctionOf(name) + kSignature;
  text += Line("box", r.box,
               r.from_spot ? "the centre from its square's corner; the "
                             "logarithm of the width and the height"
               : r.corners ? "left, top, right, bottom"
                           : "the centre, the width, the height");
  text += Line("scores", r.scores,
               r.which ? "how sure it is" : "how sure it is of each class");
  if (r.any) {
    text += Line("any", *r.any, "how sure it is that there is a thing");
  }
  std::string there = "box.layer && scores.layer";
  if (r.any) there += " && any.layer";
  if (r.which) {
    text += Line("which", *r.which, "the number of its class");
    there += " && which.layer";
  }
  text += "  if (!(" + there + ")) return false;\n\n";
  text +=
      "  // The surest class of every thing.\n"
      "  std::vector<int> best(kThings, 0);\n"
      "  std::vector<float> top(kThings);\n  " +
      things + " top[t] = scores(t, 0);\n";
  if (r.which) {
    text += "  " + things + " best[t] = static_cast<int>(which(t, 0));\n";
  } else if (r.classes > 1) {
    text += "  " + (class_after_class ? classes : things) + " {\n    " +
            (class_after_class ? things : classes) + R"( {
      if (scores(t, c) > top[t]) top[t] = scores(t, best[t] = c);
    }
  }
)";
  }
  text += "\n  " + things + R"( {
    const float score = )" +
          score + R"(;
    const int c = best[t];
    if (c < 0 || c >= static_cast<int>(params.perClassPreclusterThreshold.size()) ||
        score < params.perClassPreclusterThreshold[c]) {
      continue;
    }
)";
  const std::string w = r.relative ? " * network.width" : "";
  const std::string h = r.relative ? " * network.height" : "";
  if (r.from_spot) {
    text += R"(    const Square from = SquareOf(t, network);
    const float half_width = std::exp(box(t, 2)) * from.size / 2, half_height = std::exp(box(t, 3)) * from.size / 2;
    float left = (box(t, 0) + static_cast<float>(from.column)) * from.size - half_width;
    float top_side = (box(t, 1) + static_cast<float>(from.row)) * from.size - half_height;
    float right = left + 2 * half_width, bottom = top_side + 2 * half_height;
)";
  } else if (r.corners) {
    text += "    float left = box(t, 0)" + w + ", top_side = box(t, 1)" + h +
            ";\n    float right = box(t, 2)" + w + ", bottom = box(t, 3)" + h +
            ";\n";
  } else {
    text += "    const float half_width = box(t, 2)" + w +
            " / 2, half_height = box(t, 3)" + h +
            " / 2;\n    float left = box(t, 0)" + w +
            " - half_width, top_side = box(t, 1)" + h +
            " - half_height;\n    float right = left + 2 * half_width, bottom "
            "= top_side + 2 * half_height;\n";
  }
  text += R"(    left = std::max(left, 0.0F);
    top_side = std::max(top_side, 0.0F);
    right = std::min(right, static_cast<float>(network.width));
    bottom = std::min(bottom, static_cast<float>(network.height));
    if (right <= left || bottom <= top_side) continue;
    NvDsInferObjectDetectionInfo object{};
    object.classId = static_cast<unsigned>(c);
    object.detectionConfidence = score;
    object.left = left;
    object.top = top_side;
    object.width = right - left;
    object.height = bottom - top_side;
    objects.push_back(object);
  }
  return true;
}

CHECK_CUSTOM_PARSE_FUNC_PROTOTYPE()" +
          FunctionOf(name) + ");\n";
  return text;
}

std::string LookText(const std::string& name, const std::string& file) {
  return std::string("// ") + name +
         ".cpp – writes what a model gives into a file, for GstPipeStudio to "
         "look at.\n" +
         kIncludes + "extern \"C\" bool " + FunctionOf(name) + kSignature +
         "  static std::FILE* const file = std::fopen(" + CppLiteral(file) +
         R"(, "wb");
  if (file == nullptr) return false;
  std::fprintf(file, "%zu\n", layers.size());
  for (const NvDsInferLayerInfo& layer : layers) {
    std::fprintf(file, "%d %u", static_cast<int>(layer.dataType), layer.inferDims.numDims);
    for (unsigned i = 0; i < layer.inferDims.numDims; ++i) std::fprintf(file, " %u", layer.inferDims.d[i]);
    std::fprintf(file, " %s\n", layer.layerName);
    std::fwrite(layer.buffer, 4, layer.inferDims.numElements, file);
  }
  std::fflush(file);
  (void)network, (void)params, (void)objects;
  return true;
}

CHECK_CUSTOM_PARSE_FUNC_PROTOTYPE()" +
         FunctionOf(name) + ");\n";
}

std::optional<std::vector<Answer>> AnswersIn(std::string_view bytes) {
  std::vector<Answer> answers;
  const auto line = [&bytes] {
    const std::size_t end = bytes.find('\n');
    const std::string text(bytes.substr(0, end));
    bytes.remove_prefix(end == std::string_view::npos ? bytes.size() : end + 1);
    return text;
  };
  while (!bytes.empty()) {
    Answer answer;
    int layers = 0;
    std::istringstream(line()) >> layers;
    for (; layers > 0; --layers) {
      std::istringstream head(line());
      Tensor tensor;
      int type = -1, dims = 0;
      std::size_t size = 1;
      head >> type >> dims;
      for (int d = 0; d < dims; ++d) {
        int one = 0;
        head >> one;
        tensor.dims.push_back(one);
        size *= static_cast<std::size_t>(one);
      }
      std::getline(head >> std::ws, tensor.name);
      if (type != kFloat && type != kInt32) return std::nullopt;
      if (bytes.size() < size * 4) return answers;  // it ended while writing
      tensor.values.resize(size);
      if (type == kFloat) {
        std::memcpy(tensor.values.data(), bytes.data(), size * 4);
      } else {
        std::vector<int> whole(size);
        std::memcpy(whole.data(), bytes.data(), size * 4);
        for (std::size_t i = 0; i < size; ++i) {
          tensor.values[i] = static_cast<float>(whole[i]);
        }
      }
      bytes.remove_prefix(size * 4);
      answer.push_back(std::move(tensor));
    }
    if (answer.empty()) break;
    answers.push_back(std::move(answer));
  }
  return answers;
}

std::string ProjectText(const std::string& name) {
  return "# lib" + name +
         ".so, beside this file: cmake -S . -B build && cmake "
         "--build build\ncmake_minimum_required(VERSION 3.13)\nproject(" +
         name + R"( CXX)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 17)
set(DEEPSTREAM )" +
         kDeepStream + R"( CACHE PATH "Where NVIDIA DeepStream is")
# nvinfer's header takes TensorRT's, and that one CUDA's.
file(GLOB cuda /usr/local/cuda/include /usr/local/cuda-*/include)
add_library()" +
         name + " SHARED " + name + R"(.cpp)
target_include_directories()" +
         name + R"( SYSTEM PRIVATE ${DEEPSTREAM}/sources/includes ${cuda})
set_target_properties()" +
         name +
         R"( PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
)";
}

}  // namespace gps::detector
