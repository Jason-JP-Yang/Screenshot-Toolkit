#include "sstk/graphics/image.h"

#include "sstk/config/colors.h"
#include "sstk/config/layout.h"

#include <emmintrin.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace sstk {

namespace {

float RoundedBoxDistance(float px, float py, float cx, float cy, float half_w, float half_h, float radius) {
  float qx = std::fabs(px - cx) - half_w + radius;
  float qy = std::fabs(py - cy) - half_h + radius;
  float ox = std::max(qx, 0.0f);
  float oy = std::max(qy, 0.0f);
  return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
}

float Coverage(float distance) { return std::clamp(0.5f - distance, 0.0f, 1.0f); }

uint8_t ToByte(float value) { return static_cast<uint8_t>(std::clamp(value + 0.5f, 0.0f, 255.0f)); }

// Separable two-pass box blur over the color channels, clamped at the edges.
void BoxBlur(Image& image, int radius) {
  const int width = image.width();
  const int height = image.height();
  const int window = radius * 2 + 1;
  std::vector<uint8_t> line(static_cast<size_t>(std::max(width, height)) * 4);

  auto blur_line = [&](uint8_t* start, int count, int step) {
    for (int i = 0; i < count; ++i) std::copy_n(start + static_cast<ptrdiff_t>(i) * step, 4, line.begin() + i * 4);
    int sum[3] = {0, 0, 0};
    for (int i = -radius; i <= radius; ++i) {
      const uint8_t* p = line.data() + std::clamp(i, 0, count - 1) * 4;
      for (int c = 0; c < 3; ++c) sum[c] += p[c];
    }
    for (int i = 0; i < count; ++i) {
      uint8_t* out = start + static_cast<ptrdiff_t>(i) * step;
      for (int c = 0; c < 3; ++c) out[c] = static_cast<uint8_t>(sum[c] / window);
      const uint8_t* add = line.data() + std::min(i + radius + 1, count - 1) * 4;
      const uint8_t* remove = line.data() + std::max(i - radius, 0) * 4;
      for (int c = 0; c < 3; ++c) sum[c] += add[c] - remove[c];
    }
  };

  for (int y = 0; y < height; ++y) blur_line(image.data() + static_cast<ptrdiff_t>(y) * image.stride(), width, 4);
  for (int x = 0; x < width; ++x) blur_line(image.data() + static_cast<ptrdiff_t>(x) * 4, height, image.stride());
}

float SegmentDistance(float px, float py, float ax, float ay, float bx, float by) {
  const float abx = bx - ax;
  const float aby = by - ay;
  const float t = std::clamp(((px - ax) * abx + (py - ay) * aby) / std::max(abx * abx + aby * aby, 1e-6f), 0.0f, 1.0f);
  const float dx = px - (ax + abx * t);
  const float dy = py - (ay + aby * t);
  return std::sqrt(dx * dx + dy * dy);
}

// Grows [low, high] about its middle to at least `least`, within [floor, ceiling], on whole pixels.
void Widen(float& low, float& high, float least, float floor, float ceiling) {
  least = std::min(least, ceiling - floor);
  if (high - low >= least) return;
  low = std::clamp(std::round((low + high - least) * 0.5f), floor, ceiling - least);
  high = low + least;
}

// Writes one premultiplied pixel of a 0xRRGGBB color at some coverage.
void WriteCoverage(uint8_t* out, uint32_t color, float coverage) {
  out[0] = ToByte((color & 0xFF) * coverage);
  out[1] = ToByte(((color >> 8) & 0xFF) * coverage);
  out[2] = ToByte(((color >> 16) & 0xFF) * coverage);
  out[3] = ToByte(coverage * 255.0f);
}

// A shape on clear pixels. The callback gets pixel centers and returns coverage.
template <typename Shape>
Image RenderShape(int width, int height, uint32_t color, Shape shape) {
  Image image = Image::Allocate(width, height);
  if (!image) return image;
  uint8_t* out = image.data();
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x, out += 4) WriteCoverage(out, color, shape(x + 0.5f, y + 0.5f));
  }
  return image;
}

// As RenderShape, on a square, with the callback in icon units given how many pixels one unit is.
template <typename Shape>
Image RenderIcon(int size, float scale, uint32_t color, Shape shape) {
  return RenderShape(size, size, color, [&](float x, float y) { return shape(x / scale, y / scale); });
}

// The ring of a rounded box, `stroke` wide, drawn inside its edge.
float Outline(float px, float py, float cx, float cy, float half_w, float half_h, float radius, float stroke) {
  return Coverage(std::fabs(RoundedBoxDistance(px, py, cx, cy, half_w, half_h, radius) + stroke * 0.5f) - stroke * 0.5f);
}

}  // namespace

Image::~Image() { Reset(); }

Image::Image(Image&& other) noexcept { *this = std::move(other); }

Image& Image::operator=(Image&& other) noexcept {
  if (this != &other) {
    Reset();
    width_ = std::exchange(other.width_, 0);
    height_ = std::exchange(other.height_, 0);
    data_ = std::exchange(other.data_, nullptr);
    dib_ = std::exchange(other.dib_, nullptr);
  }
  return *this;
}

void Image::Reset() {
  if (dib_ != nullptr) {
    DeleteObject(dib_);
  } else if (data_ != nullptr) {
    VirtualFree(data_, 0, MEM_RELEASE);
  }
  dib_ = nullptr;
  data_ = nullptr;
  width_ = height_ = 0;
}

