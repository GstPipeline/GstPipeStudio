// written.cc – see written.h.
// SPDX-License-Identifier: MIT
#include "ship/package/written.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>

#include "fingerprint/fingerprint.h"
#include "json/json.h"
#include "os/files/files.h"
#include "ship/package/documents.h"

namespace gps::ship {
namespace {

// What 1.0.0 and 1.0.1 wrote. The example is the only one of them that differs
// from package to package: by the library's name.
struct Print {
  std::string_view file, print;
};
constexpr Print kReleased[] = {
    {"include/gps_runtime/abi.h", "57c0817cee801e1a"},
    {"include/gps_runtime/pipeline.hpp", "f90b8bf1240883e6"},
    {"src/pipeline.cpp", "2aa626feb2e9e0b0"},
    {kExample, "7443219d66486d2e"}};

std::string WithoutName(std::string example) {
  constexpr std::string_view kBefore = "\"./lib", kBehind = ".so\"";
  const std::size_t at = example.find(kBefore);
  if (at == std::string::npos) return example;
  const std::size_t name = at + kBefore.size();
  const std::size_t end = example.find(kBehind, name);
  if (end != std::string::npos) example.erase(name, end - name);
  return example;
}

bool Released(const std::string& file, const std::string& bytes) {
  const std::string print =
      fingerprint::Of(file == kExample ? WithoutName(bytes) : bytes);
  return std::ranges::any_of(kReleased, [&](const Print& one) {
    return one.file == file && one.print == print;
  });
}

}  // namespace

Written::Written(const std::string& folder) {
  if (const auto record = os::ReadFile(folder + "/" + kWritten)) {
    if (const auto v = json::Parse(*record);
        v && v->type == json::Value::Type::kObject) {
      for (const auto& [file, print] : v->members) prints_[file] = print.text;
    }
  }
  const std::string source = "src/pipeline.cpp";
  is_package_ =
      os::Exists(folder + "/gps/manifest.json") ||
      (os::ReadFile(folder + "/" + kGuide).value_or("").find(kGuideTitle) !=
           std::string::npos &&
       Released(source, os::ReadFile(folder + "/" + source).value_or("")));
}

bool Written::Has(const std::string& file, const std::string& bytes) const {
  const auto it = prints_.find(file);
  return (it != prints_.end() && it->second == fingerprint::Of(bytes)) ||
         Released(file, bytes);
}

std::string RecordOf(const std::map<std::string, std::string>& files) {
  json::Writer w;
  w.BeginObject();
  for (const auto& [file, bytes] : files) {
    w.Key(file).String(fingerprint::Of(bytes));
  }
  return w.End().str();
}

}  // namespace gps::ship
