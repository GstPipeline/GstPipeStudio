// outline.cc – see outline.h.
// SPDX-License-Identifier: MIT
#include "ship/native/outline.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/filenaming/filenaming.h"
#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "engine/metadata/metadata.h"
#include "model/caps/caps.h"
#include "model/capswords/capswords.h"
#include "model/catalog/catalog.h"
#include "model/change/change.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "ship/manifest/manifest.h"
#include "ship/native/found.h"
#include "ship/native/native.h"
#include "ship/package/package.h"

namespace gps::ship {
namespace {

// Words of either language, and the names the class has of its own.
const char* const kTaken[] = {"and",
                              "as",
                              "assert",
                              "async",
                              "auto",
                              "await",
                              "bool",
                              "break",
                              "case",
                              "catch",
                              "char",
                              "class",
                              "close",
                              "const",
                              "continue",
                              "def",
                              "default",
                              "del",
                              "delete",
                              "do",
                              "double",
                              "element",
                              "elif",
                              "else",
                              "end",
                              "enum",
                              "except",
                              "explicit",
                              "export",
                              "extern",
                              "false",
                              "finally",
                              "find_door",
                              "float",
                              "for",
                              "friend",
                              "from",
                              "global",
                              "goto",
                              "gst",
                              "has_ended",
                              "if",
                              "import",
                              "in",
                              "inline",
                              "int",
                              "is",
                              "lambda",
                              "let_cameras_go",
                              "listen",
                              "long",
                              "mutable",
                              "namespace",
                              "new",
                              "none",
                              "nonlocal",
                              "not",
                              "on_message",
                              "operator",
                              "or",
                              "pass",
                              "pipeline",
                              "playing",
                              "private",
                              "protected",
                              "public",
                              "raise",
                              "register",
                              "return",
                              "self",
                              "short",
                              "signed",
                              "sizeof",
                              "start",
                              "static",
                              "stop",
                              "struct",
                              "switch",
                              "template",
                              "this",
                              "threading",
                              "throw",
                              "true",
                              "try",
                              "typedef",
                              "typename",
                              "union",
                              "unsigned",
                              "using",
                              "virtual",
                              "void",
                              "volatile",
                              "wait",
                              "while",
                              "with",
                              "yield"};

// GStreamer's own ends for a program.
constexpr const char* kSink = "appsink";
constexpr const char* kSource = "appsrc";

class Names {
 public:
  Names() : taken_(std::begin(kTaken), std::end(kTaken)) {}
  std::string Fresh(const std::string& wanted) {
    std::string name;
    for (const char c : wanted) {
      name += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    }
    if (name.empty() || (name[0] >= '0' && name[0] <= '9')) name = "_" + name;
    while (!taken_.insert(name).second) name += "_";
    return name;
  }

 private:
  std::set<std::string> taken_;
};

std::string ClassName(const std::string& name) {
  std::string out;
  bool upper = true;
  for (const char c : name) {
    if (c == '_') {
      upper = true;
      continue;
    }
    out += upper
               ? static_cast<char>(std::toupper(static_cast<unsigned char>(c)))
               : c;
    upper = false;
  }
  return out;
}

const model::PropertyInfo* Find(const std::vector<model::PropertyInfo>& all,
                                const std::string& name) {
  const auto it = std::ranges::find(all, name, &model::PropertyInfo::name);
  return it == all.end() ? nullptr : &*it;
}

std::vector<Value> ValuesOf(const std::map<std::string, std::string>& written,
                            const std::vector<model::PropertyInfo>& known) {
  std::vector<Value> out;
  for (const auto& [name, text] : written) {
    const model::PropertyInfo* p = Find(known, name);
    out.push_back({name, p ? p->kind : "", text});
  }
  return out;
}

std::string RangeOf(const model::PropertyInfo& p) {
  if (!p.enum_values.empty()) {
    std::string all;
    for (const model::EnumValue& v : p.enum_values) {
      all += (all.empty() ? "" : ", ") + v.nick;
    }
    return "One of: " + all + ".";
  }
  return p.min.empty() || p.max.empty()
             ? ""
             : "From " + p.min + " to " + p.max + ".";
}

class Drafter {
 public:
  Drafter(engine::Catalog& catalog, const Order& order)
      : catalog_(catalog), order_(order), plan_(order.plan) {}

