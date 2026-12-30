// exportflow.cc – see exportflow.h.
// SPDX-License-Identifier: MIT
#include "ui/exportflow/exportflow.h"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <QMetaObject>
#include <Qt>

#include "doc/session/session.h"
#include "engine/api/api.h"
#include "forge/store/store.h"
#include "model/plan/plan.h"
#include "qtui/background/background.h"
#include "qtui/prompt/prompt.h"
#include "ship/manifest/manifest.h"
#include "ship/native/native.h"
#include "ship/package/package.h"
#include "ui/panes/logpane.h"
#include "wire/wire.h"

namespace gps::ui {

ExportFlow::ExportFlow(const doc::Session& session, engine::Catalog& catalog,
                       qtui::Prompt& prompt, qtui::Background& background,
                       LogPane& log, Folders folders, Hooks hooks)
    : session_(session),
      catalog_(catalog),
      prompt_(prompt),
      background_(background),
      log_(log),
      folders_(std::move(folders)),
      hooks_(std::move(hooks)) {}

void ExportFlow::Export() {
  auto plan = session_.Plan();
  if (const auto* why = std::get_if<std::string>(&plan)) {
    prompt_.ShowError(*why);
    return;
  }
  const ship::Suggestion offered = ship::SuggestFor(session_.path());
  qtui::PackageAnswer proposed{offered.name, "", "", offered.folder};
  proposed.make = last_;
  const auto face = ship::InterfaceOf(catalog_, std::get<model::Plan>(plan));
  if (const auto* manifest = std::get_if<ship::Manifest>(&face)) {
    for (const auto& port : manifest->ports) {
      proposed.ports.push_back(
          {port.element + "." + port.pad, port.name, port.caps, port.is_src});
    }
    for (const auto& param : manifest->params) {
      proposed.parameters.push_back(param.name);
    }
  } else {
    prompt_.ShowError(std::get<std::string>(face));
    return;
  }
  const std::optional<qtui::PackageAnswer> answer =
      prompt_.AskPackage(proposed);
  if (!answer) return;
  last_ = answer->make;
  auto order = std::make_shared<ship::Order>(
      ship::Order{answer->name,
                  answer->version,
                  answer->description,
                  std::move(std::get<model::Plan>(plan)),
                  {},
                  {},
                  session_.folder()});
  for (const auto& port : answer->ports) {
    for (const auto& original : proposed.ports) {
      if (port.target == original.target && port.name != original.name) {
        order->port_names[port.target] = port.name;
      }
    }
  }
  using Make = qtui::PackageAnswer::Make;
  if (answer->make != Make::kLibrary) {
    WriteCode(order,
              answer->make == Make::kPython ? ship::Language::kPython
                                            : ship::Language::kCpp,
              answer->folder);
    return;
  }
  const ship::Places places{folders_.kit, answer->folder};
  auto outcome = std::make_shared<ship::Outcome>();
  auto stop = stop_ = std::make_shared<std::atomic<bool>>(false);
  log_.Clear();
  log_.Append("Exporting " + answer->name + " to " + answer->folder);
  exporting_ = true;
  hooks_.busy(+1);
  LogPane* log = &log_;
  background_.Run(
      [this, order, places, outcome, stop, log, plugins = folders_.plugins] {
        if (!plugins.empty()) {
          order->modules = forge::Store(plugins).InstalledModules();
        }
        *outcome = ship::package(
            catalog_, *order, places,
            [log](const std::string& line) {  // the compiler's, as they come
              QMetaObject::invokeMethod(
                  log, [log, line] { log->Append(line); },
                  Qt::QueuedConnection);
            },
            [stop] { return stop->load(); });
      },
      [this, outcome] {
        exporting_ = false;
        hooks_.busy(-1);
        Ended(*outcome);
      });
}

void ExportFlow::WriteCode(const std::shared_ptr<ship::Order>& order,
                           ship::Language language, const std::string& folder) {
  auto reply = std::make_shared<wire::ShipReply>();
  hooks_.busy(+1);
  background_.Run(
      [this, order, language, folder, reply, plugins = folders_.plugins] {
        if (!plugins.empty()) {
          order->modules = forge::Store(plugins).InstalledModules();
        }
        *reply = ship::WriteCode(catalog_, *order, language, folder);
      },
      [this, reply] {
        hooks_.busy(-1);
        if (reply->status != "ok") {
          prompt_.ShowError(reply->message);
          return;
        }
        for (const std::string& file : reply->files) {
          log_.Append("Wrote " + file);
        }
        for (const std::string& what : reply->readable) {
          log_.Append("Anyone who gets it can read in it: " + what);
        }
        hooks_.say("Wrote " + reply->files.front());
      });
}

void ExportFlow::Cancel() {
  if (stop_) *stop_ = true;
}

void ExportFlow::Ended(const ship::Outcome& outcome) {
  if (!outcome.package) {
    log_.Append(outcome.message);
    if (stop_ && *stop_) {
      hooks_.say(outcome.message);  // asked for: not an error
    } else {
      prompt_.ShowError(outcome.message);
    }
    return;
  }
  log_.Append("Made " + outcome.package->library);
  log_.Append("Its guide " + outcome.package->guide);
  log_.Append(ship::Warning(*outcome.package));
  hooks_.say("Exported " + outcome.package->library);
}

}  // namespace gps::ui
