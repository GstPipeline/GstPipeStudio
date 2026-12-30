// found.cc – see found.h.
// SPDX-License-Identifier: MIT
#include "ship/native/found.h"

#include <cstddef>
#include <string>
#include <vector>

namespace gps::ship {
namespace {

const char* const kPythonAround = R"py(
FoundPicture = collections.namedtuple(
    "FoundPicture", "camera time width height objects"
)
# id: the same from picture to picture, -1 when nothing follows it. confidence: 0
# to 1, negative when it is not said. details: what further models say of it.
FoundObject = collections.namedtuple(
    "FoundObject", "label id confidence left top width height class_id details"
)
)py";

const char* const kPythonMember =
    R"py(    # Calls call(picture) for each picture of each camera, also when nothing is on it:
    #   for thing in picture.objects:
    #       print(picture.camera, thing.label, thing.id, thing.left, thing.top)
    # The places are in pixels of picture.width x picture.height. It is called on the
    # pipeline's own thread: the stream waits until it returns.
    # @AFTER@
    def @NAME@(self, call, *after):
        def seen(pad, info):
            try:
                for picture in _found_in(info.get_buffer()):
                    call(picture)
            except Exception:
                traceback.print_exc()  # a mistake in yours; the stream goes on
            return Gst.PadProbeReturn.OK
        for name in after or @ELEMENTS@:
            pad = self.element(name).get_static_pad("src")
            if pad is None:
                raise RuntimeError(f"{name} has no output named src")
            pad.add_probe(Gst.PadProbeType.BUFFER, seen)
)py";

const char* const kPythonReader = R"py(

# ---- what DeepStream wrote on a picture, read where its own functions say it is


def _shape(*fields):
    return type("Shape", (ctypes.Structure,), {"_fields_": fields})


_POINTER, _INT, _FLOAT = ctypes.c_void_p, ctypes.c_int32, ctypes.c_float
_BASE = ("base", _POINTER * 5)  # NvDsBaseMeta
_List = _shape(("data", _POINTER), ("next", _POINTER))  # GList
_Pool = _shape(("type", _INT), ("room", _INT), ("size", _INT))
_Batch = _shape(
    _BASE, ("room", _INT), ("filled", _INT), ("frame_pool", _POINTER),
    ("object_pool", ctypes.POINTER(_Pool)), ("pools", _POINTER * 4),
    ("frames", _POINTER),
)
_Frame = _shape(
    _BASE, ("pad", _INT), ("place", _INT), ("number", _INT), ("time", ctypes.c_uint64),
    ("clock", ctypes.c_uint64), ("camera", _INT), ("surfaces", _INT),
    ("own_size", _INT * 2), ("more", _INT * 4), ("objects", _POINTER),
    ("lists", _POINTER * 2), ("yours", ctypes.c_int64 * 4), ("size", _INT * 2),
)
_Object = _shape(
    _BASE, ("parent", _POINTER), ("model", _INT), ("class_id", _INT),
    ("id", ctypes.c_int64), ("boxes", _FLOAT * 8), ("confidence", _FLOAT),
    ("tracked", _FLOAT), ("box", _FLOAT * 4),
)
_Classes = _shape(_BASE, ("count", _INT), ("model", _INT), ("labels", _POINTER))
_LABEL = 44  # where the words begin in one of those labels
# Where an object's own label and its classes are, by the size of an object.
_PLACES = {544: (336, 464), 552: (344, 472)}
_library = {}


def _nvidia(name, returns=None):
    if name not in _library:
        home = "libnvds_meta.so" if name.endswith("lock") else "libnvdsgst_meta.so"
        found = getattr(ctypes.CDLL(home), name)
        found.argtypes, found.restype = [_POINTER], returns
        _library[name] = found
    return _library[name]


def _each(address):
    while address:
        item = _List.from_address(address)
        yield item.data
        address = item.next


def _text(address):
    return ctypes.string_at(address).decode(errors="replace")


