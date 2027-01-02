// pipeline.cc – see pipeline.h.
// SPDX-License-Identifier: MIT
#include "gst/pipeline/pipeline.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "gst/base/gst.h"
#include "gst/base/log.h"
#include "gst/culprit/culprit.h"
#include "gst/mainloop/mainloop.h"
#include "gst/mismatch/mismatch.h"
#include "gst/pipeline/ending.h"
#include "gst/pipeline/frames.h"
#include "gst/pipeline/inbin.h"
#include "gst/pipeline/marks.h"
#include "gst/pipeline/meter.h"
#include "gst/registry/registry.h"
#include "gst/value/value.h"
#include "model/meter/meter.h"
#include "model/mismatch/mismatch.h"
#include "model/padkey/padkey.h"
#include "model/plan/plan.h"
#include "os/packages/packages.h"

namespace gps::gst {
namespace {

using model::SinkPadKey;
using model::SrcPadKey;

// The temporary end of a free src pad names its three factories and two pads:
// core plumbing, the one exception to "the engine knows no element by name".
const char* const kQueueFactory = "queue";
const char* const kTypefindFactory = "typefind";
const char* const kFakesinkFactory = "fakesink";
const char* const kEndSinkPad = "sink";  // of the queue and of the fakesink

// What each screen (ximagesink, xvimagesink, glimagesink, waylandsink) reports
// as an error when its window is closed.
constexpr std::string_view kWindowClosed = "Output window was closed";

// GStreamer's own kinds for a file, a place or a value that will not do.
bool IsOfSetting(const GError* error) {
  return error->domain == GST_RESOURCE_ERROR ||
         g_error_matches(error, GST_LIBRARY_ERROR, GST_LIBRARY_ERROR_SETTINGS);
}

std::string CapsText(const GstCaps* caps) {
  return caps ? Take(gst_caps_to_string(caps)) : "";
}

std::string Cut(const std::string& text, size_t length = 160) {
  return text.size() <= length ? text : text.substr(0, length) + "...";
}

// Those that this computer has.
std::vector<std::string> Installed(const std::vector<std::string>& factories) {
  std::vector<std::string> out;
  for (const std::string& name : factories) {
    if (GstElementFactory* known = gst_element_factory_find(name.c_str())) {
      out.push_back(name);
      gst_object_unref(known);
    }
  }
  return out;
}

struct Why {
  std::string reason;
  std::vector<std::string> between = {};
  bool before_caps = false;
  std::optional<BadLink> further_on = {};  // see LinkRefusal
};

// Why GStreamer refused a link, from the pads' own caps; GStreamer only answers
// yes or no. filter: the caps written on the link, or null. owner: the plan's
// element a pad belongs to.
Why WhyRefused(const std::string& giver, GstPad* src, GstPad* sink,
               GstCaps* filter,
               const std::function<std::string(GstPad*)>& owner) {
  if (gst_pad_is_linked(sink)) return {"the sink pad is already linked"};
  GstCaps* made = gst_pad_query_caps(src, nullptr);
  GstCaps* given =
      filter ? gst_caps_intersect(made, filter) : gst_caps_ref(made);
  GstCaps* taken = gst_pad_query_caps(sink, nullptr);
  model::Mismatch m;
  std::string taker;
  std::optional<BadLink> further_on;
  if (gst_caps_is_empty(given)) {  // the link asks for what src cannot make
    m = model::MismatchOf(Structures(made), Structures(filter));
  } else if (!gst_caps_can_intersect(given, taken)) {
    BadLink bad = WhoRefuses(src, sink, given);
    m = model::MismatchOf(bad.given, bad.asked);
    taker = owner(bad.sink.get());
    if ((bad.of_its_own || bad.beside) && !m.given.empty()) {
      further_on = std::move(bad);
    }
  }
  gst_caps_unref(made);
  gst_caps_unref(given);
  gst_caps_unref(taken);
  if (m.given.empty()) return {"GStreamer refused the link"};
  if (further_on) {
    return {
        "what is behind it cannot be linked", {}, false, std::move(further_on)};
  }
  m.between = Installed(m.between);
  return {model::Sentence(m, giver, taker, filter != nullptr), m.between,
          taker.empty()};
}

// The caps of what comes to an element with one sink pad; "": it has none yet,
// or another number of pads.
std::string GivenTo(GstElement* element) {
  std::string given;
  const std::vector<GstPad*> pads = PadsOf(element, &GstElement::sinkpads);
  GstCaps* const caps =
      pads.size() == 1 ? gst_pad_get_current_caps(pads.front()) : nullptr;
  if (caps != nullptr) given = Take(gst_caps_to_string(caps));
  if (caps != nullptr) gst_caps_unref(caps);
  for (GstPad* pad : pads) gst_object_unref(pad);
  return given;
}

// What a source was to open, without the name and the password in it.
std::string AddressOf(GstElement* element) {
  if (!GST_IS_URI_HANDLER(element)) return "";
  const std::string text =
      Take(gst_uri_handler_get_uri(GST_URI_HANDLER(element)));
  GstUri* const uri = gst_uri_from_string(text.c_str());
  if (uri == nullptr) return "";
  gst_uri_set_userinfo(uri, nullptr);
  const std::string open = Take(gst_uri_to_string(uri));
  gst_uri_unref(uri);
  return open;
}

bool Comes(GstPadPresence how, GstElement* element,
           const std::string& template_name) {
  GstPadTemplate* t =
      element ? gst_element_class_get_pad_template(
                    GST_ELEMENT_GET_CLASS(element), template_name.c_str())
              : nullptr;
  return t && GST_PAD_TEMPLATE_PRESENCE(t) == how;
}

// Whether a link waits for this pad: it comes later, and is named by its
// template or by a name of its own ("audio_0_0122").
bool ComesLater(GstElement* element, const std::string& name) {
  if (Comes(GST_PAD_SOMETIMES, element, name)) return true;
  if (!element) return false;
  GstElementClass* const its = GST_ELEMENT_GET_CLASS(element);
  if (gst_element_class_get_pad_template(its, name.c_str())) return false;
  for (GList* l = gst_element_class_get_pad_template_list(its); l;
       l = l->next) {
    GstPadTemplate* const t = GST_PAD_TEMPLATE(l->data);
    if (GST_PAD_TEMPLATE_DIRECTION(t) == GST_PAD_SRC &&
        GST_PAD_TEMPLATE_PRESENCE(t) == GST_PAD_SOMETIMES) {
      return true;
    }
  }
  return false;
}

// A Request pad by its template; elements that refuse the bare template
// (nvstreammux) get sink_0, sink_1, ...
GstPad* RequestPadOrNumbered(GstElement* element,
                             const std::string& template_name,
                             const LogFn& say) {
  if (GstPad* pad = RequestPad(element, template_name)) return pad;
  for (unsigned n = 0; n < 64; ++n) {
    const std::string numbered = model::ExpandSlot(template_name, n);
    if (numbered.empty()) return nullptr;
    if (GstPad* existing =
            gst_element_get_static_pad(element, numbered.c_str())) {
      gst_object_unref(existing);
      continue;
    }
    if (GstPad* pad = RequestPad(element, numbered)) {
      if (say) {
        say("request: '" + template_name + "' was not accepted, asked for '" +
            numbered + "'");
      }
      return pad;
    }
  }
  return nullptr;
}

}  // namespace

struct LivePipeline::Impl {
  struct PadInfo {
    SrcPadKey key;
    GstPad* pad = nullptr;
    std::string template_name;
    model::PadPresence presence = model::PadPresence::kSometimes;
    bool linked = false, unknown_data = false;
    bool spare = false;  // as in PadState
    int end = -1;        // index into ends
  };
  struct End {
    GstElement *bin = nullptr, *typefind = nullptr,
               *fakesink = nullptr;  // each holds a reference
  };
  enum class Link { kDone, kRefused, kFailed };

