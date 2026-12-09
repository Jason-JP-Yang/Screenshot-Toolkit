#include "sstk/editor/light.h"

#include "sstk/config/animation.h"
#include "sstk/config/colors.h"
#include "sstk/config/layout.h"

#include "shaders/FullscreenVertex.h"
#include "shaders/LightPixel.h"
#include "shaders/ParticlePixel.h"
#include "shaders/ParticleVertex.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sstk {

namespace {

constexpr int kLargestTexture = 16384;

bool Empty(const RECT& rect) { return rect.right <= rect.left || rect.bottom <= rect.top; }

// To a 16-bit float, rounded to nearest, flushing what is too small for it to zero and clamping what is too large.
uint16_t Half(float value) {
  uint32_t bits = 0;
  std::memcpy(&bits, &value, 4);
  const uint32_t sign = (bits >> 16) & 0x8000u;
  const int exponent = static_cast<int>((bits >> 23) & 0xFF) - 127 + 15;
  const uint32_t mantissa = bits & 0x7FFFFFu;
  if (exponent <= 0) return static_cast<uint16_t>(sign);
  if (exponent >= 31) return static_cast<uint16_t>(sign | 0x7BFFu);
  uint32_t half = sign | static_cast<uint32_t>(exponent) << 10 | mantissa >> 13;
  if ((mantissa & 0x1000u) != 0 && (half & 0x7FFFu) < 0x7BFFu) ++half;
  return static_cast<uint16_t>(half);
}

void Color(uint32_t rgb, float out[4]) {
  out[0] = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
  out[1] = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f;
  out[2] = static_cast<float>(rgb & 0xFF) / 255.0f;
  out[3] = 1.0f;
}

void Set(float out[4], float x, float y, float z, float w) {
  out[0] = x;
  out[1] = y;
  out[2] = z;
  out[3] = w;
}

// The next level down of a picture of BGRA pixels, each the mean of the two by two above it.
std::vector<uint32_t> HalveLevel(const std::vector<uint32_t>& above, int width, int height, int out_width, int out_height) {
  std::vector<uint32_t> out(static_cast<size_t>(out_width) * out_height);
  for (int y = 0; y < out_height; ++y) {
    const int y0 = std::min(y * 2, height - 1);
    const int y1 = std::min(y * 2 + 1, height - 1);
    for (int x = 0; x < out_width; ++x) {
      const int x0 = std::min(x * 2, width - 1);
      const int x1 = std::min(x * 2 + 1, width - 1);
      const uint32_t p[4] = {above[static_cast<size_t>(y0) * width + x0], above[static_cast<size_t>(y0) * width + x1],
                             above[static_cast<size_t>(y1) * width + x0], above[static_cast<size_t>(y1) * width + x1]};
      uint32_t mixed = 0;
      for (int channel = 0; channel < 32; channel += 8) {
        uint32_t sum = 2;
        for (const uint32_t pixel : p) sum += (pixel >> channel) & 0xFF;
        mixed |= (sum / 4) << channel;
      }
      out[static_cast<size_t>(y) * out_width + x] = mixed;
    }
  }
  return out;
}

}  // namespace

// As light.hlsl's Frame.
struct AiEraserLight::Constants {
  float layer_place[4];
  float layer_size[4];
  float field_place[4];
  float field_size[4];
  float clock[4];
  float look[4];
  float timing[4];
  float motion[4];
  float sizes[4];
  float motes[4];
  float mote_sizes[4];
  float erased_place[4];
  float points[4];
  float backdrop_place[4];
  float levels[4];
  float palette[4][4];
};

AiEraserLight::AiEraserLight(Compositor& compositor) : compositor_(compositor) {
  visual_ = compositor_.CreateVisual();
  outside_ = compositor_.CreateVisual();
  outside_effect_ = compositor_.CreateEffectGroup();
  outside_effect_->SetOpacity(config::kAiEraserOutsideAlpha);
  outside_->SetEffect(outside_effect_.Get());
  builder_ = std::thread([this] {
    Build();
    done_.store(true, std::memory_order_release);
  });
}

AiEraserLight::~AiEraserLight() {
  StopBackdrop();
  if (builder_.joinable()) builder_.join();
  if (visual_) visual_->SetContent(nullptr);
  if (outside_) outside_->SetContent(nullptr);
}

