#include "gps_runtime/pipeline.hpp"

#include <dlfcn.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace gps::runtime {

struct Pipeline::Impl {
    void* dlHandle = nullptr;
    const GpsPipelineModuleV1* mod = nullptr;
    const GpsResultsV1* results = nullptr;
    std::mutex processing;
    std::uint64_t nextRequest = 1;
    GpsPipelineHandle* instance = nullptr;
    Manifest manifest;

    struct PortReader {
        std::size_t capacity = 1;
        OverflowPolicy overflow = OverflowPolicy::DropOldest;
        std::deque<Frame> queue;
        std::uint64_t produced = 0;
        std::uint64_t dropped = 0;
        std::uint64_t consumed = 0;
        std::uint64_t cleared = 0;
    };

    std::mutex cbMutex;
    std::map<std::string, FrameCallback> frameCallbacks;
    std::map<std::string, DeliveryStats> callbackStats;
    LogCallback logCallback;
    std::map<std::string, PortReader> readers;
    std::condition_variable available;
    std::uint64_t generation = 0;

    ~Impl() {
        if (instance && mod && mod->destroy) {
            mod->destroy(instance);
            instance = nullptr;
        }
        if (dlHandle) {
            dlclose(dlHandle);
            dlHandle = nullptr;
        }
    }

    void subscribe(const std::string& port, bool metadataOnly = false) {
        if (results) results->subscribe(instance, port.c_str(), onResult, this, metadataOnly);
        else mod->set_frame_callback(instance, port.c_str(), onFrame, this);
    }

    static void onFrame(const char* port, const GpsRuntimeFrame* frame, void* userData) {
        receive(port, frame, userData, 0, {});
    }

    static void onResult(const char* port, const GpsRuntimeResult* result, void* userData) {
        if (!result) return;
        std::vector<Detection> objects;
        objects.reserve(result->object_count);
        for (std::size_t i = 0; i < result->object_count; ++i) {
            const auto& d = result->objects[i];
            objects.push_back({d.label ? d.label : "", d.confidence, d.track_id, d.source_id,
                               d.left, d.top, d.width, d.height, d.class_id});
        }
        receive(port, &result->frame, userData, result->request_id, std::move(objects));
    }

    static void receive(const char* port, const GpsRuntimeFrame* frame, void* userData, std::uint64_t requestId,
                        std::vector<Detection> objects) {
        if (!userData || !port || !frame) return;
        auto* self = static_cast<Impl*>(userData);
        FrameCallback cb;
        {
            std::lock_guard<std::mutex> lock(self->cbMutex);
            auto it = self->frameCallbacks.find(port);
            if (it != self->frameCallbacks.end()) cb = it->second;
            const auto reader = self->readers.find(port);
            if (reader != self->readers.end()) {
                PortReader& q = reader->second;
                ++q.produced;
                if (q.queue.size() >= q.capacity) {
                    ++q.dropped;
                    if (q.overflow == OverflowPolicy::DropOldest) {
                        if (!q.queue.empty()) q.queue.pop_front();
                        Frame copy;
                        copy.requestId = requestId;
                        copy.objects = objects;
                        if (frame->size) copy.data.assign(frame->data, frame->data + frame->size);
                        copy.ptsNs = frame->pts_ns;
                        copy.durationNs = frame->duration_ns;
                        if (frame->caps) copy.caps = frame->caps;
                        q.queue.push_back(std::move(copy));
                    }
                } else {
                    Frame copy;
                    copy.requestId = requestId;
                    copy.objects = objects;
                    if (frame->size) copy.data.assign(frame->data, frame->data + frame->size);
                    copy.ptsNs = frame->pts_ns;
                    copy.durationNs = frame->duration_ns;
                    if (frame->caps) copy.caps = frame->caps;
                    q.queue.push_back(std::move(copy));
                }
                self->available.notify_all();
            } else if (cb) {
                ++self->callbackStats[port].produced;
                ++self->callbackStats[port].consumed;
            }
        }
        if (cb) {
            FrameView view;
            view.requestId = requestId;
            view.objects = std::move(objects);
            view.data = frame->data;
            view.size = frame->size;
            view.ptsNs = frame->pts_ns;
            view.durationNs = frame->duration_ns;
            if (frame->caps) view.caps = frame->caps;
            cb(port, view);
        }
    }

    static void onLog(int level, const char* message, void* userData) {
        if (!userData || !message) return;
        auto* self = static_cast<Impl*>(userData);
        LogCallback cb;
        {
            std::lock_guard<std::mutex> lock(self->cbMutex);
            cb = self->logCallback;
        }
        if (cb) cb(level, message);
    }
};

