// capswords_test.cc – what caps say at a glance, and in full.
// SPDX-License-Identifier: MIT
#include "model/capswords/capswords.h"

#include <cstdio>
#include <string>

#include "testing/check.h"

namespace {

std::string Brief(const std::string& caps) {
  std::string out;
  for (const std::string& line : gps::model::WordsOf(caps).brief) {
    out += (out.empty() ? "" : " | ") + line;
  }
  return out;
}

std::string All(const std::string& caps) {
  std::string out;
  for (const auto& [what, value] : gps::model::WordsOf(caps).all) {
    out += what + "=" + value + ";";
  }
  return out;
}

std::string Plain(const std::string& caps) {
  const gps::model::CapsWords words = gps::model::WordsOf(caps);
  std::string out = words.kind;
  for (const auto& [name, value] : words.traits) {
    out += (out == words.kind ? ": " : ", ") + value;
  }
  return out;
}

}  // namespace

int main() {
  std::puts("-- at a glance");
  const std::string gpu =
      "video/x-raw(memory:NVMM), width=(int)1280, height=(int)720, "
      "framerate=(fraction)30/1, format=(string)NV12, batch-size=(int)2";
  GPS_CHECK_EQ(Brief(gpu),
               std::string("1280×720 | NV12 | 30 fps | NVMM memory"));
  GPS_CHECK_EQ(Brief("video/x-raw, format=(string)I420, width=(int)320, "
                     "height=(int)240, framerate=(fraction)30000/1001"),
               std::string("320×240 | I420 | 29.97 fps"));
  GPS_CHECK_EQ(Brief("video/x-raw, format=(string)I420, "
                     "framerate=(fraction)0/1"),
               std::string("I420"));
  GPS_CHECK_EQ(Brief("audio/x-raw, format=(string)S16LE, rate=(int)44100, "
                     "channels=(int)2"),
               std::string("S16LE | 44.1 kHz · 2 ch"));
  GPS_CHECK_EQ(Brief("video/x-h264, stream-format=(string)byte-stream, "
                     "width=(int)640, height=(int)480"),
               std::string("H.264 | 640×480"));
  GPS_CHECK_EQ(Brief("application/x-own"), std::string("application/x-own"));
  GPS_CHECK_EQ(Brief("video/x-raw, width=640"), std::string("640 wide"));
  GPS_CHECK_EQ(Brief("video/x-raw, height=480"), std::string("480 high"));
  GPS_CHECK_EQ(Brief(""), std::string());

  std::puts("-- in full; commas inside a value are its own");
  GPS_CHECK_EQ(All(gpu), std::string("What=Raw video;Size=1280×720;"
                                     "Format=NV12;Frame rate=30 fps;"
                                     "Memory=NVMM;Batch=2 at a time;"));
  GPS_CHECK_EQ(All("a/b, list=(int){ 1, 2 }, text=(string)\"x, \\\"y\\\"\", "
                   "flag=(boolean)true; c/d, no=1"),
               std::string("What=a/b;list={ 1, 2 };text=x, \\\"y\\\";"
                           "flag=true;"));
  GPS_CHECK(All("broken, (=,\"x").starts_with("What=broken;"));  // no crash

  std::puts("-- for someone who does not know the names");
  GPS_CHECK_EQ(Plain(gpu),
               std::string("Pictures, not compressed: 1280×720, NV12, 30 fps, "
                           "in batches of 2, on the graphics card (NVMM)"));
  GPS_CHECK_EQ(Plain("video/x-raw, format=(string)I420, width=(int)320, "
                     "height=(int)240"),
               std::string("Pictures, not compressed: 320×240, I420, in the "
                           "computer's memory"));
  GPS_CHECK_EQ(Plain("video/x-h264, width=(int)640, height=(int)480"),
               std::string("Pictures, compressed (H.264): 640×480"));
  GPS_CHECK_EQ(Plain("audio/x-raw, format=(string)S16LE, rate=(int)44100, "
                     "channels=(int)2"),
               std::string("Sound, not compressed: S16LE, 44.1 kHz, "
                           "2 channels, in the computer's memory"));
  GPS_CHECK_EQ(Plain("application/x-own"), std::string("application/x-own"));
  GPS_CHECK_EQ(gps::model::WordsOf(gpu).piece, std::string("batch"));
  GPS_CHECK_EQ(gps::model::WordsOf("application/x-rtp, payload=(int)96").piece,
               std::string("packet"));

  GPS_CHECK_EQ(gps::model::FieldOf(gpu, "format"), "NV12");
  GPS_CHECK_EQ(gps::model::FieldOf(gpu, "form"), "");
  GPS_CHECK_EQ(gps::model::FrameRateOf(gpu), 30.0);
  GPS_CHECK_EQ(gps::model::FrameRateOf("video/x-raw, framerate=0/1"), 0.0);
  GPS_CHECK_EQ(gps::model::FrameRateOf("audio/x-raw, rate=(int)44100"), 0.0);

  std::puts("-- memory domain extraction");
  GPS_CHECK_EQ(gps::model::MemoryOf(gpu), std::string("NVMM"));
  GPS_CHECK_EQ(
      gps::model::MemoryOf("video/x-raw(memory:CUDAMemory), format=RGBA"),
      std::string("CUDAMemory"));
  GPS_CHECK_EQ(gps::model::MemoryOf("video/x-raw, format=(string)I420"),
               std::string("SystemMemory"));
  GPS_CHECK_EQ(gps::model::MemoryOf("video/x-h264, stream-format=byte-stream"),
               std::string());
  GPS_CHECK_EQ(gps::model::MemoryOf(""), std::string());
  GPS_CHECK(gps::model::IsOnCard("NVMM") && gps::model::IsOnCard("GLMemory"));
  GPS_CHECK(!gps::model::IsOnCard("SystemMemory") &&
            !gps::model::IsOnCard("DMABuf") && !gps::model::IsOnCard(""));
  return gps::testing::Finish("capswords_test");
}
