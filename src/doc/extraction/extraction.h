// extraction.h – makes a template of some boxes of a pipeline.
// Secret: what the template takes of them: the links between them, the outputs
// that were asked for, the parameters, where their files are. And how the box
// that may stand in their place is linked and set from outside as they were.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_EXTRACTION_EXTRACTION_H_
#define GPS_DOC_EXTRACTION_EXTRACTION_H_

#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "doc/session/session.h"

namespace gps::doc {

// What a template of these boxes would be, to tell before it is made. none: of
// the whole document.
struct Extract {
  std::vector<std::string> elements;  // their factories, in order
  // The ends of the links that are cut: "nvinfer_2.sink".
  std::vector<std::string> inputs, outputs;
  std::vector<std::string> parameters;
  // The document's boxes that stay outside, on a way from one of these to
  // another: forgotten, most often.
  std::vector<std::string> between;
  // Why it cannot stand in their place; it can be made all the same.
  std::optional<std::string> not_in_place;
};
std::variant<Extract, std::string> ExtractOf(
    const Session& session, const std::set<std::string>& boxes);

struct ExtractOrder {
  std::set<std::string> boxes;  // none: the whole document
  std::string name;
  bool overwrite = false;  // a template that has this name
  bool in_place = false;   // the boxes go, one that refers to it comes
};
struct Extracted {
  std::string box;  // the one in their place; "": none
};
// Into the user's library. The string: why not; then nothing changed.
std::variant<Extracted, std::string> MakeTemplate(Session& session,
                                                  const ExtractOrder& order);

}  // namespace gps::doc

#endif  // GPS_DOC_EXTRACTION_EXTRACTION_H_
