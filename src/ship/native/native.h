// native.h – a pipeline written as the source of a program: one Python or C++
// class.
// Secret: that text. It calls GStreamer and nothing of ours, so whoever gets it
// can read it, change it and keep it: how elements are made and linked in
// GStreamer's own calls, what the class lets a program do while it plays and
// how it calls that, and which file is the user's once it is written.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_NATIVE_NATIVE_H_
#define GPS_SHIP_NATIVE_NATIVE_H_

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "ship/package/package.h"
#include "wire/wire.h"

namespace gps::ship {

enum class Language { kPython, kCpp };
std::optional<Language> LanguageOf(std::string_view word);  // "python", "cpp"

struct CodeFile {
  std::string name, text;
  bool yours = false;  // somebody's own once it is there: never written again
};

// Lines of a class file, from 1; {0, 0}: none.
struct Lines {
  int first = 0, last = 0;
  bool operator==(const Lines&) const = default;
};

// What the class lets a program do, or hear, while the pipeline plays.
struct Door {
  enum class Kind { kSetting, kCommand, kEvent, kPicture, kCameras };
  Kind kind = Kind::kSetting;
  std::string name;     // the class's: "threshold", "add_camera"
  std::string element;  // whose it is
  std::string words;    // to a person: "Changes while it plays."
  bool is_open = true;  // false: the pipeline as it is drawn does not allow it
                        // while it plays, and the words say why
  Lines lines;          // where it is in the class's own file
  bool operator==(const Door&) const = default;
};

struct Code {
  std::string class_name;             // "ShopCameras" of shop_cameras
  std::vector<CodeFile> files;        // the class's own first
  std::vector<std::string> plugins;   // your own elements' files, for plugins/
  std::vector<std::string> readable;  // what is private in it: "the password …"
  std::vector<Door> doors;
  std::string needs;  // where it runs: "GStreamer and NVIDIA DeepStream"
};

// The name is the order's; its version and description are not used. target:
// the folder it will lie in; "": the pipeline's own. The string: it cannot be
// written, and why.
std::variant<Code, std::string> CodeOf(engine::Catalog& catalog,
                                       const Order& order, Language language,
                                       const std::string& target = "");

// The lines of a class file that make an element.
Lines LinesOf(const std::string& text, Language language,
              const std::string& element);

// Writes them into folder, made if it is not there. A class file somebody has
// changed since it was written is not touched: then nothing is written, and the
// string names it. Otherwise the paths, the class's own first.
std::variant<std::vector<std::string>, std::string> Save(
    const Code& code, const std::string& folder);

// Both, as gps-ship and the AI's tool answer.
wire::ShipReply WriteCode(engine::Catalog& catalog, const Order& order,
                          Language language, const std::string& folder);

}  // namespace gps::ship

#endif  // GPS_SHIP_NATIVE_NATIVE_H_
