// cpp.cc – the class in C++; see outline.h.
// SPDX-License-Identifier: MIT
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "cppliteral/cppliteral.h"
#include "engine/deepstream/deepstream.h"
#include "model/change/change.h"
#include "ship/native/blanks.h"
#include "ship/native/found.h"
#include "ship/native/native.h"
#include "ship/native/outline.h"

namespace gps::ship {
namespace {

// How g_object_set() takes a value, "": as text, through GStreamer's reader.
std::string Literal(const Value& v) {
  if (v.is_beside) return "beside(" + CppLiteral(v.text) + ").c_str()";
  if (v.kind == "string") return CppLiteral(v.text);
  if (v.kind == "boolean" && (v.text == "true" || v.text == "false")) {
    return v.text == "true" ? "TRUE" : "FALSE";
  }
  if (!IsNumber(v)) return "";
  if (v.kind == "int64") return "G_GINT64_CONSTANT(" + v.text + ")";
  if (v.kind == "uint64") return "G_GUINT64_CONSTANT(" + v.text + ")";
  if (v.kind == "uint") return v.text + "u";
  if ((v.kind == "float" || v.kind == "double") &&
      v.text.find('.') == std::string::npos) {
    return v.text + ".0";
  }
  return v.text;
}

std::string SetLines(const std::vector<Value>& values,
                     const std::string& object, const std::string& indent) {
  std::string plain, read;
  for (const Value& v : values) {
    const std::string literal = Literal(v);
    if (literal.empty()) {
      read += indent + "gst_util_set_object_arg(G_OBJECT(" + object + "), " +
              CppLiteral(v.name) + ", " + CppLiteral(v.text) + ");\n";
    } else {
      plain += CppLiteral(v.name) + ", " + literal + ", ";
    }
  }
  if (!plain.empty()) {
    plain = indent + "g_object_set(" + object + ", " + plain + "nullptr);\n";
  }
  return plain + read;
}

struct Type {
  const char *takes, *holds;  // as a parameter, as a variable
};
Type TypeOf(const std::string& kind) {
  if (kind == "boolean") return {"bool", "gboolean"};
  if (kind == "int") return {"int", "gint"};
  if (kind == "uint") return {"unsigned", "guint"};
  if (kind == "int64") return {"gint64", "gint64"};
  if (kind == "uint64") return {"guint64", "guint64"};
  if (kind == "float") return {"double", "gfloat"};
  if (kind == "double") return {"double", "gdouble"};
  return {"const std::string&", ""};
}

std::string SettingText(const Setting& s) {
  const Type type = TypeOf(s.kind);
  const std::string where =
      "element(" + CppLiteral(s.element) + "), " + CppLiteral(s.property);
  std::string text = "  // " + s.words + "\n";
  if (!s.range.empty()) text += "  // " + s.range + "\n";
  text += "  // " + std::string(model::Say(s.change)) + "\n";
  std::string guard;
  if (s.change == model::Change::kBeforeStart ||
      s.change == model::Change::kWhilePaused) {
    guard =
        "    if (playing()) {\n      throw std::logic_error(" +
        CppLiteral(s.name + " takes a new value only when it does not play") +
        ");\n    }\n";
  }
  if (*type.holds) {
    const std::string value =
        s.kind == "boolean" ? "value ? TRUE : FALSE" : "value";
    return text + "  void set_" + s.name + "(" + type.takes + " value) {\n" +
           guard + "    g_object_set(" + where + ", " + value +
           ", nullptr);\n  }\n  " + type.takes + " " + s.name +
           "() const {\n    " + type.holds + " value{};\n    g_object_get(" +
           where + ", &value, nullptr);\n    return value;\n  }\n";
  }
  return text + "  void set_" + s.name + "(const std::string& value) {\n" +
         guard + "    " +
         (s.kind == "string"
              ? "g_object_set(" + where + ", value.c_str(), nullptr);"
              : "gst_util_set_object_arg(G_OBJECT(element(" +
                    CppLiteral(s.element) + ")), " + CppLiteral(s.property) +
                    ", value.c_str());") +
         "\n  }\n";
}

std::string CTypeOf(const std::string& type) {
  static const std::map<std::string, std::string> kKnown{
      {"gboolean", "gboolean"},    {"gint", "gint"},
      {"guint", "guint"},          {"gint64", "gint64"},
      {"guint64", "guint64"},      {"gfloat", "gdouble"},
      {"gdouble", "gdouble"},      {"gchararray", "const gchar*"},
      {"GstCaps", "GstCaps*"},     {"GstBuffer", "GstBuffer*"},
      {"GstSample", "GstSample*"}, {"GstStructure", "GstStructure*"}};
  const auto it = kKnown.find(type);
  return it == kKnown.end() ? "gpointer" : it->second;
}

std::string CommandText(const Command& c) {
  std::string takes, gives;
  for (std::size_t i = 0; i < c.params.size(); ++i) {
    const std::string name =
        "value" + (c.params.size() > 1 ? std::to_string(i + 1) : "");
    takes += (takes.empty() ? "" : ", ") + CTypeOf(c.params[i]) + " " + name;
    gives += ", " + name;
  }
  std::string returned = c.returns.empty() ? "void" : CTypeOf(c.returns);
  if (returned == "const gchar*") returned = "gchar*";
  if (c.returns == "gfloat") returned = "gfloat";
  if (c.returns.starts_with("Gst") && returned == "gpointer") {
    returned = "gint64";  // an enumeration; wide enough for an object too
  }
  std::string text = "  // Asks " + c.element + " (" + c.factory + ") for \"" +
                     c.signal + "\".\n  " + returned + " " + c.name + "(" +
                     takes + ") {\n";
  if (!c.returns.empty()) text += "    " + returned + " answer{};\n";
  text += "    g_signal_emit_by_name(element(" + CppLiteral(c.element) + "), " +
          CppLiteral(c.signal) + gives +
          (c.returns.empty() ? "" : ", &answer") + ");\n";
  if (!c.returns.empty()) text += "    return answer;\n";
  return text + "  }\n";
}

std::string MessageText(const Message& m) {
  return "  // Each time " + m.element + " (" + m.factory + ") posts \"" +
         m.message + "\", with " +
         (m.fields.empty() ? "nothing more" : Joined(m.fields)) +
         ". Called on the class's own\n  // thread.\n  void " + m.name +
         "(std::function<void(const GstStructure*)> call) {\n    "
         "on_message(" +
         CppLiteral(m.message) + ", std::move(call));\n  }\n";
}

std::string EventText(const Event& e) {
  std::string takes = "GstElement* element";
  for (std::size_t i = 0; i < e.params.size(); ++i) {
    takes += ", " + CTypeOf(e.params[i]) + " value" +
             (e.params.size() > 1 ? std::to_string(i + 1) : "");
  }
  const std::string returned =
      e.returns.empty()
          ? "void"
          : (e.returns == "gchararray" ? "gchar*" : CTypeOf(e.returns));
  return "  // When " + e.element + " (" + e.factory + ") tells of \"" +
         e.signal + "\", on its own thread, it calls:\n  // " + returned +
         " call(" + takes + ", gpointer data)\n  void " + e.name +
         "(GCallback call, gpointer data = nullptr) {\n    "
         "g_signal_connect(element(" +
         CppLiteral(e.element) + "), " + CppLiteral(e.signal) +
         ", call, data);\n  }\n";
}

std::string PictureText(const Picture& p) {
  if (p.is_src) {
    return "  // Waits for the next one. Nothing: the end has come, or so many "
           "seconds passed.\n  std::optional<Picture> read_" +
           p.name + "(double seconds = -1) {\n    return read(" +
           CppLiteral(p.element) + ", seconds);\n  }\n";
  }
  return "  // Gives it a copy of the bytes. The first time caps says what "
         "they "
         "are:\n"
         "  // \"video/"
         "x-raw,format=BGR,width=640,height=480,framerate=30/1\".\n"
         "  void push_" +
         p.name +
         "(const void* data, std::size_t size, const std::string& caps = \"\") "
         "{\n"
         "    GstElement* source = element(" +
         CppLiteral(p.element) +
         ");\n"
         "    if (!caps.empty()) {\n"
         "      gst_util_set_object_arg(G_OBJECT(source), \"caps\", "
         "caps.c_str());\n    }\n"
         "    GstBuffer* buffer = gst_buffer_new_allocate(nullptr, size, "
         "nullptr);\n"
         "    gst_buffer_fill(buffer, 0, data, size);\n"
         "    GstFlowReturn flow = GST_FLOW_OK;\n"
         "    g_signal_emit_by_name(source, \"push-buffer\", buffer, &flow);\n"
         "    gst_buffer_unref(buffer);\n  }\n"
         "  void end_" +
         p.name +
         "() {\n    GstFlowReturn flow = GST_FLOW_OK;\n"
         "    g_signal_emit_by_name(element(" +
         CppLiteral(p.element) + "), \"end-of-stream\", &flow);\n  }\n";
}

const char* const kPicture =
    R"cpp(  // A picture of the stream. It is your own copy: keep it as long as you like.
  // BGR for OpenCV: cv::Mat(p.height, p.width, CV_8UC3, p.data.data(), p.stride)
  struct Picture {
    std::vector<unsigned char> data;
    std::string format;       // "BGR"
    int width = 0, height = 0;
    std::size_t stride = 0;   // bytes from one row to the next
    double time = -1;         // seconds of the stream; -1: it has none
@OBJECTS@  };
)cpp";

const char* const kObjects =
    R"cpp(    // What the models found on it, in its own pixels; empty before them.
    std::vector<FoundObject> objects;
)cpp";

