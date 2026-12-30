#!/bin/bash
# The lock (lockrule.h, sealbox.cpp, boardlock.cpp, config.cpp's private settings), on this
# computer: ./run.sh    Needs mbedTLS (Ubuntu: libmbedtls-dev; macOS: brew install mbedtls).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
CXX=${CXX:-c++}
FLAGS=(-std=c++17 -O2 -g -fsanitize=address,undefined -DCFG_HOST_TEST -Wall -Wno-unused-function -Wno-sign-compare -Wno-deprecated-declarations
       -Wno-class-memaccess -include stub/mbedtls2.h -Istub -I../../sticky-os)
command -v brew >/dev/null && FLAGS+=("-I$(brew --prefix mbedtls)/include" "-L$(brew --prefix mbedtls)/lib")
S=../../sticky-os
"$CXX" "${FLAGS[@]}" -o build/lock_test lock_test.cpp $S/sealbox.cpp $S/boardlock.cpp $S/config.cpp $S/provjson.cpp -lmbedcrypto
ASAN_OPTIONS=detect_leaks=0 ./build/lock_test  # (the made-up power cuts are exceptions: they leak)
