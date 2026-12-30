// planning.cc – see planning.h.
// SPDX-License-Identifier: MIT
#include "doc/planning/planning.h"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "doc/conffile/conffile.h"
#include "doc/templates/templates.h"
#include "engine/api/api.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::doc {

std::variant<model::Plan, model::PlanError> PlanOf(const model::Graph& graph) {
  // A template copy that holds nothing in the document is a reference;
  // doc.templates opens it before planning. A copy whose members are in the
  // document is only bookkeeping; its elements run as they are.
  for (const model::Graph::Template& t : graph.templates()) {
    if (graph.IsReference(t)) {
      return model::PlanError{"template " + *t.Get("template") +
                              ": the reference was not opened"};
    }
  }

  model::Plan plan;
  for (const auto& e : graph.elements()) {
    plan.elements.push_back({e.name, e.factory, e.props, e.request_src});
  }
  for (const auto& l : graph.links()) {
    plan.links.push_back({l.src, l.sink, l.caps, l.sink_pad_props});
  }
  for (const auto& x : graph.exposed()) {
    plan.params.push_back({x.name, x.element, x.property});
  }
  if (auto error = model::Check(plan)) return *error;
  return plan;
}

std::variant<model::Plan, std::string> PlanOfDocument(
    const model::Graph& graph, const std::string& folder,
    const std::vector<std::string>& libraries) {
  auto opened = Expand(graph, FileSource(folder, libraries));
  if (auto* why = std::get_if<std::string>(&opened)) return *why;
  auto planned = PlanOf(std::get<model::Graph>(opened));
  if (auto* e = std::get_if<model::PlanError>(&planned)) return e->message;
  return std::get<model::Plan>(std::move(planned));
}

std::variant<model::Plan, std::string> PlanOfConf(
    std::string_view conf_text, const std::string& folder,
    const std::vector<std::string>& libraries) {
  auto read = ReadConf(conf_text);
  if (auto* e = std::get_if<ConfError>(&read)) return e->text();
  return PlanOfDocument(std::get<model::Graph>(read), folder, libraries);
}

std::variant<model::Plan, std::string> PlanOfFile(
    const std::string& path, const std::vector<std::string>& libraries) {
  const auto text = os::ReadFile(path);
  if (!text) return "cannot read " + path;
  auto planned = PlanOfConf(*text, os::FolderOf(path), libraries);
  if (auto* plan = std::get_if<model::Plan>(&planned)) {
    return Placed(std::move(*plan), os::FolderOf(path));
  }
  return planned;
}

std::optional<std::string> FileBeside(const model::Plan& plan,
                                      const std::string& element,
                                      const std::string& property,
                                      const std::string& value,
                                      const std::string& folder) {
  if (folder.empty() || value.empty() || value[0] == '/') return std::nullopt;
  if (property.ends_with("location")) {
    bool begins = true, ends = true;
    for (const model::Plan::Link& l : plan.links) {
      if (l.sink.element == element) begins = false;
      if (l.src.element == element) ends = false;
    }
    if (ends && !begins) return std::nullopt;
  }
  const std::string path = os::AbsolutePath(folder) + "/" + value;
  if (!os::Exists(path) || os::IsFolder(path)) return std::nullopt;
  return path;
}

model::Plan Placed(model::Plan plan, const std::string& folder) {
  for (model::Plan::Element& e : plan.elements) {
    for (auto& [property, value] : e.props) {
      if (auto path = FileBeside(plan, e.name, property, value, folder)) {
        value = std::move(*path);
      }
    }
  }
  return plan;
}

model::Plan Reached(
    const model::Plan& plan,
    const std::function<bool(const std::string& factory)>& is_source) {
  std::set<std::string> in;
  std::vector<std::string> todo;
  for (const auto& e : plan.elements) {
    if (is_source(e.factory) && in.insert(e.name).second) {
      todo.push_back(e.name);
    }
  }
  while (!todo.empty()) {
    const std::string from = todo.back();
    todo.pop_back();
    for (const auto& l : plan.links) {
      if (l.src.element == from && in.insert(l.sink.element).second) {
        todo.push_back(l.sink.element);
      }
    }
  }
  model::Plan out;
  for (const auto& e : plan.elements) {
    if (in.count(e.name)) out.elements.push_back(e);
  }
  for (const auto& l : plan.links) {
    if (in.count(l.src.element)) out.links.push_back(l);  // its sink is in too
  }
  for (const auto& p : plan.params) {
    if (in.count(p.element)) out.params.push_back(p);
  }
  return out;
}

SelectedPlan SelectPlayed(
    const model::Plan& whole,
    const std::function<bool(const std::string& factory)>& is_source) {
  model::Plan reached = Reached(whole, is_source);
  if (reached.elements.empty()) return {whole, {}};
  std::vector<std::string> left;
  for (const auto& e : whole.elements) {
    if (!reached.Find(e.name)) left.push_back(e.name);
  }
  return {std::move(reached), std::move(left)};
}

SelectedPlan SelectPlayed(const model::Plan& whole, engine::Catalog& catalog) {
  return SelectPlayed(whole, [&, known = std::map<std::string, bool>()](
                                 const std::string& factory) mutable {
    const auto it = known.find(factory);
    if (it != known.end()) return it->second;
    const auto answer = catalog.Factory(factory);
    const auto* info = std::get_if<model::FactoryInfo>(&answer);
    return known[factory] = !info || info->entry.is_source;
  });
}

std::variant<SelectedPlan, std::string> SelectOnly(
    const model::Plan& whole, const std::vector<std::string>& names) {
  std::set<std::string> chosen;
  for (const std::string& item : names) {
    for (std::size_t start = 0;;) {
      const std::size_t comma = item.find(',', start);
      const std::string part = item.substr(
          start, comma == std::string::npos ? comma : comma - start);
      if (!part.empty()) {
        if (!whole.Find(part)) return "no element " + part;
        chosen.insert(part);
      }
      if (comma == std::string::npos) break;
      start = comma + 1;
    }
  }
  if (chosen.empty()) return std::string("name at least one element");
  SelectedPlan selected;
  for (const auto& e : whole.elements) {
    if (chosen.contains(e.name)) {
      selected.plan.elements.push_back(e);
    } else {
      selected.left.push_back(e.name);
    }
  }
  for (const auto& l : whole.links) {
    if (chosen.contains(l.src.element) && chosen.contains(l.sink.element)) {
      selected.plan.links.push_back(l);
    }
  }
  for (const auto& p : whole.params) {
    if (chosen.contains(p.element)) selected.plan.params.push_back(p);
  }
  return selected;
}

std::variant<SelectedPlan, std::string> SelectTarget(
    const model::Plan& whole, engine::Catalog& catalog, bool played,
    const std::vector<std::string>& only) {
  if (played) return SelectPlayed(whole, catalog);
  if (!only.empty()) return SelectOnly(whole, only);
  return SelectedPlan{whole, {}};
}

}  // namespace gps::doc
