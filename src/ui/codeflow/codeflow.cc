// codeflow.cc – see codeflow.h.
// SPDX-License-Identifier: MIT
#include "ui/codeflow/codeflow.h"

#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "forge/store/store.h"
#include "model/plan/plan.h"
#include "qtui/background/background.h"
#include "ship/native/native.h"
#include "ship/package/package.h"
#include "ui/panes/codepane.h"

namespace gps::ui {

CodeFlow::CodeFlow(const doc::Session& session, engine::Catalog& catalog,
                   qtui::Background& background, CodePane& pane,
                   std::string plugins)
    : session_(session),
      catalog_(catalog),
      background_(background),
      pane_(pane),
      plugins_(std::move(plugins)) {}

void CodeFlow::Changed() {
  if (!pane_.isVisible()) return;  // it asks when it is looked at
  if (writing_) {
    again_ = true;
  } else {
    Write();
  }
}

void CodeFlow::Light(const std::string& element) {
  element_ = element;
  Lit();
}

void CodeFlow::Lit() {
  if (code_.empty()) return;
  const ship::Lines lines = element_.empty()
                                ? ship::Lines{}
                                : ship::LinesOf(code_, language_, element_);
  pane_.Light(lines.first, lines.last);
}

void CodeFlow::Write() {
  auto plan = session_.Plan();
  if (const auto* why = std::get_if<std::string>(&plan)) {
    code_.clear();
    pane_.ShowWhyNot(*why);
    return;
  }
  auto order = std::make_shared<ship::Order>(
      ship::Order{ship::SuggestFor(session_.path()).name,
                  "",
                  "",
                  std::move(std::get<model::Plan>(plan)),
                  {},
                  {},
                  session_.folder()});
  if (order->plan.elements.empty()) {
    code_.clear();
    pane_.ShowWhyNot("Draw a pipeline and its code is here.");
    return;
  }
  const ship::Language language =
      pane_.IsPython() ? ship::Language::kPython : ship::Language::kCpp;
  auto made = std::make_shared<std::variant<ship::Code, std::string>>();
  writing_ = true;
  background_.Run(
      [&catalog = catalog_, plugins = plugins_, order, language, made] {
        if (!plugins.empty()) {
          order->modules = forge::Store(plugins).InstalledModules();
        }
        *made = ship::CodeOf(catalog, *order, language);
      },
      [this, language, made] {
        writing_ = false;
        if (std::exchange(again_, false)) {
          Write();
          return;
        }
        if (const auto* why = std::get_if<std::string>(made.get())) {
          code_.clear();
          pane_.ShowWhyNot(*why);
          return;
        }
        const ship::Code& code = std::get<ship::Code>(*made);
        code_ = code.files.front().text;
        language_ = language;
        pane_.Show(code);
        Lit();
      });
}

}  // namespace gps::ui