  std::variant<Outline, std::string> Draft() {
    auto face = InterfaceOf(catalog_, plan_, order_.port_names);
    if (auto* why = std::get_if<std::string>(&face)) return *why;
    out_.name = order_.name;
    out_.class_name = ClassName(order_.name);
    for (const std::string& name : model::FlowOrder(plan_)) {
      if (auto why = Add(*plan_.Find(name)); !why.empty()) return why;
    }
    for (const model::Plan::Link& l : plan_.links) Join(l);
    for (const Param& p : std::get<Manifest>(face).params) Offer(p);
    for (const model::Plan::Element& e : plan_.elements) TakeEnd(e);
    for (const Port& p : std::get<Manifest>(face).ports) Open(p);
    out_.cameras = engine::CameraDeskOf(plan_);
    if (out_.cameras) KeepDoorHere(*out_.cameras);
    // Named last: what an element of the pipeline calls the same keeps its
    // name.
    if (auto behind = engine::FoundBehind(plan_); !behind.empty()) {
      out_.finding = Finding{std::move(behind), members_.Fresh("on_objects")};
    }
    // What stands beside the class, or in it, by these names.
    const std::string& own = out_.class_name;
    const bool reads = std::ranges::any_of(out_.pictures, &Picture::is_src);
    if ((out_.finding && (own == "FoundObject" || own == "FoundPicture")) ||
        (reads && own == "Picture")) {
      out_.class_name += "Pipeline";
    }
    return std::move(out_);
  }

 private:
  std::string Add(const model::Plan::Element& e) {
    if (!known_.contains(e.factory)) {
      auto answer = catalog_.Factory(e.factory);
      if (auto* why = std::get_if<std::string>(&answer)) return *why;
      known_[e.factory] = std::get<model::FactoryInfo>(std::move(answer));
    }
    const model::FactoryInfo& info = known_[e.factory];
    variables_[e.name] = local_.Fresh(e.name);
    out_.pieces.push_back({variables_[e.name], e.factory, e.name,
                           ValuesOf(e.props, info.properties)});
    for (Value& v : out_.pieces.back().settings) {
      v.is_beside =
          doc::FileBeside(plan_, e.name, v.name, v.text, order_.folder)
              .has_value();
      out_.files = out_.files || v.is_beside;
    }
    out_.nvidia = out_.nvidia || info.entry.nvidia;
    out_.own_elements = out_.own_elements || order_.modules.contains(e.factory);
    // The program's own end is asked with read_ and push_. An event of one
    // never comes while its emit-signals is off, as it is.
    if (e.factory == kSink || e.factory == kSource) return "";
    for (const model::SignalInfo& s : info.own_signals) {
      if (s.is_action) {
        out_.commands.push_back({members_.Fresh(e.name + "_" + s.name), e.name,
                                 e.factory, s.name, s.returns, s.params});
      } else {
        out_.events.push_back({members_.Fresh("on_" + e.name + "_" + s.name),
                               e.name, e.factory, s.name, s.returns, s.params});
      }
    }
    for (const model::MessageInfo& m : info.messages) {
      // One function for all that post it: who did is not asked on the bus.
      if (std::ranges::any_of(out_.messages, [&m](const Message& there) {
            return there.message == m.name;
          })) {
        continue;
      }
      out_.messages.push_back({members_.Fresh("on_" + m.name), e.name,
                               e.factory, m.name, m.fields});
    }
    return "";
  }

