// found_test.cc – regions of interest, and a batch laid out as DeepStream lays
// it out; tests/deepstream compares with DeepStream's own.
// SPDX-License-Identifier: MIT
#include "gst/found/found.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <gst/gst.h>
#include <gst/video/gstvideometa.h>

#include "testing/check.h"

using gps::gst::FoundIn;

namespace {

struct Meta {  // NvDsMeta, as far as it is read
  GstMeta meta;
  gpointer data;
  gpointer user;
  gint type;
};

gboolean Begin(GstMeta* meta, gpointer, GstBuffer*) {
  auto* m = reinterpret_cast<Meta*>(meta);
  m->data = nullptr;
  m->type = 0;
  return TRUE;
}

const GstMetaInfo* Info() {
  static const GstMetaInfo* const kInfo = [] {
    static const gchar* tags[] = {"nvdsmeta", nullptr};
    const GType api = gst_meta_api_type_register("GpsTestNvDsMetaAPI", tags);
    return gst_meta_register(api, "GpsTestNvDsMeta", sizeof(Meta), Begin,
                             nullptr, nullptr);
  }();
  return kInfo;
}

using Bytes = std::vector<char>;

template <class T>
void Put(Bytes& into, std::size_t at, T value) {
  std::memcpy(into.data() + at, &value, sizeof value);
}

// One buffer of three cameras: an empty picture, one with a person, and one
// that no model has looked at.
struct Batch {
  explicit Batch(guint object_size, std::size_t label_at)
      : object(object_size) {
    Put<gint>(object, 52, 2);
    Put<guint64>(object, 56, 7);
    Put<float>(object, 96, 0.5F);
    const float box[] = {10.4F, 20.6F, 30, 40};
    std::memcpy(object.data() + 104, box, sizeof box);
    std::strcpy(object.data() + label_at, "person");
    Put<guint>(pool, 8, object_size);
    Put<guint>(first, 72, 4);
    Put<gboolean>(first, 100, TRUE);  // looked at, and nothing found
    Put<guint>(second, 72, 5);
    Put<guint>(passed, 72, 6);  // let pass
    objects = g_list_append(nullptr, object.data());
    Put(second, 104, objects);
    frames = g_list_append(nullptr, first.data());
    frames = g_list_append(frames, second.data());
    frames = g_list_append(frames, passed.data());
    Put(batch, 56, pool.data());
    Put(batch, 96, frames);
    buffer = gst_buffer_new();
    auto* m =
        reinterpret_cast<Meta*>(gst_buffer_add_meta(buffer, Info(), nullptr));
    m->data = batch.data();
    m->type = 4097;
  }
  Batch(const Batch&) = delete;
  Batch& operator=(const Batch&) = delete;
  ~Batch() {
    gst_buffer_unref(buffer);
    g_list_free(frames);
    g_list_free(objects);
  }
  Bytes object, pool = Bytes(56), first = Bytes(232), second = Bytes(232),
                passed = Bytes(232), batch = Bytes(192);
  GList *frames, *objects;
  GstBuffer* buffer;
};

}  // namespace

int main(int argc, char** argv) {
  gst_init(&argc, &argv);

  std::puts("-- nothing there");
  GPS_CHECK(FoundIn(nullptr).empty());
  GstBuffer* plain = gst_buffer_new();
  GPS_CHECK(FoundIn(plain).empty());

  std::puts("-- GStreamer's regions of interest");
  auto* region =
      gst_buffer_add_video_region_of_interest_meta(plain, "car", 1, 2, 3, 4);
  gst_video_region_of_interest_meta_add_param(
      region, gst_structure_new("detection", "confidence", G_TYPE_DOUBLE, 0.75,
                                "object_id", G_TYPE_INT, 9, nullptr));
  auto found = FoundIn(plain);
  GPS_CHECK_EQ(found.size(), 1U);
  GPS_CHECK_EQ(found[0].objects.size(), 1U);
  GPS_CHECK(found[0].objects[0].label == "car" && found[0].objects[0].id == 9);
  GPS_CHECK_EQ(found[0].objects[0].confidence, 0.75);
  gst_buffer_unref(plain);

  std::puts("-- DeepStream's batch, as 6.4 and as 9 lay it out");
  for (const auto& [size, label_at] :
       {std::pair<guint, std::size_t>{544, 336},
        std::pair<guint, std::size_t>{552, 344}}) {
    const Batch two(size, label_at);
    found = FoundIn(two.buffer);
    GPS_CHECK_EQ(found.size(), 2U);
    GPS_CHECK(found[0].camera == 4 && found[0].objects.empty());
    GPS_CHECK(found[1].camera == 5 && found[1].objects.size() == 1);
    const auto& one = found[1].objects.at(0);
    GPS_CHECK_EQ(one.label, std::string("person"));
    GPS_CHECK(one.id == 7 && one.class_id == 2 && one.confidence == 0.5);
    GPS_CHECK(one.left == 10 && one.top == 21 && one.width == 30 &&
              one.height == 40);
  }

  std::puts("-- one that was never measured is not read");
  const Batch strange(560, 344);
  GPS_CHECK(FoundIn(strange.buffer).empty());
  return gps::testing::Finish("found_test");
}
