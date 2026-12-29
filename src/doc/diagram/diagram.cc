// diagram.cc – see diagram.h.
// SPDX-License-Identifier: MIT
#include "doc/diagram/diagram.h"

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "doc/padrows/padrows.h"
#include "geometry/geometry.h"
#include "layoutengine/layoutengine.h"
#include "model/catalog/catalog.h"
#include "model/graph/graph.h"
#include "routing/routing.h"

namespace gps::doc {
namespace {

std::vector<std::string> Ids(const model::Graph& graph) {
  std::vector<std::string> ids;
  for (const auto& e : graph.elements()) ids.push_back(e.name);
  for (const auto& t : graph.templates()) {
    if (graph.IsReference(t)) ids.push_back(t.id);
  }
  return ids;
}

double Down(const BoxSize& size, const std::string& pad) {
  const auto it = size.pads.find(pad);
  return it == size.pads.end() ? size.height / 2 : it->second;
}

}  // namespace

std::vector<DiagramBox> BoxesOf(const model::Graph& graph, const Pads& pads,
                                const Seen& seen) {
  std::vector<DiagramBox> boxes;
  for (const std::string& id : Ids(graph)) {
    const auto known = pads.find(id);
    const auto came = seen.find(id);
    boxes.push_back(
        {id, RowsOf(graph, id,
                    known == pads.end() ? std::vector<model::PadTemplateInfo>{}
                                        : known->second,
                    came == seen.end() ? SeenPads{} : came->second)});
  }
  return boxes;
}

BoxSize SizeOf(const std::map<std::string, BoxSize>& sizes,
               const std::string& box) {
  const auto it = sizes.find(box);
  return it == sizes.end() ? BoxSize{kUnmeasuredWidth, kUnmeasuredHeight, {}}
                           : it->second;
}

std::map<std::string, layoutengine::Placed> Placement(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& kept, double width) {
  std::vector<layoutengine::Box> boxes;
  for (const std::string& id : Ids(graph)) {
    const BoxSize size = SizeOf(sizes, id);
    boxes.push_back({id, size.width, size.height});
  }
  std::vector<layoutengine::Edge> edges;
  const std::vector<LinkRows> rows = RowsOfLinks(graph);
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const model::Graph::Link& l = graph.links()[i];
    edges.push_back({l.src.element, l.sink.element,
                     Down(SizeOf(sizes, l.src.element), rows[i].src),
                     Down(SizeOf(sizes, l.sink.element), rows[i].sink)});
  }
  return kept.empty() ? layoutengine::LayOut(boxes, edges, width)
                      : geometry::FillIn(boxes, edges, kept);
}

std::vector<routing::Way> WaysOf(
    const model::Graph& graph, const std::map<std::string, BoxSize>& sizes,
    const std::map<std::string, layoutengine::Placed>& places) {
  std::vector<routing::Rect> boxes;
  for (const auto& [id, at] : places) {
    const BoxSize size = SizeOf(sizes, id);
    boxes.push_back({at.x, at.y, size.width, size.height});
  }
  std::vector<routing::Link> links;
  std::vector<std::size_t> of;  // the graph's number of each
  const std::vector<LinkRows> rows = RowsOfLinks(graph);
  for (std::size_t i = 0; i < graph.links().size(); ++i) {
    const model::Graph::Link& l = graph.links()[i];
    const auto from = places.find(l.src.element);
    const auto to = places.find(l.sink.element);
    if (from == places.end() || to == places.end()) continue;
    const BoxSize src = SizeOf(sizes, l.src.element);
    links.push_back(
        {{from->second.x + src.width, from->second.y + Down(src, rows[i].src)},
         {to->second.x,
          to->second.y + Down(SizeOf(sizes, l.sink.element), rows[i].sink)}});
    of.push_back(i);
  }
  std::vector<routing::Way> found = routing::Ways(boxes, links);
  std::vector<routing::Way> ways(graph.links().size());
  for (std::size_t i = 0; i < of.size(); ++i) ways[of[i]] = std::move(found[i]);
  return ways;
}

}  // namespace gps::doc
