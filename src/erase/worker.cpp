// The OSOR-FLUX Phase II pipeline: Pillow-exact preparation, VAE encode, one FLUX Fill pass at t = 400 with the OSOR
// head, a latent composite with the predicted alpha, VAE decode, and the result sized back. The weights stream: several
// threads read the file into a bounded ring, and on a card an uploader thread copies each block into a few slots while
// the one before computes.
//
// The worker stays loaded between erases. Once started it puts the model's head on the device and the next erase's
// first blocks into the ring and the slots, and waits; after each erase it starts them coming in again.
#include "sstk/erase/worker.h"

#include "sstk/base/platform.h"
#include "sstk/config/erase.h"
#include "sstk/erase/client.h"
#include "sstk/erase/flux.h"
#include "sstk/erase/protocol.h"
#include "sstk/erase/resize.h"
#include "sstk/erase/vae.h"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <random>
#include <thread>

namespace sstk {

namespace erase {

namespace {

constexpr int kMaxRequestSide = 16384;
constexpr int kGraphNodes = 4096;
constexpr int kVaeGraphNodes = 8192;
constexpr float kEncodedProgress = 0.1f;
constexpr float kTransformedProgress = 0.9f;

HANDLE g_output = nullptr;

bool ReadAll(HANDLE handle, void* data, size_t size) {
  auto* bytes = static_cast<uint8_t*>(data);
  while (size > 0) {
    DWORD read = 0;
    if (!ReadFile(handle, bytes, static_cast<DWORD>(std::min<size_t>(size, size_t{1} << 20)), &read, nullptr) || read == 0) return false;
    bytes += read;
    size -= read;
  }
  return true;
}

void WriteAll(const void* data, size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  while (size > 0) {
    DWORD written = 0;
    const DWORD chunk = static_cast<DWORD>(std::min<size_t>(size, size_t{1} << 20));
    SSTK_ERASE_CHECK(WriteFile(g_output, bytes, chunk, &written, nullptr) && written > 0, "the editor went away");
    bytes += written;
    size -= written;
  }
}

void Send(EraseRecord kind, float progress, int width = 0, int height = 0) {
  const EraseRecordHeader record{kind, progress, width, height};
  WriteAll(&record, sizeof(record));
}

void Log(ggml_log_level level, const char* text, void*) {
  if (level != GGML_LOG_LEVEL_WARN && level != GGML_LOG_LEVEL_ERROR) return;
  std::string line = text;
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
  if (!line.empty()) Trace("erase worker: ggml: %s", line.c_str());
}

int PhysicalCores() {
  DWORD length = 0;
  GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &length);
  std::vector<uint8_t> buffer(length);
  auto* first = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data());
  if (!GetLogicalProcessorInformationEx(RelationProcessorCore, first, &length)) {
    return static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
  }
  int cores = 0;
  for (DWORD offset = 0; offset < length;) {
    ++cores;
    offset += reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data() + offset)->Size;
  }
  return std::max(1, cores);
}

// Rounded to bfloat16, nearest even, as torch's .to(bfloat16).
float Bf16(float x) {
  uint32_t u = 0;
  std::memcpy(&u, &x, 4);
  u += 0x7FFF + ((u >> 16) & 1);
  u &= 0xFFFF0000u;
  std::memcpy(&x, &u, 4);
  return x;
}

// diffusers get_timestep_embedding(t, 256, flip_sin_to_cos=True, downscale_freq_shift=0) in fp32, then bf16.
std::vector<float> TimestepProjection(float t) {
  constexpr int kHalf = 128;
  std::vector<float> out(2 * kHalf);
  const float c = static_cast<float>(-std::log(10000.0));
  for (int j = 0; j < kHalf; ++j) {
    const float e = std::exp(c * static_cast<float>(j) / static_cast<float>(kHalf));
    const float angle = t * e;
    out[j] = Bf16(std::cos(angle));
    out[kHalf + j] = Bf16(std::sin(angle));
  }
  return out;
}

// torch.randn on a CPU generator: mt19937, 24-bit uniforms, Box-Muller in blocks of 16. The same on every machine.
class TorchRandom {
 public:
  explicit TorchRandom(uint64_t seed) : engine_(static_cast<uint32_t>(seed)) {}

  void Fill(float* d, size_t n) {
    for (size_t i = 0; i < n; ++i) d[i] = Uniform();
    for (size_t i = 0; i + 16 <= n; i += 16) Normal16(d + i);
    if (n % 16 != 0) {
      float* e = d + n - 16;
      for (int j = 0; j < 16; ++j) e[j] = Uniform();
      Normal16(e);
    }
  }

 private:
  float Uniform() { return static_cast<float>(static_cast<double>(engine_() & ((1u << 24) - 1)) * (1.0 / 16777216.0)); }

