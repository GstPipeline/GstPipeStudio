// mainloop.cc – see mainloop.h.
// SPDX-License-Identifier: MIT
#include "gst/mainloop/mainloop.h"

#include <glib.h>

namespace gps::gst {

void MainLoop::Turn() {
  const Clock::time_point now = Clock::now();
  if (asked_ == Clock::time_point()) asked_ = now;
  if (now - asked_ < wait_) return;
  // Not while another thread runs it.
  if (is_anothers_ || g_main_context_acquire(nullptr) == FALSE) return;
  // What is put into it is numbered, and a number does not come again.
  const guint next =
      g_timeout_add_seconds(3600, [](gpointer) { return FALSE; }, nullptr);
  g_source_remove(next);
  for (; seen_ < next; ++seen_) {
    GSource* const there = g_main_context_find_source_by_id(nullptr, seen_);
    const bool is_timer = !there || g_source_get_ready_time(there) >= 0;
    is_anothers_ = is_anothers_ || !is_timer;
  }
  if (!is_anothers_) g_main_context_iteration(nullptr, FALSE);
  g_main_context_release(nullptr);
}

}  // namespace gps::gst
