#!/usr/bin/env bash
# The release workflow runs this in an almalinux:9 container, as root: its C library (2.34) is older than the
# one the AppImage is built against, so everything has to run on the bundled one (pc/glibc-run.sh).
#   check-older-linux.sh FrameWork-PC.AppImage
set -euo pipefail
if (( EUID == 0 )); then
  dnf install -y -q --setopt=retries=10 nss mesa-libEGL mesa-libGL mesa-libgbm libxkbcommon fontconfig dbus-libs \
    libXcomposite libXdamage libXrandr libXtst libxkbfile alsa-lib glib2 pipewire-libs vulkan-loader util-linux
  useradd --create-home tester
  install -m 755 "$1" /home/tester/FrameWork-PC.AppImage
  exec runuser -u tester -- env HOME=/home/tester bash "$(realpath "$0")" /home/tester/FrameWork-PC.AppImage
fi
cd "$HOME"
export LANG=C.UTF-8 QT_QPA_PLATFORM=offscreen APPIMAGE_EXTRACT_AND_RUN=1
export QTWEBENGINE_DISABLE_SANDBOX=1   # a container has no user namespaces for it
unset XDG_DATA_HOME XDG_CONFIG_HOME
# No systemd here: the installer only needs to hear that the PC App started.
mkdir -p bin
printf '%s\n' '#!/bin/sh' 'case "$*" in *is-active*gui*) echo active ;; *is-active*) exit 1 ;; esac' > bin/systemctl
chmod +x bin/systemctl
export PATH="$HOME/bin:$PATH"
"$1" --check
"$1" --install
installed="$HOME/.local/share/framework-pc"
cat > page.py <<'PY'
import os, subprocess, sys
from PySide6.QtCore import QTimer
from PySide6.QtWebEngineWidgets import QWebEngineView
from PySide6.QtWidgets import QApplication
libraries = [line.split()[-1] for line in open('/proc/self/maps') if line.rstrip().endswith('/libc.so.6')]
assert libraries and all('/framework-pc/glibc/' in name for name in libraries), libraries
assert os.path.samefile(os.path.dirname(sys.executable), os.path.dirname(os.readlink('/proc/self/exe'))), sys.executable
subprocess.run([sys.executable, '-I', '-c', 'import ssl'], check=True)   # the PC App starts itself like this
subprocess.run(['ls', '/'], check=True, stdout=subprocess.DEVNULL)       # and the system's own programs
app, view = QApplication(sys.argv), QWebEngineView()
view.loadFinished.connect(lambda ok: view.page().runJavaScript(
    'document.title', lambda title: app.exit(0 if ok and title == 'loaded' else 1)))
view.setHtml('<title>loaded</title>')
QTimer.singleShot(60000, lambda: app.exit(2))
sys.exit(app.exec())
PY
"$installed"/runtime/*/bin/python3 -I page.py
"$installed/native/framework_screens"
echo "Runs on $(getconf GNU_LIBC_VERSION) with the bundled C library."
