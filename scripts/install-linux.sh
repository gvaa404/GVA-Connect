#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if (( EUID == 0 )); then echo 'Use a normal user account.' >&2; exit 1; fi
prefix="$HOME/.local"
files=(bin/gva-connect share/applications/gva-connect.desktop share/icons/hicolor/scalable/apps/gva-connect.svg)
manifest=share/gva-connect/install.sha256
for path in "${files[@]}" "$manifest"; do
    if [[ -e "$prefix/$path" || -L "$prefix/$path" ]]; then
        echo "Already exists: $prefix/$path. Inspect it before reinstalling." >&2
        exit 1
    fi
done
./scripts/build-linux.sh Release
cmake --install build/Release --prefix "$prefix"
cd "$prefix"
mkdir -p share/gva-connect
sha256sum "${files[@]}" >"$manifest"
echo "Installed in $prefix. Ensure $prefix/bin is on your desktop PATH."
