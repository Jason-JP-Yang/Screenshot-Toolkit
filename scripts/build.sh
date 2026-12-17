#!/bin/sh
# Cross-compiles from Linux or macOS with clang-cl, against the MSVC CRT and Windows SDK that xwin downloads into
# XWIN_DIR (~/.xwin) the first time, once Microsoft's license is accepted.
# Usage: scripts/build.sh [Release|Debug] [target]
set -e
config=${1:-Release}
root=$(cd "$(dirname "$0")/.." && pwd)
xwin_dir=${XWIN_DIR:-$HOME/.xwin}

if [ ! -f "$xwin_dir/sdk/include/um/windows.h" ]; then
  if ! command -v xwin >/dev/null 2>&1; then
    echo "xwin was not found. Install it with Homebrew (brew install xwin) or Cargo (cargo install xwin --locked)."
    exit 1
  fi
  xwin --temp --sdk-version 10.0.26100 --crt-version 14.44.17.14 splat --include-debug-libs --output "$xwin_dir"
  # xwin keeps C++/WinRT's namespace headers in lower case only. Each gets the name the code includes, as its impl
  # headers already have.
  winrt="$xwin_dir/sdk/include/cppwinrt/winrt"
  for impl in "$winrt"/impl/*.0.h; do
    name=$(basename "$impl" .0.h)
    [ -e "$winrt/$name.h" ] || ln -s "$(echo "$name" | tr '[:upper:]' '[:lower:]').h" "$winrt/$name.h"
  done
fi

cmake -S "$root" -B "$root/build/cross/$config" -G Ninja -DCMAKE_BUILD_TYPE="$config" \
  -DCMAKE_TOOLCHAIN_FILE="$root/scripts/clang-cl.cmake" -DXWIN_DIR="$xwin_dir" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON >/dev/null
cmake --build "$root/build/cross/$config" ${2:+--target "$2"}
echo "Built $root/build/cross/$config/ScreenshotToolkit.exe"
