// mainloop_test.cc – work left to GLib's main loop is done in a program that
// runs none, and stays with the thread of a program that runs one.
// SPDX-License-Identifier: MIT
#include "gst/mainloop/mainloop.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include <glib.h>

#include "testing/check.h"

using namespace std::chrono_literals;

namespace {

std::atomic<int> rang{0};
std::atomic<std::thread::id> by{};

gboolean Ring(gpointer) {
  ++rang;
  by = std::this_thread::get_id();
  return G_SOURCE_CONTINUE;
}

void TurnFor(gps::gst::MainLoop& loop, std::chrono::milliseconds time) {
  const auto until = std::chrono::steady_clock::now() + time;
  while (std::chrono::steady_clock::now() < until) {
    loop.Turn();
    std::this_thread::sleep_for(5ms);
  }
}

// What a window puts into it: it says itself when it has something to do.
gboolean Never(GSource*, gint*) { return FALSE; }
gboolean Asked(GSource*) { return FALSE; }
gboolean Do(GSource*, GSourceFunc, gpointer) { return G_SOURCE_CONTINUE; }
GSourceFuncs window = {Never, Asked, Do, nullptr, nullptr, nullptr};

}  // namespace

int main() {
  std::puts("-- nobody runs it: a timer rings");
  gps::gst::MainLoop loop(50ms);
  const guint bell = g_timeout_add(10, Ring, nullptr);
  std::this_thread::sleep_for(30ms);
  TurnFor(loop, 20ms);
  GPS_CHECK_EQ(rang.load(), 0);  // it begins a little later
  TurnFor(loop, 100ms);
  GPS_CHECK(rang > 3);

  std::puts("-- another thread runs it: there it rings, and not here");
  GMainLoop* const own = g_main_loop_new(nullptr, FALSE);
  std::thread runs([own] { g_main_loop_run(own); });
  while (g_main_loop_is_running(own) == FALSE) std::this_thread::sleep_for(1ms);
  std::this_thread::sleep_for(30ms);
  for (int i = 0; i < 20; ++i) {
    TurnFor(loop, 5ms);
    GPS_CHECK(by.load() == runs.get_id());
  }
  g_main_loop_quit(own);
  runs.join();
  g_main_loop_unref(own);
  TurnFor(loop, 50ms);  // it ended: the work is done here again
  GPS_CHECK(by.load() == std::this_thread::get_id());

  std::puts("-- a window is opened: from then on it is the window's");
  GSource* const screen = g_source_new(&window, sizeof(GSource));
  g_source_attach(screen, nullptr);
  const int before = rang;
  TurnFor(loop, 60ms);
  GPS_CHECK_EQ(rang.load(), before);
  g_source_destroy(screen);
  g_source_unref(screen);

  g_source_remove(bell);
  return gps::testing::Finish("mainloop_test");
}
