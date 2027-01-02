// extraction.cc – see extraction.h.
// SPDX-License-Identifier: MIT
#include "doc/extraction/extraction.h"

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "doc/planning/planning.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"

namespace gps::doc {
namespace {

using model::Graph;
using Boxes = std::set<std::string>;

// The names inside the template: an element keeps its own, one that a template
// among the boxes placed has a new one.
class Names {
 public:
  explicit Names(const std::map<std::string, Member>& placed) {
    for (const auto& [now, was] : placed) {
      now_[{was.reference, was.inside}] = now;
    }
  }

  // element and what follows it (a pad, a property) as the template's box is
  // asked for them: "<member>.<rest>".
  std::string Of(const std::string& element, const std::string& rest) const {
    const auto member = model::SplitMember(rest);
    if (member) {
      const auto it = now_.find({element, member->first});
      if (it != now_.end()) return it->second + "." + member->second;
    }
    return element + "." + rest;
  }

 private:
  std::map<std::pair<std::string, std::string>, std::string> now_;
};

struct Cut {
  Graph content;
  Names names;
};

// A file that is named from the document's folder is named in full: the
// template is used from others.
void NameFiles(Graph& content, const std::string& folder) {
  const auto planned = PlanOf(content);
  const auto* plan = std::get_if<model::Plan>(&planned);
  if (!plan) return;
  for (const model::Plan::Element& e : Placed(*plan, folder).elements) {
    content.Find(e.name)->props = e.props;
  }
}

std::variant<Cut, std::string> CutOut(const Session& session,
                                      const Boxes& boxes) {
  const Graph& doc = session.graph();
  Graph part;
  Graph::Header header = doc.header();
  header.complete = false;
  header.note.clear();
  part.SetHeader(header);
  for (Graph::Element e : doc.elements()) {
    if (!boxes.contains(e.name)) continue;
    e.group.clear();
    part.Add(e);
  }
  for (const Graph::Template& t : doc.templates()) {
    if (boxes.contains(t.id) && doc.IsReference(t)) part.Add(t);
  }
  if (part.empty()) return "there is nothing to make a template of";
  for (const Graph::Link& l : doc.links()) {
    if (boxes.contains(l.src.element) && boxes.contains(l.sink.element)) {
      part.Add(l);
    }
  }
  for (const Graph::Expose& x : doc.exposed()) {
    if (boxes.contains(x.element)) part.Add(x);
  }
  std::map<std::string, Member> placed;
  auto opened = Expand(part, session.templates(), &placed);
  if (auto* why = std::get_if<std::string>(&opened)) return *why;
  Graph content = std::get<Graph>(std::move(opened));
  NameFiles(content, session.folder());
  return Cut{std::move(content), Names(placed)};
}

Boxes AllOf(const Graph& doc) {
  Boxes all;
  for (const Graph::Element& e : doc.elements()) all.insert(e.name);
  for (const Graph::Template& t : doc.templates()) {
    if (doc.IsReference(t)) all.insert(t.id);
  }
  return all;
}

// The boxes that links from these lead to, or (back) come from.
Boxes Beyond(const Graph& doc, const Boxes& boxes, bool back) {
  Boxes found;
  for (bool more = true; more;) {
    more = false;
    for (const Graph::Link& l : doc.links()) {
      const std::string& from = back ? l.sink.element : l.src.element;
      const std::string& to = back ? l.src.element : l.sink.element;
      if ((boxes.contains(from) || found.contains(from)) &&
          !boxes.contains(to)) {
        more |= found.insert(to).second;
      }
    }
  }
  return found;
}

// What a template places is linked before what the document links. An element
// that numbers its inputs as they come (a muxer's cameras) would count them
// another way.
std::optional<std::string> OrderLost(const Graph& doc, const Boxes& boxes) {
  std::set<model::SinkPadKey> from_outside;
  for (const Graph::Link& l : doc.links()) {
    if (!boxes.contains(l.sink.element) || !l.sink.IsRequestTemplate()) {
      continue;
    }
    if (!boxes.contains(l.src.element)) {
      from_outside.insert(l.sink);
    } else if (from_outside.contains(l.sink)) {
      return "the inputs of " + l.sink.element +
             " would be numbered another way: select all that is linked to "
             "it, or leave it out";
    }
  }
  return std::nullopt;
}

// The records of old template copies whose elements are all gone: one that
// holds nothing would be taken for a reference.
void DropEmptyCopies(Graph& graph, const Graph& before) {
  const auto is_empty = [&](const Graph::Template& t) {
    if (!graph.IsReference(t)) return false;
    return std::ranges::any_of(
        before.templates(), [&](const Graph::Template& was) {
          return was.id == t.id && !before.IsReference(was);
        });
  };
  while (std::erase_if(graph.templates(), is_empty) > 0) {
  }
}

// The document with one box that refers to the template in the boxes' place.
Graph InPlace(const Graph& doc, const Boxes& boxes, const Names& names,
              const std::string& name, std::string& box) {
  Graph out = doc;
  const auto is_in = [&](const std::string& n) { return boxes.contains(n); };
  std::erase_if(out.elements(), [&](const auto& e) { return is_in(e.name); });
  std::erase_if(out.templates(), [&](const auto& t) { return is_in(t.id); });
  std::erase_if(out.links(), [&](const Graph::Link& l) {
    return is_in(l.src.element) && is_in(l.sink.element);
  });
  DropEmptyCopies(out, doc);

  model::ElementNames free(doc);
  box = free.Fresh(name);
  Graph::Header header = out.header();
  header.next = free.next();
  out.SetHeader(header);
  out.Add(Graph::Template{box, {{"template", name}}});
  for (Graph::Link& l : out.links()) {
    if (is_in(l.src.element)) {
      l.src.template_name = names.Of(l.src.element, l.src.template_name);
      l.src.element = box;
    }
    if (is_in(l.sink.element)) {
      l.sink.name = names.Of(l.sink.element, l.sink.name);
      l.sink.element = box;
    }
  }
  for (Graph::Expose& x : out.exposed()) {
    if (!is_in(x.element)) continue;
    x.property = names.Of(x.element, x.property);
    x.element = box;
  }
  return out;
}

// A template of this name that a document would find, and not the library's.
std::optional<std::string> Another(const Session& session,
                                   const ExtractOrder& order) {
  for (const TemplateFile& f : session.TemplateFiles()) {
    if (f.name != order.name) continue;
    if (!order.overwrite) {
      return "there is a template at " + f.path + " already";
    }
    if (order.in_place && !session.InLibrary(f)) {
      return "this pipeline would use the one at " + f.path +
             " instead: choose another name";
    }
  }
  return std::nullopt;
}

}  // namespace

std::variant<Extract, std::string> ExtractOf(const Session& session,
                                             const Boxes& boxes) {
  const Graph& doc = session.graph();
  const Boxes taken = boxes.empty() ? AllOf(doc) : boxes;
  const auto answer = CutOut(session, taken);
  if (const auto* why = std::get_if<std::string>(&answer)) return *why;
  const Cut& cut = std::get<Cut>(answer);
  Extract extract;
  for (const Graph::Element& e : cut.content.elements()) {
    extract.elements.push_back(e.factory);
  }
  for (const Graph::Link& l : doc.links()) {
    const bool from = taken.contains(l.src.element);
    const bool to = taken.contains(l.sink.element);
    if (from && !to) {
      extract.outputs.push_back(cut.names.Of(
          l.src.element, model::PadName(l.src.template_name, l.src.ordinal)));
    } else if (to && !from) {
      extract.inputs.push_back(cut.names.Of(l.sink.element, l.sink.name));
    }
  }
  for (const Graph::Expose& x : cut.content.exposed()) {
    extract.parameters.push_back(x.name);
  }
  const Boxes before = Beyond(doc, taken, true);
  for (const std::string& box : Beyond(doc, taken, false)) {
    if (before.contains(box)) extract.between.push_back(box);
  }
  extract.not_in_place = OrderLost(doc, taken);
  return extract;
}

std::variant<Extracted, std::string> MakeTemplate(Session& session,
                                                  const ExtractOrder& order) {
  const Graph& doc = session.graph();
  const Boxes taken = order.boxes.empty() ? AllOf(doc) : order.boxes;
  const auto answer = CutOut(session, taken);
  if (const auto* why = std::get_if<std::string>(&answer)) return *why;
  const Cut& cut = std::get<Cut>(answer);
  if (order.in_place) {
    if (auto why = OrderLost(doc, taken)) return *why;
  }
  if (auto why = Another(session, order)) return *why;
  if (auto why =
          session.SaveTemplate(cut.content, order.name, order.overwrite)) {
    return *why;
  }
  Extracted made;
  if (!order.in_place) return made;
  if (auto why = session.Edit([&](Graph& graph) -> std::optional<std::string> {
        graph = InPlace(graph, taken, cut.names, order.name, made.box);
        return std::nullopt;
      })) {
    return *why;
  }
  return made;
}

}  // namespace gps::doc