  model::Plan plan;
  FreePadMode free_pad_mode = FreePadMode::kFree;
  LogFn log;
  gint64 started = g_get_monotonic_time();
  GstElement* pipeline = nullptr;  // what the elements are built in: our own
                                   // pipeline, or a bin someone else owns
  bool owns_pipeline = true;
  GstBus* bus = nullptr;
  bool stopped = false;
  bool live = false;
  std::unique_ptr<Meter> meter;    // only with Options::meter
  std::unique_ptr<Marks> marks;    // only with Options::mark
  std::unique_ptr<Frames> frames;  // the host ports

  mutable std::recursive_mutex mutex;
  Ender::Nodes nodes;  // plan order; each holds a reference
  Ender ender{pipeline, nodes};
  MainLoop main_loop{std::chrono::seconds(5)};  // on PollBus' thread only
  std::deque<PadInfo>
      pads;  // deque: a nested pad-added must not move a PadInfo in use
  std::vector<End> ends;
  std::set<GstPad*> handled;
  std::map<const model::Plan::Link*, GstPad*>
      reserved;  // Request sink pads whose link waits for its src pad; each
                 // holds a reference
  std::map<std::pair<std::string, std::string>, int>
      seen;  // (element, template) -> pads so far
  // Looks in a row, see SayDoneAgain(); on PollBus' thread only.
  int waits_for_nobody = 0;
  std::set<SrcPadKey> arrived;
  std::vector<SrcPadKey> missing, free_pads;
  std::vector<LinkRefusal> refused;
  std::optional<BuildError> failure;

  void Say(const std::string& line) const {
    if (!log) return;
    char stamp[32];
    std::snprintf(stamp, sizeof stamp, "%8.1f ms  ",
                  (g_get_monotonic_time() - started) / 1000.0);
    log(stamp + line);
  }

  void Fail(const std::string& element, const std::string& message) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    Say("problem " + element + ": " + message);
    if (!failure) {
      failure = BuildError{
          element,
          message};  // the first one is the cause, later ones follow from it
    }
  }

  GstElement* ByName(const std::string& name) const {
    for (const auto& n : nodes) {
      if (n.first == name) return n.second;
    }
    return nullptr;
  }

  std::optional<BuildError> WriteParam(const std::string& name,
                                       const std::string& text) const {
    if (const auto unknown = model::CheckValues(plan, {{name, text}})) {
      return BuildError{"", unknown->message};
    }
    const model::Plan::Param* p = plan.param(name);
    GstElement* element = ByName(p->element);
    if (!element) {
      return BuildError{p->element, "parameter '" + name +
                                        "': the pipeline has no element " +
                                        p->element};
    }
    if (auto bad = SetProperty(G_OBJECT(element), p->property, text,
                               p->element + "." + p->property)) {
      return BuildError{p->element, *bad};
    }
    Say("parameter: " + name + " -> " + p->element + "." + p->property + " = " +
        text);
    return std::nullopt;
  }

  // Everything that is not installed is told at once, not one thing per try.
  std::optional<BuildError> Absent() const {
    std::vector<std::string> factories;
    for (const auto& pe : plan.elements) factories.push_back(pe.factory);
    const std::vector<os::Absent> absent = NotInstalled(factories);
    if (absent.empty()) return std::nullopt;
    const auto first = std::ranges::find(plan.elements, absent.front().element,
                                         &model::Plan::Element::factory);
    return BuildError{first->name, os::Say(absent), absent};
  }

