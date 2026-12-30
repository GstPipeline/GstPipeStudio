// exportflow.h – the open document made into something a program uses, from the
// window: a class or a shared library.
// Secret: what is asked before (qtui::Prompt::AskPackage), how ship.native and
// ship.package run off the GUI thread and are stopped, and where what they say
// is shown: the compiler's lines in the log, the outcome there and in the
// strip, a failure as an error.
// SPDX-License-Identifier: MIT
#ifndef GPS_UI_EXPORTFLOW_EXPORTFLOW_H_
#define GPS_UI_EXPORTFLOW_EXPORTFLOW_H_

#include <atomic>
#include <functional>
#include <memory>
#include <string>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "qtui/background/background.h"
#include "qtui/prompt/prompt.h"
#include "ship/native/native.h"
#include "ship/package/package.h"

namespace gps::ui {

class LogPane;

class ExportFlow {
 public:
  struct Folders {        // absolute
    std::string kit;      // ship::Places::kit
    std::string plugins;  // the custom elements' (forge.store); "": none
  };
  struct Hooks {
    std::function<void(int)> busy;  // +1 while it packages, -1 after
    std::function<void(const std::string&)> say;
  };
  ExportFlow(const doc::Session& session, engine::Catalog& catalog,
             qtui::Prompt& prompt, qtui::Background& background, LogPane& log,
             Folders folders, Hooks hooks);
  ExportFlow(const ExportFlow&) = delete;
  ExportFlow& operator=(const ExportFlow&) = delete;
  ~ExportFlow() = default;

  void Export();  // asks, then makes it of Session::Plan() in the background
  void Cancel();  // the folder stays as it was
  bool exporting() const { return exporting_; }

 private:
  void WriteCode(const std::shared_ptr<ship::Order>& order,
                 ship::Language language, const std::string& folder);
  void Ended(const ship::Outcome& outcome);

  const doc::Session& session_;
  engine::Catalog& catalog_;
  qtui::Prompt& prompt_;
  qtui::Background& background_;
  LogPane& log_;
  Folders folders_;
  Hooks hooks_;
  bool exporting_ = false;
  qtui::PackageAnswer::Make last_ = qtui::PackageAnswer::Make::kPython;
  std::shared_ptr<std::atomic<bool>> stop_;
};

}  // namespace gps::ui

#endif  // GPS_UI_EXPORTFLOW_EXPORTFLOW_H_