Image Image::Allocate(int width, int height) {
  Image image;
  void* memory = VirtualAlloc(nullptr, static_cast<size_t>(width) * height * 4, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  if (memory == nullptr) return image;
  image.width_ = width;
  image.height_ = height;
  image.data_ = static_cast<uint8_t*>(memory);
  return image;
}

namespace {

// The pointer as it shows on screen, over a copy of the screen whose top-left corner is at `origin`.
void DrawPointer(HDC dc, POINT origin) {
  CURSORINFO cursor{sizeof(cursor)};
  if (!GetCursorInfo(&cursor) || (cursor.flags & CURSOR_SHOWING) == 0 || cursor.hCursor == nullptr) return;
  ICONINFO icon{};
  if (!GetIconInfo(cursor.hCursor, &icon)) return;
  DrawIconEx(dc, cursor.ptScreenPos.x - static_cast<int>(icon.xHotspot) - origin.x, cursor.ptScreenPos.y - static_cast<int>(icon.yHotspot) - origin.y,
             cursor.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
  if (icon.hbmMask != nullptr) DeleteObject(icon.hbmMask);
  if (icon.hbmColor != nullptr) DeleteObject(icon.hbmColor);
}

}  // namespace

std::shared_ptr<const Image> CaptureScreen(const RECT& bounds, bool pointer) {
  const int width = bounds.right - bounds.left;
  const int height = bounds.bottom - bounds.top;

  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = -height;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;

  HDC screen = GetDC(nullptr);
  HDC memory_dc = CreateCompatibleDC(screen);
  void* bits = nullptr;
  HBITMAP dib = CreateDIBSection(memory_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  std::shared_ptr<Image> image;
  if (dib != nullptr) {
    HGDIOBJ previous = SelectObject(memory_dc, dib);
    BOOL copied = BitBlt(memory_dc, 0, 0, width, height, screen, bounds.left, bounds.top, SRCCOPY | CAPTUREBLT);
    if (copied && pointer) DrawPointer(memory_dc, POINT{bounds.left, bounds.top});
    SelectObject(memory_dc, previous);
    if (copied) {
      image = std::make_shared<Image>();
      image->width_ = width;
      image->height_ = height;
      image->data_ = static_cast<uint8_t*>(bits);
      image->dib_ = dib;
    } else {
      DeleteObject(dib);
    }
  }
  DeleteDC(memory_dc);
  ReleaseDC(nullptr, screen);
  return image;
}

Image Halve(const Image& source) {
  const int width = std::max(source.width() / 2, 1);
  const int height = std::max(source.height() / 2, 1);
  Image result = Image::Allocate(width, height);
  if (!result) return result;

  for (int y = 0; y < height; ++y) {
    const uint8_t* row0 = source.data() + static_cast<ptrdiff_t>(y) * 2 * source.stride();
    const uint8_t* row1 = row0 + (source.height() > 1 ? source.stride() : 0);
    uint8_t* out = result.data() + static_cast<ptrdiff_t>(y) * result.stride();
    int x = 0;
    for (; x + 4 <= width; x += 4) {
      __m128i a0 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row0 + static_cast<ptrdiff_t>(x) * 8));
      __m128i a1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row0 + static_cast<ptrdiff_t>(x) * 8 + 16));
      __m128i b0 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row1 + static_cast<ptrdiff_t>(x) * 8));
      __m128i b1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row1 + static_cast<ptrdiff_t>(x) * 8 + 16));
      __m128i v0 = _mm_avg_epu8(a0, b0);
      __m128i v1 = _mm_avg_epu8(a1, b1);
      __m128 even = _mm_shuffle_ps(_mm_castsi128_ps(v0), _mm_castsi128_ps(v1), _MM_SHUFFLE(2, 0, 2, 0));
      __m128 odd = _mm_shuffle_ps(_mm_castsi128_ps(v0), _mm_castsi128_ps(v1), _MM_SHUFFLE(3, 1, 3, 1));
      _mm_storeu_si128(reinterpret_cast<__m128i*>(out + static_cast<ptrdiff_t>(x) * 4),
                       _mm_avg_epu8(_mm_castps_si128(even), _mm_castps_si128(odd)));
    }
    for (; x < width; ++x) {
      const uint8_t* p0 = row0 + static_cast<ptrdiff_t>(x) * 8;
      const uint8_t* p1 = row1 + static_cast<ptrdiff_t>(x) * 8;
      const bool has_right = x * 2 + 1 < source.width();
      for (int c = 0; c < 3; ++c) {
        int r0 = has_right ? p0[c + 4] : p0[c];
        int r1 = has_right ? p1[c + 4] : p1[c];
        out[static_cast<ptrdiff_t>(x) * 4 + c] = static_cast<uint8_t>((p0[c] + p1[c] + r0 + r1 + 2) / 4);
      }
      out[static_cast<ptrdiff_t>(x) * 4 + 3] = 255;
    }
  }
  return result;
}

Image CopyRect(const Image& source, int left, int top, int width, int height) {
  Image result = Image::Allocate(width, height);
  if (!result) return result;
  for (int y = 0; y < height; ++y) {
    std::copy_n(source.data() + static_cast<ptrdiff_t>(top + y) * source.stride() + static_cast<ptrdiff_t>(left) * 4,
                result.stride(), result.data() + static_cast<ptrdiff_t>(y) * result.stride());
  }
  return result;
}

Image TurnImage(const Image& source, int quarters) {
  quarters = ((quarters % 4) + 4) % 4;
  if (!source) return Image();
  const int w = source.width();
  const int h = source.height();
  if (quarters == 0) return CopyRect(source, 0, 0, w, h);
  const bool sideways = quarters % 2 == 1;
  Image result = Image::Allocate(sideways ? h : w, sideways ? w : h);
  if (!result) return result;
  for (int y = 0; y < h; ++y) {
    const auto* row = reinterpret_cast<const uint32_t*>(source.data() + static_cast<ptrdiff_t>(y) * source.stride());
    for (int x = 0; x < w; ++x) {
      int to_x = x;
      int to_y = y;
      if (quarters == 1) {
        to_x = h - 1 - y;
        to_y = x;
      } else if (quarters == 2) {
        to_x = w - 1 - x;
        to_y = h - 1 - y;
      } else {
        to_x = y;
        to_y = w - 1 - x;
      }
      reinterpret_cast<uint32_t*>(result.data() + static_cast<ptrdiff_t>(to_y) * result.stride())[to_x] = row[x];
    }
  }
  return result;
}

namespace {

Resampler::Span MakeSpan(double start, double end, int limit) {
  Resampler::Span span{};
  span.first = std::clamp(static_cast<int>(std::floor(start)), 0, limit - 1);
  span.last = std::clamp(static_cast<int>(std::ceil(end)) - 1, span.first, limit - 1);
  if (span.first == span.last) {
    span.first_weight = static_cast<float>(std::max(end - start, 1e-4));
    span.last_weight = 0.0f;
  } else {
    span.first_weight = static_cast<float>(span.first + 1 - start);
    span.last_weight = static_cast<float>(end - span.last);
  }
  return span;
}

}  // namespace

Resampler::Resampler(int source_width, int source_height, double left, double top, double right, double bottom, int width, int height)
    : source_height_(source_height), width_(width) {
  left = std::clamp(left, 0.0, static_cast<double>(source_width));
  right = std::clamp(right, left, static_cast<double>(source_width));
  top = std::clamp(top, 0.0, static_cast<double>(source_height));
  bottom = std::clamp(bottom, top, static_cast<double>(source_height));
  top_ = top;
  step_y_ = (bottom - top) / height;
  const double step_x = (right - left) / width;
  columns_.resize(static_cast<size_t>(width));
  column_norm_.resize(static_cast<size_t>(width));
  for (int x = 0; x < width; ++x) {
    columns_[x] = MakeSpan(left + x * step_x, left + (x + 1) * step_x, source_width);
    const Span& span = columns_[x];
    column_norm_[x] = span.first == span.last ? span.first_weight
                                              : span.first_weight + span.last_weight + (span.last - span.first - 1);
  }
}

