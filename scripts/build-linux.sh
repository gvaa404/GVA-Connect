#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mode=${1:-Release}
case "$mode" in Release|Debug) ;; *) echo 'Expected Debug or Release' >&2; exit 2;; esac
cmake -S linux -B "build/$mode" -G Ninja -DCMAKE_BUILD_TYPE="$mode" -DBUILD_TESTING=ON
cmake --build "build/$mode" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}"
