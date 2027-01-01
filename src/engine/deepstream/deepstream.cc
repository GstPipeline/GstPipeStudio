// deepstream.cc – see deepstream.h.
// SPDX-License-Identifier: MIT
#include "engine/deepstream/deepstream.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "detector/nvinfer/nvinfer.h"
#include "doc/privacy/privacy.h"
#include "engine/api/api.h"
#include "engine/metadata/metadata.h"
#include "model/capswords/capswords.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::engine {
namespace {

std::string Trimmed(std::string_view text) {
  const std::size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return "";
  return std::string(
      text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1));
}

std::string Prop(const model::Plan::Element& e, const char* key) {
  const auto it = e.props.find(key);
  return it == e.props.end() ? "" : Trimmed(it->second);
}

int PositiveInt(const std::string& text) {
  if (text.empty()) return 0;
  char* end = nullptr;
  const std::int64_t v = std::strtoll(text.c_str(), &end, 10);
  if (*end != '\0' || v <= 0) return 0;
  return static_cast<int>(v);
}

bool IsTrue(const std::string& text) {
  return text == "true" || text == "1" || text == "TRUE" || text == "True";
}

std::string ResolveRelative(const std::string& base_dir,
                            const std::string& path) {
  if (path.empty() || path[0] == '/' || base_dir.empty()) return path;
  return base_dir + "/" + path;
}

struct Line {
  std::string section, key, value;
};

// A configuration file of DeepStream: [section] and key=value, or the same as
// YAML, section: and key: value.
std::vector<Line> LinesOf(const std::string& text) {
  std::vector<Line> out;
  std::string section;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    std::string t = Trimmed(line.substr(0, line.find(" #")));
    if (t.empty() || t[0] == '#' || t[0] == ';') continue;
    if (t[0] == '[') {
      section = t.substr(1, t.find(']') - 1);
      continue;
    }
    const std::size_t sign = t.find_first_of("=:");
    if (sign == std::string::npos || sign == 0) continue;
    const std::string key = Trimmed(t.substr(0, sign));
    const std::string value = Trimmed(t.substr(sign + 1));
    if (value.empty() && t[sign] == ':') {
      section = key;
    } else {
      out.push_back({section, key, value});
    }
  }
  return out;
}

// The keys of all sections; the last one counts.
std::map<std::string, std::string> KeysOf(const std::string& text) {
  std::map<std::string, std::string> keys;
  for (Line& line : LinesOf(text)) keys[line.key] = std::move(line.value);
  return keys;
}

std::optional<int> Whole(const std::string& text) {
  char* end = nullptr;
  const std::int64_t v = std::strtoll(text.c_str(), &end, 10);
  if (text.empty() || *end != '\0') return std::nullopt;
  return static_cast<int>(v);
}

std::set<int> ClassesIn(const std::string& list) {  // "0;2"
  std::set<int> ids;
  std::istringstream in(list);
  for (std::string one; std::getline(in, one, ';');) {
    if (const auto id = Whole(Trimmed(one))) ids.insert(*id);
  }
  return ids;
}

std::vector<std::string> UrisIn(const std::string& list) {
  std::vector<std::string> uris;
  std::size_t start = 0;
  while (start <= list.size()) {
    const std::size_t sep = list.find_first_of(",;", start);
    std::string part = Trimmed(
        list.substr(start, sep == std::string::npos ? sep : sep - start));
    if (!part.empty()) uris.push_back(std::move(part));
    if (sep == std::string::npos) break;
    start = sep + 1;
  }
  return uris;
}

int StreamCountForMux(const model::Plan& plan, const std::string& mux_name) {
  int links = 0;
  std::string single_src;
  for (const model::Plan::Link& l : plan.links) {
    if (l.sink.element != mux_name) continue;
    ++links;
    single_src = l.src.element;
  }
  if (links == 1) {
    if (const model::Plan::Element* src = plan.Find(single_src);
        src != nullptr && src->factory == "nvmultiurisrcbin") {
      const int uris = static_cast<int>(UrisOf(*src, "uri-list").size());
      if (uris > 1) return uris;
    }
  }
  return links;
}