Resampler::Span Resampler::Row(int y) const { return MakeSpan(top_ + y * step_y_, top_ + (y + 1) * step_y_, source_height_); }

void Resampler::Make(int first, int last, const uint8_t* source, int source_first, ptrdiff_t stride, uint8_t* out, ptrdiff_t out_stride) const {
  std::vector<float> accumulator(static_cast<size_t>(width_) * 4);
  const __m128i zero = _mm_setzero_si128();

  for (int y = first; y < last; ++y) {
    const Span rows = Row(y);
    std::fill(accumulator.begin(), accumulator.end(), 0.0f);
    float row_norm = 0.0f;

    for (int sy = rows.first; sy <= rows.last; ++sy) {
      float row_weight = 1.0f;
      if (sy == rows.first) row_weight = rows.first_weight;
      else if (sy == rows.last) row_weight = rows.last_weight;
      if (row_weight <= 0.0f) continue;
      row_norm += row_weight;

      const uint32_t* pixels = reinterpret_cast<const uint32_t*>(source + static_cast<ptrdiff_t>(sy - source_first) * stride);
      float* acc = accumulator.data();
      for (int x = 0; x < width_; ++x, acc += 4) {
        const Span& span = columns_[x];
        __m128 sum = _mm_setzero_ps();
        for (int sx = span.first; sx <= span.last; ++sx) {
          float weight = 1.0f;
          if (sx == span.first) weight = span.first_weight;
          else if (sx == span.last) weight = span.last_weight;
          __m128i bytes = _mm_cvtsi32_si128(static_cast<int>(pixels[sx]));
          __m128i words = _mm_unpacklo_epi8(bytes, zero);
          __m128 values = _mm_cvtepi32_ps(_mm_unpacklo_epi16(words, zero));
          sum = _mm_add_ps(sum, _mm_mul_ps(values, _mm_set1_ps(weight)));
        }
        _mm_storeu_ps(acc, _mm_add_ps(_mm_loadu_ps(acc), _mm_mul_ps(sum, _mm_set1_ps(row_weight))));
      }
    }

    uint8_t* line = out + static_cast<ptrdiff_t>(y) * out_stride;
    const float* acc = accumulator.data();
    for (int x = 0; x < width_; ++x, acc += 4, line += 4) {
      const float norm = 1.0f / (column_norm_[x] * row_norm);
      line[0] = ToByte(acc[0] * norm);
      line[1] = ToByte(acc[1] * norm);
      line[2] = ToByte(acc[2] * norm);
      line[3] = 255;
    }
  }
}

Image ResampleArea(const PixelView& source, double left, double top, double right, double bottom, int width, int height) {
  Image result = Image::Allocate(width, height);
  if (!result) return result;
  const Resampler sampler(source.width, source.height, left, top, right, bottom, width, height);
  sampler.Make(0, height, source.data, 0, source.stride, result.data(), result.stride());
  return result;
}

namespace {

// The clear pixels of a line take the color of the nearest that is not, marked as taken rather than had.
void CarryAlong(uint8_t* start, int count, ptrdiff_t step) {
  const auto at = [&](int i) { return reinterpret_cast<uint32_t*>(start + static_cast<ptrdiff_t>(i) * step); };
  std::vector<int> before(static_cast<size_t>(count), -1);
  int last = -1;
  for (int i = 0; i < count; ++i) {
    if ((*at(i) >> 24) != 0) last = i;
    before[static_cast<size_t>(i)] = last;
  }
  int next = -1;
  for (int i = count - 1; i >= 0; --i) {
    if ((*at(i) >> 24) != 0) {
      next = i;
      continue;
    }
    const int previous = before[static_cast<size_t>(i)];
    const int pick = previous < 0 ? next : next < 0 ? previous : (i - previous <= next - i ? previous : next);
    if (pick >= 0) *at(i) = (*at(pick) & 0xFFFFFFu) | 0x01000000u;
  }
}

}  // namespace

void Smear(Image& image, int radius) {
  const int width = image.width();
  const int height = image.height();
  if (width <= 0 || height <= 0) return;
  for (int y = 0; y < height; ++y) CarryAlong(image.data() + static_cast<ptrdiff_t>(y) * image.stride(), width, 4);
  for (int x = 0; x < width; ++x) CarryAlong(image.data() + static_cast<ptrdiff_t>(x) * 4, height, image.stride());
  auto* pixels = reinterpret_cast<uint32_t*>(image.data());
  for (int i = 0; i < width * height; ++i) pixels[i] |= 0xFF000000u;
  if (radius <= 0) return;
  BoxBlur(image, radius);
  BoxBlur(image, radius);
}

Image RenderFrost(const Image& frame, const RECT& rect, int downscale, uint32_t tint_bgr, float tint_alpha) {
  const int width = std::max<int>((rect.right - rect.left) / downscale, 1);
  const int height = std::max<int>((rect.bottom - rect.top) / downscale, 1);
  Image frost = ResampleArea(frame, rect.left, rect.top, rect.right, rect.bottom, width, height);
  if (!frost) return frost;
  BoxBlur(frost, 2);
  BoxBlur(frost, 2);

  const float tint[3] = {static_cast<float>(tint_bgr & 0xFF), static_cast<float>((tint_bgr >> 8) & 0xFF),
                         static_cast<float>((tint_bgr >> 16) & 0xFF)};
  uint8_t* p = frost.data();
  for (int i = 0; i < width * height; ++i, p += 4) {
    for (int c = 0; c < 3; ++c) p[c] = ToByte(p[c] * (1.0f - tint_alpha) + tint[c] * tint_alpha);
    p[3] = 255;
  }
  return frost;
}

Image RenderShadow(int box_width, int box_height, float radius, float pad, const ShadowLayer* layers, int layer_count) {
  const int width = box_width + static_cast<int>(std::ceil(pad)) * 2;
  const int height = box_height + static_cast<int>(std::ceil(pad)) * 2;
  Image shadow = Image::Allocate(width, height);
  if (!shadow) return shadow;

  const float cx = width * 0.5f;
  const float half_w = box_width * 0.5f;
  const float half_h = box_height * 0.5f;
  uint8_t* out = shadow.data();
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x, out += 4) {
      float transparency = 1.0f;
      for (int i = 0; i < layer_count; ++i) {
        const float cy = height * 0.5f + layers[i].offset_y;
        const float grow = layers[i].spread;
        const float distance = RoundedBoxDistance(x + 0.5f, y + 0.5f, cx, cy, half_w + grow, half_h + grow, std::max(radius + grow, 0.0f));
        const float density = 0.5f * static_cast<float>(std::erfc(distance / (layers[i].sigma * 1.41421356f)));
        transparency *= 1.0f - layers[i].alpha * density;
      }
      out[0] = out[1] = out[2] = 0;
      out[3] = ToByte((1.0f - transparency) * 255.0f);
    }
  }
  return shadow;
}

