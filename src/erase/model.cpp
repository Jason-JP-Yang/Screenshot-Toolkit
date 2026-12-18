#include "sstk/erase/model.h"

#include "sstk/base/platform.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace sstk::erase {

namespace {

size_t Page(size_t bytes) { return (bytes + 4095) & ~size_t{4095}; }

}  // namespace

std::string Utf8(const std::wstring& text) {
  const int length = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<size_t>(std::max(length, 0)), '\0');
  if (length > 0) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
  return out;
}

void Fail(const char* format, ...) {
  char message[1024];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(message, sizeof(message), format, arguments);
  va_end(arguments);
  Trace("erase worker: %s", message);
  // The card's driver is left to the system, which is quicker and safer than unloading it.
  TerminateProcess(GetCurrentProcess(), 1);
  for (;;) Sleep(INFINITE);
}

ggml_tensor* Unit::Find(const std::string& key) const {
  const auto found = tensors.find(key);
  return found == tensors.end() ? nullptr : found->second;
}

ggml_tensor* Unit::Get(const std::string& key) const {
  ggml_tensor* tensor = Find(key);
  SSTK_ERASE_CHECK(tensor != nullptr, "weight %s.%s is missing from the model", name.c_str(), key.c_str());
  return tensor;
}

void Model::Open(const std::wstring& file) {
  path = file;
  gguf_init_params params = {true, &meta};
  gguf = gguf_init_from_file(Utf8(file).c_str(), params);
  SSTK_ERASE_CHECK(gguf != nullptr, "cannot read the model at %s", Utf8(file).c_str());
  data_offset = gguf_get_data_offset(gguf);
  SSTK_ERASE_CHECK(gguf_get_alignment(gguf) % 4096 == 0, "the model must use 4096-byte alignment");
  WIN32_FILE_ATTRIBUTE_DATA attributes{};
  GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &attributes);
  file_size = (static_cast<size_t>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;

  const auto integer = [&](const char* key, int fallback) {
    const int64_t id = gguf_find_key(gguf, key);
    return id < 0 ? fallback : static_cast<int>(gguf_get_val_u32(gguf, id));
  };
  const auto real = [&](const char* key, float fallback) {
    const int64_t id = gguf_find_key(gguf, key);
    return id < 0 ? fallback : gguf_get_val_f32(gguf, id);
  };
  double_blocks = integer("osor.num_layers", 19);
  single_blocks = integer("osor.num_single_layers", 38);
  heads = integer("osor.num_attention_heads", 24);
  head_dim = integer("osor.attention_head_dim", 128);
  lora_scaling = real("osor.lora_scaling", 1.0f);
  vae_layers = integer("osor.vae.layers_per_block", 2);
  vae_groups = integer("osor.vae.norm_num_groups", 32);
  latent_channels = integer("osor.vae.latent_channels", 16);
  vae_scale = real("osor.vae.scaling_factor", 0.3611f);
  vae_shift = real("osor.vae.shift_factor", 0.1159f);
  if (const int64_t id = gguf_find_key(gguf, "osor.axes_dims_rope"); id >= 0) {
    const auto* values = static_cast<const int32_t*>(gguf_get_arr_data(gguf, id));
    for (int i = 0; i < 3; ++i) axes[i] = values[i];
  }
  if (const int64_t id = gguf_find_key(gguf, "osor.vae.block_out_channels"); id >= 0) {
    vae_levels = static_cast<int>(gguf_get_arr_n(gguf, id));
  }

  const int64_t count = gguf_get_n_tensors(gguf);
  for (int64_t i = 0; i < count; ++i) {
    const std::string full = gguf_get_tensor_name(gguf, i);
    const size_t offset = gguf_get_tensor_offset(gguf, i);
    const size_t size = gguf_get_tensor_size(gguf, i);
    std::string unit_name = "head";
    std::string key = full;
    if (full.rfind("double.", 0) == 0 || full.rfind("single.", 0) == 0) {
      const size_t dot = full.find('.', 7);
      unit_name = full.substr(0, dot);
      key = full.substr(dot + 1);
    }
    if (units.empty() || units.back().name != unit_name) {
      Unit unit;
      unit.name = unit_name;
      unit.offset = offset;
      units.push_back(std::move(unit));
    }
    Unit& unit = units.back();
    unit.tensors[key] = ggml_get_tensor(meta, full.c_str());
    unit.places[key] = offset - unit.offset;
    unit.size = Page(offset + size) - unit.offset;
  }
  SSTK_ERASE_CHECK(static_cast<int>(units.size()) == 1 + double_blocks + single_blocks && units[0].name == "head",
                   "unexpected layout in the model");
}

size_t Model::LargestBlock() const {
  size_t largest = 0;
  for (size_t i = 1; i < units.size(); ++i) largest = std::max(largest, units[i].size);
  return largest;
}

void BindUnit(const Unit& unit, ggml_backend_buffer_t buffer, uint8_t* base) {
  for (const auto& [key, tensor] : unit.tensors) {
    // A block comes back into a different place every erase.
    tensor->buffer = nullptr;
    tensor->data = nullptr;
    tensor->extra = nullptr;
    const ggml_status status = ggml_backend_tensor_alloc(buffer, tensor, base + unit.places.at(key));
    SSTK_ERASE_CHECK(status == GGML_STATUS_SUCCESS, "cannot place %s.%s", unit.name.c_str(), key.c_str());
  }
}

