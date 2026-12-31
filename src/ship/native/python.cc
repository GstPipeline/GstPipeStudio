// python.cc – the class in Python; see outline.h.
// SPDX-License-Identifier: MIT
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include "engine/deepstream/deepstream.h"
#include "model/change/change.h"
#include "ship/native/blanks.h"
#include "ship/native/found.h"
#include "ship/native/native.h"
#include "ship/native/outline.h"

namespace gps::ship {
namespace {

constexpr std::size_t kWidth = 88;  // of a line, where it can be broken

std::string Quoted(const std::string& text) {
  std::string out = "\"";
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (byte < 0x20 || byte == 0x7f) {
      char hex[8];
      std::snprintf(hex, sizeof hex, "\\x%02x", byte);
      out += hex;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

std::string Literal(const Value& v) {
  if (v.is_beside) return "_beside(" + Quoted(v.text) + ")";
  if (v.kind == "boolean" && (v.text == "true" || v.text == "false")) {
    return v.text == "true" ? "True" : "False";
  }
  return IsNumber(v) ? v.text : Quoted(v.text);
}

// {"a": 1, "b": "x"}: on one line behind so many characters, or a line each.
std::string Dictionary(const std::vector<Value>& values, std::size_t before,
                       const std::string& indent) {
  std::string line = "{", lines = "{\n";
  for (const Value& v : values) {
    const std::string one = Quoted(v.name) + ": " + Literal(v);
    line += (line.size() == 1 ? "" : ", ") + one;
    lines += indent + "    " + one + ",\n";
  }
  line += "}";
  return before + line.size() <= kWidth ? line : lines + indent + "}";
}

std::string AddLine(const Piece& p) {
  std::string line =
      "        self._add(" + Quoted(p.factory) + ", " + Quoted(p.name);
  if (!p.settings.empty()) {
    line += ", ";
    line += Dictionary(p.settings, line.size() + 1, "        ");
  }
  return line + ")\n";
}

std::string LinkLine(const Joint& j) {
  std::string line =
      j.late < 0
          ? "        self._link(" + Quoted(j.from) + ", " + Quoted(j.from_pad)
          : "        self._link_when_it_comes(" + Quoted(j.from) + ", " +
                Quoted(j.from_pad) + ", " + std::to_string(j.late);
  line += ", " + Quoted(j.to) + ", " + Quoted(j.to_pad);
  if (!j.settings.empty()) {
    line += ", ";
    line += Dictionary(j.settings, line.size() + 1, "        ");
  }
  return line + ")\n";
}

std::string SettingText(const Setting& s) {
  const std::string where = Quoted(s.element) + ", " + Quoted(s.property);
  std::string text = "    @property\n    def " + s.name + "(self):\n" +
                     "        \"\"\"" + s.words;
  if (!s.range.empty()) text += "\n        " + s.range;
  text += "\n        " + std::string(model::Say(s.change)) +
          "\"\"\"\n        return self.element(" + Quoted(s.element) +
          ").get_property(" + Quoted(s.property) + ")\n\n    @" + s.name +
          ".setter\n    def " + s.name + "(self, value):\n";
  if (s.change == model::Change::kBeforeStart ||
      s.change == model::Change::kWhilePaused) {
    text += "        if self.playing:\n            raise RuntimeError(" +
            Quoted(s.name + " takes a new value only when it does not play") +
            ")\n";
  }
  return text + "        _write(self.element(" + Quoted(s.element) + "), " +
         Quoted(s.property) + ", value)\n";
}

std::string CommandText(const Command& c) {
  std::string names, types;
  for (std::size_t i = 0; i < c.params.size(); ++i) {
    names += ", value" + (c.params.size() > 1 ? std::to_string(i + 1) : "");
    types += (types.empty() ? "" : ", ") + c.params[i];
  }
  std::string words =
      "Asks " + c.element + " (" + c.factory + ") for " + Quoted(c.signal);
  if (!types.empty()) words += "; it takes " + types;
  if (!c.returns.empty()) words += "; it gives " + c.returns;
  return "    def " + c.name + "(self" + names + "):\n        '''" + words +
         ".'''\n        return self.element(" + Quoted(c.element) + ").emit(" +
         Quoted(c.signal) + names + ")\n";
}

std::string MessageText(const Message& m) {
  std::string values;
  for (const std::string& f : m.fields) {
    values += (values.empty() ? "" : ", ") + ("fields[" + Quoted(f) + "]");
  }
  return "    def " + m.name + "(self, call):\n        \"\"\"Calls call(" +
         Joined(m.fields) + ") each time " + m.element + " (" + m.factory +
         ") posts\n        " + Quoted(m.message) +
         ", on the class's own thread.\"\"\"\n        self.on_message(" +
         Quoted(m.message) + ", lambda fields: call(" + values + "))\n";
}

std::string EventText(const Event& e) {
  std::string types;
  for (const std::string& p : e.params) {
    types += (types.empty() ? "" : ", ") + p;
  }
  std::string words =
      "Calls call(" + std::string(types.empty() ? "" : "values") + ") when " +
      e.element + " (" + e.factory + ") tells of " + Quoted(e.signal);
  if (!types.empty()) words += ", with " + types;
  if (!e.returns.empty()) words += "; it wants " + e.returns + " back";
  return "    def " + e.name + "(self, call):\n        '''" + words +
         ".\n        It is called on that element's own thread: be quick "
         "there.'''\n        self.element(" +
         Quoted(e.element) + ").connect(" + Quoted(e.signal) +
         ", lambda element, *values: call(*values))\n";
}

std::string PictureText(const Picture& p) {
  if (p.is_src) {
    return "    def read_" + p.name +
           "(self, seconds=None):\n"
           "        \"\"\"Waits for the next Picture. None: the end has come, "
           "or "
           "so many seconds passed.\"\"\"\n"
           "        return self._read(" +
           Quoted(p.element) + ", seconds)\n";
  }
  return "    def push_" + p.name +
         "(self, data, caps=None):\n"
         "        \"\"\"Gives it bytes or a numpy array. The first time caps "
         "says what they are:\n"
         "        "
         "\"video/"
         "x-raw,format=BGR,width=640,height=480,framerate=30/1\".\"\"\"\n"
         "        source = self.element(" +
         Quoted(p.element) +
         ")\n"
         "        if caps:\n"
         "            source.set_property(\"caps\", "
         "Gst.Caps.from_string(caps))\n"
         "        source.emit(\"push-buffer\", "
         "Gst.Buffer.new_wrapped(bytes(data)))\n\n"
         "    def end_" +
         p.name +
         "(self):\n"
         "        self.element(" +
         Quoted(p.element) + ").emit(\"end-of-stream\")\n";
}

const char* const kCameras = R"py(    def add_camera(self, name, address):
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

const char* const kFindDoor = R"py(
    def _find_door(self):
        # A port nobody has: where another program has it, DeepStream ends this one.
        with socket.create_server(("127.0.0.1", 0)) as free:
            port = free.getsockname()[1]
        self.element(@CAMERAS@).set_property("port", f"127.0.0.1:{port}")
)py";

const char* const kCountCameras = R"py(
        # DeepStream's own messages: what is said of each camera that comes and goes.
        self._cameras = 0
        self.on_message("stream-add", lambda camera: self._count(1))
        self.on_message("stream-remove", lambda camera: self._count(-1))
)py";

const char* const kPicture = R"py(

class Picture:
    """A picture of the stream. It is your own copy: keep it as long as you like."""

