// sample_test.cc – detector.sample: DeepStream's detector copied to where its
// preparation can be kept, once.
// SPDX-License-Identifier: MIT
#include "detector/sample/sample.h"

#include <unistd.h>

#include <cstdio>
#include <string>

#include "os/files/files.h"
#include "testing/check.h"

namespace {

namespace os = gps::os;
using gps::detector::Sample;
using gps::detector::SampleIn;
using gps::testing::Contains;

// As 6.4 has it; a later version names an onnx-file.
constexpr const char* kTheirs = R"(# Theirs, and their words.
[property]
gpu-id=0
tlt-encoded-model=../../models/Primary_Detector/street.etlt
model-engine-file=../../models/Primary_Detector/street.etlt_b30_gpu0_int8.engine
labelfile-path=../../models/Primary_Detector/labels.txt
batch-size=30
network-mode=1
output-blob-names=output_cov/Sigmoid;output_bbox/BiasAdd

[class-attrs-all]
pre-cluster-threshold=0.2
)";

}  // namespace

int main() {
  const os::TempFolder folder("gps-sample-test");
  const std::string installed = folder.path() + "/deepstream-6.4";
  const std::string models = installed + "/samples/models/Primary_Detector";
  const std::string configs = installed + "/samples/configs/deepstream-app";
  const std::string deepstream = folder.path() + "/deepstream";
  GPS_CHECK_EQ(::symlink(installed.c_str(), deepstream.c_str()), 0);
  const std::string mine = folder.path() + "/mine";

  std::puts("-- not here");
  GPS_CHECK(!gps::detector::HasSample(deepstream));
  GPS_CHECK(Contains(std::get<std::string>(SampleIn(mine, deepstream)),
                     "config_infer_primary.txt is missing"));

  std::puts("-- copied, with what it names");
  GPS_CHECK(
      !os::WriteFileAtomic(configs + "/config_infer_primary.txt", kTheirs));
  GPS_CHECK(!os::WriteFileAtomic(models + "/street.etlt", "a model"));
  GPS_CHECK(!os::WriteFileAtomic(models + "/labels.txt", "car\nperson\n"));
  GPS_CHECK(gps::detector::HasSample(deepstream));
  const auto made = std::get<Sample>(SampleIn(mine, deepstream));
  GPS_CHECK_EQ(made.settings,
               mine + "/deepstream-6.4/config_infer_primary.txt");
  GPS_CHECK_EQ(made.video, "file://" + deepstream +
                               "/samples/streams/sample_1080p_h264.mp4");
  const std::string text = os::ReadFile(made.settings).value_or("");
  GPS_CHECK(
      text.starts_with("# Theirs, and their words.\n[property]\n"
                       "batch-size=1\n"));
  GPS_CHECK(Contains(text, "\ntlt-encoded-model=street.etlt\n"));
  GPS_CHECK(
      Contains(text, "\nmodel-engine-file=street.etlt_b1_gpu0_int8.engine\n"));
  GPS_CHECK(Contains(text, "\nlabelfile-path=labels.txt\n"));
  GPS_CHECK(!Contains(text, "batch-size=30") && !Contains(text, "../"));
  GPS_CHECK(Contains(text, "\noutput-blob-names=output_cov/Sigmoid;"));
  GPS_CHECK(Contains(text, "\n[class-attrs-all]\npre-cluster-threshold=0.2\n"));
  GPS_CHECK_EQ(os::ReadFile(mine + "/deepstream-6.4/street.etlt").value_or(""),
               "a model");

  std::puts("-- it is the person's then");
  GPS_CHECK(!os::WriteFileAtomic(made.settings, "changed"));
  GPS_CHECK_EQ(std::get<Sample>(SampleIn(mine, deepstream)).settings,
               made.settings);
  GPS_CHECK_EQ(os::ReadFile(made.settings).value_or(""), "changed");
  return gps::testing::Finish("sample_test");
}
