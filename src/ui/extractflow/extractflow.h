// extractflow.h – the selected boxes, or the pipeline, kept as a template.
// Secret: what is said of it before it is made, what is asked, and where the
// box that stands in their place goes.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_EXTRACTFLOW_EXTRACTFLOW_H_
#define GPS_UI_EXTRACTFLOW_EXTRACTFLOW_H_

#include <functional>
#include <string>

#include "doc/arrangement/arrangement.h"
#include "doc/session/session.h"
#include "qtui/prompt/prompt.h"
#include "ui/canvas/canvas.h"

namespace gps::ui {

class ExtractFlow {
 public:
  struct Hooks {
    std::function<void()> changed;   // the document: show it, check it
    std::function<void()> selected;  // another box, not by the canvas
    std::function<void()> kept;      // there is another template now
    std::function<void(const std::string& text)> say;
  };
  ExtractFlow(doc::Session& session, qtui::Prompt& prompt, CanvasView& canvas,
              doc::Arrangement& arrangement, Hooks hooks);

  void Ask();

 private:
  doc::Session& session_;
  qtui::Prompt& prompt_;
  CanvasView& canvas_;
  doc::Arrangement& arrangement_;
  Hooks hooks_;
};

}  // namespace gps::ui

#endif  // GPS_UI_EXTRACTFLOW_EXTRACTFLOW_H_
