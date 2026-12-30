// The archetypes are GStreamer's own base classes: what those give (their properties, live sources, seeking, a pool, an
// error when a source fails) works, and what an element may do inside its one function still does.
#include "gps_elem/archetypes.h"
#include "gps_elem/register.h"
#include "test_harness.h"

#include <gst/base/gstbasesink.h>
#include <gst/base/gstbasetransform.h>
#include <gst/base/gstpushsrc.h>

#include <atomic>
#include <string>
#include <vector>

namespace {

using namespace gps::elem;

// Counts up; can be moved in; two buffers a time, and other caps from the third pair on.
class Counter final : public SourceElement {
public:
    using SourceElement::SourceElement;

    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Counter", "Source", "Counts", "GstPipeStudio");
        addDefaultPorts(b, Caps::custom("application/x-number"));
    }

    bool start() override {
        m_next = 0;
        srcPort("src")->setCaps(Caps::fromString("application/x-number,kind=(string)low"));
        return SourceElement::start();
    }

    GstFlowReturn produce(SrcPort& src) override {
        if (g_wait && !driver().waitFor(g_wait)) {
            ++g_interrupted;
            return GST_FLOW_FLUSHING;
        }
        if (g_fails) {
            return GST_FLOW_ERROR;
        }
        if (m_next >= 10) {
            return GST_FLOW_EOS;
        }
        if (m_next == 4) {
            src.setCaps(Caps::fromString("application/x-number,kind=(string)high"));
        }
        for (int i = 0; i < 2; ++i) {
            Buffer buffer = Buffer::fromPod<int>(m_next);
            buffer.setPts(static_cast<GstClockTime>(m_next++) * GST_MSECOND);
            buffer.setDuration(GST_MSECOND);
            src.push(std::move(buffer));
        }
        return GST_FLOW_OK;
    }

    bool querySeeking(SrcPort&, GstFormat format, gboolean& can, gint64& start, gint64& stop) override {
        can = TRUE;
        start = 0;
        stop = 10 * GST_MSECOND;
        return format == GST_FORMAT_TIME;
    }
    bool onSeek(SrcPort&, double, GstFormat, GstSeekFlags, GstSeekType, gint64 start, GstSeekType, gint64) override {
        m_next = static_cast<int>(start / static_cast<gint64>(GST_MSECOND));
        return true;
    }

    static inline GstClockTime g_wait = 0;
    static inline bool g_fails = false;
    static inline std::atomic<int> g_interrupted{0};

private:
    int m_next = 0;
};

class LiveCounter final : public SourceElement {
public:
    explicit LiveCounter(GstElement* raw) : SourceElement(raw) { setLiveSource(true); }
    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Live counter", "Source", "Counts as time goes", "GstPipeStudio");
        addDefaultPorts(b);
    }
    GstFlowReturn produce(SrcPort& src) override {
        ++g_made;
        if (!driver().waitFor(5 * GST_MSECOND)) {
            return GST_FLOW_FLUSHING;
        }
        return src.push(Buffer::allocate(4));
    }
    static inline std::atomic<int> g_made{0};
};

class Keeper final : public SinkElement {
public:
    using SinkElement::SinkElement;
    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Keeper", "Sink", "Keeps the numbers", "GstPipeStudio");
        b.message("five", {"seen", "how"});
        b.message("never");
        addDefaultPorts(b);
    }
    bool onSinkCaps(SinkPort&, const Caps& caps) override {
        g_kinds += caps.optString("kind").value_or("?") + " ";
        return true;
    }
    GstFlowReturn consume(Buffer& buffer) override {
        const int number = buffer.asPod<int>().value_or(-1);
        g_numbers.push_back(number);
        if (number == 5) {
            post("five", "seen", G_TYPE_INT, number, "how", G_TYPE_STRING, "well");
        }
        return GST_FLOW_OK;
    }
    static inline std::vector<int> g_numbers;
    static inline std::string g_kinds;
};

// Every picture twice, none for the second, and one more at the end.
class Repeater final : public VideoFilterElement {
public:
    using VideoFilterElement::VideoFilterElement;
    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Repeater", "Filter/Video", "More and fewer pictures", "GstPipeStudio");
        addDefaultPorts(b);
    }
    GstFlowReturn transform(Buffer& in, SrcPort& src) override {
        if (++m_seen == 2) {
            return GST_FLOW_OK;
        }
        m_last = in;
        src.push(in);
        return src.push(std::move(in));
    }
    bool onSinkEvent(SinkPort& port, GstEvent* event) override {
        if (GST_EVENT_TYPE(event) == GST_EVENT_EOS) {
            srcPort("src")->push(std::move(m_last));
        }
        return VideoFilterElement::onSinkEvent(port, event);
    }

