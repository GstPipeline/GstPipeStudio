#include <gps_runtime/pipeline.hpp>

int main() {
    auto pipe = gps::runtime::Pipeline::open("./libdemo.so");
    if (!pipe || !pipe->start()) return 1;
    return pipe->waitForEos(5000) ? 0 : 1;
}
