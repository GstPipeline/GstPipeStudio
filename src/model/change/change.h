// change.h – when a setting of an element takes a new value.
// Secret: how GStreamer's flags on a property are read, and what is said of an
// element that sets none.
// SPDX-License-Identifier: MIT
#ifndef GPS_MODEL_CHANGE_CHANGE_H_
#define GPS_MODEL_CHANGE_CHANGE_H_

#include "model/catalog/catalog.h"

namespace gps::model {

enum class Change {
  kWhilePlaying,  // at any time
  kWhilePaused,   // not while it plays
  kBeforeStart,   // stopped only: a new value needs a new start
  kNever,         // it is only read, or given when the element is made
  kNotSaid        // the element does not tell; it may take it or drop it
};

Change ChangeOf(const PropertyInfo& property);

// To a person: "Changes while it plays."
const char* Say(Change change);

}  // namespace gps::model

#endif  // GPS_MODEL_CHANGE_CHANGE_H_