private:
    int m_seen = 0;
    Buffer m_last;
};

// Half as wide; says so before, and writes into what comes next's own buffers where there are any.
class Halver final : public VideoFilterElement {
public:
    using VideoFilterElement::VideoFilterElement;
    static void describe(ElementClassBuilder& b) {
        b.setMetadata("Halver", "Filter/Video", "Half as wide", "GstPipeStudio");
        VideoRawSpec spec;
        spec.formats = {"GRAY8"};
        addDefaultPorts(b, spec, spec);
    }
    Caps transformCaps(GstPadDirection direction, const Caps& caps, const Caps& filter) override {
        Caps out = Caps::adopt(gst_caps_copy(caps.get()));
        const auto width = caps.optInt("width");
        for (guint i = 0; i < gst_caps_get_size(out.get()); ++i) {
            GstStructure* s = gst_caps_get_structure(out.get(), i);
            if (width) {
                gst_structure_set(s, "width", G_TYPE_INT, direction == GST_PAD_SINK ? *width / 2 : *width * 2, nullptr);
            } else {
                gst_structure_remove_field(s, "width");
            }
        }
        return filter.isValid() ? out.intersect(filter) : out;
    }
    GstFlowReturn filterOutOfPlace(const VideoFrame& in, VideoFrame& out) override {
        g_width = out.width();
        for (int y = 0; y < out.height(); ++y) {
            for (int x = 0; x < out.width(); ++x) {
                out.row(0, y)[x] = in.row(0, y)[2 * x];
            }
        }
        return GST_FLOW_OK;
    }
    static inline std::atomic<int> g_width{0};
};

GstElement* launch(const std::string& line) {
    GError* error = nullptr;
    GstElement* pipe = gst_parse_launch(line.c_str(), &error);
    if (error) {
        fprintf(stderr, "%s\n", error->message);
    }
    TEST_CHECK(pipe && !error);
    return pipe;
}

void end(GstElement* pipe) {
    gst_element_set_state(pipe, GST_STATE_NULL);
    gst_object_unref(pipe);
}

std::string numbers() {
    std::string text;
    for (int n : Keeper::g_numbers) {
        text += std::to_string(n) + " ";
    }
    Keeper::g_numbers.clear();
    return text;
}

int countOf(const std::string& line) {
    GstElement* pipe = launch(line + " ! fakesink name=f signal-handoffs=true");
    GstElement* sink = gst_bin_get_by_name(GST_BIN(pipe), "f");
    std::atomic<int> seen{0};
    g_signal_connect(sink, "handoff",
                     G_CALLBACK(+[](GstElement*, GstBuffer*, GstPad*, gpointer n) { ++*static_cast<std::atomic<int>*>(n); }),
                     &seen);
    gst_object_unref(sink);
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_EOS);
    end(pipe);
    return seen;
}

void theyAreGStreamersOwn() {
    GstElement* src = gst_element_factory_make("ncounter", nullptr);
    GstElement* filter = gst_element_factory_make("nrepeater", nullptr);
    GstElement* sink = gst_element_factory_make("nkeeper", nullptr);
    TEST_CHECK(GST_IS_PUSH_SRC(src));
    TEST_CHECK(GST_IS_BASE_TRANSFORM(filter));
    TEST_CHECK(GST_IS_BASE_SINK(sink));
    TEST_CHECK(g_object_class_find_property(G_OBJECT_GET_CLASS(src), "num-buffers"));
    TEST_CHECK(g_object_class_find_property(G_OBJECT_GET_CLASS(filter), "qos"));
    TEST_CHECK(g_object_class_find_property(G_OBJECT_GET_CLASS(sink), "sync"));
    gst_object_unref(src);
    gst_object_unref(filter);
    gst_object_unref(sink);
}