Pipeline::~Pipeline() = default;
Pipeline::Pipeline(Pipeline&&) noexcept = default;
Pipeline& Pipeline::operator=(Pipeline&&) noexcept = default;

std::optional<Pipeline> Pipeline::open(const std::string& soPath, std::string* error) {
    auto impl = std::make_unique<Impl>();
    dlerror();
    impl->dlHandle = dlopen(soPath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!impl->dlHandle) {
        if (error) {
            const char* msg = dlerror();
            *error = msg ? msg : ("dlopen failed for " + soPath);
        }
        return std::nullopt;
    }

    dlerror();
    auto fn = reinterpret_cast<GpsPipelineGetModuleV1Fn>(dlsym(impl->dlHandle, GPS_PIPELINE_MODULE_SYMBOL));
    if (!fn) {
        if (error) {
            const char* msg = dlerror();
            *error = msg ? msg : (std::string("missing symbol ") + GPS_PIPELINE_MODULE_SYMBOL);
        }
        return std::nullopt;
    }

    const GpsPipelineModuleV1* mod = fn();
    if (!mod || mod->abi_version != GPS_PIPELINE_ABI_VERSION || !mod->create || !mod->destroy) {
        if (error) *error = "incompatible or invalid GpsPipelineModuleV1 ABI";
        return std::nullopt;
    }
    impl->mod = mod;
    auto ext = reinterpret_cast<GpsGetResultsV1Fn>(dlsym(impl->dlHandle, GPS_RESULTS_SYMBOL));
    if (ext) {
        const auto* api = ext();
        if (api && api->push && api->subscribe) impl->results = api;
    }

    char errBuf[512] = {};
    impl->instance = mod->create(errBuf, sizeof(errBuf));
    if (!impl->instance) {
        if (error) *error = errBuf[0] ? std::string(errBuf) : "module create() failed";
        return std::nullopt;
    }

    if (mod->pipeline_name) impl->manifest.name = mod->pipeline_name;
    if (mod->pipeline_version) impl->manifest.version = mod->pipeline_version;
    for (size_t i = 0; i < mod->param_count && mod->params; ++i) {
        const auto& p = mod->params[i];
        impl->manifest.params.push_back({p.name ? p.name : "", p.element ? p.element : "", p.property ? p.property : "",
                                         p.type, p.default_value ? p.default_value : ""});
    }
    for (size_t i = 0; i < mod->port_count && mod->ports; ++i) {
        const auto& port = mod->ports[i];
        impl->manifest.ports.push_back({port.name ? port.name : "", port.direction, port.caps ? port.caps : ""});
    }

    Pipeline out;
    out.impl_ = std::move(impl);
    return out;
}

bool Pipeline::isOpen() const noexcept { return impl_ && impl_->instance && impl_->mod; }

const Manifest& Pipeline::manifest() const noexcept {
    static const Manifest empty;
    return impl_ ? impl_->manifest : empty;
}

bool Pipeline::start(std::string* error) {
    if (!isOpen() || !impl_->mod->start) return false;
    char err[512] = {};
    const int ok = impl_->mod->start(impl_->instance, err, sizeof(err));
    if (!ok && error && err[0]) *error = err;
    return ok != 0;
}

bool Pipeline::pause(std::string* error) {
    if (!isOpen() || !impl_->mod->pause) return false;
    char err[512] = {};
    const int ok = impl_->mod->pause(impl_->instance, err, sizeof(err));
    if (!ok && error && err[0]) *error = err;
    return ok != 0;
}

void Pipeline::stop() {
    if (!isOpen() || !impl_->mod->stop) return;
    impl_->mod->stop(impl_->instance);
    std::lock_guard<std::mutex> lock(impl_->cbMutex);
    for (auto& entry : impl_->readers) {
        entry.second.cleared += entry.second.queue.size();
        entry.second.queue.clear();
    }
    ++impl_->generation;
    impl_->available.notify_all();
}

bool Pipeline::sendEos() {
    if (!isOpen() || !impl_->mod->send_eos) return false;
    return impl_->mod->send_eos(impl_->instance) != 0;
}

bool Pipeline::waitForEos(std::int64_t timeoutMs, std::string* error) {
    if (!isOpen() || !impl_->mod->wait_for_eos) return false;
    char err[512] = {};
    const int ok = impl_->mod->wait_for_eos(impl_->instance, timeoutMs, err, sizeof(err));
    if (!ok && error && err[0]) *error = err;
    return ok != 0;
}

