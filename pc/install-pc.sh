#!/usr/bin/env bash
# Installs the FrameWork PC companion as a systemd user service and pairs it with the Frame.
#   bash pc/install-pc.sh [steamos@frame]
# The optional SSH target receives only the pairing (token and certificate fingerprint); omit it
# to pair later by copying
# ~/.config/framework-pc/pairing.json to the Frame's ~/.config/framework/pc_companion.json.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
dest="${XDG_DATA_HOME:-$HOME/.local/share}/framework-pc"
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
state="${XDG_CONFIG_HOME:-$HOME/.config}/framework-pc"
install -d -m 700 "$dest" "$state"
# A failed update leaves the version that was installed: the files, service units and launcher
# entry this script replaces are copied first and put back if any step fails. The copy stays as
# framework-pc.previous until the next install.
previous="$dest.previous"
desktop_file="${XDG_DATA_HOME:-$HOME/.local/share}/applications/org.framework.PCCompanion.desktop"
committed=false
restarted=false
had_install=false
if [[ -f "$dest/framework_gui.py" ]]; then
  had_install=true
  rm -rf -- "$previous.tmp"
  mkdir -p "$previous.tmp/files" "$previous.tmp/units"
  cp -a "$dest/." "$previous.tmp/files/"
  for unit in framework-pc.service framework-pc-gui.service; do
    if [[ -f "$units/$unit" ]]; then cp -a "$units/$unit" "$previous.tmp/units/"; fi
  done
  if [[ -f "$desktop_file" ]]; then cp -a "$desktop_file" "$previous.tmp/"; fi
  rm -rf -- "$previous"
  mv -- "$previous.tmp" "$previous"
fi
rollback() {
  local status=$?
  trap - EXIT
  if [[ "$committed" != true ]]; then
    if [[ "$had_install" == true ]]; then
      echo 'The PC companion update stopped; restoring the version that was installed.' >&2
      rm -rf -- "$dest"
      cp -a "$previous/files" "$dest"
      for unit in "$previous"/units/*.service; do
        if [[ -e "$unit" ]]; then cp -a "$unit" "$units/"; fi
      done
      if [[ -f "$previous/${desktop_file##*/}" ]]; then cp -a "$previous/${desktop_file##*/}" "$desktop_file"; fi
      systemctl --user daemon-reload >/dev/null 2>&1 || true
      if [[ "$restarted" == true ]]; then
        systemctl --user restart framework-pc.service framework-pc-gui.service >/dev/null 2>&1 || true
      fi
    else
      echo 'The PC companion install stopped before it finished.' >&2
    fi
  fi
  exit "$status"
}
trap rollback EXIT
bash "$here/install-screens-identities.sh"
content_root="$HOME/Documents/FrameWork"
install -d -m 700 "$content_root" "$content_root/Transfer" "$content_root/Logs" \
  "$content_root/Boot_Videos" "$content_root/Splash_Images"
# v1.0.18–1.0.20 kept splash PNGs in the content root; they belong in Splash_Images.
for image in "$content_root"/*; do
  if [[ "${image,,}" == *.png && -f "$image" && ! -L "$image" && ! -e "$content_root/Splash_Images/${image##*/}" ]]; then
    mv -- "$image" "$content_root/Splash_Images/"
  fi
done
install -d "$units"
install -m 644 "$here/framework_pc.py" "$dest/framework_pc.py"
# M0 is an on-demand diagnostic, never run by the installer or status polling.
install -m 644 "$here/screens_probe.py" "$dest/screens_probe.py"
install -m 644 "$here/screensctl.py" "$dest/screensctl.py"
install -m 644 "$here/stream_budget.py" "$dest/stream_budget.py"
install -m 644 "$here/../framework/cdp.py" "$dest/cdp.py"
install -m 644 "$here/screens_ui.py" "$dest/screens_ui.py"
# Screens is an opt-in M1 build until its headset/performance gate is accepted.
# Building/staging never registers an app, enables capture or starts an OpenVR client.
if [[ "${FRAMEWORK_PC_BUILD_SCREENS:-0}" == 1 ]]; then
  bash "$here/install-screens-input.sh" "$dest/native"
  bash "$here/build-screens.sh" "$dest/native/framework_screens"