bool AiEraserLight::Ready() {
  if (!done_.load(std::memory_order_acquire)) return false;
  if (builder_.joinable()) builder_.join();
  return built_ && !lost_;
}

bool AiEraserLight::Building() const { return !done_.load(std::memory_order_acquire); }

// The graphics card the screen is drawn on, or the processor where there is none.
void AiEraserLight::Build() {
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &device_, nullptr, &context_);
  if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &device_, nullptr, &context_);
  if (FAILED(hr)) {
    Trace("light: no device (%08lx)", hr);
    return;
  }
  ComPtr<IDXGIDevice> dxgi;
  ComPtr<IDXGIAdapter> adapter;
  if (FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory_)))) return;
  if (FAILED(device_->CreateVertexShader(kFullscreenVertex, sizeof(kFullscreenVertex), nullptr, &fullscreen_)) ||
      FAILED(device_->CreatePixelShader(kLightPixel, sizeof(kLightPixel), nullptr, &light_)) ||
      FAILED(device_->CreateVertexShader(kParticleVertex, sizeof(kParticleVertex), nullptr, &particle_vertex_)) ||
      FAILED(device_->CreatePixelShader(kParticlePixel, sizeof(kParticlePixel), nullptr, &particle_pixel_))) {
    Trace("light: the shaders did not load");
    return;
  }
  const D3D11_INPUT_ELEMENT_DESC elements[] = {
      {"ORIGIN", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
      {"SEED", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 8, D3D11_INPUT_PER_INSTANCE_DATA, 1},
  };
  if (FAILED(device_->CreateInputLayout(elements, 2, kParticleVertex, sizeof(kParticleVertex), &particle_layout_))) return;

  D3D11_BUFFER_DESC buffer{};
  buffer.ByteWidth = sizeof(Constants);
  buffer.Usage = D3D11_USAGE_DYNAMIC;
  buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
  if (FAILED(device_->CreateBuffer(&buffer, nullptr, &constants_))) return;
  D3D11_SAMPLER_DESC sampler{};
  sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.MaxLOD = D3D11_FLOAT32_MAX;
  if (FAILED(device_->CreateSamplerState(&sampler, &sampler_))) return;
  D3D11_RASTERIZER_DESC raster{};
  raster.FillMode = D3D11_FILL_SOLID;
  raster.CullMode = D3D11_CULL_NONE;
  raster.DepthClipEnable = TRUE;
  raster.ScissorEnable = TRUE;
  if (FAILED(device_->CreateRasterizerState(&raster, &clipped_))) return;
  raster.ScissorEnable = FALSE;
  if (FAILED(device_->CreateRasterizerState(&raster, &unclipped_))) return;
  // Particles are laid over what is drawn, premultiplied, so that they show over a light picture as well as a dark one.
  D3D11_BLEND_DESC blend{};
  blend.RenderTarget[0].BlendEnable = TRUE;
  blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
  blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
  blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  if (FAILED(device_->CreateBlendState(&blend, &over_))) return;
  const D3D11_QUERY_DESC query{D3D11_QUERY_EVENT, 0};
  if (FAILED(device_->CreateQuery(&query, &done_query_))) return;
  built_ = true;
}

void AiEraserLight::Upload(MaskField& field) {
  if (!Ready()) return;
  RECT changes = field.TakeChanges();
  if (field.width() != field_width_ || field.height() != field_height_ || !distances_) {
    distances_.Reset();
    births_.Reset();
    distances_view_.Reset();
    births_view_.Reset();
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = static_cast<UINT>(field.width());
    texture.Height = static_cast<UINT>(field.height());
    texture.MipLevels = 1;
    texture.ArraySize = 1;
    texture.Format = DXGI_FORMAT_R16_FLOAT;
    texture.SampleDesc.Count = 1;
    texture.Usage = D3D11_USAGE_DEFAULT;
    texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device_->CreateTexture2D(&texture, nullptr, &distances_))) return;
    texture.Format = DXGI_FORMAT_R32_FLOAT;
    if (FAILED(device_->CreateTexture2D(&texture, nullptr, &births_))) return;
    if (FAILED(device_->CreateShaderResourceView(distances_.Get(), nullptr, &distances_view_)) ||
        FAILED(device_->CreateShaderResourceView(births_.Get(), nullptr, &births_view_))) {
      return;
    }
    field_width_ = field.width();
    field_height_ = field.height();
    changes = RECT{0, 0, field_width_, field_height_};
  }
  field_area_ = field.area();
  field_k_ = field.k();
  field_reach_ = field.reach();
  deepest_ = field.deepest();
  if (Empty(changes)) return;
  const int width = changes.right - changes.left;
  const int height = changes.bottom - changes.top;
  halves_.resize(static_cast<size_t>(width) * height);
  const std::vector<float>& distances = field.distances();
  for (int y = 0; y < height; ++y) {
    const float* row = distances.data() + static_cast<size_t>(changes.top + y) * field_width_ + changes.left;
    uint16_t* out = halves_.data() + static_cast<size_t>(y) * width;
    for (int x = 0; x < width; ++x) out[x] = Half(row[x]);
  }
  const D3D11_BOX box{static_cast<UINT>(changes.left), static_cast<UINT>(changes.top), 0, static_cast<UINT>(changes.right), static_cast<UINT>(changes.bottom), 1};
  context_->UpdateSubresource(distances_.Get(), 0, &box, halves_.data(), static_cast<UINT>(width) * 2, 0);
  context_->UpdateSubresource(births_.Get(), 0, &box, field.births().data() + static_cast<size_t>(changes.top) * field_width_ + changes.left,
                              static_cast<UINT>(field_width_) * 4, 0);
}

