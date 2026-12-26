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
    curl --fail --silent --show-error --location --retry 6 --output "$stage/$name" "$url"
    (cd "$stage" && sha256sum --check <<< "$sha  $name") >&2
    mv -f -- "$stage/$name" "$cache/$name"
  fi
}

# GitLab sometimes answers with another compression than the one asked for, so the checksum is the tar's own.
fetch_libei() {
  local name=libei-1.6.0.tar sum='1bb5d4ea4becab1c99b3ee3b591c8a633ec6c23713e011ba714a43b35f94a558  libei-1.6.0.tar'
  if (cd "$cache" && sha256sum --check --status <<< "$sum"); then return; fi
  curl --fail --silent --show-error --location --retry 6 --output "$stage/libei.archive" \
    "https://gitlab.freedesktop.org/libinput/libei/-/archive/1.6.0/$name.gz"
  python3 -I - "$stage/libei.archive" "$stage/$name" <<'PY'
import bz2, gzip, sys
packed = open(sys.argv[1], 'rb').read()
opened = {b'BZ': bz2.decompress, b'\x1f\x8b': gzip.decompress}.get(packed[:2], bytes)(packed)
open(sys.argv[2], 'wb').write(opened)
PY
  (cd "$stage" && sha256sum --check <<< "$sum") >&2
  mv -f -- "$stage/$name" "$cache/$name"
}

build_native() {
  local out
  out="$(realpath -m -- "$1")"
  fetch libopenvr_api.so cb68c5788b0ddab32c0402e58820956a489ef6cb99ecf2e1fa997533ead54475 \
    https://raw.githubusercontent.com/ValveSoftware/openvr/v2.15.6/bin/linux64/libopenvr_api.so
  fetch_libei
  tar -xf "$cache/libei-1.6.0.tar" -C "$stage"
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
  host_libraries "$out/host"
}

# The build system's C library and loader, for older systems (pc/glibc-run.sh), and the small X11 libraries
# Qt needs that many desktops don't install.
host_libraries() {
  local out="$1" libraries=/usr/lib/x86_64-linux-gnu name package
  rm -rf -- "$out"
  install -d "$out/glibc" "$out/qt" "$out/licenses"
  for name in ld-linux-x86-64.so.2 libc.so.6 libm.so.6 libmvec.so.1 libdl.so.2 libpthread.so.0 librt.so.1 libutil.so.1 \
    libresolv.so.2 libanl.so.1 libnss_compat.so.2 libnss_dns.so.2 libnss_files.so.2 libnss_hesiod.so.2 \
    libstdc++.so.6 libgcc_s.so.1; do
    install -m 755 "$(realpath -- "/lib/x86_64-linux-gnu/$name")" "$out/glibc/$name"
  done
  getconf GNU_LIBC_VERSION > "$out/glibc/version"
  for name in libxcb-cursor.so.0 libxcb-icccm.so.4 libxcb-image.so.0 libxcb-keysyms.so.1 libxcb-render-util.so.0 \
    libxcb-util.so.1; do
    install -m 644 "$(realpath -- "$libraries/$name")" "$out/qt/$name"
  done
  for package in libc6 libstdc++6 libgcc-s1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 \
    libxcb-render-util0 libxcb-util1; do
    install -m 644 "$(realpath -- "/usr/share/doc/$package/copyright")" "$out/licenses/$package.txt"
  done
}

