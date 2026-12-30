// package.cc – the tools that make the document into something other programs
// use: code or a library. See table.h.
// SPDX-License-Identifier: MIT
#include "ship/package/package.h"

#include <string>
#include <utility>
#include <variant>

#include "ai/tools/table.h"
#include "ai/tools/tools.h"
#include "model/plan/plan.h"
#include "ship/native/native.h"
#include "wire/wire.h"

namespace gps::ai {
namespace {

std::variant<ship::Order, std::string> OrderOf(const Studio& studio,
                                               const json::Value& arguments) {
  auto plan = studio.session.Plan();
  if (auto* why = std::get_if<std::string>(&plan)) return *why;
  return ship::Order{Text(arguments, "moduleName"),
                     Text(arguments, "version"),
                     Text(arguments, "description"),
                     std::move(std::get<model::Plan>(plan)),
                     studio.workshop.InstalledModules(),
                     {},
                     studio.session.folder()};
}

}  // namespace

Answer ExportPipelineSo(const Studio& studio, const json::Value& arguments,
                        const Stop& stop) {
  const std::string folder = Text(arguments, "outputDir");
  if (!folder.empty() && folder[0] != '/') {
    return {"outputDir " + folder + " is not a full path; it must start with /",
            false};
  }
  const auto order = OrderOf(studio, arguments);
  if (auto* why = std::get_if<std::string>(&order)) return {*why, false};
  const auto outcome =
      ship::package(studio.engine, std::get<ship::Order>(order),
                    {studio.package_kit, folder}, {}, stop);
  if (!outcome.package && outcome.diagnostics.empty()) {
    return {outcome.message, false};
  }
  return {wire::ToJson(ship::ReplyTo(outcome)), outcome.package.has_value()};
}

Answer WritePipelineCode(const Studio& studio, const json::Value& arguments,
                         const Stop&) {
  const std::string folder = Text(arguments, "outputDir");
  if (folder.empty() || folder[0] != '/') {
    return {"outputDir " + folder + " is not a full path; it must start with /",
            false};
  }
  const auto language = ship::LanguageOf(Text(arguments, "language"));
  if (!language) return {"language is python or cpp", false};
  auto order = OrderOf(studio, arguments);
  if (auto* why = std::get_if<std::string>(&order)) return {*why, false};
  const wire::ShipReply reply = ship::WriteCode(
      studio.engine, std::get<ship::Order>(order), *language, folder);
  if (reply.status != "ok") return {reply.message, false};
  return {wire::ToJson(reply)};
}

Answer GenerateHostIntegrationPrompt(const Studio& studio,
                                     const json::Value& arguments,
                                     const Stop&) {
  const auto order = OrderOf(studio, arguments);
  if (auto* why = std::get_if<std::string>(&order)) return {*why, false};
  const auto guide = ship::GuideOf(studio.engine, std::get<ship::Order>(order));
  if (auto* why = std::get_if<std::string>(&guide)) return {*why, false};
  const std::string audience = Text(arguments, "targetAudience"),
                    notes = Text(arguments, "extraNotes");
  return {
      "**For:** " +
      (audience.empty() ? "the team that builds the host program" : audience) +
      "\n\n" + std::get<ship::Guide>(guide).text +
      (notes.empty() ? "" : "\n## Notes\n\n" + notes + "\n")};
}

}  // namespace gps::ai
