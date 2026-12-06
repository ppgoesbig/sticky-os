#!/bin/bash
# Fork (v1.16): the drawings in fork_draw.h rendered on this computer, as PNGs in build/
# (the mockups of the sleep screen, night sky, Subway, quick settings, status bar, icons).
#   ./run.sh [path to Adafruit_GFX_Library]   (default: ~/Arduino/libraries/Adafruit_GFX_Library)
# Needs a C++ compiler and Python 3 with Pillow (for the PNGs).
set -euo pipefail
cd "$(dirname "$0")"
GFX=${1:-$HOME/Arduino/libraries/Adafruit_GFX_Library}
mkdir -p build
CXX=${CXX:-c++}
FLAGS=(-std=c++17 -O1 -DARDUINO=200 -Istub -I"$GFX" -I../../sticky-os)
"$CXX" "${FLAGS[@]}" -c "$GFX/Adafruit_GFX.cpp" -o build/gfx.o
"$CXX" "${FLAGS[@]}" mock.cpp build/gfx.o -o build/mock
(cd build && ./mock && python3 -c "
from PIL import Image; import glob
for p in glob.glob('*.pbm'): Image.open(p).convert('L').save(p[:-4] + '.png')
print('mock: PNGs in', __import__('os').getcwd())")