// Some are always live. One that plays any address, a file's too, is as live as
// what it was given.
bool IsLive(const model::Plan::Element& e) {
  static const std::set<std::string> kLive{"rtspsrc", "v4l2src",
                                           "nvarguscamerasrc"};
  if (kLive.contains(e.factory)) return true;
  if (IsTrue(Prop(e, "is-live"))) return true;
  for (const char* key : {"uri", "uri-list"}) {
    for (const std::string& uri : UrisOf(e, key)) {
      for (const char* live : {"rtsp://", "rtsps://", "v4l2://"}) {
        if (uri.starts_with(live)) return true;
      }
    }
  }
  return false;
}

using model::Before;

bool HasLiveUpstream(const model::Plan& plan, const std::string& target) {
  return std::ranges::any_of(
      Before(plan, target),
      [](const model::Plan::Element* e) { return IsLive(*e); });
}

constexpr char kDesk[] = "nvmultiurisrcbin";
constexpr char kTrackers[] = "/lib/libnvds_nvmultiobjecttracker.so";  // in it
constexpr char kThisComputer[] = "127.0.0.1:";
constexpr int kDeskRoom = 30;  // its max-batch-size, when nothing is set

// Whether a network camera that goes is asked again, after so many seconds and
// then every minute, while the others play on: its error is a warning then.
// Else it is the end of all of them. (Measured with 6.4.)
constexpr char kAsksAgain[] = "rtsp-reconnect-interval";
constexpr char kAskedAfter[] = "5";

bool AsksAgain(const model::Plan::Element& e) {
  return PositiveInt(Prop(e, kAsksAgain)) > 0;
}

std::size_t NetworkCamerasIn(const model::Plan& plan) {
  std::size_t cameras = 0;
  for (const auto& e : plan.elements) cameras += NetworkCamerasOf(e).size();
  return cameras;
}

int GridOf(const model::Plan::Element& tiler) {
  return PositiveInt(Prop(tiler, "rows")) * PositiveInt(Prop(tiler, "columns"));
}

int UpstreamMuxStreams(const model::Plan& plan, const std::string& target) {
  for (const model::Plan::Element* e : Before(plan, target)) {
    if (e->factory == "nvstreammux") {
      const int streams = StreamCountForMux(plan, e->name);
      return streams > 0 ? streams : PositiveInt(Prop(*e, "batch-size"));
    }
    if (e->factory == kDesk) {
      return static_cast<int>(UrisOf(*e, "uri-list").size());
    }
  }
  return 0;
}

