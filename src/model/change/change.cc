// change.cc – see change.h.
// SPDX-License-Identifier: MIT
#include "model/change/change.h"

#include "model/catalog/catalog.h"

namespace gps::model {

Change ChangeOf(const PropertyInfo& property) {
  if (!property.writable || property.construct_only) return Change::kNever;
  // Each flag holds the ones before it, but not every element sets those too.
  if (property.mutable_playing) return Change::kWhilePlaying;
  if (property.mutable_paused) return Change::kWhilePaused;
  if (property.mutable_ready) return Change::kBeforeStart;
  return Change::kNotSaid;
}

const char* Say(Change change) {
  switch (change) {
    case Change::kWhilePlaying:
      return "Changes while it plays.";
    case Change::kWhilePaused:
      return "Changes while it is paused, not while it plays.";
    case Change::kBeforeStart:
      return "A new value needs a new start.";
    case Change::kNever:
      return "It cannot be changed.";
    case Change::kNotSaid:
      return "The element does not say whether it changes while it plays.";
  }
  return "";
}

}  // namespace gps::model