  static void Normal16(float* d) {
    for (int j = 0; j < 8; ++j) {
      const float u1 = 1 - d[j], u2 = d[j + 8];
      const float r = std::sqrt(-2 * std::log(u1));
      const float theta = static_cast<float>(2.0f * 3.14159265358979323846 * u2);
      d[j] = r * std::cos(theta);
      d[j + 8] = r * std::sin(theta);
    }
  }

  std::mt19937 engine_;
};

struct Graph {
  explicit Graph(size_t nodes = kGraphNodes) {
    ggml_init_params params = {ggml_tensor_overhead() * nodes + ggml_graph_overhead_custom(nodes, false), nullptr, true};
    context = ggml_init(params);
    graph = ggml_new_graph_custom(context, nodes, false);
  }
  ~Graph() { ggml_free(context); }
  Graph(const Graph&) = delete;
  Graph& operator=(const Graph&) = delete;

  ggml_context* context = nullptr;
  ggml_cgraph* graph = nullptr;
};

void CheckOperations(ggml_backend_t backend, ggml_cgraph* graph, const char* what) {
  for (int i = 0; i < ggml_graph_n_nodes(graph); ++i) {
    ggml_tensor* node = ggml_graph_node(graph, i);
    SSTK_ERASE_CHECK(ggml_backend_supports_op(backend, node), "%s: %s on %s is not supported by %s", what, ggml_op_desc(node),
                     ggml_type_name(node->type), ggml_backend_name(backend));
  }
}

void Allocate(ggml_backend_t backend, ggml_gallocr_t allocator, ggml_cgraph* graph, const char* what, bool check) {
  SSTK_ERASE_CHECK(ggml_gallocr_alloc_graph(allocator, graph), "%s: out of device memory", what);
  if (check) CheckOperations(backend, graph, what);
}

void Compute(ggml_backend_t backend, ggml_cgraph* graph, const char* what) {
  SSTK_ERASE_CHECK(ggml_backend_graph_compute(backend, graph) == GGML_STATUS_SUCCESS, "%s: compute failed", what);
}

bool FlashSupported(ggml_backend_t backend, int64_t head_dim, int64_t heads, int64_t tokens) {
  ggml_init_params params = {ggml_tensor_overhead() * 8, nullptr, true};
  ggml_context* context = ggml_init(params);
  ggml_tensor* q = ggml_new_tensor_3d(context, GGML_TYPE_F32, head_dim, tokens, heads);
  ggml_tensor* k = ggml_new_tensor_3d(context, GGML_TYPE_F16, head_dim, tokens, heads);
  ggml_tensor* v = ggml_new_tensor_3d(context, GGML_TYPE_F16, head_dim, tokens, heads);
  ggml_tensor* o = ggml_flash_attn_ext(context, q, k, v, nullptr, 1.0f, 0.0f, 0.0f);
  ggml_prec_set_acc(o, GGML_PREC_F32);
  const bool supported = ggml_backend_supports_op(backend, o);
  ggml_free(context);
  return supported;
}

// x [c, h, w] (latent layout) <-> packed [h/2 * w/2, c * 4].
void Pack(const float* x, int c, int h, int w, float* out, int stride, int offset) {
  for (int i = 0; i < h / 2; ++i) {
    for (int j = 0; j < w / 2; ++j) {
      float* o = out + static_cast<size_t>(i * (w / 2) + j) * stride + offset;
      for (int ch = 0; ch < c; ++ch) {
        for (int dy = 0; dy < 2; ++dy) {
          for (int dx = 0; dx < 2; ++dx) o[ch * 4 + dy * 2 + dx] = x[(static_cast<size_t>(ch) * h + 2 * i + dy) * w + 2 * j + dx];
        }
      }
    }
  }
}

void Unpack(const float* in, int stride, int offset, int c, int h, int w, float* x) {
  for (int i = 0; i < h / 2; ++i) {
    for (int j = 0; j < w / 2; ++j) {
      const float* p = in + static_cast<size_t>(i * (w / 2) + j) * stride + offset;
      for (int ch = 0; ch < c; ++ch) {
        for (int dy = 0; dy < 2; ++dy) {
          for (int dx = 0; dx < 2; ++dx) x[(static_cast<size_t>(ch) * h + 2 * i + dy) * w + 2 * j + dx] = p[ch * 4 + dy * 2 + dx];
        }
      }
    }
  }
}

