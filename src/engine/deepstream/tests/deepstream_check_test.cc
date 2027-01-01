// deepstream_check_test.cc – pre-run checks for nvinfer, nvtracker,
// nvstreammux and nvmultistreamtiler without touching user files.
// SPDX-License-Identifier: MIT
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "engine/metadata/metadata.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::engine::CheckDeepStream;
using gps::engine::Diagnostic;
using gps::model::Plan;
using gps::testing::Contains;

gps::model::SrcPadKey Behind(const std::string& element) {
  return {element, "src", -1};
}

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
                                      "network-mode=1\n"
                                      "model-engine-file="
                                      "model.onnx_b1_gpu0_int8.engine\n"
                                      "labelfile-path=labels.txt\n"));
  found = CheckDeepStream(p);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(!found[0].is_error && Contains(found[0].message, "first start") &&
            Contains(found[0].message, "model.onnx_b1_gpu0_int8.engine") &&
            found[0].settings.empty());

  std::puts("-- a link to the model: what is made of it lies beside the model");
  const std::string runs = dir.path() + "/run42";
  GPS_CHECK(!gps::os::WriteFileAtomic(runs + "/best.onnx", "onnx"));
  const std::string latest = dir.path() + "/latest.onnx";
  GPS_CHECK_EQ(::symlink("run42/best.onnx", latest.c_str()), 0);
  const std::string linked = dir.path() + "/linked.txt";
  GPS_CHECK(!gps::os::WriteFileAtomic(
      linked,
      "[property]\nonnx-file=latest.onnx\nnetwork-mode=2\n"
      "model-engine-file=latest.onnx_b1_gpu0_fp16.engine\n"));
  p.elements[0].props["config-file-path"] = linked;
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "Every start") &&
            found[0].settings.size() == 1);
  p.elements[0].props["model-engine-file"] = found[0].settings.at(0).value;
  GPS_CHECK(found[0].settings.at(0).value.ends_with(
      "/run42/best.onnx_b1_gpu0_fp16.engine"));
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "first start"));
  p.elements[0].props.erase("model-engine-file");

  std::puts("-- the model itself, where its settings belong");
  p.elements[0].props["config-file-path"] = onnx;
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && found[0].is_error &&
            Contains(found[0].message, "gps-model " + onnx));
  p.elements[0].props["config-file-path"] = cfg;

  std::puts("-- an engine under a name DeepStream never writes, or none named");
  p.elements[0].props["batch-size"] = "4";  // over the file's
  found = CheckDeepStream(p);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(!found[0].is_error && Contains(found[0].message, "Every start"));
  const std::vector<gps::engine::Setting> cure{
      {"model-engine-file", onnx + "_b4_gpu0_int8.engine"}};
  GPS_CHECK(found[0].settings == cure);
  p.elements[0].props["model-engine-file"] = cure[0].value;
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "first start"));
  p.elements[0].props.erase("model-engine-file");
  GPS_CHECK(
      !gps::os::WriteFileAtomic(cfg, "[property]\nonnx-file=model.onnx\n"));
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "is not set") &&
            found[0].settings[0].value == onnx + "_b4_gpu0_fp32.engine");

  std::puts("-- the engine of a model that has changed since");
  const std::string engine = onnx + "_b4_gpu0_fp32.engine";
  p.elements[0].props["model-engine-file"] = engine;
  GPS_CHECK(!gps::os::WriteFileAtomic(engine, "ready"));
  GPS_CHECK(CheckDeepStream(p).empty());
  gps::os::SetWrittenAt(engine, gps::os::WrittenAt(onnx) - 60);
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            Contains(found[0].message, "model.onnx is newer than"));
  p.elements[0].props.erase("model-engine-file");
  p.elements[0].props.erase("batch-size");
  // A model in a folder that is not one's own, as DeepStream's samples are.
  GPS_CHECK(
      !gps::os::WriteFileAtomic(cfg, "[property]\nonnx-file=/etc/hostname\n"));
  found = CheckDeepStream(p);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            Contains(found[0].message, "to a folder of yours"));

  std::puts("-- missing both engine and source model is an error");
  GPS_CHECK(!gps::os::WriteFileAtomic(cfg,
                                      "[property]\n"
                                      "onnx-file=missing.onnx\n"
                                      "model-engine-file=missing.engine\n"));
  found = CheckDeepStream(p);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK(found[0].is_error);
  GPS_CHECK_EQ(found[0].message, "onnx-file \"missing.onnx\" was not found.");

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
  played.elements[0].props["port"] = "127.0.0.1:0";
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
            desk->room == 30 && desk->shown == 2);
  shop.elements[0].props["max-batch-size"] = "1";
  desk = gps::engine::CameraDeskOf(shop);
  GPS_CHECK(desk && desk->room == 1 && desk->now == 2);
  // More than that to begin with: it shows them all.
  shop.elements[0].props["port"] = "127.0.0.1:0";
  shop.elements[0].props["rtsp-reconnect-interval"] = "5";
  GPS_CHECK(CheckDeepStream(shop).empty());

  std::puts("-- it names one thing at a time, and is told all it lacks");
  Plan mux;
  mux.elements = {{"a", "nvurisrcbin", {}, {}},
                  {"b", "nvurisrcbin", {}, {}},
                  {"m", "nvstreammux", {}, {}},
                  {"t", "nvtracker", {}, {}}};
  mux.links = {{{"a", "vsrc_%u", 0}, {"m", "sink_0"}, "", {}},
               {{"b", "vsrc_%u", 0}, {"m", "sink_1"}, "", {}}};
  using Settings = std::vector<gps::engine::Setting>;
  auto asks = gps::engine::AsksFor(mux, "m", "Batch size not set");
  GPS_CHECK(asks && asks->settings == Settings({{"batch-size", "2"},
                                                {"width", "1920"},
                                                {"height", "1080"}}));
  GPS_CHECK(asks && Contains(asks->message,
                             "batch-size to 2, width to 1920 and height to "));
  mux.elements[2].props = {{"batch-size", "4"}, {"width", "640"}};
  asks = gps::engine::AsksFor(mux, "m", "Output height not set");
  GPS_CHECK(asks && asks->settings == Settings({{"height", "1080"}}));
  GPS_CHECK(!gps::engine::AsksFor(mux, "a", "No URI specified to play from."));
  // Silent, and the library it needs has one place where DeepStream is.
  asks = gps::engine::AsksFor(mux, "t", "");
  GPS_CHECK(asks && asks->settings.size() == 1 &&
            asks->settings[0].property == "ll-lib-file");
  mux.elements[3].props = {{"ll-lib-file", "mine.so"}};
  GPS_CHECK(!gps::engine::AsksFor(mux, "t", ""));
  // Whoever puts one in is told it before.
  GPS_CHECK(
      gps::engine::NeededBy("nvstreammux") ==
      Settings({{"batch-size", "1"}, {"width", "1920"}, {"height", "1080"}}));
  const Settings needed = gps::engine::NeededBy("nvtracker");
  GPS_CHECK(needed.empty() ? asks->settings[0].value.empty()
                           : needed == asks->settings);
  GPS_CHECK(gps::engine::NeededBy("queue").empty());

  std::puts("-- everyone on the network could add a camera");
  shop.elements[0].props.erase("port");
  found = CheckDeepStream(shop);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            Contains(found[0].message, "no password") &&
            found[0].settings == Settings({{"port", "127.0.0.1:0"}}));
  shop.elements[0].props["port"] = "9000";  // the number stays
  found = CheckDeepStream(shop);
  GPS_CHECK(found.size() == 1 &&
            found[0].settings == Settings({{"port", "127.0.0.1:9000"}}));
  for (const char* port : {"127.0.0.1:9000", "0.0.0.0:9000", "127.0.0.1:0"}) {
    shop.elements[0].props["port"] = port;  // said on purpose
    GPS_CHECK(CheckDeepStream(shop).empty());
  }
  std::puts("-- one network camera that goes ends them all");
  shop.elements[0].props["uri-list"] = "rtsp://a/1,rtsp://b/1";
  shop.elements[0].props.erase("rtsp-reconnect-interval");
  found = CheckDeepStream(shop);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            Contains(found[0].message, "all of them stop") &&
            found[0].settings == Settings({{"rtsp-reconnect-interval", "5"}}));
  GPS_CHECK(gps::engine::AskingAgain(shop).empty());
  shop.elements[0].props["rtsp-reconnect-interval"] = "5";
  GPS_CHECK(CheckDeepStream(shop).empty());
  GPS_CHECK(gps::engine::AskingAgain(shop) ==
            std::vector<std::string>{shop.elements[0].name});
  shop.elements[0].props["rtsp-reconnect-interval"] = "0";
  shop.elements[0].props["uri-list"] = "rtsp://a/1,file:///b.mp4";
  GPS_CHECK(CheckDeepStream(shop).empty());  // there is nobody to play on
  std::puts("-- one that is off keeps the others dark, where each has its end");
  Plan each;
  each.elements = {
      {"cams",
       "nvmultiurisrcbin",
       {{"uri-list", "rtsp://a/1,rtsp://b/1"},
        {"port", "127.0.0.1:0"},
        {"rtsp-reconnect-interval", "5"}},
       {}},
      {"apart", "nvstreamdemux", {}, {}},
      {"one", "nv3dsink", {}, {}},
      {"two", "nv3dsink", {}, {}},
  };
  each.links = {{{"cams", "src", -1}, {"apart", "sink"}, "", {}},
                {{"apart", "src_%u", 0}, {"one", "sink"}, "", {}},
                {{"apart", "src_%u", 1}, {"two", "sink"}, "", {}}};
  found = CheckDeepStream(each);
  GPS_CHECK(found.size() == 1 && found[0].element == "one" &&
            !found[0].is_error && Contains(found[0].message, "keeps all") &&
            found[0].settings == Settings({{"async", "false"}}));
  each.elements[2].props["async"] = "false";
  found = CheckDeepStream(each);
  GPS_CHECK(found.size() == 1 && found[0].element == "two");
  each.elements[3].props["async"] = "false";
  GPS_CHECK(CheckDeepStream(each).empty());
  each.elements[3].props.erase("async");  // all in one picture: it plays
  each.elements[1].factory = "nvmultistreamtiler";
  GPS_CHECK(CheckDeepStream(each).empty());
  std::puts("-- so it is with a box for each camera, joined or not");
  Plan two;
  two.elements = {
      {"left",
       "nvurisrcbin",
       {{"uri", "rtsp://a/1"}, {"rtsp-reconnect-interval", "5"}},
       {}},
      {"right",
       "nvurisrcbin",
       {{"uri", "rtsp://b/1"}, {"rtsp-reconnect-interval", "5"}},
       {}},
      {"one", "nv3dsink", {}, {}},
      {"two", "nv3dsink", {{"async", "false"}}, {}},
  };
  two.links = {{{"left", "vsrc_%u", 0}, {"one", "sink"}, "", {}},
               {{"right", "vsrc_%u", 0}, {"two", "sink"}, "", {}}};
  found = CheckDeepStream(two);
  GPS_CHECK(found.size() == 1 && found[0].element == "one" &&
            Contains(found[0].message, "keeps all"));
  two.elements.push_back(
      {"mux", "nvstreammux", {{"batch-size", "2"}, {"live-source", "1"}}, {}});
  two.elements.push_back({"apart", "nvstreamdemux", {}, {}});
  two.links = {{{"left", "vsrc_%u", 0}, {"mux", "sink_%u"}, "", {}},
               {{"right", "vsrc_%u", 0}, {"mux", "sink_%u"}, "", {}},
               {{"mux", "src", -1}, {"apart", "sink"}, "", {}},
               {{"apart", "src_%u", 0}, {"one", "sink"}, "", {}},
               {{"apart", "src_%u", 1}, {"two", "sink"}, "", {}}};
  found = CheckDeepStream(two);
  GPS_CHECK(found.size() == 1 && found[0].element == "one" &&
            Contains(found[0].message, "keeps all"));
  two.elements[1].props["uri"] = "file:///b.mp4";  // one camera and a file
  GPS_CHECK(CheckDeepStream(two).empty());
  std::puts("-- the camera that ended it is named");
  auto gone =
      gps::engine::WhyItFailed(shop, shop.elements[0].name, {}, "rtsp://a/1");
  GPS_CHECK(gone && Contains(gone->message, "The camera rtsp://a/1 is gone") &&
            gone->settings.size() == 1);
  GPS_CHECK(!gps::engine::WhyItFailed(shop, shop.elements[0].name, {}, ""));
  std::puts("-- without its server it loses its start");
  shop.elements[0].props["port"] = "0";
  found = CheckDeepStream(shop);
  GPS_CHECK(found.size() == 1 && Contains(found[0].message, "shows nothing") &&
            found[0].settings == Settings({{"port", "127.0.0.1:0"}}));
  std::puts("-- a check stays off the port of the program that plays");
  shop.elements[0].props["port"] = "9000";
  GPS_CHECK_EQ(gps::engine::WithFreeDoor(shop).elements[0].props.at("port"),
               "127.0.0.1:0");
  GPS_CHECK(gps::engine::WithFreeDoor(multi) == multi);

  std::puts("-- settings that speak of a model or a class that is not there");
  const auto write = [&dir](const char* name, const std::string& text) {
    GPS_CHECK(!gps::os::WriteFileAtomic(dir.path() + "/" + name, text));
    return dir.path() + "/" + name;
  };
  write("four.txt", "car\nbicycle\nperson\nroad_sign\n");
  const std::string rules = write("lines.txt",
                                  "[property]\nenable=1\n"
                                  "[line-crossing-stream-0]\nenable=1\n"
                                  "line-crossing-In=1;2;3;4;5;6;7;8\n"
                                  "class-id=2\n"
                                  "[roi-filtering-stream-1]\nenable=0\n"
                                  "class-id=9\n");
  Plan row;
  row.elements = {
      {"first",
       "nvinfer",
       {{"config-file-path",
         write("first.txt",
               "[property]\ngie-unique-id=1\nnum-detected-classes=4\n"
               "labelfile-path=four.txt\nfilter-out-class-ids=0;1;3\n"
               "[class-attrs-all]\npre-cluster-threshold=0.99\n")}},
       {}},
      {"second",
       "nvinfer",
       {{"config-file-path",
         write("second.yml",
               "property:\n  gie-unique-id: 2\n  process-mode: 2\n"
               "  operate-on-gie-id: 1  # the first\n"
               "  num-detected-classes: 1\n")}},
       {}},
      {"follow", "nvtracker", {}, {}},
      {"count", "nvdsanalytics", {{"config-file", rules}}, {}},
  };
  row.links = {{{"first", "src", -1}, {"second", "sink"}, "", {}},
               {{"second", "src", -1}, {"follow", "sink"}, "", {}},
               {{"follow", "src", -1}, {"count", "sink"}, "", {}}};
  // A threshold is the developer's own: nothing is said of it.
  GPS_CHECK(CheckDeepStream(row).empty());

  Plan wrong = row;
  wrong.elements[1].props["infer-on-gie-id"] = "5";
  found = CheckDeepStream(wrong);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            Contains(found[0].message, "model 5") &&
            found[0].settings == Settings({{"infer-on-gie-id", "1"}}));
  wrong.elements[1].props["infer-on-gie-id"] = "-1";  // on what any found
  GPS_CHECK(CheckDeepStream(wrong).empty());
  wrong.elements[1].props["unique-id"] = "1";
  found = CheckDeepStream(wrong);
  GPS_CHECK(found.size() == 1 &&
            Contains(found[0].message, "second and first are both number 1"));

  const auto read = gps::engine::ReadingsAsSet(row);
  GPS_CHECK(read.size() == 2 && read[0].element == "second" &&
            read[0].mark == gps::engine::Mark::kFound &&
            read[1].element == "count" &&
            read[1].mark == gps::engine::Mark::kFollowed &&
            read[1].what == "who crosses a line");

  wrong = row;
  write("lines.txt",
        "[roi-filtering-stream-0]\nenable=1\nroi-A=1;1;2;2;3;3\n"
        "class-id=3\n[roi-filtering-stream-1]\nenable=1\nclass-id=-1\n");
  found = CheckDeepStream(wrong);
  GPS_CHECK(found.size() == 1 && found[0].element == "count" &&
            Contains(found[0].message,
                     "class 3 (road_sign) in [roi-filtering-stream-0]") &&
            Contains(found[0].message, "2 (person)"));

  wrong.elements[3].props["config-file"] = dir.path() + "/none.txt";
  found = CheckDeepStream(wrong);
  GPS_CHECK(found.size() == 1 && found[0].is_error &&
            Contains(found[0].message, "was not found"));

  std::puts("-- a network camera by its number, without who one is there");
  const Plan::Element listed{
      "cams",
      "nvmultiurisrcbin",
      {{"uri-list", "file:///a.mp4,rtsp://ana:geheim@lobby/live,rtsp://door"}},
      {}};
  const std::map<std::int64_t, std::string> named{{1, "rtsp://lobby/live"},
                                                  {2, "rtsp://door"}};
  GPS_CHECK(gps::engine::NetworkCamerasOf(listed) == named);
  const Plan::Element other{"r", "rtspsrc", {{"location", "rtsp://a"}}, {}};
  GPS_CHECK(gps::engine::NetworkCamerasOf(other).empty());

  std::puts("-- a batch of cameras changed as it is crashes at the end");
  Plan ends;
  ends.elements = {{"cams", "nvmultiurisrcbin", {{"port", "127.0.0.1:0"}}, {}},
                   {"find", "nvinfer", {}, {}},
                   {"grid", "nvmultistreamtiler", {}, {}},
                   {"change", "nvvideoconvert", {}, {}}};
  ends.links = {{{"cams", "src", -1}, {"find", "sink"}, "", {}},
                {{"find", "src", -1}, {"change", "sink"}, "", {}}};
  found = CheckDeepStream(ends);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            found[0].element == "change" && found[0].behind == Behind("find") &&
            found[0].between ==
                std::vector<std::string>{"nvmultistreamtiler"} &&
            Contains(found[0].message, "change gets the pictures"));
  ends.links[1].sink = {"grid", "sink"};
  ends.links.push_back({{"grid", "src", -1}, {"change", "sink"}, "", {}});
  GPS_CHECK(CheckDeepStream(ends).empty());

  std::puts("-- an mp4 behind the cameras is never finished");
  Plan kept;
  kept.elements = {{"cams", "nvmultiurisrcbin", {{"port", "127.0.0.1:0"}}, {}},
                   {"grid", "nvmultistreamtiler", {}, {}},
                   {"compress", "nvv4l2h264enc", {}, {}},
                   {"parse", "h264parse", {}, {}},
                   {"film", "mp4mux", {}, {}}};
  for (std::size_t i = 1; i < kept.elements.size(); ++i) {
    kept.links.push_back({{kept.elements[i - 1].name, "src", -1},
                          {kept.elements[i].name, "sink"},
                          "",
                          {}});
  }
  found = CheckDeepStream(kept);
  GPS_CHECK(found.size() == 1 && !found[0].is_error &&
            found[0].element == "film" && found[0].behind == Behind("grid") &&
            found[0].between == std::vector<std::string>{"videorate"} &&
            Contains(found[0].message, "The recording of film cannot be"));
  for (const char* fine : {"matroskamux", "mpegtsmux"}) {
    kept.elements[4].factory = fine;
    GPS_CHECK(CheckDeepStream(kept).empty());
  }
  kept.elements[4].factory = "splitmuxsink";
  GPS_CHECK_EQ(CheckDeepStream(kept).size(), std::size_t{1});
  kept.elements[4].props["muxer-factory"] = "matroskamux";
  GPS_CHECK(CheckDeepStream(kept).empty());
  kept.elements[4] = {"film", "qtmux", {}, {}};
  GPS_CHECK_EQ(CheckDeepStream(kept).size(), std::size_t{1});
  kept.elements[1].factory = "nvstreamdemux";
  GPS_CHECK(CheckDeepStream(kept).empty());
  kept.elements[1].factory = "videorate";
  GPS_CHECK(CheckDeepStream(kept).empty());

  std::puts("-- a batch of cameras does not leave the card as one picture");
  Plan street;
  street.elements = {{"mux", "nvstreammux", {}, {}},
                     {"out", "nvvideoconvert", {}, {}},
                     {"k", "fakesink", {}, {}}};
  street.links = {{Behind("mux"), {"out", "sink"}, "", {}},
                  {Behind("out"), {"k", "sink"}, "", {}}};
  const auto failed = [&street](const std::string& in, const std::string& to,
                                const std::string& who = "out") {
    gps::engine::PadReport sink, src;
    sink.element = src.element = "out";
    src.is_src = true;
    sink.caps = in;
    src.caps = to;
    return gps::engine::WhyItFailed(street, who, {sink, src});
  };
  const std::string batch =
      "video/x-raw(memory:NVMM), format=(string)NV12, batch-size=(int)5";
  const std::string one = "video/x-raw(memory:NVMM), batch-size=(int)1";
  const std::string away = "video/x-raw, format=(string)BGRx";
  const auto why = failed(batch, away);
  GPS_CHECK(why && why->is_error && why->element == "out" &&
            Contains(why->message, "batches of 5") &&
            why->behind == Behind("mux") &&
            why->between == std::vector<std::string>{"nvmultistreamtiler"});
  if (why) {
    GPS_CHECK(why->settings == std::vector<gps::engine::Setting>(
                                   {{"columns", "3"}, {"rows", "2"}}));
  }
  GPS_CHECK(!failed(one, away) && !failed(batch, batch) &&
            !failed(batch, away, "k"));

  std::puts("-- a place for each camera");
  for (const auto& [cameras, columns, rows] :
       std::vector<std::tuple<int, int, int>>{
           {0, 1, 1}, {1, 1, 1}, {2, 2, 1}, {4, 2, 2}, {7, 3, 3}}) {
    const gps::engine::Grid grid = gps::engine::GridFor(cameras);
    GPS_CHECK_EQ(grid.columns, columns);
    GPS_CHECK_EQ(grid.rows, rows);
  }
  return gps::testing::Finish("deepstream_check_test");
}