  // Whether this pad gives nothing but what stays on the graphics card, and
  // whether it can give pictures in the computer's memory. Of an element that
  // passes on what it gets only a check knows it (engine.copies).
  bool GivesCard(const std::string& element, const std::string& pad) {
    const model::PadTemplateInfo* t = TemplateOf(element, pad, true);
    return t && !t->structures.empty() &&
           std::ranges::all_of(t->structures, IsOnCard);
  }
  bool GivesPictures(const std::string& element, const std::string& pad) {
    const model::PadTemplateInfo* t = TemplateOf(element, pad, true);
    return t && std::ranges::any_of(t->structures, [](const auto& s) {
             return s.media == "video/x-raw" && !IsOnCard(s);
           });
  }
  static bool IsOnCard(const model::CapsStructure& s) {
    return std::ranges::any_of(s.features, [](const std::string& f) {
      return model::IsOnCard(f.substr(f.find(':') + 1));
    });
  }

  // A drawn appsink or appsrc is the program's end as it stands.
  void TakeEnd(const model::Plan::Element& e) {
    const bool is_src = e.factory == kSink;
    if (!is_src && e.factory != kSource) return;
    const auto into = std::ranges::find_if(
        plan_.links, [&e](const auto& l) { return l.sink.element == e.name; });
    const bool on_card =
        is_src && into != plan_.links.end() &&
        (into->caps.empty()
             ? GivesCard(into->src.element, into->src.template_name)
             : model::IsOnCard(model::MemoryOf(into->caps)));
    out_.pictures.push_back(
        {members_.Fresh(e.name), e.name, e.name, is_src, on_card});
  }

  // The class is the one that asks the cameras' web server, so nobody else on
  // the network needs to reach it. A free door it finds when it starts, to know
  // which it is.
  void KeepDoorHere(const engine::CameraDesk& desk) {
    const auto source =
        std::ranges::find(out_.pieces, desk.element, &Piece::name);
    if (source == out_.pieces.end()) return;
    std::vector<Value>& settings = source->settings;
    std::erase_if(settings, [](const Value& v) { return v.name == "port"; });
    if (desk.door == engine::kFreeDoor) return;
    settings.insert(
        std::ranges::lower_bound(settings, "port", {}, &Value::name),
        {"port", "string", desk.door});
  }

  const model::PadTemplateInfo* TemplateOf(const std::string& element,
                                           const std::string& name,
                                           bool is_src) {
    for (const model::PadTemplateInfo& t :
         known_[plan_.Find(element)->factory].pad_templates) {
      if (t.is_src == is_src &&
          (t.name == name || model::FitsTemplate(name, t.name))) {
        return &t;
      }
    }
    return nullptr;
  }

  // Caps on a link are an element of their own, as GStreamer has them.
  void Join(const model::Plan::Link& l) {
    Joint joint;
    joint.from = l.src.element;
    joint.from_variable = variables_[joint.from];
    joint.from_pad = l.src.template_name;
    if (l.src.ordinal >= 0) {
      const model::PadTemplateInfo* t =
          TemplateOf(l.src.element, l.src.template_name, true);
      const std::string numbered = model::ExpandSlot(
          l.src.template_name, static_cast<unsigned>(l.src.ordinal));
      if (t && t->presence == model::PadPresence::kRequest) {
        if (!numbered.empty()) joint.from_pad = numbered;
      } else {
        joint.late = l.src.ordinal;
      }
    }
    if (!l.caps.empty()) {
      const std::string name = FreeName("caps");
      variables_[name] = local_.Fresh(name);
      const Piece filter{
          variables_[name], "capsfilter", name, {{"caps", "caps", l.caps}}};
      // Beside what it filters, for whoever reads it.
      const auto after =
          std::ranges::find(out_.pieces, l.src.element, &Piece::name);
      out_.pieces.insert(after == out_.pieces.end() ? after : after + 1,
                         filter);
      joint.to = name;
      joint.to_variable = variables_[name];
      joint.to_pad = "sink";
      out_.joints.push_back(joint);
      joint = Joint{};
      joint.from = name;
      joint.from_variable = variables_[name];
      joint.from_pad = "src";
    }
    joint.to = l.sink.element;
    joint.to_variable = variables_[joint.to];
    joint.to_pad = l.sink.name;
    const model::PadTemplateInfo* t =
        TemplateOf(l.sink.element, l.sink.name, false);
    joint.settings =
        ValuesOf(l.sink_pad_props,
                 t ? t->pad_properties : std::vector<model::PropertyInfo>{});
    if (!joint.settings.empty()) {
      joint.pad_variable = local_.Fresh(l.sink.element + "_pad");
    }
    out_.joints.push_back(std::move(joint));
  }

