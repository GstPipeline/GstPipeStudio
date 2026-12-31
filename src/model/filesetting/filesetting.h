// filesetting.h – a setting that names a file, or a place on the network.
// Secret: by which of its author's words one does, and what for: to read, to
// write, a folder, an address, several of them.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_FILESETTING_FILESETTING_H_
#define GPS_MODEL_FILESETTING_FILESETTING_H_

#include <vector>

#include "model/catalog/catalog.h"

namespace gps::model {

enum class FileUse {
  kNone,       // it names no file
  kRead,       // one that is there
  kWritten,    // one that is made
  kFolder,     // a folder that is there
  kAddress,    // one that is there, as "file:///…"; or a place elsewhere
  kAddresses,  // as many of these as one likes
  kElsewhere,  // never a file: an address on the network
};
FileUse FileUseOf(const PropertyInfo& property);
// The setting a file that is there is given to: the only one, or of several
// the one that sources have. nullptr: none, or it is not to be told which.
const PropertyInfo* FileSettingOf(const std::vector<PropertyInfo>& properties);

}  // namespace gps::model

#endif  // GPS_MODEL_FILESETTING_FILESETTING_H_