  std::optional<BuildError> Build(const Options& options) {
    if (auto error = Absent()) return error;
    frames = std::make_unique<Frames>(options.host_ports, plan);

    // 1. Every element first: a link target must exist before the first pad is
    // handled.
    for (const model::Plan::Element& pe : plan.elements) {
      GstElement* element =
          gst_element_factory_make(pe.factory.c_str(), pe.name.c_str());
      if (!element) {
        return BuildError{pe.name, pe.name + ": unable to create element '" +
                                       pe.factory + "'"};
      }
      Say("element: " + pe.name + " (" + pe.factory + ")");
      for (const auto& kv : pe.props) {
        if (auto bad = SetProperty(G_OBJECT(element), kv.first, kv.second,
                                   pe.name + "." + kv.first)) {
          gst_object_unref(element);
          return BuildError{pe.name, *bad};
        }
        Say("property: " + pe.name + "." + kv.first + " = " + kv.second);
      }
      if (owns_pipeline && pe.factory == kProgramsEnd) {
        // No program takes the pictures here. An end that waits for one holds
        // up the rest, and never comes to its own.
        g_object_set(element, "drop", TRUE, "max-buffers", 1, "wait-on-eos",
                     FALSE, nullptr);
        Say(pe.name + " is a program's end: here its pictures are let go");
      }
      if (!gst_bin_add(GST_BIN(pipeline), element)) {
        return BuildError{pe.name,
                          "unable to add " + pe.name + " to the pipeline"};
      }
      nodes.emplace_back(pe.name, GST_ELEMENT(gst_object_ref(element)));
    }

    // 2. One handler serves every kind of src pad.
    if (options.meter) meter = std::make_unique<Meter>(pipeline);
    if (options.mark) marks = std::make_unique<Marks>();
    for (auto& node : nodes) {
      if (meter && !frames->Owns(node.first)) {
        meter->Watch(node.first, node.second);
      }
      if (marks) marks->Watch(node.second);
      g_signal_connect(node.second, "pad-added", G_CALLBACK(OnPadAdded), this);
      g_signal_connect(node.second, "no-more-pads", G_CALLBACK(OnNoMorePads),
                       this);
    }

    // 3. The pads that exist now: Always ones in the element's own order
    // (creation order, measured on 1.20), then the Request ones the plan asks
    // for.
    for (auto& node : nodes) {
      for (GstPad* pad : PadsOf(node.second, &GstElement::srcpads)) {
        OnSrcPad(node.second, pad);
        gst_object_unref(pad);
      }
    }
    for (const model::Plan::Element& pe : plan.elements) {
      for (const auto& request : pe.request_src) {
        for (int i = 0; i < request.second; ++i) {
          GstElement* element = ByName(pe.name);
          GstPad* pad = RequestPadOrNumbered(
              element, request.first, [this](const std::string& l) { Say(l); });
          if (!pad) {
            return BuildError{pe.name, pe.name + ": unable to request pad '" +
                                           request.first + "'"};
          }
          Say("request pad: " + pe.name + "." + GST_PAD_NAME(pad));
          OnSrcPad(element, pad);  // pad-added fired already; the handled set
                                   // drops the repeat
          gst_object_unref(pad);
        }
      }
    }
    ReserveSinks();
    if (free_pad_mode == FreePadMode::kGhostFree) GhostFreeSinks();
    frames->Attach([this](const std::string& name) { return ByName(name); });
    CheckNamed();
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return failure;
  }

