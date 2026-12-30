// peek.h – one box of a pipeline at a glance, while it plays.
// Secret: which facts are told of it, in which order and words (a queue keeps a
// picture, the others work on it; what never happened is not said), what of a
// format counts as changed by the box, which pads are told as one, and which
// times are "mostly".
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PEEK_PEEK_H_
#define GPS_DOC_PEEK_PEEK_H_

#include <map>
#include <string>
#include <vector>

#include "doc/trend/trend.h"

namespace gps::doc {

struct Trait {
  std::string text;      // "1280×720", "on the graphics card (NVMM)"
  bool changed = false;  // it came in as something else
  bool operator==(const Trait&) const = default;
};
// What comes in from, or goes out to, one box, or several alike.
struct Side {
  std::string with;  // "cam", "show, file and 3 more"; "": not known
  std::string kind;  // "Pictures, not compressed"; "": nothing has come yet
  std::vector<Trait> traits;
  bool same = false;  // it goes out as it came in
  std::string rate;   // "25 pictures a second, 4.1 Mbit/s"; "": not measured
};
struct Fact {
  std::string name;   // "Works on each picture"
  std::string value;  // "6.1 ms"
  std::string more;   // "mostly 5.8 to 9.4 ms"
};
struct Peek {
  std::string box;
  // "nvinfer: Finds objects with a model"; left to whoever knows the catalog.
  std::string about;
  std::vector<Side> in, out;  // {}: it begins, or ends, the pipeline
  std::vector<Fact> facts;
  // How the first fact went over the kept time, in ms; {}: it is no time.
  std::vector<Trend::Timed> course;
  std::string hint;  // a last sentence: what to do to be told more; "": none
};

// Of a run. owners: element -> its box; one not there is its own box.
Peek PeekOf(const std::string& box, const Trend& trend,
            const std::map<std::string, std::string>& owners);

// What a link between two boxes carried when it was last checked.
struct Carried {
  std::string from, to;
  std::string caps;
};
// Before there is a run.
Peek PeekOf(const std::string& box, const std::vector<Carried>& links);

}  // namespace gps::doc

#endif  // GPS_DOC_PEEK_PEEK_H_