Image RenderGlyph(const GlyphSpec& glyph, int width, int height, float scale, uint32_t color, float color_alpha) {
  const float stroke = 1.1f * scale;
  const float corner = 2.8f * scale;

  float screen_w = 20.0f * scale;
  float screen_h = screen_w / glyph.screen_aspect;
  if (screen_h > 15.0f * scale) {
    screen_h = 15.0f * scale;
    screen_w = screen_h * glyph.screen_aspect;
  }
  // Snap the outline to whole pixels so that the strokes stay crisp at any display scale.
  const float origin_x = std::round((width - screen_w) * 0.5f);
  const float origin_y = std::round((height - screen_h) * 0.5f);
  screen_w = std::round(screen_w);
  screen_h = std::round(screen_h);
  const float cx = origin_x + screen_w * 0.5f;
  const float cy = origin_y + screen_h * 0.5f;

  const float gutter = 2.1f * scale;
  const float minimum_fill = 2.2f * scale;
  const float taskbar_gap = std::round(2.6f * scale);
  const float inner_x = origin_x + gutter;
  const float inner_y = origin_y + gutter;
  const float inner_w = screen_w - gutter * 2.0f;
  const float inner_h = screen_h - gutter * 2.0f;
  float fill_l = std::round(inner_x + glyph.left * inner_w);
  float fill_r = std::round(inner_x + glyph.right * inner_w);
  float fill_t = std::round(inner_y + glyph.top * inner_h);
  float fill_b = std::round(inner_y + glyph.bottom * inner_h);
  // At this size the real taskbar is a sliver, so its absence is drawn as a clear gap along its edge.
  switch (glyph.gap) {
    case GlyphGap::kLeft: fill_l = std::round(inner_x) + taskbar_gap; break;
    case GlyphGap::kTop: fill_t = std::round(inner_y) + taskbar_gap; break;
    case GlyphGap::kRight: fill_r = std::round(inner_x + inner_w) - taskbar_gap; break;
    case GlyphGap::kBottom: fill_b = std::round(inner_y + inner_h) - taskbar_gap; break;
    case GlyphGap::kNone: break;
  }
  // A small window grows to hold the scroll chevron.
  if (glyph.scroll) {
    Widen(fill_l, fill_r, std::round(10.0f * scale), std::round(inner_x), std::round(inner_x + inner_w));
    Widen(fill_t, fill_b, std::round(7.0f * scale), std::round(inner_y), std::round(inner_y + inner_h));
  }
  if (fill_r - fill_l < minimum_fill) fill_r = fill_l + minimum_fill;
  if (fill_b - fill_t < minimum_fill) fill_b = fill_t + minimum_fill;
  const float fill_cx = (fill_l + fill_r) * 0.5f;
  const float fill_cy = (fill_t + fill_b) * 0.5f;
  const float fill_hw = (fill_r - fill_l) * 0.5f;
  const float fill_hh = (fill_b - fill_t) * 0.5f;
  const float fill_corner = 1.0f * scale;
  // The chevron's units shrink to fit a short screen.
  const float unit = std::min({scale, (fill_r - fill_l) / 10.0f, (fill_b - fill_t) / 6.6f});
  const float arm_x = std::max(fill_hw * 0.62f, stroke * 1.6f);
  const float arm_y = std::max(fill_hh * 0.62f, stroke * 1.6f);
  return RenderShape(width, height, color, [&](float px, float py) {
    const float outline = Outline(px, py, cx, cy, screen_w * 0.5f, screen_h * 0.5f, corner, stroke);
    if (glyph.custom) {
      float marks = 1e9f;
      for (const float sx : {-1.0f, 1.0f}) {
        for (const float sy : {-1.0f, 1.0f}) {
          const float kx = fill_cx + sx * fill_hw;
          const float ky = fill_cy + sy * fill_hh;
          marks = std::min({marks, SegmentDistance(px, py, kx, ky, kx - sx * arm_x, ky), SegmentDistance(px, py, kx, ky, kx, ky - sy * arm_y)});
        }
      }
      return std::max(outline, Coverage(marks - stroke * 0.55f)) * color_alpha;
    }
    float fill = Coverage(RoundedBoxDistance(px, py, fill_cx, fill_cy, fill_hw, fill_hh, fill_corner));
    if (glyph.scroll && fill > 0.0f) {
      const float ux = (px - fill_cx) / unit;
      const float uy = (py - fill_cy) / unit;
      const float chevron = std::min(SegmentDistance(ux, uy, -3.0f, -1.6f, 0.0f, 1.6f), SegmentDistance(ux, uy, 0.0f, 1.6f, 3.0f, -1.6f));
      fill *= 1.0f - Coverage((chevron - 0.85f) * unit);
    }
    return std::max(outline, fill) * color_alpha;
  });
}

namespace {

// Lays one premultiplied image over another.
void Overlay(Image& canvas, const Image& part, int at_x, int at_y) {
  for (int y = 0; y < part.height(); ++y) {
    const int to_y = at_y + y;
    if (to_y < 0 || to_y >= canvas.height()) continue;
    for (int x = 0; x < part.width(); ++x) {
      const int to_x = at_x + x;
      if (to_x < 0 || to_x >= canvas.width()) continue;
      const uint8_t* from = part.data() + static_cast<ptrdiff_t>(y) * part.stride() + static_cast<ptrdiff_t>(x) * 4;
      uint8_t* to = canvas.data() + static_cast<ptrdiff_t>(to_y) * canvas.stride() + static_cast<ptrdiff_t>(to_x) * 4;
      const int keep = 255 - from[3];
      for (int c = 0; c < 4; ++c) to[c] = static_cast<uint8_t>(from[c] + (to[c] * keep + 127) / 255);
    }
  }
}

}  // namespace

