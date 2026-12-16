#!/usr/bin/env bash
set -euo pipefail
umask 022
cd "$(dirname "$0")/.."
./scripts/test.sh Release
cpack -G DEB --config build/Release/CPackConfig.cmake -B build/packages
