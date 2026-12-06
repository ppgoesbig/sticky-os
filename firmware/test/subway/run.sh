#!/bin/bash
# The Transit app (subway.cpp, bus.cpp): stations, search, nearby, the GTFS-realtime and Bus Time parsers, on this computer: ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
CXX=${CXX:-c++}
FLAGS=(-std=c++17 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -I../../sticky-os)
# Some macOS command line tools don't find libc++'s headers by themselves.
if ! echo '#include <new>' | "$CXX" -std=c++17 -x c++ -fsyntax-only - 2>/dev/null; then
  SDK=$(xcrun --show-sdk-path 2>/dev/null || true)
  [ -n "$SDK" ] && FLAGS+=(-isysroot "$SDK" -I"$SDK/usr/include/c++/v1")
fi
"$CXX" "${FLAGS[@]}" -o build/subway_test subway_test.cpp ../../sticky-os/subway.cpp
./build/subway_test
"$CXX" "${FLAGS[@]}" -o build/bus_test bus_test.cpp ../../sticky-os/bus.cpp ../../sticky-os/subway.cpp
./build/bus_test