void AiEraserLight::SetBackdrop(std::shared_ptr<const Image> pixels, POINT origin, const RECT& area) {
  if (!Ready() || !pixels || !*pixels || Empty(area)) return;
  StopBackdrop();
  const uint64_t ticket = backdrop_ticket_.load();
  backdrop_thread_ = std::thread([this, pixels = std::move(pixels), origin, area, ticket] { Shrink(pixels, origin, area, ticket); });
}

void AiEraserLight::StopBackdrop() {
  backdrop_ticket_.fetch_add(1);
  if (backdrop_thread_.joinable()) backdrop_thread_.join();
}

// Each texel the mean of the pixels it covers, with every level below it, as few as keep it within its budget.
void AiEraserLight::Shrink(std::shared_ptr<const Image> pixels, POINT origin, RECT area, uint64_t ticket) {
  const Image& image = *pixels;
  area.left = std::max(area.left, origin.x);
  area.top = std::max(area.top, origin.y);
  area.right = std::min(area.right, origin.x + image.width());
  area.bottom = std::min(area.bottom, origin.y + image.height());
  if (Empty(area)) return;
  const int area_width = area.right - area.left;
  const int area_height = area.bottom - area.top;
  int texel = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(area_width) * area_height / config::kBackdropBudget))));
  while ((area_width + texel - 1) / texel > kLargestTexture || (area_height + texel - 1) / texel > kLargestTexture) ++texel;
  const int width = (area_width + texel - 1) / texel;
  const int height = (area_height + texel - 1) / texel;
  std::vector<std::vector<uint32_t>> levels;
  levels.emplace_back(static_cast<size_t>(width) * height);
  for (int y = 0; y < height; ++y) {
    if (backdrop_ticket_.load(std::memory_order_relaxed) != ticket) return;
    const int top = area.top - origin.y + y * texel;
    const int bottom = std::min(top + texel, static_cast<int>(area.bottom - origin.y));
    for (int x = 0; x < width; ++x) {
      const int left = area.left - origin.x + x * texel;
      const int right = std::min(left + texel, static_cast<int>(area.right - origin.x));
      uint32_t sum[3] = {0, 0, 0};
      for (int row = top; row < bottom; ++row) {
        const uint8_t* pixel = image.data() + static_cast<ptrdiff_t>(row) * image.stride() + static_cast<ptrdiff_t>(left) * 4;
        for (int column = left; column < right; ++column, pixel += 4) {
          sum[0] += pixel[0];
          sum[1] += pixel[1];
          sum[2] += pixel[2];
        }
      }
      const uint32_t count = static_cast<uint32_t>((bottom - top) * (right - left));
      const uint32_t half = count / 2;
      levels[0][static_cast<size_t>(y) * width + x] =
          0xFF000000u | ((sum[2] + half) / count) << 16 | ((sum[1] + half) / count) << 8 | ((sum[0] + half) / count);
    }
  }
  int level_width = width;
  int level_height = height;
  while (level_width > 1 || level_height > 1) {
    if (backdrop_ticket_.load(std::memory_order_relaxed) != ticket) return;
    const int next_width = std::max(level_width / 2, 1);
    const int next_height = std::max(level_height / 2, 1);
    std::vector<uint32_t> next = HalveLevel(levels.back(), level_width, level_height, next_width, next_height);
    levels.push_back(std::move(next));
    level_width = next_width;
    level_height = next_height;
  }
  std::vector<D3D11_SUBRESOURCE_DATA> data;
  for (size_t i = 0; i < levels.size(); ++i) {
    data.push_back(D3D11_SUBRESOURCE_DATA{levels[i].data(), static_cast<UINT>(std::max(width >> i, 1)) * 4, 0});
  }
  D3D11_TEXTURE2D_DESC texture{};
  texture.Width = static_cast<UINT>(width);
  texture.Height = static_cast<UINT>(height);
  texture.MipLevels = static_cast<UINT>(levels.size());
  texture.ArraySize = 1;
  texture.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  texture.SampleDesc.Count = 1;
  texture.Usage = D3D11_USAGE_IMMUTABLE;
  texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  ComPtr<ID3D11Texture2D> made;
  Backdrop backdrop;
  if (FAILED(device_->CreateTexture2D(&texture, data.data(), &made)) || FAILED(device_->CreateShaderResourceView(made.Get(), nullptr, &backdrop.view))) return;
  backdrop.area = RECT{area.left, area.top, area.left + width * texel, area.top + height * texel};
  backdrop.texel = static_cast<float>(texel);
  backdrop.levels = static_cast<int>(levels.size());
  std::lock_guard lock(backdrop_mutex_);
  if (backdrop_ticket_.load() != ticket) return;
  backdrop_made_ = std::move(backdrop);
  backdrop_waiting_ = true;
}

