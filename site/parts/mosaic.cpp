// mosaic.cpp: whatever the detector found, on every camera
for (const FoundObject& found : foundObjects(buffer.get())) {
    hide(pictures.surfaceList[found.picture], found.left, found.top, found.width, found.height, cells);
}

// hide.cu: a CUDA function of yours. Each cell takes the colour of its first pixel
template <typename Pixel>
__global__ void mosaic(unsigned char* plane, int pitch, int left, int top, int width, int height, int cell) {
    const int x = blockIdx.x * 16 + threadIdx.x, y = blockIdx.y * 16 + threadIdx.y;
    if (x >= width || y >= height) return;
    const auto row = [&](int at) { return reinterpret_cast<Pixel*>(plane + (top + at) * pitch) + left; };
    row(y)[x] = row(y - y % cell)[x - x % cell];
}
