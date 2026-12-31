// fitting_test.cc – detector.fitting: what it asks for before anything is
// tried. The trying itself needs DeepStream: tests/deepstream.
// SPDX-License-Identifier: MIT
#include "detector/fitting/fitting.h"

#include <string>
#include <variant>
#include <vector>

#include "detector/onnx/tests/written.h"
#include "engine/api/tests/fake.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "testing/check.h"

using gps::detector::Fit;
using gps::detector::Request;
using Found = gps::detector::Way::Found;
using namespace gps::detector::testing;  // NOLINT(google-build-using-namespace)
using gps::testing::Contains;

int main() {
  const gps::os::TempFolder folder("gps-fitting");
  const std::string file = folder.path() + "/helmet v2.onnx";
  gps::testing::FakeEngine engine;
  engine.on_import = [](const std::string& /*launch*/) {
    return std::string("It was asked to play");
  };
  const auto why = [&engine](const Request& request) {
    const auto answer = Fit(engine, request, {}, {});
    const auto* said = std::get_if<std::string>(&answer);
    GPS_CHECK(said != nullptr);
    return said ? *said : std::string();
  };
  const auto holds = [&file](const std::string& in, const std::string& notes) {
    GPS_CHECK(!gps::os::WriteFileAtomic(
        file, Bytes(7, in + Slot(12, "out", 1, {1, 7, 8400})) + notes));
  };
  const std::string open = Slot(11, "images", 1, {1, 3, 0, 0});
  const std::string names =
      Note("names", "{0: 'helmet', 1: 'vest', 2: 'cone'}");

  GPS_CHECK_EQ(why({file}), "cannot read " + file);
  GPS_CHECK(!gps::os::WriteFileAtomic(file, "a text"));
  GPS_CHECK(Contains(why({file}), "This is no ONNX model"));

  holds(open + Slot(11, "text", 1, {1, 80, 512}), names);
  GPS_CHECK(Contains(why({file}), "text: float32, 1 × 80 × 512"));
  holds(open, names);
  GPS_CHECK(Contains(why({file}), "how large the model's picture is"));
  holds(open, "");
  Request sized{file};
  sized.picture = {640, 640};
  GPS_CHECK(Contains(why(sized), "the names of its classes"));

  sized.names = {"helmet", "vest", "cone"};
  const std::string then = why(sized);
  GPS_CHECK(Contains(then, "This needs NVIDIA DeepStream") ||
            Contains(then, "It was asked to play"));
  // The same, asked before anything is tried.
  const auto told = gps::detector::Ask(file);
  const auto* said = std::get_if<gps::detector::Told>(&told);
  GPS_CHECK(said != nullptr && said->names.empty() && said->picture.width == 0);
  holds(Slot(11, "images", 1, {1, 3, 480, 640}), names);
  const auto more = gps::detector::Ask(file);
  said = std::get_if<gps::detector::Told>(&more);
  GPS_CHECK(said != nullptr && said->names.size() == 3 &&
            said->picture.width == 640 && said->picture.height == 480);
  GPS_CHECK(std::holds_alternative<std::string>(
      gps::detector::Ask(folder.path() + "/none.onnx")));

  GPS_CHECK_EQ(gps::detector::InWords(std::vector<Found>{}), "nothing");
  GPS_CHECK_EQ(gps::detector::InWords({{"car", 187}, {"dog", 1}}),
               "187 × car, 1 × dog");
  GPS_CHECK_EQ(gps::detector::InWords(
                   {{"a", 9}, {"b", 8}, {"c", 7}, {"d", 6}, {"e", 5}}),
               "9 × a, 8 × b, 7 × c, 6 × d and 1 kind more");

  // Another way is taken: the settings file says so.
  gps::detector::Fitted fitted;
  fitted.settings = folder.path() + "/helmet.txt";
  fitted.ways = {{0, 2.5, {}, {}, "red first"}, {2, 1, {}, {}, "blue first"}};
  GPS_CHECK(!gps::detector::Take(fitted, 2) && fitted.preparation == 2);
  GPS_CHECK_EQ(gps::os::ReadFile(fitted.settings).value_or(""),
               std::string("blue first"));
  GPS_CHECK(gps::detector::Take(fitted, 1).has_value());

  // What a pipeline plays, not what it writes.
  gps::model::Plan plan;
  plan.elements = {{"out", "filesink", {{"location", "/tmp/out.mp4"}}, {}},
                   {"in", "filesrc", {{"location", "/tmp/a b.mp4"}}, {}}};
  plan.links = {{{"in", "src", -1}, {"out", "sink"}, "", {}}};
  GPS_CHECK_EQ(gps::detector::VideoOf(plan), "file:///tmp/a%20b.mp4");
  plan.elements[1] = {
      "in", "nvmultiurisrcbin", {{"uri-list", "rtsp://a,rtsp://b"}}, {}};
  GPS_CHECK_EQ(gps::detector::VideoOf(plan), "rtsp://a");
  plan.elements.pop_back();
  GPS_CHECK_EQ(gps::detector::VideoOf(plan), "");
  plan.elements.push_back({"find", "nvinfer", {}, {}});
  GPS_CHECK_EQ(gps::detector::WithoutModel(plan), "find");
  plan.elements.push_back(
      {"kind", "nvinfer", {{"config-file-path", "/x/kind.txt"}}, {}});
  GPS_CHECK_EQ(gps::detector::WithoutModel(plan), "find");
  plan.elements.push_back({"more", "nvinfer", {}, {}});
  GPS_CHECK_EQ(gps::detector::WithoutModel(plan), "");  // which of the two?
  GPS_CHECK(
      Contains(gps::detector::PipelineOf("/x/\"a\".txt", "rtsp://a"),
               "nvinfer config-file-path=\"/x/\\\"a\\\".txt\" ! nvdsosd"));
  return gps::testing::Finish("fitting_test");
}