def _found_in(buffer):
    batch_at = _nvidia("gst_buffer_get_nvds_batch_meta", _POINTER)(hash(buffer))
    if not batch_at:
        return []
    batch, pictures = _Batch.from_address(batch_at), []
    size = batch.object_pool.contents.size
    if size not in _PLACES:
        raise RuntimeError(f"this DeepStream is unknown: its objects have {size} bytes")
    label_at, classes_at = _PLACES[size]
    _nvidia("nvds_acquire_meta_lock")(batch_at)
    try:
        for frame_at in _each(batch.frames):
            frame, objects = _Frame.from_address(frame_at), []
            for at in _each(frame.objects):
                one = _Object.from_address(at)
                details = [
                    _text(label + _LABEL)
                    for classes in _each(_POINTER.from_address(at + classes_at).value)
                    for label in _each(_Classes.from_address(classes).labels)
                ]
                objects.append(FoundObject(
                    _text(at + label_at) or str(one.class_id), one.id, one.confidence,
                    *(round(side) for side in one.box), one.class_id, details,
                ))
            width, height = frame.size if frame.size[0] else frame.own_size
            pictures.append(
                FoundPicture(frame.camera, frame.time / 1e9, width, height, objects)
            )
    finally:
        _nvidia("nvds_release_meta_lock")(batch_at)
    return pictures
)py";

const char* const kCppAround = R"cpp(
#if __has_include(<gstnvdsmeta.h>)
#include <gstnvdsmeta.h>  // DeepStream's own; CMakeLists.txt says where it is
#endif
)cpp";

const char* const kCppMember = R"cpp(  struct FoundObject {
    std::string label;    // "person"
    gint64 id;            // the same from picture to picture; -1: nothing follows it
    double confidence;    // 0 to 1; negative: not said
    int left, top, width, height;
    int class_id;
    std::vector<std::string> details;  // what further models say of it
  };
  struct FoundPicture {
    unsigned camera;
    double time;          // seconds of the stream
    unsigned width, height;  // the places are in pixels of this
    std::vector<FoundObject> objects;
  };
  using FoundCall = std::function<void(const FoundPicture&)>;

  // Calls call(picture) for each picture of each camera, also when nothing is on
  // it, on the pipeline's own thread: the stream waits until it returns. What it
  // throws, wait() throws on. Ask for it before start().
  // @AFTER@
  void @NAME@(FoundCall call, const std::vector<std::string>& after = {@ELEMENTS@}) {
#ifdef NVDS_META_STRING
    found_calls_.push_back({this, std::move(call)});
    for (const std::string& name : after) {
      GstPad* pad = gst_element_get_static_pad(element(name), "src");
      if (!pad) throw std::runtime_error(name + " has no output named src");
      gst_pad_add_probe(pad, GST_PAD_PROBE_TYPE_BUFFER, seen, &found_calls_.back(),
                        nullptr);
      gst_object_unref(pad);
    }
#else
    throw std::logic_error("compiled without DeepStream's gstnvdsmeta.h: a new "
                           "CMakeLists.txt says where it is");
#endif
  }
)cpp";

const char* const kCppReader = R"cpp(
  // ---- what DeepStream wrote on a picture

  struct Finder {
    @CLASS@* owner;
    FoundCall call;
  };
  std::list<Finder> found_calls_;

