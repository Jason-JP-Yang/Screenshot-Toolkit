// The FLUX.1 Fill transformer with the OSOR Phase II head (68 output channels, unmerged LoRA) as ggml graphs, one per
// stage so that blocks can be streamed: the head in, 19 double blocks, 38 single blocks, the head out. Activations stay
// fp32 between operations and products accumulate in fp32. Worker only.
#pragma once

#include "sstk/erase/model.h"

namespace sstk::erase {

struct FluxOptions {
  int dim = 3072;
  int heads = 24;
  int head_dim = 128;
  float lora_scaling = 1.0f;
  bool flash_attention = true;
  bool fp8_through_fp16 = false;  // Processor: fp8 weights widened to fp16 in the graph for its tiled fp16 products.
  bool fp8_through_rows = false;  // Card: fp8 weights widened by get_rows, which the card multiplies as fp16.
  ggml_tensor* iota = nullptr;    // 0, 1, 2 ... for get_rows.
};

// What lives on the device across the stage graphs.
struct FluxState {
  int text_tokens = 0;
  int image_tokens = 0;
  int tokens = 0;
  ggml_context* context = nullptr;
  ggml_backend_buffer_t buffer = nullptr;
  ggml_tensor* hidden = nullptr;     // [dim, tokens]: text, then image.
  ggml_tensor* embedding = nullptr;  // [dim]: silu(temb).
  ggml_tensor* cos = nullptr;        // [1, head_dim / 2, 1, tokens]
  ggml_tensor* sin = nullptr;
  ggml_tensor* iota = nullptr;

  void Init(ggml_backend_t backend, const FluxOptions& options, int text, int image);
  void UploadRope(const int (&axes)[3], int columns);
  void Free();
};

// The head in takes hidden [384, image tokens] and the timestep and guidance sinusoids, [256] each.
void FluxHeadIn(ggml_context* context, ggml_cgraph* graph, const Unit& head, FluxState& state, const FluxOptions& options,
                ggml_tensor* hidden, ggml_tensor* timestep, ggml_tensor* guidance);
void FluxDouble(ggml_context* context, ggml_cgraph* graph, const Unit& unit, FluxState& state, const FluxOptions& options);
void FluxSingle(ggml_context* context, ggml_cgraph* graph, const Unit& unit, FluxState& state, const FluxOptions& options);
// [68, image tokens]: 64 packed velocity channels, then 4 packed alpha logits.
ggml_tensor* FluxHeadOut(ggml_context* context, ggml_cgraph* graph, const Unit& head, FluxState& state, const FluxOptions& options);

// Shared with the VAE.
ggml_tensor* Attention(ggml_context* context, ggml_tensor* q, ggml_tensor* k, ggml_tensor* v, bool flash, ggml_type kv_type);
ggml_tensor* Dense(ggml_context* context, const Unit& unit, const std::string& name, ggml_tensor* x);
void SetProductPrecision(ggml_tensor* tensor);

}  // namespace sstk::erase
