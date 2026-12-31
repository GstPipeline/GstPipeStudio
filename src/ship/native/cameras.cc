// cameras.cc – see cameras.h.
// SPDX-License-Identifier: MIT
#include "ship/native/cameras.h"

#include <string>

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
        while self._cameras > 0 and not self._error and time.monotonic() < until:
            message = bus.timed_pop(100 * Gst.MSECOND)
            if message:
                self._hear(message)
        self._cameras = 0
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
    while (cameras_ > 0 && error_.empty() && std::chrono::steady_clock::now() < until) {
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

}  // namespace

CameraText CamerasInPython(const engine::CameraDesk& desk,
                           const std::string& element) {
  const bool finds_door = desk.door == engine::kFreeDoor;
  CameraText text;
  text.when_built = kPythonCount;
  text.members = Filled(
      Filled(kPythonCameras + std::string(finds_door ? kPythonFindDoor : ""),
             "@ROOM@", RoomText(desk)),
      "@CAMERAS@", element);
  if (finds_door) text.at_start = "        self._find_door()\n";
  text.at_stop = "        self._let_cameras_go()\n";
  return text;
}

CameraText CamerasInCpp(const engine::CameraDesk& desk,
                        const std::string& element) {
  const bool finds_door = desk.door == engine::kFreeDoor;
  CameraText text;
  text.when_built = kCppCount;
  text.members = Filled(kCppCameras, "@ROOM@", RoomText(desk));
  if (finds_door) text.at_start = "    find_door();\n";
  text.at_stop = "    let_cameras_go();\n";
  text.machinery =
      Filled(kCppMachinery + std::string(finds_door ? kCppFindDoor : ""),
             "@CAMERAS@", element);
  return text;
}

}  // namespace gps::ship
