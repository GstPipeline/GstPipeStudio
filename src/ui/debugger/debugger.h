// debugger.h – what the pipeline's pictures look like at up to four places of
// it, in a window beside the work.
// Secret: how places are chosen, a moment is held and looked back at, and in
// which words it is said how sure two pictures are the same frame.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_DEBUGGER_DEBUGGER_H_
#define GPS_UI_DEBUGGER_DEBUGGER_H_

#include <string>
#include <vector>

#include <QWidget>

#include "engine/api/api.h"
#include "model/plan/plan.h"

namespace gps::ui {

// Opens it for this checked plan; the one that plays already is only brought
// to the front. chosen: elements or outputs, see
// engine::Around(). It goes with its
// parent; the engine outlives both.
void ShowDebugger(QWidget* parent, engine::Engine& engine,
                  const model::Plan& plan,
                  const std::vector<engine::PadReport>& pads,
                  const std::vector<std::string>& chosen);

}  // namespace gps::ui

#endif  // GPS_UI_DEBUGGER_DEBUGGER_H_
