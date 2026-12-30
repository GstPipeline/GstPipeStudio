// mending.h – puts into a document what its links and its elements lack.
// Secret: how it is known that an edit has helped, and that what was done in
// vain is undone.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_MENDING_MENDING_H_
#define GPS_DOC_MENDING_MENDING_H_

#include <string>
#include <variant>
#include <vector>

#include "doc/problems/problems.h"
#include "doc/session/session.h"
#include "engine/api/api.h"

namespace gps::doc {

struct Mended {
  // "Put videoconvert behind scale", "Set batch-size to 2 in mux".
  std::vector<std::string> made;
  std::vector<Problem> left;  // what a check says of it as it is then
};

// Checks, does what helps and checks again, until nothing more is known to
// help. Each edit is a step that can be undone; nothing is saved.
// The string: why it cannot be checked.
std::variant<Mended, std::string> Mend(Session& session,
                                       engine::Catalog& catalog,
                                       const engine::CancelToken& cancel);

}  // namespace gps::doc

#endif  // GPS_DOC_MENDING_MENDING_H_