const char* const kRead = R"cpp(
  std::optional<Picture> read(const char* name, double seconds) {
    GstSample* sample = nullptr;
    if (seconds < 0) {
      g_signal_emit_by_name(element(name), "pull-sample", &sample);
    } else {
      g_signal_emit_by_name(element(name), "try-pull-sample",
                            static_cast<guint64>(seconds * GST_SECOND), &sample);
    }
    if (!sample) return std::nullopt;
    const std::unique_ptr<GstSample, void (*)(GstSample*)> held(sample, gst_sample_unref);
    GstBuffer* buffer = gst_sample_get_buffer(sample);
    GstCaps* caps = gst_sample_get_caps(sample);
    if (!gst_caps_features_contains(gst_caps_get_features(caps, 0),
                                    GST_CAPS_FEATURE_MEMORY_SYSTEM_MEMORY)) {
      throw std::runtime_error(
          "these pictures stay on the graphics card: put nvvideoconvert and "
          "video/x-raw,format=BGR before this end of the pipeline");
    }
    Picture picture;
    picture.data.resize(gst_buffer_get_size(buffer));
    gst_buffer_extract(buffer, 0, picture.data.data(), picture.data.size());
    const GstStructure* kind = gst_caps_get_structure(caps, 0);
    if (const char* format = gst_structure_get_string(kind, "format")) {
      picture.format = format;
    }
    gst_structure_get_int(kind, "width", &picture.width);
    gst_structure_get_int(kind, "height", &picture.height);
    if (picture.height > 0) picture.stride = picture.data.size() / picture.height;
    if (GST_BUFFER_PTS_IS_VALID(buffer)) picture.time = GST_BUFFER_PTS(buffer) / 1e9;
@FOUND@    return picture;
  }
)cpp";