void aSourceCountsChangesItsCapsAndEnds() {
    GstElement* pipe = launch("ncounter ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_EOS);
    end(pipe);
    TEST_EQ(numbers(), std::string("0 1 2 3 4 5 6 7 8 9 "));
    TEST_EQ(Keeper::g_kinds, std::string("low high "));

    pipe = launch("ncounter num-buffers=3 ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_EOS);
    end(pipe);
    TEST_EQ(numbers(), std::string("0 1 2 "));
}

void anElementTellsTheProgram() {
    GstElement* pipe = launch("ncounter ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    GstBus* bus = gst_element_get_bus(pipe);
    GstMessage* told = gst_bus_timed_pop_filtered(bus, 5 * GST_SECOND, GST_MESSAGE_ELEMENT);
    TEST_CHECK(told && gst_message_has_name(told, "five"));
    GstElementFactory* keeper = gst_element_factory_find("nkeeper");
    const char* messages = gst_element_factory_get_metadata(keeper, "messages");
    TEST_CHECK(messages && std::string(messages) == "five: seen, how; never");
    gst_object_unref(keeper);
    int seen = 0;
    TEST_CHECK(gst_structure_get_int(gst_message_get_structure(told), "seen", &seen));
    TEST_EQ(seen, 5);
    gst_message_unref(told);
    gst_object_unref(bus);
    end(pipe);
    numbers();
}

void aSourceIsMovedIn() {
    GstElement* pipe = launch("ncounter ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PAUSED);
    TEST_EQ(gst_element_get_state(pipe, nullptr, nullptr, 5 * GST_SECOND), GST_STATE_CHANGE_SUCCESS);
    TEST_CHECK(gst_element_seek_simple(pipe, GST_FORMAT_TIME, GST_SEEK_FLAG_FLUSH, 7 * GST_MSECOND));
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_EOS);
    end(pipe);
    TEST_EQ(numbers(), std::string("7 8 9 10 "));  // two at a time
}

void aSourceThatWaitsStopsAtOnceAndSaysWhenItFails() {
    Counter::g_wait = 60 * GST_SECOND;
    GstElement* pipe = launch("ncounter ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    g_usleep(50000);
    const gint64 before = g_get_monotonic_time();
    end(pipe);
    TEST_CHECK(g_get_monotonic_time() - before < G_USEC_PER_SEC);
    TEST_CHECK(Counter::g_interrupted > 0);
    // An end that is asked for from outside comes while it waits, too.
    pipe = launch("ncounter ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    g_usleep(50000);
    TEST_CHECK(gst_element_send_event(pipe, gst_event_new_eos()));
    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_EOS);
    end(pipe);
    Counter::g_wait = 0;
    numbers();

    Counter::g_fails = true;
    pipe = launch("ncounter ! nkeeper sync=false");
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    TEST_EQ(waitForBusTerminal(pipe), GST_MESSAGE_ERROR);
    end(pipe);
    Counter::g_fails = false;
}

void aLiveSourceStartsWhenItPlaysAndGoesOnAfterAPause() {
    GstElement* pipe = launch("nlive ! fakesink sync=false");
    TEST_EQ(gst_element_set_state(pipe, GST_STATE_PAUSED), GST_STATE_CHANGE_NO_PREROLL);
    g_usleep(40000);
    TEST_EQ(LiveCounter::g_made.load(), 0);
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    g_usleep(100000);
    TEST_CHECK(LiveCounter::g_made > 3);
    gst_element_set_state(pipe, GST_STATE_PAUSED);
    g_usleep(40000);
    const int paused = LiveCounter::g_made;
    g_usleep(40000);
    TEST_EQ(LiveCounter::g_made.load(), paused);
    gst_element_set_state(pipe, GST_STATE_PLAYING);
    g_usleep(100000);
    TEST_CHECK(LiveCounter::g_made > paused + 3);
    end(pipe);
}

void aFilterGivesMoreAndFewer() {
    const std::string source = "videotestsrc num-buffers=3 ! video/x-raw,format=GRAY8,width=64,height=16 ! ";
    TEST_EQ(countOf(source + "nrepeater"), 5);  // 2 + 0 + 2, and one at the end
    TEST_EQ(countOf(source + "nhalver ! video/x-raw,width=32"), 3);
    TEST_EQ(Halver::g_width.load(), 32);
    // What comes next decides, and the source gives what the filter needs for it.
    TEST_EQ(countOf("videotestsrc num-buffers=2 ! nhalver ! video/x-raw,width=20,height=10"), 2);
    TEST_EQ(Halver::g_width.load(), 20);
}

}  // namespace

int main(int argc, char** argv) {
    initGst(&argc, &argv);
    TEST_CHECK(registerElementStatic<Counter>("ncounter"));
    TEST_CHECK(registerElementStatic<LiveCounter>("nlive"));
    TEST_CHECK(registerElementStatic<Keeper>("nkeeper"));
    TEST_CHECK(registerElementStatic<Repeater>("nrepeater"));
    TEST_CHECK(registerElementStatic<Halver>("nhalver"));
    theyAreGStreamersOwn();
    aSourceCountsChangesItsCapsAndEnds();
    anElementTellsTheProgram();
    aSourceIsMovedIn();
    aSourceThatWaitsStopsAtOnceAndSaysWhenItFails();
    aLiveSourceStartsWhenItPlaysAndGoesOnAfterAPause();
    aFilterGivesMoreAndFewer();
    return 0;
}
