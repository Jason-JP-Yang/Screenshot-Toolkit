// Pillow's resampling, to the bit, so that the model sees what it was trained on. Worker only.
#pragma once

#include <cstdint>
#include <vector>

namespace sstk::erase {

// Rows of 8-bit pixels with one or three channels.
struct Raster {
  int width = 0;
  int height = 0;
  int channels = 0;
  std::vector<uint8_t> pixels;
};

enum class Filter { kNearest, kBilinear, kBicubic };

Raster Resize(const Raster& in, int width, int height, Filter filter);

}  // namespace sstk::erase
