// The AI eraser extension: the runtime package, the models it can fetch, and how the downloads behave.
#pragma once

#include <cstddef>
#include <cstdint>

namespace sstk::config {

// The runtime: llama.cpp's ggml, as its Windows Vulkan release packs it, in one CAB on this project's releases. Every
// file is pinned here by name, size, and SHA-256, so a package is taken only when all it holds is exactly this.
struct RuntimeFile {
  const wchar_t* name;
  uint64_t size;
  const char* sha256;
};

inline constexpr wchar_t kRuntimeRevision[] = L"b13024";
inline constexpr wchar_t kRuntimeUrl[] =
    L"https://github.com/Jason-JP-Yang/Screenshot-Toolkit/releases/download/ai-eraser-runtime-b13024/"
    L"screenshot-toolkit-ai-eraser-runtime-b13024.cab";
inline constexpr uint64_t kRuntimePackageLimit = uint64_t{256} << 20;
inline constexpr RuntimeFile kRuntimeFiles[] = {
    {L"ggml.dll", 78848, "20b543b58832e8060d8d3d074e8395fc73c8bdb95bd31303eff4ae2d49659fa9"},
    {L"ggml-base.dll", 856064, "39b8e5940bc4e14bef3c72fbef7e0bd798e37c32ff8a83851775d1449e729552"},
    {L"ggml-vulkan.dll", 43440128, "1fa3f5706f7cfc4070f7fc32bc9356f7dcd70b107d307b21282639f99d0dd672"},
    {L"ggml-cpu-alderlake.dll", 1511936, "d6c88b1914f9bf25a80c88842deb31be5a079c32ad73b41578c6f277473c616b"},
    {L"ggml-cpu-cannonlake.dll", 1747456, "ad77e2575f33e87052d68a7f149e52581c98c610bfcff7b3a888c1cedbf21829"},
    {L"ggml-cpu-cascadelake.dll", 1716736, "fb4274aed4071fc1c7ab78c6fdcff8b54dd74f1847c5fa6684e900d51ee5880f"},
    {L"ggml-cpu-cooperlake.dll", 1725952, "5c968dc7226239fd9772d10cd932f02599660729a3f605a543210b76da11cd3a"},
    {L"ggml-cpu-haswell.dll", 1518080, "4b31fa35680371cc91f7f772cac5d156ff5f9b04d55e733bc2e88dda48f55512"},
    {L"ggml-cpu-icelake.dll", 1724928, "c955b0b0e4a56de5187c329cd1bd5a17b9a522bebd13c886512bb648aa7ea4c4"},
    {L"ggml-cpu-ivybridge.dll", 1383936, "ec137ef6a29bcbd0bccf1d5dcd39823bb2537ff25b670d677331c8f190a4a4c9"},
    {L"ggml-cpu-piledriver.dll", 1378816, "13853aa7091293f91eaa67a47ea4271392d26b7291cffd2c51eed59beee5e63b"},
    {L"ggml-cpu-sandybridge.dll", 1355264, "82acd858f697d7b7aedbfbbf1e74023d8a45d0e6a5c645ffd2bd177e67515849"},
    {L"ggml-cpu-sapphirerapids.dll", 2004480, "a62f1110d17e7ffa7f6f31d6acb03b0ddb44f17cb46d1d646851462dfed443f2"},
    {L"ggml-cpu-skylakex.dll", 1738752, "9c5a640afd1d88cc3d2fb36910f55824195bdb1d2164a0e5cd975892aa3c0c85"},
    {L"ggml-cpu-sse42.dll", 977408, "7fbaa5d71f9dd5132c3ed33edeb7364de26f2c7fa856f52aae5bf8214b417923"},
    {L"ggml-cpu-x64.dll", 970240, "635c9fc9769c873e183b7fa2662d1dd2a4ccc8210281e3b77f07dc9cd1a38727"},
    {L"ggml-cpu-zen4.dll", 1734656, "b99931437efd190aca8e89191218ed2d5c96241a6641dacfc241aa56df12c169"},
    {L"libomp.dll", 856064, "1e4222f195d84e7355109d778e751dfe3c085e42c947f7fe3d7853181329dd40"},
    {L"LICENSE-ggml", 1078, "94f29bbed6a22c35b992c5c6ebf0e7c92f13b836b90f36f461c9cf2f0f1d010d"},
    {L"LICENSE-LLVM-OpenMP", 19741, "fdad1758a9e1f9d5a81e18879b3406772115edc92c24bfa36b70c654f325e8e4"},
};

// The models, on Hugging Face, each fetched from one commit so that what a build downloads never changes. A model file
// says which format it is in; this build reads up to kModelFormat.
struct ModelFile {
  const wchar_t* file;
  const wchar_t* name;  // As its general.name says, and Settings shows.
  uint64_t size;
  const char* sha256;
};

inline constexpr wchar_t kModelRepository[] = L"Jason-Yang/screenshot-toolkit-ai-eraser";
inline constexpr wchar_t kModelCommit[] = L"b8ff9dd001372ee59588efbd8d47dc8ebf08b363";
inline constexpr ModelFile kModel = {L"screenshot-toolkit-ai-eraser-max-fp8.gguf", L"Screenshot Toolkit AI Eraser Max", 13061595136ull,
                                     "64017ed5f2a9980e31a3dbcbf79a07bdd0aa38280524b785fc390d80e90642a9"};
inline constexpr int kModelFormat = 1;
inline constexpr wchar_t kModelArchitecture[] = L"osor-flux";
inline constexpr wchar_t kModelLicenseUrl[] =
    L"https://huggingface.co/Jason-Yang/screenshot-toolkit-ai-eraser/blob/b8ff9dd001372ee59588efbd8d47dc8ebf08b363/LICENSE.md";
inline constexpr wchar_t kModelFolder[] = L"Models";  // Under %LOCALAPPDATA%\Screenshot Toolkit.

// The model's download: this many ranges at once, each this long, kept to a journal as each lands, and this much room
// left on the drive beyond the file.
inline constexpr int kFetchConnections = 4;
inline constexpr uint64_t kFetchChunk = uint64_t{64} << 20;
inline constexpr uint64_t kFetchSpare = uint64_t{1} << 30;
inline constexpr unsigned kFetchReportMs = 500;
// A range that fails waits this long before its next try, then the last of these each time.
inline constexpr unsigned kFetchRetrySeconds[] = {5, 30, 120, 300};
// Once the editor has put its screenshot back as a thumbnail, Settings opens at Extensions after this pause.
inline constexpr unsigned kExtensionsPauseMs = 500;
// A graphics card with this much memory of its own erases in seconds; without one, the processor takes minutes.
inline constexpr uint64_t kEraseCardMemory = uint64_t{4} << 30;

}  // namespace sstk::config
