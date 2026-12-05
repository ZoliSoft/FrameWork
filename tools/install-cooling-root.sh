#!/usr/bin/env bash
# Run with sudo on the Frame. Installs a root-owned wrapper for Valve's stock fan service.
# install.sh runs it (with the Frame password) and uninstall.sh puts stock back; by hand:
#   --restore-stock  Valve's fan control again (the controller's files stay)
#   --uninstall      Valve's fan control again and the controller's files removed
set -Eeuo pipefail
if [[ "$(id -u)" -ne 0 || -z "${SUDO_USER:-}" || "$SUDO_USER" == root ]]; then
  echo 'Run this script with sudo from the steamos account.' >&2
  exit 1
fi
SOURCE_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
ROOT_DIR='/var/lib/framework-cooling'
DROPIN_DIR='/etc/systemd/system/deckard-fan-control.service.d'
DROPIN="$DROPIN_DIR/framework-cooling.conf"
STOCK='/usr/share/deckard-fan-control/fancontrol.py'
CONFIG_HOME="$(getent passwd "$SUDO_USER" | cut -d: -f6)"
CONFIG="$CONFIG_HOME/.config/framework/layout.json"
if [[ ! -f "$STOCK" ]]; then
  echo 'Stock fan controller is missing.' >&2
  exit 1
fi

# Putting stock back removes only FrameWork's own override, whatever else is there.
if [[ "${1:-}" == --restore-stock || "${1:-}" == --uninstall ]]; then
  if [[ -f "$DROPIN" ]] && ! grep -q 'FrameWork Cooling managed override' "$DROPIN"; then
    echo 'The Cooling override was changed; refusing to remove it.' >&2
    exit 1
  fi
  rm -f -- "$DROPIN"
  systemctl daemon-reload
  # Stopping the controller also puts the stock clock limits back.
  systemctl restart deckard-fan-control.service
  systemctl is-active --quiet deckard-fan-control.service
  if [[ "$1" == --uninstall ]]; then rm -rf -- "$ROOT_DIR"; fi
  echo 'Stock fan control restored.'
  exit 0
fi
if [[ $# -ne 0 ]]; then
  echo 'Usage: sudo bash tools/install-cooling-root.sh [--restore-stock | --uninstall]' >&2
  exit 1
fi
if [[ -d "$DROPIN_DIR" ]]; then
  for candidate in "$DROPIN_DIR"/*.conf; do
    [[ ! -e "$candidate" || "$candidate" == "$DROPIN" ]] || {
      echo "Another fan controller override exists: $candidate" >&2; exit 1;
    }
  done
fi
# A missing configuration is fine: the controller runs stock until Cooling saves a profile.
ACTIVE_DROPINS="$(systemctl show deckard-fan-control.service -p DropInPaths --value)"
if [[ -n "$ACTIVE_DROPINS" && "$ACTIVE_DROPINS" != "$DROPIN" ]]; then
  echo "Another fan controller override is active: $ACTIVE_DROPINS" >&2
  exit 1
fi
if [[ -f "$DROPIN" ]] && ! grep -q 'FrameWork Cooling managed override' "$DROPIN"; then
  echo 'The existing Cooling override was changed; refusing to overwrite it.' >&2
  exit 1
fi
BACKUP="$(mktemp -d /tmp/framework-cooling-install.XXXXXXXX)"
OLD_DROPIN=false
OLD_FILES=false
if [[ -f "$DROPIN" ]]; then cp -a "$DROPIN" "$BACKUP/override"; OLD_DROPIN=true; fi
if [[ -d "$ROOT_DIR" ]]; then cp -a "$ROOT_DIR" "$BACKUP/code"; OLD_FILES=true; fi
COMMITTED=false
rollback() {
  local result=$?
  trap - EXIT
  if [[ "$COMMITTED" != true ]]; then
    echo 'Cooling installation failed; restoring previous fan control.' >&2
    if [[ "$OLD_DROPIN" == true ]]; then cp -a "$BACKUP/override" "$DROPIN"; else rm -f -- "$DROPIN"; fi
    if [[ "$OLD_FILES" == true ]]; then
      cp -a "$BACKUP/code/." "$ROOT_DIR/"
    fi
    systemctl daemon-reload || true
    systemctl restart deckard-fan-control.service || true
  fi
  rm -rf -- "$BACKUP"
  exit "$result"
}
trap rollback EXIT
install -d -m 0755 "$ROOT_DIR" "$DROPIN_DIR"
install -m 0644 "$SOURCE_DIR/tools/cooling_controller.py" "$ROOT_DIR/controller.py"
install -m 0644 "$SOURCE_DIR/framework/cooling.py" "$ROOT_DIR/cooling.py"
install -m 0644 "$SOURCE_DIR/framework/conflicts.py" "$ROOT_DIR/conflicts.py"
install -m 0644 "$SOURCE_DIR/framework/perf_profiles.py" "$ROOT_DIR/perf_profiles.py"
python3 -m py_compile "$ROOT_DIR/controller.py" "$ROOT_DIR/cooling.py" "$ROOT_DIR/conflicts.py" "$ROOT_DIR/perf_profiles.py"
cat > "$DROPIN" <<UNIT
# FrameWork Cooling managed override
[Service]
ExecStart=
ExecStart=/usr/bin/python3 $ROOT_DIR/controller.py $CONFIG $SUDO_USER
UNIT
chmod 0644 "$DROPIN"
systemctl daemon-reload
START_TIME="$(date +%s)"
systemctl restart deckard-fan-control.service
for _ in {1..12}; do
  if systemctl is-active --quiet deckard-fan-control.service &&
     [[ -f /run/framework-cooling/status.json ]] &&
     python3 -c 'import json,sys; from pathlib import Path; s=json.loads(Path("/run/framework-cooling/status.json").read_text()); sys.exit(0 if s.get("mode") in ("stock", "custom") and s.get("updated_at", 0) >= int(sys.argv[1]) else 1)' "$START_TIME"; then
    COMMITTED=true
    echo 'FrameWork Cooling controller installed and active.'
    exit 0
  fi
  sleep 1
done
echo 'Cooling controller did not become healthy.' >&2
exit 2