    def __init__(self, sample):
        buffer, caps = sample.get_buffer(), sample.get_caps()
        if not caps.get_features(0).contains("memory:SystemMemory"):
            raise RuntimeError(
                "these pictures stay on the graphics card: put nvvideoconvert and "
                "video/x-raw,format=BGR before this end of the pipeline"
            )
        kind = caps.get_structure(0)
        self.width, self.height = kind.get_value("width"), kind.get_value("height")
        self.format = kind.get_value("format")  # "BGR"
        self.caps = caps.to_string()  # all that GStreamer says of it
        self.data = buffer.extract_dup(0, buffer.get_size())  # its bytes
        timed = buffer.pts != Gst.CLOCK_TIME_NONE
        self.time = buffer.pts / Gst.SECOND if timed else -1  # seconds of the stream
@FOUND@
    def array(self):
        """It as numpy: height x width x colours, as OpenCV takes it, yours to draw on."""
        import numpy

        four = dict.fromkeys(("RGBA", "BGRA", "RGBx", "BGRx"), 4)
        colours = {"GRAY8": 1, "RGB": 3, "BGR": 3, **four}.get(self.format)
        if colours is None:
            raise ValueError(
                f"{self.format} is no row of colours: put videoconvert and "
                "video/x-raw,format=BGR before this end of the pipeline"
            )
        rows = numpy.frombuffer(self.data, numpy.uint8).reshape(self.height, -1)
        wide = rows[:, : self.width * colours]
        return wide.reshape(self.height, self.width, colours).copy()
)py";

const char* const kRead = R"py(
    def _read(self, name, seconds):
        sink = self.element(name)
        if seconds is None:
            sample = sink.emit("pull-sample")
        else:
            sample = sink.emit("try-pull-sample", int(seconds * Gst.SECOND))
        return Picture(sample) if sample else None
)py";

