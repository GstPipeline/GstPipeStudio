// marks.cc – see marks.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/marks.h"

#include <atomic>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <set>

#include <gst/gst.h>

namespace gps::gst {
namespace {

// Apart from stream time, and from other programs' reference timestamps.
constexpr const char* kMark = "timestamp/x-gps-request";

bool IsMark(const GstMeta* meta) {
  if (meta->info->api != GST_REFERENCE_TIMESTAMP_META_API_TYPE) return false;
  const auto* ref = reinterpret_cast<const GstReferenceTimestampMeta*>(meta);
  return gst_caps_is_fixed(ref->reference) &&
         gst_structure_has_name(gst_caps_get_structure(ref->reference, 0),
                                kMark);
}

}  // namespace

std::uint64_t MarkOf(GstBuffer* buffer) {
  gpointer state = nullptr;
  std::uint64_t mark = 0;
  while (const GstMeta* meta = gst_buffer_iterate_meta(buffer, &state)) {
    if (!IsMark(meta)) continue;
    const auto* ref = reinterpret_cast<const GstReferenceTimestampMeta*>(meta);
    if (mark || !ref->timestamp) return 0;
    mark = ref->timestamp;
  }
  return mark;
}

bool SetMark(GstBuffer* buffer, std::uint64_t mark) {
  gst_buffer_foreach_meta(
      buffer,
      [](GstBuffer*, GstMeta** meta, gpointer) -> gboolean {
        if (IsMark(*meta)) *meta = nullptr;  // it is taken off
        return TRUE;
      },
      nullptr);
  GstCaps* reference = gst_caps_new_empty_simple(kMark);
  const auto* set = gst_buffer_add_reference_timestamp_meta(
      buffer, reference, mark, GST_CLOCK_TIME_NONE);
  gst_caps_unref(reference);
  return set != nullptr;
}

struct Marks::Impl {
  struct Probe {
    Impl* owner;
    GstPad* pad;  // holds a reference
    gulong id = 0;
    bool raw = false;  // on the pad's own streaming thread only
  };
  std::atomic<std::uint64_t> last{0};
  std::mutex mutex;
  std::list<Probe> probes;  // a list: GStreamer keeps the addresses
  std::set<GstPad*> probed;

  static GstPadProbeReturn OnData(GstPad* pad, GstPadProbeInfo* info,
                                  gpointer data) {
    auto& p = *static_cast<Probe*>(data);
    if (GST_PAD_PROBE_INFO_TYPE(info) & GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM) {
      GstEvent* event = gst_pad_probe_info_get_event(info);
      if (GST_EVENT_TYPE(event) == GST_EVENT_CAPS) {
        GstCaps* caps = nullptr;
        gst_event_parse_caps(event, &caps);
        p.raw = gst_structure_has_name(gst_caps_get_structure(caps, 0),
                                       "video/x-raw");
      }
      return GST_PAD_PROBE_OK;
    }
    GstBuffer* buffer = gst_pad_probe_info_get_buffer(info);
    // Packed data is not numbered: one piece may hold several pictures.
    if (!p.raw || !buffer || MarkOf(buffer)) return GST_PAD_PROBE_OK;
    buffer = gst_buffer_make_writable(buffer);
    if (!SetMark(buffer, ++p.owner->last)) {
      GST_WARNING_OBJECT(pad, "a picture stays without a number");
    }
    GST_PAD_PROBE_INFO_DATA(info) = buffer;
    return GST_PAD_PROBE_OK;
  }
};

Marks::Marks() : impl_(std::make_unique<Impl>()) {}

Marks::~Marks() {
  for (const Impl::Probe& p : impl_->probes) {
    gst_pad_remove_probe(p.pad, p.id);
    gst_object_unref(p.pad);
  }
}

void Marks::Watch(GstElement* element) {
  gst_element_foreach_src_pad(
      element,
      [](GstElement*, GstPad* pad, gpointer self) -> gboolean {
        static_cast<Marks*>(self)->WatchPad(pad);
        return TRUE;
      },
      this);
}

void Marks::WatchPad(GstPad* pad) {
  if (GST_PAD_DIRECTION(pad) != GST_PAD_SRC) return;
  const std::lock_guard<std::mutex> lock(impl_->mutex);
  if (!impl_->probed.insert(pad).second) return;
  Impl::Probe& p = impl_->probes.emplace_back();
  p.owner = impl_.get();
  p.pad = GST_PAD(gst_object_ref(pad));
  p.id = gst_pad_add_probe(
      pad,
      static_cast<GstPadProbeType>(GST_PAD_PROBE_TYPE_BUFFER |
                                   GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM),
      Impl::OnData, &p, nullptr);
}

}  // namespace gps::gst
