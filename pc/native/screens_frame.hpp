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
  // One pass per row on whole pixels (little-endian: B, G, R, A from the low byte), which the
  // compiler vectorizes: opaque alpha, and red and blue swapped for RGB sources.
  for (uint32_t y = 0; y < height; ++y) {
    const uint8_t *src = data + offset + size_t(y) * stride;
    uint8_t *dst = bgra.data() + size_t(y) * row;
    if (redFirst) {
      for (uint32_t x = 0; x < width; ++x) {
        uint32_t p; std::memcpy(&p, src + 4 * size_t(x), 4);
        p = (p & 0x0000ff00u) | ((p & 0xffu) << 16) | ((p >> 16) & 0xffu) | 0xff000000u;
        std::memcpy(dst + 4 * size_t(x), &p, 4);
      }
    } else {
      for (uint32_t x = 0; x < width; ++x) {
        uint32_t p; std::memcpy(&p, src + 4 * size_t(x), 4);
        p |= 0xff000000u;
        std::memcpy(dst + 4 * size_t(x), &p, 4);
      }
    }
  }
  return true;
}
}  // namespace screens