pack() {
  local native="$1" output appdir runtime source name update
  output="$(realpath -m -- "$2")"
  appdir="$stage/FrameWork.AppDir"
  runtime="$appdir/usr/lib/framework-runtime"
  source="$appdir/usr/share/framework-source"
  name="$(basename -- "$output")"
  test -x "$native/framework_screens.bin"
  test -x "$native/host/glibc/ld-linux-x86-64.so.2"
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
  # Keep the complete Qt distribution and its notices.
  printf '%s\n' 'cpython-3.14.10-20261124-pyside6-6.12.0' > "$runtime/runtime-id"
  cp -a "$native" "$appdir/usr/lib/framework-native"
  mv -- "$appdir/usr/lib/framework-native/host/glibc" "$appdir/usr/lib/framework-glibc"
  install -m 644 "$native"/host/qt/* "$runtime/lib/python3.14/site-packages/PySide6/Qt/lib/"
  install -d "$runtime/licenses"
  install -m 644 "$native"/host/licenses/* "$runtime/licenses/"
  rm -rf -- "$appdir/usr/lib/framework-native/host"
  install -m 644 "$cache/APPIMAGE-RUNTIME-LICENSE.txt" "$cache/QT-LGPL-3.0.txt" "$runtime/licenses/"
  install -m 644 "$root/LICENSE" "$root/docs/THIRD_PARTY_NOTICES.md" "$runtime/licenses/"
  # Use the working copy of tracked sources. Include these packaging files before their first commit.
  (
    cd "$root"
    {
      git ls-files -z framework modules native pc frameworkctl.py frameworkd.py install.sh \
        uninstall.sh tools release.json LICENSE docs/THIRD_PARTY_NOTICES.md
      printf '%s\0' pc/screens-appimage.sh pc/glibc-run.sh tools/build_appimage.sh tools/appimage/AppRun \
        tools/appimage/org.framework.PCCompanion.desktop tools/appimage/org.framework.PCCompanion.appdata.xml
    } | sort -zu | tar --null --no-recursion -cf - -T -
  ) | tar -xf - -C "$source"
  install -m 755 "$root/tools/appimage/AppRun" "$appdir/AppRun"
  install -m 644 "$root/tools/appimage/org.framework.PCCompanion.desktop" "$appdir/"
  install -D -m 644 -t "$appdir/usr/share/applications" "$root/tools/appimage/org.framework.PCCompanion.desktop"
  install -m 644 "$root/native/framework.svg" "$appdir/framework.svg"
  install -D -m 644 -t "$appdir/usr/share/icons/hicolor/scalable/apps" "$root/native/framework.svg"
  # The AppImage file's own icon, which file managers show, has to be a PNG.
  "$runtime/bin/python3" -I - "$root/native/framework.svg" "$appdir/.DirIcon" <<'PY'
import sys
from PySide6.QtGui import QImage, QPainter
from PySide6.QtSvg import QSvgRenderer
image = QImage(256, 256, QImage.Format.Format_ARGB32)
image.fill(0)
painter = QPainter(image)
QSvgRenderer(sys.argv[1]).render(painter)
painter.end()
sys.exit(not image.save(sys.argv[2], 'PNG'))
PY
  # Bytecode is regenerated as needed.
  find "$runtime" -type d -name __pycache__ -prune -exec rm -rf {} +
  # The AppImage catalog (appimage.github.io) makes FrameWork's page from this file. Its converter only reads
  # the *.appdata.xml name.
  install -D -m 644 "$root/tools/appimage/org.framework.PCCompanion.appdata.xml" \
    "$appdir/usr/share/metainfo/org.framework.PCCompanion.appdata.xml"
  # AppImageUpdate finds newer versions with this: a stable AppImage stays on stable releases, a beta gets either.
  update=latest
  if grep -Eq '"tag": *"[^"]*-' "$root/release.json"; then update=latest-all; fi
  mkdir "$stage/packed"
  # In that folder because the .zsync file is written to the current one. It names the AppImage it is for.
  (
    cd "$stage/packed"
    APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$cache/appimagetool-stable" --no-appstream \
      --updateinformation "gh-releases-zsync|ZoliSoft|FrameWork|$update|$name.zsync" \
      --runtime-file "$cache/type2-runtime-20251108" --mksquashfs-opt -processors --mksquashfs-opt 4 "$appdir" "$name"
    test -s "$name.zsync"
  )
  mv -f -- "$stage/packed/$name" "$output"
  mv -f -- "$stage/packed/$name.zsync" "$output.zsync"
}

case "$mode" in
  --native) build_native "${3:?Native output directory required}" ;;
  --pack) pack "${3:?Native input directory required}" "${4:?AppImage output required}" ;;
  *) echo 'Use --native CACHE OUTPUT_DIR or --pack CACHE NATIVE_DIR OUTPUT.AppImage' >&2; exit 2 ;;
esac