// F.interpolate(mode="bilinear", align_corners=False) in fp32.
std::vector<float> UpsampleBilinear(const std::vector<float>& in, int ih, int iw, int oh, int ow) {
  std::vector<float> out(static_cast<size_t>(oh) * ow);
  const float sh = static_cast<float>(ih) / static_cast<float>(oh), sw = static_cast<float>(iw) / static_cast<float>(ow);
  for (int y = 0; y < oh; ++y) {
    float sy = sh * (static_cast<float>(y) + 0.5f) - 0.5f;
    if (sy < 0) sy = 0;
    const int y0 = static_cast<int>(sy), yp = y0 < ih - 1 ? 1 : 0;
    const float ly = sy - static_cast<float>(y0), hy = 1.0f - ly;
    for (int x = 0; x < ow; ++x) {
      float sx = sw * (static_cast<float>(x) + 0.5f) - 0.5f;
      if (sx < 0) sx = 0;
      const int x0 = static_cast<int>(sx), xp = x0 < iw - 1 ? 1 : 0;
      const float lx = sx - static_cast<float>(x0), hx = 1.0f - lx;
      const float* r0 = &in[static_cast<size_t>(y0) * iw];
      const float* r1 = &in[static_cast<size_t>(y0 + yp) * iw];
      out[static_cast<size_t>(y) * ow + x] = hy * (hx * r0[x0] + lx * r0[x0 + xp]) + ly * (hx * r1[x0] + lx * r1[x0 + xp]);
    }
  }
  return out;
}

// The card with the most memory, a discrete one first, else the processor.
ggml_backend_dev_t PickDevice() {
  const size_t count = ggml_backend_dev_count();
  ggml_backend_dev_t best = nullptr;
  size_t best_memory = 0;
  for (const enum ggml_backend_dev_type type : {GGML_BACKEND_DEVICE_TYPE_GPU, GGML_BACKEND_DEVICE_TYPE_IGPU}) {
    for (size_t i = 0; i < count; ++i) {
      ggml_backend_dev_t device = ggml_backend_dev_get(i);
      if (ggml_backend_dev_type(device) != type) continue;
      size_t free_memory = 0, total_memory = 0;
      ggml_backend_dev_memory(device, &free_memory, &total_memory);
      if (best == nullptr || total_memory > best_memory) {
        best = device;
        best_memory = total_memory;
      }
    }
    if (best != nullptr) return best;
  }
  return ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU);
}

uint8_t* BaseOf(ggml_backend_buffer_t buffer) { return static_cast<uint8_t*>(ggml_backend_buffer_get_base(buffer)); }

// Seconds since the worker started, for the trace.
double Since() {
  FILETIME created{}, exited{}, kernel{}, user{}, now{};
  GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
  GetSystemTimePreciseAsFileTime(&now);
  const auto ticks = [](const FILETIME& time) { return static_cast<double>(static_cast<uint64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime); };
  return (ticks(now) - ticks(created)) * 1e-7;
}

// What lasts from one erase to the next: the device with the model's head on it, the reader, and on a card the slots
// the next erase's blocks are already coming into.
class Worker {
 public:
  explicit Worker(bool cpu_only);
  Worker(const Worker&) = delete;
  Worker& operator=(const Worker&) = delete;

  void Serve();  // Until the editor lets it go.

 private:
  void Reserve();
  void Arm(bool again);
  void Disarm();
  void Erase(const Raster& image, const Raster& mask);

  Model model_;
  uint8_t* ring_ = nullptr;
  size_t ring_size_ = 0;
  std::unique_ptr<RingReader> reader_;
  ggml_backend_dev_t device_ = nullptr;
  ggml_backend_t backend_ = nullptr;
  bool on_cpu_ = false;
  ggml_backend_buffer_type_t buffer_type_ = nullptr;
  ggml_backend_buffer_t head_buffer_ = nullptr;
  ggml_backend_buffer_t ring_buffer_ = nullptr;  // On the processor, the blocks are used where they lie in the ring.
  FluxOptions options_;
  int blocks_ = 0;
  size_t slot_size_ = 0;
  // The transformer's activations, kept between erases at the size the largest picture needs, as a fresh buffer makes
  // the first block of each kind several times slower.
  ggml_gallocr_t transformer_ = nullptr;

  std::vector<ggml_backend_buffer_t> slots_;
  std::vector<ggml_tensor*> slot_blobs_;
  ggml_context* slot_context_ = nullptr;
  int slot_count_ = 0;
  std::mutex mutex_;
  std::condition_variable changed_;
  std::vector<char> ready_;
  int computed_ = -1;
  std::thread uploader_;
};

