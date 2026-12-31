// cameras.cc – see cameras.h.
// SPDX-License-Identifier: MIT
#include "ship/native/cameras.h"

#include <string>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "engine/deepstream/deepstream.h"
#include "ship/native/blanks.h"
#include "ship/native/outline.h"

namespace gps::ship {
namespace {

const char* const kPythonCameras = R"py(    def add_camera(self, name, address):
        """A camera joins while it plays: add_camera("door", "rtsp://...").
        @ROOM@"""
        self._camera("add", name, address)

    def remove_camera(self, name, address):
        self._camera("remove", name, address)

    def _camera(self, change, name, address):
        # nvmultiurisrcbin has a small web server of its own for this. It has no
        # password, so its port says 127.0.0.1: only this computer reaches it.
        door = self.element(@CAMERAS@).get_property("port")
        order = {
            "key": "sensor",
            "value": {
                "camera_id": name,
                "camera_name": name,
                "camera_url": address,
                "change": "camera_" + change,
            },
        }
        said = urllib.request.urlopen(
            urllib.request.Request(
                f"http://{door}/api/v1/stream/{change}",
                json.dumps(order).encode(),
                {"Content-Type": "application/json"},
            ),
            timeout=10,
        ).read()
        # It answers "200 OK" to an order it refuses too, and says why inside.
        reason = json.loads(said).get("reason", "")
        if "SUCCESS" not in reason:
            raise RuntimeError(f"camera {name}: {reason}")

    def _count(self, cameras):
        self._cameras += cameras

    def _let_cameras_go(self):
        # At the end nvmultiurisrcbin takes its cameras out by itself, on a thread of
        # its own. Stopped before the last one has gone, it never comes back.
        bus, until = self.pipeline.get_bus(), time.monotonic() + 3
        while self._cameras > 0@SENT@ and not self._error and time.monotonic() < until:
            message = bus.timed_pop(100 * Gst.MSECOND)
            if message:
                self._hear(message)
        self._cameras = 0
)py";

const char* const kPythonOnCamera = R"py(
    def on_camera(self, call):
        """Calls call(number, plays) when a network camera goes, and when it is back.
        The others play on, and DeepStream asks it again until it answers. The number
        is the one its pictures have."""
        self.on_message(
            "network-camera", lambda said: call(said["number"], said["plays"])
        )

    def _miss(self, message):
        # A camera's nvurisrcbin says that nothing came for some seconds. The rtspsrc in
        # it says at once that the camera cannot be reached.
        def is_camera(it):
            made_by = it.get_factory() if isinstance(it, Gst.Element) else None
            return bool(made_by) and made_by.get_name() == "nvurisrcbin"

        camera, unreached = message.src, message.parse_warning()[0].matches(
            Gst.ResourceError.quark(), Gst.ResourceError.OPEN_READ_WRITE
        )
        while unreached and camera and not is_camera(camera):
            camera = camera.get_parent()
        if not is_camera(camera):
            return
        now = time.monotonic()
        if not unreached and (not self._from or now < self._from):
            return  # see _turn(): it says so again
        number = camera.get_property("source-id")
        if number in self._gone:
            return
        self._gone.add(number)

        def say(plays):
            said = Gst.Structure.new_empty("network-camera")
            said.set_value("number", number)
            said.set_value("plays", plays)
            camera.post_message(Gst.Message.new_element(camera, said))

        def back(*_):
            if time.monotonic() < now + 1:
                return Gst.PadProbeReturn.OK  # it was on its way
            say(True)
            return Gst.PadProbeReturn.REMOVE

        def begins(_, pad):
            camera.disconnect(first)
            pad.add_probe(Gst.PadProbeType.BUFFER, back)

        say(False)
        if camera.srcpads:
            camera.srcpads[0].add_probe(Gst.PadProbeType.BUFFER, back)
        else:  # it has given nothing yet
            first = camera.connect("pad-added", begins)
)py";