fi
python3 -c 'import PySide6.QtWebEngineWidgets, PySide6.QtWebChannel' || {
  echo 'The FrameWork GUI needs PySide6 with Qt WebEngine and WebChannel.' >&2
  exit 1
}
install -m 644 "$here/framework_gui.py" "$dest/framework_gui.py"
# The app's parts (pc_gui/); framework_gui.py puts its own folder on the import path.
install -d "$dest/pc_gui"
for part in "$dest"/pc_gui/*.py; do [[ -e "$here/pc_gui/${part##*/}" ]] || rm -f -- "$part"; done
install -m 644 "$here"/pc_gui/*.py "$dest/pc_gui/"
install -m 644 "$here/frame_panel.html" "$dest/frame_panel.html"
install -m 644 "$here/../modules/dock_folders/main_ui.js" "$dest/main_ui.js"
install -m 644 "$here/../framework/customization.py" "$dest/customization.py"
install -m 644 "$here/../framework/desktop_utilities.py" "$dest/desktop_utilities.py"
install -m 644 "$here/frame_install.py" "$dest/frame_install.py"
tar -czf "$dest/frame-install.tar.gz" -C "$here/.." framework modules native tools frameworkd.py frameworkctl.py install.sh
install -m 644 "$here/../native/framework.svg" "$dest/framework.svg"
install -m 644 "$here/../native/framework.svg" "$dest/framework-template.svg"
install -m 644 "$here/../framework/vrsettings.py" "$dest/vrsettings.py"
install -m 644 "$here/../framework/screen_docking.py" "$dest/screen_docking.py"
install -m 644 "$here/framework-pc.service" "$units/framework-pc.service"
install -m 644 "$here/framework-pc-gui.service" "$units/framework-pc-gui.service"
python3 -m py_compile "$dest/framework_pc.py" "$dest/framework_gui.py" "$dest"/pc_gui/*.py "$dest/customization.py" "$dest/desktop_utilities.py" "$dest/frame_install.py" "$dest/screens_probe.py" "$dest/screensctl.py" "$dest/screens_ui.py" "$dest/screen_docking.py"
if [[ ! -s "$state/token" ]]; then
  ( umask 077; python3 -c 'import secrets; print(secrets.token_urlsafe(32))' > "$state/token" )
fi
# The pairing the Frame receives: the token, the port and this PC's TLS certificate fingerprint.
python3 "$dest/framework_pc.py" --pairing
systemctl --user daemon-reload
systemctl --user enable framework-pc.service
systemctl --user enable framework-pc-gui.service
if [[ "${FRAMEWORK_PC_DEFER_RESTART:-0}" != 1 ]]; then
  restarted=true
  systemctl --user restart framework-pc.service
  # Ask any launcher-started GUI to quit before taking over its single-instance socket.
  # Then wait until it has gone: a new window started while the old one is still closing hands
  # over to it and exits, and the old one then quits too, leaving no window at all.
  python3 -c 'import os, time; from PySide6.QtNetwork import QLocalSocket
name = f"framework-pc-gui-{os.getuid()}"
s = QLocalSocket(); s.connectToServer(name)
if s.waitForConnected(250):
    s.write(b"quit"); s.waitForBytesWritten(500)
    for _ in range(50):
        time.sleep(0.1)
        probe = QLocalSocket(); probe.connectToServer(name)
        if not probe.waitForConnected(100):
            break
        probe.abort()' || true
  systemctl --user stop framework-pc-gui.service
  systemctl --user start framework-pc-gui.service
  sleep 0.3
  if [[ "$(systemctl --user is-active framework-pc-gui.service)" != active ]]; then
    echo 'The GUI service did not take over its single-instance socket. Close any older FrameWork PC window and rerun this installer.' >&2
    exit 1
  fi
fi
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
install -d "$apps"
cat > "$apps/org.framework.PCCompanion.desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=FrameWork PC
GenericName=Steam Frame companion
Comment=Open the FrameWork workstation controls
Exec=/usr/bin/python3 $dest/framework_gui.py
Icon=$dest/framework.svg
Terminal=false
Categories=Utility;Settings;
StartupWMClass=org.framework.PCCompanion
DESKTOP
committed=true
if [[ "${FRAMEWORK_PC_DEFER_RESTART:-0}" == 1 ]]; then
  echo 'PC companion files installed. Application Restart is required to apply the update.'
else
  echo "FrameWork PC companion and tray are running. Open FrameWork PC from the app launcher."
fi
if [[ $# -ge 1 ]]; then
  ssh "$1" 'install -d -m 700 ~/.config/framework'
  scp -q "$state/pairing.json" "$1:.config/framework/pc_companion.json"
  ssh "$1" 'chmod 600 ~/.config/framework/pc_companion.json'
  echo "Paired with $1."
fi
if systemctl is-active --quiet ufw 2>/dev/null; then
  echo
  # The local IPv4 subnets this PC is on; the Frame connects from one of them.
  nets=$(ip -4 -o route show scope link 2>/dev/null | awk '$1 ~ /\// && $1 !~ /^169\.254\./ {print $1}' | sort -u)
  echo "ufw is active. Allow the Frame's network to reach the companion (the one the Frame is on):"
  for net in ${nets:-<frame-subnet>/24}; do
    echo "  sudo ufw allow from $net to any port 47621 proto tcp comment 'FrameWork PC companion'"
  done
fi
