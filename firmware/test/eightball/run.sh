#!/bin/bash
# The 8 Ball's answers and how a decision model's reply is read (eightball.h), on this computer: ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
CXX=${CXX:-c++}
"$CXX" -std=c++17 -O2 -Wall -Wextra -Werror -I../../sticky-os -o build/eightball test_eightball.cpp
./build/eightball