const char* const kLetGo = R"cpp(          if (std::string("appsink") ==
              GST_OBJECT_NAME(gst_element_get_factory(sink))) {
            // It lets the last picture it gave go only when it begins anew.
            gst_element_set_state(sink, GST_STATE_READY);
            gst_element_set_state(sink, GST_STATE_NULL);
          }
)cpp";

const char* const kCameras =
    R"cpp(  // A camera joins while it plays: add_camera("door", "rtsp://...").
  // @ROOM@
  void add_camera(const std::string& name, const std::string& address) {
    camera("add", name, address);
  }
  void remove_camera(const std::string& name, const std::string& address) {
    camera("remove", name, address);
  }
)cpp";

const char* const kCameraMachinery = R"cpp(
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

const char* const kFindDoor = R"cpp(
  // A port nobody has: where another program has it, DeepStream ends this one.
  void find_door() {
    GSocketListener* free = g_socket_listener_new();
    const guint16 port = g_socket_listener_add_any_inet_port(free, nullptr, nullptr);
    g_object_unref(free);
    const std::string door = "127.0.0.1:" + std::to_string(port);
    g_object_set(element(@CAMERAS@), "port", door.c_str(), nullptr);
  }
)cpp";

const char* const kCountCameras = R"cpp(
    // DeepStream's own messages: what is said of each camera that comes and goes.
    on_message("stream-add", [this](const GstStructure*) { ++cameras_; });
    on_message("stream-remove", [this](const GstStructure*) { --cameras_; });
)cpp";