const char* const kPythonAsking = R"py(
    def _turn(self):
        # DeepStream asks a camera that is gone again in GLib's main loop. Few programs
        # run one, so it is turned here, until there is more in it than timers: a window
        # (of Qt, GTK or OpenCV) turns it on a thread of its own.
        now, loop = time.monotonic(), GLib.MainContext.default()
        # While a model is loaded they all wait, and none of them is gone.
        self._from = self._from or now + 5
        if now < self._from or self._has_window or not loop.acquire():
            return
        following = GLib.timeout_add_seconds(3600, bool)  # they are numbered in turn
        GLib.source_remove(following)
        for number in range(self._seen, following):
            there = loop.find_source_by_id(number)
            if there and there.get_ready_time() < 0:
                self._has_window = True
        self._seen = following
        if not self._has_window:
            loop.iteration(False)
        loop.release()

    def _end_cameras(self):
        # Where one that is gone is asked again, DeepStream's cameras give no end on: it
        # is sent behind them, between two pictures, and what still comes is dropped.
        cameras = [self.element(name) for name in @ASKING@]
        self._ending = True

        def drop(*_):
            if self._ending:
                return Gst.PadProbeReturn.DROP
            return Gst.PadProbeReturn.REMOVE

        def end(pad, _):
            pad.get_peer().send_event(Gst.Event.new_eos())
            return Gst.PadProbeReturn.REMOVE

        for pad in [pad for camera in cameras for pad in camera.srcpads]:
            if pad.is_linked():
                pad.add_probe(Gst.PadProbeType.BUFFER, drop)
                pad.add_probe(Gst.PadProbeType.IDLE, end)
        self.pipeline.iterate_sources().foreach(
            lambda one: one in cameras or one.send_event(Gst.Event.new_eos())
        )
)py";

const char* const kPythonFindDoor = R"py(
    def _find_door(self):
        # A port nobody has: where another program has it, DeepStream ends this one.
        with socket.create_server(("127.0.0.1", 0)) as free:
            port = free.getsockname()[1]
        self.element(@CAMERAS@).set_property("port", f"127.0.0.1:{port}")
)py";

const char* const kPythonCount = R"py(
        # DeepStream's own messages: what is said of each camera that comes and goes.
        self._cameras = 0
        self.on_message("stream-add", lambda camera: self._count(1))
        self.on_message("stream-remove", lambda camera: self._count(-1))
)py";

const char* const kCppCameras =
    R"cpp(  // A camera joins while it plays: add_camera("door", "rtsp://...").
  // @ROOM@
  void add_camera(const std::string& name, const std::string& address) {
    camera("add", name, address);
  }
  void remove_camera(const std::string& name, const std::string& address) {
    camera("remove", name, address);
  }
)cpp";

const char* const kCppMachinery = R"cpp(
  // nvmultiurisrcbin has a small web server of its own for this.
  void camera(const std::string& change, const std::string& name,
              const std::string& address) {
    // It has no password, so its port says 127.0.0.1: only this computer reaches it.
    gchar* port = nullptr;
    g_object_get(element(@CAMERAS@), "port", &port, nullptr);
    const std::string door = port ? port : "";
    g_free(port);
    const std::string order =
        "{\"key\":\"sensor\",\"value\":{\"camera_id\":\"" + name +
        "\",\"camera_name\":\"" + name + "\",\"camera_url\":\"" + address +
        "\",\"change\":\"camera_" + change + "\"}}";
    const std::string text =
        "POST /api/v1/stream/" + change + " HTTP/1.1\r\nHost: " + door +
        "\r\nContent-Type: application/json\r\nConnection: close\r\n"
        "Content-Length: " + std::to_string(order.size()) + "\r\n\r\n" + order;
    GSocketClient* client = g_socket_client_new();
    g_socket_client_set_timeout(client, 10);
    GSocketConnection* line =
        g_socket_client_connect_to_host(client, door.c_str(), 9000, nullptr, nullptr);
    gchar answer[1024] = "";
    if (line) {
      GIOStream* both = G_IO_STREAM(line);
      g_output_stream_write_all(g_io_stream_get_output_stream(both), text.data(),
                                text.size(), nullptr, nullptr, nullptr);
      g_input_stream_read_all(g_io_stream_get_input_stream(both), answer,
                              sizeof answer - 1, nullptr, nullptr, nullptr);
      g_object_unref(line);
    }
    g_object_unref(client);
    // It answers "200 OK" to an order it refuses too, and says why inside.
    if (std::string(answer).find("SUCCESS") == std::string::npos) {
      throw std::runtime_error("camera " + name + ": " + answer);
    }
  }

  // At the end nvmultiurisrcbin takes its cameras out by itself, on a thread of
  // its own. Stopped before the last one has gone, it never comes back.
  void let_cameras_go() {
    GstBus* bus = gst_element_get_bus(pipeline_.get());
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (cameras_ > 0@SENT@ && error_.empty() &&
           std::chrono::steady_clock::now() < until) {
      if (GstMessage* m = gst_bus_timed_pop(bus, 100 * GST_MSECOND)) hear(m);
    }
    cameras_ = 0;
    gst_object_unref(bus);
  }
)cpp";

