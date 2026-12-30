// filesetting_test.cc – which settings name a file, in the words of elements
// there are.
// SPDX-License-Identifier: MIT
#include "model/filesetting/filesetting.h"

#include <cstdio>
#include <string>

#include "model/catalog/catalog.h"
#include "testing/check.h"

namespace model = gps::model;
using model::FileUse;

namespace {

FileUse Of(const std::string& name, const std::string& blurb,
           const std::string& kind = "string") {
  model::PropertyInfo p;
  p.name = name;
  p.blurb = blurb;
  p.kind = kind;
  p.writable = true;
  return model::FileUseOf(p);
}

void WhichOnes() {
  std::puts("-- in their authors' words");
  const struct {
    const char* name;
    const char* blurb;
    FileUse use;
  } settings[] = {
      // filesrc, rtspsrc, filesink, splitmuxsink, gdkpixbufoverlay
      {"location", "Location of the file to read", FileUse::kRead},
      {"location", "Location of the RTSP url to read", FileUse::kElsewhere},
      {"location", "Location of the file to write", FileUse::kWritten},
      {"location",
       "Format string pattern for the location of the files to write (e.g. "
       "video%05d.mp4)",
       FileUse::kNone},
      {"location", "Location of image file to overlay", FileUse::kRead},
      // uridecodebin, nvurisrcbin, nvmultiurisrcbin, srtsrc, uritranscodebin
      {"uri", "URI to decode", FileUse::kAddress},
      {"uri", "URI of the file or rtsp source", FileUse::kAddress},
      {"uri-list", "URI of the file or rtsp source", FileUse::kAddresses},
      {"uri", "URI in the form of srt://address:port", FileUse::kElsewhere},
      {"dest-uri", "URI to put output stream", FileUse::kElsewhere},
      // nvinfer, nvtracker, nvdsanalytics, nvmsgbroker
      {"config-file-path",
       "Path to the configuration file for this instance of nvinfer",
       FileUse::kRead},
      {"model-engine-file",
       "Absolute path to the pre-generated serialized engine file for the "
       "model",
       FileUse::kRead},
      {"ll-lib-file", "Low-level library file path", FileUse::kRead},
      {"config-file", "DsAnalytics Config File", FileUse::kRead},
      {"proto-lib", "Name of protocol adaptor library with absolute path.",
       FileUse::kRead},
      {"conn-str", "Connection string of backend server (as host;port)",
       FileUse::kNone},
      // nvurisrcbin again
      {"smart-rec-dir-path", "Path of directory to save the recorded file.",
       FileUse::kFolder},
      {"smart-rec-file-prefix",
       "By default, Smart_Record is the prefix. For unique file names every "
       "source must be provided with a unique prefix",
       FileUse::kNone},
      {"text", "Text to be display.", FileUse::kNone},
  };
  for (const auto& s : settings) {
    const FileUse use = Of(s.name, s.blurb);
    if (use != s.use) std::printf("   %s: %s\n", s.name, s.blurb);
    GPS_CHECK(use == s.use);
  }
  GPS_CHECK(Of("raw-output-file-write", "Write raw inference output to file",
               "boolean") == FileUse::kNone);
}

}  // namespace

int main() {
  WhichOnes();
  return gps::testing::Finish("filesetting_test");
}
