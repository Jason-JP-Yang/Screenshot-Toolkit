#include "sstk/extension/model.h"

#include "sstk/base/product.h"
#include "sstk/base/settings.h"
#include "sstk/config/extension.h"
#include "sstk/erase/client.h"
#include "sstk/extension/state.h"

#include <dxgi.h>
#include <winioctl.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <vector>

namespace sstk {

namespace {

constexpr uint64_t kHeaderLimit = uint64_t{256} << 20;
constexpr uint32_t kGgufMagic = 0x46554747;  // "GGUF"
enum GgufType : uint32_t { kU8, kI8, kU16, kI16, kU32, kI32, kF32, kBool, kString, kArray, kU64, kI64, kF64 };

// Reads a file from its start, a megabyte at a time, and stops anything that would reach past the header's limit.
class HeaderReader {
 public:
  explicit HeaderReader(HANDLE file) : file_(file), buffer_(1 << 20) {}

  bool Bytes(void* out, uint64_t count) {
    auto* to = static_cast<uint8_t*>(out);
    while (count > 0) {
      if (at_ == filled_ && !Fill()) return false;
      const size_t take = static_cast<size_t>(std::min<uint64_t>(count, filled_ - at_));
      if (to != nullptr) {
        std::memcpy(to, buffer_.data() + at_, take);
        to += take;
      }
      at_ += take;
      position_ += take;
      count -= take;
    }
    return true;
  }
  template <typename T>
  bool Value(T* out) {
    return Bytes(out, sizeof(T));
  }
  bool Text(std::string* out) {
    uint64_t length = 0;
    if (!Value(&length) || length > (1u << 20)) return false;
    out->resize(static_cast<size_t>(length));
    return Bytes(out->data(), length);
  }
  bool Skip(uint64_t count) { return Bytes(nullptr, count); }
  uint64_t position() const { return position_; }

 private:
  bool Fill() {
    if (position_ >= kHeaderLimit) return false;
    DWORD read = 0;
    if (!ReadFile(file_, buffer_.data(), static_cast<DWORD>(buffer_.size()), &read, nullptr) || read == 0) return false;
    at_ = 0;
    filled_ = read;
    return true;
  }

