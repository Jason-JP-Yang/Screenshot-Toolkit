// Owns the render device and wraps the handful of composition objects the overlay needs.
//
// The device is a WARP software device on purpose. Nothing here ever runs a shader: it only hands
// pixels to DirectComposition, and DWM does all drawing on the GPU. Skipping the vendor driver
// makes device creation about ten times faster and removes roughly 80 MB of committed memory.
#pragma once

#include "sstk/base/platform.h"
#include "sstk/graphics/image.h"
#include "sstk/graphics/motion.h"

#include <d3d11.h>
#include <dcomp.h>

#include <atomic>
#include <thread>
#include <unordered_map>

namespace sstk {

class Compositor {
 public:
  bool Initialize();
  void Shutdown();
  bool IsHealthy();

  IDCompositionDevice* device() const { return device_.Get(); }

  ComPtr<IDCompositionVisual> CreateVisual();
  ComPtr<IDCompositionEffectGroup> CreateEffectGroup();
  ComPtr<IDCompositionRectangleClip> CreateClip();
  ComPtr<IDCompositionScaleTransform> CreateScale();

  // Uploads pixels into a new composition surface. Returns null on failure.
  ComPtr<IDCompositionSurface> CreateSurface(const Image& image, bool opaque);

  // A sparse surface that only holds memory for the parts drawn into it, for a picture that keeps growing.
  ComPtr<IDCompositionVirtualSurface> CreateVirtualSurface(int width, int height, bool opaque);

  // Copies pixels into part of a surface, with their top-left corner at `at`.
  bool Upload(IDCompositionSurface* surface, POINT at, const Image& image);
  bool Upload(IDCompositionSurface* surface, POINT at, const PixelView& pixels);

  // A shared 1x1 surface of a color that is stretched by the visual showing it. Colors are 0xAARRGGBB, straight alpha.
  IDCompositionSurface* SolidColor(uint32_t argb);

  // Creates a visual showing a solid color across width x height, sampled without any edge softening.
  ComPtr<IDCompositionVisual> CreateSolidVisual(uint32_t argb, float width, float height);

  // The time estimated for the next frame, so that an animation begun now shows from its very start.
  TimeBase Now();
  // This moment. An animation begun later than the frame that takes it does not start until then, so one that must
  // agree in that frame with a change shown at once begins here, and shows a moment into its course instead.
  TimeBase Current();
  void Commit();
  // Sends uploads on their way, so that surfaces changed again and again while shown are composed as drawn.
  void Flush();

  // Hands memory held for already released surfaces back to the system.
  void ReleaseUnusedMemory();

 private:
  ComPtr<ID3D11Device> d3d_device_;
  ComPtr<ID3D11DeviceContext> d3d_context_;
  ComPtr<IDCompositionDevice> device_;
  std::unordered_map<uint32_t, ComPtr<IDCompositionSurface>> solid_colors_;
};

// Sets every corner radius of a rectangle clip, to a value or to an animation. Fits AnimFloat::Setter.
void SetClipRadii(void* clip, float value, IDCompositionAnimation* animation);

// Asks the UI thread for a frame once per composed frame, for the moments when something on screen follows the
// pointer. It samples nothing itself, and at most one request is ever waiting. Posted, a request is taken before any
// input waiting on the thread; as a paint, only once no input is waiting, so that frames never hold input back.
// Its thread stays, idle, between runs, so starting and stopping never wait on it.
class FramePacer {
 public:
  enum class Delivery { kPosted, kPaint };

  FramePacer() = default;
  FramePacer(const FramePacer&) = delete;
  FramePacer& operator=(const FramePacer&) = delete;
  ~FramePacer();

  // `message` is posted, or for a paint the whole window is invalidated, and the paint must be validated.
  void Start(HWND target, UINT message, Delivery delivery = Delivery::kPosted);
  void Stop();
  bool running() const { return active_.load(std::memory_order_relaxed); }

  // Called on receiving a request; true when one was waiting. Another may be made from here on.
  bool Acknowledge() { return posted_.exchange(false, std::memory_order_relaxed); }

 private:
  void Run();

  std::thread thread_;
  HANDLE wake_ = nullptr;
  std::atomic<HWND> target_{nullptr};
  std::atomic<UINT> message_{0};
  std::atomic<bool> paint_{false};
  std::atomic<bool> alive_{false};
  std::atomic<bool> active_{false};
  std::atomic<bool> posted_{false};
};

}  // namespace sstk
