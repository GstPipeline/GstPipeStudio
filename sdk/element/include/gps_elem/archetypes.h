#pragma once

#include "gps_elem/audio.h"
#include "gps_elem/clock.h"
#include "gps_elem/driver.h"
#include "gps_elem/element.h"
#include "gps_elem/video.h"

#include <optional>

namespace gps::elem {

// Makes buffers: a GstPushSrc. GStreamer runs the thread, ends the stream, seeks, and holds a live one until it plays.
class SourceElement : public Element {
public:
    static constexpr NativeBase kNativeBase = NativeBase::PushSrc;

    explicit SourceElement(GstElement* raw) : Element(raw) {
        setSourceRole();
    }

    static void addDefaultPorts(ElementClassBuilder& b, Caps srcCaps = Caps::any()) {
        b.addSrcPort("src", std::move(srcCaps), Presence::Always);
    }

    // For its waitFor(): a wait that a pause, a seek and a stop end.
    TaskDriver& driver() noexcept { return m_driver; }
    const TaskDriver& driver() const noexcept { return m_driver; }

    void setLiveSource(bool live) noexcept {
        setLive(live);
        m_driver.setLive(live);
    }

    bool start() override {
        m_driver.resume();
        return true;
    }
    void unblock() override { m_driver.unblock(); }
    void resume() override { m_driver.resume(); }

    GstFlowReturn step(Buffer& /*none*/) override { return produce(*srcPort("src")); }

    // Gives the next buffer, or some, to src; GST_FLOW_EOS: there are no more.
    virtual GstFlowReturn produce(SrcPort& src) = 0;

private:
    TaskDriver m_driver;
};

// Takes buffers out of the pipeline: a GstBaseSink. GStreamer waits for each one's time, for the first one, and for the end.
class SinkElement : public Element {
public:
    static constexpr NativeBase kNativeBase = NativeBase::BaseSink;

    explicit SinkElement(GstElement* raw) : Element(raw) {
        setSinkRole(true);
        m_clockSync.attach(raw);
    }

    static void addDefaultPorts(ElementClassBuilder& b, Caps sinkCaps = Caps::any()) {
        b.addSinkPort("sink", std::move(sinkCaps), Presence::Always, InputMode::Direct);
    }

    ClockSync& clockSync() noexcept { return m_clockSync; }

    GstFlowReturn step(Buffer& in) override { return consume(in); }

    virtual GstFlowReturn consume(Buffer& buf) = 0;

private:
    ClockSync m_clockSync;
};

// One buffer in, any number out, of any kind, whenever it likes: a GstElement, as GStreamer's own parsers and encoders are.
class TransformElement : public Element {
public:
    explicit TransformElement(GstElement* raw) : Element(raw) {}

    static void addDefaultPorts(ElementClassBuilder& b, Caps sinkCaps = Caps::any(), Caps srcCaps = Caps::any()) {
        b.addSinkPort("sink", std::move(sinkCaps), Presence::Always, InputMode::Direct);
        b.addSrcPort("src", std::move(srcCaps), Presence::Always);
    }

    bool open() override {
        SinkPort* sink = sinkPort("sink");
        SrcPort* src = srcPort("src");
        if (sink && src && !isNative()) {
            linkInternal(*sink, *src);
            sink->setDirectCallback([this, src](Buffer buf) {
                return transform(buf, *src);
            });
        }
        return true;
    }

    GstFlowReturn step(Buffer& in) override { return transform(in, *srcPort("src")); }

