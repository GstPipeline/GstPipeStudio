// gps:frozen head
#include "gps_elem/archetypes.h"
#include "gps_elem/register.h"

#include <string>
#include <utility>
// gps:end head
// gps:hole includes
#include "gps_elem/counts.h"

#include <map>
#include <string>
#include <utility>
// gps:end includes
// gps:frozen class

namespace {
using namespace gps::elem;

// Caps written in the definition; ones GStreamer cannot read give a pad that
// takes nothing, and a warning, never a crash while the plugin loads.
Caps readCaps(const std::string& text) {
    auto caps = Caps::fromString(text);
    if (caps.isValid() && !caps.isEmpty()) return caps;
    g_warning("cannot read the caps \"%s\"", text.c_str());
    return Caps::empty();
}

class CustomElement final : public TransformElement {
public:
    explicit CustomElement(GstElement* raw) : TransformElement(raw) { configure(); }

// gps:end class
// gps:frozen identity
    static constexpr const char* pluginDescription = "Tells the program what nvdsanalytics counted: a line that was crossed, how many are in an area.";
    static constexpr const char* pluginVersion = "0.1.0";
    static constexpr const char* pluginLicense = "LGPL";

    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Vision events", "Filter/Analyzer/Video", pluginDescription, "GstPipeStudio");
// gps:end identity
// gps:frozen pads
        b.addSinkPort("sink", readCaps("ANY"), Presence::Always, InputMode::Direct, 8, OverflowPolicy::Block);
        b.addSrcPort("src", readCaps("ANY"), Presence::Always);
// gps:end pads
// gps:frozen properties
        b.properties.prop("settle", &CustomElement::prop_settle_, int32_t{8LL}, int32_t{1LL}, int32_t{300LL})
            .nick("Settle").blurb("How many pictures a count must stay the same before it is told.")
            .mutability(Mutability::Playing).controllable(false);
        b.message("line-crossed", {"camera", "line", "total"});
        b.message("area-count", {"camera", "area", "count"});
    }
// gps:end properties
// gps:frozen setup
    void configure() {}
// gps:end setup
// gps:frozen machinery

private:
// gps:end machinery
// gps:frozen work.begin
    GstFlowReturn transform(Buffer& buffer, SrcPort& src) override {
// gps:end work.begin
// gps:hole work
        for (const Counts& now : countsIn(buffer.get())) {
            const int camera = static_cast<int>(now.source);
            for (const auto& [line, total] : now.crossed) {
                if (settled(crossed_[{camera, line}], total)) {
                    post("line-crossed", "camera", G_TYPE_INT, camera, "line", G_TYPE_STRING, line.c_str(),
                         "total", G_TYPE_INT, static_cast<int>(total));
                }
            }
            for (const auto& [area, count] : now.inside) {
                if (settled(inside_[{camera, area}], count)) {
                    post("area-count", "camera", G_TYPE_INT, camera, "area", G_TYPE_STRING, area.c_str(),
                         "count", G_TYPE_INT, static_cast<int>(count));
                }
            }
        }
        return src.push(std::move(buffer));
// gps:end work
// gps:frozen work.end
    }
// gps:end work.end
// gps:hole helpers
    struct Count {
        int64_t told = 0, seen = 0;
        int pictures = 0;  // that it was seen in a row
    };
    std::map<std::pair<int, std::string>, Count> crossed_, inside_;

    // A detector misses a person now and then: a count is told when it has stayed for a while.
    bool settled(Count& count, int64_t now) {
        count.pictures = now == count.seen ? count.pictures + 1 : 1;
        count.seen = now;
        if (now == count.told || count.pictures < prop_settle_) return false;
        count.told = now;
        return true;
    }

    bool start() override {
        crossed_.clear();
        inside_.clear();
        return true;
    }
// gps:end helpers
// gps:frozen values
    int32_t prop_settle_ = int32_t{8LL};
// gps:end values
// gps:frozen register
};
}  // namespace

GPS_ELEM_DEFINE_PLUGIN(visionevents, CustomElement::pluginDescription, CustomElement::pluginVersion, CustomElement::pluginLicense,
    "visionevents", "Unknown package origin", {
    return registerElement<CustomElement>(plugin, "visionevents");
})
// gps:end register
