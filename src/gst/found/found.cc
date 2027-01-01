// found.cc – see found.h.
// SPDX-License-Identifier: MIT
#include "gst/found/found.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gst/gst.h>
#include <gst/video/gstvideometa.h>

namespace gps::gst {
namespace {

// ---- DeepStream's, by the names its headers give them

constexpr char kTag[] = "nvdsmeta";  // NVDS_META_STRING
constexpr int kBatch = 4097;         // NVDS_BATCH_GST_META
namespace meta {                     // NvDsMeta
constexpr std::size_t kData = 16, kType = 32;
}
namespace batch {  // NvDsBatchMeta
constexpr std::size_t kObjectPool = 56, kFrames = 96, kMutex = 112;
}
constexpr std::size_t kPoolElementSize = 8;  // NvDsMetaPool
namespace frame {                            // NvDsFrameMeta
constexpr std::size_t kSource = 72, kInferDone = 100, kObjects = 104;
}
namespace object {  // NvDsObjectMeta
constexpr std::size_t kClass = 52, kId = 56, kConfidence = 96, kBox = 104;
constexpr std::size_t kLabelSize = 128;
// The label lies behind what grew: 9.0 has a colour more in the box.
constexpr std::size_t LabelAt(guint size) {
  return size == 544 ? 336 : size == 552 ? 344 : 0;
}
}  // namespace object

template <class T>
T At(const void* where, std::size_t offset) {
  T value;
  std::memcpy(&value, static_cast<const char*>(where) + offset, sizeof value);
  return value;
}

FoundObject ObjectAt(const void* one, std::size_t label_at) {
  FoundObject found;
  const std::string_view label(static_cast<const char*>(one) + label_at,
                               object::kLabelSize);
  found.label = label.substr(0, label.find('\0'));
  found.class_id = At<gint>(one, object::kClass);
  if (found.label.empty()) found.label = std::to_string(found.class_id);
  const auto confidence = At<float>(one, object::kConfidence);
  if (confidence >= 0) found.confidence = static_cast<double>(confidence);
  found.id = At<gint64>(one, object::kId);
  const auto side = [one](std::size_t n) {
    return static_cast<std::int64_t>(
        std::llround(At<float>(one, object::kBox + n * sizeof(float))));
  };
  found.left = side(0);
  found.top = side(1);
  found.width = side(2);
  found.height = side(3);
  return found;
}

void ReadBatch(char* batch, std::vector<FoundPicture>& out) {
  const auto* pool = At<const void*>(batch, batch::kObjectPool);
  if (pool == nullptr) return;
  const std::size_t label_at =
      object::LabelAt(At<guint>(pool, kPoolElementSize));
  if (label_at == 0) return;
  // What nvds_acquire_meta_lock() takes: behind a tee, another way may write.
  auto* mutex = reinterpret_cast<GRecMutex*>(batch + batch::kMutex);
  g_rec_mutex_lock(mutex);
  for (const auto* f = At<const GList*>(batch, batch::kFrames); f != nullptr;
       f = f->next) {
    const auto* o = At<const GList*>(f->data, frame::kObjects);
    FoundPicture& picture = out.emplace_back();
    picture.camera = At<guint>(f->data, frame::kSource);
    // nvinfer lets some pass, when its interval says so.
    picture.looked_at =
        o != nullptr || At<gboolean>(f->data, frame::kInferDone) != FALSE;
    for (; o != nullptr; o = o->next) {
      picture.objects.push_back(ObjectAt(o->data, label_at));
    }
  }
  g_rec_mutex_unlock(mutex);
}

void ReadDeepStream(GstBuffer* buffer, std::vector<FoundPicture>& out) {
  static const GQuark kTagQuark = g_quark_from_static_string(kTag);
  gpointer state = nullptr;
  while (const GstMeta* m = gst_buffer_iterate_meta(buffer, &state)) {
    if (!gst_meta_api_type_has_tag(m->info->api, kTagQuark) ||
        At<gint>(m, meta::kType) != kBatch) {
      continue;
    }
    if (auto* batch = At<char*>(m, meta::kData)) ReadBatch(batch, out);
  }
}

// ---- GStreamer's

void ReadRegions(GstBuffer* buffer, std::vector<FoundPicture>& out) {
  FoundPicture picture;
  gpointer state = nullptr;
  while (const GstMeta* m = gst_buffer_iterate_meta_filtered(
             buffer, &state, GST_VIDEO_REGION_OF_INTEREST_META_API_TYPE)) {
    const auto* region =
        reinterpret_cast<const GstVideoRegionOfInterestMeta*>(m);
    FoundObject found;
    if (const char* label = g_quark_to_string(region->roi_type)) {
      found.label = label;
    }
    for (const GList* p = region->params; p != nullptr; p = p->next) {
      const auto* said = static_cast<const GstStructure*>(p->data);
      gst_structure_get_double(said, "confidence", &found.confidence);
      gint number = 0;
      if (gst_structure_get_int(said, "class_id", &number)) {
        found.class_id = number;
      }
      if (gst_structure_get_int(said, "object_id", &number)) found.id = number;
    }
    found.left = region->x;
    found.top = region->y;
    found.width = region->w;
    found.height = region->h;
    picture.objects.push_back(std::move(found));
  }
  picture.looked_at = !picture.objects.empty();
  if (picture.looked_at) out.push_back(std::move(picture));
}

}  // namespace

std::vector<FoundPicture> FoundIn(GstBuffer* buffer) {
  std::vector<FoundPicture> out;
  if (buffer == nullptr) return out;
  ReadDeepStream(buffer, out);
  ReadRegions(buffer, out);
  return out;
}

}  // namespace gps::gst