const char* const kBeside = R"cpp(
  // The pipeline's own file: @WHERE@.
  static std::string beside(const std::string& name) {
    const std::string me = __FILE__;
    const std::string here = me.substr(0, me.find_last_of('/') + 1) + ".";
    const std::vector<std::string> folders{here@ELSEWHERE@};
    for (const std::string& folder : folders) {
      const std::string path = folder + "/" + name;
      if (g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) return path;
    }
    return name;
  }
)cpp";

const char* const kFace = R"cpp(  // ---- playing

  // Throws when an element cannot start.
  void start() {
@DOOR@    {
      const std::lock_guard<std::mutex> lock(mutex_);
      ended_ = told_ = false;
      error_.clear();
    }
    if (listener_.joinable()) listener_.join();
    if (gst_element_set_state(pipeline_.get(), GST_STATE_PLAYING) ==
        GST_STATE_CHANGE_FAILURE) {
      GstBus* bus = gst_element_get_bus(pipeline_.get());
      if (GstMessage* m = gst_bus_pop_filtered(bus, GST_MESSAGE_ERROR)) hear(m);
      gst_object_unref(bus);
      gst_element_set_state(pipeline_.get(), GST_STATE_NULL);
      throw std::runtime_error(error_.empty() ? "it cannot start" : error_);
    }
    listener_ = std::thread([this] { listen(); });
  }

  // Until the end. An error on the way is thrown.
  void wait() {
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait(lock, [this] { return ended_; });
    if (error_.empty()) return;
    told_ = true;
    throw std::runtime_error(error_);
  }

  // Files that are being written are finished first. An error that wait() has not
  // thrown is thrown here: a file may be broken then.
  void stop() {
    if (playing()) {
      gst_element_send_event(pipeline_.get(), gst_event_new_eos());
      std::unique_lock<std::mutex> lock(mutex_);
      changed_.wait_for(lock, std::chrono::seconds(5), [this] { return ended_; });
    }
    end();
    if (listener_.joinable()) listener_.join();
@GO@    close();
    if (error_.empty() || told_) return;
    told_ = true;
    throw std::runtime_error(error_);
  }

  bool playing() const {
    GstState state = GST_STATE_NULL;
    gst_element_get_state(pipeline_.get(), &state, nullptr, 0);
    return state == GST_STATE_PLAYING;
  }

  // The GStreamer element itself: every setting and signal it has.
  GstElement* element(const std::string& name) const {
    return elements_.at(name);
  }

  // Calls call(fields) each time an element posts a message of that name, on the
  // class's own thread. Ask for it before start().
  void on_message(const std::string& name,
                  std::function<void(const GstStructure*)> call) {
    calls_.emplace(name, std::move(call));
  }

 private:
  // ---- how it is built

  GstElement* add(const char* factory, const char* name) {
    GstElement* made = gst_element_factory_make(factory, name);
    if (!made) {
      throw std::runtime_error(std::string("GStreamer has no element ") + factory +
                               " on this computer");
    }
    gst_bin_add(GST_BIN(pipeline_.get()), made);
    elements_[name] = made;
    return made;
  }

  static GstPad* pad(GstElement* of, const char* name) {
    GstPad* found = gst_element_get_static_pad(of, name);
    if (!found) found = gst_element_request_pad_simple(of, name);
    const std::string text = name;
    const std::size_t slot = text.find('%');
    if (slot == std::string::npos) return found;
    // It wants a number of its own: the next free one.
    for (int n = 0; !found && n < 64; ++n) {
      const std::string numbered = text.substr(0, slot) + std::to_string(n);
      GstPad* taken = gst_element_get_static_pad(of, numbered.c_str());
      if (taken) {
        gst_object_unref(taken);
      } else {
        found = gst_element_request_pad_simple(of, numbered.c_str());
      }
    }
    return found;
  }

  static void link(GstElement* source, const char* source_pad, GstElement* target,
                   const char* target_pad) {
    GstPad* start = pad(source, source_pad);
    GstPad* end = pad(target, target_pad);
    const bool fits = start && end && gst_pad_link(start, end) == GST_PAD_LINK_OK;
    if (start) gst_object_unref(start);
    if (end) gst_object_unref(end);
    if (!fits) {
      throw std::runtime_error(std::string(GST_OBJECT_NAME(source)) + " and " +
                               GST_OBJECT_NAME(target) + " do not fit together");
    }
  }
)cpp";

