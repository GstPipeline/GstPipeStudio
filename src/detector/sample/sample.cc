// sample.cc – see sample.h.
// SPDX-License-Identifier: MIT
#include "detector/sample/sample.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>
#include <variant>

#include "detector/nvinfer/nvinfer.h"
#include "os/files/files.h"

namespace gps::detector {
namespace {

constexpr const char* kFolder = "/samples/configs/deepstream-app";
constexpr const char* kName = "config_infer_primary.txt";

}  // namespace

bool HasSample(const std::string& deepstream) {
  return os::Exists(deepstream + kFolder + "/" + kName);
}

std::string StreetOf(const std::string& deepstream) {
  return os::FileUriOf(deepstream + "/samples/streams/sample_1080p_h264.mp4");
}

std::variant<Sample, std::string> SampleIn(const std::string& folder,
                                           const std::string& deepstream) {
  const std::string from = deepstream + kFolder;
  const std::string to =
      folder + "/" + os::NameOf(os::RealPath(deepstream));  // deepstream-6.4
  const Sample sample{to + "/" + kName, StreetOf(deepstream)};
  if (os::Exists(sample.settings)) return sample;
  const auto text = os::ReadFile(from + "/" + kName);
  if (!text) {
    return "The detector that comes with DeepStream is not here: " + from +
           "/" + kName + " is missing";
  }

  // What it names is copied beside it. For one video it takes one picture at a
  // time.
  std::string settings, model;
  int gpu = 0, mode = 0;
  std::istringstream in(*text);
  for (std::string line; std::getline(in, line);) {
    const std::string key = line.substr(0, line.find('='));
    const std::string value =
        key.size() < line.size() ? line.substr(key.size() + 1) : "";
    if (key == "batch-size" || key == "model-engine-file") continue;
    if (key == "gpu-id") gpu = std::atoi(value.c_str());
    if (key == "network-mode") mode = std::atoi(value.c_str());
    const std::string file = from + "/" + value;
    if (!line.starts_with('#') && !value.empty() && os::Exists(file) &&
        !os::IsFolder(file)) {
      const std::string name = os::NameOf(value);
      if (auto why = os::CopyFile(file, to + "/" + name)) return *why;
      if (std::ranges::find(kModelKeys, key) != kModelKeys.end()) model = name;
      line = key;
      line += "=" + name;
    }
    settings += line + "\n";
  }
  const std::string begin = "[property]\n";
  const std::string::size_type at = settings.find(begin);
  if (model.empty() || at == std::string::npos) {
    return "The detector that comes with DeepStream is not as it was: " + from +
           "/" + kName + " names no model";
  }
  settings.insert(
      at + begin.size(),
      "batch-size=1\n# DeepStream makes this of the model at the first start, "
      "for this graphics card.\nmodel-engine-file=" +
          os::NameOf(EngineOf(to + "/" + model, 1, gpu, mode)) + "\n");
  if (auto why = os::WriteFileAtomic(sample.settings, settings)) return *why;
  return sample;
}

}  // namespace gps::detector
