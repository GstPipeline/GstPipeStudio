// dragged.cc – see dragged.h.
// SPDX-License-Identifier: MIT
#include "qtui/dragged/dragged.h"

#include <optional>
#include <string>
#include <vector>

#include <QByteArray>
#include <QMimeData>
#include <QUrl>

namespace gps::qtui {
namespace {

const char* const kFactory = "application/x-gps-factory";
const char* const kTemplate = "application/x-gps-template";

}  // namespace

QMimeData* ToMime(const Dragged& dragged) {
  auto* mime = new QMimeData;
  mime->setData(dragged.is_template ? kTemplate : kFactory,
                QByteArray::fromStdString(dragged.name));
  return mime;
}

std::optional<Dragged> DraggedIn(const QMimeData& mime) {
  for (const bool is_template : {false, true}) {
    const char* const format = is_template ? kTemplate : kFactory;
    if (mime.hasFormat(format)) {
      return Dragged{mime.data(format).toStdString(), is_template};
    }
  }
  return std::nullopt;
}

std::vector<std::string> FilesIn(const QMimeData& mime) {
  std::vector<std::string> files;
  for (const QUrl& url : mime.urls()) {
    if (url.isLocalFile()) files.push_back(url.toLocalFile().toStdString());
  }
  return files;
}

}  // namespace gps::qtui
