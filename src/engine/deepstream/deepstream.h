// deepstream.h – DeepStream element configuration problems caught before a run.
// Secret: how DeepStream elements interpret their properties and INI config
// files (nvinfer paths relative to config-file-path, nvtracker library/config
// paths, nvstreammux batch-size and live-source rules, nvmultistreamtiler grid
// capacity).
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_
#define GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_

#include <string>
#include <vector>

#include "engine/api/api.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::engine {

// Read-only pre-run checks for DeepStream elements present in plan (elements
// listed in absent are skipped). Never writes any file.
std::vector<Diagnostic> CheckDeepStream(
    const model::Plan& plan, const std::vector<os::Absent>& absent = {});

// The addresses in an element's property, one or more: uri="a",
// uri-list="a,b;c".
std::vector<std::string> UrisOf(const model::Plan::Element& element,
                                const char* property);

}  // namespace gps::engine

#endif  // GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_
