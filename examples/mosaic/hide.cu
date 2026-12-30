#include "hide.h"

#include <algorithm>

namespace {
constexpr int kBlock = 16;

// Each cell takes the colour of its first pixel.
template <typename Pixel>
__global__ void mosaic(unsigned char* plane, int pitch, int left, int top, int width, int height, int cell) {
    const int x = blockIdx.x * kBlock + threadIdx.x, y = blockIdx.y * kBlock + threadIdx.y;
    if (x >= width || y >= height) return;
    const auto row = [&](int at) { return reinterpret_cast<Pixel*>(plane + (top + at) * pitch) + left; };
    row(y)[x] = row(y - y % cell)[x - x % cell];
}

template <typename Pixel>
void run(unsigned char* plane, int pitch, int left, int top, int width, int height, int cell) {
    const dim3 blocks((width + kBlock - 1) / kBlock, (height + kBlock - 1) / kBlock);
    mosaic<Pixel><<<blocks, dim3(kBlock, kBlock)>>>(plane, pitch, left, top, width, height, cell);
}
}  // namespace

void hide(const NvBufSurfaceParams& picture, int left, int top, int width, int height, int cells) {
    // Even numbers, and inside the picture.
    const int right = std::min(left + width, static_cast<int>(picture.width)) & ~1;
    const int bottom = std::min(top + height, static_cast<int>(picture.height)) & ~1;
    left = std::max(left, 0) & ~1;
    top = std::max(top, 0) & ~1;
    width = right - left;
    height = bottom - top;
    if (width <= 0 || height <= 0) return;
    const int cell = std::max(2, width / cells) & ~1;
    auto* const data = static_cast<unsigned char*>(picture.dataPtr);
    const auto& planes = picture.planeParams;
    run<unsigned char>(data, planes.pitch[0], left, top, width, height, cell);
    run<uchar2>(data + planes.offset[1], planes.pitch[1], left / 2, top / 2, width / 2, height / 2, cell / 2);
}

void waitForTheCard() { cudaDeviceSynchronize(); }