// An appsink of GStreamer 1.20 has the last picture it gave until then.
const char* const kClose = R"py(

def _close(sink):
    sink.set_state(Gst.State.NULL)
    if sink.get_factory().get_name() == "appsink":
        # It lets the last picture it gave go only when it begins anew.
        sink.set_state(Gst.State.READY)
        sink.set_state(Gst.State.NULL)
)py";

const char* const kBeside = R"py(

def _beside(name):
    """The pipeline's own file: @WHERE@."""
    for folder in (os.path.dirname(os.path.abspath(__file__)),@ELSEWHERE@):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            return path
    return name
)py";

const char* const kWrite = R"py(

def _write(thing, setting, value):
    """A text is read as gst-launch reads it: "ultrafast", "video/x-raw,width=640"."""
    if isinstance(value, str) and thing.find_property(setting).value_type != GObject.TYPE_STRING:
        Gst.util_set_object_arg(thing, setting, value)
    else:
        thing.set_property(setting, value)
)py";

const char* const kFace = R"py(    # ---- playing

    def start(self):
        """Plays. It raises when an element cannot start."""
@DOOR@        self._error, self._told = None, False
        self._ended.clear()
        if self.pipeline.set_state(Gst.State.PLAYING) == Gst.StateChangeReturn.FAILURE:
            message = self.pipeline.get_bus().pop_filtered(Gst.MessageType.ERROR)
            if message:
                self._hear(message)
            self.pipeline.set_state(Gst.State.NULL)
            raise RuntimeError(self._error or "it cannot start")
        threading.Thread(target=self._listen, daemon=True).start()

    def wait(self, seconds=None):
        """True when the end has come. An error on the way is raised."""
        ended = self._ended.wait(seconds)
        if self._error:
            self._told = True
            raise RuntimeError(self._error)
        return ended

    def stop(self):
        """Files that are being written are finished first. An error that wait() has
        not raised is raised here: a file may be broken then."""
        if self.playing and not self._ended.is_set():
            self.pipeline.send_event(Gst.Event.new_eos())
            self._ended.wait(5)
        self._ended.set()
@GO@        # A window holds its last picture until it is closed, and nvtracker waits,
        # as it stops, for each picture it has seen: the sinks go first.
        self.pipeline.iterate_sinks().foreach(@CLOSE@)
        self.pipeline.set_state(Gst.State.NULL)
        if self._error and not self._told:
            self._told = True
            raise RuntimeError(self._error)

    @property
    def playing(self):
        return self.pipeline.get_state(0).state == Gst.State.PLAYING

    def element(self, name):
        """The GStreamer element itself: every setting and signal it has."""
        return self.pipeline.get_by_name(name)

    def on_message(self, name, call):
        """Calls call(fields) each time an element posts a message of that name. It is
        called on the class's own thread."""
        self._calls.setdefault(name, []).append(call)
)py";