bool Pipeline::setParam(const std::string& name, const std::string& value, std::string* error) {
    if (!isOpen() || !impl_->mod->set_param) return false;
    char err[512] = {};
    const int ok = impl_->mod->set_param(impl_->instance, name.c_str(), value.c_str(), err, sizeof(err));
    if (!ok && error && err[0]) *error = err;
    return ok != 0;
}

bool Pipeline::setParam(const std::string& name, bool value, std::string* error) {
    return setParam(name, std::string(value ? "true" : "false"), error);
}

bool Pipeline::setParam(const std::string& name, std::int64_t value, std::string* error) {
    return setParam(name, std::to_string(value), error);
}

bool Pipeline::setParam(const std::string& name, double value, std::string* error) {
    return setParam(name, std::to_string(value), error);
}

std::optional<std::string> Pipeline::getParam(const std::string& name) const {
    if (!isOpen() || !impl_->mod->get_param) return std::nullopt;
    char out[512] = {};
    if (!impl_->mod->get_param(impl_->instance, name.c_str(), out, sizeof(out))) return std::nullopt;
    return std::string(out);
}

bool Pipeline::pushFrame(const std::string& port, const std::uint8_t* data, std::size_t size, std::uint64_t ptsNs,
                         const std::string& caps, std::string* error) {
    if (!isOpen() || !impl_->mod->push_frame) return false;
    char err[512] = {};
    const int ok = impl_->mod->push_frame(impl_->instance, port.c_str(), data, size, ptsNs,
                                          caps.empty() ? nullptr : caps.c_str(), err, sizeof(err));
    if (!ok && error && err[0]) *error = err;
    return ok != 0;
}

bool Pipeline::supportsResults() const noexcept { return isOpen() && impl_->results; }

std::optional<Frame> Pipeline::process(const std::string& input, const std::string& output, const Frame& frame,
                                       std::int64_t timeoutMs, std::string* error) {
    auto fail = [&](const char* message) -> std::optional<Frame> {
        if (error) *error = message;
        return std::nullopt;
    };
    if (!supportsResults()) return fail("Re-export the pipeline to enable correlated results.");
    if (timeoutMs < 0 || timeoutMs > INT32_MAX) return fail("Invalid timeout.");
    std::unique_lock<std::mutex> single(impl_->processing, std::try_to_lock);
    if (!single.owns_lock()) return fail("Another request is pending.");
    if (!enableReader(output, std::nullopt)) return fail("Unknown output port.");
    if (impl_->nextRequest == UINT64_MAX) return fail("Reopen the pipeline to reset request IDs.");
    const auto id = impl_->nextRequest++;
    std::unique_lock<std::mutex> lock(impl_->cbMutex);
    const auto generation = impl_->generation;
    auto& reader = impl_->readers.at(output);
    lock.unlock();
    char err[512] = {};
    if (!impl_->results->push(impl_->instance, input.c_str(), frame.data.data(), frame.data.size(),
                              frame.ptsNs, frame.caps.c_str(), id, err, sizeof(err))) return fail(err);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    lock.lock();
    for (;;) {
        while (!reader.queue.empty()) {
            Frame next = std::move(reader.queue.front());
            reader.queue.pop_front();
            if (next.requestId == id) {
                ++reader.consumed;
                return next;
            }
            ++reader.cleared;
        }
        if (generation != impl_->generation) return fail("Pipeline stopped.");
        if (!impl_->available.wait_until(lock, deadline, [&] {
                return !reader.queue.empty() || generation != impl_->generation;
            })) {
            return fail("Timed out waiting for this request ID.");
        }
    }
}

void Pipeline::setFrameCallback(const std::string& port, FrameCallback callback) {
    if (!isOpen() || !impl_->mod->set_frame_callback) return;
    {
        std::lock_guard<std::mutex> lock(impl_->cbMutex);
        impl_->frameCallbacks[port] = std::move(callback);
    }
    impl_->subscribe(port);
}

bool Pipeline::enableReader(const std::string& port, std::optional<bool> metadataOnly,
                            std::optional<std::size_t> queueSize, OverflowPolicy overflow) {
    if (!isOpen() || !impl_->mod->set_frame_callback) return false;
    if (queueSize && *queueSize == 0) return false;
    for (const auto& info : impl_->manifest.ports) {
        if (info.direction != GPS_PORT_SRC || info.name != port) continue;
        {
            std::lock_guard<std::mutex> lock(impl_->cbMutex);
            auto [it, inserted] = impl_->readers.try_emplace(port);
            if (queueSize) {
                it->second.capacity = *queueSize;
                it->second.overflow = overflow;
            }
            if (!inserted && !metadataOnly.has_value()) return true;
        }
        impl_->subscribe(port, metadataOnly.value_or(false));
        return true;
    }
    return false;
}

