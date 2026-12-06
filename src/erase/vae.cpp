#include "sstk/erase/vae.h"

#include "sstk/erase/flux.h"

#include <algorithm>
#include <cmath>

namespace sstk::erase {

namespace {

// The score matrix of the mid-block attention is made in pieces of no more than this many elements.
constexpr int64_t kScoreElements = int64_t{64} << 20;

class Builder {
 public:
  Builder(ggml_context* context, const Unit& head, int groups) : context_(context), head_(head), groups_(groups) {}

  ggml_tensor* Convolve(const std::string& name, ggml_tensor* x, int stride, int pad) {
    ggml_tensor* y = ggml_conv_2d_direct(context_, head_.Get(name + ".weight"), x, stride, stride, pad, pad, 1, 1);
    return ggml_add(context_, y, Channels(head_.Get(name + ".bias")));
  }

  ggml_tensor* GroupNorm(const std::string& name, ggml_tensor* x) {
    ggml_tensor* y = ggml_group_norm(context_, x, groups_, 1e-6f);
    return ggml_add(context_, ggml_mul(context_, y, Channels(head_.Get(name + ".weight"))), Channels(head_.Get(name + ".bias")));
  }

  ggml_tensor* Resnet(const std::string& prefix, ggml_tensor* x) {
    ggml_tensor* y = Convolve(prefix + ".conv1", ggml_silu(context_, GroupNorm(prefix + ".norm1", x)), 1, 1);
    y = Convolve(prefix + ".conv2", ggml_silu(context_, GroupNorm(prefix + ".norm2", y)), 1, 1);
    if (head_.Find(prefix + ".conv_shortcut.weight") != nullptr) x = Convolve(prefix + ".conv_shortcut", x, 1, 0);
    return ggml_add(context_, x, y);
  }

  ggml_tensor* Mid(const std::string& prefix, ggml_tensor* x) {
    x = Resnet(prefix + ".resnets.0", x);
    x = SelfAttention(prefix + ".attentions.0", x);
    return Resnet(prefix + ".resnets.1", x);
  }

  ggml_tensor* Out(const std::string& prefix, ggml_tensor* x) {
    return Convolve(prefix + ".conv_out", ggml_silu(context_, GroupNorm(prefix + ".conv_norm_out", x)), 1, 1);
  }

 private:
  ggml_tensor* Channels(ggml_tensor* t) { return ggml_reshape_3d(context_, t, 1, 1, t->ne[0]); }

  ggml_tensor* SelfAttention(const std::string& prefix, ggml_tensor* x) {
    const int64_t width = x->ne[0], height = x->ne[1], channels = x->ne[2], count = width * height;
    ggml_tensor* t = GroupNorm(prefix + ".group_norm", x);
    t = ggml_cont(context_, ggml_transpose(context_, ggml_reshape_2d(context_, t, count, channels)));
    ggml_tensor* q = Dense(context_, head_, prefix + ".to_q", t);
    ggml_tensor* k = Dense(context_, head_, prefix + ".to_k", t);
    ggml_tensor* v = Dense(context_, head_, prefix + ".to_v", t);
    ggml_tensor* o = Dense(context_, head_, prefix + ".to_out.0", Chunked(q, k, v));
    o = ggml_reshape_3d(context_, ggml_cont(context_, ggml_transpose(context_, o)), width, height, channels);
    return ggml_add(context_, o, x);
  }

  // One head of softmax(q k^T / sqrt(C)) v over every position, a few queries at a time. q, k, v [C, N] -> [C, N].
  ggml_tensor* Chunked(ggml_tensor* q, ggml_tensor* k, ggml_tensor* v) {
    const int64_t channels = q->ne[0], count = q->ne[1];
    ggml_tensor* vt = ggml_cont(context_, ggml_transpose(context_, v));
    const int64_t chunk = std::max<int64_t>(1, kScoreElements / count);
    ggml_tensor* out = nullptr;
    for (int64_t first = 0; first < count; first += chunk) {
      const int64_t n = std::min(chunk, count - first);
      ggml_tensor* qc = ggml_view_2d(context_, q, channels, n, q->nb[1], static_cast<size_t>(first) * q->nb[1]);
      ggml_tensor* scores = ggml_mul_mat(context_, k, qc);
      SetProductPrecision(scores);
      scores = ggml_soft_max_ext(context_, scores, nullptr, 1.0f / std::sqrt(static_cast<float>(channels)), 0.0f);
      ggml_tensor* o = ggml_mul_mat(context_, vt, scores);
      SetProductPrecision(o);
      out = out != nullptr ? ggml_concat(context_, out, o, 1) : o;
    }
    return out;
  }

  ggml_context* context_;
  const Unit& head_;
  int groups_;
};

}  // namespace

ggml_tensor* VaeEncode(ggml_context* context, const Unit& head, const Model& model, ggml_tensor* picture) {
  Builder b(context, head, model.vae_groups);
  ggml_tensor* x = b.Convolve("vae.encoder.conv_in", picture, 1, 1);
  for (int i = 0; i < model.vae_levels; ++i) {
    const std::string level = "vae.encoder.down_blocks." + std::to_string(i);
    for (int j = 0; j < model.vae_layers; ++j) x = b.Resnet(level + ".resnets." + std::to_string(j), x);
    if (i < model.vae_levels - 1) {
      x = ggml_pad(context, x, 1, 1, 0, 0);  // F.pad(x, (0, 1, 0, 1))
      x = b.Convolve(level + ".downsamplers.0.conv", x, 2, 0);
    }
  }
  x = b.Mid("vae.encoder.mid_block", x);
  return b.Out("vae.encoder", x);
}

ggml_tensor* VaeDecode(ggml_context* context, const Unit& head, const Model& model, ggml_tensor* latents) {
  Builder b(context, head, model.vae_groups);
  ggml_tensor* x = b.Convolve("vae.decoder.conv_in", latents, 1, 1);
  x = b.Mid("vae.decoder.mid_block", x);
  for (int i = 0; i < model.vae_levels; ++i) {
    const std::string level = "vae.decoder.up_blocks." + std::to_string(i);
    for (int j = 0; j < model.vae_layers + 1; ++j) x = b.Resnet(level + ".resnets." + std::to_string(j), x);
    if (i < model.vae_levels - 1) {
      x = ggml_upscale(context, x, 2, GGML_SCALE_MODE_NEAREST);
      x = b.Convolve(level + ".upsamplers.0.conv", x, 1, 1);
    }
  }
  return b.Out("vae.decoder", x);
}

}  // namespace sstk::erase