const char* const kMachinery = R"py(    # ---- how it is built

    def _add(self, factory, name, settings={}):
        element = Gst.ElementFactory.make(factory, name)
        if not element:
            raise RuntimeError(f"GStreamer has no element {factory} on this computer")
        for setting, value in settings.items():
            _write(element, setting, value)
        self.pipeline.add(element)

    def _link(self, source, source_pad, target, target_pad, settings={}):
        source, target = self.element(source), self.element(target)
        start, end = self._pad(source, source_pad), self._pad(target, target_pad)
        for setting, value in settings.items():
            _write(end, setting, value)
        if start.link(end) != Gst.PadLinkReturn.OK:
            raise RuntimeError(f"{source.get_name()} and {target.get_name()} do not fit together")

    def _pad(self, element, name):
        pad = element.get_static_pad(name) or element.request_pad_simple(name)
        if not pad and "%" in name:  # it wants a number of its own: the next free one
            numbers = (name.split("%")[0] + str(n) for n in range(64))
            free = (n for n in numbers if not element.get_static_pad(n))
            pad = next(filter(None, map(element.request_pad_simple, free)), None)
        if not pad:
            raise RuntimeError(f"{element.get_name()} gives no {name}")
        return pad
)py";

const char* const kLate = R"py(
    def _link_when_it_comes(self, source, template, number, target, target_pad, settings={}):
        """For a pad that is made only when the data is seen: the number-th of its template."""
        seen, end = [], self._pad(self.element(target), target_pad)

        def added(element, pad):
            made_from = pad.get_pad_template()
            if made_from and made_from.name_template != template:
                return
            if not made_from and not pad.get_name().startswith(template.split("%")[0]):
                return
            seen.append(pad)
            if len(seen) == number + 1:
                pad.link(end)

        for setting, value in settings.items():
            _write(end, setting, value)
        self.element(source).connect("pad-added", added)
)py";

const char* const kListening = R"py(
    def _listen(self):
        bus = self.pipeline.get_bus()
        while not self._ended.is_set():
            message = bus.timed_pop(100 * Gst.MSECOND)
            if message:
                self._hear(message)

    def _hear(self, message):
        if message.type == Gst.MessageType.ERROR:
            self._error = f"{message.src.get_name()}: {message.parse_error()[0].message}"
            self._ended.set()
        elif message.type == Gst.MessageType.EOS:
            self._ended.set()
        elif message.type == Gst.MessageType.ELEMENT and message.get_structure():
            said = message.get_structure()
            calls = self._calls.get(said.get_name(), [])
            if calls:
                names = [said.nth_field_name(i) for i in range(said.n_fields())]
                fields = {name: said.get_value(name) for name in names}
                for call in calls:
                    try:
                        call(fields)
                    except Exception:  # yours; the next message must still be heard
                        traceback.print_exc()
)py";

std::string BesideText(const Outline& o) {
  return Filled(
      Filled(kBeside, "@WHERE@",
             o.elsewhere.empty()
                 ? "it lies beside this one"
                 : "beside this one, or where the pipeline was drawn"),
      "@ELSEWHERE@", o.elsewhere.empty() ? "" : " " + Quoted(o.elsewhere));
}

}  // namespace