const char* const kCppFindDoor = R"cpp(
  // A port nobody has: where another program has it, DeepStream ends this one.
  void find_door() {
    GSocketListener* free = g_socket_listener_new();
    const guint16 port = g_socket_listener_add_any_inet_port(free, nullptr, nullptr);
    g_object_unref(free);
    const std::string door = "127.0.0.1:" + std::to_string(port);
    g_object_set(element(@CAMERAS@), "port", door.c_str(), nullptr);
  }
)cpp";

const char* const kCppCount = R"cpp(
    // DeepStream's own messages: what is said of each camera that comes and goes.
    on_message("stream-add", [this](const GstStructure*) { ++cameras_; });
    on_message("stream-remove", [this](const GstStructure*) { --cameras_; });
)cpp";

const char* const kCppOnCamera =
    R"cpp(  // Calls call(number, plays) when a network camera goes, and when it is back. The
  // others play on, and DeepStream asks it again until it answers. The number is the
  // one its pictures have. Ask for it before start().
  void on_camera(std::function<void(int, bool)> call) {
    on_message("network-camera", [call = std::move(call)](const GstStructure* said) {
      int number = 0;
      gboolean plays = FALSE;
      gst_structure_get(said, "number", G_TYPE_INT, &number, "plays", G_TYPE_BOOLEAN,
                        &plays, nullptr);
      call(number, plays);
    });
  }
)cpp";

const char* const kCppMiss = R"cpp(
  // A camera's nvurisrcbin says that nothing came for some seconds. The rtspsrc in it
  // says at once that the camera cannot be reached.
  void miss(GstMessage* message) {
    GError* why = nullptr;
    gst_message_parse_warning(message, &why, nullptr);
    const bool unreached = g_error_matches(why, GST_RESOURCE_ERROR,
                                           GST_RESOURCE_ERROR_OPEN_READ_WRITE);
    g_error_free(why);
    GstObject* of = GST_MESSAGE_SRC(message);
    while (unreached && of && !is_camera(of)) of = GST_OBJECT_PARENT(of);
    if (!is_camera(of) || (!unreached && starts())) return;
    GstElement* camera = GST_ELEMENT(of);
    if (!gone_.insert(number_of(camera)).second) return;
    say(camera, false);
    if (camera->srcpads) {
      wait_for_it(camera, GST_PAD(camera->srcpads->data), nullptr);
    } else {  // it has given nothing yet
      g_signal_connect(camera, "pad-added", G_CALLBACK(wait_for_it), nullptr);
    }
  }
  static bool is_camera(GstObject* it) {
    GstElementFactory* made_by =
        GST_IS_ELEMENT(it) ? gst_element_get_factory(GST_ELEMENT(it)) : nullptr;
    return made_by && std::string("nvurisrcbin") == GST_OBJECT_NAME(made_by);
  }
  static void wait_for_it(GstElement* camera, GstPad* pad, gpointer) {
    g_signal_handlers_disconnect_by_func(
        camera, reinterpret_cast<gpointer>(wait_for_it), nullptr);
    const Clock::time_point now = Clock::now();
    gst_pad_add_probe(
        pad, GST_PAD_PROBE_TYPE_BUFFER,
        [](GstPad* its, GstPadProbeInfo*, gpointer since) {
          if (Clock::now() < *static_cast<Clock::time_point*>(since)) {
            return GST_PAD_PROBE_OK;  // it was on its way
          }
          GstElement* back = gst_pad_get_parent_element(its);
          say(back, true);
          gst_object_unref(back);
          return GST_PAD_PROBE_REMOVE;
        },
        new Clock::time_point(now + std::chrono::seconds(1)),
        [](gpointer since) { delete static_cast<Clock::time_point*>(since); });
  }
  static void say(GstElement* camera, bool plays) {
    gst_element_post_message(
        camera, gst_message_new_element(
                    GST_OBJECT(camera),
                    gst_structure_new("network-camera", "number", G_TYPE_INT,
                                      number_of(camera), "plays", G_TYPE_BOOLEAN,
                                      static_cast<gboolean>(plays), nullptr)));
  }
  static int number_of(GstElement* camera) {
    int number = 0;
    g_object_get(camera, "source-id", &number, nullptr);
    return number;
  }
)cpp";