Worker::Worker(bool cpu_only) {
  // The weights start streaming at once.
  ggml_backend_load_all_from_path(Utf8(EraseRuntimeDirectory()).c_str());
  model_.Open(EraseModelPath());
  const size_t largest = std::max(model_.units[0].size, model_.LargestBlock());
  ring_size_ = std::max(config::kEraseHostRingBytes, 2 * largest);
  ring_size_ = (ring_size_ + 4095) & ~size_t{4095};
  ring_ = static_cast<uint8_t*>(VirtualAlloc(nullptr, ring_size_, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  SSTK_ERASE_CHECK(ring_ != nullptr, "cannot set aside %.2f GiB for the weights", static_cast<double>(ring_size_) / 1073741824.0);
  reader_ = std::make_unique<RingReader>(model_, ring_, ring_size_, config::kEraseReadThreads, config::kEraseReadChunk);
  reader_->Start();

  device_ = cpu_only ? ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU) : PickDevice();
  backend_ = ggml_backend_dev_init(device_, nullptr);
  if (backend_ == nullptr && ggml_backend_dev_type(device_) != GGML_BACKEND_DEVICE_TYPE_CPU) {
    Trace("erase worker: %s did not start, using the processor", ggml_backend_dev_name(device_));
    device_ = ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU);
    backend_ = ggml_backend_dev_init(device_, nullptr);
  }
  SSTK_ERASE_CHECK(backend_ != nullptr, "cannot start %s", ggml_backend_dev_name(device_));
  on_cpu_ = ggml_backend_dev_type(device_) == GGML_BACKEND_DEVICE_TYPE_CPU;
  if (on_cpu_) {
    // Hours of work for the processor are not the user's to wait on with every other program.
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    const auto set_threads = reinterpret_cast<ggml_backend_set_n_threads_t>(
        ggml_backend_reg_get_proc_address(ggml_backend_dev_backend_reg(device_), "ggml_backend_set_n_threads"));
    if (set_threads != nullptr) set_threads(backend_, PhysicalCores());
  }
  Trace("erase worker: %.3fs %s (%s)", Since(), ggml_backend_dev_name(device_), ggml_backend_dev_description(device_));
  Send(EraseRecord::kStarted, 0.0f, on_cpu_ ? 0 : 1);

  options_.heads = model_.heads;
  options_.head_dim = model_.head_dim;
  options_.dim = options_.heads * options_.head_dim;
  options_.lora_scaling = model_.lora_scaling;
  options_.fp8_through_fp16 = on_cpu_;
  // On a card, fp8 rows widened by get_rows meet its fp16 tensor-core products, twice as fast as its fused fp8 kernel.
  options_.fp8_through_rows = !on_cpu_;
  blocks_ = model_.double_blocks + model_.single_blocks;
  slot_size_ = (model_.LargestBlock() + (size_t{1} << 20) + 4095) & ~size_t{4095};

  // The head's weights go to the device for as long as the worker lasts.
  buffer_type_ = ggml_backend_get_default_buffer_type(backend_);
  const Unit& head = model_.units[0];
  head_buffer_ = ggml_backend_buft_alloc_buffer(buffer_type_, head.size);
  SSTK_ERASE_CHECK(head_buffer_ != nullptr, "cannot allocate %.0f MiB for the head", static_cast<double>(head.size) / 1048576.0);
  {
    ggml_init_params params = {ggml_tensor_overhead(), nullptr, true};
    ggml_context* context = ggml_init(params);
    ggml_tensor* blob = ggml_new_tensor_1d(context, GGML_TYPE_I8, static_cast<int64_t>(head.size));
    SSTK_ERASE_CHECK(ggml_backend_tensor_alloc(head_buffer_, blob, BaseOf(head_buffer_)) == GGML_STATUS_SUCCESS, "cannot place the head");
    uint8_t* source = reader_->Get(0);
    BindUnit(head, head_buffer_, BaseOf(head_buffer_));
    ggml_backend_tensor_set(blob, source, 0, head.size);
    reader_->Release(0);
    ggml_free(context);
  }
  if (on_cpu_) ring_buffer_ = ggml_backend_cpu_buffer_from_ptr(ring_, ring_size_);
  Arm(false);
  Trace("erase worker: %.3fs loaded, %d slots", Since(), slot_count_);
}

