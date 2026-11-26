#!/usr/bin/env bash
# Build only: no SteamVR connection, application registration or helper launch.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
output="${1:-$here/native/framework_screens}"
# The OpenVR SDK header bundled in native/openvr (see its README) unless another is named.
headers="${FRAMEWORK_OPENVR_HEADERS:-$here/native/openvr}"
library="${FRAMEWORK_OPENVR_LIB:-}"
steamvr="${FRAMEWORK_PC_STEAMVR:-$HOME/.local/share/Steam/steamapps/common/SteamVR}"
if [[ -z "$headers" ]]; then
  for candidate in /usr/include/openvr /usr/local/include/openvr /usr/include \
    /opt/steamvr/tools/hellovr_vulkan_linux/src/openvr/headers; do
    if [[ -r "$candidate/openvr.h" ]]; then headers="$candidate"; break; fi
  done
fi
if [[ -z "$library" ]]; then
  for candidate in "$steamvr/bin/linux64" /usr/lib /usr/local/lib; do
    if [[ -r "$candidate/libopenvr_api.so" ]]; then library="$candidate"; break; fi
  done
fi
if [[ ! -r "$headers/openvr.h" || ! -r "$library/libopenvr_api.so" ]]; then
  echo 'Screens needs Valve OpenVR SDK headers and libopenvr_api.so. Set FRAMEWORK_OPENVR_HEADERS and FRAMEWORK_OPENVR_LIB.' >&2
  exit 2
fi
command -v g++ >/dev/null
pkg-config --exists Qt6Core Qt6Gui Qt6Svg Qt6Network gio-unix-2.0 libpipewire-0.3 vulkan
read -r -a flags <<< "$(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Svg Qt6Network gio-unix-2.0 libpipewire-0.3 vulkan)"
if pkg-config --exists xcb; then
  read -r -a cursor_flags <<< "$(pkg-config --cflags --libs xcb)"
  flags+=( -DFRAMEWORK_XCB_CURSOR "${cursor_flags[@]}" )
fi
if pkg-config --atleast-version=1.6 libei-1.0; then
  read -r -a eis_flags <<< "$(pkg-config --cflags --libs libei-1.0)"
  flags+=( -DFRAMEWORK_EIS "${eis_flags[@]}" )
fi
mkdir -p "$(dirname "$output")"
temporary="$(mktemp "${output}.XXXXXX")"
trap 'rm -f -- "$temporary"' EXIT
g++ -std=c++17 -O2 -fPIC -pie -Wall -Wextra -Wno-missing-field-initializers -DQT_NO_KEYWORDS -pthread \
  -I"$headers" "$here/native/framework_screens.cpp" "${flags[@]}" \
  -L"$library" -lopenvr_api -Wl,-rpath,"${FRAMEWORK_OPENVR_RPATH:-$library}" -o "$temporary"
chmod 755 "$temporary"
mv -f -- "$temporary" "$output"
echo "Built $output (not launched or registered)."
