// deepstream.h – DeepStream element configuration problems caught before a run.
// Secret: how DeepStream elements interpret their properties and INI config
// files (nvinfer paths relative to config-file-path, nvtracker library/config
// paths, nvstreammux batch-size and live-source rules, nvmultistreamtiler grid
// capacity, which element lets cameras come and go, what limits them and what
// it leaves behind at the end, where one fails and says nothing), and where two
// of them contradict each other. A
// value that is a matter of taste, a threshold for one, is nobody's business
// here.
// SPDX-License-Identifier: MIT
#ifndef GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_
#define GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "engine/api/api.h"
#include "engine/metadata/metadata.h"
#include "model/plan/plan.h"

namespace gps::engine {

// Read-only pre-run checks for the DeepStream elements in the plan. Never
// writes any file.
std::vector<Diagnostic> CheckDeepStream(const model::Plan& plan);

// What an element that did not start asks for, when it said so in words that do
// not name it, or in none, with the settings that will do; nullopt: what it
// said is as clear.
std::optional<Diagnostic> AsksFor(const model::Plan& plan,
                                  const std::string& element,
                                  const std::string& said);

// Why this element failed, of one that does not say it itself. pads: what a
// check, or a run, saw of them until then. address: what a source in it was to
// open.
std::optional<Diagnostic> WhyItFailed(const model::Plan& plan,
                                      const std::string& element,
                                      const std::vector<PadReport>& pads,
                                      const std::string& address = "");

// A place for each camera, in rows of about the same length as the columns.
struct Grid {
  int columns = 1, rows = 1;
};
Grid GridFor(int cameras);

// What one of its elements cannot start without, as far as it is known here:
// for whoever puts one in.
std::vector<Setting> NeededBy(const std::string& factory);

// Where cameras come and go while it plays: nvmultiurisrcbin has a web server
// of its own for that. (Measured with 6.4, and read in its source.)
struct CameraDesk {
  std::string element;
  int now = 0;    // the cameras it starts with; it shows them all
  int room = 0;   // another may join while there are fewer than this
  int shown = 0;  // how many the grid behind it shows; 0: there is no grid
  // What its port is to be, so that only this computer can give it orders: it
  // has no password. Its ip-address does not do that.
  std::string door;
};
// A port of this computer that nobody else has. When another program has the
// one it wants, DeepStream ends the whole program; and with port 0, no server,
// it loses its start and shows nothing, in 68 of 74 runs.
inline constexpr char kFreeDoor[] = "127.0.0.1:0";
std::optional<CameraDesk> CameraDeskOf(const model::Plan& plan);

// The elements that ask a network camera again when it goes, while the others
// play on. They do that in GLib's main loop, and what is behind them does not
// hear of an end that is sent to them. (Measured with 6.4.)
std::vector<std::string> AskingAgain(const model::Plan& plan);

// The network cameras in an element, by their numbers there: the address of
// each as others may read it, without who one is to the camera.
std::map<std::int64_t, std::string> NetworkCamerasOf(
    const model::Plan::Element& element);

// The plan to look at while the program that plays it runs, and has its port.
model::Plan WithFreeDoor(model::Plan plan);

// What elements read beside a picture because of how they are set: a model that
// looks at what another found, a line that is to be crossed.
std::vector<Reading> ReadingsAsSet(const model::Plan& plan);

// The addresses in an element's property, one or more: uri="a",
// uri-list="a,b;c".
std::vector<std::string> UrisOf(const model::Plan::Element& element,
                                const char* property);

}  // namespace gps::engine

#endif  // GPS_ENGINE_DEEPSTREAM_DEEPSTREAM_H_
