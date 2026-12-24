#!/usr/bin/env bash
# Build the x86-64 Linux installer. Run --native on Ubuntu 22.04 or the oldest target.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
mode="${1:?Use --native CACHE OUTPUT_DIR or --pack CACHE NATIVE_DIR OUTPUT.AppImage}"
cache="$(realpath -m -- "${2:?Dependency cache directory required}")"
mkdir -p "$cache"
stage="$(mktemp -d)"
trap 'rm -rf -- "$stage"' EXIT

fetch() {
  local name="$1" sha="$2" url="$3"
  if ! (cd "$cache" && sha256sum --check --status <<< "$sha  $name"); then
    curl --fail --silent --show-error --location --retry 3 --output "$stage/$name" "$url"
    (cd "$stage" && sha256sum --check <<< "$sha  $name") >&2
    mv -f -- "$stage/$name" "$cache/$name"
  fi
}

build_native() {
  local out
  out="$(realpath -m -- "$1")"
  fetch libopenvr_api.so cb68c5788b0ddab32c0402e58820956a489ef6cb99ecf2e1fa997533ead54475 \
    https://raw.githubusercontent.com/ValveSoftware/openvr/v2.15.6/bin/linux64/libopenvr_api.so
  fetch libei-1.6.0.tar.gz 81b4b967f0e5938492434a04f7ea2e6c6d96d3e6c44700bc691821f82281e602 \
    https://gitlab.freedesktop.org/libinput/libei/-/archive/1.6.0/libei-1.6.0.tar.gz
  tar -xzf "$cache/libei-1.6.0.tar.gz" -C "$stage"
  meson setup "$stage/libei-build" "$stage/libei-1.6.0" --prefix "$stage/ei" --libdir lib \
    --buildtype release -Dtests=disabled -Dliboeffis=disabled -Dlibeis=disabled
  meson install -C "$stage/libei-build"
  export PKG_CONFIG_PATH="$stage/ei/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
  # Jammy's Qt development packages ship CMake metadata without pkg-config files.
  if ! pkg-config --exists Qt6Core Qt6Gui Qt6Svg Qt6Network; then
    local include=/usr/include/x86_64-linux-gnu/qt6 part
    mkdir "$stage/qt-pc"
    for part in Core Gui Svg Network; do
      test -d "$include/Qt$part"
      cat > "$stage/qt-pc/Qt6$part.pc" <<EOF
Name: Qt6$part
Description: Ubuntu Qt6 $part development library
Version: 6.2
Cflags: -I$include -I$include/Qt$part
Libs: -lQt6$part
EOF
    done
    export PKG_CONFIG_PATH="$stage/qt-pc:$PKG_CONFIG_PATH"
  fi
  install -d "$out/lib" "$out/licenses"
  FRAMEWORK_OPENVR_LIB="$cache" FRAMEWORK_OPENVR_RPATH='$ORIGIN/lib' \
    bash "$root/pc/build-screens.sh" "$out/framework_screens.bin"
  install -m 644 "$cache/libopenvr_api.so" "$out/lib/"
  install -m 644 "$stage/ei/lib/libei.so.1" "$out/lib/libei.so.1"
  install -m 644 "$stage/libei-1.6.0/COPYING" "$out/licenses/libei.txt"
  install -m 644 "$root/pc/native/openvr/LICENSE" "$out/licenses/OpenVR.txt"
  bash "$root/pc/install-screens-input.sh" "$out"
}

pack() {
  local native="$1" output appdir runtime source
  output="$(realpath -m -- "$2")"
  appdir="$stage/FrameWork.AppDir"
  runtime="$appdir/usr/lib/framework-runtime"
  source="$appdir/usr/share/framework-source"
  test -x "$native/framework_screens.bin"
  fetch python.tar.gz 73ee0629c19e9f87077f318cd50d7e703137c274479ce8e8fd5723e75c86c9bc \
    'https://github.com/astral-sh/python-build-standalone/releases/download/20261124/cpython-3.14.10%2B20261124-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz'
  fetch appimagetool-stable ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 \
    https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
  fetch type2-runtime-20251108 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
  fetch APPIMAGE-RUNTIME-LICENSE.txt aa154fc9070614bbe7921f89db11efd1dba7a1f3a41685958110e2230f9c0ca1 \
    https://raw.githubusercontent.com/AppImage/type2-runtime/dd6cebe/LICENSE
  fetch QT-LGPL-3.0.txt da7eabb7bafdf7d3ae5e9f223aa5bdc1eece45ac569dc21b3b037520b4464768 \
    https://raw.githubusercontent.com/qt/qtbase/v6.12.0/LICENSES/LGPL-3.0-only.txt
  chmod +x "$cache/appimagetool-stable"
  mkdir -p "$runtime" "$source" "$(dirname "$output")"
  tar -xzf "$cache/python.tar.gz" --strip-components=1 -C "$runtime"
  "$runtime/bin/python3" -I -m pip install --disable-pip-version-check --cache-dir "$cache/pip" \
    --only-binary=:all: PySide6==6.12.0 PySide6-WebEngine==6.12.0.140 PySide6-Pdf==6.12.0.140
  # Keep the complete Qt distribution and its notices. Bytecode is regenerated as needed.
  find "$runtime" -type d -name __pycache__ -prune -exec rm -rf {} +
  printf '%s\n' 'cpython-3.14.10-20261124-pyside6-6.12.0' > "$runtime/runtime-id"
  cp -a "$native" "$appdir/usr/lib/framework-native"
  install -d "$runtime/licenses"
  install -m 644 "$cache/APPIMAGE-RUNTIME-LICENSE.txt" "$cache/QT-LGPL-3.0.txt" "$runtime/licenses/"
  install -m 644 "$root/LICENSE" "$root/docs/THIRD_PARTY_NOTICES.md" "$runtime/licenses/"
  # Use the working copy of tracked sources. Include these packaging files before their first commit.
  (
    cd "$root"
    {
      git ls-files -z framework modules native pc frameworkctl.py frameworkd.py install.sh \
        uninstall.sh tools release.json LICENSE docs/THIRD_PARTY_NOTICES.md
      printf '%s\0' pc/screens-appimage.sh tools/build_appimage.sh tools/appimage/AppRun \
        tools/appimage/org.framework.PCCompanion.desktop tools/appimage/org.framework.PCCompanion.metainfo.xml
    } | sort -zu | tar --null --no-recursion -cf - -T -
  ) | tar -xf - -C "$source"
  install -m 755 "$root/tools/appimage/AppRun" "$appdir/AppRun"
  install -m 644 "$root/tools/appimage/org.framework.PCCompanion.desktop" "$appdir/"
  install -m 644 "$root/native/framework.svg" "$appdir/framework.svg"
  # The AppImage catalog (appimage.github.io) shows this file's screenshot on FrameWork's page.
  install -D -m 644 "$root/tools/appimage/org.framework.PCCompanion.metainfo.xml" \
    "$appdir/usr/share/metainfo/org.framework.PCCompanion.metainfo.xml"
  local pending="$output.partial"
  APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$cache/appimagetool-stable" --no-appstream \
    --runtime-file "$cache/type2-runtime-20251108" --mksquashfs-opt -processors --mksquashfs-opt 4 "$appdir" "$pending"
  mv -f -- "$pending" "$output"
}

case "$mode" in
  --native) build_native "${3:?Native output directory required}" ;;
  --pack) pack "${3:?Native input directory required}" "${4:?AppImage output required}" ;;
  *) echo 'Use --native CACHE OUTPUT_DIR or --pack CACHE NATIVE_DIR OUTPUT.AppImage' >&2; exit 2 ;;
esac