void AiEraserLight::Place(const RECT& plane, float k, PointF origin) {
  placing_ = true;
  pending_ = Layer{};
  pending_.plane = plane;
  pending_.origin = origin;
  pending_.k = k;
}

void AiEraserLight::BeginReveal(const Image& erased, const RECT& plane, float reach, const std::vector<LightParticle>& particles) {
  EndReveal();
  if (!Ready() || !erased) return;
  // With every level below it, for a view that shrinks it.
  D3D11_TEXTURE2D_DESC texture{};
  texture.Width = static_cast<UINT>(erased.width());
  texture.Height = static_cast<UINT>(erased.height());
  texture.MipLevels = 0;
  texture.ArraySize = 1;
  texture.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  texture.SampleDesc.Count = 1;
  texture.Usage = D3D11_USAGE_DEFAULT;
  texture.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
  texture.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
  if (FAILED(device_->CreateTexture2D(&texture, nullptr, &erased_)) || FAILED(device_->CreateShaderResourceView(erased_.Get(), nullptr, &erased_view_))) {
    EndReveal();
    return;
  }
  context_->UpdateSubresource(erased_.Get(), 0, nullptr, erased.data(), static_cast<UINT>(erased.stride()), 0);
  context_->GenerateMips(erased_view_.Get());
  erased_->GetDesc(&texture);
  erased_levels_ = static_cast<int>(texture.MipLevels);
  erased_plane_ = plane;
  reach_ = reach;
  if (particles.empty()) return;
  D3D11_BUFFER_DESC buffer{};
  buffer.ByteWidth = static_cast<UINT>(particles.size() * sizeof(LightParticle));
  buffer.Usage = D3D11_USAGE_IMMUTABLE;
  buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
  const D3D11_SUBRESOURCE_DATA data{particles.data(), 0, 0};
  if (SUCCEEDED(device_->CreateBuffer(&buffer, &data, &particles_))) particle_count_ = static_cast<UINT>(particles.size());
}

void AiEraserLight::EndReveal() {
  erased_.Reset();
  erased_view_.Reset();
  erased_levels_ = 1;
  particles_.Reset();
  particle_count_ = 0;
  reach_ = 0.0f;
}

bool AiEraserLight::MakeLayer(Layer& layer) {
  layer.width = std::clamp(static_cast<int>(std::ceil((static_cast<float>(layer.plane.right) - layer.origin.x) * layer.k)), 1, kLargestTexture);
  layer.height = std::clamp(static_cast<int>(std::ceil((static_cast<float>(layer.plane.bottom) - layer.origin.y) * layer.k)), 1, kLargestTexture);
  DXGI_SWAP_CHAIN_DESC1 description{};
  description.Width = static_cast<UINT>(layer.width);
  description.Height = static_cast<UINT>(layer.height);
  description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  description.SampleDesc.Count = 1;
  description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  description.BufferCount = 2;
  description.Scaling = DXGI_SCALING_STRETCH;
  description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  description.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
  return SUCCEEDED(factory_->CreateSwapChainForComposition(device_.Get(), &description, nullptr, &layer.chain));
}

