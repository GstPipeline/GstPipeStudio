// deepstream_check_test.cc – pre-run checks for nvinfer, nvtracker,
// nvstreammux and nvmultistreamtiler without touching user files.
// SPDX-License-Identifier: MIT
#include <cstdio>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::engine::CheckDeepStream;
using gps::engine::Diagnostic;
using gps::model::Plan;
using gps::testing::Contains;

int main() {
  const gps::os::TempFolder dir("gps-ds-check");
  const std::string cfg = dir.path() + "/pgie.txt";
  const std::string onnx = dir.path() + "/model.onnx";
  const std::string labels = dir.path() + "/labels.txt";

  std::puts("-- missing nvinfer config-file-path is an error");
  Plan p;
  p.elements = {{"infer", "nvinfer", {{"config-file-path", cfg}}, {}}};
  auto found = CheckDeepStream(p);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(found[0].is_error &&
            Contains(found[0].message, "config-file-path"));

  std::puts("-- missing engine with existing onnx-file is a non-blocking note");
  GPS_CHECK(!gps::os::WriteFileAtomic(onnx, "onnx"));
  GPS_CHECK(!gps::os::WriteFileAtomic(labels, "car\n"));
  GPS_CHECK(!gps::os::WriteFileAtomic(cfg,
                                      "[property]\n"
                                      "onnx-file=model.onnx\n"
                                      "model-engine-file=model_b1.engine\n"
                                      "labelfile-path=labels.txt\n"));
  found = CheckDeepStream(p);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(!found[0].is_error &&
            Contains(found[0].message, "TensorRT engine") &&
            Contains(found[0].message, "model.onnx"));

  std::puts("-- missing both engine and source model is an error");
  GPS_CHECK(!gps::os::WriteFileAtomic(cfg,
                                      "[property]\n"
                                      "onnx-file=missing.onnx\n"
                                      "model-engine-file=missing.engine\n"));
  found = CheckDeepStream(p);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(found[0].is_error && Contains(found[0].message, "source model"));

  std::puts("-- nvtracker missing ll-lib-file and ll-config-file");
  Plan trk;
  trk.elements = {{"t",
                   "nvtracker",
                   {{"ll-lib-file", dir.path() + "/no.so"},
                    {"ll-config-file", dir.path() + "/no.yml"}},
                   {}}};
  found = CheckDeepStream(trk);
  GPS_CHECK_EQ(found.size(), 2U);
  GPS_CHECK(found[0].is_error && found[1].is_error);

  std::puts("-- nvstreammux batch-size, live-source, and tiler grid");
  Plan multi;
  multi.elements = {
      {"cam1", "rtspsrc", {}, {}},
      {"cam2", "rtspsrc", {}, {}},
      {"cam3", "rtspsrc", {}, {}},
      {"mux", "nvstreammux", {{"batch-size", "2"}}, {}},
      {"tile", "nvmultistreamtiler", {{"rows", "1"}, {"columns", "2"}}, {}},
  };
  multi.links = {
      {{"cam1", "src", -1}, {"mux", "sink_0"}, "", {}},
      {{"cam2", "src", -1}, {"mux", "sink_1"}, "", {}},
      {{"cam3", "src", -1}, {"mux", "sink_2"}, "", {}},
      {{"mux", "src", -1}, {"tile", "sink"}, "", {}},
  };
  found = CheckDeepStream(multi);
  GPS_CHECK_EQ(found.size(), 3U);
  GPS_CHECK(!found[0].is_error && Contains(found[0].message, "batch-size=3"));
  GPS_CHECK(!found[1].is_error &&
            Contains(found[1].message, "live-source=true"));
  GPS_CHECK(!found[2].is_error && Contains(found[2].message, "1x2 = 2"));

  std::puts("-- a file played by its address is no live camera; a camera is");
  Plan played;
  played.elements = {
      {"a", "nvurisrcbin", {{"uri", "file:///x/street.mp4"}}, {}},
      {"mux", "nvstreammux", {{"batch-size", "1"}}, {}},
  };
  played.links = {{{"a", "src", -1}, {"mux", "sink_0"}, "", {}}};
  GPS_CHECK(CheckDeepStream(played).empty());
  played.elements[0].props["uri"] = "rtsp://10.0.0.5/a";
  found = CheckDeepStream(played);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "live-source"));
  played.elements[0] = {"a",
                        "nvmultiurisrcbin",
                        {{"uri-list", "file:///x/a.mp4, file:///x/b.mp4"}},
                        {}};
  played.elements[1].props["batch-size"] = "2";
  GPS_CHECK(CheckDeepStream(played).empty());
  played.elements[0].props["uri-list"] = "file:///x/a.mp4,rtsp://10.0.0.5/a";
  found = CheckDeepStream(played);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "live-source"));

  std::puts("-- where cameras come and go, and how many there may be");
  GPS_CHECK(!gps::engine::CameraDeskOf(multi));
  Plan shop;
  shop.elements = {
      {"cams", "nvmultiurisrcbin", {{"uri-list", "rtsp://a,rtsp://b"}}, {}},
      {"tile", "nvmultistreamtiler", {{"rows", "1"}, {"columns", "2"}}, {}},
  };
  shop.links = {{{"cams", "src", -1}, {"tile", "sink"}, "", {}}};
  auto desk = gps::engine::CameraDeskOf(shop);
  GPS_CHECK(desk && desk->element == "cams" && desk->now == 2 &&
            desk->room == 30 && desk->shown == 2 && desk->open);
  shop.elements[0].props["port"] = "0";
  shop.elements[0].props["max-batch-size"] = "1";
  desk = gps::engine::CameraDeskOf(shop);
  GPS_CHECK(desk && desk->room == 1 && !desk->open);

  std::puts("-- more cameras than room: nothing would come, and why is told");
  const auto held = gps::engine::HeldBack(shop);
  GPS_CHECK(held && held->is_error && held->element == "cams" &&
            Contains(held->message, "2 cameras and has room for 1") &&
            held->property == "max-batch-size" && held->value == "2");
  shop.elements[0].props["max-batch-size"] = "2";
  GPS_CHECK(!gps::engine::HeldBack(shop) && !gps::engine::HeldBack(multi));

  std::puts("-- a size that is not set is asked for by its name");
  const auto size = gps::engine::Plainly("Output width not set");
  GPS_CHECK(size && Contains(*size, "width and height"));
  GPS_CHECK(!gps::engine::Plainly("Resource not found"));

  std::puts("-- absent factories are skipped");
  GPS_CHECK(
      CheckDeepStream(p, {{"nvinfer", "", "", "not installed", ""}}).empty());

  return gps::testing::Finish("deepstream_check_test");
}