  // Sometimes pads come in another order each time, and a Request sink pad's
  // number can matter (nvstreammux: the stream's): the pads they will be linked
  // to are asked for now, in the links' order.
  void ReserveSinks() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      GstElement* sink = ByName(l.sink.element);
      if (arrived.count(l.src) ||
          !ComesLater(ByName(l.src.element), l.src.template_name) ||
          !Comes(GST_PAD_REQUEST, sink, l.sink.name)) {
        continue;
      }
      if (GstPad* pad = RequestPadOrNumbered(
              sink, l.sink.name, [this](const std::string& s) { Say(s); })) {
        reserved[&l] = pad;
      }
    }
  }

  static void OnPadAdded(GstElement* element, GstPad* pad, gpointer self) {
    Impl* impl = static_cast<Impl*>(self);
    if (impl->meter) {
      impl->meter->WatchPad(GST_OBJECT_NAME(element),
                            pad);  // before a link lets data through
    }
    if (impl->marks) impl->marks->WatchPad(pad);
    impl->OnSrcPad(element, pad);
  }

  static void OnNoMorePads(GstElement* element, gpointer self) {
    Impl* impl = static_cast<Impl*>(self);
    impl->Say(std::string("no-more-pads: ") + GST_OBJECT_NAME(element));
    impl->CheckNumbered(GST_OBJECT_NAME(element));
  }

  // The one function every src pad goes through, Always, Sometimes and Request
  // alike.
  void OnSrcPad(GstElement* element, GstPad* pad) {
    if (GST_PAD_DIRECTION(pad) != GST_PAD_SRC) return;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (stopped || !handled.insert(pad).second) return;

    const std::string element_name = GST_OBJECT_NAME(element);
    const std::string pad_name = GST_PAD_NAME(pad);
    const auto [template_name, presence] = pad_origin(pad);
    const bool always = presence == model::PadPresence::kAlways;
    int& ordinal = seen[{element_name, template_name}];
    PadInfo info;
    info.key =
        model::SrcKeyOf(element_name, pad_name, template_name, always, ordinal);
    info.pad = GST_PAD(gst_object_ref(pad));
    info.template_name = template_name;
    info.presence = presence;
    if (!always) ++ordinal;
    const model::Plan::Link* wanted = nullptr;
    for (const model::Plan::Link& l : plan.links) {
      if (l.src == info.key ||
          // How files from before 1.0 name the pad of autovideosrc, oggdemux
          // and others.
          l.src == SrcPadKey{element_name, pad_name, 0}) {
        wanted = &l;
        info.key = l.src;
      }
    }
    info.spare = !wanted && presence == model::PadPresence::kSometimes &&
                 LinksLateOutputOf(element_name);
    arrived.insert(info.key);
    pads.push_back(info);
    PadInfo& stored = pads.back();
    Say("src pad: " + element_name + "." + pad_name + " [" +
        model::PadText(info.key) + "]");

    if (wanted) {
      const Link result = link(stored, *wanted);
      if (result == Link::kDone) {
        stored.linked = true;
        return;
      }
      if (result == Link::kFailed) return;  // Fail() told why
      // refused: the pad stays free, so it is treated like any other free pad
    }
    if (stored.spare && free_pad_mode != FreePadMode::kGhostFree) {
      Say("not used: " + model::DisplayName(info.key));
      return;
    }
    if (free_pad_mode == FreePadMode::kTemporaryEnd) {
      AttachEnd(stored);
      return;
    }
    if (free_pad_mode == FreePadMode::kGhostFree) {
      Ghost(element_name, stored.pad);
      return;
    }
    free_pads.push_back(info.key);
    Say("free src pad: " + model::DisplayName(info.key));
  }

  bool LinksLateOutputOf(const std::string& element) const {
    return std::ranges::any_of(plan.links, [&](const model::Plan::Link& l) {
      return l.src.element == element && l.src.ordinal >= 0;
    });
  }

  // queue ! typefind ! fakesink in a bin of its own, behind a free src pad: it
  // reads the pad's caps.
  void AttachEnd(PadInfo& info) {
    const std::string name =
        "temp_" + info.key.element + "_" + GST_PAD_NAME(info.pad);
    GstElement* bin = gst_bin_new(name.c_str());
    GstElement* queue = gst_element_factory_make(kQueueFactory, nullptr);
    GstElement* typefind = gst_element_factory_make(kTypefindFactory, nullptr);
    GstElement* fakesink = gst_element_factory_make(kFakesinkFactory, nullptr);
    if (!queue || !typefind || !fakesink) {
      for (GstElement* e : {queue, typefind, fakesink}) {
        if (e) gst_object_unref(e);
      }
      gst_object_unref(bin);
      Fail(info.key.element,
           "unable to build a temporary end: queue, typefind or fakesink is "
           "missing");
      return;
    }
    gst_bin_add_many(GST_BIN(bin), queue, typefind, fakesink, nullptr);
    gst_element_link_many(queue, typefind, fakesink, nullptr);
    GstPad* inner = gst_element_get_static_pad(queue, kEndSinkPad);
    GstPad* ghost = gst_ghost_pad_new(kEndSinkPad, inner);
    gst_element_add_pad(bin, ghost);
    gst_object_unref(inner);
    ends.push_back({GST_ELEMENT(gst_object_ref(bin)),
                    GST_ELEMENT(gst_object_ref(typefind)),
                    GST_ELEMENT(gst_object_ref(fakesink))});
    info.end = static_cast<int>(ends.size()) - 1;
    gst_bin_add(GST_BIN(pipeline), bin);
    if (GST_PAD_LINK_FAILED(gst_pad_link(info.pad, ghost))) {
      Fail(info.key.element, "unable to link a temporary end to " +
                                 info.key.element + "." +
                                 GST_PAD_NAME(info.pad));
      return;
    }
    gst_element_sync_state_with_parent(bin);
    Say("temporary end: " + name);
  }

  void Ghost(const std::string& element, GstPad* pad) {
    const std::string name = model::OpenName(element, GST_PAD_NAME(pad));
    // The bin's class may have announced it (BinDefinition::pads).
    GstPadTemplate* announced = gst_element_class_get_pad_template(
        GST_ELEMENT_GET_CLASS(pipeline), name.c_str());
    GstPad* g = announced ? gst_ghost_pad_new_from_template(name.c_str(), pad,
                                                            announced)
                          : gst_ghost_pad_new(name.c_str(), pad);
    gst_pad_set_active(g, TRUE);
    if (!gst_element_add_pad(pipeline, g)) {
      Fail(element, "unable to add the ghost pad " + name);
      return;
    }
    Say("ghost pad: " + name);
  }

  // The Always sink pads no planned link goes to. One whose link waits for a
  // Sometimes pad is not free.
  void GhostFreeSinks() {
    for (const auto& node : nodes) {
      for (GstPad* pad : PadsOf(node.second, &GstElement::sinkpads)) {
        const SinkPadKey key{node.first, GST_PAD_NAME(pad)};
        const bool planned = std::any_of(
            plan.links.begin(), plan.links.end(),
            [&](const model::Plan::Link& l) { return l.sink == key; });
        if (!planned &&
            pad_origin(pad).presence == model::PadPresence::kAlways) {
          Ghost(node.first, pad);
        }
        gst_object_unref(pad);
      }
    }
  }

  // True when src is the typefind of a temporary end: that pad now carries
  // unknown data.
  bool MarkUnknownData(GstObject* src) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (PadInfo& p : pads) {
      if (p.end < 0 || GST_OBJECT(ends[p.end].typefind) != src) continue;
      p.unknown_data = true;
      Say("unknown data: " + model::DisplayName(p.key));
      return true;
    }
    return false;
  }

  static bool HasCaps(GstPad* pad) {
    GstCaps* caps = gst_pad_get_current_caps(pad);
    if (caps) gst_caps_unref(caps);
    return caps != nullptr;
  }

  bool EndsHaveCaps() const {
    for (const PadInfo& p : pads) {
      if (p.end < 0 || p.unknown_data) continue;
      GstPad* sink =
          gst_element_get_static_pad(ends[p.end].fakesink, kEndSinkPad);
      const bool has = HasCaps(sink);
      gst_object_unref(sink);
      if (!has) return false;
    }
    return true;
  }

  bool AllPlannedLinksConnected() const {
    for (const model::Plan::Link& l : plan.links) {
      if (std::none_of(pads.begin(), pads.end(), [&](const PadInfo& p) {
            return p.key == l.src && p.linked;
          })) {
        return false;
      }
    }
    for (const auto& node :
         nodes) {  // an element with Sometimes src pads has made at least one
      GstElementFactory* factory = gst_element_get_factory(node.second);
      if (!factory) continue;
      bool sometimes = false;
      for (const GList* t =
               gst_element_factory_get_static_pad_templates(factory);
           t && !sometimes; t = t->next) {
        const auto* tmpl = static_cast<const GstStaticPadTemplate*>(t->data);
        sometimes = tmpl->direction == GST_PAD_SRC &&
                    tmpl->presence == GST_PAD_SOMETIMES;
      }
      if (sometimes &&
          std::none_of(pads.begin(), pads.end(), [&](const PadInfo& p) {
            return p.key.element == node.first;
          })) {
        return false;
      }
    }
    return true;
  }

  bool AllLinkedPadsHaveCaps() const {
    if (pads.empty() || !AllPlannedLinksConnected() || !EndsHaveCaps()) {
      return false;
    }
    for (const PadInfo& p : pads) {
      if (!p.linked) continue;
      if (!HasCaps(p.pad)) return false;
      if (GstPad* peer = gst_pad_get_peer(p.pad)) {
        const bool has = HasCaps(peer);
        gst_object_unref(peer);
        if (!has) return false;
      }
    }
    return true;
  }

  int Negotiated() const {
    return static_cast<int>(std::count_if(
        pads.begin(), pads.end(),
        [](const PadInfo& p) { return p.linked && HasCaps(p.pad); }));
  }

  std::vector<PadState> PadStates() const {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    std::vector<PadState> out;
    for (const auto& node : nodes) {
      for (const PadInfo& info : pads) {
        if (info.key.element != node.first) continue;
        PadState r;
        r.element = info.key.element;
        r.pad = GST_PAD_NAME(info.pad);
        r.identity = model::PadText(info.key);
        r.template_name = info.template_name;
        r.presence = info.presence;
        r.is_src = true;
        r.linked = info.linked;
        r.temporary_end = info.end >= 0;
        r.spare = info.spare;
        r.unknown_data = info.unknown_data;
        if (meter) r.passed = meter->Passed(info.pad);
        GstPad* read_from = info.end >= 0
                                ? gst_element_get_static_pad(
                                      ends[info.end].fakesink, kEndSinkPad)
                                : info.pad;
        GstCaps* caps = gst_pad_get_current_caps(
            read_from);  // a free pad has no caps of its own, its end has
        r.caps = CapsText(caps);
        if (caps) gst_caps_unref(caps);
        if (read_from != info.pad) gst_object_unref(read_from);
        GstCaps* allowed = gst_pad_get_allowed_caps(info.pad);
        r.allowed = CapsText(allowed);
        r.allowed_structures = Structures(allowed);
        if (allowed) gst_caps_unref(allowed);
        out.push_back(std::move(r));
      }
      for (GstPad* pad : PadsOf(node.second, &GstElement::sinkpads)) {
        PadState r;
        r.element = node.first;
        r.pad = GST_PAD_NAME(pad);
        const PadOrigin origin = pad_origin(pad);
        r.template_name = origin.template_name;
        r.presence = origin.presence;
        r.identity =
            model::SinkKeyOf(r.element, r.pad, r.template_name, r.presence)
                .name;
        r.linked = gst_pad_is_linked(pad);
        if (meter) r.passed = meter->Passed(pad);
        GstCaps* caps = gst_pad_get_current_caps(pad);
        r.caps = CapsText(caps);
        if (caps) gst_caps_unref(caps);
        out.push_back(std::move(r));
        gst_object_unref(pad);
      }
    }
    return out;
  }

  // The filter that a link with caps has put there would stay in NULL. Only
  // that one: a source that takes its end just now holds its own state, and
  // waits for the thread that is here.
  static void StartFilterBehind(GstPad* pad) {
    GstPad* const peer = gst_pad_get_peer(pad);
    GstElement* const filter =
        peer ? gst_pad_get_parent_element(peer) : nullptr;
    if (filter) gst_element_sync_state_with_parent(filter);
    if (filter) gst_object_unref(filter);
    if (peer) gst_object_unref(peer);
  }

  Link link(PadInfo& info, const model::Plan::Link& l) {
    const std::string label =
        model::DisplayName(info.key) + " -> " + model::DisplayName(l.sink);
    GstElement* sink_element = ByName(l.sink.element);
    if (!sink_element) {
      Fail(info.key.element, label + ": the target element does not exist");
      return Link::kFailed;
    }
    auto refuse = [&](const Why& why, bool at_sink = false) {
      const auto place = why.further_on ? Tell(*why.further_on) : std::nullopt;
      const std::string& reason = place ? place->message : why.reason;
      refused.push_back({info.key, l.sink, reason, at_sink, why.between,
                         why.before_caps, place});
      Say("refused: " + label + ": " + reason);
      return Link::kRefused;
    };

    // A Request template asks for a new pad now; every other name must exist
    // already.
    const bool requested = Comes(GST_PAD_REQUEST, sink_element, l.sink.name);
    GstPad* sink_pad = nullptr;
    if (auto r = reserved.extract(&l)) {
      sink_pad = r.mapped();
    } else {
      sink_pad =
          requested
              ? RequestPadOrNumbered(sink_element, l.sink.name,
                                     [this](const std::string& s) { Say(s); })
              : gst_element_get_static_pad(sink_element, l.sink.name.c_str());
    }
    if (!sink_pad) {
      return refuse({requested ? "unable to request the sink pad"
                               : "the sink pad does not exist"},
                    true);
    }

    for (const auto& kv :
         l.sink_pad_props) {  // before linking: the pad's values
                              // can matter for negotiation
      if (auto bad =
              SetProperty(G_OBJECT(sink_pad), kv.first, kv.second,
                          model::DisplayName(l.sink) + "::" + kv.first)) {
        Fail(l.sink.element, *bad);
        if (requested) gst_element_release_request_pad(sink_element, sink_pad);
        gst_object_unref(sink_pad);
        return Link::kFailed;
      }
      Say("pad property: " + l.sink.element + "." + GST_PAD_NAME(sink_pad) +
          "::" + kv.first + " = " + kv.second);
    }

    GstCaps* filter =
        l.caps.empty() ? nullptr : gst_caps_from_string(l.caps.c_str());
    Link result = Link::kDone;
    if (!l.caps.empty() && !filter) {
      result = refuse({"the caps text cannot be read: " + Cut(l.caps)});
    } else if (!gst_element_link_pads_filtered(
                   ByName(info.key.element), GST_PAD_NAME(info.pad),
                   sink_element, GST_PAD_NAME(sink_pad), filter)) {
      result = refuse(WhyRefused(info.key.element, info.pad, sink_pad, filter,
                                 [this](GstPad* pad) { return OwnerOf(pad); }));
    }
    if (result == Link::kRefused && requested) {
      gst_element_release_request_pad(sink_element, sink_pad);
    }
    if (result == Link::kDone) {
      Say("link: " + label + (l.caps.empty() ? "" : " [" + Cut(l.caps) + "]"));
    }
    if (filter && result == Link::kDone) StartFilterBehind(info.pad);
    if (filter) gst_caps_unref(filter);
    gst_object_unref(sink_pad);
    return result;
  }

  void MarkMissing(const SrcPadKey& key, const char* how) {
    if (arrived.count(key) ||
        std::find(missing.begin(), missing.end(), key) != missing.end() ||
        FedOnlyBy(ender.Silent(), key.element)) {  // nobody can know
      return;
    }
    missing.push_back(key);
    Say(std::string(how) + model::DisplayName(key));
  }

  // Always pads exist from the start: a planned one that is not there is
  // missing at once.
  void CheckNamed() {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      if (l.src.ordinal < 0) MarkMissing(l.src, "pad does not exist: ");
    }
  }

  // A pause just as the first data comes can make GStreamer (1.20) miss that
  // the start is done, and it waits for that word ever after: it is said again
  // when no element is on its way any more. Twice seen: it may only be late.
  void SayDoneAgain() {
    if (!GST_STATE_TRYLOCK(pipeline)) return;  // a change is under way
    GstElement* done = nullptr;
    GST_OBJECT_LOCK(pipeline);
    if (GST_STATE_RETURN(pipeline) == GST_STATE_CHANGE_ASYNC) {
      for (GList* l = GST_BIN_CHILDREN(pipeline); l; l = l->next) {
        done = GST_ELEMENT(l->data);
        GST_OBJECT_LOCK(done);
        const bool on_its_way =
            GST_STATE_RETURN(done) == GST_STATE_CHANGE_ASYNC;
        GST_OBJECT_UNLOCK(done);
        if (on_its_way) {
          done = nullptr;
          break;
        }
      }
    }
    if (done) gst_object_ref(done);
    GST_OBJECT_UNLOCK(pipeline);
    waits_for_nobody = done ? waits_for_nobody + 1 : 0;
    if (waits_for_nobody > 1) {
      Say("the start is done: said again");
      gst_element_post_message(
          done,
          gst_message_new_async_done(GST_OBJECT(done), GST_CLOCK_TIME_NONE));
    }
    if (done) gst_object_unref(done);
    GST_STATE_UNLOCK(pipeline);
  }

  // At no-more-pads only numbered pads can still be on their way.
  void CheckNumbered(const std::string& element) {
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      if (l.src.element == element && l.src.ordinal >= 0) {
        MarkMissing(l.src, "pad did not appear: ");
      }
    }
  }

  void CheckAll(bool nothing_came) {
    const std::set<std::string> silent =
        nothing_came ? ender.NotBegun() : std::set<std::string>();
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const model::Plan::Link& l : plan.links) {
      if (FedOnlyBy(silent, l.src.element)) continue;
      MarkMissing(l.src, "pad did not appear: ");
    }
  }

  // An error that only the end made: about the stream. What a source says is
  // always its own, and so is what an element says about a file or a device.
  bool OnlyEnded(GstObject* src, const std::string& element,
                 const GError* error) const {
    return error->domain == GST_STREAM_ERROR && GST_IS_ELEMENT(src) &&
           !GST_OBJECT_FLAG_IS_SET(src, GST_ELEMENT_FLAG_SOURCE) &&
           FedOnlyBy(ender.Silent(), element);
  }

  // These sources, that have given nothing, are all that feeds it: it has heard
  // nothing, but for an end. Never true of a source itself.
  bool FedOnlyBy(const std::set<std::string>& silent,
                 const std::string& element) const {
    if (silent.empty()) return false;
    std::set<std::string> seen{element};
    for (std::vector<std::string> above{element}; !above.empty();) {
      const std::string name = above.back();
      above.pop_back();
      bool fed = false;
      for (const model::Plan::Link& l : plan.links) {
        if (l.sink.element != name) continue;
        fed = true;
        if (seen.insert(l.src.element).second) above.push_back(l.src.element);
      }
      if (!fed && (name == element || !silent.contains(name))) return false;
    }
    return true;
  }

  // The plan element a bus message belongs to, even when a child deep inside it
  // spoke.
  std::string PlanElementOf(GstObject* src) const {
    std::string name = src ? GST_OBJECT_NAME(src) : "";
    GstObject* current = src ? GST_OBJECT(gst_object_ref(src)) : nullptr;
    while (current) {
      GstObject* parent = gst_object_get_parent(current);
      if (parent == GST_OBJECT(pipeline)) {
        name = GST_OBJECT_NAME(current);
        gst_object_unref(parent);
        gst_object_unref(current);
        break;
      }
      gst_object_unref(current);
      current = parent;
    }
    return name;
  }

  // The plan's element a pad belongs to; "" for the filter a link with caps has
  // in it.
  std::string OwnerOf(GstPad* pad) const {
    GstObject* parent = gst_object_get_parent(GST_OBJECT(pad));
    const std::string name = PlanElementOf(parent);
    if (parent) gst_object_unref(parent);
    return ByName(name) ? name : "";
  }

  // The src pad of the plan's element that feeds the filter this pad belongs
  // to; a reference of the caller's.
  static GstPad* BeforeFilter(GstPad* pad) {
    GstElement* filter = gst_pad_get_parent_element(pad);
    GstPad* in =
        filter ? gst_element_get_static_pad(filter, kEndSinkPad) : nullptr;
    GstPad* before = in ? gst_pad_get_peer(in) : nullptr;
    if (in) gst_object_unref(in);
    if (filter) gst_object_unref(filter);
    return before;
  }

  // One behind the element that spoke failed and did not say so.
  void Accuse(const Culprit& culprit, BusEvent& event) {
    event.element = PlanElementOf(GST_OBJECT(culprit.element));
    gst_object_unref(culprit.element);
    event.text = culprit.or_behind
                     ? "It failed, or an element behind it, and does not say "
                       "why."
                     : "It failed, and does not say why.";
    if (!event.given.empty()) {
      event.text += " What came to it: " + event.given + ".";
    }
    if (!event.address.empty()) {
      event.text += " It was to open " + event.address + ".";
    }
    event.message = event.element + ": " + event.text;
    Say("failed: " + event.message);
  }

  std::optional<Disagreement> Behind(GstMessage* error) const {
    if (!SaysNotNegotiated(error)) return std::nullopt;
    GstElement* from = ByName(PlanElementOf(GST_MESSAGE_SRC(error)));
    const auto bad = from ? FindBadLink(from) : std::nullopt;
    return bad ? Tell(*bad) : std::nullopt;
  }

  // The plan's output that feeds this pad: itself, or the one before the filter
  // it belongs to. nullopt: it is inside an element.
  std::optional<model::SrcPadKey> KeyOf(GstPad* pad) const {
    GstPad* src =
        OwnerOf(pad).empty() ? BeforeFilter(pad) : GST_PAD(gst_object_ref(pad));
    std::optional<model::SrcPadKey> key;
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (const PadInfo& info : pads) {
      if (src && info.pad == src) key = info.key;
    }
    if (src) gst_object_unref(src);
    return key;
  }

  // In the plan's own names. nullopt: it is inside an element.
  std::optional<Disagreement> Tell(const BadLink& bad) const {
    const auto src = KeyOf(bad.src.get());
    if (!src) return std::nullopt;
    model::Mismatch m = model::MismatchOf(bad.given, bad.asked);
    m.between = Installed(m.between);
    const std::string taker = OwnerOf(bad.sink.get());
    Disagreement out{*src, "", m.between, taker.empty()};
    const auto beside =
        bad.beside ? KeyOf(bad.beside->src.get()) : std::nullopt;
    if (!beside) {
      out.message = model::Sentence(m, src->element, taker,
                                    OwnerOf(bad.src.get()).empty());
      return out;
    }
    const std::string fork = OwnerOf(bad.beside->fork.get());
    const auto giver = [&fork](const model::SrcPadKey& key) {
      return key.element == fork ? model::SpokenName(key) : key.element;
    };
    out.message = model::Sentence(
        m, fork, {giver(*beside), OwnerOf(bad.beside->sink.get())},
        {giver(*src), taker});
    return out;
  }

  void Stop() {
    {
      std::lock_guard<std::recursive_mutex> lock(mutex);
      if (stopped) return;
      stopped = true;
    }
    ender.Finish();
    if (owns_pipeline) {
      CloseSinks(pipeline);
      gst_element_set_state(pipeline, GST_STATE_NULL);
    }
    std::lock_guard<std::recursive_mutex> lock(mutex);
    for (auto& node : nodes) {
      g_signal_handlers_disconnect_by_data(node.second, this);
    }
  }

  Impl() = default;
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() {
    if (pipeline) Stop();
    meter.reset();  // after NULL: no streaming thread is inside a probe or a
                    // frame callback any more
    marks.reset();
    frames.reset();
    for (auto& node : nodes) gst_object_unref(node.second);
    for (PadInfo& p : pads) gst_object_unref(p.pad);
    for (auto& r : reserved) gst_object_unref(r.second);
    for (End& e : ends) {
      gst_object_unref(e.fakesink);
      gst_object_unref(e.typefind);
      gst_object_unref(e.bin);
    }
    if (bus) gst_object_unref(bus);
    if (pipeline && owns_pipeline) gst_object_unref(pipeline);
  }
};