  HANDLE file_;
  std::vector<uint8_t> buffer_;
  size_t at_ = 0;
  size_t filled_ = 0;
  uint64_t position_ = 0;
};

size_t ScalarSize(uint32_t type) {
  switch (type) {
    case kU8: case kI8: case kBool: return 1;
    case kU16: case kI16: return 2;
    case kU32: case kI32: case kF32: return 4;
    case kU64: case kI64: case kF64: return 8;
    default: return 0;
  }
}

bool SkipValue(HeaderReader& reader, uint32_t type) {
  if (type == kString) {
    std::string ignored;
    return reader.Text(&ignored);
  }
  if (type == kArray) {
    uint32_t items = 0;
    uint64_t count = 0;
    if (!reader.Value(&items) || !reader.Value(&count)) return false;
    if (items == kString) {
      for (uint64_t i = 0; i < count; ++i) {
        if (!SkipValue(reader, kString)) return false;
      }
      return true;
    }
    const size_t size = ScalarSize(items);
    return size > 0 && count <= kHeaderLimit / size && reader.Skip(count * size);
  }
  const size_t size = ScalarSize(type);
  return size > 0 && reader.Skip(size);
}

bool ReadUnsigned(HeaderReader& reader, uint32_t type, uint64_t* out) {
  if (type == kU32 || type == kI32) {
    uint32_t value = 0;
    if (!reader.Value(&value)) return false;
    *out = value;
    return true;
  }
  if (type == kU64 || type == kI64) return reader.Value(out);
  return SkipValue(reader, type);
}

std::wstring Wide(const std::string& text) {
  const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring out(static_cast<size_t>(std::max(length, 0)), L'\0');
  if (length > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length);
  return out;
}

// The blocks the transformer is laid out in, by the name of each of their weights, as erase/model.cpp groups them.
void BlockOf(const std::string& name, const char* prefix, std::set<int>* blocks) {
  const size_t length = std::strlen(prefix);
  if (name.compare(0, length, prefix) == 0) blocks->insert(std::atoi(name.c_str() + length));
}

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring FolderOf(const std::wstring& path) {
  const size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

// The folder itself where it exists, otherwise the nearest folder above it that does.
std::wstring ExistingFolder(std::wstring folder) {
  while (!folder.empty() && !Exists(folder)) {
    const std::wstring up = FolderOf(folder);
    if (up == folder) break;
    folder = up;
  }
  return folder;
}

}  // namespace

ModelCheck CheckModelFile(const std::wstring& path, ModelHeader* header) {
  *header = ModelHeader{};
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN,
                            nullptr);
  if (file == INVALID_HANDLE_VALUE) return ModelCheck::kUnreadable;
  LARGE_INTEGER size{};
  GetFileSizeEx(file, &size);
  header->size = static_cast<uint64_t>(size.QuadPart);
  HeaderReader reader(file);
  const ModelCheck result = [&] {
    uint32_t magic = 0;
    uint32_t version = 0;
    uint64_t tensors = 0;
    uint64_t pairs = 0;
    if (!reader.Value(&magic) || magic != kGgufMagic || !reader.Value(&version) || version != 3 || !reader.Value(&tensors) ||
        !reader.Value(&pairs) || tensors == 0 || tensors > 1000000 || pairs > 100000) {
      return ModelCheck::kNotModel;
    }
    std::string architecture;
    uint64_t alignment = 32;
    uint64_t double_layers = 19;
    uint64_t single_layers = 38;
    for (uint64_t i = 0; i < pairs; ++i) {
      std::string key;
      uint32_t type = 0;
      if (!reader.Text(&key) || !reader.Value(&type)) return ModelCheck::kDamaged;
      bool read = false;
      if (key == "general.architecture" && type == kString) {
        read = reader.Text(&architecture);
      } else if (key == "general.name" && type == kString) {
        std::string name;
        read = reader.Text(&name);
        header->name = Wide(name);
      } else if (key == "general.alignment") {
        read = ReadUnsigned(reader, type, &alignment);
      } else if (key == "osor.num_layers") {
        read = ReadUnsigned(reader, type, &double_layers);
      } else if (key == "osor.num_single_layers") {
        read = ReadUnsigned(reader, type, &single_layers);
      } else if (key == "sstk.eraser.format") {
        uint64_t format = 1;
        read = ReadUnsigned(reader, type, &format);
        header->format = static_cast<int>(std::min<uint64_t>(format, 1000));
      } else {
        read = SkipValue(reader, type);
      }
      if (!read) return ModelCheck::kDamaged;
    }
    if (Wide(architecture) != config::kModelArchitecture || alignment == 0 || alignment % 4096 != 0) return ModelCheck::kNotModel;
    if (header->format > config::kModelFormat) return ModelCheck::kNewer;

    std::set<int> doubles;
    std::set<int> singles;
    uint64_t last = 0;
    for (uint64_t i = 0; i < tensors; ++i) {
      std::string name;
      uint32_t dimensions = 0;
      uint32_t type = 0;
      uint64_t offset = 0;
      if (!reader.Text(&name) || !reader.Value(&dimensions) || dimensions > 4 || !reader.Skip(uint64_t{8} * dimensions) || !reader.Value(&type) ||
          !reader.Value(&offset) || offset % alignment != 0) {
        return ModelCheck::kDamaged;
      }
      BlockOf(name, "double.", &doubles);
      BlockOf(name, "single.", &singles);
      last = std::max(last, offset);
    }
    const uint64_t data = (reader.position() + alignment - 1) / alignment * alignment;
    if (doubles.size() != double_layers || singles.size() != single_layers) return ModelCheck::kNotModel;
    return data + last < header->size ? ModelCheck::kGood : ModelCheck::kDamaged;
  }();
  CloseHandle(file);
  return result;
}

bool IsPinnedModel(const ModelHeader& header) { return header.size == config::kModel.size && header.name == config::kModel.name; }

const wchar_t* ModelCheckText(ModelCheck check) {
  switch (check) {
    case ModelCheck::kUnreadable: return L"That file couldn\x2019t be opened.";
    case ModelCheck::kNotModel: return L"That file isn\x2019t a model for the AI eraser.";
    case ModelCheck::kNewer: return L"That model needs a newer Screenshot Toolkit.";
    case ModelCheck::kDamaged: return L"That model is damaged or incomplete.";
    default: return L"";
  }
}

std::wstring DefaultModelFolder() {
  const std::wstring settings = UserSettingsPath();
  return settings.empty() ? settings : FolderOf(settings) + L"\\" + config::kModelFolder;
}

std::wstring RuntimeDirectory() {
  const std::wstring beside = FolderOf(ExecutablePath()) + L"\\ggml";
  if (Exists(beside + L"\\ggml.dll")) return beside;
  return InstallDirectory() + L"\\ggml";
}

// The installed runtime says its revision in runtime.txt; one put beside a build being worked on is taken by its files.
bool RuntimeInstalled() {
  const std::wstring folder = RuntimeDirectory();
  HANDLE file = CreateFileW((folder + L"\\runtime.txt").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    char text[64] = {};
    DWORD read = 0;
    ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
    CloseHandle(file);
    std::string revision(text, read);
    while (!revision.empty() && (revision.back() == '\r' || revision.back() == '\n' || revision.back() == ' ')) revision.pop_back();
    if (Wide(revision) != config::kRuntimeRevision) return false;
  } else if (_wcsicmp(folder.c_str(), (InstallDirectory() + L"\\ggml").c_str()) == 0) {
    return false;
  }
  for (const config::RuntimeFile& pinned : config::kRuntimeFiles) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW((folder + L"\\" + pinned.name).c_str(), GetFileExInfoStandard, &data)) return false;
    if ((static_cast<uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow) != pinned.size) return false;
  }
  return true;
}

