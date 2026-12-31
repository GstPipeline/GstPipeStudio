// outline.h – ship.native's own part: what the class holds, before it is said
// in a language. Names are already ones both languages take.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_NATIVE_OUTLINE_H_
#define GPS_SHIP_NATIVE_OUTLINE_H_

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "engine/deepstream/deepstream.h"
#include "model/change/change.h"
#include "ship/native/found.h"
#include "ship/native/native.h"
#include "ship/package/package.h"

namespace gps::ship {

struct Value {  // of a setting, as its text and its kind (model.catalog)
  std::string name, kind, text;
  bool is_beside = false;  // text names a file that lies beside the pipeline's
};

struct Piece {  // an element
  std::string variable, factory, name;
  std::vector<Value> settings;
};

struct Joint {
  std::string from_variable, from, from_pad;
  int late = -1;  // the pad comes while it starts: as number `late` of from_pad
  std::string to_variable, to, to_pad;
  std::vector<Value> settings;  // of the pad it leads to
  std::string pad_variable{};   // of that pad, when it has settings
};

struct Setting {  // a run-time parameter
  std::string name, element, property, kind, words, range;
  model::Change change = model::Change::kNotSaid;
};

struct Command {  // an action signal
  std::string name, element, factory, signal, returns;
  std::vector<std::string> params;  // type names
};

struct Event {  // a signal it tells something with
  std::string name, element, factory, signal, returns;
  std::vector<std::string> params;
};

struct Message {  // what an element says it posts on the bus
  std::string name, element, factory, message;
  std::vector<std::string> fields;
};

// An end of the pipeline that is the program's: a pad left open, or a drawn
// appsink or appsrc.
struct Picture {
  std::string name, element;  // the appsink or appsrc
  std::string drawn;          // the box it is at
  bool is_src = false;        // it comes out of the pipeline
  bool on_card = false;       // and surely stays where no program reads it
};

struct Outline {
  std::string name, class_name;
  std::vector<Piece> pieces;
  std::vector<Joint> joints;
  std::vector<Setting> settings;
  std::vector<Command> commands;
  std::vector<Event> events;
  std::vector<Message> messages;
  std::vector<Picture> pictures;
  std::optional<engine::CameraDesk> cameras;
  std::vector<std::string> asking_again;  // elements: engine::AskingAgain()
  std::optional<Finding> finding;         // what its models find can be heard
  bool own_elements = false;
  bool nvidia = false;
  bool files = false;     // one of the settings names a file beside
  std::string elsewhere;  // the folder of those, when the class lies in another
};

std::variant<Outline, std::string> OutlineOf(engine::Catalog& catalog,
                                             const Order& order);

std::vector<CodeFile> PythonOf(const Outline& outline);
std::vector<CodeFile> CppOf(const Outline& outline);

// "There is room for 8: max-batch-size."
std::string RoomText(const engine::CameraDesk& desk);

// In the order of the class; without their lines.
std::vector<Door> DoorsOf(const Outline& outline);

// A text of the element's author on one line, fit for a comment.
std::string OneLine(const std::string& text);
std::string Joined(const std::vector<std::string>& words);  // "a, b"
bool IsNumber(const Value& value);            // written in code as it stands
std::string Quoted(const std::string& text);  // as Python writes it

// Whether on_camera() can tell of a network camera that goes: the others play
// on, and it is asked again.
bool AsksAgain(const Outline& outline);

}  // namespace gps::ship

#endif  // GPS_SHIP_NATIVE_OUTLINE_H_