LivePipeline::CreateResult LivePipeline::Create(const model::Plan& plan,
                                                const Options& options,
                                                LogFn log) {
  auto impl = std::make_unique<Impl>();
  impl->plan = plan;
  impl->free_pad_mode = options.free_pads;
  impl->log = std::move(log);
  impl->pipeline = gst_pipeline_new("gps-pipeline");
  impl->bus = gst_element_get_bus(impl->pipeline);
  WatchForCulprits(impl->bus);
  if (options.with_pipeline) options.with_pipeline(impl->pipeline);
  if (auto error = impl->Build(options)) return {nullptr, error};
  return {std::unique_ptr<LivePipeline>(new LivePipeline(std::move(impl))),
          std::nullopt};
}

LivePipeline::LivePipeline(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

std::variant<std::unique_ptr<InBin>, BuildError> InBin::Build(
    _GstBin* bin, const model::Plan& plan, LogFn log) {
  auto impl = std::make_unique<LivePipeline::Impl>();
  impl->plan = plan;
  impl->free_pad_mode = FreePadMode::kGhostFree;
  impl->log = std::move(log);
  impl->pipeline = GST_ELEMENT(bin);
  impl->owns_pipeline = false;
  if (auto error = impl->Build(Options{})) return *error;
  return std::unique_ptr<InBin>(new InBin(std::move(impl)));
}

InBin::InBin(std::unique_ptr<LivePipeline::Impl> impl)
    : impl_(std::move(impl)) {}
InBin::~InBin() = default;

LivePipeline::~LivePipeline() = default;

bool LivePipeline::Play() {
  impl_->Say("PLAYING");
  impl_->ender.Open();
  const bool plays =
      gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING) !=
      GST_STATE_CHANGE_FAILURE;
  if (!plays) impl_->ender.Refused();
  return plays;
}