bool ModelUsable(const std::wstring& path) {
  struct Seen {
    std::wstring path;
    uint64_t size = 0;
    FILETIME time{};
    bool good = false;
  };
  static std::mutex lock;
  static Seen seen;
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;
  const uint64_t size = static_cast<uint64_t>(data.nFileSizeHigh) << 32 | data.nFileSizeLow;
  {
    std::lock_guard guard(lock);
    if (seen.path == path && seen.size == size && CompareFileTime(&seen.time, &data.ftLastWriteTime) == 0) return seen.good;
  }
  ModelHeader header;
  const bool good = CheckModelFile(path, &header) == ModelCheck::kGood;
  std::lock_guard guard(lock);
  seen = Seen{path, size, data.ftLastWriteTime, good};
  return good;
}

Extension ExtensionNow() {
  const ModelStatus model = ReadModelStatus();
  const RuntimeStatus runtime = ReadRuntimeStatus();
  const bool fetching = model.state != ModelState::kIdle && model.state != ModelState::kFailed;
  if (fetching || runtime.state == RuntimeState::kDownloading || runtime.state == RuntimeState::kInstalling) return Extension::kWorking;
  const bool has_runtime = RuntimeInstalled();
  const bool has_model = ModelUsable(EraseModelPath());
  if (has_runtime && has_model) return Extension::kReady;
  if (!has_runtime && !has_model) return Extension::kAbsent;
  return has_runtime ? Extension::kModelMissing : Extension::kRuntimeMissing;
}

Volume ExamineVolume(const std::wstring& folder) {
  Volume volume;
  const std::wstring existing = ExistingFolder(folder);
  wchar_t root[MAX_PATH] = {};
  if (existing.empty() || !GetVolumePathNameW(existing.c_str(), root, MAX_PATH)) return volume;
  volume.root = root;
  ULARGE_INTEGER free{};
  if (GetDiskFreeSpaceExW(existing.c_str(), &free, nullptr, nullptr)) volume.free = free.QuadPart;
  wchar_t system[MAX_PATH] = {};
  if (GetVolumeInformationW(root, nullptr, 0, nullptr, nullptr, nullptr, system, MAX_PATH)) volume.fat = _wcsnicmp(system, L"FAT", 3) == 0;
  std::wstring device = volume.root;
  if (device.size() >= 2 && device[1] == L':') {
    device = L"\\\\.\\" + device.substr(0, 2);
    HANDLE handle = CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
      STORAGE_PROPERTY_QUERY query{StorageDeviceSeekPenaltyProperty, PropertyStandardQuery, {0}};
      DEVICE_SEEK_PENALTY_DESCRIPTOR penalty{};
      DWORD returned = 0;
      if (DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), &penalty, sizeof(penalty), &returned, nullptr) &&
          returned >= sizeof(penalty)) {
        volume.spinning = penalty.IncursSeekPenalty != FALSE;
      }
      CloseHandle(handle);
    }
  }
  return volume;
}

bool FolderWritable(const std::wstring& folder) {
  if (folder.empty()) return false;
  std::vector<std::wstring> missing;
  for (std::wstring at = folder; !at.empty() && !Exists(at); at = FolderOf(at)) {
    missing.push_back(at);
    if (FolderOf(at) == at) break;
  }
  for (auto it = missing.rbegin(); it != missing.rend(); ++it) CreateDirectoryW(it->c_str(), nullptr);
  const std::wstring probe = folder + L"\\.screenshot-toolkit-probe";
  HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  CloseHandle(file);
  return true;
}

GraphicsCard BestCard() {
  GraphicsCard best;
  ComPtr<IDXGIFactory1> factory;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return best;
  ComPtr<IDXGIAdapter1> adapter;
  for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
    DXGI_ADAPTER_DESC1 description{};
    if (SUCCEEDED(adapter->GetDesc1(&description)) && (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
        description.DedicatedVideoMemory > best.memory) {
      best.name = description.Description;
      best.memory = description.DedicatedVideoMemory;
    }
    adapter.Reset();
  }
  return best;
}

}  // namespace sstk
