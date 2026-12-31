// cameras.h – ship.native's own part, not its face: the text with which a class
// works its cameras while it plays.
// Secret: what DeepStream's elements for them want, in each language: orders to
// a web server of their own, on a port nobody has; GLib's main loop turned,
// where one that is gone is asked again; how they are ended, and are gone
// before it is stopped.
// SPDX-License-Identifier: MIT
#ifndef GPS_SHIP_NATIVE_CAMERAS_H_
#define GPS_SHIP_NATIVE_CAMERAS_H_

#include <string>

#include "ship/native/outline.h"

namespace gps::ship {

struct CameraText {
  std::string when_built;  // in the constructor, once all is linked
  std::string members;     // what the program calls
  std::string at_start;    // in start(), before it plays
  std::string end;         // in stop(): sends the end; "": the usual way
  std::string at_stop;     // in stop(), before it is closed
  std::string each_turn;   // each time the listener has looked at the bus
  std::string on_warning;  // where a message is heard
  std::string machinery;   // among the private members
  std::string fields;      // C++: the last of them
};
CameraText CamerasInPython(const Outline& outline);
CameraText CamerasInCpp(const Outline& outline);

}  // namespace gps::ship

#endif  // GPS_SHIP_NATIVE_CAMERAS_H_
