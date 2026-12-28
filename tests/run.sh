#!/usr/bin/env bash
# Builds and runs the tests, with simulated phones: tests/run.sh [variables|manager|loops|schedule|notifier|window]
set -e -o pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
cmake -S . -B build/tests -DANT_TESTS=ON -DCMAKE_BUILD_TYPE=Debug > /dev/null
echo "Building the tests. The first time takes a minute or two."
log=build/tests/build.log
cmake --build build/tests --target ant-tests -j"$(nproc)" > "$log" 2>&1 || { cat "$log"; exit 1; }
cd build/tests
# The display that the tests use can't do some things, which don't matter here.
ctest --output-on-failure ${1:+-R "^$1$"} | grep -v "This plugin does not support"
