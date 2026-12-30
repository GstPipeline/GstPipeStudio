// native.cc – see native.h.
// SPDX-License-Identifier: MIT
#include "ship/native/native.h"

#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "doc/privacy/privacy.h"
#include "engine/api/api.h"
#include "fingerprint/fingerprint.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"
#include "ship/native/outline.h"
#include "ship/package/package.h"
#include "wire/wire.h"

namespace gps::ship {
namespace {

// The last line of a class file: whether somebody has changed it since.
constexpr std::string_view kSeal = "written-by-gstpipestudio ";

std::string Sealed(const std::string& text, Language language) {
  return text + (language == Language::kPython ? "# " : "// ") +
         std::string(kSeal) + fingerprint::Of(text) + "\n";
}

bool AsWritten(const std::string& text) {
  const std::size_t seal = text.rfind(kSeal);
  if (seal == std::string::npos) return false;
  const std::size_t line = text.rfind('\n', seal);
  if (line == std::string::npos) return false;
  const std::string_view print =
      std::string_view(text).substr(seal + kSeal.size());
  return print == fingerprint::Of(text.substr(0, line + 1)) + "\n";
}

std::vector<std::string> PrivateIn(const model::Plan& plan) {
  model::Graph graph;
  for (const model::Plan::Element& e : plan.elements) {
    graph.Add(model::Graph::Element{e.name, e.factory, "", e.props, {}, {}});
  }
  return doc::WithoutPrivate(graph).taken_out;
}

// "    def add_camera(", "  void set_threshold(": with the comment over it,
// up to the empty line after it.
Lines MemberIn(const std::string& text, Language language, const Door& door) {
  const bool python = language == Language::kPython;
  const std::string called =
      (python ? "def " : (door.kind == Door::Kind::kSetting ? " set_" : " ")) +
      door.name + "(";
  Lines lines;
  int number = 0, begins = 1;  // the line after the last empty one
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = text.find('\n', at);
    const std::string_view line = std::string_view(text).substr(at, end - at);
    at = end == std::string::npos ? text.size() : end + 1;
    ++number;
    if (line.empty()) {
      if (lines.first > 0) break;
      begins = number + 1;
    } else if (lines.first == 0 && line.ends_with(python ? ":" : "{") &&
               line.find(called) != std::string_view::npos) {
      lines = {begins, number};
    } else if (lines.first > 0) {
      lines.last = number;
    }
  }
  return lines;
}

std::string FileName(const std::string& path) {
  return path.substr(path.find_last_of('/') + 1);
}

}  // namespace

std::optional<Language> LanguageOf(std::string_view word) {
  if (word == "python") return Language::kPython;
  if (word == "cpp") return Language::kCpp;
  return std::nullopt;
}

std::variant<Code, std::string> CodeOf(engine::Catalog& catalog,
                                       const Order& order, Language language,
                                       const std::string& target) {
  if (order.name.empty() || order.name != NameFor(order.name)) {
    return "Choose a name of lowercase letters, digits and underscores that "
           "starts with a letter: " +
           NameFor(order.name) + ".";
  }
  if (order.plan.elements.empty()) return "The pipeline is empty.";
  auto outline = OutlineOf(catalog, order);
  if (auto* why = std::get_if<std::string>(&outline)) return *why;
  Outline& o = std::get<Outline>(outline);
  if (o.files && !target.empty() &&
      os::AbsolutePath(target) != os::AbsolutePath(order.folder)) {
    o.elsewhere = os::AbsolutePath(order.folder);
  }
  Code code{
      o.class_name, language == Language::kPython ? PythonOf(o) : CppOf(o),
      {},           PrivateIn(order.plan),
      DoorsOf(o),   o.nvidia ? "GStreamer and NVIDIA DeepStream" : "GStreamer"};
  for (Door& door : code.doors) {
    door.lines = MemberIn(code.files.front().text, language, door);
  }
  for (CodeFile& file : code.files) {
    if (!file.yours) file.text = Sealed(file.text, language);
  }
  std::set<std::string> plugins;
  for (const model::Plan::Element& e : order.plan.elements) {
    const auto own = order.modules.find(e.factory);
    if (own != order.modules.end()) plugins.insert(own->second);
  }
  code.plugins.assign(plugins.begin(), plugins.end());
  return code;
}

Lines LinesOf(const std::string& text, Language language,
              const std::string& element) {
  const bool python = language == Language::kPython;
  const std::string begins =
      python ? "        self._add(\"" : "    GstElement* ";
  const std::string named = "\", \"" + element + "\"";
  Lines lines;
  int number = 0;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = text.find('\n', at);
    const std::string line = text.substr(at, end - at);
    at = end == std::string::npos ? text.size() : end + 1;
    ++number;
    if (lines.first == 0) {
      if (line.starts_with(begins) && line.find(named) != std::string::npos) {
        lines = {number, number};
        if (python && !line.ends_with("{")) return lines;
      }
    } else if (python) {
      lines.last = number;
      if (line == "        })") return lines;
    } else if (line.starts_with("    g_object_set(") ||
               line.starts_with("    gst_util_set_object_arg(")) {
      lines.last = number;
    } else {
      return lines;
    }
  }
  return lines;
}

std::variant<std::vector<std::string>, std::string> Save(
    const Code& code, const std::string& folder) {
  if (folder.empty()) return "Choose a folder for the code.";
  for (const CodeFile& file : code.files) {
    const std::string path = folder + "/" + file.name;
    const auto there = os::ReadFile(path);
    if (os::IsFolder(path) || (!file.yours && there && !AsWritten(*there))) {
      return path +
             " has been changed since it was written. Move it away, or choose "
             "another folder or name.";
    }
  }
  if (auto why = os::MakeFolder(folder)) return *why;
  std::vector<std::string> out;
  for (const CodeFile& file : code.files) {
    const std::string path = folder + "/" + file.name;
    if (file.yours && os::Exists(path)) continue;
    if (auto why = os::WriteFileAtomic(path, file.text)) return *why;
    out.push_back(path);
  }
  for (const std::string& plugin : code.plugins) {
    const std::string path = folder + "/plugins/" + FileName(plugin);
    if (auto why = os::CopyFile(plugin, path)) return *why;
    out.push_back(path);
  }
  return out;
}

wire::ShipReply WriteCode(engine::Catalog& catalog, const Order& order,
                          Language language, const std::string& folder) {
  wire::ShipReply reply;
  reply.status = "error";
  const auto code = CodeOf(catalog, order, language, folder);
  if (const auto* why = std::get_if<std::string>(&code)) {
    reply.message = *why;
    return reply;
  }
  const auto saved = Save(std::get<Code>(code), folder);
  if (const auto* why = std::get_if<std::string>(&saved)) {
    reply.message = *why;
    return reply;
  }
  reply.status = "ok";
  reply.name = std::get<Code>(code).class_name;
  reply.files = std::get<std::vector<std::string>>(saved);
  reply.readable = std::get<Code>(code).readable;
  return reply;
}

}  // namespace gps::ship
