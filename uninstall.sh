#!/usr/bin/env bash
# Removes only FrameWork's service and files; leaves saved layout unless --purge-data.
set -Eeuo pipefail
if [[ "$(id -u)" -eq 0 ]]; then
  echo 'Run WITHOUT sudo as the SteamOS user.' >&2
  exit 1
fi
UNIT="$HOME/.config/systemd/user/framework.service"
ROOT="$HOME/.local/share/framework"
if [[ -f "$UNIT" ]] && ! grep -q 'FrameWork user service' "$UNIT"; then
  echo 'Refusing to remove a framework.service not owned by FrameWork.' >&2
  exit 1
fi
UID_NOW="$(id -u)"
if [[ -S "/run/user/$UID_NOW/bus" ]]; then
  export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$UID_NOW}"
  export DBUS_SESSION_BUS_ADDRESS="${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/$UID_NOW/bus}"
fi
if [[ -f "$UNIT" ]]; then
  if ! systemctl --user disable --now framework.service; then
    echo 'ERROR: Could not stop service. No files were removed. Run from the Frame desktop session.' >&2
    exit 2
  fi
  rm -- "$UNIT"
  systemctl --user daemon-reload
fi
LAUNCHER="${XDG_DATA_HOME:-$HOME/.local/share}/applications/framework.desktop"
if [[ -f "$LAUNCHER" ]] && grep -q '^X-FrameWork-Managed=true' "$LAUNCHER"; then
  rm -- "$LAUNCHER"
fi
if [[ -d "$ROOT" ]]; then
  rm -rf -- "$ROOT"
fi
if [[ "${1:-}" == '--purge-data' ]]; then
  rm -rf -- "${XDG_CONFIG_HOME:-$HOME/.config}/framework"
  echo 'FrameWork service, files and saved layout removed.'
else
  echo 'FrameWork removed. Saved layout retained in ~/.config/framework.'
fi
echo 'Framey, SteamVR, Valve files, and other applications were not modified.'