void CheckNvinfer(const model::Plan::Element& e, std::vector<Diagnostic>& out) {
  const std::string cfg = Prop(e, "config-file-path");
  if (cfg.empty()) return;
  if (!os::Exists(cfg) || os::IsFolder(cfg)) {
    out.push_back(
        {e.name, "", "config-file-path \"" + cfg + "\" was not found.", true});
    return;
  }
  if (detector::IsModel(cfg)) {
    out.push_back({e.name, "",
                   os::NameOf(cfg) +
                       " is a model, and nvinfer takes a file with its "
                       "settings. Elements > Use Your Own Model makes both "
                       "ready, or in a terminal: gps-model " +
                       cfg,
                   true});
    return;
  }
  const auto text = os::ReadFile(cfg);
  if (!text) return;
  const std::string base = os::FolderOf(os::AbsolutePath(cfg));
  const std::map<std::string, std::string> ini = KeysOf(*text);
  const auto get = [&ini](const char* key) {
    const auto it = ini.find(key);
    return it == ini.end() ? std::string() : it->second;
  };
  for (const char* key : {"labelfile-path", "custom-lib-path"}) {
    const std::string raw = get(key);
    if (raw.empty()) continue;
    const std::string resolved = ResolveRelative(base, raw);
    if (!os::Exists(resolved) || os::IsFolder(resolved)) {
      out.push_back({e.name, "",
                     std::string(key) + " \"" + raw + "\" was not found.",
                     true});
    }
  }
  std::string source;  // what is said of the last that is not there
  std::string model;   // one that is
  for (const char* key : detector::kModelKeys) {
    const std::string raw = get(key);
    if (raw.empty()) continue;
    source = std::string(key) + " \"" + raw + "\" was not found.";
    const std::string resolved = ResolveRelative(base, raw);
    if (os::Exists(resolved) && !os::IsFolder(resolved)) model = resolved;
  }
  const std::string own = Prop(e, "model-engine-file");
  const std::string named = own.empty() ? get("model-engine-file") : own;
  const std::string engine =
      own.empty() && !named.empty() ? ResolveRelative(base, named) : named;
  if (!engine.empty() && os::Exists(engine) && !os::IsFolder(engine)) {
    if (!model.empty() && os::WrittenAt(model) > os::WrittenAt(engine)) {
      out.push_back({e.name, "",
                     os::NameOf(model) + " is newer than " +
                         os::NameOf(engine) +
                         ", and DeepStream goes on with the old one. When the "
                         "model has changed, remove " +
                         engine + ": the next start makes it again.",
                     false});
    }
    return;
  }
  if (model.empty()) {
    if (!source.empty()) {
      out.push_back({e.name, "", source, true});
    } else if (!named.empty()) {
      out.push_back({e.name, "",
                     "model-engine-file \"" + named + "\" was not found.",
                     true});
    }
    return;
  }
  const auto number = [&e, &get](const char* key, int otherwise) {
    const std::string own_one = Prop(e, key);
    return Whole(own_one.empty() ? get(key) : own_one).value_or(otherwise);
  };
  const std::string kept =
      detector::EngineOf(model, number("batch-size", 1), number("gpu-id", 0),
                         number("network-mode", 0));
  if (const auto why = os::WhyNotWritable(kept)) {
    out.push_back({e.name, "",
                   "Every start prepares the model again, which takes minutes: "
                   "DeepStream keeps it beside " +
                       os::NameOf(model) + ", but " + *why +
                       ". Copy the model and " + os::NameOf(cfg) +
                       " to a folder of yours.",
                   false});
    return;
  }
  if (os::RealPath(engine) == kept) {
    out.push_back({e.name, "",
                   "The first start prepares the model for this graphics card, "
                   "which takes minutes, and keeps it as \"" +
                       named + "\". After that it starts fast.",
                   false});
    return;
  }
  Diagnostic every{
      e.name, "",
      "Every start prepares the model again, which takes minutes: "
      "DeepStream keeps it as " +
          os::NameOf(kept) + ", and " +
          (named.empty() ? "model-engine-file is not set."
                         : "model-engine-file names \"" + named + "\"."),
      false};
  every.settings = {{"model-engine-file", kept}};
  out.push_back(std::move(every));
}

// What a model says of itself: the element's property, else its file.
struct Model {
  std::string element;
  std::optional<int> id;        // gie-unique-id
  bool on_objects = false;      // it looks at what a model before it found
  std::optional<int> works_on;  // which model's; nullopt: any
  int classes = 0;              // it can give; 0: it does not say
  std::set<int> left_out;       // of them
  std::vector<std::string> names;
};

Model ModelOf(const model::Plan::Element& e) {
  Model m;
  m.element = e.name;
  const std::string file = Prop(e, "config-file-path");
  const auto keys = KeysOf(os::ReadFile(file).value_or(""));
  const auto said = [&e, &keys](const char* property, const char* key) {
    const std::string own = Prop(e, property);
    const auto it = keys.find(key);
    return !own.empty() || it == keys.end() ? own : it->second;
  };
  m.id = Whole(said("unique-id", "gie-unique-id"));
  const std::string mode = said("process-mode", "process-mode");
  m.on_objects = mode == "2" || mode == "secondary";
  m.works_on = Whole(said("infer-on-gie-id", "operate-on-gie-id"));
  if (m.works_on && *m.works_on < 0) m.works_on.reset();
  m.classes = PositiveInt(said("", "num-detected-classes"));
  m.left_out = ClassesIn(said("filter-out-class-ids", "filter-out-class-ids"));
  std::istringstream names(
      os::ReadFile(ResolveRelative(os::FolderOf(os::AbsolutePath(file)),
                                   said("", "labelfile-path")))
          .value_or(""));
  for (std::string name; std::getline(names, name);) {
    if (!Trimmed(name).empty()) m.names.push_back(Trimmed(name));
  }
  return m;
}

