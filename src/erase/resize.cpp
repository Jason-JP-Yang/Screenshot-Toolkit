// After Pillow's src/libImaging/Resample.c and Geometry.c.
#include "sstk/erase/resize.h"

#include <cmath>

namespace sstk::erase {

namespace {

constexpr int kPrecisionBits = 32 - 8 - 2;

double Bicubic(double x) {
  constexpr double a = -0.5;
  if (x < 0.0) x = -x;
  if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1;
  if (x < 2.0) return (((x - 5) * x + 8) * x - 4) * a;
  return 0.0;
}

double Bilinear(double x) {
  if (x < 0.0) x = -x;
  return x < 1.0 ? 1.0 - x : 0.0;
}

int Coefficients(int in_size, int out_size, double (*filter)(double), double filter_support, std::vector<int>& bounds,
                 std::vector<int32_t>& weights) {
  const double scale = static_cast<double>(static_cast<float>(in_size)) / out_size;
  const double filter_scale = scale < 1.0 ? 1.0 : scale;
  const double support = filter_support * filter_scale;
  const int size = static_cast<int>(std::ceil(support)) * 2 + 1;
  std::vector<double> k(static_cast<size_t>(out_size) * size, 0.0);
  bounds.assign(static_cast<size_t>(out_size) * 2, 0);
  for (int xx = 0; xx < out_size; ++xx) {
    const double center = (xx + 0.5) * scale;
    const double inverse = 1.0 / filter_scale;
    int first = static_cast<int>(center - support + 0.5);
    if (first < 0) first = 0;
    int last = static_cast<int>(center + support + 0.5);
    if (last > in_size) last = in_size;
    last -= first;
    double* row = &k[static_cast<size_t>(xx) * size];
    double total = 0.0;
    for (int x = 0; x < last; ++x) {
      const double w = filter((x + first - center + 0.5) * inverse);
      row[x] = w;
      total += w;
    }
    for (int x = 0; x < last; ++x) {
      if (total != 0.0) row[x] /= total;
    }
    bounds[static_cast<size_t>(xx) * 2] = first;
    bounds[static_cast<size_t>(xx) * 2 + 1] = last;
  }
  weights.resize(k.size());
  for (size_t i = 0; i < k.size(); ++i) {
    weights[i] = k[i] < 0 ? static_cast<int32_t>(-0.5 + k[i] * (1 << kPrecisionBits)) : static_cast<int32_t>(0.5 + k[i] * (1 << kPrecisionBits));
  }
  return size;
}

uint8_t Clip(int32_t in) {
  const int32_t v = in >> kPrecisionBits;
  return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

Raster Nearest(const Raster& in, int width, int height) {
  Raster out{width, height, in.channels, std::vector<uint8_t>(static_cast<size_t>(width) * height * in.channels, 0)};
  const double step_x = static_cast<double>(static_cast<float>(in.width)) / width;
  const double step_y = static_cast<double>(static_cast<float>(in.height)) / height;
  std::vector<int> columns(static_cast<size_t>(width), -1);
  int first = width, last = 0;
  double xo = step_x * 0.5;
  for (int x = 0; x < width; ++x) {
    const int xin = xo < 0.0 ? -1 : static_cast<int>(xo);
    if (xin >= 0 && xin < in.width) {
      last = x + 1;
      if (x < first) first = x;
      columns[static_cast<size_t>(x)] = xin;
    }
    xo += step_x;
  }
  double yo = step_y * 0.5;
  for (int y = 0; y < height; ++y) {
    const int yin = yo < 0.0 ? -1 : static_cast<int>(yo);
    if (yin >= 0 && yin < in.height) {
      for (int x = first; x < last; ++x) {
        for (int c = 0; c < in.channels; ++c) {
          out.pixels[(static_cast<size_t>(y) * width + x) * in.channels + c] =
              in.pixels[(static_cast<size_t>(yin) * in.width + columns[static_cast<size_t>(x)]) * in.channels + c];
        }
      }
    }
    yo += step_y;
  }
  return out;
}

}  // namespace

Raster Resize(const Raster& in, int width, int height, Filter filter) {
  if (in.width == width && in.height == height) return in;
  if (filter == Filter::kNearest) return Nearest(in, width, height);
  double (*kernel)(double) = filter == Filter::kBicubic ? Bicubic : Bilinear;
  const double support = filter == Filter::kBicubic ? 2.0 : 1.0;
  const int channels = in.channels;
  std::vector<int> bounds_h, bounds_v;
  std::vector<int32_t> weights_h, weights_v;
  const int size_h = Coefficients(in.width, width, kernel, support, bounds_h, weights_h);
  const int size_v = Coefficients(in.height, height, kernel, support, bounds_v, weights_v);
  const int first_row = bounds_v[0];
  const int last_row = bounds_v[static_cast<size_t>(height) * 2 - 2] + bounds_v[static_cast<size_t>(height) * 2 - 1];

  Raster current;
  const Raster* source = &in;
  if (width != in.width) {
    for (int i = 0; i < height; ++i) bounds_v[static_cast<size_t>(i) * 2] -= first_row;
    current = Raster{width, last_row - first_row, channels, {}};
    current.pixels.resize(static_cast<size_t>(current.width) * current.height * channels);
    for (int yy = 0; yy < current.height; ++yy) {
      const uint8_t* row = &in.pixels[static_cast<size_t>(yy + first_row) * in.width * channels];
      for (int xx = 0; xx < width; ++xx) {
        const int first = bounds_h[static_cast<size_t>(xx) * 2];
        const int count = bounds_h[static_cast<size_t>(xx) * 2 + 1];
        const int32_t* k = &weights_h[static_cast<size_t>(xx) * size_h];
        for (int c = 0; c < channels; ++c) {
          int32_t sum = 1 << (kPrecisionBits - 1);
          for (int x = 0; x < count; ++x) sum += static_cast<int32_t>(row[(x + first) * channels + c]) * k[x];
          current.pixels[(static_cast<size_t>(yy) * width + xx) * channels + c] = Clip(sum);
        }
      }
    }
    source = &current;
  }
  if (height == in.height) {
    if (source == &in) return in;
    return current;
  }

  Raster out{source->width, height, channels, {}};
  out.pixels.resize(static_cast<size_t>(out.width) * height * channels);
  for (int yy = 0; yy < height; ++yy) {
    const int32_t* k = &weights_v[static_cast<size_t>(yy) * size_v];
    const int first = bounds_v[static_cast<size_t>(yy) * 2];
    const int count = bounds_v[static_cast<size_t>(yy) * 2 + 1];
    for (int xx = 0; xx < source->width; ++xx) {
      for (int c = 0; c < channels; ++c) {
        int32_t sum = 1 << (kPrecisionBits - 1);
        for (int y = 0; y < count; ++y) {
          sum += static_cast<int32_t>(source->pixels[(static_cast<size_t>(y + first) * source->width + xx) * channels + c]) * k[y];
        }
        out.pixels[(static_cast<size_t>(yy) * out.width + xx) * channels + c] = Clip(sum);
      }
    }
  }
  return out;
}

}  // namespace sstk::erase
