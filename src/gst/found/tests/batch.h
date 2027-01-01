// batch.h – a buffer as DeepStream lays out a batch, for tests without it.
// SPDX-License-Identifier: MIT
#ifndef GPS_GST_FOUND_TESTS_BATCH_H_
#define GPS_GST_FOUND_TESTS_BATCH_H_

#include <cstddef>
#include <cstring>
#include <list>
#include <vector>

#include <gst/gst.h>

namespace gps::testing {

// The batch is there longer than its buffers.
class Batch {
 public:
  struct Picture {
    guint camera = 0;
    bool looked_at = false;
    bool person = false;  // a model found one: number 7, class 2
  };
  // How long one object is and where its label stands, as 6.4 has it.
  explicit Batch(const std::vector<Picture>& pictures, guint object_size = 544,
                 std::size_t label_at = 336)
      : object_(object_size) {
    Put<gint>(object_, 52, 2);
    Put<guint64>(object_, 56, 7);
    Put<float>(object_, 96, 0.5F);
    const float box[] = {10.4F, 20.6F, 30, 40};
    std::memcpy(object_.data() + 104, box, sizeof box);
    std::strcpy(object_.data() + label_at, "person");
    Put<guint>(pool_, 8, object_size);
    objects_ = g_list_append(nullptr, object_.data());
    for (const Picture& picture : pictures) {
      Bytes& frame = pictures_.emplace_back(232);
      Put<guint>(frame, 72, picture.camera);
      Put<gboolean>(frame, 100, picture.looked_at ? TRUE : FALSE);
      if (picture.person) Put(frame, 104, objects_);
      frames_ = g_list_append(frames_, frame.data());
    }
    Put(batch_, 56, pool_.data());
    Put(batch_, 96, frames_);
  }
  Batch(const Batch&) = delete;
  Batch& operator=(const Batch&) = delete;
  ~Batch() {
    g_list_free(frames_);
    g_list_free(objects_);
  }

  // A new one, without a picture's bytes; the caller's.
  GstBuffer* Buffer() {
    GstBuffer* buffer = gst_buffer_new();
    auto* m =
        reinterpret_cast<Meta*>(gst_buffer_add_meta(buffer, Info(), nullptr));
    m->data = batch_.data();
    m->type = 4097;
    return buffer;
  }

 private:
  using Bytes = std::vector<char>;
  struct Meta {  // NvDsMeta, as far as it is read
    GstMeta meta;
    gpointer data;
    gpointer user;
    gint type;
  };

  static gboolean Begin(GstMeta* meta, gpointer, GstBuffer*) {
    auto* m = reinterpret_cast<Meta*>(meta);
    m->data = nullptr;
    m->type = 0;
    return TRUE;
  }
  static const GstMetaInfo* Info() {
    static const GstMetaInfo* const kInfo = [] {
      static const gchar* tags[] = {"nvdsmeta", nullptr};
      const GType api = gst_meta_api_type_register("GpsTestNvDsMetaAPI", tags);
      return gst_meta_register(api, "GpsTestNvDsMeta", sizeof(Meta), Begin,
                               nullptr, nullptr);
    }();
    return kInfo;
  }
  template <class T>
  static void Put(Bytes& into, std::size_t at, T value) {
    std::memcpy(into.data() + at, &value, sizeof value);
  }

  Bytes object_, pool_ = Bytes(56), batch_ = Bytes(192);
  std::list<Bytes> pictures_;
  GList *frames_ = nullptr, *objects_ = nullptr;
};

}  // namespace gps::testing

#endif  // GPS_GST_FOUND_TESTS_BATCH_H_
