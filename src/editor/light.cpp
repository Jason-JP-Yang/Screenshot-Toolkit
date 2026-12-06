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

}  // namespace

// As light.hlsl's Frame.
struct AiLight::Constants {
  float layer_place[4];
  float layer_size[4];
  float field_place[4];
  float field_size[4];
  float clock[4];
  float look[4];
  float sweep[4];
  float sizes[4];
  float glints[4];
  float old_place[4];
  float middle[4];
  float palette[4][4];
};

AiLight::AiLight(Compositor& compositor) : compositor_(compositor) {
  visual_ = compositor_.CreateVisual();
  builder_ = std::thread([this] { Build(); });
}

AiLight::~AiLight() {
  if (builder_.joinable()) builder_.join();
  if (visual_) visual_->SetContent(nullptr);
}

bool AiLight::Ready() {
  if (builder_.joinable()) builder_.join();
  return built_ && !lost_;
}

// The graphics card the screen is drawn on, or the processor where there is none.
void AiLight::Build() {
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
  D3D11_BLEND_DESC blend{};
  blend.RenderTarget[0].BlendEnable = TRUE;
  blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
  blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
  blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  if (FAILED(device_->CreateBlendState(&blend, &additive_))) return;
  built_ = true;
}

void AiLight::Upload(MaskField& field) {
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

void AiLight::Place(const RECT& plane, float k) {
  pending_ = true;
  pending_plane_ = plane;
  pending_k_ = k;
}

void AiLight::BeginReveal(const Image& old, const RECT& plane, PointF middle, float reach, const std::vector<LightParticle>& particles) {
  EndReveal();
  if (!Ready() || !old) return;
  D3D11_TEXTURE2D_DESC texture{};
  texture.Width = static_cast<UINT>(old.width());
  texture.Height = static_cast<UINT>(old.height());
  texture.MipLevels = 1;
  texture.ArraySize = 1;
  texture.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  texture.SampleDesc.Count = 1;
  texture.Usage = D3D11_USAGE_IMMUTABLE;
  texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA pixels{old.data(), static_cast<UINT>(old.stride()), 0};
  if (FAILED(device_->CreateTexture2D(&texture, &pixels, &old_)) || FAILED(device_->CreateShaderResourceView(old_.Get(), nullptr, &old_view_))) {
    EndReveal();
    return;
  }
  old_plane_ = plane;
  middle_ = middle;
  reach_ = reach;
  if (particles.empty()) return;
  D3D11_BUFFER_DESC buffer{};
  buffer.ByteWidth = static_cast<UINT>(particles.size() * sizeof(LightParticle));
  buffer.Usage = D3D11_USAGE_IMMUTABLE;
  buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
  const D3D11_SUBRESOURCE_DATA data{particles.data(), 0, 0};
  if (SUCCEEDED(device_->CreateBuffer(&buffer, &data, &particles_))) particle_count_ = static_cast<UINT>(particles.size());
}

void AiLight::EndReveal() {
  old_.Reset();
  old_view_.Reset();
  particles_.Reset();
  particle_count_ = 0;
  reach_ = 0.0f;
}

bool AiLight::MakeChain(int width, int height, ComPtr<IDXGISwapChain1>& chain) {
  DXGI_SWAP_CHAIN_DESC1 description{};
  description.Width = static_cast<UINT>(width);
  description.Height = static_cast<UINT>(height);
  description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  description.SampleDesc.Count = 1;
  description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  description.BufferCount = 2;
  description.Scaling = DXGI_SCALING_STRETCH;
  description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  description.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
  return SUCCEEDED(factory_->CreateSwapChainForComposition(device_.Get(), &description, nullptr, &chain));
}

bool AiLight::Draw(const LightFrame& frame) {
  if (!Ready()) return false;
  // A new place gets a swap chain of its own, which takes the old one's place in the visual only once it shows a
  // frame, so that the light never shows unplaced or empty.
  bool placed = false;
  if (pending_) {
    pending_ = false;
    const int width = std::clamp(static_cast<int>(std::ceil(static_cast<float>(pending_plane_.right - pending_plane_.left) * pending_k_)), 1, 16384);
    const int height = std::clamp(static_cast<int>(std::ceil(static_cast<float>(pending_plane_.bottom - pending_plane_.top) * pending_k_)), 1, 16384);
    ComPtr<IDXGISwapChain1> chain;
    if (!MakeChain(width, height, chain)) {
      lost_ = true;
      return false;
    }
    target_.Reset();
    chain_ = chain;
    plane_ = pending_plane_;
    k_ = pending_k_;
    width_ = width;
    height_ = height;
    placed = true;
  }
  if (!chain_) return true;
  if (!target_) {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(chain_->GetBuffer(0, IID_PPV_ARGS(&back))) || FAILED(device_->CreateRenderTargetView(back.Get(), nullptr, &target_))) {
      lost_ = true;
      return false;
    }
  }

  Constants c{};
  static_assert(sizeof(Constants) % 16 == 0);
  Set(c.layer_place, static_cast<float>(plane_.left), static_cast<float>(plane_.top), k_, frame.screen_k);
  Set(c.layer_size, static_cast<float>(width_), static_cast<float>(height_), frame.scale, 0.0f);
  Set(c.field_place, static_cast<float>(field_area_.left), static_cast<float>(field_area_.top), field_k_, deepest_);
  Set(c.field_size, static_cast<float>(std::max(field_width_, 1)), static_cast<float>(std::max(field_height_, 1)), field_reach_, reach_);
  Set(c.clock, frame.time, frame.charge, frame.work, frame.reveal);
  Set(c.look, frame.fade, config::kRevealTime, config::kLightFlare, config::kParticleLife);
  Set(c.sweep, config::kLightSweep, config::kLightWorkSweep, config::kLightGrain, 0.0f);
  Set(c.sizes, config::kLightEdge, config::kLightBloomNear, config::kLightBloomFar, config::kLightInner);
  Set(c.glints, config::kLightGlintCell, config::kLightGlintSize, 0.0f, 0.0f);
  const float old_width = static_cast<float>(std::max(old_plane_.right - old_plane_.left, 1L));
  const float old_height = static_cast<float>(std::max(old_plane_.bottom - old_plane_.top, 1L));
  Set(c.old_place, static_cast<float>(old_plane_.left), static_cast<float>(old_plane_.top), 1.0f / old_width, 1.0f / old_height);
  Set(c.middle, middle_.x, middle_.y, 0.0f, 0.0f);
  Color(config::kAiCyan, c.palette[0]);
  Color(config::kAiBlue, c.palette[1]);
  Color(config::kAiIndigo, c.palette[2]);
  Color(config::kAiViolet, c.palette[3]);
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(context_->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
    lost_ = true;
    return false;
  }
  std::memcpy(mapped.pData, &c, sizeof(c));
  context_->Unmap(constants_.Get(), 0);

  const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  context_->ClearRenderTargetView(target_.Get(), clear);
  context_->OMSetRenderTargets(1, target_.GetAddressOf(), nullptr);
  const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_), 0.0f, 1.0f};
  context_->RSSetViewports(1, &viewport);
  const auto to_layer = [&](LONG value, LONG origin, int limit) {
    return std::clamp(static_cast<LONG>(std::floor(static_cast<float>(value - origin) * k_)), 0L, static_cast<LONG>(limit));
  };
  const D3D11_RECT scissor{to_layer(frame.lit.left, plane_.left, width_), to_layer(frame.lit.top, plane_.top, height_),
                           std::clamp(static_cast<LONG>(std::ceil(static_cast<float>(frame.lit.right - plane_.left) * k_)), 0L, static_cast<LONG>(width_)),
                           std::clamp(static_cast<LONG>(std::ceil(static_cast<float>(frame.lit.bottom - plane_.top) * k_)), 0L, static_cast<LONG>(height_))};
  if (distances_view_ && scissor.right > scissor.left && scissor.bottom > scissor.top) {
    ID3D11ShaderResourceView* views[] = {distances_view_.Get(), births_view_.Get(), old_view_.Get()};
    ID3D11Buffer* buffers[] = {constants_.Get()};
    ID3D11SamplerState* samplers[] = {sampler_.Get()};
    context_->RSSetState(clipped_.Get());
    context_->RSSetScissorRects(1, &scissor);
    context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(fullscreen_.Get(), nullptr, 0);
    context_->PSSetShader(light_.Get(), nullptr, 0);
    context_->PSSetConstantBuffers(0, 1, buffers);
    context_->PSSetShaderResources(0, 3, views);
    context_->PSSetSamplers(0, 1, samplers);
    context_->Draw(3, 0);
    if (frame.reveal >= 0.0f && particle_count_ > 0) {
      const UINT stride = sizeof(LightParticle);
      const UINT offset = 0;
      context_->RSSetState(unclipped_.Get());
      context_->OMSetBlendState(additive_.Get(), nullptr, 0xFFFFFFFFu);
      context_->IASetInputLayout(particle_layout_.Get());
      context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
      context_->IASetVertexBuffers(0, 1, particles_.GetAddressOf(), &stride, &offset);
      context_->VSSetShader(particle_vertex_.Get(), nullptr, 0);
      context_->VSSetConstantBuffers(0, 1, buffers);
      context_->VSSetShaderResources(0, 3, views);
      context_->VSSetSamplers(0, 1, samplers);
      context_->PSSetShader(particle_pixel_.Get(), nullptr, 0);
      context_->DrawInstanced(4, particle_count_, 0, 0);
    }
  }
  const HRESULT hr = chain_->Present(0, 0);
  if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
    lost_ = true;
    return false;
  }
  if (placed) {
    visual_->SetContent(chain_.Get());
    visual_->SetTransform(D2D_MATRIX_3X2_F{1.0f / k_, 0.0f, 0.0f, 1.0f / k_, static_cast<float>(plane_.left), static_cast<float>(plane_.top)});
  }
  return true;
}

void AiLight::Hide() {
  if (chain_) {
    pending_ = true;
    pending_plane_ = plane_;
    pending_k_ = k_;
  }
  visual_->SetContent(nullptr);
  target_.Reset();
  chain_.Reset();
}

}  // namespace sstk
