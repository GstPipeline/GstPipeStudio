// filesetting.cc – see filesetting.h.
// SPDX-License-Identifier: MIT
#include "model/filesetting/filesetting.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "model/catalog/catalog.h"
#include "utf8/utf8.h"

namespace gps::model {
namespace {

// "Low-level library file path" -> low, level, library, file, path.
std::set<std::string> WordsOf(const std::string& text) {
  std::set<std::string> words;
  std::string word;
  for (const char c : utf8::Lower(text) + " ") {
    if (std::isalnum(static_cast<unsigned char>(c))) {
      word += c;
    } else if (!word.empty()) {
      words.insert(word);
      word.clear();
    }
  }
  return words;
}

bool HasOne(const std::set<std::string>& words,
            std::initializer_list<std::string_view> of) {
  return std::ranges::any_of(of, [&words](std::string_view word) {
    return words.contains(std::string(word));
  });
}

}  // namespace

FileUse FileUseOf(const PropertyInfo& property) {
  if (property.kind != "string" || !property.writable) return FileUse::kNone;
  const std::set<std::string> name = WordsOf(property.name);
  const std::set<std::string> said = WordsOf(property.blurb);
  // "srt://address:port": an address that is never a file's.
  const bool elsewhere = property.blurb.find("://") != std::string::npos;
  if (property.name.ends_with("uri") || property.name == "uri-list") {
    const bool plays =
        HasOne(said, {"file", "decode", "play", "read", "subtitle"});
    if (elsewhere || !plays) return FileUse::kElsewhere;
    return property.name == "uri-list" ? FileUse::kAddresses
                                       : FileUse::kAddress;
  }
  if (property.name == "location" &&
      (elsewhere || HasOne(said, {"uri", "url"}))) {
    return FileUse::kElsewhere;
  }
  if (HasOne(name, {"prefix"})) return FileUse::kNone;  // a part of a name
  if (HasOne(name, {"dir"}) || HasOne(said, {"directory"})) {
    return FileUse::kFolder;
  }
  const bool by_name = HasOne(name, {"file", "filename", "keyfile", "lib"});
  const bool by_words = HasOne(said, {"file", "library"}) && !elsewhere &&
                        !HasOne(said, {"uri", "url", "pattern"});
  if (!by_name && !by_words) return FileUse::kNone;
  return HasOne(said, {"write", "written", "save", "store", "output", "cache"})
             ? FileUse::kWritten
             : FileUse::kRead;
}

const PropertyInfo* FileSettingOf(const std::vector<PropertyInfo>& properties) {
  std::vector<const PropertyInfo*> all;
  for (const PropertyInfo& p : properties) {
    const FileUse use = FileUseOf(p);
    if (use == FileUse::kRead || use == FileUse::kAddress ||
        use == FileUse::kAddresses) {
      all.push_back(&p);
    }
  }
  if (all.size() == 1) return all.front();
  const auto of_sources = std::ranges::find_if(all, [](const PropertyInfo* p) {
    return p->name == "uri" || p->name == "uri-list" || p->name == "location";
  });
  return of_sources == all.end() ? nullptr : *of_sources;
}

}  // namespace gps::model