const char* const kLate = R"cpp(
  // For a pad that is made only when the data is seen: the number-th of its
  // template.
  struct Later {
    std::string pad_template;
    int number;
    GstPad* target;
    int seen;
  };
  void link_when_it_comes(GstElement* source, const char* pad_template,
                          int number, GstElement* target,
                          const char* target_pad) {
    GstPad* end = pad(target, target_pad);
    later_.push_back({pad_template, number, end, 0});
    gst_object_unref(end);  // its element keeps it
    g_signal_connect(source, "pad-added", G_CALLBACK(&@CLASS@::added),
                     &later_.back());
  }
  static void added(GstElement*, GstPad* pad, Later* later) {
    GstPadTemplate* from = gst_pad_get_pad_template(pad);
    const std::string wanted = later->pad_template;
    const bool ours =
        from ? wanted == GST_PAD_TEMPLATE_NAME_TEMPLATE(from)
             : std::string(GST_PAD_NAME(pad)).rfind(
                   wanted.substr(0, wanted.find('%')), 0) == 0;
    if (from) gst_object_unref(from);
    if (ours && later->seen++ == later->number) gst_pad_link(pad, later->target);
  }
)cpp";

const char* const kListening = R"cpp(
  void listen() {
    GstBus* bus = gst_element_get_bus(pipeline_.get());
    while (!has_ended()) {
      if (GstMessage* m = gst_bus_timed_pop(bus, 100 * GST_MSECOND)) hear(m);
    }
    gst_object_unref(bus);
  }

  void hear(GstMessage* message) {
    if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
      GError* why = nullptr;
      gst_message_parse_error(message, &why, nullptr);
      end(std::string(GST_OBJECT_NAME(GST_MESSAGE_SRC(message))) + ": " +
          why->message);
      g_error_free(why);
    } else if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS) {
      end();
    } else if (const GstStructure* said = gst_message_get_structure(message);
               said && GST_MESSAGE_TYPE(message) == GST_MESSAGE_ELEMENT) {
      const auto [first, last] = calls_.equal_range(gst_structure_get_name(said));
      for (auto it = first; it != last; ++it) it->second(said);
    }
    gst_message_unref(message);
  }

  bool has_ended() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return ended_;
  }
  // A window holds its last picture until it is closed, and nvtracker waits, as
  // it stops, for each picture it has seen: the sinks go first.
  void close() {
    GstIterator* sinks = gst_bin_iterate_sinks(GST_BIN(pipeline_.get()));
    gst_iterator_foreach(
        sinks,
        [](const GValue* item, gpointer) {
          GstElement* sink = GST_ELEMENT(g_value_get_object(item));
          gst_element_set_state(sink, GST_STATE_NULL);
@LET_GO@        },
        nullptr);
    gst_iterator_free(sinks);
    gst_element_set_state(pipeline_.get(), GST_STATE_NULL);
  }

  void end(const std::string& why = "") {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (error_.empty()) error_ = why;
    ended_ = true;
    changed_.notify_all();
  }

  struct Release {
    void operator()(GstElement* pipeline) const {
      gst_element_set_state(pipeline, GST_STATE_NULL);
      gst_object_unref(pipeline);
    }
  };
  std::map<std::string, GstElement*> elements_;  // the pipeline keeps them
  std::multimap<std::string, std::function<void(const GstStructure*)>> calls_;
  std::unique_ptr<GstElement, Release> pipeline_;
  std::thread listener_;
  std::mutex mutex_;
  std::condition_variable changed_;
  bool ended_ = true;
  bool told_ = false;  // the program has heard of the error
  std::string error_;
)cpp";