#ifdef NVDS_META_STRING
  static GstPadProbeReturn seen(GstPad*, GstPadProbeInfo* info, gpointer data) {
    Finder& finder = *static_cast<Finder*>(data);
    try {
      for (const FoundPicture& p : found_in(GST_PAD_PROBE_INFO_BUFFER(info))) {
        finder.call(p);
      }
    } catch (const std::exception& problem) {
      finder.owner->end(std::string("@NAME@: ") + problem.what());
    } catch (...) {
      finder.owner->end("@NAME@: your function threw something");
    }
    return GST_PAD_PROBE_OK;
  }

  static std::vector<FoundPicture> found_in(GstBuffer* buffer) {
    std::vector<FoundPicture> pictures;
    NvDsBatchMeta* batch = gst_buffer_get_nvds_batch_meta(buffer);
    if (!batch) return pictures;
    nvds_acquire_meta_lock(batch);
    for (GList* f = batch->frame_meta_list; f; f = f->next) {
      const auto& frame = *static_cast<NvDsFrameMeta*>(f->data);
      const bool scaled = frame.pipeline_width > 0;
      pictures.push_back({frame.source_id, frame.buf_pts / 1e9,
                          scaled ? frame.pipeline_width : frame.source_frame_width,
                          scaled ? frame.pipeline_height : frame.source_frame_height,
                          {}});
      for (GList* o = frame.obj_meta_list; o; o = o->next) {
        const auto& one = *static_cast<NvDsObjectMeta*>(o->data);
        const NvOSD_RectParams& box = one.rect_params;
        const auto whole = [](float side) { return static_cast<int>(std::lround(side)); };
        std::vector<std::string> details;
        for (GList* c = one.classifier_meta_list; c; c = c->next) {
          for (GList* l = static_cast<NvDsClassifierMeta*>(c->data)->label_info_list; l;
               l = l->next) {
            details.push_back(static_cast<NvDsLabelInfo*>(l->data)->result_label);
          }
        }
        pictures.back().objects.push_back(
            {one.obj_label[0] ? one.obj_label : std::to_string(one.class_id),
             static_cast<gint64>(one.object_id), one.confidence, whole(box.left),
             whole(box.top), whole(box.width), whole(box.height), one.class_id,
             std::move(details)});
      }
    }
    nvds_release_meta_lock(batch);
    return pictures;
  }
#endif
)cpp";

const char* const kCMake = R"cmake(
# What the models find is read with DeepStream's own headers.
set(DEEPSTREAM /opt/nvidia/deepstream/deepstream CACHE PATH "Where DeepStream is")
if(EXISTS "${DEEPSTREAM}/sources/includes/gstnvdsmeta.h")
  pkg_check_modules(GSTREAMER_VIDEO REQUIRED IMPORTED_TARGET gstreamer-video-1.0)
  target_include_directories(@PROGRAM@ SYSTEM PRIVATE "${DEEPSTREAM}/sources/includes")
  target_link_libraries(@PROGRAM@ PRIVATE PkgConfig::GSTREAMER_VIDEO
    "${DEEPSTREAM}/lib/libnvdsgst_meta.so" "${DEEPSTREAM}/lib/libnvds_meta.so")
endif()
)cmake";

std::string Replaced(std::string text, const std::string& from,
                     const std::string& to) {
  for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos;
       at += to.size()) {
    text.replace(at, from.size(), to);
  }
  return text;
}

// Names of elements: nothing in them needs an escape.
std::string Listed(const std::vector<std::string>& elements) {
  std::string all;
  for (const std::string& e : elements) {
    all += (all.empty() ? "\"" : ", \"") + e + "\"";
  }
  return all;
}

std::string Filled(const char* text, const Finding& finding,
                   const std::string& elements) {
  std::string where;
  for (const std::string& e : finding.elements) {
    where += (where.empty() ? "" : " and ") + e;
  }
  const std::string after = "It hears what comes out of " + where +
                            "; name another element to hear it there.";
  return Replaced(
      Replaced(Replaced(text, "@AFTER@", after), "@NAME@", finding.name),
      "@ELEMENTS@", elements);
}

}  // namespace

FoundText FoundInPython(const Finding& finding) {
  return {kPythonAround,
          Filled(kPythonMember, finding, "[" + Listed(finding.elements) + "]"),
          kPythonReader};
}

FoundText FoundInCpp(const Finding& finding, const std::string& class_name) {
  return {kCppAround, Filled(kCppMember, finding, Listed(finding.elements)),
          Replaced(Filled(kCppReader, finding, ""), "@CLASS@", class_name)};
}

std::string FoundInCMake(const std::string& program) {
  return Replaced(kCMake, "@PROGRAM@", program);
}

}  // namespace gps::ship