bool LivePipeline::Pause() {
  // The sinks pause first: a source that had not taken its EOS by then never
  // would, and the pause would wait for it.
  if (!impl_->ender.Close()) {
    impl_->Say("not pausing: a source has yet to take its EOS");
    return false;
  }
  impl_->Say("PAUSED");
  return gst_element_set_state(impl_->pipeline, GST_STATE_PAUSED) !=
         GST_STATE_CHANGE_FAILURE;
}

bool LivePipeline::Start() {
  const GstStateChangeReturn paused =
      gst_element_set_state(impl_->pipeline, GST_STATE_PAUSED);
  impl_->live = paused == GST_STATE_CHANGE_NO_PREROLL;
  if (paused == GST_STATE_CHANGE_FAILURE) {
    impl_->Say("PAUSED was refused, waiting for the bus message");
    return false;
  }
  impl_->Say(impl_->live ? "PLAYING (live)" : "PLAYING");
  impl_->ender.Open();
  if (gst_element_set_state(impl_->pipeline, GST_STATE_PLAYING) ==
      GST_STATE_CHANGE_FAILURE) {
    impl_->ender.Refused();
    impl_->Say("PLAYING was refused, waiting for the bus message");
    return false;
  }
  return true;
}

bool LivePipeline::IsLive() const { return impl_->live; }