Image RenderKeycap(const std::wstring& name, int height, float scale, uint32_t color) {
  const bool windows = name == L"Win";
  const float stroke = std::max(scale, 1.0f);
  const float corner = 3.4f * scale;
  const float least = std::round(height * 17.0f / 15.0f);
  if (windows || name == L"Enter") {
    const int width = static_cast<int>(least);
    const float cx = width * 0.5f;
    const float cy = height * 0.5f;
    return RenderShape(width, height, color, [&](float px, float py) {
      const float cap = Outline(px, py, cx, cy, width * 0.5f, height * 0.5f, corner, stroke);
      const float ux = (px - cx) / scale;
      const float uy = (py - cy) / scale;
      float symbol;
      if (windows) {
        float pane = 1e9f;
        for (const float sx : {-1.88f, 1.88f}) {
          for (const float sy : {-1.88f, 1.88f}) pane = std::min(pane, RoundedBoxDistance(ux, uy, sx, sy, 1.45f, 1.45f, 0.35f));
        }
        symbol = Coverage(pane * scale);
      } else {
        const float arrow = std::min({SegmentDistance(ux, uy, 2.8f, -2.6f, 2.8f, 1.1f), SegmentDistance(ux, uy, 2.8f, 1.1f, -2.9f, 1.1f),
                                      SegmentDistance(ux, uy, -2.9f, 1.1f, -0.9f, -0.9f), SegmentDistance(ux, uy, -2.9f, 1.1f, -0.9f, 3.1f)});
        symbol = Coverage((arrow - 0.52f) * scale);
      }
      return std::max(cap, symbol);
    });
  }
  // Letters, in the selector's label face, at about the height of the symbols' marks.
  const TextLine text = RenderText(name.c_str(), std::max(static_cast<int>(std::lround(height * 0.6f)), 1), color);
  const float pad = std::round(height * 0.3f);
  const int width = static_cast<int>(std::max(least, std::ceil(text.advance + pad * 2.0f)));
  Image cap = RenderShape(width, height, color, [&](float px, float py) {
    return Outline(px, py, width * 0.5f, height * 0.5f, width * 0.5f, height * 0.5f, corner, stroke);
  });
  if (cap && text.image) {
    Overlay(cap, text.image, static_cast<int>(std::lround((width - text.advance) * 0.5f - text.origin)),
            static_cast<int>(std::lround(height * 0.5f - (text.baseline - text.cap_height * 0.5f))));
  }
  return cap;
}

Image RenderKeycaps(const std::vector<std::wstring>& names, int height, float scale, uint32_t color, float gap) {
  std::vector<Image> caps;
  int width = 0;
  for (const std::wstring& name : names) {
    caps.push_back(RenderKeycap(name, height, scale, color));
    width += caps.back().width() + (caps.size() > 1 ? static_cast<int>(std::lround(gap)) : 0);
  }
  Image row = Image::Allocate(std::max(width, 1), height);
  if (!row) return row;
  int x = 0;
  for (const Image& cap : caps) {
    Overlay(row, cap, x, 0);
    x += cap.width() + static_cast<int>(std::lround(gap));
  }
  return row;
}

Image RenderStatusIcon(StatusIcon icon, int size, float scale, uint32_t color) {
  const float center = size * 0.5f;
  return RenderShape(size, size, color, [&](float px, float py) {
    const float ux = (px - center) / scale;
    const float uy = (py - center) / scale;
    float distance;
    if (icon == StatusIcon::kCheck) {
      distance = std::min(SegmentDistance(ux, uy, -4.3f, 0.2f, -1.4f, 3.1f), SegmentDistance(ux, uy, -1.4f, 3.1f, 4.3f, -3.2f)) - 0.85f;
    } else if (icon == StatusIcon::kCross) {
      distance = std::min(SegmentDistance(ux, uy, -3.5f, -3.5f, 3.5f, 3.5f), SegmentDistance(ux, uy, -3.5f, 3.5f, 3.5f, -3.5f)) - 0.85f;
    } else {
      const float dot = std::sqrt(ux * ux + (uy - 4.0f) * (uy - 4.0f)) - 1.1f;
      distance = std::min(SegmentDistance(ux, uy, 0.0f, -4.6f, 0.0f, 1.0f) - 0.92f, dot);
    }
    return Coverage(distance * scale);
  });
}

Image RenderSprite(const Image& thumbnail, float radius, float border, uint32_t border_color, int margin) {
  const float edge[3] = {static_cast<float>(border_color & 0xFF), static_cast<float>((border_color >> 8) & 0xFF),
                         static_cast<float>((border_color >> 16) & 0xFF)};
  const int width = thumbnail.width() + margin * 2;
  const int height = thumbnail.height() + margin * 2;
  Image sprite = Image::Allocate(width, height);
  if (!sprite) return sprite;

  const float cx = width * 0.5f;
  const float cy = height * 0.5f;
  const float half_w = thumbnail.width() * 0.5f;
  const float half_h = thumbnail.height() * 0.5f;
  uint8_t* out = sprite.data();
  for (int y = 0; y < height; ++y) {
    const int source_y = std::clamp(y - margin, 0, thumbnail.height() - 1);
    const uint8_t* row = thumbnail.data() + static_cast<ptrdiff_t>(source_y) * thumbnail.stride();
    for (int x = 0; x < width; ++x, out += 4) {
      const float px = x + 0.5f;
      const float py = y + 0.5f;
      const float outer = Coverage(RoundedBoxDistance(px, py, cx, cy, half_w, half_h, radius));
      if (outer <= 0.0f) {
        out[0] = out[1] = out[2] = out[3] = 0;
        continue;
      }
      const float inner = Coverage(RoundedBoxDistance(px, py, cx, cy, half_w - border, half_h - border, std::max(radius - border, 0.0f)));
      const uint8_t* source = row + static_cast<ptrdiff_t>(std::clamp(x - margin, 0, thumbnail.width() - 1)) * 4;
      for (int c = 0; c < 3; ++c) out[c] = ToByte((edge[c] + (source[c] - edge[c]) * inner) * outer);
      out[3] = ToByte(outer * 255.0f);
    }
  }
  return sprite;
}

