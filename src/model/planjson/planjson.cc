// planjson.cc – see planjson.h.
// SPDX-License-Identifier: MIT
#include "model/planjson/planjson.h"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "json/json.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::model {
namespace {

std::optional<std::pair<std::string, std::string>> SplitKey(
    const std::string& text) {
  const std::size_t dot = text.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 >= text.size()) {
    return std::nullopt;
  }
  return std::pair{text.substr(0, dot), text.substr(dot + 1)};
}

std::string Text(const json::Value& object, const char* key) {
  const json::Value* v = object.Find(key);
  return v && v->type == json::Value::Type::kString ? v->text : "";
}

std::map<std::string, std::string> StringMap(const json::Value& object,
                                             const char* key) {
  std::map<std::string, std::string> out;
  const json::Value* v = object.Find(key);
  if (!v || v->type != json::Value::Type::kObject) return out;
  for (const auto& [k, val] : v->members) {
    if (val.type == json::Value::Type::kString) out[k] = val.text;
  }
  return out;
}

std::map<std::string, int> IntMap(const json::Value& object, const char* key) {
  std::map<std::string, int> out;
  const json::Value* v = object.Find(key);
  if (!v || v->type != json::Value::Type::kObject) return out;
  for (const auto& [k, val] : v->members) {
    if (val.type == json::Value::Type::kNumber) {
      out[k] = static_cast<int>(val.number);
    }
  }
  return out;
}

void WriteMap(json::Writer& w, const std::map<std::string, std::string>& m) {
  w.BeginObject();
  for (const auto& [k, v] : m) w.Key(k).String(v);
  w.End();
}

void WriteIntMap(json::Writer& w, const std::map<std::string, int>& m) {
  w.BeginObject();
  for (const auto& [k, v] : m) w.Key(k).Integer(v);
  w.End();
}

}  // namespace

std::string ToJson(const Plan& plan) {
  json::Writer w;
  w.BeginObject().Key("elements").BeginArray();
  for (const Plan::Element& e : plan.elements) {
    w.BeginObject()
        .Key("name")
        .String(e.name)
        .Key("factory")
        .String(e.factory)
        .Key("props");
    WriteMap(w, e.props);
    w.Key("requestSrc");
    WriteIntMap(w, e.request_src);
    w.End();
  }
  w.End().Key("links").BeginArray();
  for (const Plan::Link& l : plan.links) {
    w.BeginObject()
        .Key("src")
        .String(DisplayName(l.src))
        .Key("sink")
        .String(DisplayName(l.sink))
        .Key("caps")
        .String(l.caps)
        .Key("sinkPadProps");
    WriteMap(w, l.sink_pad_props);
    w.End();
  }
  w.End().Key("params").BeginArray();
  for (const Plan::Param& p : plan.params) {
    w.BeginObject()
        .Key("name")
        .String(p.name)
        .Key("element")
        .String(p.element)
        .Key("property")
        .String(p.property)
        .End();
  }
  return w.End().End().str();
}

std::optional<Plan> PlanOf(const std::string& json) {
  const auto v = json::Parse(json);
  if (!v || v->type != json::Value::Type::kObject) return std::nullopt;
  Plan plan;
  if (const json::Value* elements = v->Find("elements");
      elements && elements->type == json::Value::Type::kArray) {
    for (const json::Value& e : elements->items) {
      if (e.type != json::Value::Type::kObject) continue;
      plan.elements.push_back({Text(e, "name"), Text(e, "factory"),
                               StringMap(e, "props"), IntMap(e, "requestSrc")});
    }
  }
  if (const json::Value* links = v->Find("links");
      links && links->type == json::Value::Type::kArray) {
    for (const json::Value& l : links->items) {
      if (l.type != json::Value::Type::kObject) continue;
      Plan::Link link;
      if (auto split = SplitKey(Text(l, "src"))) {
        if (auto key = SrcFromText(split->first, split->second)) {
          link.src = *key;
        }
      }
      if (auto split = SplitKey(Text(l, "sink"))) {
        link.sink = {split->first, split->second};
      }
      link.caps = Text(l, "caps");
      link.sink_pad_props = StringMap(l, "sinkPadProps");
      plan.links.push_back(std::move(link));
    }
  }
  if (const json::Value* params = v->Find("params");
      params && params->type == json::Value::Type::kArray) {
    for (const json::Value& p : params->items) {
      if (p.type != json::Value::Type::kObject) continue;
      plan.params.push_back(
          {Text(p, "name"), Text(p, "element"), Text(p, "property")});
    }
  }
  return plan;
}

}  // namespace gps::model