const char* const kCppAsking = R"cpp(
  // DeepStream asks a camera that is gone again in GLib's main loop. Few programs run
  // one, so it is turned here, until there is more in it than timers: a window (of Qt,
  // GTK or OpenCV) turns it on a thread of its own.
  void turn() {
    // While a model is loaded they all wait, and none of them is gone.
    if (from_ == Clock::time_point()) from_ = Clock::now() + std::chrono::seconds(5);
    if (starts() || has_window_ || !g_main_context_acquire(nullptr)) return;
    const guint following =  // they are numbered in turn
        g_timeout_add_seconds(3600, [](gpointer) { return FALSE; }, nullptr);
    g_source_remove(following);
    for (; seen_ < following; ++seen_) {
      GSource* there = g_main_context_find_source_by_id(nullptr, seen_);
      if (there && g_source_get_ready_time(there) < 0) has_window_ = true;
    }
    if (!has_window_) g_main_context_iteration(nullptr, FALSE);
    g_main_context_release(nullptr);
  }
  bool starts() const { return from_ == Clock::time_point() || Clock::now() < from_; }

  // Where one that is gone is asked again, DeepStream's cameras give no end on: it is
  // sent behind them, between two pictures, and what still comes is dropped.
  void end_cameras() {
    std::set<GstElement*> cameras{@ASKING@};
    ending_ = true;
    for (GstElement* camera : cameras) {
      gst_element_foreach_src_pad(camera, end_behind, &ending_);
    }
    GstIterator* sources = gst_bin_iterate_sources(GST_BIN(pipeline_.get()));
    gst_iterator_foreach(
        sources,
        [](const GValue* item, gpointer kept) {
          GstElement* one = GST_ELEMENT(g_value_get_object(item));
          if (static_cast<std::set<GstElement*>*>(kept)->count(one)) return;
          gst_element_send_event(one, gst_event_new_eos());
        },
        &cameras);
    gst_iterator_free(sources);
  }
  static gboolean end_behind(GstElement*, GstPad* pad, gpointer ending) {
    if (!gst_pad_is_linked(pad)) return TRUE;
    gst_pad_add_probe(
        pad, GST_PAD_PROBE_TYPE_BUFFER,
        [](GstPad*, GstPadProbeInfo*, gpointer still) {
          return *static_cast<std::atomic<bool>*>(still) ? GST_PAD_PROBE_DROP
                                                         : GST_PAD_PROBE_REMOVE;
        },
        ending, nullptr);
    gst_pad_add_probe(
        pad, GST_PAD_PROBE_TYPE_IDLE,
        [](GstPad* its, GstPadProbeInfo*, gpointer) {
          GstPad* next = gst_pad_get_peer(its);
          gst_pad_send_event(next, gst_event_new_eos());
          gst_object_unref(next);
          return GST_PAD_PROBE_REMOVE;
        },
        nullptr, nullptr);
    return TRUE;
  }
)cpp";

// Those of the elements that ask their cameras again, each as `each` says it.
template <class Each>
std::string AskingIn(const Outline& outline, const Each& each) {
  std::vector<std::string> names;
  for (const std::string& name : outline.asking_again) {
    names.push_back(each(name));
  }
  return Joined(names);
}

}  // namespace

