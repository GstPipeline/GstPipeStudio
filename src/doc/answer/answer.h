// answer.h – tells a person at a terminal what a command found out.
// Secret: the signs, the words and the columns: what is said first, what is
// left out because it says nothing, and which of the measured numbers fit
// beside each other. What a program reads is wire's.
// SPDX-License-Identifier: MIT
#ifndef GPS_DOC_ANSWER_ANSWER_H_
#define GPS_DOC_ANSWER_ANSWER_H_

#include <string>
#include <vector>

#include "doc/peek/peek.h"
#include "doc/trend/trend.h"
#include "engine/api/api.h"
#include "engine/explain/explain.h"
#include "model/plan/plan.h"

namespace gps::doc {

// All without a newline at the end.

// The verdict, each problem with its element, then each link of the plan with
// the format on it.
std::string Said(const engine::Report& report, const model::Plan& plan,
                 const std::vector<std::string>& left = {});
// How a run ended.
std::string Said(const engine::RunResult& result);
// A row an element: what the last second was like. Only the columns that some
// element knows a number for. Below them what the models find now.
std::string Said(const Trend& trend);
// What sets the pace, then what helps.
std::string Said(const engine::Explanation& explanation);
// One element: what comes in, what goes out, then what is known of it.
std::string Said(const Peek& peek);
// Every active finding, then any source silence incidents from the run.
std::string Said(const std::vector<engine::Explanation>& findings,
                 const std::vector<engine::Incident>& incidents = {});

}  // namespace gps::doc

#endif  // GPS_DOC_ANSWER_ANSWER_H_
