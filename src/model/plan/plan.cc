// plan.cc – see plan.h.
// SPDX-License-Identifier: MIT
#include "model/plan/plan.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "model/padkey/padkey.h"

namespace gps::model {
namespace {

PlanError Error(const std::string& message) { return PlanError{message}; }

}  // namespace

const Plan::Element* Plan::Find(const std::string& name) const {
  for (const Element& e : elements) {
    if (e.name == name) return &e;
  }
  return nullptr;
}

const Plan::Param* Plan::param(const std::string& name) const {
  for (const Param& p : params) {
    if (p.name == name) return &p;
  }
  return nullptr;
}

std::optional<PlanError> Check(const Plan& plan) {
  std::map<std::string, size_t> index;
  for (size_t i = 0; i < plan.elements.size(); ++i) {
    const Plan::Element& e = plan.elements[i];
    if (!IsElementName(e.name)) {
      return Error("bad element name '" + e.name + "'");
    }
    if (e.factory.empty()) {
      return Error("element " + e.name + " has no factory");
    }
    if (!index.emplace(e.name, i).second) {
      return Error("two elements are named " + e.name);
    }
    for (const auto& r : e.request_src) {
      if (r.second < 0) {
        return Error("element " + e.name +
                     ": a request pad count cannot be negative");
      }
    }
  }

  std::set<SrcPadKey> src_pads;
  std::set<SinkPadKey> sink_pads;
  for (const Plan::Link& l : plan.links) {
    const auto from = index.find(l.src.element),
               to = index.find(l.sink.element);
    if (from == index.end() || to == index.end() ||
        l.src.template_name.empty() || l.sink.name.empty()) {
      return Error("link " + l.src.element + " -> " + l.sink.element +
                   " names a missing element or an empty pad");
    }
    if (!src_pads.insert(l.src).second) {
      return Error("src pad " + DisplayName(l.src) + " has two links");
    }
    if (!l.sink.IsRequestTemplate() && !sink_pads.insert(l.sink).second) {
      return Error("sink pad " + DisplayName(l.sink) + " has two links");
    }
  }
  if (FlowOrder(plan).size() != plan.elements.size()) {
    return Error("the links make a cycle");
  }

  std::set<std::string> names;
  for (const Plan::Param& p : plan.params) {
    if (p.name.empty() || !names.insert(p.name).second) {
      return Error("parameter '" + p.name + "' is empty or named twice");
    }
    if (!index.count(p.element) || p.property.empty()) {
      return Error("parameter '" + p.name +
                   "' names a missing element or property");
    }
  }
  return std::nullopt;
}

std::optional<PlanError> CheckInstalled(const Imported& imported) {
  if (imported.not_installed.empty()) return std::nullopt;
  std::string names;
  for (const std::string& factory : imported.not_installed) {
    names += (names.empty() ? "" : ", ") + factory;
  }
  return Error("not installed on this computer: " + names);
}

std::optional<PlanError> CheckValues(const Plan& plan,
                                     const ParamValues& values) {
  for (const auto& v : values) {
    if (plan.param(v.first)) continue;
    std::string known;
    for (const Plan::Param& p : plan.params) {
      known += (known.empty() ? "" : ", ") + p.name;
    }
    return Error("unknown parameter: " + v.first + ". This pipeline has " +
                 (known.empty() ? "none" : "these: " + known));
  }
  return std::nullopt;
}

Plan With(Plan plan, const ParamValues& values) {
  for (const auto& [name, text] : values) {
    const Plan::Param* p = plan.param(name);
    if (p == nullptr) continue;
    for (Plan::Element& e : plan.elements) {
      if (e.name == p->element) e.props[p->property] = text;
    }
  }
  return plan;
}

std::vector<std::string> FlowOrder(const Plan& plan) {
  const std::size_t n = plan.elements.size();
  std::map<std::string, std::size_t> index;
  for (std::size_t i = 0; i < n; ++i) index.emplace(plan.elements[i].name, i);
  std::vector<std::vector<std::size_t>> downstream(n);
  std::vector<std::size_t> incoming(n, 0);
  for (const Plan::Link& l : plan.links) {
    const auto from = index.find(l.src.element);
    const auto to = index.find(l.sink.element);
    if (from == index.end() || to == index.end()) continue;
    downstream[from->second].push_back(to->second);
    ++incoming[to->second];
  }
  std::vector<std::size_t> wave;
  for (std::size_t i = 0; i < n; ++i) {
    if (incoming[i] == 0) wave.push_back(i);
  }
  std::vector<std::string> order;
  order.reserve(n);
  while (!wave.empty()) {
    std::vector<std::size_t> next_wave;
    for (const std::size_t i : wave) {
      order.push_back(plan.elements[i].name);
      for (const std::size_t to : downstream[i]) {
        if (--incoming[to] == 0) next_wave.push_back(to);
      }
    }
    std::sort(next_wave.begin(), next_wave.end());
    wave = std::move(next_wave);
  }
  return order;
}

std::vector<const Plan::Element*> Before(const Plan& plan,
                                         const std::string& element,
                                         const std::set<std::string>& until) {
  std::vector<const Plan::Element*> out;
  std::set<std::string> seen{element};
  std::vector<std::string> todo{element};
  for (std::size_t i = 0; i < todo.size(); ++i) {
    for (const Plan::Link& l : plan.links) {
      if (l.sink.element != todo[i]) continue;
      const Plan::Element* e = plan.Find(l.src.element);
      if (!e || until.contains(e->factory) || !seen.insert(e->name).second) {
        continue;
      }
      out.push_back(e);
      todo.push_back(e->name);
    }
  }
  return out;
}

std::set<std::string> Behind(const Plan& plan,
                             const std::vector<std::string>& elements,
                             const std::set<std::string>& until) {
  std::set<std::string> out;
  std::vector<std::string> todo = elements;
  while (!todo.empty()) {
    const std::string at = std::move(todo.back());
    todo.pop_back();
    const Plan::Element* from = plan.Find(at);
    if (!from || until.contains(from->factory)) continue;
    for (const Plan::Link& l : plan.links) {
      if (l.src.element == at && out.insert(l.sink.element).second) {
        todo.push_back(l.sink.element);
      }
    }
  }
  return out;
}

}  // namespace gps::model
