#pragma once

#include <gst/gst.h>

#include <memory>

namespace gps::elem {

class Buffer;
class Caps;
class Element;

// Which class of GStreamer an element is made of. The archetypes say it (kNativeBase): a source is a GstPushSrc, a filter
// a GstBaseTransform, a sink a GstBaseSink, so preroll, clock, caps, buffer pools, quality of service, seeking and the end
// of a stream are GStreamer's own. An element of any other shape is a GstElement, and does these itself.
enum class NativeBase { Element, PushSrc, BaseTransform, BaseSink };

// Between an element written with this kit and the base class it is made of.
namespace native {

GType typeOf(NativeBase base);
// Makes the base class ask the element. gClass: of a type directly below typeOf(base).
void initClass(gpointer gClass, NativeBase base);

struct State;  // of one element
std::shared_ptr<State> makeState(Element& element);
void reset(Element& element);  // before it starts, and after it has stopped

// What the element gives to its src port: a buffer or an event (taken over). During a step it goes in the order it was
// given, when the step is done.
GstFlowReturn give(Element& element, GstMiniObject* made);
Buffer pooledBuffer(Element& element);  // from the pool agreed on with what comes next; invalid: there is none

// What the base class itself does with it, for an element that leaves it as it is.
bool sinkEvent(Element& element, GstEvent* event);
bool srcEvent(Element& element, GstEvent* event);
bool query(Element& element, GstPadDirection direction, GstQuery* query);
bool isSeekable(Element& element);

void setLive(Element& element, bool live);
void preferPull(Element& element, bool preferred);  // of a sink, where what comes before can

}  // namespace native

}  // namespace gps::elem
