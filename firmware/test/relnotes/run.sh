#!/bin/bash
# About > What's new: how a version tag's message becomes the lines the board shows.
set -euo pipefail
cd "$(dirname "$0")"
python3 relnotes_test.py
