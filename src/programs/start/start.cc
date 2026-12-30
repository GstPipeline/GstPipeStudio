// start.cc – see start.h.
// SPDX-License-Identifier: MIT
#include "programs/start/start.h"

#include <cstdio>
#include <string>

#include "forge/store/store.h"
#include "gst/base/init.h"
#include "os/places/places.h"

namespace gps::programs {

bool StartGStreamer(int* argc, char*** argv) {
  std::string why;
  if (!gst::Init(argc, argv, &why)) {
    std::fprintf(stderr, "GStreamer cannot start: %s\n", why.c_str());
    return false;
  }
  gst::NameWindows("GstPipeStudio");
  gst::ScanPlugins(forge::Binaries(os::places().plugins));
  return true;
}

}  // namespace gps::programs