bool AiEraserLight::Finished() {
  if (!done_query_) return true;
  context_->End(done_query_.Get());
  const double until = NowSeconds() + 0.03;
  for (;;) {
    BOOL finished = FALSE;
    const HRESULT hr = context_->GetData(done_query_.Get(), &finished, sizeof(finished), 0);
    if (hr == S_OK && finished) return true;
    if (FAILED(hr) || NowSeconds() > until) return false;
    SwitchToThread();
  }
}

bool AiEraserLight::Draw(const LightFrame& frame) {
  if (!Ready()) return false;
  {
    std::lock_guard lock(backdrop_mutex_);
    if (backdrop_waiting_) {
      backdrop_ = std::move(backdrop_made_);
      backdrop_made_ = Backdrop{};
      backdrop_waiting_ = false;
    }
  }
  if (placing_) {
    placing_ = false;
    incoming_ = pending_;
    if (!MakeLayer(incoming_)) {
      lost_ = true;
      return false;
    }
  }
  // A layer placed anew is drawn and shown in its swap chain, and goes into the visuals only once the card has
  // finished that frame; until then the shown one goes on being drawn as well.
  if (incoming_.chain) {
    if (!Render(incoming_, frame)) return false;
    if (Finished() || !shown_.chain) {
      shown_ = incoming_;
      incoming_ = Layer{};
      const D2D_MATRIX_3X2_F place{1.0f / shown_.k, 0.0f, 0.0f, 1.0f / shown_.k, shown_.origin.x, shown_.origin.y};
      for (IDCompositionVisual* visual : {visual_.Get(), outside_.Get()}) {
        visual->SetContent(shown_.chain.Get());
        visual->SetTransform(place);
      }
      return true;
    }
  }
  return !shown_.chain || Render(shown_, frame);
}

