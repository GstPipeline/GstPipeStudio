// deepstream.cc – see deepstream.h.
// SPDX-License-Identifier: MIT
#include "engine/deepstream/deepstream.h"

#include <algorithm>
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

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "os/packages/packages.h"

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

std::map<std::string, std::string> ParseIni(const std::string& text) {
  std::map<std::string, std::string> kv;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    const std::string t = Trimmed(line);
    if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;
    const std::size_t eq = t.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = Trimmed(t.substr(0, eq));
    std::string val = Trimmed(t.substr(eq + 1));
    if (const std::size_t comment = val.find(" #");
        comment != std::string::npos) {
      val = Trimmed(val.substr(0, comment));
    }
    if (!key.empty()) kv[key] = val;
  }
  return kv;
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

bool HasLiveUpstream(const model::Plan& plan, const std::string& target) {
  std::vector<std::string> todo{target};
  std::set<std::string> seen{target};
  while (!todo.empty()) {
    const std::string cur = todo.back();
    todo.pop_back();
    for (const model::Plan::Link& l : plan.links) {
      if (l.sink.element != cur || !seen.insert(l.src.element).second) continue;
      if (const model::Plan::Element* e = plan.Find(l.src.element)) {
        if (IsLive(*e)) return true;
      }
      todo.push_back(l.src.element);
    }
  }
  return false;
}

constexpr char kDesk[] = "nvmultiurisrcbin";
constexpr int kDeskRoom = 30;  // its max-batch-size, when nothing is set

int GridOf(const model::Plan::Element& tiler) {
  return PositiveInt(Prop(tiler, "rows")) * PositiveInt(Prop(tiler, "columns"));
}

int UpstreamMuxStreams(const model::Plan& plan, const std::string& target) {
  std::vector<std::string> todo{target};
  std::set<std::string> seen{target};
  while (!todo.empty()) {
    const std::string cur = todo.back();
    todo.pop_back();
    for (const model::Plan::Link& l : plan.links) {
      if (l.sink.element != cur || !seen.insert(l.src.element).second) continue;
      const model::Plan::Element* e = plan.Find(l.src.element);
      if (e != nullptr && e->factory == "nvstreammux") {
        const int streams = StreamCountForMux(plan, e->name);
        const int batch = PositiveInt(Prop(*e, "batch-size"));
        return streams > 0 ? streams : batch;
      }
      if (e != nullptr && e->factory == kDesk) {
        return static_cast<int>(UrisOf(*e, "uri-list").size());
      }
      todo.push_back(l.src.element);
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
  const auto text = os::ReadFile(cfg);
  if (!text) return;
  const std::string base = os::FolderOf(os::AbsolutePath(cfg));
  const std::map<std::string, std::string> ini = ParseIni(*text);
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
  const std::string engine_prop = Prop(e, "model-engine-file");
  const std::string engine_raw =
      !engine_prop.empty() ? engine_prop : get("model-engine-file");
  const std::string engine_path =
      !engine_prop.empty() ? engine_prop : ResolveRelative(base, engine_raw);
  const bool engine_exists = !engine_path.empty() && os::Exists(engine_path) &&
                             !os::IsFolder(engine_path);

  bool any_source = false;
  std::string existing_source;
  for (const char* key :
       {"onnx-file", "model-file", "uff-file", "tlt-encoded-model"}) {
    const std::string raw = get(key);
    if (raw.empty()) continue;
    any_source = true;
    const std::string resolved = ResolveRelative(base, raw);
    if (existing_source.empty() && os::Exists(resolved) &&
        !os::IsFolder(resolved)) {
      existing_source = raw;
    }
  }
  if (engine_exists) return;
  if (any_source) {
    if (!existing_source.empty()) {
      if (!engine_raw.empty()) {
        out.push_back({e.name, "",
                       "TensorRT engine \"" + engine_raw +
                           "\" is not built yet; the first run will build it "
                           "from \"" +
                           existing_source + "\".",
                       false});
      }
    } else {
      out.push_back({e.name, "",
                     "Neither model-engine-file nor a configured source model "
                     "file exists on disk.",
                     true});
    }
  } else if (!engine_raw.empty()) {
    out.push_back({e.name, "",
                   "model-engine-file \"" + engine_raw + "\" was not found.",
                   true});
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
  desk.open = Prop(*e, "port") != "0";
  for (const model::Plan::Element& tiler : plan.elements) {
    if (tiler.factory == "nvmultistreamtiler") desk.shown = GridOf(tiler);
  }
  return desk;
}

std::optional<Diagnostic> HeldBack(const model::Plan& plan) {
  const auto desk = CameraDeskOf(plan);
  if (!desk || desk->now <= desk->room) return std::nullopt;
  const std::string now = std::to_string(desk->now);
  Diagnostic d;
  d.element = desk->element;
  d.message = desk->element + " begins with " + now +
              " cameras and has room for " + std::to_string(desk->room) +
              ". DeepStream would show none of them, and not say why. Set its "
              "max-batch-size to " +
              now + " or more.";
  d.property = "max-batch-size";
  d.value = now;
  return d;
}

std::optional<std::string> Plainly(const std::string& said) {
  if (said != "Output width not set" && said != "Output height not set") {
    return std::nullopt;
  }
  return "It brings the pictures of all cameras to one size, and needs to know "
         "which. Set its width and height, to 1920 and 1080 for example.";
}

std::vector<Diagnostic> CheckDeepStream(const model::Plan& plan,
                                        const std::vector<os::Absent>& absent) {
  std::vector<Diagnostic> out;
  const auto missing = [&absent](const std::string& factory) {
    return std::ranges::any_of(absent, [&factory](const os::Absent& a) {
      return a.element == factory;
    });
  };
  for (const model::Plan::Element& e : plan.elements) {
    if (missing(e.factory)) continue;
    if (e.factory == "nvinfer") {
      CheckNvinfer(e, out);
    } else if (e.factory == "nvtracker") {
      CheckNvtracker(e, out);
    } else if (e.factory == "nvstreammux") {
      CheckMux(plan, e, out);
    } else if (e.factory == "nvmultistreamtiler") {
      CheckTiler(plan, e, out);
    }
  }
  return out;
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