std::optional<BusEvent> LivePipeline::PollBus(int timeout_ms) {
  const auto types = static_cast<GstMessageType>(
      GST_MESSAGE_ERROR | GST_MESSAGE_WARNING | GST_MESSAGE_EOS |
      GST_MESSAGE_ASYNC_DONE | GST_MESSAGE_LATENCY |
      (impl_->meter ? GST_MESSAGE_QOS : 0));
  impl_->main_loop.Turn();
  GstMessage* msg = gst_bus_timed_pop_filtered(
      impl_->bus, static_cast<GstClockTime>(timeout_ms) * GST_MSECOND, types);
  if (!msg) {
    impl_->SayDoneAgain();
    return std::nullopt;
  }
  if (GST_MESSAGE_TYPE(msg) ==
      GST_MESSAGE_QOS) {  // back at once: a stream of these must not hold the
                          // caller up
    impl_->meter->Qos(impl_->PlanElementOf(GST_MESSAGE_SRC(msg)), msg);
    gst_message_unref(msg);
    return std::nullopt;
  }
  if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_LATENCY) {
    // A source that came later, or an element that holds more: the sinks must
    // hear how long to wait, else they count every picture as late.
    gst_bin_recalculate_latency(GST_BIN(impl_->pipeline));
    gst_message_unref(msg);
    return std::nullopt;
  }
  BusEvent event{BusEvent::Kind::kEos, "", "", "", {}, false};
  if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ASYNC_DONE) {
    const bool own =
        GST_MESSAGE_SRC(msg) ==
        GST_OBJECT(impl_->pipeline);  // a child's preroll says nothing yet
    gst_message_unref(msg);
    if (!own) return std::nullopt;
    impl_->Say("bus: ASYNC_DONE");
    event.kind = BusEvent::Kind::kAsyncDone;
    return event;
  }
  if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_EOS) {
    impl_->Say("bus: EOS");
  } else {
    GError* error = nullptr;
    gchar* debug = nullptr;
    event.element = impl_->PlanElementOf(GST_MESSAGE_SRC(msg));
    bool is_error = GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR;
    if (is_error) {
      gst_message_parse_error(msg, &error, &debug);
      is_error = !impl_->OnlyEnded(GST_MESSAGE_SRC(msg), event.element, error);
    } else {
      gst_message_parse_warning(msg, &error, &debug);
    }
    event.kind = is_error ? BusEvent::Kind::kError : BusEvent::Kind::kWarning;
    event.text = ErrorText(error, debug);
    event.message = event.element + ": " + event.text;
    impl_->Say(std::string("bus: ") + (is_error ? "ERROR " : "WARNING ") +
               event.message);
    if (is_error) event.disagreement = impl_->Behind(msg);
    event.window_closed = is_error &&
                          g_error_matches(error, GST_RESOURCE_ERROR,
                                          GST_RESOURCE_ERROR_NOT_FOUND) &&
                          std::string_view(error->message) == kWindowClosed;
    event.of_setting = is_error && IsOfSetting(error);
    if (is_error && GST_IS_ELEMENT(GST_MESSAGE_SRC(msg))) {
      const auto culprit = CulpritOf(msg);
      auto* who =
          culprit ? culprit->element : GST_ELEMENT(GST_MESSAGE_SRC(msg));
      event.factory = FactoryOf(who);
      event.given = GivenTo(who);
      if (culprit) {
        event.address = AddressOf(who);
        impl_->Accuse(*culprit, event);
      }
    }
    if (event.disagreement) {
      impl_->Say("formats: " + event.disagreement->message);
    }
    if (is_error && impl_->MarkUnknownData(GST_MESSAGE_SRC(msg))) {
      event.kind = BusEvent::Kind::kUnknownData;
    }
    g_clear_error(&error);
    g_free(debug);
  }
  gst_message_unref(msg);
  return event;
}