Image RenderPlusBadge(int size, int pad, float scale, uint32_t color) {
  const int canvas = size + pad * 2;
  Image badge = Image::Allocate(canvas, canvas);
  if (!badge) return badge;

  const float center = canvas * 0.5f;
  const float radius = size * 0.5f;
  const float ring = 1.5f * scale;
  const float arm = radius * 0.46f;
  const float stroke = 1.05f * scale;
  const float sigma = 2.6f * scale;
  const float shadow_offset = 1.4f * scale;
  const float fill[3] = {static_cast<float>(color & 0xFF), static_cast<float>((color >> 8) & 0xFF), static_cast<float>((color >> 16) & 0xFF)};
  uint8_t* out = badge.data();
  for (int y = 0; y < canvas; ++y) {
    for (int x = 0; x < canvas; ++x, out += 4) {
      const float px = x + 0.5f - center;
      const float py = y + 0.5f - center;
      const float distance = std::sqrt(px * px + py * py);
      const float shadow_distance = std::sqrt(px * px + (py - shadow_offset) * (py - shadow_offset));
      const float disc = Coverage(distance - radius);
      const float core = Coverage(distance - (radius - ring));
      const float shadow = 0.32f * 0.5f * static_cast<float>(std::erfc((shadow_distance - radius) / (sigma * 1.41421356f)));
      const float plus = std::max(Coverage(SegmentDistance(px, py, -arm, 0.0f, arm, 0.0f) - stroke),
                                  Coverage(SegmentDistance(px, py, 0.0f, -arm, 0.0f, arm) - stroke));
      const float alpha = disc + shadow * (1.0f - disc);
      for (int c = 0; c < 3; ++c) {
        const float face = 255.0f + (fill[c] - 255.0f) * core * (1.0f - plus);
        out[c] = ToByte(face * disc);
      }
      out[3] = ToByte(alpha * 255.0f);
    }
  }
  return badge;
}

Image RenderBinCan(int size, float scale, uint32_t color) {
  return RenderIcon(size, scale, color, [scale](float x, float y) {
    // A solid body narrowing toward its base, with two slots cut out.
    const float taper = 1.0f + 0.15f * std::clamp((y - 9.6f) / 11.8f, 0.0f, 1.0f);
    const float body = RoundedBoxDistance(12.0f + (x - 12.0f) * taper, y, 12.0f, 15.5f, 6.7f, 5.9f, 2.0f);
    const float slots = std::min(SegmentDistance(x, y, 9.6f, 12.9f, 9.9f, 18.2f), SegmentDistance(x, y, 14.4f, 12.9f, 14.1f, 18.2f)) - 0.72f;
    return Coverage(body * scale) * (1.0f - Coverage(slots * scale));
  });
}

Image RenderBinLid(int size, float scale, uint32_t color) {
  return RenderIcon(size, scale, color, [scale](float x, float y) {
    const float bar = RoundedBoxDistance(x, y, 12.0f, 7.3f, 7.9f, 1.25f, 1.25f);
    const float grip = RoundedBoxDistance(x, y, 12.0f, 5.0f, 2.8f, 1.7f, 1.1f);
    return Coverage(std::min(bar, grip) * scale);
  });
}

TextLine RenderText(const wchar_t* text, int font_pixels, uint32_t color) {
  return RenderText(text, font_pixels, color,
                    TextStyle{config::kLabelFaces, ARRAYSIZE(config::kLabelFaces), FW_NORMAL, false, config::kLabelWeight});
}

namespace {

// Drawn large and reduced, which gives even, unhinted edges at any display scale.
constexpr int kOversample = 6;

// Selects the first of the style's faces that is installed, at the oversampled size. Null when none is.
HFONT SelectFace(HDC dc, int font_pixels, const TextStyle& style, HGDIOBJ* previous_font) {
  for (int i = 0; i < style.face_count; ++i) {
    const wchar_t* face = style.faces[i];
    HFONT font = CreateFontW(-font_pixels * kOversample, 0, 0, 0, style.weight, style.italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    *previous_font = SelectObject(dc, font);
    wchar_t chosen[LF_FACESIZE];
    GetTextFaceW(dc, LF_FACESIZE, chosen);
    if (lstrcmpiW(chosen, face) == 0) return font;
    SelectObject(dc, *previous_font);
    DeleteObject(font);
  }
  return nullptr;
}

}  // namespace

float MeasureText(const wchar_t* text, int font_pixels, const TextStyle& style) {
  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) return 0.0f;
  HGDIOBJ previous_font = nullptr;
  HFONT font = SelectFace(dc, font_pixels, style, &previous_font);
  float advance = 0.0f;
  if (font != nullptr) {
    SIZE extent{};
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &extent);
    advance = static_cast<float>(extent.cx) / kOversample;
    SelectObject(dc, previous_font);
    DeleteObject(font);
  }
  DeleteDC(dc);
  return advance;
}

std::vector<float> MeasureCarets(const wchar_t* text, int font_pixels, const TextStyle& style) {
  const int length = lstrlenW(text);
  std::vector<float> carets(static_cast<size_t>(length) + 1, 0.0f);
  if (length == 0) return carets;
  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) return carets;
  HGDIOBJ previous_font = nullptr;
  HFONT font = SelectFace(dc, font_pixels, style, &previous_font);
  if (font != nullptr) {
    std::vector<int> extents(static_cast<size_t>(length), 0);
    SIZE extent{};
    if (GetTextExtentExPointW(dc, text, length, 0, nullptr, extents.data(), &extent)) {
      for (int i = 0; i < length; ++i) carets[static_cast<size_t>(i) + 1] = static_cast<float>(extents[static_cast<size_t>(i)]) / kOversample;
    }
    SelectObject(dc, previous_font);
    DeleteObject(font);
  }
  DeleteDC(dc);
  return carets;
}

TextMeasurer::TextMeasurer(int font_pixels, const TextStyle& style) : dc_(CreateCompatibleDC(nullptr)) {
  if (dc_ != nullptr) font_ = SelectFace(dc_, font_pixels, style, &previous_);
}

TextMeasurer::~TextMeasurer() {
  if (font_ != nullptr) {
    SelectObject(dc_, previous_);
    DeleteObject(font_);
  }
  if (dc_ != nullptr) DeleteDC(dc_);
}

float TextMeasurer::operator()(const std::wstring& text) const {
  if (font_ == nullptr) return 0.0f;
  SIZE extent{};
  GetTextExtentPoint32W(dc_, text.c_str(), static_cast<int>(text.size()), &extent);
  return static_cast<float>(extent.cx) / kOversample;
}