RingReader::RingReader(const Model& model, uint8_t* ring, size_t ring_size, int threads, size_t chunk)
    : model_(model), ring_(ring), ring_size_(ring_size), thread_count_(threads), chunk_(chunk), states_(model.units.size()) {
  for (const Unit& unit : model.units) {
    SSTK_ERASE_CHECK(unit.size <= ring_size, "the ring is smaller than %s", unit.name.c_str());
  }
}

RingReader::~RingReader() { Stop(); }

void RingReader::Start() {
  for (int i = 0; i < thread_count_; ++i) threads_.emplace_back([this] { Read(); });
}

void RingReader::Stop() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
  }
  space_.notify_all();
  ready_.notify_all();
  for (std::thread& thread : threads_) thread.join();
  threads_.clear();
}

void RingReader::Restart(int first) {
  // The threads end by themselves once the last unit is read.
  for (std::thread& thread : threads_) thread.join();
  threads_.clear();
  {
    std::lock_guard lock(mutex_);
    SSTK_ERASE_CHECK(live_.empty() && error_.empty(), "the model was still being read");
    for (size_t i = static_cast<size_t>(first); i < states_.size(); ++i) states_[i] = UnitState{};
    next_allocation_ = first;
    current_ = -1;
    current_next_ = 0;
    released_ = first;
    stopping_ = false;
  }
  Start();
}

bool RingReader::Allocate(size_t size, size_t& position) {
  if (live_.empty()) {
    position = 0;
    return true;
  }
  const size_t head = live_.back().second;
  const size_t tail = live_.front().first;
  if (live_.back().first >= live_.front().first) {  // Not wrapped: [head, end) and [0, tail) are free.
    if (head + size <= ring_size_) {
      position = head;
      return true;
    }
    if (size <= tail) {
      position = 0;
      return true;
    }
    return false;
  }
  if (head + size <= tail) {  // Wrapped: [head, tail) is free.
    position = head;
    return true;
  }
  return false;
}

void RingReader::Read() {
  // Shared for deleting too, so that removing the extension or moving the model is never held up by an erase.
  HANDLE file = CreateFileW(model_.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                            FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_NO_BUFFERING, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    std::lock_guard lock(mutex_);
    error_ = "cannot open the model for reading";
    ready_.notify_all();
    return;
  }
  for (;;) {
    int unit = 0;
    size_t offset = 0;
    size_t length = 0;
    {
      std::unique_lock lock(mutex_);
      for (;;) {
        if (stopping_) {
          CloseHandle(file);
          return;
        }
        if (current_ >= 0 && current_next_ < model_.units[current_].size) {
          unit = current_;
          offset = current_next_;
          length = std::min(chunk_, model_.units[current_].size - current_next_);
          current_next_ += length;
          break;
        }
        if (next_allocation_ == static_cast<int>(model_.units.size())) {
          CloseHandle(file);
          return;
        }
        size_t position = 0;
        if (!Allocate(model_.units[next_allocation_].size, position)) {
          space_.wait(lock);
          continue;
        }
        live_.emplace_back(position, position + model_.units[next_allocation_].size);
        states_[next_allocation_].place = ring_ + position;
        current_ = next_allocation_++;
        current_next_ = 0;
      }
    }
    uint8_t* destination = states_[unit].place + offset;
    size_t total = 0;
    while (total < length) {
      const uint64_t at = model_.data_offset + model_.units[unit].offset + offset + total;
      OVERLAPPED overlapped{};
      overlapped.Offset = static_cast<DWORD>(at);
      overlapped.OffsetHigh = static_cast<DWORD>(at >> 32);
      DWORD got = 0;
      const DWORD want = static_cast<DWORD>(std::min<size_t>(length - total, size_t{1} << 30));
      if (!ReadFile(file, destination + total, want, &got, &overlapped) || got == 0) {
        std::lock_guard lock(mutex_);
        error_ = "cannot read the model (" + std::to_string(GetLastError()) + ")";
        ready_.notify_all();
        CloseHandle(file);
        return;
      }
      total += got;
    }
    {
      std::lock_guard lock(mutex_);
      states_[unit].done += length;
      if (states_[unit].done == model_.units[unit].size) {
        states_[unit].ready = true;
        ready_.notify_all();
      }
    }
  }
}

uint8_t* RingReader::Get(int unit) {
  std::unique_lock lock(mutex_);
  ready_.wait(lock, [&] { return states_[unit].ready || !error_.empty(); });
  SSTK_ERASE_CHECK(error_.empty(), "%s", error_.c_str());
  return states_[unit].place;
}

void RingReader::Release(int unit) {
  {
    std::lock_guard lock(mutex_);
    SSTK_ERASE_CHECK(unit == released_ && !live_.empty(), "units must be released in order");
    live_.pop_front();
    ++released_;
  }
  space_.notify_all();
}

}  // namespace sstk::erase