std::vector<CodeFile> PythonOf(const Outline& o) {
  bool late = false, takes = false;
  for (const Joint& j : o.joints) late = late || j.late >= 0;
  for (const Picture& p : o.pictures) takes = takes || p.is_src;

  std::string t =
      "\"\"\"A GStreamer pipeline as a Python class. GstPipeStudio wrote it; "
      "it "
      "is yours to change.\n\n    from " +
      o.name + " import " + o.class_name +
      "\n\n    pipeline = " + o.class_name +
      "()\n    pipeline.start()\n    pipeline.wait()\n\n"
      "It needs GStreamer and its Python bindings" +
      (o.nvidia ? ", and NVIDIA DeepStream" : "") +
      ":\n"
      "    sudo apt install python3-gi gir1.2-gst-plugins-base-1.0\n\"\"\"\n";
  const FoundText found = o.finding ? FoundInPython(*o.finding) : FoundText{};
  if (o.finding) t += "import collections\nimport ctypes\n";
  const bool finds_door = o.cameras && o.cameras->door == engine::kFreeDoor;
  if (o.cameras) t += "import json\n";
  if (o.own_elements || o.files || o.finding) t += "import os\n";
  if (finds_door) t += "import socket\n";
  t += "import threading\n";
  if (o.cameras) t += "import time\n";
  t += "import traceback\n";
  if (o.cameras) t += "import urllib.request\n";
  t += "\nimport gi\n\ngi.require_version(\"Gst\", \"1.0\")\n"
       "from gi.repository import GObject, Gst  # noqa: E402\n\n"
       "Gst.init(None)\n";
  if (o.own_elements) {
    t += "# Your own elements lie beside this file.\n"
         "Gst.Registry.get().scan_path(\n"
         "    os.path.join(os.path.dirname(os.path.abspath(__file__)), "
         "\"plugins\")\n)\n";
  }
  t += found.before;
  if (takes) t += Filled(kPicture, "@FOUND@", found.on_picture);
  t += "\n\nclass " + o.class_name +
       ":\n    def __init__(self):\n        self.pipeline = "
       "Gst.Pipeline.new(" +
       Quoted(o.name) +
       ")\n        self._calls = {}\n        self._error, self._told = None, "
       "False\n"
       "        self._ended = threading.Event()\n\n";
  for (const Piece& p : o.pieces) t += AddLine(p);
  t += "\n";
  for (const Joint& j : o.joints) t += LinkLine(j);
  if (o.cameras) t += kCountCameras;
  t += "\n";
  if (!o.settings.empty()) {
    t += "    # ---- settings\n\n";
    for (const Setting& s : o.settings) t += SettingText(s) + "\n";
  }
  if (o.cameras) {
    t += "    # ---- cameras\n\n" +
         Filled(Filled(kCameras + std::string(finds_door ? kFindDoor : ""),
                       "@ROOM@", RoomText(*o.cameras)),
                "@CAMERAS@", Quoted(o.cameras->element)) +
         "\n";
  }
  if (o.finding) {
    t += "    # ---- what the models found\n\n" + found.member + "\n";
  }
  if (!o.commands.empty()) {
    t += "    # ---- commands\n\n";
    for (const Command& c : o.commands) t += CommandText(c) + "\n";
  }
  if (!o.events.empty() || !o.messages.empty()) {
    t += "    # ---- events\n\n";
    for (const Message& m : o.messages) t += MessageText(m) + "\n";
    for (const Event& e : o.events) t += EventText(e) + "\n";
  }
  if (!o.pictures.empty()) {
    t += "    # ---- pictures\n\n";
    for (const Picture& p : o.pictures) t += PictureText(p) + "\n";
  }
  t +=
      Filled(Filled(Filled(kFace, "@GO@",
                           o.cameras ? "        self._let_cameras_go()\n" : ""),
                    "@DOOR@", finds_door ? "        self._find_door()\n" : ""),
             "@CLOSE@",
             takes ? "_close" : "lambda sink: sink.set_state(Gst.State.NULL)") +
      "\n" + kMachinery + (late ? kLate : "") + (takes ? kRead : "") +
      kListening + kWrite + (takes ? kClose : "") +
      (o.files ? BesideText(o) : "") + found.reader;
  t += "\n\nif __name__ == \"__main__\":\n    pipeline = " + o.class_name +
       "()\n    pipeline.start()\n    try:\n        pipeline.wait()\n"
       "    except KeyboardInterrupt:\n        pass\n    finally:\n"
       "        pipeline.stop()\n";
  return {{o.name + ".py", t, false}};
}

}  // namespace gps::ship
