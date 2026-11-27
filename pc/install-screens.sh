#!/usr/bin/env bash
# Stage a Screens-only update. Never restart a service or a connected OpenVR client.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
dest="${XDG_DATA_HOME:-$HOME/.local/share}/framework-pc"
install -d -m 700 "$dest" "$dest/native"
bash "$here/install-screens-identities.sh"
bash "$here/install-screens-input.sh" "$dest/native"
bash "$here/build-screens.sh" "$dest/native/framework_screens"
stage_file() {
  local source="$1" name="$2" temporary
  temporary="$(mktemp "$dest/$name.XXXXXX")"
  if ! install -m 644 "$source" "$temporary"; then
    rm -f -- "$temporary"
    return 1
  fi
  mv -f -- "$temporary" "$dest/$name"
}
stage_file "$here/screensctl.py" screensctl.py
stage_file "$here/stream_budget.py" stream_budget.py
stage_file "$here/../framework/cdp.py" cdp.py
stage_file "$here/hostos.py" hostos.py
stage_file "$here/selfsigned.py" selfsigned.py
stage_file "$here/../framework/screen_docking.py" screen_docking.py
stage_file "$here/../framework/icon_artwork.py" icon_artwork.py
stage_file "$here/../framework/app_icon.py" app_icon.py
stage_file "$here/../framework/release_files.py" release_files.py
stage_file "$here/frame_install.py" frame_install.py
stage_file "$here/../native/framework.svg" framework-template.svg
install -d "$dest/pc_gui"
for part in "$here"/pc_gui/*.py; do stage_file "$part" "pc_gui/${part##*/}"; done
for part in "$dest"/pc_gui/*.py; do [[ -e "$here/pc_gui/${part##*/}" ]] || rm -f -- "$part"; done
stage_file "$here/framework_gui.py" framework_gui.py
stage_file "$here/frame_panel.html" frame_panel.html
stage_file "$here/framework_pc.py" framework_pc.py
stage_file "$here/../modules/dock_folders/main_ui.js" main_ui.js
python3 -m py_compile "$dest/screensctl.py" "$dest/framework_gui.py" "$dest"/pc_gui/*.py "$dest/framework_pc.py" "$dest/screen_docking.py" "$dest/app_icon.py" "$dest/icon_artwork.py" "$dest/frame_install.py" "$dest/release_files.py"
echo 'Screens update staged. The running helper and SteamVR connection remain unchanged.'
echo 'Quit SteamVR normally and start it again to load the new helper.'
echo 'Restart the PC companion and GUI to load the monitor API and Settings → PC Companion → Monitors:'
echo 'systemctl --user restart framework-pc.service framework-pc-gui.service'
