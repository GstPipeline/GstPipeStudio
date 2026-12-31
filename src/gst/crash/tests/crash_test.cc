// crash_test.cc – an element crashes in every place one can be at work: it is
// named, and the program ends as it would have.
// SPDX-License-Identifier: MIT
#include "gst/crash/crash.h"

#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <string>

#include <gst/gst.h>

#include "testing/check.h"

namespace {

GstPadProbeReturn Crash(GstPad*, GstPadProbeInfo*, gpointer with) {
  raise(GPOINTER_TO_INT(with));
  return GST_PAD_PROBE_OK;
}
void CrashNow() { *static_cast<volatile int*>(nullptr) = 1; }

struct Seen {
  std::string named;
  int ended_by = 0;  // the signal
};

// What a program tells that plays this until something crashes: the element
// "bad", when its first picture comes; else what the text itself holds.
Seen Play(const char* text, int signal_number = SIGSEGV,
          void (*instead)() = nullptr) {
  int ends[2];
  GPS_CHECK(pipe(ends) == 0);
  std::fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    const rlimit none{0, 0};  // no core file
    setrlimit(RLIMIT_CORE, &none);
    gst_init(nullptr, nullptr);
    const gps::gst::CrashWatch watch([&](const std::string& element) {
      const std::string said = "[" + element + "]";
      if (write(ends[1], said.data(), said.size()) < 0) _exit(98);
    });
    if (instead) instead();
    GstElement* const pipeline = gst_parse_launch(text, nullptr);
    if (GstElement* bad = gst_bin_get_by_name(GST_BIN(pipeline), "bad")) {
      GstPad* const sink = gst_element_get_static_pad(bad, "sink");
      gst_pad_add_probe(sink, GST_PAD_PROBE_TYPE_BUFFER, Crash,
                        GINT_TO_POINTER(signal_number), nullptr);
    }
    if (GstElement* feed = gst_bin_get_by_name(GST_BIN(pipeline), "feed")) {
      g_signal_connect(feed, "need-data", G_CALLBACK(CrashNow), nullptr);
    }
    gst_element_set_state(pipeline, GST_STATE_PLAYING);
    sleep(10);
    _exit(99);
  }
  close(ends[1]);
  Seen seen;
  char part[256];
  for (ssize_t n; (n = read(ends[0], part, sizeof part)) > 0;) {
    seen.named.append(part, static_cast<std::size_t>(n));
  }
  close(ends[0]);
  int status = 0;
  waitpid(child, &status, 0);
  if (WIFSIGNALED(status)) seen.ended_by = WTERMSIG(status);
  return seen;
}

}  // namespace

int main() {
  std::puts("-- in the thread of the source");
  Seen s = Play(
      "fakesrc ! identity ! identity name=bad ! identity ! fakesink sync=0");
  GPS_CHECK_EQ(s.named, "[bad]");
  GPS_CHECK_EQ(s.ended_by, SIGSEGV);

  std::puts("-- behind a queue, and with every way to crash");
  for (const int with : {SIGABRT, SIGFPE, SIGILL, SIGBUS}) {
    s = Play("fakesrc ! queue ! identity name=bad ! fakesink sync=0", with);
    GPS_CHECK_EQ(s.named, "[bad]");
    GPS_CHECK_EQ(s.ended_by, with);
  }

  std::puts("-- in a part of a bin: the bin, which is what one has drawn");
  s = Play("fakesrc ! ( name=box identity ! identity name=bad ) ! fakesink");
  GPS_CHECK_EQ(s.named, "[box]");

  std::puts("-- in its own thread, before it gives anything");
  s = Play("appsrc name=feed ! fakesink");
  GPS_CHECK_EQ(s.named, "[feed]");
  GPS_CHECK_EQ(s.ended_by, SIGSEGV);

  std::puts("-- in no element: told as well, and nobody is named");
  s = Play("fakesrc ! fakesink", SIGSEGV, CrashNow);
  GPS_CHECK_EQ(s.named, "[]");
  GPS_CHECK_EQ(s.ended_by, SIGSEGV);

  return gps::testing::Finish("crash_test");
}