TextLine RenderText(const wchar_t* text, int font_pixels, uint32_t color, const TextStyle& style) {
  TextLine line;
  Image& label = line.image;
  HDC dc = CreateCompatibleDC(nullptr);
  if (dc == nullptr) return line;
  HGDIOBJ previous_font = nullptr;
  HFONT font = SelectFace(dc, font_pixels, style, &previous_font);
  if (font == nullptr) {
    DeleteDC(dc);
    return line;
  }
  TEXTMETRICW metrics{};
  GetTextMetricsW(dc, &metrics);
  line.baseline = static_cast<float>(metrics.tmAscent) / kOversample;
  // The capitals' height is read off the outline of an H, since the font's own cap height is often not filled in.
  line.cap_height = font_pixels * 0.7f;
  GLYPHMETRICS capital{};
  const MAT2 identity{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
  if (GetGlyphOutlineW(dc, L'H', GGO_METRICS, &capital, 0, nullptr, &identity) != GDI_ERROR && capital.gmptGlyphOrigin.y > 0) {
    line.cap_height = static_cast<float>(capital.gmptGlyphOrigin.y) / kOversample;
  }
  const int length = lstrlenW(text);
  SIZE extent{};
  GetTextExtentPoint32W(dc, text, length, &extent);
  // Italic letters lean past the pen's start and end.
  const int left = 1 + (style.italic ? (font_pixels + 7) / 8 : 0);
  const int right = 1 + (style.italic ? (font_pixels + 3) / 4 : 0);
  line.origin = static_cast<float>(left);
  line.advance = static_cast<float>(extent.cx) / kOversample;
  const int width = std::max<int>((extent.cx + kOversample - 1) / kOversample + left + right, 1);
  const int height = std::max<int>((extent.cy + kOversample - 1) / kOversample, 1);

  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width * kOversample;
  info.bmiHeader.biHeight = -height * kOversample;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void* bits = nullptr;
  HBITMAP dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (dib != nullptr) {
    HGDIOBJ previous_bitmap = SelectObject(dc, dib);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutW(dc, left * kOversample, 0, text, length);
    GdiFlush();

    label = Image::Allocate(width, height);
    if (label) {
      const auto* source = static_cast<const uint8_t*>(bits);
      const int source_stride = width * kOversample * 4;
      uint8_t* out = label.data();
      for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x, out += 4) {
          int sum = 0;
          for (int sy = 0; sy < kOversample; ++sy) {
            const uint8_t* row = source + static_cast<ptrdiff_t>(y * kOversample + sy) * source_stride + static_cast<ptrdiff_t>(x * kOversample) * 4;
            for (int sx = 0; sx < kOversample; ++sx) sum += row[sx * 4];
          }
          WriteCoverage(out, color, std::pow(sum / (255.0f * kOversample * kOversample), style.ink_power));
        }
      }
    }
    SelectObject(dc, previous_bitmap);
    DeleteObject(dib);
  }
  SelectObject(dc, previous_font);
  DeleteObject(font);
  DeleteDC(dc);
  return line;
}

namespace {

// Distance to a viewfinder bracket in the top-left corner: two arms on the line `line`, bent around `bend`,
// ending with round caps at `tip`.
float BracketDistance(float x, float y, float line, float bend, float tip) {
  const float corner = line + bend;
  const float end = std::max(tip, corner);
  float distance = std::min(SegmentDistance(x, y, line, end, line, corner), SegmentDistance(x, y, corner, line, end, line));
  if (x <= corner && y <= corner) distance = std::min(distance, std::fabs(std::hypot(x - corner, y - corner) - bend));
  return distance;
}

}  // namespace

float LogoInset(int size) { return std::max(std::round(16.0f * (static_cast<float>(size) / 256.0f)), 1.0f); }

Image RenderLogo(int size) {
  Image logo = Image::Allocate(size, size);
  if (!logo) return logo;

  // Drawn on a 256-unit grid. Below 128 pixels the edges that carry the shape are moved onto whole pixels.
  const float s = static_cast<float>(size);
  const float k = s / 256.0f;
  const bool fitted = size < 128;
  const float inset = LogoInset(size);
  const float tile_half = s * 0.5f - inset;
  const float tile_radius = 54.0f * k;
  const float stroke = fitted ? std::max(std::round(13.0f * k), 1.0f) : 13.0f * k;
  const float rim = std::max(2.0f * k, 1.0f);
  // The brackets' outer edges, and the screenshot's left and bottom edges with them.
  const float outer = fitted ? std::round(55.5f * k) : 55.5f * k;
  const float bottom = s - outer;
  const float line = outer + stroke * 0.5f;
  const float bend = std::max(16.0f * k, stroke * 0.5f);
  const float tip = (fitted ? std::round(outer + 51.5f * k) : outer + 51.5f * k) - stroke * 0.5f;
  const float card_right = fitted ? std::round(outer + 82.0f * k) : outer + 82.0f * k;
  const float card_top = fitted ? std::round(bottom - 71.5f * k) : bottom - 71.5f * k;
  const float card_radius = (bend + stroke * 0.5f) * 0.65f;

  const float tile[3] = {static_cast<float>(config::kLogoTile & 0xFF), static_cast<float>((config::kLogoTile >> 8) & 0xFF),
                         static_cast<float>((config::kLogoTile >> 16) & 0xFF)};
  const float ink[3] = {static_cast<float>(config::kLogoInk & 0xFF), static_cast<float>((config::kLogoInk >> 8) & 0xFF),
                        static_cast<float>((config::kLogoInk >> 16) & 0xFF)};
  uint8_t* out = logo.data();
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x, out += 4) {
      const float px = x + 0.5f;
      const float py = y + 0.5f;
      const float edge = RoundedBoxDistance(px, py, s * 0.5f, s * 0.5f, tile_half, tile_half, tile_radius);
      const float body = Coverage(edge);
      if (body <= 0.0f) {
        out[0] = out[1] = out[2] = out[3] = 0;
        continue;
      }
      const float bracket = std::min({BracketDistance(px, py, line, bend, tip), BracketDistance(s - px, py, line, bend, tip),
                                      BracketDistance(s - px, s - py, line, bend, tip)});
      const float card = RoundedBoxDistance(px, py, (outer + card_right) * 0.5f, (card_top + bottom) * 0.5f, (card_right - outer) * 0.5f,
                                            (bottom - card_top) * 0.5f, card_radius);
      const float ink_cover = std::max(Coverage(bracket - stroke * 0.5f), Coverage(card));
      const float rim_cover = Coverage(std::fabs(edge + rim * 0.5f) - rim * 0.5f) * config::kLogoRimAlpha;
      for (int c = 0; c < 3; ++c) {
        float face = tile[c] + (255.0f - tile[c]) * rim_cover;
        face += (ink[c] - face) * ink_cover;
        out[c] = ToByte(face * body);
      }
      out[3] = ToByte(body * 255.0f);
    }
  }
  return logo;
}

Image RenderRoundedOutline(int width, int height, float radius, float stroke, uint32_t color) {
  return RenderShape(width, height, color, [&](float px, float py) {
    return Outline(px, py, width * 0.5f, height * 0.5f, width * 0.5f, height * 0.5f, radius, stroke);
  });
}

Image RenderCloseGlyph(int size, float stroke, uint32_t color) {
  const float end = static_cast<float>(size) - stroke * 0.5f;
  const float start = stroke * 0.5f;
  return RenderShape(size, size, color, [&](float px, float py) {
    const float d = std::min(SegmentDistance(px, py, start, start, end, end), SegmentDistance(px, py, end, start, start, end));
    return Coverage(d - stroke * 0.5f);
  });
}

