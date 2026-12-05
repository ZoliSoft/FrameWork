#!/usr/bin/env bash
# Compiles the recorder's RGBA → NV12 shader into the SPIR-V header the native panel includes, so the
# Frame builds it with g++ alone. Run after changing native/overlay/capture_nv12.comp
# (tests/test_capture.py checks the two match when glslangValidator is installed).
set -euo pipefail
cd "$(dirname "$0")/.."
glslangValidator -V --target-env vulkan1.1 --vn kCaptureNv12Spirv \
  -o native/overlay/capture_nv12.spv.hpp native/overlay/capture_nv12.comp >/dev/null
