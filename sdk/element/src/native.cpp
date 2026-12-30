#include "gps_elem/native.h"
#include "gps_elem/element.h"

#include <gst/base/gstbasesink.h>
#include <gst/base/gstbasetransform.h>
#include <gst/base/gstpushsrc.h>

#include <atomic>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>

namespace gps::elem::native {

struct State {
    std::mutex mutex;
    std::deque<GstMiniObject*> made;  // in this step, not handed on yet
    std::thread::id stepping;         // whose step it is; none: no step goes on
    Caps caps;                        // of a source: what it says it makes
    std::atomic<bool> unlocked{false};
    bool settingCaps = false;

    ~State() { forget(); }

    void forget() {
        std::lock_guard<std::mutex> lock(mutex);
        for (GstMiniObject* object : made) {
            gst_mini_object_unref(object);
        }
        made.clear();
    }
    void put(GstMiniObject* object) {
        std::lock_guard<std::mutex> lock(mutex);
        made.push_back(object);
    }
    GstMiniObject* take() {
        std::lock_guard<std::mutex> lock(mutex);
        if (made.empty()) {
            return nullptr;
        }
        GstMiniObject* first = made.front();
        made.pop_front();
        return first;
    }
};

namespace {

template <typename Class>
Class* baseClass(Element& element) {
    return static_cast<Class*>(g_type_class_peek_parent(G_OBJECT_GET_CLASS(element.raw())));
}

// A C++ exception ends at the base class: it becomes an error of the element.
template <typename Result, typename Work>
Result guarded(gpointer instance, const char* where, Result failed, Work work) {
    Element* element = Element::of(instance);
    if (!element) {
        return failed;
    }
    try {
        return work(*element);
    } catch (const std::exception& e) {
        element->reportException(where, e.what());
    } catch (...) {
        element->reportException(where, "unknown C++ exception");
    }
    return failed;
}

bool hasSegment(GstPad* pad) {
    GstEvent* event = gst_pad_get_sticky_event(pad, GST_EVENT_SEGMENT, 0);
    if (event) {
        gst_event_unref(event);
    }
    return event != nullptr;
}

// An event the element gave, on its way now. False: what comes next cannot take the caps.
bool deliver(Element& element, GstEvent* event) {
    GstPad* pad = element.srcPort("src")->pad();
    const bool source = element.nativeBase() == NativeBase::PushSrc;
    if (GST_EVENT_TYPE(event) == GST_EVENT_CAPS) {
        GstCaps* caps = nullptr;
        gst_event_parse_caps(event, &caps);
        bool agreed;
        if (source) {
            element.nativeState().caps = Caps::borrow(caps);
            agreed = gst_base_src_negotiate(GST_BASE_SRC(element.raw())) != FALSE;
        } else {
            agreed = gst_base_transform_update_src_caps(GST_BASE_TRANSFORM(element.raw()), caps) != FALSE;
        }
        gst_event_unref(event);
        return agreed;
    }
    if (source && GST_EVENT_TYPE(event) == GST_EVENT_SEGMENT) {
        const GstSegment* segment = nullptr;
        gst_event_parse_segment(event, &segment);
        gst_base_src_new_segment(GST_BASE_SRC(element.raw()), segment);
        gst_event_unref(event);
        return true;
    }
    if (source && !hasSegment(pad)) {  // the base class sends its own with the first buffer, which may never come
        gst_pad_push_event(pad, gst_event_new_segment(&GST_BASE_SRC(element.raw())->segment));
    }
    gst_pad_push_event(pad, event);
    return true;
}

// The next buffer the element made; what it gave before that goes on its way. None: *out stays empty.
GstFlowReturn next(Element& element, GstBuffer** out) {
    while (GstMiniObject* made = element.nativeState().take()) {
        if (GST_IS_BUFFER(made)) {
            *out = GST_BUFFER_CAST(made);
            return GST_FLOW_OK;
        }
        GstEvent* event = GST_EVENT_CAST(made);
        const bool end = GST_EVENT_TYPE(event) == GST_EVENT_EOS;
        if (end && element.nativeBase() == NativeBase::PushSrc) {
            gst_event_unref(event);  // the base class ends the stream
            return GST_FLOW_EOS;
        }
        if (!deliver(element, event)) {
            return GST_PAD_IS_FLUSHING(element.srcPort("src")->pad()) ? GST_FLOW_FLUSHING : GST_FLOW_NOT_NEGOTIATED;
        }
        if (end) {
            return GST_FLOW_EOS;
        }
    }
    return GST_FLOW_OK;
}

GstFlowReturn step(Element& element, Buffer& in) {
    State& state = element.nativeState();
    struct Turn {
        State& state;
        explicit Turn(State& s) : state(s) { set(std::this_thread::get_id()); }
        ~Turn() { set({}); }
        void set(std::thread::id who) {
            std::lock_guard<std::mutex> lock(state.mutex);
            state.stepping = who;
        }
    } turn(state);
    return element.step(in);
}

// ---- GstPushSrc

GstFlowReturn srcCreate(GstPushSrc* raw, GstBuffer** out) {
    *out = nullptr;
    return guarded(raw, "produce", GST_FLOW_ERROR, [&](Element& element) {
        State& state = element.nativeState();
        while (true) {
            GstFlowReturn ret = next(element, out);
            if (ret != GST_FLOW_OK || *out) {
                return ret;
            }
            if (state.unlocked) {
                return GST_FLOW_FLUSHING;
            }
            Buffer none;
            ret = step(element, none);
            if (ret == GST_FLOW_EOS) {
                state.put(GST_MINI_OBJECT_CAST(gst_event_new_eos()));  // after what it made before
            } else if (ret != GST_FLOW_OK) {
                return state.unlocked ? GST_FLOW_FLUSHING : ret;
            }
        }
    });
}

gboolean srcNegotiate(GstBaseSrc* raw) {
    return guarded(raw, "negotiate", FALSE, [&](Element& element) -> gboolean {
        const Caps caps = element.nativeState().caps;
        return !caps.isValid() || gst_base_src_set_caps(raw, caps.get());
    });
}

gboolean srcEventOf(GstBaseSrc* raw, GstEvent* event) {
    // The base class keeps the event; a port takes it over.
    return guarded(raw, "event", FALSE,
                   [&](Element& element) { return element.srcPort("src")->handleEvent(gst_event_ref(event)); });
}

gboolean srcQueryOf(GstBaseSrc* raw, GstQuery* query) {
    return guarded(raw, "query", FALSE,
                   [&](Element& element) { return element.srcPort("src")->handleQuery(query); });
}

gboolean srcIsSeekable(GstBaseSrc* raw) {
    return guarded(raw, "seekable", FALSE, [](Element& element) -> gboolean { return isSeekable(element); });
}

gboolean srcDoSeek(GstBaseSrc* raw, GstSegment* segment) {
    return guarded(raw, "seek", FALSE, [&](Element& element) -> gboolean {
        element.nativeState().forget();
        // The first segment of a stream that cannot be moved in comes this way too.
        return !isSeekable(element) ||
               element.onSeek(*element.srcPort("src"), segment->rate, segment->format,
                              static_cast<GstSeekFlags>(segment->flags), GST_SEEK_TYPE_SET,
                              static_cast<gint64>(segment->start), GST_SEEK_TYPE_SET,
                              static_cast<gint64>(segment->stop));
    });
}

// ---- GstBaseTransform

GstFlowReturn filterOutput(GstBaseTransform* raw, GstBuffer** out) {
    *out = nullptr;
    return guarded(raw, "transform", GST_FLOW_ERROR, [&](Element& element) {
        GstFlowReturn ret = next(element, out);
        if (ret != GST_FLOW_OK || *out || !raw->queued_buf) {
            return ret;
        }
        Buffer in = Buffer::adopt(raw->queued_buf);
        raw->queued_buf = nullptr;
        ret = step(element, in);
        if (ret != GST_FLOW_OK) {
            element.nativeState().forget();
            return ret;
        }
        ret = next(element, out);
        return ret == GST_FLOW_OK && !*out ? GST_BASE_TRANSFORM_FLOW_DROPPED : ret;
    });
}

GstCaps* filterCaps(GstBaseTransform* raw, GstPadDirection direction, GstCaps* caps, GstCaps* filter) {
    GstCaps* out = guarded(raw, "caps", static_cast<GstCaps*>(nullptr), [&](Element& element) {
        return element.transformCaps(direction, Caps::borrow(caps), filter ? Caps::borrow(filter) : Caps()).release();
    });
    return out ? out : gst_caps_new_empty();
}

gboolean filterSetCaps(GstBaseTransform* raw, GstCaps* /*in*/, GstCaps* outCaps) {
    return guarded(raw, "caps", FALSE, [&](Element& element) -> gboolean {
        SinkPort& sink = *element.sinkPort("sink");
        SrcPort& src = *element.srcPort("src");
        const auto in = sink.currentCaps();
        if (!in) {
            return FALSE;
        }
        State& state = element.nativeState();
        state.settingCaps = true;
        src.setCaps(Caps::borrow(outCaps));
        const bool taken = element.onSinkCaps(sink, *in);
        state.settingCaps = false;
        const auto out = src.currentCaps();
        if (taken && out && !gst_caps_is_equal(out->get(), outCaps)) {
            GST_ELEMENT_ERROR(raw, CORE, NEGOTIATION,
                              ("It says after the fact that it makes something else. Say it in transformCaps()."), (nullptr));
            return FALSE;
        }
        return taken;
    });
}

gboolean filterSinkEvent(GstBaseTransform* raw, GstEvent* event) {
    return guarded(raw, "event", FALSE, [&](Element& element) { return element.sinkPort("sink")->handleEvent(event); });
}

gboolean filterSrcEvent(GstBaseTransform* raw, GstEvent* event) {
    return guarded(raw, "event", FALSE, [&](Element& element) { return element.srcPort("src")->handleEvent(event); });
}

gboolean filterQuery(GstBaseTransform* raw, GstPadDirection direction, GstQuery* query) {
    return guarded(raw, "query", FALSE, [&](Element& element) {
        return direction == GST_PAD_SINK ? element.sinkPort("sink")->handleQuery(query)
                                         : element.srcPort("src")->handleQuery(query);
    });
}

// Only so that the base class knows it changes buffers: filterOutput() does the work.
GstFlowReturn filterNever(GstBaseTransform* /*raw*/, GstBuffer* /*buffer*/) {
    return GST_FLOW_NOT_SUPPORTED;
}
GstFlowReturn filterNeverEither(GstBaseTransform* /*raw*/, GstBuffer* /*in*/, GstBuffer* /*out*/) {
    return GST_FLOW_NOT_SUPPORTED;
}

// ---- GstBaseSink

GstFlowReturn sinkRender(GstBaseSink* raw, GstBuffer* buffer) {
    return guarded(raw, "consume", GST_FLOW_ERROR, [&](Element& element) {
        Buffer in = Buffer::adopt(gst_buffer_ref(buffer));
        return element.step(in);
    });
}

gboolean sinkSetCaps(GstBaseSink* raw, GstCaps* caps) {
    return guarded(raw, "caps", FALSE, [&](Element& element) -> gboolean {
        return element.onSinkCaps(*element.sinkPort("sink"), Caps::borrow(caps));
    });
}

gboolean sinkEventOf(GstBaseSink* raw, GstEvent* event) {
    return guarded(raw, "event", FALSE, [&](Element& element) { return element.sinkPort("sink")->handleEvent(event); });
}

gboolean sinkQueryOf(GstBaseSink* raw, GstQuery* query) {
    return guarded(raw, "query", FALSE, [&](Element& element) { return element.sinkPort("sink")->handleQuery(query); });
}

// ---- both ends

template <typename Base>
gboolean unlock(Base* raw) {
    return guarded(raw, "unblock", FALSE, [](Element& element) -> gboolean {
        element.nativeState().unlocked = true;
        element.unblock();
        return TRUE;
    });
}

template <typename Base>
gboolean unlockStop(Base* raw) {
    return guarded(raw, "resume", FALSE, [](Element& element) -> gboolean {
        element.nativeState().unlocked = false;
        element.resume();
        return TRUE;
    });
}

}  // namespace

GType typeOf(NativeBase base) {
    switch (base) {
        case NativeBase::PushSrc:
            return GST_TYPE_PUSH_SRC;
        case NativeBase::BaseTransform:
            return GST_TYPE_BASE_TRANSFORM;
        case NativeBase::BaseSink:
            return GST_TYPE_BASE_SINK;
        case NativeBase::Element:
            break;
    }
    return GST_TYPE_ELEMENT;
}

void initClass(gpointer gClass, NativeBase base) {
    if (base == NativeBase::PushSrc) {
        auto* src = GST_BASE_SRC_CLASS(gClass);
        src->negotiate = &srcNegotiate;
        src->event = &srcEventOf;
        src->query = &srcQueryOf;
        src->is_seekable = &srcIsSeekable;
        src->do_seek = &srcDoSeek;
        src->unlock = &unlock<GstBaseSrc>;
        src->unlock_stop = &unlockStop<GstBaseSrc>;
        GST_PUSH_SRC_CLASS(gClass)->create = &srcCreate;
    } else if (base == NativeBase::BaseTransform) {
        auto* filter = GST_BASE_TRANSFORM_CLASS(gClass);
        filter->transform_caps = &filterCaps;
        filter->set_caps = &filterSetCaps;
        filter->sink_event = &filterSinkEvent;
        filter->src_event = &filterSrcEvent;
        filter->query = &filterQuery;
        filter->generate_output = &filterOutput;
        filter->transform = &filterNeverEither;
        filter->transform_ip = &filterNever;
    } else if (base == NativeBase::BaseSink) {
        auto* sink = GST_BASE_SINK_CLASS(gClass);
        sink->render = &sinkRender;
        sink->set_caps = &sinkSetCaps;
        sink->event = &sinkEventOf;
        sink->query = &sinkQueryOf;
        sink->unlock = &unlock<GstBaseSink>;
        sink->unlock_stop = &unlockStop<GstBaseSink>;
    }
}

std::shared_ptr<State> makeState(Element& element) {
    if (element.nativeBase() == NativeBase::PushSrc) {
        gst_base_src_set_format(GST_BASE_SRC(element.raw()), GST_FORMAT_TIME);
    }
    return std::make_shared<State>();
}

void reset(Element& element) {
    element.nativeState().forget();
    element.nativeState().unlocked = false;
}

GstFlowReturn give(Element& element, GstMiniObject* made) {
    State& state = element.nativeState();
    const bool source = element.nativeBase() == NativeBase::PushSrc;
    const bool buffer = GST_IS_BUFFER(made);
    const bool caps = !buffer && GST_EVENT_TYPE(made) == GST_EVENT_CAPS;
    const bool end = !buffer && GST_EVENT_TYPE(made) == GST_EVENT_EOS;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.stepping == std::this_thread::get_id() || (source && !caps && !end)) {
            state.made.push_back(made);
            return GST_FLOW_OK;
        }
    }
    GstPad* pad = element.srcPort("src")->pad();
    if (buffer) {  // of a filter that had something left at the end
        return gst_pad_push(pad, GST_BUFFER_CAST(made));
    }
    GstEvent* event = GST_EVENT_CAST(made);
    if (source && end) {  // wakes a wait in produce()
        return baseClass<GstElementClass>(element)->send_event(element.raw(), event) ? GST_FLOW_OK : GST_FLOW_ERROR;
    }
    if (caps && (source || state.settingCaps)) {
        if (source) {  // agreed on before the next buffer
            GstCaps* said = nullptr;
            gst_event_parse_caps(event, &said);
            state.caps = Caps::borrow(said);
            gst_pad_mark_reconfigure(pad);
        }
        gst_event_unref(event);
        return GST_FLOW_OK;
    }
    return deliver(element, event) ? GST_FLOW_OK : GST_FLOW_NOT_NEGOTIATED;
}

