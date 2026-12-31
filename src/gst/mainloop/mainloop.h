// mainloop.h – turns GLib's main loop in a program that runs none.
// Secret: how such a program is told from one with a loop of its own. Some
// elements leave work to that loop: DeepStream asks a camera that is gone again
// there. One with a window (of Qt, GTK or OpenCV) has more in it than timers,
// and is left alone: that work belongs to the thread of the window.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_MAINLOOP_MAINLOOP_H_
#define GPS_GST_MAINLOOP_MAINLOOP_H_

#include <chrono>

namespace gps::gst {

class MainLoop {
 public:
  using Clock = std::chrono::steady_clock;
  // The first step is taken so long after it is first asked for: while a model
  // is loaded no camera gives a picture, and none of them is gone.
  explicit MainLoop(Clock::duration wait) : wait_(wait) {}
  // One step, without waiting. Again and again, from one thread.
  void Turn();

 private:
  Clock::duration wait_;
  Clock::time_point asked_{};
  unsigned seen_ = 1;         // what came before this number is looked at
  bool is_anothers_ = false;  // from then on it is left alone
};

}  // namespace gps::gst

#endif  // GPS_GST_MAINLOOP_MAINLOOP_H_
