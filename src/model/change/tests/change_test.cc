// change_test.cc – what the flags of a property mean to a person.
// SPDX-License-Identifier: MIT
#include "model/change/change.h"

#include <string>

#include "model/catalog/catalog.h"
#include "testing/check.h"

using gps::model::Change;
using gps::model::ChangeOf;

int main() {
  gps::model::PropertyInfo p;
  GPS_CHECK(ChangeOf(p) == Change::kNever);  // only read
  p.writable = true;
  GPS_CHECK(ChangeOf(p) == Change::kNotSaid);
  p.mutable_ready = true;
  GPS_CHECK(ChangeOf(p) == Change::kBeforeStart);
  p.mutable_paused = true;
  GPS_CHECK(ChangeOf(p) == Change::kWhilePaused);
  p.mutable_ready = p.mutable_paused = false;  // as x264enc's bitrate has it
  p.mutable_playing = true;
  GPS_CHECK(ChangeOf(p) == Change::kWhilePlaying);
  p.construct_only = true;
  GPS_CHECK(ChangeOf(p) == Change::kNever);
  for (const Change c :
       {Change::kWhilePlaying, Change::kWhilePaused, Change::kBeforeStart,
        Change::kNever, Change::kNotSaid}) {
    GPS_CHECK(std::string(Say(c)).ends_with("."));
  }
  return gps::testing::Finish("change_test");
}