bool AiEraserLight::Render(Layer& layer, const LightFrame& frame) {
  if (!layer.target) {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(layer.chain->GetBuffer(0, IID_PPV_ARGS(&back))) || FAILED(device_->CreateRenderTargetView(back.Get(), nullptr, &layer.target))) {
      lost_ = true;
      return false;
    }
  }
  Constants c{};
  static_assert(sizeof(Constants) % 16 == 0);
  Set(c.layer_place, layer.origin.x, layer.origin.y, layer.k, frame.screen_k);
  Set(c.layer_size, static_cast<float>(layer.width), static_cast<float>(layer.height), frame.scale, 0.0f);
  Set(c.field_place, static_cast<float>(field_area_.left), static_cast<float>(field_area_.top), field_k_, deepest_);
  Set(c.field_size, static_cast<float>(std::max(field_width_, 1)), static_cast<float>(std::max(field_height_, 1)), field_reach_, reach_);
  Set(c.clock, frame.time, frame.charge, frame.work, frame.reveal);
  Set(c.look, frame.fade, config::kLightFlare, config::kParticleLife, 0.0f);
  Set(c.timing, config::kRevealTime, frame.shown, 0.0f, 0.0f);
  Set(c.motion, frame.sheen, frame.spin, config::kLightGrain, backdrop_.view ? 1.0f : 0.0f);
  Set(c.sizes, config::kLightEdge, config::kLightBloomNear, config::kLightBloomFar, config::kLightInner);
  Set(c.motes, config::kLightDustCell, config::kLightMoteCell, config::kLightSparkCell, frame.drift);
  Set(c.mote_sizes, config::kLightDustSize, config::kLightMoteSize, config::kLightSparkSize, 0.0f);
  const float erased_width = static_cast<float>(std::max(erased_plane_.right - erased_plane_.left, 1L));
  const float erased_height = static_cast<float>(std::max(erased_plane_.bottom - erased_plane_.top, 1L));
  Set(c.erased_place, static_cast<float>(erased_plane_.left), static_cast<float>(erased_plane_.top), 1.0f / erased_width, 1.0f / erased_height);
  Set(c.points, frame.middle.x, frame.middle.y, frame.up.x, frame.up.y);
  const RECT& under = backdrop_.area;
  Set(c.backdrop_place, static_cast<float>(under.left), static_cast<float>(under.top), 1.0f / static_cast<float>(std::max(under.right - under.left, 1L)),
      1.0f / static_cast<float>(std::max(under.bottom - under.top, 1L)));
  Set(c.levels, backdrop_.texel, static_cast<float>(backdrop_.levels - 1), static_cast<float>(erased_levels_ - 1), 0.0f);
  Color(config::kAiEraserCyan, c.palette[0]);
  Color(config::kAiEraserBlue, c.palette[1]);
  Color(config::kAiEraserIndigo, c.palette[2]);
  Color(config::kAiEraserViolet, c.palette[3]);
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(context_->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
    lost_ = true;
    return false;
  }
  std::memcpy(mapped.pData, &c, sizeof(c));
  context_->Unmap(constants_.Get(), 0);

  const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  context_->ClearRenderTargetView(layer.target.Get(), clear);
  context_->OMSetRenderTargets(1, layer.target.GetAddressOf(), nullptr);
  const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(layer.width), static_cast<float>(layer.height), 0.0f, 1.0f};
  context_->RSSetViewports(1, &viewport);
  const auto to_layer = [&](LONG value, float origin, int limit, bool up) {
    const float at = (static_cast<float>(value) - origin) * layer.k;
    return std::clamp(static_cast<LONG>(up ? std::ceil(at) : std::floor(at)), 0L, static_cast<LONG>(limit));
  };
  const D3D11_RECT scissor{to_layer(frame.lit.left, layer.origin.x, layer.width, false), to_layer(frame.lit.top, layer.origin.y, layer.height, false),
                           to_layer(frame.lit.right, layer.origin.x, layer.width, true), to_layer(frame.lit.bottom, layer.origin.y, layer.height, true)};
  if (distances_view_) {
    ID3D11ShaderResourceView* views[] = {distances_view_.Get(), births_view_.Get(), erased_view_.Get(), backdrop_.view.Get()};
    ID3D11Buffer* buffers[] = {constants_.Get()};
    ID3D11SamplerState* samplers[] = {sampler_.Get()};
    if (scissor.right > scissor.left && scissor.bottom > scissor.top) {
      context_->RSSetState(clipped_.Get());
      context_->RSSetScissorRects(1, &scissor);
      context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
      context_->IASetInputLayout(nullptr);
      context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
      context_->VSSetShader(fullscreen_.Get(), nullptr, 0);
      context_->PSSetShader(light_.Get(), nullptr, 0);
      context_->PSSetConstantBuffers(0, 1, buffers);
      context_->PSSetShaderResources(0, 4, views);
      context_->PSSetSamplers(0, 1, samplers);
      context_->Draw(3, 0);
    }
    if (frame.reveal >= 0.0f && particle_count_ > 0) {
      const UINT stride = sizeof(LightParticle);
      const UINT offset = 0;
      context_->RSSetState(unclipped_.Get());
      context_->OMSetBlendState(over_.Get(), nullptr, 0xFFFFFFFFu);
      context_->IASetInputLayout(particle_layout_.Get());
      context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
      context_->IASetVertexBuffers(0, 1, particles_.GetAddressOf(), &stride, &offset);
      context_->VSSetShader(particle_vertex_.Get(), nullptr, 0);
      context_->VSSetConstantBuffers(0, 1, buffers);
      context_->VSSetShaderResources(0, 4, views);
      context_->VSSetSamplers(0, 1, samplers);
      context_->PSSetShader(particle_pixel_.Get(), nullptr, 0);
      context_->PSSetConstantBuffers(0, 1, buffers);
      context_->PSSetShaderResources(0, 4, views);
      context_->DrawInstanced(4, particle_count_, 0, 0);
    }
  }
  const HRESULT hr = layer.chain->Present(0, 0);
  if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
    lost_ = true;
    return false;
  }
  return true;
}

void AiEraserLight::Hide() {
  if (!placing_ && (incoming_.chain || shown_.chain)) {
    const Layer& last = incoming_.chain ? incoming_ : shown_;
    placing_ = true;
    pending_ = Layer{};
    pending_.plane = last.plane;
    pending_.origin = last.origin;
    pending_.k = last.k;
  }
  visual_->SetContent(nullptr);
  outside_->SetContent(nullptr);
  shown_ = Layer{};
  incoming_ = Layer{};
}

}  // namespace sstk
