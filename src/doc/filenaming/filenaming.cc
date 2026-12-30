// filenaming.cc – see filenaming.h.
// SPDX-License-Identifier: MIT
#include "doc/filenaming/filenaming.h"

#include <optional>
#include <string>
#include <vector>

#include "model/filesetting/filesetting.h"
#include "model/plan/plan.h"
#include "os/files/files.h"

namespace gps::doc {

std::string NameFiles(model::FileUse use, const std::vector<std::string>& paths,
                      const std::string& now, const std::string& folder) {
  std::string value = use == model::FileUse::kAddresses ? now : "";
  for (const std::string& path : paths) {
    if (use == model::FileUse::kAddress || use == model::FileUse::kAddresses) {
      value += (value.empty() ? "" : ",") + os::FileUriOf(path);
    } else if (use == model::FileUse::kRead && !folder.empty() &&
               path.starts_with(os::AbsolutePath(folder) + "/")) {
      value = path.substr(os::AbsolutePath(folder).size() + 1);
    } else {
      value = path;
    }
  }
  return value;
}

std::string LookFrom(model::FileUse use, const std::string& value,
                     const std::string& folder) {
  std::string path = value;
  if (use == model::FileUse::kAddress || use == model::FileUse::kAddresses) {
    path = os::PathOfFileUri(value.substr(value.find_last_of(",;") + 1));
  } else if (!folder.empty() && !path.starts_with('/')) {
    path = folder + "/" + path;
  }
  return !path.empty() && os::Exists(path) ? path : folder;
}

std::optional<std::string> FileBeside(const model::Plan& plan,
                                      const std::string& element,
                                      const std::string& property,
                                      const std::string& value,
                                      const std::string& folder) {
  if (folder.empty() || value.empty() || value[0] == '/') return std::nullopt;
  if (property.ends_with("location")) {
    bool begins = true, ends = true;
    for (const model::Plan::Link& l : plan.links) {
      if (l.sink.element == element) begins = false;
      if (l.src.element == element) ends = false;
    }
    if (ends && !begins) return std::nullopt;
  }
  const std::string path = os::AbsolutePath(folder) + "/" + value;
  if (!os::Exists(path) || os::IsFolder(path)) return std::nullopt;
  return path;
}

}  // namespace gps::doc