    bool onSinkEvent(SinkPort& port, GstEvent* event) override {
        if (isNative()) {
            return Element::onSinkEvent(port, event);
        }
        switch (GST_EVENT_TYPE(event)) {
            case GST_EVENT_STREAM_START: {
                const gchar* streamId = nullptr;
                gst_event_parse_stream_start(event, &streamId);
                if (streamId) {
                    if (SrcPort* src = srcPort("src")) {
                        src->setStreamId(streamId);
                    }
                }
                gst_event_unref(event);
                return true;
            }
            case GST_EVENT_CAPS:
                gst_event_unref(event);
                return true;
            case GST_EVENT_SEGMENT: {
                GstSegment seg;
                gst_event_copy_segment(event, &seg);
                if (SrcPort* src = srcPort("src")) {
                    src->setSegment(seg);
                }
                gst_event_unref(event);
                return true;
            }
            default:
                break;
        }
        return Element::onSinkEvent(port, event);
    }

    virtual GstFlowReturn transform(Buffer& buf, SrcPort& src) = 0;
};

// Changes pictures: a GstBaseTransform. GStreamer agrees on the caps with both sides (transformCaps()) and on the buffers.
class VideoFilterElement : public TransformElement {
public:
    static constexpr NativeBase kNativeBase = NativeBase::BaseTransform;

    explicit VideoFilterElement(GstElement* raw) : TransformElement(raw) {}

    static void addDefaultPorts(
        ElementClassBuilder& b,
        const VideoRawSpec& sinkSpec = {},
        const VideoRawSpec& srcSpec = {}) {
        b.addSinkPort("sink", Caps::videoRaw(sinkSpec), Presence::Always, InputMode::Direct);
        b.addSrcPort("src", Caps::videoRaw(srcSpec), Presence::Always);
    }

    bool onSinkCaps(SinkPort& /*port*/, const Caps& caps) override {
        const auto out = srcPort("src")->currentCaps();  // agreed on
        m_inInfo = VideoInfo::fromCaps(caps);
        m_outInfo = out ? VideoInfo::fromCaps(*out) : std::nullopt;
        return m_inInfo && m_outInfo && onVideoConfigured(*m_inInfo, *m_outInfo);
    }

    virtual bool onVideoConfigured(const VideoInfo& /*inInfo*/, const VideoInfo& /*outInfo*/) {
        return true;
    }

    virtual bool isInPlace() const {
        return m_inInfo.has_value() && m_outInfo.has_value() &&
               m_inInfo->format() == m_outInfo->format() &&
               m_inInfo->width() == m_outInfo->width() &&
               m_inInfo->height() == m_outInfo->height();
    }

    GstFlowReturn transform(Buffer& buf, SrcPort& src) override {
        if (!m_inInfo.has_value() || !m_outInfo.has_value()) {
            return GST_FLOW_NOT_NEGOTIATED;
        }

        if (isInPlace()) {
            auto frame = VideoFrame::mapWrite(*m_inInfo, buf);
            if (!frame.has_value()) {
                return GST_FLOW_ERROR;
            }
            GstFlowReturn ret = filterInPlace(*frame);
            frame->unmap();
            if (ret != GST_FLOW_OK) {
                return ret;
            }
            return src.push(std::move(buf));
        }

        auto inFrame = VideoFrame::mapRead(*m_inInfo, buf);
        if (!inFrame.has_value()) {
            return GST_FLOW_ERROR;
        }
        Buffer outBuf = src.acquireBuffer(m_outInfo->size());
        if (!outBuf.isValid()) {
            return GST_FLOW_ERROR;
        }
        outBuf.copyMetadataFrom(buf);
        auto outFrame = VideoFrame::mapWrite(*m_outInfo, outBuf);
        if (!outFrame.has_value()) {
            return GST_FLOW_ERROR;
        }
        GstFlowReturn ret = filterOutOfPlace(*inFrame, *outFrame);
        outFrame->unmap();
        inFrame->unmap();
        if (ret != GST_FLOW_OK) {
            return ret;
        }
        return src.push(std::move(outBuf));
    }

