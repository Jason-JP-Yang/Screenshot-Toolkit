// The AI erase's light (see light.hlsl), drawn by the graphics card into a composition swap chain laid in the picture's
// plane, so that the picture's view moves and scales it with no drawing at all. It has a device of its own, made on a
// thread of its own as the AI eraser is chosen, since the compositor's runs no shaders.
#pragma once

#include "sstk/editor/aimask.h"
#include "sstk/graphics/compositor.h"
#include "sstk/graphics/image.h"

#include <d3d11.h>
#include <dxgi1_2.h>

#include <thread>
#include <vector>

namespace sstk {

struct LightFrame {
  float time = 0.0f;
  float charge = 0.0f;   // How far the erase has come.
  float work = 0.0f;     // How much it looks like erasing.
  float reveal = -1.0f;  // Seconds into the reveal, below 0 before it.
  float fade = 1.0f;
  float screen_k = 1.0f;  // Screen pixels to a plane pixel.
  float scale = 1.0f;     // Pixels to a device independent pixel at 100%.
  RECT lit{};             // The plane pixels the light reaches; past them nothing is drawn.
};

// A particle of the reveal: where it starts, in plane pixels, and four random numbers from 0 to 1.
struct LightParticle {
  float x, y;
  float seed[4];
};

class AiLight {
 public:
  explicit AiLight(Compositor& compositor);
  ~AiLight();
  AiLight(const AiLight&) = delete;
  AiLight& operator=(const AiLight&) = delete;

  IDCompositionVisual* visual() const { return visual_.Get(); }
  bool Ready();  // Waits for the device; false when there is none.

  // The field's distances: all of them for a field of another size, else what changed.
  void Upload(MaskField& field);
  // Lays the layer over a plane rect at `k` pixels to a plane pixel, from the next frame drawn.
  void Place(const RECT& plane, float k);
  RECT placed() const { return pending_ ? pending_plane_ : plane_; }
  // The old picture over a plane rect, BGRA with how much of each pixel changes in alpha; the middle of what is
  // painted; how far the change reaches past it; and the particles.
  void BeginReveal(const Image& old, const RECT& plane, PointF middle, float reach, const std::vector<LightParticle>& particles);
  void EndReveal();
  // Draws a frame and shows it, the visual's content and place changed with it when placed anew, for the caller to
  // commit. False once the device is lost.
  bool Draw(const LightFrame& frame);
  void Hide();

 private:
  struct Constants;
  void Build();
  bool MakeChain(int width, int height, ComPtr<IDXGISwapChain1>& chain);

  Compositor& compositor_;
  ComPtr<IDCompositionVisual> visual_;
  std::thread builder_;
  bool built_ = false;
  bool lost_ = false;

  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11DeviceContext> context_;
  ComPtr<IDXGIFactory2> factory_;
  ComPtr<ID3D11VertexShader> fullscreen_;
  ComPtr<ID3D11PixelShader> light_;
  ComPtr<ID3D11VertexShader> particle_vertex_;
  ComPtr<ID3D11PixelShader> particle_pixel_;
  ComPtr<ID3D11InputLayout> particle_layout_;
  ComPtr<ID3D11Buffer> constants_;
  ComPtr<ID3D11SamplerState> sampler_;
  ComPtr<ID3D11RasterizerState> clipped_;
  ComPtr<ID3D11RasterizerState> unclipped_;
  ComPtr<ID3D11BlendState> additive_;

  ComPtr<ID3D11Texture2D> distances_;
  ComPtr<ID3D11Texture2D> births_;
  ComPtr<ID3D11ShaderResourceView> distances_view_;
  ComPtr<ID3D11ShaderResourceView> births_view_;
  int field_width_ = 0;
  int field_height_ = 0;
  RECT field_area_{};
  float field_k_ = 1.0f;
  float field_reach_ = 1.0f;
  float deepest_ = 0.0f;
  std::vector<uint16_t> halves_;

  ComPtr<ID3D11Texture2D> old_;
  ComPtr<ID3D11ShaderResourceView> old_view_;
  RECT old_plane_{};
  PointF middle_{};
  float reach_ = 0.0f;
  ComPtr<ID3D11Buffer> particles_;
  UINT particle_count_ = 0;

  ComPtr<IDXGISwapChain1> chain_;
  ComPtr<ID3D11RenderTargetView> target_;
  RECT plane_{};
  float k_ = 1.0f;
  int width_ = 0;
  int height_ = 0;
  bool pending_ = false;
  RECT pending_plane_{};
  float pending_k_ = 1.0f;
};

}  // namespace sstk
