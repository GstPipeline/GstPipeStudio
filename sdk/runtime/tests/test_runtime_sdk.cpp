#include "gps_runtime/pipeline.hpp"

#include <cstdio>
#include <vector>

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (!(cond)) {                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            return 1;                                                             \
        }                                                                         \
    } while (0)

int main() {
    std::string err;
    auto pipe = gps::runtime::Pipeline::open(MOCK_PIPELINE_PATH, &err);
    CHECK(pipe.has_value());
    CHECK(pipe->manifest().name == "mock_pipeline");
    CHECK(pipe->manifest().params.size() == 1);
    CHECK(pipe->manifest().ports.size() == 2);

    bool sawLog = false;
    pipe->setLogCallback([&](int, const std::string& msg) {
        if (msg == "mock started") sawLog = true;
    });

    std::vector<uint8_t> received;
    pipe->setFrameCallback("src_out", [&](const std::string& port, const gps::runtime::FrameView& f) {
        if (port == "src_out" && f.data && f.size > 0) {
            received.assign(f.data, f.data + f.size);
        }
    });

    CHECK(!pipe->supportsResults());
    CHECK(!pipe->process("sink_in", "src_out", {}, 1));
    CHECK(!pipe->enableFrameReader("sink_in"));
    CHECK(pipe->enableFrameReader("src_out"));
    CHECK(!pipe->readFrame("src_out", 1));
    CHECK(pipe->start(&err));
    CHECK(sawLog);
    CHECK(pipe->setParam("gain", 2.5, &err));
    CHECK(pipe->getParam("gain").has_value());
    CHECK(!pipe->setParam("nonexistent", 1, &err));

    const uint8_t payload[4] = {10, 20, 30, 40};
    CHECK(pipe->pushFrame("sink_in", payload, sizeof(payload), 1000, "application/x-raw", &err));
    CHECK(received.size() == 4 && received[2] == 30);

    CHECK(pipe->pushFrame("sink_in", payload, 2, 2000, "application/x-raw", &err));
    auto owned = pipe->readFrame("src_out", 0);
    CHECK(owned && owned->data.size() == 2 && owned->ptsNs == 2000 && owned->caps == "application/x-raw");
    CHECK(!pipe->readFrame("src_out", 0));
    CHECK(pipe->pushFrame("sink_in", payload, 1));
    const auto m = pipe->metrics();
    CHECK(m.elements.size() == 1);
    CHECK(m.elements[0].element == "amp_0");

    CHECK(pipe->sendEos());
    CHECK(pipe->waitForEos(1000, &err));
    pipe->stop();
    CHECK(!pipe->readFrame("src_out", 0));
    CHECK(owned->data[1] == 20);
    const auto stats = pipe->deliveryStats("src_out");
    CHECK(stats.has_value());
    CHECK(stats->produced == 3 && stats->consumed == 1 && stats->dropped == 1 && stats->cleared == 1 &&
          stats->queued == 0);
    CHECK(!pipe->deliveryStats("sink_in").has_value());
    CHECK(!pipe->enableFrameReader("src_out", 0));

    // Explicit queue size and overflow policies (DropOldest vs DropNewest)
    for (const auto policy : {gps::runtime::OverflowPolicy::DropOldest, gps::runtime::OverflowPolicy::DropNewest}) {
        auto p2 = gps::runtime::Pipeline::open(MOCK_PIPELINE_PATH, &err);
        CHECK(p2.has_value());
        CHECK(p2->enableFrameReader("src_out", 4, policy));
        CHECK(p2->start(&err));
        for (int i = 0; i < 10; ++i) {
            const uint8_t b = static_cast<uint8_t>(i);
            CHECK(p2->pushFrame("sink_in", &b, 1, static_cast<std::uint64_t>(i), "application/x-raw", &err));
        }
        auto s = p2->deliveryStats("src_out");
        CHECK(s && s->produced == 10 && s->queued == 4 && s->dropped == 6 && s->consumed == 0 && s->cleared == 0);
        std::vector<uint8_t> got;
        while (auto f = p2->readFrame("src_out", 0)) got.push_back(f->data[0]);
        CHECK(got.size() == 4);
        if (policy == gps::runtime::OverflowPolicy::DropOldest) {
            CHECK(got[0] == 6 && got[3] == 9);
        } else {
            CHECK(got[0] == 0 && got[3] == 3);
        }
        s = p2->deliveryStats("src_out");
        CHECK(s && s->produced == s->queued + s->dropped + s->consumed + s->cleared && s->consumed == 4);
    }
    return 0;
}