std::vector<Model> ModelsBefore(const model::Plan& plan,
                                const std::string& element) {
  std::vector<Model> out;
  for (const model::Plan::Element* e : Before(plan, element)) {
    if (e->factory == "nvinfer") out.push_back(ModelOf(*e));
  }
  return out;
}

std::string Named(const Model& m, int id) {  // "2 (person)"
  const auto at = static_cast<std::size_t>(id);
  return std::to_string(id) +
         (id >= 0 && at < m.names.size() ? " (" + m.names[at] + ")" : "");
}

// Settings that speak of a model which is not there. DeepStream plays then and
// finds nothing, without a word.
void CheckModels(const model::Plan& plan, const model::Plan::Element& e,
                 std::vector<Diagnostic>& out) {
  const Model m = ModelOf(e);
  const std::vector<Model> before = ModelsBefore(plan, e.name);
  const auto has = [&before](std::optional<int> id) {
    return std::ranges::find(before, id, &Model::id);
  };
  if (const auto twin = has(m.id); m.id && twin != before.end()) {
    out.push_back({e.name, "",
                   e.name + " and " + twin->element + " are both number " +
                       std::to_string(*m.id) +
                       ", and what they find is told apart by it. Give " +
                       e.name + " another gie-unique-id.",
                   false});
  }
  if (m.on_objects && m.works_on && !before.empty() &&
      has(m.works_on) == before.end()) {
    Diagnostic d;
    d.element = e.name;
    d.message = e.name + " looks at what model " + std::to_string(*m.works_on) +
                " found, and no nvinfer before it has that gie-unique-id. "
                "It finds nothing so.";
    d.is_error = false;
    if (before.front().id) {
      const std::string id = std::to_string(*before.front().id);
      d.settings = {{"infer-on-gie-id", id}};
      d.message += " " + before.front().element + " is number " + id + ".";
    }
    out.push_back(d);
  }
}

// The rules of an nvdsanalytics that are on: section -> its keys.
using Rules = std::map<std::string, std::map<std::string, std::string>>;

Rules RulesOf(const model::Plan::Element& analytics) {
  Rules rules;
  const auto text = os::ReadFile(Prop(analytics, "config-file"));
  for (const Line& line : LinesOf(text.value_or(""))) {
    rules[line.section][line.key] = line.value;
  }
  std::erase_if(rules, [](const auto& rule) {
    const auto on = rule.second.find("enable");
    return rule.first.find("-stream-") == std::string::npos ||
           on == rule.second.end() || on->second != "1";
  });
  return rules;
}

void CheckAnalytics(const model::Plan& plan, const model::Plan::Element& e,
                    std::vector<Diagnostic>& out) {
  const std::string file = Prop(e, "config-file");
  if (file.empty()) return;
  if (!os::ReadFile(file)) {
    out.push_back(
        {e.name, "", "config-file \"" + file + "\" was not found.", true});
    return;
  }
  const Rules rules = RulesOf(e);
  const std::vector<Model> models = ModelsBefore(plan, e.name);
  if (models.empty() || std::ranges::any_of(models, [](const Model& m) {
        return m.classes == 0;
      })) {
    return;
  }
  std::set<int> given;
  std::string all;
  for (const Model& m : models) {
    for (int id = 0; id < m.classes; ++id) {
      if (m.left_out.contains(id) || !given.insert(id).second) continue;
      all += (all.empty() ? "" : ", ") + Named(m, id);
    }
  }
  std::set<int> told;
  for (const auto& [section, keys] : rules) {
    const auto ids = keys.find("class-id");
    if (ids == keys.end()) continue;
    const std::set<int> wanted = ClassesIn(ids->second);
    if (wanted.empty() || wanted.contains(-1) ||
        std::ranges::any_of(wanted,
                            [&given](int id) { return given.contains(id); }) ||
        !told.insert(*wanted.begin()).second) {
      continue;
    }
    out.push_back(
        {e.name, "",
         e.name + " counts class " + Named(models.back(), *wanted.begin()) +
             " in [" + section + "], which no model before it gives. " +
             (all.empty() ? "They give none." : "They give " + all + "."),
         false});
  }
}