bool LivePipeline::SendEos() {
  impl_->frames
      ->End();  // in any state: an end is only one more thing in their queue
  return impl_->ender.Send([this](const std::string& l) { impl_->Say(l); });
}

Ending LivePipeline::ending() const { return impl_->ender.Progress(); }

std::vector<Refusal> LivePipeline::Refusing(
    const std::vector<std::string>& elements) {
  std::vector<Refusal> all;
  GstIterator* sinks_first = gst_bin_iterate_sorted(GST_BIN(impl_->pipeline));
  GValue item = G_VALUE_INIT;
  while (gst_iterator_next(sinks_first, &item) == GST_ITERATOR_OK) {
    auto* node = GST_ELEMENT(g_value_get_object(&item));
    const auto name = std::ranges::find_if(
        elements, [&](const auto& e) { return impl_->ByName(e) == node; });
    if (name != elements.end() &&
        gst_element_set_state(node, GST_STATE_PAUSED) ==
            GST_STATE_CHANGE_FAILURE) {
      all.push_back({*name, "", false});
    }
    g_value_reset(&item);
  }
  g_value_unset(&item);
  gst_iterator_free(sinks_first);
  while (GstMessage* msg =
             gst_bus_pop_filtered(impl_->bus, GST_MESSAGE_ERROR)) {
    const auto told = std::ranges::find(
        all, impl_->PlanElementOf(GST_MESSAGE_SRC(msg)), &Refusal::element);
    if (told != all.end() && told->text.empty()) {
      GError* error = nullptr;
      gchar* debug = nullptr;
      gst_message_parse_error(msg, &error, &debug);
      *told = {told->element, ErrorText(error, debug), IsOfSetting(error)};
      g_clear_error(&error);
      g_free(debug);
    }
    gst_message_unref(msg);
  }
  std::ranges::reverse(all);
  return all;
}

void LivePipeline::CheckMissing(bool nothing_came) {
  impl_->CheckAll(nothing_came);
}

Snapshot LivePipeline::snapshot() const {
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  return Snapshot{impl_->failure, impl_->missing, impl_->free_pads,
                  impl_->refused};
}

Readiness LivePipeline::readiness() const {
  std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
  return Readiness{impl_->EndsHaveCaps(), impl_->AllLinkedPadsHaveCaps(),
                   impl_->AllPlannedLinksConnected(), impl_->Negotiated()};
}

std::vector<PadState> LivePipeline::pads() const { return impl_->PadStates(); }

std::optional<Disagreement> LivePipeline::UntoldDisagreement() const {
  const std::vector<PadState> all = pads();
  const auto waits = [&all](const PadState& out) {
    if (!out.is_src || !out.linked || out.passed != 0) return false;
    bool source = true, fed = false;
    for (const PadState& in : all) {
      if (in.is_src || in.element != out.element) continue;
      source = false;
      fed = fed || in.passed > 0;
    }
    return source || fed;
  };
  for (const PadState& out : all) {
    GstElement* const from = waits(out) ? impl_->ByName(out.element) : nullptr;
    const auto bad = from ? FindBadLink(from, true) : std::nullopt;
    if (auto told = bad ? impl_->Tell(*bad) : std::nullopt) return told;
  }
  return std::nullopt;
}

std::vector<model::MeterReading> LivePipeline::ReadMeter() {
  return impl_->meter ? impl_->meter->Read()
                      : std::vector<model::MeterReading>{};
}

std::optional<std::string> LivePipeline::SetParam(const std::string& name,
                                                  const std::string& text) {
  if (auto error = impl_->WriteParam(name, text)) return error->message;
  return std::nullopt;
}

std::optional<std::string> LivePipeline::param(const std::string& name) const {
  const model::Plan::Param* p = impl_->plan.param(name);
  GstElement* element = p ? impl_->ByName(p->element) : nullptr;
  return element ? PropertyText(G_OBJECT(element), p->property) : std::nullopt;
}

std::optional<std::string> LivePipeline::Push(const std::string& sink_port,
                                              const Frame& frame) {
  return impl_->frames->Push(sink_port, frame);
}

void LivePipeline::OnFrame(const std::string& src_port, FrameFn fn,
                           bool metadata_only) {
  impl_->frames->OnFrame(src_port, std::move(fn), metadata_only);
}

void LivePipeline::Stop() { impl_->Stop(); }

}  // namespace gps::gst