std::string BesideText(const Outline& o) {
  return Filled(
      Filled(kBeside, "@WHERE@",
             o.elsewhere.empty()
                 ? "it lies beside this one"
                 : "beside this one, or where the pipeline was drawn"),
      "@ELSEWHERE@",
      o.elsewhere.empty() ? ""
                          : ",\n                                     " +
                                CppLiteral(o.elsewhere));
}

std::string HeaderText(const Outline& o) {
  bool late = false, takes = false;
  for (const Joint& j : o.joints) late = late || j.late >= 0;
  for (const Picture& p : o.pictures) takes = takes || p.is_src;
  std::string t =
      "// A GStreamer pipeline as a C++ class. GstPipeStudio wrote it; it is "
      "yours to change.\n//\n//   " +
      o.class_name +
      " pipeline;\n//   pipeline.start();\n//   pipeline.wait();\n//\n"
      "// It needs GStreamer" +
      (o.nvidia ? ", and NVIDIA DeepStream" : "") +
      ":\n//   sudo apt install g++ cmake pkg-config libgstreamer1.0-dev" +
      (o.finding ? " libgstreamer-plugins-base1.0-dev" : "") +
      "\n#pragma once\n\n";
  const FoundText found =
      o.finding ? FoundInCpp(*o.finding, o.class_name) : FoundText{};
  const bool finds_door = o.cameras && o.cameras->door == engine::kFreeDoor;
  if (o.cameras) t += "#include <gio/gio.h>\n";
  t += "#include <gst/gst.h>\n" + found.before + "\n#include <chrono>\n";
  if (o.finding) t += "#include <cmath>\n";
  t += "#include <condition_variable>\n#include <cstddef>\n#include "
       "<functional>\n";
  if (late || o.finding) t += "#include <list>\n";
  t += "#include <map>\n#include <memory>\n#include <mutex>\n";
  if (takes) t += "#include <optional>\n";
  t += "#include <stdexcept>\n";
  t += "#include <string>\n#include <thread>\n#include "
       "<utility>\n" +
       std::string(o.finding || o.files || takes ? "#include <vector>\n" : "") +
       "\nclass " + o.class_name + " {\n public:\n  " + o.class_name +
       "() {\n    gst_init(nullptr, nullptr);\n";
  if (o.own_elements) {
    t += "    // Your own elements lie beside this file.\n"
         "    gst_registry_scan_path(gst_registry_get(), PLUGINS_FOLDER);\n";
  }
  t += "    pipeline_.reset(gst_pipeline_new(" + CppLiteral(o.name) + "));\n\n";
  for (const Piece& p : o.pieces) {
    t += "    GstElement* " + p.variable + " = add(" + CppLiteral(p.factory) +
         ", " + CppLiteral(p.name) + ");\n" +
         SetLines(p.settings, p.variable, "    ");
  }
  t += "\n";
  for (const Joint& j : o.joints) {
    std::string to_pad = CppLiteral(j.to_pad);
    if (!j.settings.empty()) {  // the pad must be there to be set
      const std::string& pad = j.pad_variable;
      t += "    GstPad* " + pad + " = pad(" + j.to_variable + ", " + to_pad +
           ");\n" + SetLines(j.settings, pad, "    ");
      to_pad = "GST_PAD_NAME(" + pad + ")";
    }
    t += j.late < 0
             ? "    link(" + j.from_variable + ", " + CppLiteral(j.from_pad)
             : "    link_when_it_comes(" + j.from_variable + ", " +
                   CppLiteral(j.from_pad) + ", " + std::to_string(j.late);
    t += ", " + j.to_variable + ", " + to_pad + ");\n";
    if (!j.settings.empty()) {
      t += "    gst_object_unref(" + j.pad_variable + ");\n";
    }
  }
  if (o.cameras) t += kCountCameras;
  t += "  }\n\n  ~" + o.class_name +
       "() {\n    end();\n    if (listener_.joinable()) listener_.join();\n" +
       (o.cameras ? "    let_cameras_go();\n" : "") + "    close();\n  }\n  " +
       o.class_name + "(const " + o.class_name + "&) = delete;\n  " +
       o.class_name + "& operator=(const " + o.class_name + "&) = delete;\n\n";
  if (!o.settings.empty()) {
    t += "  // ---- settings\n\n";
    for (const Setting& s : o.settings) t += SettingText(s) + "\n";
  }
  if (o.cameras) {
    t += "  // ---- cameras\n\n" +
         Filled(kCameras, "@ROOM@", RoomText(*o.cameras)) + "\n";
  }
  if (o.finding) {
    t += "  // ---- what the models found\n\n" + found.member + "\n";
  }
  if (!o.commands.empty()) {
    t += "  // ---- commands\n\n";
    for (const Command& c : o.commands) t += CommandText(c) + "\n";
  }
  if (!o.events.empty() || !o.messages.empty()) {
    t += "  // ---- events\n\n";
    for (const Message& m : o.messages) t += MessageText(m) + "\n";
    for (const Event& e : o.events) t += EventText(e) + "\n";
  }
  if (!o.pictures.empty()) {
    t += "  // ---- pictures\n\n";
    if (takes) {
      t += Filled(kPicture, "@OBJECTS@", o.finding ? kObjects : "") + "\n";
    }
    for (const Picture& p : o.pictures) t += PictureText(p) + "\n";
  }
  t += Filled(Filled(kFace, "@GO@", o.cameras ? "    let_cameras_go();\n" : ""),
              "@DOOR@", finds_door ? "    find_door();\n" : "");
  if (late) t += Filled(kLate, "@CLASS@", o.class_name);
  if (o.cameras) {
    t += Filled(kCameraMachinery + std::string(finds_door ? kFindDoor : ""),
                "@CAMERAS@", CppLiteral(o.cameras->element));
  }
  if (o.files) t += BesideText(o);
  t += found.reader;
  if (takes) t += Filled(kRead, "@FOUND@", found.on_picture);
  t += Filled(kListening, "@LET_GO@", takes ? kLetGo : "");
  if (late) t += "  std::list<Later> later_;\n";
  if (o.cameras) {
    t += "  int cameras_ = 0;  // on the listener's thread, then on stop()'s\n";
  }
  return t + "};\n";
}