// Its web server takes cameras from whoever reaches it.
void CheckDoor(const model::Plan& plan, const model::Plan::Element& e,
               std::vector<Diagnostic>& out) {
  const auto desk = CameraDeskOf(plan);
  if (!desk || desk->element != e.name || desk->door == Prop(e, "port")) return;
  Diagnostic d;
  d.element = e.name;
  d.message =
      Prop(e, "port") == "0"
          ? "With port 0, " + e.name +
                " mostly shows nothing and gives no error (DeepStream 6.4). "
                "With port " +
                desk->door + " it plays, and nobody else reaches it."
          : "While " + e.name +
                " plays, everyone on your network can add a camera to it: its "
                "web server asks for no password. With port " +
                desk->door + " only this computer can.";
  d.is_error = false;
  d.settings = {{"port", desk->door}};
  out.push_back(d);
}

void CheckGoing(const model::Plan& plan, const model::Plan::Element& e,
                std::vector<Diagnostic>& out) {
  if (NetworkCamerasOf(e).empty() || AsksAgain(e) ||
      NetworkCamerasIn(plan) < 2) {
    return;
  }
  Diagnostic d;
  d.element = e.name;
  d.message = std::string("When one camera goes, all of them stop: ") +
              kAsksAgain + " is 0. With " + kAskedAfter +
              ", DeepStream asks that camera again, and the others play on.";
  d.is_error = false;
  d.settings = {{kAsksAgain, kAskedAfter}};
  out.push_back(d);
}

// Nothing plays until every end has its first picture, so an end that shows
// only some of the cameras keeps the others dark while its own is off.
// (Measured with 6.4: behind nvstreamdemux, whatever feeds it, and with a
// branch for each.)
bool WaitsForItsFirst(const model::Plan::Element& e) {
  constexpr std::string_view kEnds[] = {
      "appsink",       "fakesink",  "filesink",   "nv3dsink",   "nveglglessink",
      "nvmsgbroker",   "rtmp2sink", "rtmpsink",   "shmsink",    "srtsink",
      "tcpserversink", "udpsink",   "ximagesink", "xvimagesink"};
  return std::ranges::find(kEnds, e.factory) != std::end(kEnds) &&
         Prop(e, "async") != "false";
}

void CheckFirstPicture(const model::Plan& plan, const model::Plan::Element& e,
                       std::vector<Diagnostic>& out) {
  const auto way = Before(plan, e.name);
  std::size_t shown = 0;
  for (const model::Plan::Element* before : way) {
    shown += NetworkCamerasOf(*before).size();
  }
  const std::size_t cameras = NetworkCamerasIn(plan);
  const bool apart =
      std::ranges::find(way, std::string_view("nvstreamdemux"),
                        &model::Plan::Element::factory) != way.end();
  if (cameras < 2 || shown == 0 || (shown == cameras && !apart)) return;
  Diagnostic d;
  d.element = e.name;
  d.message =
      "One camera that is off keeps all of them dark: each has an end of its "
      "own here, and nothing plays until every end has a picture. With "
      "async=false, " +
      e.name + " waits for none.";
  d.is_error = false;
  d.settings = {{"async", "false"}};
  // One at a time: they all say the same.
  if (std::ranges::none_of(out, [&d](const Diagnostic& other) {
        return other.settings == d.settings;
      })) {
    out.push_back(d);
  }
}

void CheckNvtracker(const model::Plan::Element& e,
                    std::vector<Diagnostic>& out) {
  for (const char* key : {"ll-lib-file", "ll-config-file"}) {
    const std::string path = Prop(e, key);
    if (path.empty()) continue;
    if (!os::Exists(path) || os::IsFolder(path)) {
      out.push_back({e.name, "",
                     std::string(key) + " \"" + path + "\" was not found.",
                     true});
    }
  }
}

void CheckMux(const model::Plan& plan, const model::Plan::Element& e,
              std::vector<Diagnostic>& out) {
  const int streams = StreamCountForMux(plan, e.name);
  const int batch = PositiveInt(Prop(e, "batch-size"));
  if (streams > 0 && batch > 0 && batch != streams) {
    out.push_back({e.name, "",
                   "batch-size is " + std::to_string(batch) + ", while " +
                       std::to_string(streams) +
                       " stream(s) feed this nvstreammux; set batch-size=" +
                       std::to_string(streams) + " for full-batch throughput.",
                   false});
  }
  if (HasLiveUpstream(plan, e.name) && !IsTrue(Prop(e, "live-source"))) {
    out.push_back({e.name, "",
                   "Live camera input feeds this nvstreammux without "
                   "live-source=true; batching may stall when one camera lags.",
                   false});
  }
}

