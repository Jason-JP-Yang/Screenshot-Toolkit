// The AI erase's light (see light.hlsl), drawn by the graphics card into a composition swap chain laid in the picture's
// plane, inside the crop and, dimmed with the picture, past it, so that the picture's view moves and scales it with no
// drawing at all. The editor lays it again as the view moves, for where it is going, so that it stays sharp and reaches
// whatever comes into sight. It has a device of its own, made on a thread of its own as the AI eraser is chosen, since
// the compositor's runs no shaders; the picture under it, which it takes its tone from, is shrunk on another.
#pragma once

#include "sstk/editor/aierasermask.h"
#include "sstk/graphics/compositor.h"
#include "sstk/graphics/image.h"

#include <d3d11.h>
#include <dxgi1_2.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace sstk {

struct LightFrame {
  float time = 0.0f;
  float charge = 0.0f;   // How far the erase has come.
  float work = 0.0f;     // How much it looks like erasing.
  float reveal = -1.0f;  // Seconds into the reveal, below 0 before it.
  float shown = 1.0f;    // How much of the erased picture shows where the light has given way.
  float fade = 1.0f;
  float sheen = 0.0f;     // Turns the sheen has run round the edge,
  float spin = 0.0f;      // and the edge's hue.
  float drift = 0.0f;     // Seconds the motes have drifted, quicker while erasing.
  float screen_k = 1.0f;  // Screen pixels to a plane pixel, as shown now.
  float scale = 1.0f;     // Pixels to a device independent pixel.
  PointF middle{};        // The plane middle of what is painted.
  PointF up{0.0f, -1.0f};  // The plane direction that shows as up.
  RECT lit{};             // The plane pixels the light reaches; past them nothing is drawn but the particles.
};

// A particle of the reveal: where it starts, in plane pixels, and four random numbers from 0 to 1.
struct LightParticle {
  float x, y;
  float seed[4];
};

class AiEraserLight {
 public:
  explicit AiEraserLight(Compositor& compositor);
  ~AiEraserLight();
  AiEraserLight(const AiEraserLight&) = delete;
  AiEraserLight& operator=(const AiEraserLight&) = delete;

  IDCompositionVisual* visual() const { return visual_.Get(); }     // For the plane inside the crop,
  IDCompositionVisual* outside() const { return outside_.Get(); }   // and past it.
  bool Ready();           // Its device is made and not lost. Never waits for it.
  bool Building() const;  // Its device is still being made.

  // The field's distances: all of them for a field of another size, else what changed.
  void Upload(MaskField& field);
  // The picture over `area` of the plane, from `pixels` with their corner at `origin`, shrunk on a thread of its own.
  void SetBackdrop(std::shared_ptr<const Image> pixels, POINT origin, const RECT& area);
  // Lays the layer over a plane rect at `k` pixels to a plane pixel, its corner at the plane point `origin`, at or before
  // the rect's, from the next frame drawn.
  void Place(const RECT& plane, float k, PointF origin);
  RECT placed() const { return placing_ ? pending_.plane : (incoming_.chain ? incoming_.plane : shown_.plane); }
  float placed_k() const { return placing_ ? pending_.k : (incoming_.chain ? incoming_.k : shown_.k); }
  bool laid() const { return placing_ || incoming_.chain || shown_.chain; }
  // The erased picture over a plane rect, BGRA with how much of each pixel it takes the picture's place in alpha, which
  // shows where the light gives way until it is laid into the picture itself; how far the change reaches past what is
  // painted; and the particles.
  void BeginReveal(const Image& erased, const RECT& plane, float reach, const std::vector<LightParticle>& particles);
  void EndReveal();
  // Draws a frame and shows it, for the caller to commit. A layer placed anew takes the shown one's place in the visuals
  // only once the card has finished its first frame, so that the light never blinks out; until then both are drawn.
  // False once the device is lost.
  bool Draw(const LightFrame& frame);
  void Hide();

 private:
  struct Constants;
  struct Backdrop {
    ComPtr<ID3D11ShaderResourceView> view;
    RECT area{};       // The plane pixels its texels span.
    float texel = 1.0f;  // Plane pixels to a texel.
    int levels = 1;
  };
  // A swap chain laid over a plane rect, its corner at a plane point, at `k` pixels to a plane pixel.
  struct Layer {
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<ID3D11RenderTargetView> target;
    RECT plane{};
    PointF origin{};
    float k = 1.0f;
    int width = 0;
    int height = 0;
  };

  void Build();
  void Shrink(std::shared_ptr<const Image> pixels, POINT origin, RECT area, uint64_t ticket);
  void StopBackdrop();
  bool MakeLayer(Layer& layer);
  bool Render(Layer& layer, const LightFrame& frame);
  bool Finished();  // The card has done everything asked of it so far, waiting a little for it.

  Compositor& compositor_;
  ComPtr<IDCompositionVisual> visual_;
  ComPtr<IDCompositionVisual> outside_;
  ComPtr<IDCompositionEffectGroup> outside_effect_;
  std::thread builder_;
  std::atomic<bool> done_{false};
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
  ComPtr<ID3D11BlendState> over_;
  ComPtr<ID3D11Query> done_query_;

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

  std::thread backdrop_thread_;
  std::atomic<uint64_t> backdrop_ticket_{0};
  std::mutex backdrop_mutex_;
  Backdrop backdrop_made_;  // Made on its thread, waiting to be taken.
  bool backdrop_waiting_ = false;
  Backdrop backdrop_;

  ComPtr<ID3D11Texture2D> erased_;
  ComPtr<ID3D11ShaderResourceView> erased_view_;
  int erased_levels_ = 1;
  RECT erased_plane_{};
  float reach_ = 0.0f;
  ComPtr<ID3D11Buffer> particles_;
  UINT particle_count_ = 0;

  Layer shown_;     // In the visuals.
  Layer incoming_;  // Drawn, to take its place once the card has finished it.
  bool placing_ = false;
  Layer pending_;   // Its place only, to be made at the next frame.
};

}  // namespace sstk
