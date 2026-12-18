// CAB packages, through Windows' own cabinet.dll, as the runtime of the AI eraser extension comes in one.
#pragma once

#include <functional>
#include <string>

namespace sstk {

// Begins as a cabinet does, with MSCF.
bool IsCabinet(const std::wstring& path);

// Writes each file of the cabinet that `wanted` takes by its name into `folder`, under that name. A name with a folder
// in it is never taken. False when the cabinet can't be read whole or a file can't be written.
bool ExtractCabinet(const std::wstring& cabinet, const std::wstring& folder, const std::function<bool(const std::wstring& name)>& wanted);

}  // namespace sstk