std::string MainText(const Outline& o) {
  return "// Your program. GstPipeStudio wrote it once and leaves it alone.\n"
         "#include <exception>\n#include <iostream>\n\n#include \"" +
         o.name + ".hpp\"\n\nint main() {\n  try {\n    " + o.class_name +
         " pipeline;\n    pipeline.start();\n    pipeline.wait();\n"
         "    pipeline.stop();\n  } catch (const std::exception& problem) {\n"
         "    std::cerr << problem.what() << '\\n';\n    return 1;\n  }\n}\n";
}

std::string BuildText(const Outline& o) {
  return "# cmake -S . -B build && cmake --build build && ./build/" + o.name +
         "\ncmake_minimum_required(VERSION 3.13)\nproject(" + o.name +
         " LANGUAGES CXX)\nset(CMAKE_CXX_STANDARD "
         "17)\nset(CMAKE_CXX_STANDARD_REQUIRED ON)\nfind_package(PkgConfig "
         "REQUIRED)\nfind_package(Threads "
         "REQUIRED)\npkg_check_modules(GSTREAMER REQUIRED IMPORTED_TARGET "
         "gstreamer-1.0" +
         std::string(o.cameras ? " gio-2.0" : "") + ")\nadd_executable(" +
         o.name + " main.cpp)\ntarget_link_libraries(" + o.name +
         " PRIVATE PkgConfig::GSTREAMER Threads::Threads)\n" +
         (o.own_elements
              ? "target_compile_definitions(" + o.name +
                    " PRIVATE "
                    "PLUGINS_FOLDER=\"${CMAKE_CURRENT_SOURCE_DIR}/plugins\")\n"
              : "") +
         (o.finding ? FoundInCMake(o.name) : "");
}

}  // namespace

std::vector<CodeFile> CppOf(const Outline& o) {
  return {{o.name + ".hpp", HeaderText(o), false},
          {"main.cpp", MainText(o), true},
          {"CMakeLists.txt", BuildText(o), true}};
}

}  // namespace gps::ship
