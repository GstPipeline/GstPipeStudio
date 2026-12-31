// remedy.h – the one edit that gets rid of a trouble, for a button.
// Secret: which edit a check's diagnostic or a run's explanation stands for,
// how it is said in a few words, and when the document has no place for it.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_REMEDY_REMEDY_H_
#define GPS_DOC_REMEDY_REMEDY_H_

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "doc/editrules/editrules.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"

namespace gps::doc {

struct PutBehind {  // a new element, in the link of this src pad
  std::string factory;
  model::SrcPadKey pad;
  bool before_caps = false;                 // see Editor::AddAfter
  std::vector<engine::Setting> settings{};  // it does not start without them
  std::string caps{};                       // that are asked of it
  bool operator==(const PutBehind&) const = default;
};
struct PutEach {  // one behind each of these outputs of one element
  std::string factory;
  std::vector<model::SrcPadKey> pads;
  std::vector<engine::Setting> settings{};
  bool operator==(const PutEach&) const = default;
};
struct SetTo {
  std::string element;
  std::vector<engine::Setting> settings;
  bool operator==(const SetTo&) const = default;
};
struct RemoveLink {
  model::SrcPadKey pad;  // it leaves there
  bool operator==(const RemoveLink&) const = default;
};
struct AskFor {  // the caps that the link of this src pad asks for
  std::string caps;
  model::SrcPadKey pad;
  bool operator==(const AskFor&) const = default;
};
using Remedy = std::variant<PutBehind, PutEach, SetTo, RemoveLink, AskFor>;

// nullopt: no single edit is known to help.
std::optional<Remedy> RemedyOf(const engine::Diagnostic& diagnostic);
std::optional<Remedy> RemedyOf(const engine::Explanation& explanation);
// For a link that needs a pad which never came.
Remedy RemedyOfMissing(const model::SrcPadKey& pad);
// Of two diagnostics that say the same of one element's outputs: both.
std::optional<Remedy> Together(const std::optional<Remedy>& one,
                               const std::optional<Remedy>& other);

// The elements it puts in.
std::vector<std::string> FactoriesOf(const Remedy& remedy);

// "Put videoconvert behind scale", "Set sync to false".
std::string WordOf(const Remedy& remedy);
// The same beside a sentence about this element, shorter where that names the
// place, and of a file its name alone: "Put videoconvert there".
std::string WordBeside(const Remedy& remedy, const std::string& element);

// Whether it is about the document's own elements: one inside a template's
// copy is changed in the template.
bool Fits(const Remedy& remedy, const model::Graph& graph);
Why Do(Editor& editor, const Remedy& remedy);

}  // namespace gps::doc

#endif  // GPS_DOC_REMEDY_REMEDY_H_
