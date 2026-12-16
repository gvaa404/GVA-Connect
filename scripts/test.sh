#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mode=${1:-Release}
./scripts/build-linux.sh "$mode"
ctest --test-dir "build/$mode" --output-on-failure --no-tests=error
