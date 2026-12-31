// crash.cc – see crash.h.
// SPDX-License-Identifier: MIT
#include "gst/crash/crash.h"

#include <semaphore.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gst/gst.h>
#include <gst/gsttracer.h>

namespace gps::gst {
namespace {

// ---- which element a thread is in

struct Step {
  const void* by = nullptr;  // the pad or the element that GStreamer named
  void* into = nullptr;      // the pad or the element it leads to
};
struct Trail {
  static constexpr int kDeep = 128;
  Step steps[kDeep];
  int depth = 0;
  void* home = nullptr;  // the element whose thread it is
};
thread_local constinit Trail t_trail;

void Enter(const void* by, void* into) {
  Trail& trail = t_trail;
  if (trail.depth < Trail::kDeep) trail.steps[trail.depth] = {by, into};
  ++trail.depth;
}

// One that was not entered, or never left, changes nothing for the others.
void Leave(const void* by) {
  Trail& trail = t_trail;
  if (trail.depth > Trail::kDeep) {
    --trail.depth;
    return;
  }
  for (int i = trail.depth; i-- > 0;) {
    if (trail.steps[i].by != by) continue;
    trail.depth = i;
    return;
  }
}

// GStreamer passes more than these take: they need no more.
void IntoPeer(GObject*, GstClockTime, GstPad* pad) {
  Enter(pad, GST_PAD_PEER(pad));
}
void IntoItself(GObject*, GstClockTime, GstObject* it) { Enter(it, it); }
void OutOf(GObject*, GstClockTime, GstObject* it) { Leave(it); }

// A thread says whose it is when it begins, and again when it ends.
void Says(GObject*, GstClockTime, GstElement*, GstMessage* message) {
  if (GST_MESSAGE_TYPE(message) != GST_MESSAGE_STREAM_STATUS) return;
  GstStreamStatusType what = GST_STREAM_STATUS_TYPE_CREATE;
  GstElement* owner = nullptr;
  gst_message_parse_stream_status(message, &what, &owner);
  if (what == GST_STREAM_STATUS_TYPE_ENTER) t_trail.home = owner;
  if (what == GST_STREAM_STATUS_TYPE_LEAVE) t_trail.home = nullptr;
}

struct Listener {
  GstTracer parent;
};
struct ListenerClass {
  GstTracerClass parent_class;
};
G_DEFINE_TYPE(Listener, listener, GST_TYPE_TRACER)
void listener_class_init(ListenerClass*) {}
void listener_init(Listener*) {}

void Listen() {
  auto* tracer = GST_TRACER(g_object_new(listener_get_type(), nullptr));
  const auto on = [tracer](const std::string& what, GCallback call) {
    gst_tracing_register_hook(tracer, what.c_str(), call);
  };
  for (const char* what :
       {"pad-push", "pad-push-list", "pad-push-event", "pad-pull-range"}) {
    on(std::string(what) + "-pre", G_CALLBACK(IntoPeer));
    on(std::string(what) + "-post", G_CALLBACK(OutOf));
  }
  for (const char* what :
       {"pad-query", "element-query", "element-change-state"}) {
    on(std::string(what) + "-pre", G_CALLBACK(IntoItself));
    on(std::string(what) + "-post", G_CALLBACK(OutOf));
  }
  on("element-post-message-pre", G_CALLBACK(Says));
}

// The one the pipeline itself holds. Nothing is locked: who has a lock now
// never gives it back.
std::string NameOf(void* at) {
  GstObject* one = nullptr;
  for (auto* o = static_cast<GstObject*>(at); o; o = GST_OBJECT_PARENT(o)) {
    if (GST_OBJECT_PARENT(o) == nullptr) break;  // the pipeline
    if (GST_IS_ELEMENT(o)) one = o;
  }
  return one ? GST_OBJECT_NAME(one) : "";
}

// ---- the crash

constexpr int kSignals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
constexpr time_t kMostSeconds = 3;  // for the telling; it may crash too

sem_t g_crashed, g_told;
std::atomic<bool> g_crashing{false};
std::atomic<void*> g_at{nullptr};
std::map<int, struct sigaction>& Before() {
  static auto& before = *new std::map<int, struct sigaction>;
  return before;
}

// Never given back: the telling thread outlives main().
struct Watches {
  std::mutex lock;
  std::vector<std::pair<const CrashWatch*, CrashWatch::Tell>> alive;
};
Watches& All() {
  static auto& all = *new Watches;
  return all;
}

void TellOfCrash() {
  while (sem_wait(&g_crashed) != 0) {
  }
  const std::lock_guard<std::mutex> lock(All().lock);
  if (!All().alive.empty()) All().alive.back().second(NameOf(g_at));
  sem_post(&g_told);
}

void OnCrash(int signal_number, siginfo_t* info, void*) {
  if (g_crashing.exchange(true)) {
    for (;;) pause();  // the first one ends the program
  }
  const Trail& trail = t_trail;
  const int last = std::min(trail.depth, Trail::kDeep) - 1;
  void* const into = last >= 0 ? trail.steps[last].into : nullptr;
  g_at = into ? into : trail.home;
  sem_post(&g_crashed);
  timespec until{};
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += kMostSeconds;
  while (sem_timedwait(&g_told, &until) != 0 && errno == EINTR) {
  }
  // As if nobody had looked: what crashed does so again.
  sigaction(signal_number, &Before().at(signal_number), nullptr);
  if (info->si_code <= 0) raise(signal_number);  // it was sent, not caused
}

}  // namespace

CrashWatch::CrashWatch(Tell tell) {
  static const bool kReady = [] {
    sem_init(&g_crashed, 0, 0);
    sem_init(&g_told, 0, 0);
    Listen();
    std::thread(TellOfCrash).detach();
    for (const int s : kSignals) {
      struct sigaction action{};
      action.sa_sigaction = OnCrash;
      action.sa_flags = SA_SIGINFO;
      sigaction(s, &action, &Before()[s]);
    }
    return true;
  }();
  (void)kReady;
  const std::lock_guard<std::mutex> lock(All().lock);
  All().alive.emplace_back(this, std::move(tell));
}

CrashWatch::~CrashWatch() {
  const std::lock_guard<std::mutex> lock(All().lock);
  std::erase_if(All().alive,
                [this](const auto& one) { return one.first == this; });
}

}  // namespace gps::gst
