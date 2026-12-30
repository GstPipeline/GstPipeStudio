// gps:frozen head
#include "gps_elem/archetypes.h"
#include "gps_elem/register.h"

#include <string>
#include <utility>
// gps:end head
// gps:hole includes
#include "gps_elem/objects.h"

#include "hide.h"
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
    static constexpr const char* pluginDescription = "Makes what the detector found unrecognisable. The picture stays in the graphics card.";
    static constexpr const char* pluginVersion = "0.1.0";
    static constexpr const char* pluginLicense = "LGPL";

    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Mosaic", "Filter/Effect/Video", pluginDescription, "GstPipeStudio");
// gps:end identity
// gps:frozen pads
        b.addSinkPort("sink", readCaps("video/x-raw(memory:NVMM),format=(string){NV12}"), Presence::Always, InputMode::Direct, 8, OverflowPolicy::Block);
        b.addSrcPort("src", readCaps("video/x-raw(memory:NVMM),format=(string){NV12}"), Presence::Always);
// gps:end pads
// gps:frozen properties
        b.properties.prop("cells", &CustomElement::prop_cells_, int32_t{6LL}, int32_t{1LL}, int32_t{64LL})
            .nick("Cells").blurb("How many cells there are across what was found: fewer show less.")
            .mutability(Mutability::Playing).controllable(false);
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
        GstMapInfo batch;  // not the pictures themselves, but where they are in the card
        if (!gst_buffer_map(buffer.get(), &batch, GST_MAP_READ)) return GST_FLOW_ERROR;
        const auto& pictures = *reinterpret_cast<const NvBufSurface*>(batch.data);
        if (pictures.memType != NVBUF_MEM_CUDA_DEVICE) {
            GST_ELEMENT_ERROR(raw(), STREAM, FORMAT, ("It draws only in the memory of a graphics card, which a Jetson has not."),
                              (nullptr));
            gst_buffer_unmap(buffer.get(), &batch);
            return GST_FLOW_ERROR;
        }
        for (const FoundObject& found : foundObjects(buffer.get())) {
            hide(pictures.surfaceList[found.picture], static_cast<int>(found.left), static_cast<int>(found.top),
                 static_cast<int>(found.width), static_cast<int>(found.height), prop_cells_);
        }
        waitForTheCard();
        gst_buffer_unmap(buffer.get(), &batch);
        return src.push(std::move(buffer));
// gps:end work
// gps:frozen work.end
    }
// gps:end work.end
// gps:hole helpers
// gps:end helpers
// gps:frozen values
    int32_t prop_cells_ = int32_t{6LL};
// gps:end values
// gps:frozen register
};
}  // namespace

GPS_ELEM_DEFINE_PLUGIN(mosaic, CustomElement::pluginDescription, CustomElement::pluginVersion, CustomElement::pluginLicense,
    "mosaic", "Unknown package origin", {
    return registerElement<CustomElement>(plugin, "mosaic");
})
// gps:end register
