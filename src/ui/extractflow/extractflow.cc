// extractflow.cc – see extractflow.h.
// SPDX-License-Identifier: MIT
#include "ui/extractflow/extractflow.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QPoint>
#include <QPointF>
#include <QRect>

#include "doc/arrangement/arrangement.h"
#include "doc/extraction/extraction.h"
#include "doc/session/session.h"
#include "doc/templates/templates.h"
#include "layoutengine/layoutengine.h"
#include "qtui/prompt/prompt.h"
#include "ui/canvas/canvas.h"
#include "ui/drawing/drawing.h"

namespace gps::ui {
namespace {

constexpr std::size_t kNamed = 4;  // more are counted

// "nvinfer, nvtracker and nvdsosd"; "a, b, c, d and 5 more".
std::string Listed(const std::vector<std::string>& names) {
  std::string text;
  const std::size_t shown = names.size() > kNamed + 1 ? kNamed : names.size();
  for (std::size_t i = 0; i < shown; ++i) {
    const bool last = i + 1 == names.size();
    text += (i == 0 ? "" : last ? " and " : ", ") + names[i];
  }
  if (shown < names.size()) {
    text += " and " + std::to_string(names.size() - shown) + " more";
  }
  return text;
}

std::string About(const doc::Extract& extract, bool all) {
  std::string text = (all ? "The whole pipeline" : Listed(extract.elements)) +
                     " as one box, here and in other pipelines.";
  if (!extract.inputs.empty()) {
    text += "\n\nComes in at: " + Listed(extract.inputs);
  }
  if (!extract.outputs.empty()) {
    text += std::string(extract.inputs.empty() ? "\n\n" : "\n") +
            "Goes out at: " + Listed(extract.outputs);
  }
  if (!extract.between.empty()) {
    text += "\n\nNot in it, though between them: " + Listed(extract.between) +
            ". Cancel and select it too, if it belongs there.";
  }
  text += "\n\nSettings on the box: ";
  return text + (extract.parameters.empty()
                     ? "none yet. To have one, cancel, select its element, "
                       "rest the mouse on the setting and press the arrow."
                     : Listed(extract.parameters));
}

// Where the boxes are, in the scene.
std::optional<layoutengine::Placed> MiddleOf(const CanvasView& canvas,
                                             const Boxes& boxes) {
  QRect all;
  for (const std::string& box : boxes) {
    if (const auto rect = canvas.BoxRect(box)) all |= *rect;
  }
  if (all.isNull()) return std::nullopt;
  const QPointF middle = canvas.mapToScene(all.center());
  return layoutengine::Placed{middle.x(), middle.y()};
}

}  // namespace

ExtractFlow::ExtractFlow(doc::Session& session, qtui::Prompt& prompt,
                         CanvasView& canvas, doc::Arrangement& arrangement,
                         Hooks hooks)
    : session_(session),
      prompt_(prompt),
      canvas_(canvas),
      arrangement_(arrangement),
      hooks_(std::move(hooks)) {}

void ExtractFlow::Ask() {
  const Boxes boxes = BoxesIn(canvas_.selection());
  const auto would_be = doc::ExtractOf(session_, boxes);
  if (const auto* why = std::get_if<std::string>(&would_be)) {
    prompt_.ShowError(*why);
    return;
  }
  const auto& extract = std::get<doc::Extract>(would_be);
  const auto answer =
      prompt_.AskTemplate({.about = About(extract, boxes.empty()),
                           .has_place = !boxes.empty(),
                           .why_not = extract.not_in_place.value_or("")});
  if (!answer) return;
  doc::ExtractOrder order{boxes, answer->name, false, answer->in_place};
  const auto there = session_.TemplateFiles();
  if (std::ranges::find(there, order.name, &doc::TemplateFile::name) !=
      there.end()) {
    if (!prompt_.AskWhether("Replace the Template",
                            "There is a template named " + order.name +
                                " already. Pipelines that use it change too.",
                            "Replace")) {
      return;
    }
    order.overwrite = true;
  }
  const auto middle = MiddleOf(canvas_, boxes);
  const auto made = doc::MakeTemplate(session_, order);
  if (const auto* why = std::get_if<std::string>(&made)) {
    prompt_.ShowError(*why);
    return;
  }
  const std::string& box = std::get<doc::Extracted>(made).box;
  if (!box.empty()) {
    arrangement_.Edited();
    arrangement_.PutNext(middle);
    hooks_.changed();
    arrangement_.PutNext(std::nullopt);
    canvas_.Select(box);
    hooks_.selected();
  }
  hooks_.kept();
  hooks_.say("Saved as template " + order.name +
             (box.empty() ? "" : ": a double click on its box opens it"));
}

}  // namespace gps::ui
