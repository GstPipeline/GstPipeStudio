// codetext_test.cc – which string of a program is its pipeline, and what the
// program makes of it.
// SPDX-License-Identifier: MIT
#include "doc/codetext/codetext.h"

#include <cstdio>
#include <sstream>
#include <string>

#include "testing/check.h"

namespace {

// The words alone: how a string is spread over lines says nothing.
std::string In(const std::string& code) {
  std::istringstream words(gps::doc::PipelineInCode(code));
  std::string out;
  for (std::string word; words >> word;) out += (out.empty() ? "" : " ") + word;
  return out;
}

}  // namespace

int main() {
  const std::string ball = "videotestsrc pattern=ball ! fakesink";

  std::puts("-- given to parse_launch, to a name, or alone");
  GPS_CHECK_EQ(In("p = Gst.parse_launch('" + ball + "')"), ball);
  GPS_CHECK_EQ(
      In("GstElement* p =\n    gst_parse_launch (\"" + ball + "\", &error);"),
      ball);
  GPS_CHECK_EQ(In("PIPELINE = \"\"\"\n    videotestsrc pattern=ball\n    ! "
                  "fakesink\n\"\"\"\n"),
               ball);
  GPS_CHECK_EQ(In("const std::string kPipeline = \"" + ball + "\";"), ball);
  GPS_CHECK_EQ(In("PIPELINE=\"" + ball + "\""), ball);
  GPS_CHECK_EQ(In("\"" + ball + "\""), ball);
  GPS_CHECK_EQ(In("{\"pipeline\": \"" + ball + "\"}"), ball);
  GPS_CHECK_EQ(In("gst_parse_launch(\"playbin uri=file:///a.mp4\", NULL)"),
               "playbin uri=file:///a.mp4");  // it has no link, and is one

  std::puts("-- strings that are one, with comments between them");
  GPS_CHECK_EQ(In("const char* text =\n"
                  "    \"videotestsrc \"  // it's a picture\n"
                  "    /* moves */ \"pattern=ball \"\n"
                  "    \"! fakesink\";"),
               ball);
  GPS_CHECK_EQ(In("text = \"videotestsrc \" \\\n  \"pattern=ball ! fakesink\""),
               ball);
  GPS_CHECK_EQ(In("text = \"videotestsrc \"\ntext += \"pattern=ball \"\n"
                  "text += \"! fakesink\"\n"),
               ball);
  GPS_CHECK_EQ(In("std::string s = \"videotestsrc \";\ns += \"pattern=ball \";"
                  "\ns += \"! fakesink\";"),
               ball);
  GPS_CHECK_EQ(
      In("text = \" ! \".join([\"videotestsrc pattern=ball\", \"fakesink\"])"),
      ball);

  std::puts("-- what the program puts in keeps its name");
  // The two ways a Jetson's camera is opened on the web.
  GPS_CHECK_EQ(In("def pipeline(width=1280):\n    return (\n"
                  "        \"nvarguscamerasrc sensor-id=%d ! \"\n"
                  "        \"video/x-raw(memory:NVMM), width=(int)%d ! \"\n"
                  "        \"appsink\"\n        % (0, width)\n    )\n"),
               "nvarguscamerasrc sensor-id=%d ! video/x-raw(memory:NVMM), "
               "width=(int)%d ! appsink");
  GPS_CHECK_EQ(In("return \"nvarguscamerasrc ! video/x-raw, width=(int)\" +\n"
                  "       std::to_string(width) + \", height=(int)\" + h + "
                  "\" ! appsink\";"),
               "nvarguscamerasrc ! video/x-raw, "
               "width=(int){std::to_string(width)}, height=(int){h} ! appsink");
  GPS_CHECK_EQ(In("p = f\"filesrc location={path} ! decodebin\""),
               "filesrc location={path} ! decodebin");

  std::puts("-- escapes and raw strings");
  GPS_CHECK_EQ(In("p = \"filesrc location=\\\"a b\\\" ! x\\n\""),
               "filesrc location=\"a b\" ! x");
  GPS_CHECK_EQ(In("p = \"a ! video/x-raw\\(memory:NVMM\\) ! x\""),
               "a ! video/x-raw\\(memory:NVMM\\) ! x");
  GPS_CHECK_EQ(In("auto p = R\"(filesrc location=\"a\" ! x)\";"),
               "filesrc location=\"a\" ! x");
  GPS_CHECK_EQ(In("auto p = R\"gst(filesrc name=\"(a)\" ! x)gst\";"),
               "filesrc name=\"(a)\" ! x");

  std::puts("-- a whole file: the longest, or the one that is launched");
  const std::string head =
      "#!/usr/bin/env python3\n\"\"\"Shows a ! b.\"\"\"\nimport gi\n"
      "# it doesn't stop: x ! y ! z ! w\n";
  GPS_CHECK_EQ(In(head + "SMALL = \"a ! b\"\nPIPELINE = '" + ball +
                  " ! x'\nGst.parse_launch(PIPELINE)\nprint(\"ERROR\")\n"),
               ball + " ! x");
  GPS_CHECK_EQ(In(head + "OTHER = 'a ! b ! c ! d'\nGst.parse_launch(\"" + ball +
                  "\")\n"),
               ball);

  std::puts("-- none");
  for (const std::string code :
       {"", "videotestsrc ! fakesink", "say 'a ! b'", "it's a ! b",
        "textoverlay text=\"a ! b\"", "textoverlay text=\"a ! b\" ! fakesink",
        "p = \"no link\"", "p = \"it never ends ! x",
        "videotestsrc ! \"video/x-raw,width=640\" ! fakesink",
        "Gst.ElementFactory.make(\"videotestsrc\", \"source\")"}) {
    GPS_CHECK_EQ(gps::doc::PipelineInCode(code), "");
  }

  GPS_CHECK(gps::doc::IsCode("/work/count.py") && gps::doc::IsCode("a.cpp"));
  GPS_CHECK(!gps::doc::IsCode("/py/video.mp4") && !gps::doc::IsCode("a.conf"));
  return gps::testing::Finish("codetext_test");
}
