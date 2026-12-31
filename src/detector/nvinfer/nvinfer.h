// nvinfer.h – a detector as DeepStream's nvinfer takes it.
// Secret: the keys of nvinfer's settings file, the C++ function it calls with
// what the model gave, what compiling that takes, and the file in which such a
// function hands the bare numbers back.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_NVINFER_NVINFER_H_
#define GPS_DETECTOR_NVINFER_NVINFER_H_

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "detector/reading/reading.h"

namespace gps::detector {

// Where DeepStream is, whichever version.
inline constexpr const char* kDeepStream = "/opt/nvidia/deepstream/deepstream";
// What is said when a file of it is not there.
std::string WithoutDeepStream(const std::string& file);

// The property of nvinfer that names its settings file.
inline constexpr const char* kSettingsProperty = "config-file-path";
// The keys there that name the model, whichever it has.
inline constexpr std::array kModelKeys{"onnx-file", "model-file", "uff-file",
                                       "tlt-encoded-model"};
// Whether the file is a model that was given instead: detector.fitting makes
// its settings.
bool IsModel(const std::string& file);

// What is done to a picture's numbers, 0 to 255, before the model sees them:
// (number - less) * times.
struct Preparation {
  std::string words;
  double times = 1;
  std::array<double, 3> less{};  // red, green, blue
  bool blue_first = false;
};
// The ones detectors are trained with, the usual one first; those that leave
// the numbers large come last.
const std::vector<Preparation>& Preparations();
bool IsLarge(const Preparation& preparation);

// DeepStream's header for such functions, in kDeepStream; the project needs it.
inline constexpr const char* kHeader =
    "/sources/includes/nvdsinfer_custom_impl.h";
inline constexpr double kLeastScore = 0.25;  // what the settings file begins
                                             // with; its owner may change it

struct Setup {
  std::string onnx, labels;       // files, as they are to stand in it: from the
  std::string engine;             // settings file's folder, or absolute
  std::string library, function;  // that reads what the model gives
  Size picture;
  int classes = 0;
  Preparation preparation;
  bool repeated = false;  // Reading::repeated
  std::string words;      // about the model, for whoever reads the file
};
std::string SettingsText(const Setup& setup);
// The file in which DeepStream keeps a model once it is ready for this graphics
// card, so that only the first start takes minutes: beside the model itself,
// not beside a link to it. It is written under this name and no other: with
// another one in its settings, or none, nvinfer makes it again at every start.
// mode: nvinfer's network-mode. (Measured with 6.4.)
std::string EngineOf(const std::string& model, int batch = 1, int gpu = 0,
                     int mode = 2);

// "helmet" -> "GpsParseHelmet".
std::string FunctionOf(const std::string& name);
// The C++ that reads the boxes; words as in Setup.
std::string ParserText(const std::string& name, const Reading& reading,
                       const std::string& words);

// The C++ whose function finds nothing, but writes all that the model gives
// into this file; and the file read back, a picture after the other. nullopt:
// the model gives numbers of a kind that is not known here.
std::string LookText(const std::string& name, const std::string& file);
std::optional<std::vector<Answer>> AnswersIn(std::string_view bytes);

// The CMakeLists.txt that makes lib<name>.so of <name>.cpp, beside it.
std::string ProjectText(const std::string& name);

}  // namespace gps::detector

#endif  // GPS_DETECTOR_NVINFER_NVINFER_H_