void CheckTiler(const model::Plan& plan, const model::Plan::Element& e,
                std::vector<Diagnostic>& out) {
  const int rows = PositiveInt(Prop(e, "rows"));
  const int cols = PositiveInt(Prop(e, "columns"));
  if (rows <= 0 || cols <= 0) return;
  const int streams = UpstreamMuxStreams(plan, e.name);
  if (streams > GridOf(e)) {
    out.push_back({e.name, "",
                   "rows x columns (" + std::to_string(rows) + "x" +
                       std::to_string(cols) + " = " +
                       std::to_string(rows * cols) +
                       ") fits fewer streams than the " +
                       std::to_string(streams) + " incoming streams.",
                   false});
  }
}

// One picture of so many cameras, before what cannot take them as a batch.
void AskForTiler(int cameras, Diagnostic& d) {
  const Grid grid = GridFor(cameras);
  d.between = {"nvmultistreamtiler"};
  d.settings = {{"columns", std::to_string(grid.columns)},
                {"rows", std::to_string(grid.rows)}};
}

// Changing the batch of nvmultiurisrcbin ends in a SIGSEGV when the pipeline is
// stopped (measured with 6.4; one that nvstreammux made does not).
void CheckConvert(const model::Plan& plan, const model::Plan::Element& e,
                  std::vector<Diagnostic>& out) {
  const auto way =
      Before(plan, e.name, {"nvmultistreamtiler", "nvstreamdemux"});
  const auto desk = std::ranges::find(way, std::string_view(kDesk),
                                      &model::Plan::Element::factory);
  const auto link = std::ranges::find(
      plan.links, e.name,
      [](const model::Plan::Link& l) { return l.sink.element; });
  if (desk == way.end() || link == plan.links.end()) return;
  Diagnostic d;
  d.element = e.name;
  d.behind = link->src;
  d.message =
      "When this pipeline stops, DeepStream can crash and take your "
      "program with it: " +
      e.name + " gets the pictures of all cameras of " + (*desk)->name +
      " in one batch. Put nvmultistreamtiler before it, for one "
      "picture of them all, or nvstreamdemux, for each on its own.";
  d.is_error = false;
  AskForTiler(UpstreamMuxStreams(plan, e.name), d);
  out.push_back(d);
}

// At its end nvmultiurisrcbin lets one last batch without a time through, and
// these do not finish their file then: nothing opens it (measured with 6.4;
// behind nvstreammux, and into matroskamux or mpegtsmux, all is well).
constexpr char kLeavesOut[] = "videorate";  // what has no time

bool NeedsTimes(const model::Plan::Element& e) {
  if (e.factory == "splitmuxsink") {
    return Prop(e, "muxer").empty() && Prop(e, "muxer-factory").empty();
  }
  return e.factory == "mp4mux" || e.factory == "qtmux";
}

void CheckRecording(const model::Plan& plan, const model::Plan::Element& e,
                    std::vector<Diagnostic>& out) {
  const auto way = Before(plan, e.name, {"nvstreamdemux", kLeavesOut});
  const auto desk = std::ranges::find(way, std::string_view(kDesk),
                                      &model::Plan::Element::factory);
  if (desk == way.end()) return;
  // Before the pictures are compressed: behind that nothing can leave one out.
  const auto coder =
      std::ranges::find_if(way, [](const model::Plan::Element* before) {
        return before->factory.find("enc") != std::string::npos;
      });
  const auto link = coder == way.end()
                        ? plan.links.end()
                        : std::ranges::find(plan.links, (*coder)->name,
                                            [](const model::Plan::Link& l) {
                                              return l.sink.element;
                                            });
  Diagnostic d;
  d.element = e.name;
  d.message = "The recording of " + e.name +
              " cannot be opened when it is done: " + (*desk)->name +
              " ends with a picture that has no time, and " + e.name +
              " gives up on it.";
  d.is_error = false;
  if (link != plan.links.end()) {
    d.behind = link->src;
    d.between = {kLeavesOut};
    d.message += std::string(" Put ") + kLeavesOut + " before " +
                 (*coder)->name + ": it leaves that picture out.";
  }
  out.push_back(d);
}

}  // namespace

