// counts.h – what nvdsanalytics counted in a buffer: who crossed its lines, how many are in its areas. DeepStream keeps
// that in C++ memory; an element that reads it here can post() it to any program.
// Header only, and nothing to link: an element built with it loads where DeepStream is not, and finds nothing there.
#pragma once

#include <gst/gst.h>

#if __has_include(<gstnvdsmeta.h>) && __has_include(<nvds_analytics_meta.h>)
#define GPS_ELEM_READS_NVDS_COUNTS 1
#include <dlfcn.h>
#include <gstnvdsmeta.h>
#include <nvds_analytics_meta.h>
#endif

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gps::elem {

struct Counts {                               // of one camera's picture
    int64_t source = 0;                       // the camera, in a batch of several
    std::map<std::string, int64_t> crossed;   // line -> all that crossed it since the start
    std::map<std::string, int64_t> inside;    // area -> how many are in it
    std::map<std::string, bool> crowded;      // area -> more than its object-threshold
};

#ifdef GPS_ELEM_READS_NVDS_COUNTS
namespace detail {
// The number DeepStream gave to nvdsanalytics' kind of metadata in this process. Its library is there when a buffer has any.
inline int analyticsKind() {
    void* const library = dlopen("libnvds_meta.so", RTLD_LAZY | RTLD_NOLOAD);
    if (library == nullptr) return -1;
    // Its macro calls this function: here, the one in the library that is loaded.
    const auto nvds_get_user_meta_type =
        reinterpret_cast<decltype(&::nvds_get_user_meta_type)>(dlsym(library, "nvds_get_user_meta_type"));
    const int kind = nvds_get_user_meta_type != nullptr ? static_cast<int>(NVDS_USER_FRAME_META_NVDSANALYTICS) : -1;
    dlclose(library);
    return kind;
}
}  // namespace detail
#endif

inline std::vector<Counts> countsIn(GstBuffer* buffer) {
    std::vector<Counts> out;
    if (buffer == nullptr) return out;
#ifdef GPS_ELEM_READS_NVDS_COUNTS
    static const GQuark tag = g_quark_from_static_string(NVDS_META_STRING);
    gpointer state = nullptr;
    while (GstMeta* meta = gst_buffer_iterate_meta(buffer, &state)) {
        if (!gst_meta_api_type_has_tag(meta->info->api, tag)) continue;
        const auto* nvds = reinterpret_cast<const NvDsMeta*>(meta);
        if (nvds->meta_type != NVDS_BATCH_GST_META || nvds->meta_data == nullptr) continue;
        static const int kind = detail::analyticsKind();
        const auto* batch = static_cast<const NvDsBatchMeta*>(nvds->meta_data);
        for (const GList* f = batch->frame_meta_list; f != nullptr; f = f->next) {
            const auto& frame = *static_cast<const NvDsFrameMeta*>(f->data);
            for (const GList* u = frame.frame_user_meta_list; u != nullptr; u = u->next) {
                const auto& user = *static_cast<const NvDsUserMeta*>(u->data);
                if (static_cast<int>(user.base_meta.meta_type) != kind) continue;
                const auto& counted = *static_cast<const NvDsAnalyticsFrameMeta*>(user.user_meta_data);
                Counts counts;
                counts.source = frame.source_id;
                for (const auto& [line, n] : counted.objLCCumCnt) counts.crossed[line] = static_cast<int64_t>(n);
                for (const auto& [area, n] : counted.objInROIcnt) counts.inside[area] = static_cast<int64_t>(n);
                for (const auto& [area, is] : counted.ocStatus) counts.crowded[area] = is;
                out.push_back(std::move(counts));
            }
        }
    }
#endif
    return out;
}

}  // namespace gps::elem