// The activations of the largest picture, measured on the stage graphs with the blocks' weights placed anywhere, as
// nothing is read from them.
void Worker::Reserve() {
  transformer_ = ggml_gallocr_new(buffer_type_);
  const Unit& head = model_.units[0];
  const int side = config::kEraseLongestSide / 16;
  const int image_tokens = side * side;
  const int text_tokens = static_cast<int>(head.Get("prompt.embeds")->ne[1]);
  FluxOptions options = options_;
  options.flash_attention = FlashSupported(backend_, options.head_dim, options.heads, text_tokens + image_tokens);
  FluxState state;
  state.Init(backend_, options, text_tokens, image_tokens);
  options.iota = state.iota;
  for (const int probe : {0, model_.double_blocks}) {
    const Unit& unit = model_.units[1 + static_cast<size_t>(probe)];
    BindUnit(unit, head_buffer_, BaseOf(head_buffer_));
    Graph g;
    if (probe == 0) {
      FluxDouble(g.context, g.graph, unit, state, options);
    } else {
      FluxSingle(g.context, g.graph, unit, state, options);
    }
    SSTK_ERASE_CHECK(ggml_gallocr_reserve(transformer_, g.graph), "out of device memory for the transformer");
    for (const auto& entry : unit.tensors) {
      entry.second->buffer = nullptr;
      entry.second->data = nullptr;
      entry.second->extra = nullptr;
    }
  }
  {
    Graph g;
    FluxHeadOut(g.context, g.graph, head, state, options);
    SSTK_ERASE_CHECK(ggml_gallocr_reserve(transformer_, g.graph), "out of device memory for the transformer's output");
  }
  {
    Graph g;
    ggml_tensor* hidden_in = ggml_new_tensor_2d(g.context, GGML_TYPE_F32, 384, image_tokens);
    ggml_tensor* timestep_in = ggml_new_tensor_1d(g.context, GGML_TYPE_F32, 256);
    ggml_tensor* guidance_in = ggml_new_tensor_1d(g.context, GGML_TYPE_F32, 256);
    FluxHeadIn(g.context, g.graph, head, state, options, hidden_in, timestep_in, guidance_in);
    SSTK_ERASE_CHECK(ggml_gallocr_reserve(transformer_, g.graph), "out of device memory for the transformer's input");
  }
  state.Free();
}

// The next erase's blocks start coming in at once: read into the ring and, on a card, uploaded into as many slots as
// fit beside what an erase works in, where they wait for it.
void Worker::Arm(bool again) {
  if (again) reader_->Restart(1);
  if (transformer_ == nullptr) Reserve();
  if (on_cpu_) return;
  size_t free_memory = 0, total_memory = 0;
  ggml_backend_dev_memory(device_, &free_memory, &total_memory);
  const double spare = static_cast<double>(free_memory) - static_cast<double>(config::kEraseCardReserve) - static_cast<double>(config::kEraseCardWorking);
  const int fit = static_cast<int>(std::max(0.0, spare / static_cast<double>(slot_size_)));
  const int count = std::clamp(std::min(fit, config::kEraseMaxCardSlots), 1, blocks_);
  for (int s = 0; s < count; ++s) {
    ggml_backend_buffer_t buffer = ggml_backend_buft_alloc_buffer(buffer_type_, slot_size_);
    if (buffer == nullptr) break;
    slots_.push_back(buffer);
  }
  SSTK_ERASE_CHECK(!slots_.empty(), "cannot allocate a %.0f MiB slot", static_cast<double>(slot_size_) / 1048576.0);
  slot_count_ = static_cast<int>(slots_.size());
  ggml_init_params params = {ggml_tensor_overhead() * slots_.size(), nullptr, true};
  slot_context_ = ggml_init(params);
  for (ggml_backend_buffer_t buffer : slots_) {
    ggml_tensor* blob = ggml_new_tensor_1d(slot_context_, GGML_TYPE_I8, static_cast<int64_t>(slot_size_));
    SSTK_ERASE_CHECK(ggml_backend_tensor_alloc(buffer, blob, BaseOf(buffer)) == GGML_STATUS_SUCCESS, "cannot place a slot");
    slot_blobs_.push_back(blob);
  }
  ready_.assign(static_cast<size_t>(blocks_), 0);
  computed_ = -1;
  uploader_ = std::thread([this] {
    for (int i = 0; i < blocks_; ++i) {
      const Unit& unit = model_.units[1 + static_cast<size_t>(i)];
      uint8_t* source = reader_->Get(1 + i);
      {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [&] { return computed_ >= i - slot_count_; });
      }
      const size_t s = static_cast<size_t>(i % slot_count_);
      BindUnit(unit, slots_[s], BaseOf(slots_[s]));
      ggml_backend_tensor_set(slot_blobs_[s], source, 0, unit.size);
      reader_->Release(1 + i);
      {
        std::lock_guard lock(mutex_);
        ready_[static_cast<size_t>(i)] = 1;
      }
      changed_.notify_all();
    }
  });
}

// The slots go before the decoder, which needs the room.
void Worker::Disarm() {
  if (uploader_.joinable()) uploader_.join();
  for (ggml_backend_buffer_t buffer : slots_) ggml_backend_buffer_free(buffer);
  slots_.clear();
  slot_blobs_.clear();
  if (slot_context_ != nullptr) ggml_free(slot_context_);
  slot_context_ = nullptr;
}

