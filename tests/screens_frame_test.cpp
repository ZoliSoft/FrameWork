#include "../pc/native/screens_frame.hpp"
#include <cassert>
#include <iostream>
#include <limits>

int main() {
  const uint8_t mapped[] = {99,99,99,99, 1,2,3,0, 4,5,6,8, 88,88,88,88,
                                         7,8,9,0, 10,11,12,0};
  std::vector<uint8_t> output;
  std::string error;
  assert(screens::copyFrame(mapped, sizeof(mapped), 4, 20, 12, 2, 2, false, output, error));
  assert((output == std::vector<uint8_t>{1,2,3,255,4,5,6,255,7,8,9,255,10,11,12,255}));
  assert(screens::copyFrame(mapped, sizeof(mapped), 4, 20, 12, 2, 2, true, output, error));
  assert((output == std::vector<uint8_t>{3,2,1,255,6,5,4,255,9,8,7,255,12,11,10,255}));
  assert(screens::copyFrame(mapped, sizeof(mapped), 4, 8, 0, 2, 1, false, output, error));
  // Truncated chunks, bad row strides, oversized dimensions and integer wraparound
  // must fail before reading mapped memory or allocating a destination.
  assert(!screens::copyFrame(mapped, sizeof(mapped), 4, 19, 12, 2, 2, false, output, error));
  assert(!screens::copyFrame(mapped, sizeof(mapped), 4, 21, 12, 2, 2, false, output, error));
  assert(!screens::copyFrame(mapped, sizeof(mapped), 0, 24, 7, 2, 2, false, output, error));
  assert(!screens::copyFrame(mapped, sizeof(mapped), 0, 24, -8, 2, 2, false, output, error));
  assert(!screens::copyFrame(mapped, sizeof(mapped), 0, 24, 8, 0, 2, false, output, error));
  assert(!screens::copyFrame(nullptr, sizeof(mapped), 0, 24, 8, 2, 2, false, output, error));
  assert(!screens::copyFrame(mapped, sizeof(mapped), UINT32_MAX, 24, 8, 2, 2, false, output, error));
  assert(!screens::copyFrame(mapped, sizeof(mapped), 0, 24, INT32_MAX, 8192, 4320, false, output, error));
  std::cout << "SHM bounds, padding, offset and channel order passed\n";
}
