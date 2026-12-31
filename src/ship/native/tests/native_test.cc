// native_test.cc – ship.native: where an element is in the text, and whose a
// file is; with a catalog that is a stand-in. That the code runs is tested on
// gps-ship.
// SPDX-License-Identifier: MIT
#include "ship/native/native.h"

#include <cstdio>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/tests/fake.h"
#include "model/caps/caps.h"
#include "model/catalog/catalog.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "ship/package/package.h"
#include "testing/check.h"
#include "wire/wire.h"

namespace model = gps::model;
namespace os = gps::os;
namespace ship = gps::ship;
using gps::testing::Contains;

namespace {

std::vector<std::string> Split(const std::string& text) {
  std::vector<std::string> lines;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = text.find('\n', at);
    lines.push_back(text.substr(at, end - at));
    at = end == std::string::npos ? text.size() : end + 1;
  }
  return lines;
}

ship::Order Demo() {
  model::Plan plan;
  plan.elements = {{"cam", "videotestsrc", {{"pattern", "ball"}}, {}},
                   {"out", "fakesink", {}, {}}};
  plan.links = {{{"cam", "src", -1}, {"out", "sink"}, "", {}}};
  return {"demo", "", "", plan, {}};
}

}  // namespace

int main() {
  gps::testing::FakeEngine engine;
  engine.Knows("videotestsrc", "<src", {"pattern"});
  engine.Knows("fakesink", "sink", {"sync"});

  std::puts("-- the lines that make an element");
  for (const ship::Language language :
       {ship::Language::kPython, ship::Language::kCpp}) {
    const auto made = ship::CodeOf(engine, Demo(), language);
    GPS_CHECK(std::holds_alternative<ship::Code>(made));
    if (!std::holds_alternative<ship::Code>(made)) continue;
    GPS_CHECK_EQ(std::get<ship::Code>(made).needs, std::string("GStreamer"));
    const std::string& text = std::get<ship::Code>(made).files.front().text;
    const auto lines = Split(text);
    const ship::Lines cam = ship::LinesOf(text, language, "cam");
    GPS_CHECK(cam.first > 0 && cam.last >= cam.first);
    GPS_CHECK(Contains(lines[cam.first - 1], "\"cam\""));
    std::string all;
    for (int i = cam.first; i <= cam.last; ++i) all += lines[i - 1] + "\n";
    GPS_CHECK(Contains(all, "pattern") && Contains(all, "ball"));
    const ship::Lines out = ship::LinesOf(text, language, "out");
    GPS_CHECK(out.first == cam.last + 1 && out.last == out.first);
    GPS_CHECK(ship::LinesOf(text, language, "ca") == ship::Lines{});
  }

  std::puts("-- what a program can do, what it cannot, and where that is");
  ship::Order shop = Demo();
  shop.plan.params = {{"look", "cam", "pattern"}};
  shop.plan.elements.push_back(
      {"cams",
       "nvmultiurisrcbin",
       {{"uri-list", "file:///a,file:///b"}, {"max-batch-size", "2"}},
       {}});
  engine.Knows("nvmultiurisrcbin", "src", {"uri-list", "max-batch-size"});
  for (const ship::Language language :
       {ship::Language::kPython, ship::Language::kCpp}) {
    const auto made = ship::CodeOf(engine, shop, language);
    GPS_CHECK(std::holds_alternative<ship::Code>(made));
    if (!std::holds_alternative<ship::Code>(made)) continue;
    const ship::Code& code = std::get<ship::Code>(made);
    const auto lines = Split(code.files.front().text);
    GPS_CHECK(code.doors.size() >= 2);
    const ship::Door& look = code.doors[0];
    GPS_CHECK(look.name == "look" && look.element == "cam" && look.is_open);
    GPS_CHECK(look.lines.first > 0 && look.lines.last > look.lines.first);
    GPS_CHECK(Contains(lines[look.lines.last - 1], "return") ||
              Contains(lines[look.lines.last - 1], "}"));
    const ship::Door& going = code.doors[2];
    GPS_CHECK(going.name == "on_camera" && !going.is_open &&
              Contains(going.words, "rtsp-reconnect-interval of cams is 0"));
    GPS_CHECK(!Contains(code.files.front().text, "on_camera"));
    GPS_CHECK(!Contains(code.files.front().text, "timeout_add"));
    const ship::Door& cameras = code.doors[1];
    GPS_CHECK(cameras.kind == ship::Door::Kind::kCameras && !cameras.is_open);
    GPS_CHECK(Contains(cameras.words, "max-batch-size is 2"));
    std::string all;
    for (int i = cameras.lines.first; i <= cameras.lines.last; ++i) {
      all += lines[i - 1] + "\n";
    }
    GPS_CHECK(Contains(all, "add_camera(") && Contains(all, "room for 2"));
    // It never comes back when it is stopped while its cameras go.
    GPS_CHECK(Contains(code.files.front().text, "stream-remove"));
    GPS_CHECK(!Contains(code.files.front().text, "@GO@"));
    // No port is drawn: a free one, for DeepStream ends a second program that
    // wants the same.
    GPS_CHECK(Contains(code.files.front().text, "find_door()"));
    GPS_CHECK(!Contains(code.files.front().text, "@DOOR@"));
  }

  std::puts(
      "-- a camera that goes is asked again, and the program hears of it");
  ship::Order asking = shop;
  asking.plan.elements.back().props["rtsp-reconnect-interval"] = "5";
  engine.Knows("nvmultiurisrcbin", "src",
               {"uri-list", "max-batch-size", "rtsp-reconnect-interval"});
  for (const ship::Language language :
       {ship::Language::kPython, ship::Language::kCpp}) {
    const auto made = ship::CodeOf(engine, asking, language);
    GPS_CHECK(std::holds_alternative<ship::Code>(made));
    if (!std::holds_alternative<ship::Code>(made)) continue;
    const ship::Code& code = std::get<ship::Code>(made);
    const std::string& text = code.files.front().text;
    const ship::Door& going = code.doors[2];
    GPS_CHECK(going.name == "on_camera" && going.is_open);
    const auto lines = Split(text);
    std::string its;
    for (int i = going.lines.first; i > 0 && i <= going.lines.last; ++i) {
      its += lines[i - 1] + "\n";
    }
    GPS_CHECK(Contains(its, "on_camera(") && Contains(its, "network-camera"));
    // DeepStream does it in GLib's main loop, and keeps the end to itself.
    GPS_CHECK(Contains(text, "timeout_add_seconds") &&
              Contains(text, "end_cameras()") && Contains(text, "\"cams\""));
    for (const char* blank : {"@END@", "@EACH@", "@WARNING@", "@SENT@",
                              "@ASKING@", "@CAMERAS@", "@ROOM@"}) {
      GPS_CHECK(!Contains(text, blank));
    }
  }

  std::puts("-- only this computer adds cameras, whatever port is drawn");
  for (const auto& [port, door] :
       std::map<std::string, std::string>{{"0", ""},
                                          {"127.0.0.1:0", ""},
                                          {"8000", "127.0.0.1:8000"},
                                          {"0.0.0.0:8000", "0.0.0.0:8000"}}) {
    ship::Order cams = shop;
    cams.plan.elements.back().props["port"] = port;
    const auto made = ship::CodeOf(engine, cams, ship::Language::kPython);
    const std::string text = std::get<ship::Code>(made).files.front().text;
    GPS_CHECK_EQ(Contains(text, "find_door()"), door.empty());
    GPS_CHECK_EQ(Contains(text, "\"port\": \"" + door + "\""), !door.empty());
  }

  std::puts("-- what the models find is heard behind the last of them");
  ship::Order seen = Demo();
  seen.name = "found_object";
  seen.plan.elements = {{"cam", "videotestsrc", {}, {}},
                        {"model", "nvinfer", {}, {}},
                        {"follow", "nvtracker", {}, {}},
                        {"out", "fakesink", {}, {}}};
  seen.plan.links = {{{"cam", "src", -1}, {"model", "sink"}, "", {}},
                     {{"model", "src", -1}, {"follow", "sink"}, "", {}},
                     {{"follow", "src", -1}, {"out", "sink"}, "", {}}};
  engine.Knows("nvinfer", "sink <src", {});
  engine.Knows("nvtracker", "sink <src", {});
  for (const ship::Language language :
       {ship::Language::kPython, ship::Language::kCpp}) {
    const auto made = ship::CodeOf(engine, seen, language);
    GPS_CHECK(std::holds_alternative<ship::Code>(made));
    if (!std::holds_alternative<ship::Code>(made)) continue;
    const ship::Code& code = std::get<ship::Code>(made);
    const std::string& text = code.files.front().text;
    const auto lines = Split(text);
    GPS_CHECK(!code.doors.empty());
    const ship::Door& door = code.doors.front();
    GPS_CHECK(door.name == "on_objects" && door.element == "follow");
    GPS_CHECK(door.lines.first > 0);
    GPS_CHECK(Contains(lines[door.lines.last - 1], "probe") ||
              Contains(lines[door.lines.last - 1], "}"));
    GPS_CHECK(Contains(text, "\"follow\"]") || Contains(text, "{\"follow\"}"));
    GPS_CHECK_EQ(code.class_name, std::string("FoundObjectPipeline"));
    for (const char* left : {"@NAME@", "@AFTER@", "@ELEMENTS@", "@CLASS@"}) {
      GPS_CHECK(!Contains(text, left));
    }
  }
  const auto without = ship::CodeOf(engine, Demo(), ship::Language::kPython);
  GPS_CHECK(
      !Contains(std::get<ship::Code>(without).files.front().text, "ctypes"));

  std::puts("-- a drawn appsink or appsrc is the program's end as it stands");
  ship::Order ends;
  ends.name = "picture";  // a name the class has of its own
  ends.plan.elements = {{"feed", "appsrc", {}, {}},
                        {"see", "nvinfer", {}, {}},
                        {"out", "appsink", {}, {}},
                        {"far", "appsink", {}, {}}};
  ends.plan.links = {{{"feed", "src", -1}, {"out", "sink"}, "", {}},
                     {{"see", "src", -1}, {"far", "sink"}, "", {}}};
  engine.Knows("appsrc", "<src");
  engine.Knows("appsink", "sink");
  engine.Knows("nvinfer", "sink|<src");
  for (const char* const end : {"appsrc", "appsink"}) {
    model::SignalInfo told;
    told.name = "told";
    engine.known[end].own_signals = {told};
  }
  model::CapsStructure card;
  card.media = "video/x-raw";
  card.features = {"memory:NVMM"};
  engine.known["nvinfer"].pad_templates[1].structures = {card};
  for (const ship::Language language :
       {ship::Language::kPython, ship::Language::kCpp}) {
    const auto made = ship::CodeOf(engine, ends, language);
    GPS_CHECK(std::holds_alternative<ship::Code>(made));
    if (!std::holds_alternative<ship::Code>(made)) continue;
    const ship::Code& code = std::get<ship::Code>(made);
    GPS_CHECK_EQ(code.class_name, std::string("PicturePipeline"));
    std::map<std::string, const ship::Door*> doors;
    for (const ship::Door& door : code.doors) {
      if (door.kind == ship::Door::Kind::kEvent) {
        GPS_CHECK_EQ(door.name, std::string("on_objects"));  // none of theirs
      }
      if (door.kind == ship::Door::Kind::kPicture) doors[door.name] = &door;
    }
    const bool all = doors.contains("read_out") &&
                     doors.contains("push_feed") && doors.contains("read_far");
    GPS_CHECK(all);
    if (!all) continue;
    GPS_CHECK(doors["read_out"]->is_open && doors["push_feed"]->is_open);
    GPS_CHECK(doors["read_out"]->element == "out" &&
              doors["read_out"]->lines.first > 0);
    // What stays on the card no program can read.
    GPS_CHECK(!doors["read_far"]->is_open &&
              Contains(doors["read_far"]->words, "nvvideoconvert"));
  }

  std::puts("-- a file beside the pipeline is found beside the class");
  const os::TempFolder folder("gps-native");
  GPS_CHECK(!os::WriteFileAtomic(folder.path() + "/look.txt", "x"));
  ship::Order files = Demo();
  files.plan.elements[0].props["pattern"] = "look.txt";
  files.folder = folder.path();
  for (const ship::Language language :
       {ship::Language::kPython, ship::Language::kCpp}) {
    const auto text = [&](const std::string& target) {
      const auto made = ship::CodeOf(engine, files, language, target);
      return std::get<ship::Code>(made).files.front().text;
    };
    GPS_CHECK(Contains(text(""), "beside(\"look.txt\")"));
    GPS_CHECK(!Contains(text(""), folder.path()));  // it can be given away
    GPS_CHECK_EQ(text(folder.path()), text(""));
    GPS_CHECK(Contains(text("/somewhere/else"), folder.path()));
    GPS_CHECK(!Contains(text("/somewhere/else"),
                        "@"
                        "ELSEWHERE"));
  }

  std::puts("-- written again, but not over what a person changed");
  const auto write = [&] {
    return ship::WriteCode(engine, Demo(), ship::Language::kPython,
                           folder.path());
  };
  const std::string file = folder.path() + "/demo.py";
  GPS_CHECK_EQ(write().status, std::string("ok"));
  GPS_CHECK_EQ(write().status, std::string("ok"));
  const std::string by_hand = *os::ReadFile(file) + "# mine\n";
  GPS_CHECK(!os::WriteFileAtomic(file, by_hand));
  GPS_CHECK(write().status != "ok");
  GPS_CHECK_EQ(*os::ReadFile(file), by_hand);
  return gps::testing::Finish("native_test");
}