  std::string FreeName(const std::string& base) {
    for (int n = 1;; ++n) {
      std::string name = base + "_" + std::to_string(n);
      if (!variables_.contains(name) && !plan_.Find(name)) return name;
    }
  }

  void Offer(const Param& p) {
    const model::PropertyInfo* info =
        Find(known_[plan_.Find(p.element)->factory].properties, p.property);
    if (!info) return;  // InterfaceOf saw to it
    out_.settings.push_back({members_.Fresh(p.name), p.element, p.property,
                             info->kind, OneLine(info->blurb), RangeOf(*info),
                             model::ChangeOf(*info)});
  }

  // The program's end of an open pad is an element too.
  void Open(const Port& p) {
    const std::string name = plan_.Find(p.name) ? FreeName(p.name) : p.name;
    variables_[name] = local_.Fresh(name);
    if (p.is_src) {
      // The newest pictures wait; an older one is dropped when the program is
      // slower than the stream. What can give them so gives rows of colours.
      std::vector<Value> settings{{"drop", "boolean", "true"},
                                  {"max-buffers", "uint", "4"}};
      if (GivesPictures(p.element, p.pad)) {
        settings.insert(settings.begin(),
                        {"caps", "caps",
                         // OpenCV's own first: the giver would choose by its
                         // own order within one list.
                         "video/x-raw,format=BGR;"
                         "video/x-raw,format={RGB,BGRx,RGBA,GRAY8};"
                         "video/x-raw"});
      }
      out_.pieces.push_back(
          {variables_[name], kSink, name, std::move(settings)});
      out_.joints.push_back({variables_[p.element],
                             p.element,
                             p.pad,
                             -1,
                             variables_[name],
                             name,
                             "sink",
                             {}});
    } else {
      out_.pieces.push_back({variables_[name],
                             kSource,
                             name,
                             {{"do-timestamp", "boolean", "true"},
                              {"format", "enum", "time"},
                              {"is-live", "boolean", "true"}}});
      out_.joints.push_back({variables_[name],
                             name,
                             "src",
                             -1,
                             variables_[p.element],
                             p.element,
                             p.pad,
                             {}});
    }
    out_.pictures.push_back({members_.Fresh(p.name), name, p.element, p.is_src,
                             p.is_src && GivesCard(p.element, p.pad)});
  }