CameraText CamerasInPython(const Outline& outline) {
  CameraText text;
  const bool asks = !outline.asking_again.empty();
  if (const auto& desk = outline.cameras) {
    const bool finds_door = desk->door == engine::kFreeDoor;
    text.when_built = kPythonCount;
    text.members =
        kPythonCameras + std::string(finds_door ? kPythonFindDoor : "");
    if (finds_door) text.at_start = "        self._find_door()\n";
    text.at_stop = "        self._let_cameras_go()\n";
    if (AsksAgain(outline)) {
      text.when_built +=
          "        self._gone = set()  # the network cameras that give "
          "nothing\n"
          "        self.on_message(\n"
          "            \"network-camera\",\n"
          "            lambda said: said[\"plays\"] and "
          "self._gone.discard(said[\"number\"]),\n        )\n";
      text.members += kPythonOnCamera;
      text.at_start += "        self._gone.clear()\n";
      text.on_warning =
          "        elif message.type == Gst.MessageType.WARNING:\n"
          "            self._miss(message)\n";
    }
    text.members =
        Filled(Filled(Filled(text.members, "@ROOM@", RoomText(*desk)),
                      "@CAMERAS@", Quoted(desk->element)),
               "@SENT@", asks ? " and not self._ending" : "");
  }
  if (asks) {
    text.when_built +=
        "        self._seen, self._has_window = 1, False  # see _turn()\n";
    text.at_start += "        self._from, self._ending = None, False\n";
    text.end = "            self._end_cameras()\n";
    text.each_turn = "            self._turn()\n";
    text.machinery = Filled(kPythonAsking, "@ASKING@",
                            "[" + AskingIn(outline, Quoted) + "]");
  }
  return text;
}

CameraText CamerasInCpp(const Outline& outline) {
  CameraText text;
  const bool asks = !outline.asking_again.empty();
  if (const auto& desk = outline.cameras) {
    const bool finds_door = desk->door == engine::kFreeDoor;
    text.when_built = kCppCount;
    text.members = Filled(kCppCameras, "@ROOM@", RoomText(*desk));
    if (finds_door) text.at_start = "    find_door();\n";
    text.at_stop = "    let_cameras_go();\n";
    text.machinery = Filled(
        Filled(kCppMachinery + std::string(finds_door ? kCppFindDoor : ""),
               "@CAMERAS@", CppLiteral(desk->element)),
        "@SENT@", asks ? " && !ending_" : "");
    text.fields =
        "  int cameras_ = 0;  // on the listener's thread, then on stop()'s\n";
    if (AsksAgain(outline)) {
      text.when_built +=
          "    on_message(\"network-camera\", [this](const GstStructure* said) "
          "{\n"
          "      int number = 0;\n"
          "      gboolean plays = FALSE;\n"
          "      gst_structure_get(said, \"number\", G_TYPE_INT, &number, "
          "\"plays\",\n"
          "                        G_TYPE_BOOLEAN, &plays, nullptr);\n"
          "      if (plays) gone_.erase(number);\n    });\n";
      text.members += "\n" + std::string(kCppOnCamera);
      text.machinery += kCppMiss;
      text.on_warning =
          "    } else if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_WARNING) {\n"
          "      miss(message);\n";
      text.fields +=
          "  std::set<int> gone_;  // the network cameras that give nothing\n";
    }
  }
  if (asks) {
    text.at_start += "    ending_ = false;\n    from_ = {};\n";
    text.end = "      end_cameras();\n";
    text.each_turn = "      turn();\n";
    text.machinery += Filled(kCppAsking, "@ASKING@",
                             AskingIn(outline, [](const std::string& name) {
                               return "element(" + CppLiteral(name) + ")";
                             }));
    text.fields +=
        "  using Clock = std::chrono::steady_clock;\n"
        "  Clock::time_point from_;  // see turn()\n"
        "  guint seen_ = 1;\n"
        "  bool has_window_ = false;\n"
        "  std::atomic<bool> ending_{false};\n";
  }
  return text;
}

}  // namespace gps::ship
