#!/usr/bin/env bash
set -euo pipefail
if (( EUID == 0 )); then echo 'Use a normal user account.' >&2; exit 1; fi
cd "$HOME/.local"
manifest=share/gva-connect/install.sha256
files=(bin/gva-connect share/applications/gva-connect.desktop share/icons/hicolor/scalable/apps/gva-connect.svg)
if [[ ! -f "$manifest" || -L "$manifest" ]] || ! sha256sum "${files[@]}" | cmp -s - "$manifest"; then
    echo 'No matching installation or files modified. Nothing removed.' >&2
    exit 1
fi
read -r -p 'Remove the verified GVA CONNECT program, launcher and icon? [y/N] ' answer
[[ $answer == y || $answer == Y ]] || exit 0
rm -- "${files[@]}" "$manifest"
echo 'Removed application files. Settings, logs, identities and trust data retained.'
