#include "sstk/extension/cabinet.h"

#include "sstk/base/platform.h"

#include <fcntl.h>
#include <fdi.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace sstk {

namespace {

struct Unpacking {
  std::wstring folder;
  const std::function<bool(const std::wstring&)>* wanted;
  bool failed = false;
};

std::wstring FromUtf8(const char* text, UINT code_page = CP_UTF8) {
  const int length = MultiByteToWideChar(code_page, 0, text, -1, nullptr, 0);
  std::wstring out(static_cast<size_t>(std::max(length, 1)), L'\0');
  if (length > 0) MultiByteToWideChar(code_page, 0, text, -1, out.data(), length);
  out.resize(out.size() - 1);
  return out;
}

std::string ToUtf8(const std::wstring& text) {
  const int length = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<size_t>(std::max(length, 1)), '\0');
  if (length > 0) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), length, nullptr, nullptr);
  out.resize(out.size() - 1);
  return out;
}

FNALLOC(Allocate) { return std::malloc(cb); }
FNFREE(Release) { std::free(pv); }

// Only the cabinet is opened here, to be read: what comes out of it is opened in Notify.
FNOPEN(OpenFile) {
  (void)oflag;
  (void)pmode;
  HANDLE file = CreateFileW(FromUtf8(pszFile).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  return file == INVALID_HANDLE_VALUE ? -1 : reinterpret_cast<INT_PTR>(file);
}

FNREAD(ReadFrom) {
  DWORD read = 0;
  return ReadFile(reinterpret_cast<HANDLE>(hf), pv, cb, &read, nullptr) ? read : static_cast<UINT>(-1);
}

FNWRITE(WriteTo) {
  DWORD written = 0;
  return WriteFile(reinterpret_cast<HANDLE>(hf), pv, cb, &written, nullptr) ? written : static_cast<UINT>(-1);
}

FNCLOSE(CloseFile) { return CloseHandle(reinterpret_cast<HANDLE>(hf)) ? 0 : -1; }

FNSEEK(SeekIn) {
  const DWORD method = seektype == SEEK_CUR ? FILE_CURRENT : seektype == SEEK_END ? FILE_END : FILE_BEGIN;
  const DWORD at = SetFilePointer(reinterpret_cast<HANDLE>(hf), dist, nullptr, method);
  return at == INVALID_SET_FILE_POINTER ? -1 : static_cast<long>(at);
}

FNFDINOTIFY(Notify) {
  auto* unpacking = static_cast<Unpacking*>(pfdin->pv);
  if (fdint == fdintCOPY_FILE) {
    const std::wstring name = FromUtf8(pfdin->psz1, (pfdin->attribs & _A_NAME_IS_UTF) != 0 ? CP_UTF8 : CP_ACP);
    if (name.empty() || name.find_first_of(L"\\/:") != std::wstring::npos || !(*unpacking->wanted)(name)) return 0;
    HANDLE file = CreateFileW((unpacking->folder + L"\\" + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
      unpacking->failed = true;
      return -1;
    }
    return reinterpret_cast<INT_PTR>(file);
  }
  if (fdint == fdintCLOSE_FILE_INFO) {
    const BOOL flushed = FlushFileBuffers(reinterpret_cast<HANDLE>(pfdin->hf));
    CloseHandle(reinterpret_cast<HANDLE>(pfdin->hf));
    if (!flushed) unpacking->failed = true;
    return flushed ? TRUE : FALSE;
  }
  return 0;
}

}  // namespace

bool IsCabinet(const std::wstring& path) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  char magic[4] = {};
  DWORD read = 0;
  const bool cabinet = ReadFile(file, magic, sizeof(magic), &read, nullptr) && read == sizeof(magic) && memcmp(magic, "MSCF", 4) == 0;
  CloseHandle(file);
  return cabinet;
}

bool ExtractCabinet(const std::wstring& cabinet, const std::wstring& folder, const std::function<bool(const std::wstring& name)>& wanted) {
  ERF error{};
  HFDI context = FDICreate(Allocate, Release, OpenFile, ReadFrom, WriteTo, CloseFile, SeekIn, cpuUNKNOWN, &error);
  if (context == nullptr) return false;
  const size_t slash = cabinet.find_last_of(L"\\/");
  std::string name = ToUtf8(cabinet.substr(slash + 1));
  std::string path = ToUtf8(cabinet.substr(0, slash + 1));
  Unpacking unpacking{folder, &wanted};
  const BOOL copied = FDICopy(context, name.data(), path.data(), 0, Notify, nullptr, &unpacking);
  FDIDestroy(context);
  return copied && !unpacking.failed;
}

}  // namespace sstk