bool Pipeline::enableFrameReader(const std::string& port) {
    return enableReader(port, false);
}

bool Pipeline::enableFrameReader(const std::string& port, std::size_t queueSize, OverflowPolicy overflow) {
    return enableReader(port, false, queueSize, overflow);
}

bool Pipeline::enableMetadataReader(const std::string& port) {
    return supportsResults() && enableReader(port, true);
}

bool Pipeline::enableMetadataReader(const std::string& port, std::size_t queueSize, OverflowPolicy overflow) {
    return supportsResults() && enableReader(port, true, queueSize, overflow);
}

std::optional<Frame> Pipeline::readFrame(const std::string& port, std::int64_t timeoutMs) {
    if (!isOpen() || timeoutMs < 0) return std::nullopt;
    std::unique_lock<std::mutex> lock(impl_->cbMutex);
    const auto reader = impl_->readers.find(port);
    if (reader == impl_->readers.end()) return std::nullopt;
    const auto generation = impl_->generation;
    impl_->available.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] {
        return !reader->second.queue.empty() || generation != impl_->generation;
    });
    if (generation != impl_->generation || reader->second.queue.empty()) return std::nullopt;
    Frame out = std::move(reader->second.queue.front());
    reader->second.queue.pop_front();
    ++reader->second.consumed;
    return out;
}

std::optional<DeliveryStats> Pipeline::deliveryStats(const std::string& port) const {
    if (!isOpen()) return std::nullopt;
    std::lock_guard<std::mutex> lock(impl_->cbMutex);
    const auto reader = impl_->readers.find(port);
    if (reader != impl_->readers.end()) {
        const auto& r = reader->second;
        return DeliveryStats{r.produced, r.queue.size(), r.dropped, r.consumed, r.cleared};
    }
    for (const auto& info : impl_->manifest.ports) {
        if (info.direction != GPS_PORT_SRC || info.name != port) continue;
        const auto cb = impl_->callbackStats.find(port);
        return cb != impl_->callbackStats.end() ? cb->second : DeliveryStats{};
    }
    return std::nullopt;
}

void Pipeline::setLogCallback(LogCallback callback) {
    if (!isOpen() || !impl_->mod->set_log_callback) return;
    {
        std::lock_guard<std::mutex> lock(impl_->cbMutex);
        impl_->logCallback = std::move(callback);
    }
    impl_->mod->set_log_callback(impl_->instance, &Impl::onLog, impl_.get());
}

MetricsSnapshot Pipeline::metrics() const {
    MetricsSnapshot snap;
    if (!isOpen() || !impl_->mod->get_metrics) return snap;
    GpsRuntimeMetrics raw{};
    if (!impl_->mod->get_metrics(impl_->instance, &raw)) return snap;
    snap.elapsedMs = raw.elapsed_ms;
    for (size_t i = 0; i < raw.element_count && raw.elements; ++i) {
        const auto& e = raw.elements[i];
        snap.elements.push_back({e.element ? e.element : "", e.age_ms, e.queue_ms, e.processing_ms,
                                 e.drop_rate_percent, e.input_buffers, e.output_buffers});
    }
    return snap;
}

void DetectionSummary::observe(const std::vector<Detection>& objects, std::uint64_t ptsNs) {
    ++frames;
    std::set<std::int64_t> seenSources;
    for (const Detection& d : objects) {
        ++detections;
        const std::string key = !d.label.empty() ? d.label : "class_" + std::to_string(d.classId);
        ++byLabel[key];
        SourceDetectionStats& src = bySource[d.sourceId];
        src.sourceId = d.sourceId;
        if (seenSources.insert(d.sourceId).second) {
            ++src.frames;
        }
        ++src.detections;
        src.lastPtsNs = ptsNs;
        ++src.byLabel[key];
    }
}

void DetectionSummary::reset() {
    frames = 0;
    detections = 0;
    bySource.clear();
    byLabel.clear();
}

DetectionSummary summarizeDetections(const std::vector<Frame>& frames) {
    DetectionSummary summary;
    for (const Frame& frame : frames) summary.observe(frame);
    return summary;
}

}  // namespace gps::runtime
