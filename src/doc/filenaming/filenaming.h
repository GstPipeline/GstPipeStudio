// filenaming.h – how a document names a file in a setting.
// Secret: an address has its letters escaped, and more of them stand with a
// comma between; a file in the document's folder is named without that folder,
// and found there wherever the program that plays it was started.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_FILENAMING_FILENAMING_H_
#define GPS_DOC_FILENAMING_FILENAMING_H_

#include <optional>
#include <string>
#include <vector>

#include "model/filesetting/filesetting.h"
#include "model/plan/plan.h"

namespace gps::doc {

// The setting's value for the files chosen. now: its value, to which more
// addresses are added. folder: the document's; "" while it has none.
std::string NameFiles(model::FileUse use, const std::vector<std::string>& paths,
                      const std::string& now, const std::string& folder);

// Where to look first for another one: the file value names, the last of
// several; folder when it names none that is there.
std::string LookFrom(model::FileUse use, const std::string& value,
                     const std::string& folder);

// Where the file is that a value names without its folder. nullopt: it names
// none in folder, or one that is written: the location of an element the
// pipeline ends in.
std::optional<std::string> FileBeside(const model::Plan& plan,
                                      const std::string& element,
                                      const std::string& property,
                                      const std::string& value,
                                      const std::string& folder);

}  // namespace gps::doc

#endif  // GPS_DOC_FILENAMING_FILENAMING_H_
