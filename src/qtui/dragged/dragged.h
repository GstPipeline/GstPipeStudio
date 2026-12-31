// dragged.h – what is on its way to a canvas: an element or a template from a
// list, files from another program.
// SPDX-License-Identifier: MIT
#ifndef GPS_QTUI_DRAGGED_DRAGGED_H_
#define GPS_QTUI_DRAGGED_DRAGGED_H_

#include <optional>
#include <string>
#include <vector>

class QMimeData;

namespace gps::qtui {

struct Dragged {
  std::string name;  // the factory's, or the template's
  bool is_template = false;
};
QMimeData* ToMime(const Dragged& dragged);                // the caller's
std::optional<Dragged> DraggedIn(const QMimeData& mime);  // nullopt: no such
std::vector<std::string> FilesIn(const QMimeData& mime);  // on this computer

}  // namespace gps::qtui

#endif  // GPS_QTUI_DRAGGED_DRAGGED_H_
