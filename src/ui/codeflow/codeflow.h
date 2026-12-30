// codeflow.h – the open pipeline as code, kept up with the work.
// Secret: when it is written anew (only while somebody looks, off the GUI
// thread, the last state wins) and that the selected box's lines are lit.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_CODEFLOW_CODEFLOW_H_
#define GPS_UI_CODEFLOW_CODEFLOW_H_

#include <string>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "qtui/background/background.h"
#include "ship/native/native.h"

namespace gps::ui {

class CodePane;

class CodeFlow {
 public:
  // plugins: the custom elements' folder (forge.store); "": none.
  CodeFlow(const doc::Session& session, engine::Catalog& catalog,
           qtui::Background& background, CodePane& pane, std::string plugins);
  CodeFlow(const CodeFlow&) = delete;
  CodeFlow& operator=(const CodeFlow&) = delete;
  ~CodeFlow() = default;

  void Changed();                          // the pipeline, or its name
  void Light(const std::string& element);  // "": nothing is selected
  bool IsWriting() const { return writing_; }

 private:
  void Write();
  void Lit();

  const doc::Session& session_;
  engine::Catalog& catalog_;
  qtui::Background& background_;
  CodePane& pane_;
  std::string plugins_;
  std::string element_;
  std::string code_;                                   // shown; "": none is
  ship::Language language_ = ship::Language::kPython;  // of code_
  bool writing_ = false, again_ = false;
};

}  // namespace gps::ui

#endif  // GPS_UI_CODEFLOW_CODEFLOW_H_