Image RenderBackGlyph(int size, float stroke, uint32_t color) {
  const float start = stroke * 0.5f;
  const float end = static_cast<float>(size) - stroke * 0.5f;
  const float middle = static_cast<float>(size) * 0.5f;
  const float head = middle - start;  // The head's strokes leave the tip at forty-five degrees.
  return RenderShape(size, size, color, [&](float px, float py) {
    const float d = std::min({SegmentDistance(px, py, start, middle, end, middle), SegmentDistance(px, py, start, middle, start + head, start),
                              SegmentDistance(px, py, start, middle, start + head, end)});
    return Coverage(d - stroke * 0.5f);
  });
}

Image RenderFade(int width, int height, uint32_t color) {
  Image fade = Image::Allocate(std::max(width, 1), std::max(height, 1));
  if (!fade) return fade;
  const float r = static_cast<float>((color >> 16) & 0xFF);
  const float g = static_cast<float>((color >> 8) & 0xFF);
  const float b = static_cast<float>(color & 0xFF);
  uint8_t* out = fade.data();
  for (int y = 0; y < fade.height(); ++y) {
    const float t = (static_cast<float>(y) + 0.5f) / static_cast<float>(fade.height());
    const float alpha = 1.0f - t * t * (3.0f - 2.0f * t);
    const uint8_t pixel[4] = {ToByte(b * alpha), ToByte(g * alpha), ToByte(r * alpha), ToByte(alpha * 255.0f)};
    for (int x = 0; x < fade.width(); ++x, out += 4) std::memcpy(out, pixel, 4);
  }
  return fade;
}

Image RenderSettingsIcon(SettingsIcon icon, int size, uint32_t color) {
  const float scale = size / 24.0f;
  const float half = 0.85f;  // Half a stroke, in grid units.
  return RenderIcon(size, scale, color, [&](float x, float y) {
    auto line = [&](float d) { return Coverage((d - half) * scale); };
    switch (icon) {
      case SettingsIcon::kGeneral: {
        const float rails = std::min({SegmentDistance(x, y, 3.5f, 8.0f, 12.0f, 8.0f), SegmentDistance(x, y, 18.0f, 8.0f, 20.5f, 8.0f),
                                      SegmentDistance(x, y, 3.5f, 16.0f, 6.0f, 16.0f), SegmentDistance(x, y, 12.0f, 16.0f, 20.5f, 16.0f)});
        const float knobs = std::min(std::fabs(std::hypot(x - 15.0f, y - 8.0f) - 2.75f), std::fabs(std::hypot(x - 9.0f, y - 16.0f) - 2.75f));
        return line(std::min(rails, knobs));
      }
      case SettingsIcon::kCapture: {
        const float brackets = std::min({BracketDistance(x, y, 3.5f, 2.5f, 8.5f), BracketDistance(24.0f - x, y, 3.5f, 2.5f, 8.5f),
                                         BracketDistance(x, 24.0f - y, 3.5f, 2.5f, 8.5f), BracketDistance(24.0f - x, 24.0f - y, 3.5f, 2.5f, 8.5f)});
        return std::max(line(brackets), Coverage((std::hypot(x - 12.0f, y - 12.0f) - 2.0f) * scale));
      }
      case SettingsIcon::kEditor: {
        // A pen leaning right, along its own axis from the tip: u runs up the pen, v across it.
        const float u = (x - 4.5f) * 0.70710678f - (y - 19.5f) * 0.70710678f;
        const float v = (x - 4.5f) * 0.70710678f + (y - 19.5f) * 0.70710678f;
        const float body = std::fabs(RoundedBoxDistance(u, v, 12.4f, 0.0f, 6.7f, 2.6f, 1.2f));
        const float tip = std::min(SegmentDistance(u, v, 0.0f, 0.0f, 5.7f, 2.6f), SegmentDistance(u, v, 0.0f, 0.0f, 5.7f, -2.6f));
        const float band = SegmentDistance(u, v, 15.6f, -2.6f, 15.6f, 2.6f);
        return line(std::min({body, tip, band}));
      }
      case SettingsIcon::kHotkeys: {
        const float body = std::fabs(RoundedBoxDistance(x, y, 12.0f, 12.0f, 9.0f, 6.25f, 2.0f));
        float keys = 1e9f;
        for (const float kx : {7.5f, 10.5f, 13.5f, 16.5f}) keys = std::min(keys, std::hypot(x - kx, y - 9.0f));
        for (const float kx : {9.0f, 12.0f, 15.0f}) keys = std::min(keys, std::hypot(x - kx, y - 12.0f));
        const float bar = SegmentDistance(x, y, 9.0f, 15.0f, 15.0f, 15.0f);
        return std::max({line(body), line(bar), Coverage((keys - 0.95f) * scale)});
      }
      case SettingsIcon::kExtensions: {
        // Three tiles, and a fourth turned on its corner as it comes to join them.
        float tiles = 1e9f;
        for (const auto& [cx, cy] : {std::pair{7.0f, 17.0f}, std::pair{17.0f, 17.0f}, std::pair{7.0f, 7.0f}}) {
          tiles = std::min(tiles, std::fabs(RoundedBoxDistance(x, y, cx, cy, 3.6f, 3.6f, 1.3f)));
        }
        const float u = (x - 17.0f) * 0.70710678f - (y - 7.0f) * 0.70710678f;
        const float v = (x - 17.0f) * 0.70710678f + (y - 7.0f) * 0.70710678f;
        return line(std::min(tiles, std::fabs(RoundedBoxDistance(u, v, 0.0f, 0.0f, 3.4f, 3.4f, 1.3f))));
      }
      case SettingsIcon::kGrip: {
        float dots = 1e9f;
        for (const float gx : {9.5f, 14.5f}) {
          for (const float gy : {7.0f, 12.0f, 17.0f}) dots = std::min(dots, std::hypot(x - gx, y - gy));
        }
        return Coverage((dots - 1.5f) * scale);
      }
    }
    return 0.0f;
  });
}

RECT InkBounds(const Image& image) {
  RECT ink{image.width(), image.height(), 0, 0};
  const uint8_t* alpha = image.data() + 3;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x, alpha += 4) {
      if (*alpha < 128) continue;
      ink.left = std::min<LONG>(ink.left, x);
      ink.top = std::min<LONG>(ink.top, y);
      ink.right = std::max<LONG>(ink.right, x + 1);
      ink.bottom = std::max<LONG>(ink.bottom, y + 1);
    }
  }
  return ink;
}

}  // namespace sstk
