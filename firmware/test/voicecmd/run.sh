#!/bin/bash
# AI Notes' spoken commands (voicecmd.cpp), on this computer: ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
CXX=${CXX:-c++}
FLAGS=(-std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -I../../sticky-os)
if ! echo '#include <new>' | "$CXX" -std=c++17 -x c++ -fsyntax-only - 2>/dev/null; then
  SDK=$(xcrun --show-sdk-path 2>/dev/null || true)
  [ -n "$SDK" ] && FLAGS+=(-isysroot "$SDK" -I"$SDK/usr/include/c++/v1")
fi
"$CXX" "${FLAGS[@]}" -o build/voicecmd_test voicecmd_test.cpp ../../sticky-os/voicecmd.cpp
./build/voicecmd_test
