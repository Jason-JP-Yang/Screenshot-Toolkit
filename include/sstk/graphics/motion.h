// Spring-driven values that run inside the system compositor.
//
// A damped spring has a closed-form solution, so each value is uploaded once as a chain of cubic
// segments and DWM evaluates it at the display's refresh rate. This process stays asleep during
// animation, while still knowing the exact position and velocity for retargeting mid-flight.
#pragma once

#include "sstk/base/platform.h"

#include <dcomp.h>

#include <array>

namespace sstk {

struct SpringSpec {
  float response;  // Seconds for one undamped oscillation; smaller is faster.
  float damping;   // 1 is critically damped; below 1 overshoots slightly.
};

// A spring stepped once per frame, for values that follow the pointer and so cannot be uploaded ahead of time.
struct SpringValue {
  float value = 0.0f;
  float velocity = 0.0f;
  float target = 0.0f;

  void Snap(float to);
  void Step(const SpringSpec& spec, float dt);
  bool Settled(float tolerance) const;
};

// A shared instant for everything started by one input event, expressed on the DWM timeline.
struct TimeBase {
  double seconds = 0.0;
  LARGE_INTEGER ticks{};
};

double SpringSettleTime(const SpringSpec& spec);
// The fastest a critically damped spring can set off toward its target from `distance` away and still come to rest
// there without passing it.
float SpringStopSpeed(const SpringSpec& spec, float distance);

class AnimFloat {
 public:
  // Applies either a constant or an animation to one composition property.
  using Setter = void (*)(void* object, float value, IDCompositionAnimation* animation);

  // The bias is added to everything the sink receives, for geometry that tracks another edge at a fixed distance.
  void Bind(void* object, Setter setter, float bias = 0.0f);

  void Snap(float value);
  void To(IDCompositionDevice* device, const TimeBase& now, float target, const SpringSpec& spec, double delay = 0.0);
  void To(IDCompositionDevice* device, const TimeBase& now, float target, const SpringSpec& spec, double delay,
          float initial_velocity);

  // Eases from where it is up to a peak, then falls back to zero on a spring, with no corner at either end.
  void Pulse(IDCompositionDevice* device, const TimeBase& now, float peak, double rise, const SpringSpec& fall);

  // Hands sinks without a bias an animation built elsewhere, which runs until the next Snap or To.
  void Play(IDCompositionDevice* device, IDCompositionAnimation* animation);

  // A spring from any place and speed, for a value that takes over another's motion as it was at this moment.
  void Launch(IDCompositionDevice* device, const TimeBase& now, float from, float velocity, float target, const SpringSpec& spec);

  float ValueAt(double time) const;
  float VelocityAt(double time) const;
  float target() const { return target_; }
  double end_time() const { return end_time_; }

 private:
  struct Sink {
    void* object;
    Setter setter;
    float bias;
  };

  void Sample(double time, float* value, float* velocity) const;
  // The delay is spent easing from `lead` to `start`, and the spring takes over from there.
  void Start(IDCompositionDevice* device, const TimeBase& now, float lead, float start, float velocity, float target,
             const SpringSpec& spec, double delay);

  std::array<Sink, 8> sinks_{};
  int sink_count_ = 0;
  // The last constant DirectComposition took, and whether an animation has replaced it since.
  IDCompositionDevice* device_ = nullptr;
  float constant_ = 0.0f;
  bool constant_known_ = false;
  bool animated_ = false;
  float target_ = 0.0f;
  float displacement_ = 0.0f;
  float initial_velocity_ = 0.0f;
  double start_time_ = 0.0;
  double end_time_ = 0.0;
  SpringSpec spec_{1.0f, 1.0f};
};

// Builds an AnimFloat::Setter for a DirectComposition property with overloaded float/animation setters.
#define SSTK_SETTER(Interface, Method)                                     \
  [](void* object, float value, IDCompositionAnimation* animation) {       \
    auto* typed = static_cast<Interface*>(object);                         \
    if (animation != nullptr) typed->Method(animation);                    \
    else typed->Method(value);                                             \
  }

}  // namespace sstk