std::optional<CameraDesk> CameraDeskOf(const model::Plan& plan) {
  const auto e = std::ranges::find(plan.elements, std::string_view(kDesk),
                                   &model::Plan::Element::factory);
  if (e == plan.elements.end()) return std::nullopt;
  CameraDesk desk;
  desk.element = e->name;
  desk.now = static_cast<int>(UrisOf(*e, "uri-list").size());
  desk.room = PositiveInt(Prop(*e, "max-batch-size"));
  if (desk.room == 0) desk.room = kDeskRoom;
  const std::string port = Prop(*e, "port");
  desk.door = port.empty() || port == "0"           ? kFreeDoor
              : port.find(':') == std::string::npos ? kThisComputer + port
                                                    : port;
  for (const model::Plan::Element& tiler : plan.elements) {
    if (tiler.factory == "nvmultistreamtiler") desk.shown = GridOf(tiler);
  }
  return desk;
}

std::vector<std::string> AskingAgain(const model::Plan& plan) {
  std::vector<std::string> names;
  for (const model::Plan::Element& e : plan.elements) {
    if (AsksAgain(e)) names.push_back(e.name);
  }
  return names;
}

std::map<std::int64_t, std::string> NetworkCamerasOf(
    const model::Plan::Element& element) {
  std::map<std::int64_t, std::string> cameras;
  if (element.factory != kDesk && element.factory != "nvurisrcbin") return {};
  std::int64_t number = 0;
  for (const char* key : {"uri", "uri-list"}) {
    for (const std::string& uri : UrisOf(element, key)) {
      if (uri.starts_with("rtsp")) cameras[number] = doc::WithoutSecrets(uri);
      ++number;
    }
  }
  return cameras;
}

model::Plan WithFreeDoor(model::Plan plan) {
  for (model::Plan::Element& e : plan.elements) {
    if (e.factory == kDesk) e.props["port"] = kFreeDoor;
  }
  return plan;
}

std::vector<Setting> NeededBy(const std::string& factory) {
  if (factory == "nvstreammux") {  // one camera, at the size of its examples
    return {{"batch-size", "1"}, {"width", "1920"}, {"height", "1080"}};
  }
  const std::string trackers = std::string(detector::kDeepStream) + kTrackers;
  if (factory == "nvtracker" && os::Exists(trackers)) {
    return {{"ll-lib-file", trackers}};
  }
  return {};
}

std::optional<Diagnostic> AsksFor(const model::Plan& plan,
                                  const std::string& element,
                                  const std::string& said) {
  const model::Plan::Element* e = plan.Find(element);
  if (e == nullptr) return std::nullopt;
  Diagnostic d;
  d.element = element;
  if (e->factory == "nvtracker" && Prop(*e, "ll-lib-file").empty()) {
    d.message =
        "It follows the objects with a library, and none is set: set its "
        "ll-lib-file.";
    d.settings = NeededBy(e->factory);
    if (d.settings.empty()) d.settings = {{"ll-lib-file", ""}};
    return d;
  }
  // It names one at a time; whoever has put it in has set none of them.
  if (said != "Batch size not set" && said != "Output width not set" &&
      said != "Output height not set") {
    return std::nullopt;
  }
  for (Setting want : NeededBy("nvstreammux")) {
    if (want.property == "batch-size") {
      if (e->factory != "nvstreammux") continue;
      want.value =
          std::to_string(std::max(1, StreamCountForMux(plan, element)));
    }
    if (PositiveInt(Prop(*e, want.property.c_str())) == 0) {
      d.settings.push_back(want);
    }
  }
  d.message =
      "It brings the pictures of all cameras to one size and puts them into "
      "one batch. Set its " +
      Say(d.settings) + ", for example.";
  return d;
}