  engine::Catalog& catalog_;
  const Order& order_;
  const model::Plan& plan_;
  Outline out_;
  Names local_, members_;
  std::map<std::string, model::FactoryInfo> known_;
  std::map<std::string, std::string> variables_;
};

}  // namespace

std::string Joined(const std::vector<std::string>& words) {
  std::string all;
  for (const std::string& w : words) all += (all.empty() ? "" : ", ") + w;
  return all;
}

std::string OneLine(const std::string& text) {
  std::string out;
  for (const char c : text) {
    const bool space = std::isspace(static_cast<unsigned char>(c));
    if (space && (out.empty() || out.back() == ' ')) continue;
    if (c == '\\') continue;
    out += space ? ' ' : c == '"' ? '\'' : c;
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  if (!out.empty() && out.back() != '.' && out.back() != '!') out += '.';
  return out;
}

bool IsNumber(const Value& value) {
  static const std::set<std::string> kKinds{"int",    "uint",  "int64",
                                            "uint64", "float", "double"};
  if (!kKinds.contains(value.kind)) return false;
  const bool real = value.kind == "float" || value.kind == "double";
  const std::string& t = value.text;
  const std::size_t first = !t.empty() && t[0] == '-' ? 1 : 0;
  // "010" is another number in C++, and none in Python.
  if (t.size() == first ||
      (t[first] == '0' && t.size() > first + 1 && t[first + 1] != '.')) {
    return false;
  }
  int dots = 0;
  for (std::size_t i = first; i < t.size(); ++i) {
    if (t[i] == '.' && real && i > first && i + 1 < t.size()) {
      if (++dots > 1) return false;
    } else if (t[i] < '0' || t[i] > '9') {
      return false;
    }
  }
  return true;
}

namespace {

std::string WordsOf(const engine::CameraDesk& desk) {
  const std::string room = std::to_string(desk.room);
  if (desk.now >= desk.room) {
    return "No room for another: " + desk.element + "'s max-batch-size is " +
           room + ", and " + std::to_string(desk.now) + " are there.";
  }
  std::string words = std::to_string(desk.now) + " now, room for " + room +
                      " (max-batch-size).";
  if (desk.shown > 0 && desk.shown < desk.room) {
    words += " The grid shows " + std::to_string(desk.shown) + ".";
  }
  return words;
}

}  // namespace

std::string RoomText(const engine::CameraDesk& desk) {
  return "There is room for " + std::to_string(desk.room) + ": max-batch-size.";
}

std::vector<Door> DoorsOf(const Outline& outline) {
  using Kind = Door::Kind;
  std::vector<Door> doors;
  for (const Setting& s : outline.settings) {
    const bool open = s.change == model::Change::kWhilePlaying ||
                      s.change == model::Change::kNotSaid;
    doors.push_back(
        {Kind::kSetting,
         s.name,
         s.element,
         s.property + " of " + s.element + ". " + model::Say(s.change),
         open,
         {}});
  }
  if (const auto& desk = outline.cameras) {
    doors.push_back({Kind::kCameras,
                     "add_camera",
                     desk->element,
                     WordsOf(*desk),
                     desk->now < desk->room,
                     {}});
  }
  if (const auto& finding = outline.finding) {
    doors.push_back({Kind::kEvent,
                     finding->name,
                     finding->elements.front(),
                     "Each picture behind " + Joined(finding->elements) +
                         ", and what the models found on it: label, place, id.",
                     true,
                     {}});
  }
  for (const Command& c : outline.commands) {
    doors.push_back({Kind::kCommand,
                     c.name,
                     c.element,
                     "Asks " + c.element + " for " + c.signal + ".",
                     true,
                     {}});
  }
  for (const Message& m : outline.messages) {
    doors.push_back(
        {Kind::kEvent,
         m.name,
         m.element,
         m.element + " posts " + m.message +
             (m.fields.empty() ? "." : ": " + Joined(m.fields) + "."),
         true,
         {}});
  }
  for (const Event& e : outline.events) {
    doors.push_back({Kind::kEvent,
                     e.name,
                     e.element,
                     e.element + " tells of " + e.signal + ".",
                     true,
                     {}});
  }
  for (const Picture& p : outline.pictures) {
    const char* const words =
        p.on_card  ? "Its pictures stay on the graphics card, where a program "
                     "cannot read them. Put nvvideoconvert there."
        : p.is_src ? "Your program takes what comes out there."
                   : "Your program gives what goes in there.";
    doors.push_back({Kind::kPicture,
                     (p.is_src ? "read_" : "push_") + p.name,
                     p.drawn,
                     words,
                     !p.on_card,
                     {}});
  }
  return doors;
}

std::variant<Outline, std::string> OutlineOf(engine::Catalog& catalog,
                                             const Order& order) {
  return Drafter(catalog, order).Draft();
}

}  // namespace gps::ship
