// crash.h – names the element that crashed the program.
// Secret: how that is known and told from inside a crash. GStreamer's tracing
// hooks keep, for each thread, which elements it went into and has not come out
// of; the innermost one was at work. A thread that crashed can do next to
// nothing any more, so another one, made beforehand, does the telling.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_CRASH_CRASH_H_
#define GPS_GST_CRASH_CRASH_H_

#include <functional>
#include <string>

namespace gps::gst {

// While one lives, a crash of the program is told first; then the program ends
// as it would have. Of several the last one made is told.
class CrashWatch {
 public:
  // element: as the pipeline calls it, of a bin's own parts the bin; "" when no
  // element was at work, or one on a thread of its own making. Called on a
  // thread that only waits for this; the others go on, so it asks no pipeline.
  using Tell = std::function<void(const std::string& element)>;
  explicit CrashWatch(Tell tell);
  ~CrashWatch();
  CrashWatch(const CrashWatch&) = delete;
  CrashWatch& operator=(const CrashWatch&) = delete;
};

}  // namespace gps::gst

#endif  // GPS_GST_CRASH_CRASH_H_