void Worker::Serve() {
  HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
  for (;;) {
    EraseRequestHeader request;
    if (!ReadAll(input, &request, sizeof(request))) return;
    SSTK_ERASE_CHECK(request.magic == kEraseMagic && request.width > 0 && request.height > 0 && request.width <= kMaxRequestSide &&
                         request.height <= kMaxRequestSide,
                     "the request is not valid");
    const size_t pixels = static_cast<size_t>(request.width) * request.height;
    Raster image{request.width, request.height, 3, std::vector<uint8_t>(pixels * 3)};
    Raster mask{request.width, request.height, 1, std::vector<uint8_t>(pixels)};
    SSTK_ERASE_CHECK(ReadAll(input, image.pixels.data(), image.pixels.size()) && ReadAll(input, mask.pixels.data(), mask.pixels.size()),
                     "the request ended early");
    for (uint8_t& value : mask.pixels) value = value != 0 ? 255 : 0;
    Erase(image, mask);
    // The next erase's weights start coming in only once the editor has shown this one, so that its light has the
    // card to itself meanwhile, unless another erase is asked for first.
    const double until = Since() + config::kEraseRearmDelay;
    for (DWORD waiting = 0; Since() < until; Sleep(20)) {
      if (!PeekNamedPipe(input, nullptr, 0, nullptr, &waiting, nullptr) || waiting > 0) break;
    }
    Arm(true);
  }
}

