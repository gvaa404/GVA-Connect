#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
mode=${1:-Release}
case "$mode" in Release|Debug) ;; *) echo 'Expected Debug or Release' >&2; exit 2;; esac
binary="$root/build/$mode/gva-connect"
if [[ ! -x "$binary" ]]; then "$root/scripts/build-linux.sh" "$mode"; fi
exec "$binary"
