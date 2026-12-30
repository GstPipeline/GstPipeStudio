// ownsource.h – the pipeline's own element, not built yet, told as that.
// Secret: how the source of an element is known beside a document (a folder of
// its name, as gps-element keeps one), and what a person types to build it.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_OWNSOURCE_OWNSOURCE_H_
#define GPS_DOC_OWNSOURCE_OWNSOURCE_H_

#include <string>

#include "engine/api/api.h"

namespace gps::doc {

// folder: the document's; "": it is in no file. What is not installed and has
// no source there is told as before.
engine::Report WithSources(engine::Report report, const std::string& folder);

}  // namespace gps::doc

#endif  // GPS_DOC_OWNSOURCE_OWNSOURCE_H_