void Worker::Erase(const Raster& image, const Raster& mask) {
  const double started = Since();
  const Unit& head = model_.units[0];

  // Prepared as Pillow would.
  int nw = image.width, nh = image.height;
  if (std::max(nw, nh) > config::kEraseLongestSide) {
    const double s = config::kEraseLongestSide / static_cast<double>(std::max(nw, nh));
    nw = std::max(1, static_cast<int>(nw * s));
    nh = std::max(1, static_cast<int>(nh * s));
  }
  nw = std::max(16, nw / 16 * 16);
  nh = std::max(16, nh / 16 * 16);
  const Raster picture = Resize(image, nw, nh, Filter::kBicubic);
  const Raster area = Resize(mask, nw, nh, Filter::kNearest);
  const int h8 = nh / 8, w8 = nw / 8, pw = w8 / 2, image_tokens = (h8 / 2) * pw, latent = model_.latent_channels;
  const int text_tokens = static_cast<int>(head.Get("prompt.embeds")->ne[1]);
  FluxOptions options = options_;
  options.flash_attention = FlashSupported(backend_, options.head_dim, options.heads, text_tokens + image_tokens);

  std::vector<float> eps(static_cast<size_t>(latent) * h8 * w8), noise(static_cast<size_t>(image_tokens) * 64);
  TorchRandom random(config::kEraseSeed);
  random.Fill(eps.data(), eps.size());
  random.Fill(noise.data(), noise.size());

  FluxState state;
  state.Init(backend_, options, text_tokens, image_tokens);
  state.UploadRope(model_.axes, pw);
  options.iota = state.iota;

  std::vector<float> moments(static_cast<size_t>(2) * latent * h8 * w8);
  {
    Graph encode(kVaeGraphNodes);
    ggml_tensor* encode_in = ggml_new_tensor_3d(encode.context, GGML_TYPE_F32, nw, nh, 3);
    ggml_set_input(encode_in);
    ggml_tensor* encode_out = VaeEncode(encode.context, head, model_, encode_in);
    ggml_set_output(encode_out);
    ggml_build_forward_expand(encode.graph, encode_out);
    ggml_gallocr_t encode_allocator = ggml_gallocr_new(buffer_type_);
    Allocate(backend_, encode_allocator, encode.graph, "VAE encode", true);
    const size_t plane = static_cast<size_t>(nw) * nh;
    std::vector<float> x(3 * plane);
    for (int c = 0; c < 3; ++c) {
      for (size_t p = 0; p < plane; ++p) {
        x[static_cast<size_t>(c) * plane + p] = static_cast<float>(picture.pixels[p * 3 + c]) / 255.0f * 2.0f - 1.0f;
      }
    }
    ggml_backend_tensor_set(encode_in, x.data(), 0, x.size() * sizeof(float));
    Compute(backend_, encode.graph, "VAE encode");
    ggml_backend_tensor_get(encode_out, moments.data(), 0, moments.size() * sizeof(float));
    ggml_gallocr_free(encode_allocator);
  }
  Trace("erase worker: %.3fs encoded %dx%d (%d tokens)", Since() - started, nw, nh, image_tokens);
  Send(EraseRecord::kProgress, kEncodedProgress);

  // Latents, mask, and the noisy input.
  const float vae_scale = model_.vae_scale, vae_shift = model_.vae_shift;
  const size_t latent_size = static_cast<size_t>(latent) * h8 * w8;
  std::vector<float> latents(latent_size);
  for (size_t i = 0; i < latent_size; ++i) {
    const float log_variance = std::min(20.0f, std::max(-30.0f, moments[latent_size + i]));
    latents[i] = (moments[i] + std::exp(0.5f * log_variance) * eps[i] - vae_shift) * vae_scale;
  }
  std::vector<float> mask64(static_cast<size_t>(64) * h8 * w8);
  for (int py = 0; py < 8; ++py) {
    for (int px = 0; px < 8; ++px) {
      for (int y = 0; y < h8; ++y) {
        for (int x = 0; x < w8; ++x) {
          mask64[(static_cast<size_t>(py * 8 + px) * h8 + y) * w8 + x] =
              Bf16(static_cast<float>(area.pixels[static_cast<size_t>(8 * y + py) * nw + 8 * x + px]) / 255.0f);
        }
      }
    }
  }
  const float t = static_cast<float>(config::kEraseTimestep) / 1000.0f;
  const float keep = static_cast<float>(1.0 - config::kEraseTimestep / 1000.0);
  std::vector<float> hidden(static_cast<size_t>(image_tokens) * 384), packed(static_cast<size_t>(image_tokens) * 64),
      noisy(static_cast<size_t>(image_tokens) * 64);
  Pack(latents.data(), latent, h8, w8, packed.data(), 64, 0);
  for (size_t i = 0; i < noisy.size(); ++i) noisy[i] = keep * packed[i] + t * noise[i];
  Pack(mask64.data(), 64, h8, w8, hidden.data(), 384, 128);
  for (int token = 0; token < image_tokens; ++token) {
    std::memcpy(&hidden[static_cast<size_t>(token) * 384], &noisy[static_cast<size_t>(token) * 64], 64 * sizeof(float));
    std::memcpy(&hidden[static_cast<size_t>(token) * 384 + 64], &packed[static_cast<size_t>(token) * 64], 64 * sizeof(float));
  }
  const float t_bf = Bf16(t);
  const std::vector<float> timestep = TimestepProjection(Bf16(t_bf * 1000.0f));
  const std::vector<float> guidance = TimestepProjection(Bf16(Bf16(config::kEraseGuidance) * 1000.0f));

  ggml_gallocr_t allocator = transformer_;
  {
    Graph g;
    ggml_tensor* hidden_in = ggml_new_tensor_2d(g.context, GGML_TYPE_F32, 384, image_tokens);
    ggml_tensor* timestep_in = ggml_new_tensor_1d(g.context, GGML_TYPE_F32, 256);
    ggml_tensor* guidance_in = ggml_new_tensor_1d(g.context, GGML_TYPE_F32, 256);
    ggml_set_input(hidden_in);
    ggml_set_input(timestep_in);
    ggml_set_input(guidance_in);
    FluxHeadIn(g.context, g.graph, head, state, options, hidden_in, timestep_in, guidance_in);
    Allocate(backend_, allocator, g.graph, "transformer input", true);
    ggml_backend_tensor_set(hidden_in, hidden.data(), 0, hidden.size() * sizeof(float));
    ggml_backend_tensor_set(timestep_in, timestep.data(), 0, timestep.size() * sizeof(float));
    ggml_backend_tensor_set(guidance_in, guidance.data(), 0, guidance.size() * sizeof(float));
    Compute(backend_, g.graph, "transformer input");
  }

  const double blocks_from = Since();
  double weights_waited = 0.0;
  for (int i = 0; i < blocks_; ++i) {
    const Unit& unit = model_.units[1 + static_cast<size_t>(i)];
    if (on_cpu_) {
      BindUnit(unit, ring_buffer_, reader_->Get(1 + i));
    } else {
      std::unique_lock lock(mutex_);
      const double waiting = Since();
      changed_.wait(lock, [&] { return ready_[static_cast<size_t>(i)] != 0; });
      weights_waited += Since() - waiting;
    }
    Graph g;
    if (i < model_.double_blocks) {
      FluxDouble(g.context, g.graph, unit, state, options);
    } else {
      FluxSingle(g.context, g.graph, unit, state, options);
    }
    Allocate(backend_, allocator, g.graph, unit.name.c_str(), i == 0 || i == model_.double_blocks);
    Compute(backend_, g.graph, unit.name.c_str());
    if (on_cpu_) {
      reader_->Release(1 + i);
    } else {
      {
        std::lock_guard lock(mutex_);
        computed_ = i;
      }
      changed_.notify_all();
    }
    Send(EraseRecord::kProgress,
         kEncodedProgress + (kTransformedProgress - kEncodedProgress) * static_cast<float>(i + 1) / static_cast<float>(blocks_));
  }

  std::vector<float> out(static_cast<size_t>(image_tokens) * 68);
  {
    Graph g;
    ggml_tensor* o = FluxHeadOut(g.context, g.graph, head, state, options);
    Allocate(backend_, allocator, g.graph, "transformer output", true);
    Compute(backend_, g.graph, "transformer output");
    ggml_backend_tensor_get(o, out.data(), 0, out.size() * sizeof(float));
  }
  Trace("erase worker: %.3fs transformed, blocks %.2fs, waited for weights %.2fs", Since() - started, Since() - blocks_from, weights_waited);
  state.Free();
  Disarm();

  // Velocity to clean latents, alpha, and the latent composite.
  std::vector<float> clean(static_cast<size_t>(image_tokens) * 64);
  for (size_t token = 0; token < static_cast<size_t>(image_tokens); ++token) {
    for (size_t f = 0; f < 64; ++f) clean[token * 64 + f] = noisy[token * 64 + f] - t_bf * out[token * 68 + f];
  }
  std::vector<float> predicted(latent_size), alpha(static_cast<size_t>(h8) * w8);
  Unpack(clean.data(), 64, 0, latent, h8, w8, predicted.data());
  Unpack(out.data(), 68, 64, 1, h8, w8, alpha.data());
  for (float& a : alpha) a = 1.0f / (1.0f + std::exp(-a));
  std::vector<float> composite(latent_size);
  for (size_t i = 0; i < latent_size; ++i) {
    const float a = alpha[i % alpha.size()];
    composite[i] = (predicted[i] / vae_scale + vae_shift) * a + (latents[i] / vae_scale + vae_shift) * (1.0f - a);
  }

  std::vector<float> decoded(static_cast<size_t>(3) * nw * nh);
  {
    Graph g(kVaeGraphNodes);
    ggml_tensor* z = ggml_new_tensor_3d(g.context, GGML_TYPE_F32, w8, h8, latent);
    ggml_set_input(z);
    ggml_tensor* y = VaeDecode(g.context, head, model_, z);
    ggml_set_output(y);
    ggml_build_forward_expand(g.graph, y);
    ggml_gallocr_t decode_allocator = ggml_gallocr_new(buffer_type_);
    // Where the card is short of room, the transformer's activations make way, and are reserved again after.
    if (!ggml_gallocr_reserve(decode_allocator, g.graph) && transformer_ != nullptr) {
      ggml_gallocr_free(transformer_);
      transformer_ = nullptr;
      ggml_gallocr_free(decode_allocator);
      decode_allocator = ggml_gallocr_new(buffer_type_);
    }
    Allocate(backend_, decode_allocator, g.graph, "VAE decode", true);
    ggml_backend_tensor_set(z, composite.data(), 0, composite.size() * sizeof(float));
    Compute(backend_, g.graph, "VAE decode");
    ggml_backend_tensor_get(y, decoded.data(), 0, decoded.size() * sizeof(float));
    ggml_gallocr_free(decode_allocator);
  }
  Trace("erase worker: %.3fs decoded", Since() - started);

  const size_t plane = static_cast<size_t>(nw) * nh;
  Raster result{nw, nh, 3, std::vector<uint8_t>(plane * 3)};
  for (int c = 0; c < 3; ++c) {
    for (size_t p = 0; p < plane; ++p) {
      const float v = std::min(1.0f, std::max(0.0f, (decoded[static_cast<size_t>(c) * plane + p] + 1.0f) / 2.0f));
      result.pixels[p * 3 + c] = static_cast<uint8_t>(v * 255.0f);
    }
  }
  const std::vector<float> weights = UpsampleBilinear(alpha, h8, w8, nh, nw);
  Raster weight{nw, nh, 1, std::vector<uint8_t>(plane)};
  for (size_t p = 0; p < plane; ++p) weight.pixels[p] = static_cast<uint8_t>(weights[p] * 255.0f);
  const Raster full = Resize(result, image.width, image.height, Filter::kBicubic);
  const Raster full_weight = Resize(weight, image.width, image.height, Filter::kBilinear);
  Send(EraseRecord::kResult, 1.0f, image.width, image.height);
  WriteAll(full.pixels.data(), full.pixels.size());
  WriteAll(full_weight.pixels.data(), full_weight.pixels.size());
}

}  // namespace

}  // namespace erase

int RunEraseWorker(bool cpu) {
  SetDllDirectoryW(EraseRuntimeDirectory().c_str());
  // A process without a window is one Windows may slow down to save power, which would starve the card of work.
  PROCESS_POWER_THROTTLING_STATE throttling{};
  throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
  throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
  throttling.StateMask = 0;
  SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
  ggml_log_set(erase::Log, nullptr);
  erase::g_output = GetStdHandle(STD_OUTPUT_HANDLE);
  erase::Worker worker(cpu);
  worker.Serve();
  // Its input closed: the editor let it go. Its threads, the card's memory, and the rest go with the process.
  TerminateProcess(GetCurrentProcess(), 0);
  return 0;
}

}  // namespace sstk