Buffer pooledBuffer(Element& element) {
    BufferPool pool;
    if (element.nativeBase() == NativeBase::PushSrc) {
        pool = BufferPool::adopt(gst_base_src_get_buffer_pool(GST_BASE_SRC(element.raw())));
    } else if (element.nativeBase() == NativeBase::BaseTransform) {
        pool = BufferPool::adopt(gst_base_transform_get_buffer_pool(GST_BASE_TRANSFORM(element.raw())));
    }
    Buffer out;
    if (pool.isValid() && pool.setActive(true)) {
        pool.acquire(out);
    }
    return out;
}

bool sinkEvent(Element& element, GstEvent* event) {
    if (element.nativeBase() == NativeBase::BaseSink) {
        return baseClass<GstBaseSinkClass>(element)->event(GST_BASE_SINK(element.raw()), event) != FALSE;
    }
    return baseClass<GstBaseTransformClass>(element)->sink_event(GST_BASE_TRANSFORM(element.raw()), event) != FALSE;
}

bool srcEvent(Element& element, GstEvent* event) {
    if (element.nativeBase() == NativeBase::PushSrc) {
        const bool done = baseClass<GstBaseSrcClass>(element)->event(GST_BASE_SRC(element.raw()), event) != FALSE;
        gst_event_unref(event);
        return done;
    }
    return baseClass<GstBaseTransformClass>(element)->src_event(GST_BASE_TRANSFORM(element.raw()), event) != FALSE;
}

