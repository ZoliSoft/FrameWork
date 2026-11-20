#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace screens {
constexpr uint32_t maxWidth = 8192, maxHeight = 4320;
constexpr uint64_t maxPixels = 16 * 1024 * 1024;

// PipeWire chunks can contain padding and begin inside a mapped allocation. Never
// assume tightly packed pixels, and never follow a chunk outside that allocation.
inline bool copyFrame(const uint8_t *data, uint32_t allocation, uint32_t offset,
                      uint32_t size, int32_t stride, uint32_t width, uint32_t height,
                      bool redFirst, std::vector<uint8_t> &bgra, std::string &error) {
  if (!data || !width || !height || width > maxWidth || height > maxHeight ||
      uint64_t(width) * height > maxPixels) {
    error = "unsupported frame dimensions"; return false;
  }
  const uint64_t row = uint64_t(width) * 4;
  // Some SHM producers omit stride for an unambiguously tightly packed frame.
  if (stride == 0 && uint64_t(size) == row * height) stride = int32_t(row);
  if (stride < int64_t(row) || uint64_t(offset) + size > allocation ||
      uint64_t(height - 1) * uint64_t(stride) + row > size) {
    error = "invalid SHM chunk bounds or stride"; return false;
  }
  bgra.resize(size_t(row) * height);
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t *src = data + offset + size_t(y) * stride;
    uint8_t *dst = bgra.data() + size_t(y) * row;
    std::memcpy(dst, src, size_t(row));
    for (uint32_t x = 0; x < width; ++x) {
      if (redFirst) { dst[4*x] = src[4*x+2]; dst[4*x+2] = src[4*x]; }
      dst[4*x+3] = 255;
    }
  }
  return true;
}
}  // namespace screens
