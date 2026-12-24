#!/usr/bin/env bash
# Start Ant Manager, building it first if needed. Pass --headless for server-only mode.
set -e
cd "$(dirname "$(readlink -f "$0")")"
if [ ! -x build/ant-manager ] || [ -n "$(find src resources CMakeLists.txt -newer build/ant-manager -print -quit)" ]; then
  ./build.sh
fi
exec build/ant-manager "$@"
