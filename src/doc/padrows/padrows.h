// padrows.h – which rows of pads a box shows.
// Secret: what is shown of a pad that is not there from the beginning. One that
// comes while playing (Sometimes) may come until a check has seen the element's
// outputs; then those that came are shown, by their own names, and no others.
// One that is made when it is asked for (Request) has a row for each link, and
// below them one for the next.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PADROWS_PADROWS_H_
#define GPS_DOC_PADROWS_PADROWS_H_

#include <map>
#include <set>
#include <string>
#include <vector>

#include "model/catalog/catalog.h"
#include "model/graph/graph.h"

namespace gps::doc {

// Each box's pads, as the catalog has them: by element name or reference id.
using Pads = std::map<std::string, std::vector<model::PadTemplateInfo>>;

// What a check saw of a box's outputs, each by the text a link names it with
// ("video_%u#0").
struct SeenPads {
  std::map<std::string, std::string> names;  // those that came: "video_0"
  std::set<std::string> missing;             // a link needs it; it never came
  bool all = false;                          // no other will come
  bool operator==(const SeenPads&) const = default;
};
using Seen = std::map<std::string, SeenPads>;  // by box

struct PadRow {
  enum class State {
    kThere,
    kMaybe,  // it may come: no check has said
    kNever,  // a link needs it, and it did not come
    kNew     // made when something is linked to it
  };
  std::string id;    // one of its own in the box: "src", "src_%u#1"
  std::string link;  // what a new link from or to it names
  std::string name;  // as it is shown: "src_1"
  std::string template_name;
  bool is_src = false;
  State state = State::kThere;
  bool linked = false;
  bool operator==(const PadRow&) const = default;
};

// The rows of one box, a template's below one another. A pad that only a link
// names has one too.
std::vector<PadRow> RowsOf(const model::Graph& graph, const std::string& box,
                           const std::vector<model::PadTemplateInfo>& pads,
                           const SeenPads& seen = {});

struct LinkRows {  // the ids of the rows it joins
  std::string src;
  std::string sink;
};
std::vector<LinkRows> RowsOfLinks(const model::Graph& graph);  // in their order

}  // namespace gps::doc

#endif  // GPS_DOC_PADROWS_PADROWS_H_
