// remedy.cc – see remedy.h.
// SPDX-License-Identifier: MIT
#include "doc/remedy/remedy.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "doc/editrules/editrules.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/graph/graph.h"
#include "model/padkey/padkey.h"
#include "os/files/files.h"

namespace gps::doc {

std::optional<Remedy> RemedyOf(const engine::Diagnostic& diagnostic) {
  if (std::ranges::any_of(diagnostic.settings, &std::string::empty,
                          &engine::Setting::value)) {
    return std::nullopt;  // only the user knows it
  }
  if (diagnostic.between.empty() && !diagnostic.settings.empty()) {
    return SetTo{diagnostic.element, diagnostic.settings};
  }
  const auto pad = diagnostic.behind
                       ? diagnostic.behind
                       : model::SrcFromText(diagnostic.element, diagnostic.pad);
  if (!pad) return std::nullopt;
  if (!diagnostic.between.empty()) {
    return PutBehind{diagnostic.between.front(), *pad, diagnostic.before_caps,
                     diagnostic.settings, diagnostic.caps};
  }
  if (!diagnostic.caps.empty()) return AskFor{diagnostic.caps, *pad};
  return std::nullopt;
}

std::optional<Remedy> RemedyOf(const engine::Explanation& explanation) {
  if (const auto* queue =
          std::get_if<engine::QueueAfter>(&explanation.remedy)) {
    return PutBehind{"queue", queue->pad};
  }
  if (const auto* set = std::get_if<engine::SetProperty>(&explanation.remedy)) {
    return SetTo{set->element, {{set->property, set->value}}};
  }
  return std::nullopt;
}

Remedy RemedyOfMissing(const model::SrcPadKey& pad) { return RemoveLink{pad}; }

std::optional<Remedy> Together(const std::optional<Remedy>& one,
                               const std::optional<Remedy>& other) {
  const auto* more = other ? std::get_if<PutBehind>(&*other) : nullptr;
  if (!one || more == nullptr) return one;
  PutEach all;
  if (const auto* put = std::get_if<PutBehind>(&*one)) {
    all = {put->factory, {put->pad}, put->settings};
  } else if (const auto* each = std::get_if<PutEach>(&*one)) {
    all = *each;
  }
  if (all.factory != more->factory ||
      all.pads.front().element != more->pad.element ||
      std::ranges::find(all.pads, more->pad) != all.pads.end()) {
    return one;
  }
  all.pads.push_back(more->pad);
  return all;
}

std::vector<std::string> FactoriesOf(const Remedy& remedy) {
  if (const auto* put = std::get_if<PutBehind>(&remedy)) return {put->factory};
  if (const auto* each = std::get_if<PutEach>(&remedy)) return {each->factory};
  return {};
}

std::string WordOf(const Remedy& remedy) {
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    return "Put a " + each->factory + " in each branch of " +
           each->pads.front().element;
  }
  if (const auto* put = std::get_if<PutBehind>(&remedy)) {
    return "Put " + put->factory + " behind " + put->pad.element;
  }
  if (const auto* link = std::get_if<RemoveLink>(&remedy)) {
    return "Remove the link from " + model::SpokenName(link->pad);
  }
  if (const auto* ask = std::get_if<AskFor>(&remedy)) {
    return "Put " + ask->caps + " behind " + ask->pad.element;
  }
  return "Set " + engine::Say(std::get<SetTo>(remedy).settings);
}

std::string WordBeside(const Remedy& remedy, const std::string& element) {
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    return "Put a " + each->factory + " in each";
  }
  if (std::holds_alternative<RemoveLink>(remedy)) return "Remove the link";
  const auto* ask = std::get_if<AskFor>(&remedy);
  if (ask != nullptr && ask->pad.element == element) {
    return "Put " + ask->caps + " there";
  }
  if (const auto* set = std::get_if<SetTo>(&remedy)) {
    // A button has room for a file's name, not for where it is.
    std::vector<engine::Setting> said = set->settings;
    for (engine::Setting& s : said) {
      if (s.value.starts_with('/')) s.value = os::NameOf(s.value);
    }
    return "Set " + engine::Say(said);
  }
  const auto* put = std::get_if<PutBehind>(&remedy);
  return put != nullptr && put->pad.element == element
             ? "Put " + put->factory + " there"
             : WordOf(remedy);
}

bool Fits(const Remedy& remedy, const model::Graph& graph) {
  const auto linked = [&graph](const model::SrcPadKey& pad) {
    return std::ranges::any_of(
        graph.links(), [&pad](const auto& link) { return link.src == pad; });
  };
  if (const auto* put = std::get_if<PutBehind>(&remedy)) {
    return linked(put->pad);
  }
  if (const auto* link = std::get_if<RemoveLink>(&remedy)) {
    return linked(link->pad);
  }
  if (const auto* ask = std::get_if<AskFor>(&remedy)) return linked(ask->pad);
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    return std::ranges::all_of(each->pads, linked);
  }
  return graph.Find(std::get<SetTo>(remedy).element) != nullptr;
}

Why Do(Editor& editor, const Remedy& remedy) {
  if (const auto* put = std::get_if<PutBehind>(&remedy)) {
    Values values;
    for (const engine::Setting& s : put->settings) values[s.property] = s.value;
    const auto added =
        editor.AddAfter(put->factory, values, put->pad.element,
                        model::PadText(put->pad), put->before_caps);
    if (const auto* why = std::get_if<std::string>(&added)) return *why;
    if (put->caps.empty()) return std::nullopt;
    return editor.SetCaps(std::get<Editor::Added>(added).names[0], "",
                          put->caps);
  }
  if (const auto* each = std::get_if<PutEach>(&remedy)) {
    for (const model::SrcPadKey& pad : each->pads) {
      const PutBehind one{each->factory, pad, false, each->settings};
      if (Why why = Do(editor, one)) return why;
    }
    return std::nullopt;
  }
  if (const auto* link = std::get_if<RemoveLink>(&remedy)) {
    return editor.Disconnect(link->pad.element, model::PadText(link->pad));
  }
  if (const auto* ask = std::get_if<AskFor>(&remedy)) {
    return editor.SetCaps(ask->pad.element, model::PadText(ask->pad),
                          ask->caps);
  }
  const auto& set = std::get<SetTo>(remedy);
  std::map<std::string, std::optional<std::string>> values;
  for (const engine::Setting& s : set.settings) values[s.property] = s.value;
  return editor.SetProperties(set.element, values);
}

}  // namespace gps::doc
