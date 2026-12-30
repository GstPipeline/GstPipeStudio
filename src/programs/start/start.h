// start.h – GStreamer started for a program, the user's own elements in it.
// Secret: what has to happen in which order before the first element is made,
// and where the user's own ones lie.
// SPDX-License-Identifier: MIT
#ifndef GPS_PROGRAMS_START_START_H_
#define GPS_PROGRAMS_START_START_H_

namespace gps::programs {

// Takes GStreamer's own words (--gst-debug=4) out of the arguments. false: it
// cannot start; why is on stderr.
bool StartGStreamer(int* argc, char*** argv);

}  // namespace gps::programs

#endif  // GPS_PROGRAMS_START_START_H_
