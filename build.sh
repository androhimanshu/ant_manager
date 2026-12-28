#!/usr/bin/env bash
# Build Ant Manager (C++ / Qt 6) into ./build
set -e
cd "$(dirname "$(readlink -f "$0")")"
if ! command -v cmake >/dev/null; then
  echo "cmake is missing. Install the build tools with:"
  echo "  sudo apt install build-essential cmake qt6-base-dev libavcodec-dev"
  exit 1
fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
echo "Built: $(pwd)/build/ant-manager"
