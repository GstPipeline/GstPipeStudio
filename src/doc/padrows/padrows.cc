// padrows.cc – see padrows.h.
// SPDX-License-Identifier: MIT
#include "doc/padrows/padrows.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {
namespace {

using model::PadPresence;
using model::PadTemplateInfo;
using model::SrcPadKey;
using State = PadRow::State;

std::string SinkId(const std::string& pad, int number) {
  return pad + "#" + std::to_string(number);
}

class Rows {
 public:
  Rows(const model::Graph& graph, const std::string& box,
       const std::vector<PadTemplateInfo>& pads, const SeenPads& seen)
      : graph_(graph), box_(box), seen_(seen) {
    for (const model::Graph::Link& l : graph.links()) {
      if (l.src.element == box) {
        from_[l.src.template_name].insert(l.src.ordinal);
      }
      if (l.sink.element == box) ++to_[l.sink.name];
    }
    only_one_comes_ =
        std::ranges::count_if(pads, [](const auto& t) {
          return t.is_src && t.presence == PadPresence::kSometimes;
        }) == 1;
  }

  std::vector<PadRow> Of(const std::vector<PadTemplateInfo>& pads) {
    for (const PadTemplateInfo& t : pads) {
      if (!t.is_src) {
        AddSink(t.name, t.presence == PadPresence::kRequest);
      } else if (t.presence == PadPresence::kAlways) {
        const auto key = model::SrcFromText(box_, t.name);
        AddSrc(key->template_name, key->ordinal, State::kThere);
      } else if (t.presence == PadPresence::kRequest) {
        AddAsked(t.name);
      } else {
        AddComing(t.name);
      }
    }
    // Those that only a link names.
    for (const auto& [name, ordinals] : from_) {
      for (const int ordinal : ordinals) {
        const std::string id = model::PadText({box_, name, ordinal});
        if (Has(id)) continue;
        AddSrc(name, ordinal,
               seen_.missing.contains(id) ? State::kNever : State::kThere);
      }
    }
    for (const auto& [name, count] : to_) {
      if (!Has(model::IsTemplateName(name) ? SinkId(name, 0) : name)) {
        AddSink(name, false);
      }
    }
    return std::move(rows_);
  }

 private:
  bool Has(const std::string& id) const {
    return std::ranges::find(rows_, id, &PadRow::id) != rows_.end();
  }
  bool Linked(const std::string& name, int ordinal) const {
    const auto it = from_.find(name);
    return it != from_.end() && it->second.contains(ordinal);
  }

  void AddSrc(const std::string& name, int ordinal, State state) {
    const std::string id = model::PadText({box_, name, ordinal});
    const auto came = seen_.names.find(id);
    rows_.push_back({id, id,
                     came != seen_.names.end() ? came->second
                                               : model::PadName(name, ordinal),
                     name, true, state, Linked(name, ordinal)});
  }

  void AddSink(const std::string& name, bool is_made) {
    const auto it = to_.find(name);
    const int links = it == to_.end() ? 0 : it->second;
    if (!model::IsTemplateName(name)) {
      const State state = is_made && links == 0 ? State::kNew : State::kThere;
      rows_.push_back({name, name, name, name, false, state, links > 0});
      return;
    }
    for (int i = 0; i < links + (is_made ? 1 : 0); ++i) {
      rows_.push_back({SinkId(name, i), name, model::PadName(name, i), name,
                       false, i < links ? State::kThere : State::kNew,
                       i < links});
    }
  }

  // The outputs that were asked for, and the next.
  void AddAsked(const std::string& name) {
    int count = 0;
    if (const auto it = from_.find(name); it != from_.end()) {
      count = *it->second.rbegin() + 1;
    }
    if (const model::Graph::Element* e = graph_.Find(box_)) {
      const auto asked = e->request_src.find(name);
      if (asked != e->request_src.end()) count = std::max(count, asked->second);
    }
    for (int i = 0; i < count; ++i) {
      AddSrc(name, i, State::kThere);
      // One linked has its pad: another link from there is of the next.
      if (rows_.back().linked) rows_.back().link = name;
    }
    if (count == 0 || model::IsTemplateName(name)) {
      AddSrc(name, count, State::kNew);
    }
  }

  // The outputs that come while it plays.
  void AddComing(const std::string& name) {
    std::map<int, State> rows;
    if (const auto it = from_.find(name); it != from_.end()) {
      for (const int ordinal : it->second) rows[ordinal] = State::kMaybe;
    }
    bool came = false;
    for (const auto& [text, real] : seen_.names) {
      const auto key = model::SrcFromText(box_, text);
      if (!key || key->template_name != name) continue;
      rows[key->ordinal] = State::kThere;
      came = true;
    }
    for (auto& [ordinal, state] : rows) {
      if (state == State::kMaybe &&
          seen_.missing.contains(model::PadText({box_, name, ordinal}))) {
        state = State::kNever;
      }
    }
    // Where one template stands for whatever comes, there may be more than what
    // is linked: the sound beside the picture.
    const bool more = rows.empty() ||
                      (only_one_comes_ && !came && model::IsTemplateName(name));
    if (!seen_.all && more) {
      int next = 0;
      while (rows.contains(next)) ++next;
      rows[next] = State::kMaybe;
    }
    for (const auto& [ordinal, state] : rows) AddSrc(name, ordinal, state);
  }

  const model::Graph& graph_;
  const std::string& box_;
  const SeenPads& seen_;
  std::map<std::string, std::set<int>> from_;  // the links that leave it
  std::map<std::string, int> to_;              // and those that come in
  bool only_one_comes_ = false;
  std::vector<PadRow> rows_;
};

}  // namespace

std::vector<PadRow> RowsOf(const model::Graph& graph, const std::string& box,
                           const std::vector<PadTemplateInfo>& pads,
                           const SeenPads& seen) {
  return Rows(graph, box, pads, seen).Of(pads);
}

std::vector<LinkRows> RowsOfLinks(const model::Graph& graph) {
  std::vector<LinkRows> rows;
  std::map<model::SinkPadKey, int> given;
  for (const model::Graph::Link& l : graph.links()) {
    rows.push_back(
        {model::PadText(l.src), l.sink.IsRequestTemplate()
                                    ? SinkId(l.sink.name, given[l.sink]++)
                                    : l.sink.name});
  }
  return rows;
}

}  // namespace gps::doc
