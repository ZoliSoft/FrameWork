#!/usr/bin/env bash
# SteamVR starts the helper using the same path as a source installation.
set -euo pipefail
native="$(cd "$(dirname "$0")" && pwd)"
runtime="$(<"$native/../appimage-runtime")"
qt="$native/../runtime/$runtime/lib/python3.14/site-packages/PySide6/Qt"
export LD_LIBRARY_PATH="$native/lib:$qt/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$native/framework_screens.bin" "$@"