bool query(Element& element, GstPadDirection direction, GstQuery* query) {
    switch (element.nativeBase()) {
        case NativeBase::PushSrc:
            return baseClass<GstBaseSrcClass>(element)->query(GST_BASE_SRC(element.raw()), query) != FALSE;
        case NativeBase::BaseTransform:
            return baseClass<GstBaseTransformClass>(element)->query(GST_BASE_TRANSFORM(element.raw()), direction, query) !=
                   FALSE;
        case NativeBase::BaseSink:
            return baseClass<GstBaseSinkClass>(element)->query(GST_BASE_SINK(element.raw()), query) != FALSE;
        case NativeBase::Element:
            break;
    }
    return false;
}

bool isSeekable(Element& element) {
    gboolean seekable = FALSE;
    gint64 start = 0;
    gint64 stop = -1;
    return element.querySeeking(*element.srcPort("src"), GST_FORMAT_TIME, seekable, start, stop) && seekable;
}

void setLive(Element& element, bool live) {
    if (element.nativeBase() == NativeBase::PushSrc) {
        gst_base_src_set_live(GST_BASE_SRC(element.raw()), live);
    }
}

void preferPull(Element& element, bool preferred) {
    if (element.nativeBase() == NativeBase::BaseSink) {
        GST_BASE_SINK(element.raw())->can_activate_pull = preferred;
    }
}

}  // namespace gps::elem::native
