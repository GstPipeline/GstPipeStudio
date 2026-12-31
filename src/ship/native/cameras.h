// cameras.h – ship.native's own part, not its face: the text with which a class
// works its cameras while it plays.
// Secret: what DeepStream's element for them wants, in each language: orders to
// a web server of its own, on a port nobody has, and the last camera gone
// before it is stopped.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_NATIVE_CAMERAS_H_
#define GPS_SHIP_NATIVE_CAMERAS_H_

#include <string>

#include "engine/deepstream/deepstream.h"

namespace gps::ship {

struct CameraText {
  std::string when_built;  // in the constructor, once all is linked
  std::string members;     // what the program calls
  std::string at_start;    // in start(), before it plays
  std::string at_stop;     // in stop(), before it is closed
  std::string machinery;   // among the private members
};
// element: the desk's name, as the language writes it.
CameraText CamerasInPython(const engine::CameraDesk& desk,
                           const std::string& element);
CameraText CamerasInCpp(const engine::CameraDesk& desk,
                        const std::string& element);

}  // namespace gps::ship

#endif  // GPS_SHIP_NATIVE_CAMERAS_H_
