// planning.h – the Plan to run, taken out of a document.
// Secret: which part of a document runs. Presentation (group, name, complete,
// revision, template copy bookkeeping) is dropped; run-time parameters become
// Plan::Param. Run-time values are gst.pipeline's to apply; template references
// are opened by doc.templates before planning. And where a file is that a
// document names without its folder.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_PLANNING_PLANNING_H_
#define GPS_DOC_PLANNING_PLANNING_H_

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "engine/api/api.h"
#include "model/graph/graph.h"
#include "model/plan/plan.h"

namespace gps::doc {

// A graph whose template references are still closed is refused (see
// PlanOfConf).
std::variant<model::Plan, model::PlanError> PlanOf(const model::Graph& graph);
// A document, its references opened (doc.templates: <folder>/templates/, then
// the libraries) and planned; the string says why not ("template cam: not found
// in ...", the plan's problem).
std::variant<model::Plan, std::string> PlanOfDocument(
    const model::Graph& graph, const std::string& folder,
    const std::vector<std::string>& libraries);
// The same from a .conf text ("line 3: ...").
std::variant<model::Plan, std::string> PlanOfConf(
    std::string_view conf_text, const std::string& folder,
    const std::vector<std::string>& libraries);
// A file named without its folder is the one beside the document, wherever the
// program that plays it was started. nullopt: value names none there, or names
// what is written: the location of an element the pipeline ends in.
std::optional<std::string> FileBeside(const model::Plan& plan,
                                      const std::string& element,
                                      const std::string& property,
                                      const std::string& value,
                                      const std::string& folder);
// The plan to play: with the full paths of those files. What is saved, shown
// or packaged keeps the names as they were written.
model::Plan Placed(model::Plan plan, const std::string& folder);

// PlanOfConf for a file, Placed: its own folder holds its templates/ and its
// files; "cannot read <path>" when it cannot be read.
std::variant<model::Plan, std::string> PlanOfFile(
    const std::string& path, const std::vector<std::string>& libraries);

// The part of a plan that a source leads to: what is worth playing while the
// document is being edited. An element nothing reaches yet never gets a buffer,
// and the whole plan would wait for it.
model::Plan Reached(
    const model::Plan& plan,
    const std::function<bool(const std::string& factory)>& is_source);

// A target subgraph taken from a document's plan, with the elements left out.
struct SelectedPlan {
  model::Plan plan;
  std::vector<std::string> left;
  bool operator==(const SelectedPlan&) const = default;
};

// What a source leads to, or all of whole when no element is a source.
SelectedPlan SelectPlayed(
    const model::Plan& whole,
    const std::function<bool(const std::string& factory)>& is_source);
// The same, asking catalog which factories are sources (an unknown factory is
// kept so validation reports it).
SelectedPlan SelectPlayed(const model::Plan& whole, engine::Catalog& catalog);

// Only the named elements (each item may be comma-separated), their links and
// their parameters; the string says why not.
std::variant<SelectedPlan, std::string> SelectOnly(
    const model::Plan& whole, const std::vector<std::string>& names);

// Target subgraph selected by CLI/session flags: --played, --only, or whole.
std::variant<SelectedPlan, std::string> SelectTarget(
    const model::Plan& whole, engine::Catalog& catalog, bool played,
    const std::vector<std::string>& only);

}  // namespace gps::doc

#endif  // GPS_DOC_PLANNING_PLANNING_H_
