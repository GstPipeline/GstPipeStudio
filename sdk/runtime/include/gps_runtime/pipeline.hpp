#pragma once

#include "gps_runtime/abi.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gps::runtime {

struct ParamInfo {
    std::string name;
    std::string element;
    std::string property;
    GpsRuntimeParamType type = GPS_PARAM_STRING;
    std::string defaultValue;
};

struct PortInfo {
    std::string name;
    GpsRuntimePortDirection direction = GPS_PORT_SINK;
    std::string caps;
};

struct Manifest {
    std::string name;
    std::string version;
    std::vector<ParamInfo> params;
    std::vector<PortInfo> ports;
};

struct ElementMetric {
    std::string element;
    double ageMs = -1.0;
    double queueMs = -1.0;
    double processingMs = -1.0;
    double dropRatePercent = -1.0;
    std::uint64_t inputBuffers = 0;
    std::uint64_t outputBuffers = 0;
};

struct MetricsSnapshot {
    double elapsedMs = 0.0;
    std::vector<ElementMetric> elements;
};

// The view is valid only during the callback.
struct Detection {
    std::string label;
    double confidence = -1;
    std::int64_t trackId = -1, sourceId = 0;
    std::int64_t left = 0, top = 0, width = 0, height = 0;
    std::int64_t classId = -1;
};

struct FrameView {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::uint64_t ptsNs = 0;
    std::uint64_t durationNs = 0;
    std::string caps;
    std::uint64_t requestId = 0;
    std::vector<Detection> objects{};
};

struct Frame {
    std::vector<std::uint8_t> data;
    std::uint64_t ptsNs = 0;
    std::uint64_t durationNs = 0;
    std::string caps;
    std::uint64_t requestId = 0;
    std::vector<Detection> objects{};
};

enum class OverflowPolicy {
    DropOldest = 0,
    DropNewest = 1,
};

struct DeliveryStats {
    std::uint64_t produced = 0;
    std::uint64_t queued = 0;
    std::uint64_t dropped = 0;
    std::uint64_t consumed = 0;
    std::uint64_t cleared = 0;
};

struct SourceDetectionStats {
    std::int64_t sourceId = 0;
    std::uint64_t frames = 0;
    std::uint64_t detections = 0;
    std::uint64_t lastPtsNs = 0;
    std::map<std::string, std::uint64_t> byLabel;
};

struct DetectionSummary {
    std::uint64_t frames = 0;
    std::uint64_t detections = 0;
    std::map<std::int64_t, SourceDetectionStats> bySource;
    std::map<std::string, std::uint64_t> byLabel;

    void observe(const std::vector<Detection>& objects, std::uint64_t ptsNs = 0);
    void observe(const Frame& frame) { observe(frame.objects, frame.ptsNs); }
    void observe(const FrameView& frame) { observe(frame.objects, frame.ptsNs); }
    void reset();
};

DetectionSummary summarizeDetections(const std::vector<Frame>& frames);

class Pipeline final {
public:
    using FrameCallback = std::function<void(const std::string& port, const FrameView& frame)>;
    using LogCallback = std::function<void(int level, const std::string& message)>;

    Pipeline() = default;
    ~Pipeline();

    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;
    Pipeline(Pipeline&&) noexcept;
    Pipeline& operator=(Pipeline&&) noexcept;

    static std::optional<Pipeline> open(const std::string& soPath, std::string* error = nullptr);

    bool isOpen() const noexcept;
    const Manifest& manifest() const noexcept;

    bool start(std::string* error = nullptr);
    bool pause(std::string* error = nullptr);
    void stop();
    bool sendEos();
    bool waitForEos(std::int64_t timeoutMs = -1, std::string* error = nullptr);

    bool setParam(const std::string& name, const std::string& value, std::string* error = nullptr);
    bool setParam(const std::string& name, const char* value, std::string* error = nullptr) {
        return setParam(name, std::string(value ? value : ""), error);
    }
    bool setParam(const std::string& name, bool value, std::string* error = nullptr);
    bool setParam(const std::string& name, std::int64_t value, std::string* error = nullptr);
    bool setParam(const std::string& name, int value, std::string* error = nullptr) {
        return setParam(name, static_cast<std::int64_t>(value), error);
    }
    bool setParam(const std::string& name, double value, std::string* error = nullptr);
    std::optional<std::string> getParam(const std::string& name) const;

    bool pushFrame(const std::string& port, const std::uint8_t* data, std::size_t size, std::uint64_t ptsNs = 0,
                   const std::string& caps = {}, std::string* error = nullptr);
    bool supportsResults() const noexcept;
    // A dedicated one-to-one output, one request at a time. No PTS fallback.
    std::optional<Frame> process(const std::string& input, const std::string& output, const Frame& frame,
                                 std::int64_t timeoutMs = 5000, std::string* error = nullptr);
    void setFrameCallback(const std::string& port, FrameCallback callback);
    // Opt in before start. Default keeps only the newest unread frame on this output.
    bool enableFrameReader(const std::string& port);
    bool enableFrameReader(const std::string& port, std::size_t queueSize,
                           OverflowPolicy overflow = OverflowPolicy::DropOldest);
    bool enableMetadataReader(const std::string& port);
    bool enableMetadataReader(const std::string& port, std::size_t queueSize,
                              OverflowPolicy overflow = OverflowPolicy::DropOldest);
    std::optional<Frame> readFrame(const std::string& port, std::int64_t timeoutMs = 5000);
    std::optional<DeliveryStats> deliveryStats(const std::string& port) const;
    void setLogCallback(LogCallback callback);
    MetricsSnapshot metrics() const;

private:
    bool enableReader(const std::string& port, std::optional<bool> metadataOnly,
                      std::optional<std::size_t> queueSize = std::nullopt,
                      OverflowPolicy overflow = OverflowPolicy::DropOldest);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace gps::runtime