    virtual GstFlowReturn filterInPlace(VideoFrame& /*frame*/) { return GST_FLOW_OK; }
    virtual GstFlowReturn filterOutOfPlace(const VideoFrame& /*inFrame*/, VideoFrame& /*outFrame*/) {
        return GST_FLOW_NOT_SUPPORTED;
    }

protected:
    std::optional<VideoInfo> m_inInfo;
    std::optional<VideoInfo> m_outInfo;
};

// Changes sound: a GstBaseTransform, as VideoFilterElement.
class AudioFilterElement : public TransformElement {
public:
    static constexpr NativeBase kNativeBase = NativeBase::BaseTransform;

    explicit AudioFilterElement(GstElement* raw) : TransformElement(raw) {}

    static void addDefaultPorts(
        ElementClassBuilder& b,
        const AudioRawSpec& sinkSpec = {},
        const AudioRawSpec& srcSpec = {}) {
        b.addSinkPort("sink", Caps::audioRaw(sinkSpec), Presence::Always, InputMode::Direct);
        b.addSrcPort("src", Caps::audioRaw(srcSpec), Presence::Always);
    }

    bool onSinkCaps(SinkPort& /*port*/, const Caps& caps) override {
        const auto out = srcPort("src")->currentCaps();  // agreed on
        m_inInfo = AudioInfo::fromCaps(caps);
        m_outInfo = out ? AudioInfo::fromCaps(*out) : std::nullopt;
        return m_inInfo && m_outInfo && onAudioConfigured(*m_inInfo, *m_outInfo);
    }

    virtual bool onAudioConfigured(const AudioInfo& /*inInfo*/, const AudioInfo& /*outInfo*/) {
        return true;
    }

    virtual bool isInPlace() const {
        return m_inInfo.has_value() && m_outInfo.has_value() &&
               m_inInfo->format() == m_outInfo->format() &&
               m_inInfo->rate() == m_outInfo->rate() &&
               m_inInfo->channels() == m_outInfo->channels() &&
               m_inInfo->layout() == m_outInfo->layout();
    }

    GstFlowReturn transform(Buffer& buf, SrcPort& src) override {
        if (!m_inInfo.has_value() || !m_outInfo.has_value()) {
            return GST_FLOW_NOT_NEGOTIATED;
        }

        if (isInPlace()) {
            auto frame = AudioFrame::mapWrite(*m_inInfo, buf);
            if (!frame.has_value()) {
                return GST_FLOW_ERROR;
            }
            GstFlowReturn ret = filterInPlace(*frame);
            frame->unmap();
            if (ret != GST_FLOW_OK) {
                return ret;
            }
            return src.push(std::move(buf));
        }

        auto inFrame = AudioFrame::mapRead(*m_inInfo, buf);
        if (!inFrame.has_value()) {
            return GST_FLOW_ERROR;
        }
        const size_t outBytes = static_cast<size_t>(inFrame->samples()) * static_cast<size_t>(m_outInfo->bpf());
        Buffer outBuf = Buffer::allocate(outBytes);
        if (!outBuf.isValid()) {
            return GST_FLOW_ERROR;
        }
        outBuf.copyMetadataFrom(buf);
        auto outFrame = AudioFrame::mapWrite(*m_outInfo, outBuf);
        if (!outFrame.has_value()) {
            return GST_FLOW_ERROR;
        }
        GstFlowReturn ret = filterOutOfPlace(*inFrame, *outFrame);
        outFrame->unmap();
        inFrame->unmap();
        if (ret != GST_FLOW_OK) {
            return ret;
        }
        return src.push(std::move(outBuf));
    }

    virtual GstFlowReturn filterInPlace(AudioFrame& /*frame*/) { return GST_FLOW_OK; }
    virtual GstFlowReturn filterOutOfPlace(const AudioFrame& /*inFrame*/, AudioFrame& /*outFrame*/) {
        return GST_FLOW_NOT_SUPPORTED;
    }

protected:
    std::optional<AudioInfo> m_inInfo;
    std::optional<AudioInfo> m_outInfo;
};

}  // namespace gps::elem
