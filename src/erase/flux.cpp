#include "sstk/erase/flux.h"

#include <cmath>

namespace sstk::erase {

namespace {

constexpr int kIotaLength = 32768;

// fp8 e4m3 row-scaled linear, its bias, and the unmerged LoRA.
ggml_tensor* Linear8(ggml_context* context, const Unit& unit, const std::string& name, ggml_tensor* x, const FluxOptions& options) {
  ggml_tensor* weight = unit.Get(name + ".weight");
  ggml_tensor* scale = unit.Get(name + ".weight_scale");
  ggml_tensor* y = nullptr;
  if (options.fp8_through_rows) {
    ggml_tensor* rows = ggml_view_1d(context, options.iota, weight->ne[1], 0);
    y = ggml_mul_mat(context, ggml_get_rows(context, weight, rows), x);
    SetProductPrecision(y);
    y = ggml_mul(context, y, scale);
  } else if (options.fp8_through_fp16) {
    y = ggml_mul_mat(context, ggml_cast(context, weight, GGML_TYPE_F16), x);  // fp8 to fp16 is exact.
    SetProductPrecision(y);
    y = ggml_mul(context, y, scale);
  } else {
    y = ggml_mul_mat_ext(context, weight, x, scale, nullptr);
    SetProductPrecision(y);
  }
  if (ggml_tensor* bias = unit.Find(name + ".bias")) y = ggml_add(context, y, bias);
  if (ggml_tensor* a = unit.Find(name + ".lora_A")) {
    ggml_tensor* t = ggml_mul_mat(context, a, x);
    SetProductPrecision(t);
    t = ggml_mul_mat(context, unit.Get(name + ".lora_B"), t);
    SetProductPrecision(t);
    if (options.lora_scaling != 1.0f) t = ggml_scale(context, t, options.lora_scaling);
    y = ggml_add(context, y, t);
  }
  return y;
}

// LayerNorm (eps 1e-6, no affine) * (1 + scale) + shift.
ggml_tensor* Modulate(ggml_context* context, ggml_tensor* x, ggml_tensor* shift, ggml_tensor* scale) {
  ggml_tensor* normal = ggml_norm(context, x, 1e-6f);
  return ggml_add(context, ggml_mul(context, normal, ggml_scale_bias(context, scale, 1.0f, 1.0f)), shift);
}

ggml_tensor* Chunk(ggml_context* context, ggml_tensor* e, int i, int dim) {
  return ggml_view_1d(context, e, dim, static_cast<size_t>(i) * dim * ggml_element_size(e));
}

ggml_tensor* Rms(ggml_context* context, ggml_tensor* x, ggml_tensor* weight) {
  return ggml_mul(context, ggml_rms_norm(context, x, 1e-6f), weight);
}

// diffusers apply_rotary_emb(use_real=True, unbind_dim=-1): adjacent (even, odd) pairs.
ggml_tensor* Rope(ggml_context* context, ggml_tensor* x, const FluxState& state) {
  const int64_t head_dim = x->ne[0], heads = x->ne[1], tokens = x->ne[2];
  if (!ggml_is_contiguous(x)) x = ggml_cont(context, x);
  ggml_tensor* x4 = ggml_reshape_4d(context, x, 2, head_dim / 2, heads, tokens);
  ggml_tensor* even = ggml_view_4d(context, x4, 1, head_dim / 2, heads, tokens, x4->nb[1], x4->nb[2], x4->nb[3], 0);
  ggml_tensor* odd = ggml_view_4d(context, x4, 1, head_dim / 2, heads, tokens, x4->nb[1], x4->nb[2], x4->nb[3], x4->nb[0]);
  ggml_tensor* out_even = ggml_sub(context, ggml_mul(context, even, state.cos), ggml_mul(context, odd, state.sin));
  ggml_tensor* out_odd = ggml_add(context, ggml_mul(context, odd, state.cos), ggml_mul(context, even, state.sin));
  return ggml_reshape_3d(context, ggml_concat(context, out_even, out_odd, 0), head_dim, heads, tokens);
}

ggml_tensor* TextView(ggml_context* context, FluxState& state) {
  return ggml_view_2d(context, state.hidden, state.hidden->ne[0], state.text_tokens, state.hidden->nb[1], 0);
}

ggml_tensor* ImageView(ggml_context* context, FluxState& state) {
  return ggml_view_2d(context, state.hidden, state.hidden->ne[0], state.image_tokens, state.hidden->nb[1],
                      static_cast<size_t>(state.text_tokens) * state.hidden->nb[1]);
}

ggml_tensor* Heads(ggml_context* context, ggml_tensor* x, const FluxOptions& options) {
  return ggml_reshape_3d(context, x, options.head_dim, options.heads, x->ne[1]);
}

}  // namespace

void SetProductPrecision(ggml_tensor* tensor) {
  // Accumulate in fp32. Activations may become fp16 for the product, never quantized.
  ggml_prec_set_acc(tensor, GGML_PREC_F32);
  ggml_prec_set_src(tensor, GGML_PREC_F16, 1);
}

ggml_tensor* Dense(ggml_context* context, const Unit& unit, const std::string& name, ggml_tensor* x) {
  ggml_tensor* y = ggml_mul_mat(context, unit.Get(name + ".weight"), x);
  SetProductPrecision(y);
  if (ggml_tensor* bias = unit.Find(name + ".bias")) y = ggml_add(context, y, bias);
  return y;
}

// softmax(q k^T / sqrt(d)) v over every token; q, k, v [head_dim, heads, tokens] -> [head_dim * heads, tokens].
ggml_tensor* Attention(ggml_context* context, ggml_tensor* q, ggml_tensor* k, ggml_tensor* v, bool flash, ggml_type kv_type) {
  const int64_t head_dim = q->ne[0], heads = q->ne[1], tokens = q->ne[2];
  const float scale = 1.0f / std::sqrt(static_cast<float>(head_dim));
  ggml_tensor* query = ggml_permute(context, q, 0, 2, 1, 3);
  if (flash) {
    ggml_tensor* key = ggml_cast(context, ggml_permute(context, k, 0, 2, 1, 3), kv_type);
    ggml_tensor* value = ggml_cast(context, ggml_permute(context, v, 0, 2, 1, 3), kv_type);
    ggml_tensor* out = ggml_flash_attn_ext(context, query, key, value, nullptr, scale, 0.0f, 0.0f);
    ggml_prec_set_acc(out, GGML_PREC_F32);
    return ggml_reshape_2d(context, out, head_dim * heads, tokens);
  }
  ggml_tensor* key = ggml_cont(context, ggml_permute(context, k, 0, 2, 1, 3));
  ggml_tensor* scores = ggml_mul_mat(context, key, query);
  SetProductPrecision(scores);
  scores = ggml_soft_max_ext(context, scores, nullptr, scale, 0.0f);
  ggml_tensor* value = ggml_cont(context, ggml_permute(context, v, 1, 2, 0, 3));
  ggml_tensor* out = ggml_mul_mat(context, value, scores);
  SetProductPrecision(out);
  out = ggml_cont(context, ggml_permute(context, out, 0, 2, 1, 3));
  return ggml_reshape_2d(context, out, head_dim * heads, tokens);
}

void FluxState::Init(ggml_backend_t backend, const FluxOptions& options, int text, int image) {
  text_tokens = text;
  image_tokens = image;
  tokens = text + image;
  ggml_init_params params = {ggml_tensor_overhead() * 8, nullptr, true};
  context = ggml_init(params);
  hidden = ggml_new_tensor_2d(context, GGML_TYPE_F32, options.dim, tokens);
  embedding = ggml_new_tensor_1d(context, GGML_TYPE_F32, options.dim);
  cos = ggml_new_tensor_4d(context, GGML_TYPE_F32, 1, options.head_dim / 2, 1, tokens);
  sin = ggml_new_tensor_4d(context, GGML_TYPE_F32, 1, options.head_dim / 2, 1, tokens);
  iota = ggml_new_tensor_1d(context, GGML_TYPE_I32, kIotaLength);
  buffer = ggml_backend_alloc_ctx_tensors(context, backend);
  SSTK_ERASE_CHECK(buffer != nullptr, "cannot allocate the transformer's state");
  std::vector<int32_t> ids(kIotaLength);
  for (int i = 0; i < kIotaLength; ++i) ids[i] = i;
  ggml_backend_tensor_set(iota, ids.data(), 0, ids.size() * sizeof(int32_t));
}

void FluxState::UploadRope(const int (&axes)[3], int columns) {
  // Text tokens sit at 0; image token (i, j) at (0, i, j).
  const int half = (axes[0] + axes[1] + axes[2]) / 2;
  std::vector<float> c(static_cast<size_t>(half) * tokens), s(static_cast<size_t>(half) * tokens);
  for (int t = 0; t < tokens; ++t) {
    double position[3] = {0, 0, 0};
    if (t >= text_tokens) {
      const int k = t - text_tokens;
      position[1] = k / columns;
      position[2] = k % columns;
    }
    int column = 0;
    for (int a = 0; a < 3; ++a) {
      const int d = axes[a];
      for (int j = 0; j < d / 2; ++j) {
        const double frequency = 1.0 / std::pow(10000.0, static_cast<double>(2 * j) / d);
        const double angle = position[a] * frequency;
        c[static_cast<size_t>(t) * half + column] = static_cast<float>(std::cos(angle));
        s[static_cast<size_t>(t) * half + column] = static_cast<float>(std::sin(angle));
        ++column;
      }
    }
  }
  ggml_backend_tensor_set(cos, c.data(), 0, c.size() * sizeof(float));
  ggml_backend_tensor_set(sin, s.data(), 0, s.size() * sizeof(float));
}

void FluxState::Free() {
  if (buffer != nullptr) ggml_backend_buffer_free(buffer);
  if (context != nullptr) ggml_free(context);
  buffer = nullptr;
  context = nullptr;
}

void FluxHeadIn(ggml_context* context, ggml_cgraph* graph, const Unit& head, FluxState& state, const FluxOptions& options,
                ggml_tensor* hidden, ggml_tensor* timestep, ggml_tensor* guidance) {
  const std::string te = "tr.time_text_embed.";
  ggml_tensor* image = Dense(context, head, "tr.x_embedder", hidden);
  ggml_tensor* t = Dense(context, head, te + "timestep_embedder.linear_2",
                         ggml_silu(context, Dense(context, head, te + "timestep_embedder.linear_1", timestep)));
  ggml_tensor* g = Dense(context, head, te + "guidance_embedder.linear_2",
                         ggml_silu(context, Dense(context, head, te + "guidance_embedder.linear_1", guidance)));
  ggml_tensor* p = Dense(context, head, te + "text_embedder.linear_2",
                         ggml_silu(context, Dense(context, head, te + "text_embedder.linear_1", head.Get("prompt.pooled"))));
  ggml_tensor* temb = ggml_add(context, ggml_add(context, t, g), p);
  ggml_tensor* text = Dense(context, head, "tr.context_embedder", head.Get("prompt.embeds"));
  ggml_build_forward_expand(graph, ggml_cpy(context, ggml_silu(context, ggml_reshape_1d(context, temb, options.dim)), state.embedding));
  ggml_build_forward_expand(graph, ggml_cpy(context, text, TextView(context, state)));
  ggml_build_forward_expand(graph, ggml_cpy(context, image, ImageView(context, state)));
}

void FluxDouble(ggml_context* context, ggml_cgraph* graph, const Unit& unit, FluxState& state, const FluxOptions& options) {
  const int dim = options.dim;
  ggml_tensor* x = ImageView(context, state);
  ggml_tensor* c = TextView(context, state);
  ggml_tensor* e = Linear8(context, unit, "norm1.linear", state.embedding, options);
  ggml_tensor* ec = Linear8(context, unit, "norm1_context.linear", state.embedding, options);
  ggml_tensor* nx = Modulate(context, x, Chunk(context, e, 0, dim), Chunk(context, e, 1, dim));
  ggml_tensor* nc = Modulate(context, c, Chunk(context, ec, 0, dim), Chunk(context, ec, 1, dim));

  ggml_tensor* q = Rms(context, Heads(context, Linear8(context, unit, "attn.to_q", nx, options), options), unit.Get("attn.norm_q.weight"));
  ggml_tensor* k = Rms(context, Heads(context, Linear8(context, unit, "attn.to_k", nx, options), options), unit.Get("attn.norm_k.weight"));
  ggml_tensor* v = Heads(context, Linear8(context, unit, "attn.to_v", nx, options), options);
  ggml_tensor* eq = Rms(context, Heads(context, Linear8(context, unit, "attn.add_q_proj", nc, options), options),
                        unit.Get("attn.norm_added_q.weight"));
  ggml_tensor* ek = Rms(context, Heads(context, Linear8(context, unit, "attn.add_k_proj", nc, options), options),
                        unit.Get("attn.norm_added_k.weight"));
  ggml_tensor* ev = Heads(context, Linear8(context, unit, "attn.add_v_proj", nc, options), options);
  q = Rope(context, ggml_concat(context, eq, q, 2), state);
  k = Rope(context, ggml_concat(context, ek, k, 2), state);
  v = ggml_concat(context, ev, v, 2);
  ggml_tensor* a = Attention(context, q, k, v, options.flash_attention, GGML_TYPE_F16);
  ggml_tensor* ac = ggml_view_2d(context, a, dim, state.text_tokens, a->nb[1], 0);
  ggml_tensor* ax = ggml_view_2d(context, a, dim, state.image_tokens, a->nb[1], static_cast<size_t>(state.text_tokens) * a->nb[1]);
  ax = Linear8(context, unit, "attn.to_out.0", ax, options);
  ac = Linear8(context, unit, "attn.to_add_out", ac, options);

  x = ggml_add(context, x, ggml_mul(context, ax, Chunk(context, e, 2, dim)));
  ggml_tensor* n2 = Modulate(context, x, Chunk(context, e, 3, dim), Chunk(context, e, 4, dim));
  ggml_tensor* ff = Linear8(context, unit, "ff.net.2", ggml_gelu(context, Linear8(context, unit, "ff.net.0.proj", n2, options)), options);
  x = ggml_add(context, x, ggml_mul(context, ff, Chunk(context, e, 5, dim)));

  c = ggml_add(context, c, ggml_mul(context, ac, Chunk(context, ec, 2, dim)));
  ggml_tensor* n2c = Modulate(context, c, Chunk(context, ec, 3, dim), Chunk(context, ec, 4, dim));
  ggml_tensor* cff = Linear8(context, unit, "ff_context.net.2",
                             ggml_gelu(context, Linear8(context, unit, "ff_context.net.0.proj", n2c, options)), options);
  c = ggml_add(context, c, ggml_mul(context, cff, Chunk(context, ec, 5, dim)));

  ggml_build_forward_expand(graph, ggml_cpy(context, c, TextView(context, state)));
  ggml_build_forward_expand(graph, ggml_cpy(context, x, ImageView(context, state)));
}

void FluxSingle(ggml_context* context, ggml_cgraph* graph, const Unit& unit, FluxState& state, const FluxOptions& options) {
  const int dim = options.dim;
  ggml_tensor* x = state.hidden;
  ggml_tensor* e = Linear8(context, unit, "norm.linear", state.embedding, options);
  ggml_tensor* n = Modulate(context, x, Chunk(context, e, 0, dim), Chunk(context, e, 1, dim));
  ggml_tensor* mlp = ggml_gelu(context, Linear8(context, unit, "proj_mlp", n, options));
  ggml_tensor* q = Rms(context, Heads(context, Linear8(context, unit, "attn.to_q", n, options), options), unit.Get("attn.norm_q.weight"));
  ggml_tensor* k = Rms(context, Heads(context, Linear8(context, unit, "attn.to_k", n, options), options), unit.Get("attn.norm_k.weight"));
  ggml_tensor* v = Heads(context, Linear8(context, unit, "attn.to_v", n, options), options);
  ggml_tensor* a = Attention(context, Rope(context, q, state), Rope(context, k, state), v, options.flash_attention, GGML_TYPE_F16);
  ggml_tensor* y = Linear8(context, unit, "proj_out", ggml_concat(context, a, mlp, 0), options);
  x = ggml_add(context, x, ggml_mul(context, y, Chunk(context, e, 2, dim)));
  ggml_build_forward_expand(graph, ggml_cpy(context, x, state.hidden));
}

ggml_tensor* FluxHeadOut(ggml_context* context, ggml_cgraph* graph, const Unit& head, FluxState& state, const FluxOptions& options) {
  ggml_tensor* e = Dense(context, head, "tr.norm_out.linear", state.embedding);  // Scale, then shift.
  ggml_tensor* x = Modulate(context, ImageView(context, state), Chunk(context, e, 1, options.dim), Chunk(context, e, 0, options.dim));
  ggml_tensor* out = Dense(context, head, "tr.proj_out", x);
  ggml_set_output(out);
  ggml_build_forward_expand(graph, out);
  return out;
}

}  // namespace sstk::erase