std::vector<Diagnostic> CheckDeepStream(const model::Plan& plan) {
  std::vector<Diagnostic> out;
  for (const model::Plan::Element& e : plan.elements) {
    if (e.factory == "nvinfer") {
      CheckNvinfer(e, out);
      CheckModels(plan, e, out);
    } else if (e.factory == "nvtracker") {
      CheckNvtracker(e, out);
    } else if (e.factory == "nvstreammux") {
      CheckMux(plan, e, out);
    } else if (e.factory == "nvmultistreamtiler") {
      CheckTiler(plan, e, out);
    } else if (e.factory == "nvdsanalytics") {
      CheckAnalytics(plan, e, out);
    } else if (e.factory == "nvvideoconvert") {
      CheckConvert(plan, e, out);
    } else if (e.factory == kDesk) {
      CheckDoor(plan, e, out);
      CheckGoing(plan, e, out);
    } else if (e.factory == "nvurisrcbin") {
      CheckGoing(plan, e, out);
    } else if (NeedsTimes(e)) {
      CheckRecording(plan, e, out);
    } else if (WaitsForItsFirst(e)) {
      CheckFirstPicture(plan, e, out);
    }
  }
  return out;
}

std::vector<Reading> ReadingsAsSet(const model::Plan& plan) {
  std::vector<Reading> out;
  for (const model::Plan::Element& e : plan.elements) {
    if (e.factory == "nvinfer" && ModelOf(e).on_objects) {
      out.push_back({e.name, Mark::kFound, "looks at", "what a model finds"});
    }
    if (e.factory != "nvdsanalytics") continue;
    for (const auto& [section, keys] : RulesOf(e)) {
      const bool line = section.starts_with("line-crossing");
      if (!line && !section.starts_with("direction-detection")) continue;
      out.push_back({e.name, Mark::kFollowed, "counts",
                     line ? "who crosses a line" : "who goes which way"});
      break;
    }
  }
  return out;
}

Grid GridFor(int cameras) {
  const int columns =
      std::max(1, static_cast<int>(std::ceil(std::sqrt(cameras))));
  return {columns, std::max(1, (cameras + columns - 1) / columns)};
}

// (Measured with 6.4: nvvideoconvert writes "buffer transform failed" into the
// log, and nothing on the bus.)
std::optional<Diagnostic> WhyItFailed(const model::Plan& plan,
                                      const std::string& element,
                                      const std::vector<PadReport>& pads,
                                      const std::string& address) {
  const model::Plan::Element* e = plan.Find(element);
  if (e && address.starts_with("rtsp") && !NetworkCamerasOf(*e).empty()) {
    Diagnostic gone{element, "",
                    "The camera " + address + " is gone. With " + kAsksAgain +
                        " " + kAskedAfter +
                        ", DeepStream asks it again, and others play on."};
    gone.settings = {{kAsksAgain, kAskedAfter}};
    return gone;
  }
  const auto link = std::ranges::find(
      plan.links, element,
      [](const model::Plan::Link& l) { return l.sink.element; });
  if (!e || e->factory != "nvvideoconvert" || link == plan.links.end()) {
    return std::nullopt;
  }
  int batch = 0;
  bool leaves = false;
  for (const PadReport& p : pads) {
    if (p.element != element) continue;
    const std::string memory = model::MemoryOf(p.caps);
    if (p.is_src) {
      leaves = leaves || memory == "SystemMemory";
    } else if (memory == "NVMM") {
      batch = PositiveInt(model::FieldOf(p.caps, "batch-size"));
    }
  }
  if (batch < 2 || !leaves) return std::nullopt;
  Diagnostic d{element, "",
               "The cameras' pictures come to it in batches of " +
                   std::to_string(batch) +
                   ", and it cannot take a batch off the graphics card. Put "
                   "nvmultistreamtiler before it, for one picture of them "
                   "all, or nvstreamdemux, for each on its own."};
  d.behind = link->src;
  AskForTiler(batch, d);
  return d;
}

std::vector<std::string> UrisOf(const model::Plan::Element& element,
                                const char* property) {
  const std::string value = Prop(element, property);
  // One address may have a comma in it.
  if (std::string_view(property) == "uri") {
    return value.empty() ? std::vector<std::string>{}
                         : std::vector<std::string>{value};
  }
  return UrisIn(value);
}

}  // namespace gps::engine
