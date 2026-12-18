// What the AI eraser extension has on this PC: its runtime in ggml\, its model where the user keeps it, and the drive
// and graphics card that the model will meet.
#pragma once

#include "sstk/base/platform.h"

#include <cstdint>
#include <string>

namespace sstk {

// A model file read as far as its header, without the runtime: what it says it is, and whether this build reads it.
enum class ModelCheck { kGood, kUnreadable, kNotModel, kNewer, kDamaged };

struct ModelHeader {
  std::wstring name;  // general.name
  int format = 1;     // sstk.eraser.format, 1 where it has none.
  uint64_t size = 0;
};

ModelCheck CheckModelFile(const std::wstring& path, ModelHeader* header);
// One of the pinned models, as its header and size show.
bool IsPinnedModel(const ModelHeader& header);
// Why a file picked can't be used, for Settings.
const wchar_t* ModelCheckText(ModelCheck check);

// %LOCALAPPDATA%\Screenshot Toolkit\Models
std::wstring DefaultModelFolder();

// ggml\ beside this program when it has one, as a build being worked on may; otherwise the installed one.
std::wstring RuntimeDirectory();
// Every file there, as the service put them, and the revision this build pins.
bool RuntimeInstalled();

enum class Extension {
  kAbsent,          // Neither part, and nothing on the way.
  kWorking,         // A part being downloaded, checked, or moved.
  kRuntimeMissing,
  kModelMissing,
  kReady,
};

// Reads the model's header only when its path, size, or time changed since it was last read.
Extension ExtensionNow();
bool ModelUsable(const std::wstring& path);

struct Volume {
  std::wstring root;    // As C:\, for its name in Settings.
  uint64_t free = 0;
  bool fat = false;     // FAT32 and friends, which can't hold a file over 4 GB.
  bool spinning = false;
};
Volume ExamineVolume(const std::wstring& folder);
bool FolderWritable(const std::wstring& folder);

// The graphics card an erase would run on: the one with the most memory of its own, and that memory.
struct GraphicsCard {
  std::wstring name;
  uint64_t memory = 0;
};
GraphicsCard BestCard();

}  // namespace sstk
