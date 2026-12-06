// The FLUX autoencoder (16 latent channels) as ggml graphs. Tensors are [width, height, channels]. Worker only.
#pragma once

#include "sstk/erase/model.h"

namespace sstk::erase {

// Picture [w, h, 3] in [-1, 1] -> moments [w / 8, h / 8, 2 * latent]: means, then log variances.
ggml_tensor* VaeEncode(ggml_context* context, const Unit& head, const Model& model, ggml_tensor* picture);

// Latents [w, h, latent], already unscaled (z / scaling + shift) -> picture [8w, 8h, 3].
ggml_tensor* VaeDecode(ggml_context* context, const Unit& head, const Model& model, ggml_tensor* latents);

}  // namespace sstk::erase
