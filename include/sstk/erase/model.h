// The OSOR-FLUX weights in their GGUF file, and the reader that streams them through a bounded ring of memory so that
// neither memory nor the graphics card has to hold the whole model. Worker only.
#pragma once

#include "ggml-alloc.h"
#include "ggml-backend.h"
#include "ggml.h"
#include "gguf.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace sstk::erase {

// Ends the worker at once, without a result.
[[noreturn]] void Fail(const char* format, ...);

#define SSTK_ERASE_CHECK(condition, ...)              \
  do {                                                \
    if (!(condition)) ::sstk::erase::Fail(__VA_ARGS__); \
  } while (0)

std::string Utf8(const std::wstring& text);

// A contiguous 4096-aligned range of the data section: the head (prompt, embedders, output head, VAE) or one
// transformer block.
struct Unit {
  std::string name;  // "head", "double.0" .. "double.18", "single.0" .. "single.37"
  size_t offset = 0;  // From the start of the data section.
  size_t size = 0;
  std::unordered_map<std::string, ggml_tensor*> tensors;  // Named without the unit's prefix.
  std::unordered_map<std::string, size_t> places;         // Where each starts in the unit.

  ggml_tensor* Get(const std::string& key) const;   // Fails when it is missing.
  ggml_tensor* Find(const std::string& key) const;  // Null when it is missing.
};

struct Model {
  std::wstring path;
  gguf_context* gguf = nullptr;
  ggml_context* meta = nullptr;  // Tensor shapes only.
  size_t data_offset = 0;
  size_t file_size = 0;
  std::vector<Unit> units;  // The head, then the double blocks, then the single blocks.

  int double_blocks = 19;
  int single_blocks = 38;
  int heads = 24;
  int head_dim = 128;
  int axes[3] = {16, 56, 56};
  float lora_scaling = 1.0f;
  int vae_levels = 4;
  int vae_layers = 2;
  int vae_groups = 32;
  int latent_channels = 16;
  float vae_scale = 0.3611f;
  float vae_shift = 0.1159f;

  void Open(const std::wstring& file);
  size_t LargestBlock() const;
};

// Points every tensor of a unit into `buffer`, the unit's first byte at `base`, wherever it pointed before.
void BindUnit(const Unit& unit, ggml_backend_buffer_t buffer, uint8_t* base);

// Reads the units in order with several threads, unbuffered, into a ring the consumer frees unit by unit, in order.
class RingReader {
 public:
  RingReader(const Model& model, uint8_t* ring, size_t ring_size, int threads, size_t chunk);
  ~RingReader();
  RingReader(const RingReader&) = delete;
  RingReader& operator=(const RingReader&) = delete;

  void Start();
  uint8_t* Get(int unit);  // Waits until the unit is read, and gives its place in the ring.
  void Release(int unit);
  void Stop();
  // Once every unit has been read and released, reads them again from `first` on.
  void Restart(int first);

 private:
  struct UnitState {
    uint8_t* place = nullptr;
    size_t done = 0;
    bool ready = false;
  };

  bool Allocate(size_t size, size_t& position);
  void Read();

  const Model& model_;
  uint8_t* ring_;
  size_t ring_size_;
  int thread_count_;
  size_t chunk_;
  std::vector<std::thread> threads_;
  std::mutex mutex_;
  std::condition_variable ready_;
  std::condition_variable space_;
  std::vector<UnitState> states_;
  std::deque<std::pair<size_t, size_t>> live_;  // Ring ranges [start, end) in unit order.
  int next_allocation_ = 0;
  int current_ = -1;
  size_t current_next_ = 0;
  int released_ = 0;
  bool stopping_ = false;
  std::string error_;
};

}  // namespace sstk::erase
