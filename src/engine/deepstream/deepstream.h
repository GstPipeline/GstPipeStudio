// deepstream.h – DeepStream element configuration problems caught before a run.
// Secret: how DeepStream elements interpret their properties and INI config
// files (nvinfer paths relative to config-file-path, nvtracker library/config
// paths, nvstreammux batch-size and live-source rules, nvmultistreamtiler grid
// capacity, which element lets cameras come and go, what limits them and what
// it leaves behind at the end), and where two of them contradict each other. A
// value that is a matter of taste, a threshold for one, is nobody's business
// here.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_
#define GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_

#include <optional>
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

// What keeps every picture back while DeepStream reports nothing: more cameras
// at the start than there is room for (measured with 6.4).
std::optional<Diagnostic> HeldBack(const model::Plan& plan);

// What an element of DeepStream asks for in words that do not name it; nullopt:
// what it said is as clear.
std::optional<std::string> Plainly(const std::string& said);

// Where cameras come and go while it plays.
struct CameraDesk {
  std::string element;
  int now = 0;       // the cameras it starts with
  int room = 0;      // how many there may be; the element fixes it at the start
  int shown = 0;     // how many the grid behind it shows; 0: there is no grid
  bool open = true;  // false: it takes no orders while it plays
  // What its port is to be, so that only this computer can give it orders: it
  // has no password. Its ip-address does not do that (measured with 6.4).
  std::string door;
};
std::optional<CameraDesk> CameraDeskOf(const model::Plan& plan);

// Behind which elements everything the models find is on the picture: the last
// nvinfer or nvtracker of each way through the plan. Empty: there is no model.
std::vector<std::string> FoundBehind(const model::Plan& plan);

// The addresses in an element's property, one or more: uri="a",
// uri-list="a,b;c".
std::vector<std::string> UrisOf(const model::Plan::Element& element,
                                const char* property);

}  // namespace gps::engine

#endif  // GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_
