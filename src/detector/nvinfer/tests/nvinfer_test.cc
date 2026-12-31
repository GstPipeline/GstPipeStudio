// nvinfer_test.cc – detector.nvinfer: the C++ it writes is built and called
// with what detectors give, and reads the same boxes as detector.reading does;
// the numbers it hands back; the settings file.
// SPDX-License-Identifier: MIT
#include "detector/nvinfer/nvinfer.h"

#include <dlfcn.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include "detector/nvinfer/tests/deepstream/sources/includes/nvdsinfer_custom_impl.h"
#include "detector/reading/reading.h"
#include "detector/reading/tests/answers.h"
#include "os/files/files.h"
#include "os/toolchain/toolchain.h"
#include "testing/check.h"

namespace {

namespace os = gps::os;
using namespace gps::detector;           // NOLINT(google-build-using-namespace)
using namespace gps::detector::testing;  // NOLINT(google-build-using-namespace)
using gps::testing::Contains;

// The function of this C++ file, built by the project that goes with it.
GpsParse Built(const std::string& folder, const std::string& name,
               const std::string& code) {
  GPS_CHECK(!os::WriteFileAtomic(folder + "/" + name + ".cpp", code));
  GPS_CHECK(
      !os::WriteFileAtomic(folder + "/CMakeLists.txt", ProjectText(name)));
  const char* const stand_in = std::getenv("GPS_STAND_IN");
  const os::BuildResult built = os::Build(
      {folder, folder + "/build", {{"DEEPSTREAM", stand_in}}, {}}, {}, {});
  GPS_CHECK_EQ(os::WhyFailed(built), std::string());
  for (const os::Diagnostic& d : built.diagnostics) {
    GPS_CHECK_EQ(d.file + ":" + std::to_string(d.line) + ": " + d.message, "");
  }
  void* const library =
      dlopen((folder + "/lib" + name + ".so").c_str(), RTLD_NOW);
  GPS_CHECK(library != nullptr);
  if (library == nullptr) return nullptr;
  return reinterpret_cast<GpsParse>(dlsym(library, FunctionOf(name).c_str()));
}

std::vector<NvDsInferLayerInfo> LayersOf(Answer& answer,
                                         std::vector<std::vector<int>>& whole) {
  std::vector<NvDsInferLayerInfo> layers;
  whole.resize(answer.size());
  for (std::size_t i = 0; i < answer.size(); ++i) {
    Tensor& tensor = answer[i];
    NvDsInferLayerInfo layer;
    layer.layerName = tensor.name.c_str();
    layer.buffer = tensor.values.data();
    if (tensor.name == "labels") {  // numbers of classes come as whole ones
      whole[i].assign(tensor.values.begin(), tensor.values.end());
      layer.dataType = INT32;
      layer.buffer = whole[i].data();
    }
    layer.inferDims.numDims = static_cast<unsigned>(tensor.dims.size());
    std::ranges::copy(tensor.dims, layer.inferDims.d);
    layer.inferDims.numElements = static_cast<unsigned>(tensor.values.size());
    layers.push_back(layer);
  }
  return layers;
}

const NvDsInferNetworkInfo kNetwork{640, 480, 3};

void ReadsTheSame(const std::string& name, Answer answer) {
  const auto read = ReadingOf({answer}, kClasses, kPicture);
  GPS_CHECK(std::holds_alternative<Reading>(read));
  const Reading& reading = std::get<Reading>(read);
  const os::TempFolder folder("gps-nvinfer");
  const GpsParse parse =
      Built(folder.path(), name, ParserText(name, reading, InWords(reading)));
  GPS_CHECK(parse != nullptr);
  if (parse == nullptr) return;

  std::vector<std::vector<int>> whole;
  const std::vector<NvDsInferLayerInfo> layers = LayersOf(answer, whole);
  std::vector<NvDsInferObjectDetectionInfo> objects;
  // The second class has a threshold of its own, which the car does not reach.
  for (const float least : {0.25F, 0.8F}) {
    objects.clear();
    GPS_CHECK(parse(layers, kNetwork, {{0.25F, least, 0.25F}}, objects));
    std::vector<Thing> expected = ThingsIn(answer, reading, kPicture, 0.25);
    if (least > 0.5F) expected.pop_back();
    if (reading.repeated) {  // nvinfer keeps one of each: as many times
      GPS_CHECK_EQ(objects.size(),
                   expected.size() * static_cast<std::size_t>(reading.things) /
                       Things().size());
      continue;
    }
    GPS_CHECK_EQ(objects.size(), expected.size());
    for (std::size_t i = 0; i < std::min(objects.size(), expected.size());
         ++i) {
      const NvDsInferObjectDetectionInfo& o = objects[i];
      const Thing& t = expected[i];
      GPS_CHECK(static_cast<int>(o.classId) == t.of_class &&
                std::abs(o.detectionConfidence - t.score) < 0.001 &&
                std::abs(o.left - t.left) < 0.01 &&
                std::abs(o.top - t.top) < 0.01 &&
                std::abs(o.width - t.width) < 0.01 &&
                std::abs(o.height - t.height) < 0.01);
    }
  }
  objects.clear();
  GPS_CHECK(!parse({}, kNetwork, {{0.25F, 0.25F, 0.25F}}, objects));
}

void HandsBack() {
  const os::TempFolder folder("gps-nvinfer");
  const std::string file = folder.path() + "/numbers \"of it\"";
  const GpsParse look = Built(folder.path(), "look", LookText("look", file));
  GPS_CHECK(look != nullptr);
  if (look == nullptr) return;
  Answer first = ThreeTables(), second = ThreeTables();
  second[2].values[0] = 0.5F;
  std::vector<std::vector<int>> whole;
  std::vector<NvDsInferObjectDetectionInfo> objects;
  GPS_CHECK(look(LayersOf(first, whole), kNetwork, {}, objects));
  GPS_CHECK(look(LayersOf(second, whole), kNetwork, {}, objects));
  GPS_CHECK(objects.empty());
  const std::string bytes = os::ReadFile(file).value_or("");
  const auto answers = AnswersIn(bytes);
  GPS_CHECK(answers && answers->size() == 2);
  if (!answers || answers->size() != 2) return;
  for (std::size_t i = 0; i < first.size(); ++i) {
    GPS_CHECK_EQ((*answers)[0][i].name, first[i].name);
    GPS_CHECK((*answers)[0][i].dims == first[i].dims);
    GPS_CHECK((*answers)[0][i].values == first[i].values);
    GPS_CHECK((*answers)[1][i].values == second[i].values);
  }
  // Cut off while it was written: what is whole counts.
  const auto cut = AnswersIn(bytes.substr(0, bytes.size() - 3));
  GPS_CHECK(cut && cut->size() == 1);
  GPS_CHECK(!AnswersIn("1\n1 1 2 half\n1234"));
  GPS_CHECK(AnswersIn("") && AnswersIn("")->empty());
}

void Settings() {
  Setup setup;
  setup.onnx = "../helmet.onnx";
  setup.engine = "../helmet.onnx_b1_gpu0_fp16.engine";
  setup.labels = "labels.txt";
  setup.library = "libhelmet.so";
  setup.function = FunctionOf("helmet_v2");
  setup.picture = {640, 480};
  setup.classes = 3;
  setup.preparation = Preparations().front();
  const auto has = [&setup](const char* line) {
    return Contains("\n" + SettingsText(setup),
                    "\n" + std::string(line) + "\n");
  };
  for (const char* line :
       {"onnx-file=../helmet.onnx",
        "model-engine-file=../helmet.onnx_b1_gpu0_fp16.engine",
        "infer-dims=3;480;640", "net-scale-factor=0.00392156862745",
        "model-color-format=0", "num-detected-classes=3",
        "labelfile-path=labels.txt", "custom-lib-path=libhelmet.so",
        "parse-bbox-func-name=GpsParseHelmetV2", "cluster-mode=4",
        "pre-cluster-threshold=0.25"}) {
    GPS_CHECK(has(line));
  }
  GPS_CHECK(!Contains(SettingsText(setup), "offsets="));
  GPS_CHECK(!Contains(SettingsText(setup), "nms-iou-threshold"));
  setup.repeated = true;
  setup.preparation = Preparations().at(1);
  GPS_CHECK(has("offsets=123.675;116.28;103.53") && has("cluster-mode=2") &&
            has("nms-iou-threshold=0.45"));
  // The usual one is asked first, and large numbers last.
  GPS_CHECK(!IsLarge(Preparations().front()) && IsLarge(Preparations().back()));
  GPS_CHECK(std::ranges::is_partitioned(
      Preparations(), [](const auto& way) { return !IsLarge(way); }));
}

}  // namespace

int main() {
  Settings();
  HandsBack();
  ReadsTheSame("numbers_first", NumbersFirst(8400));
  ReadsTheSame("once", OnceEach());
  ReadsTheSame("two", TwoTables());
  ReadsTheSame("three", ThreeTables());
  ReadsTheSame("any", ThingThenClass());
  return gps::testing::Finish("nvinfer_test");
}
