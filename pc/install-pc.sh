#!/usr/bin/env bash
# Installs the FrameWork PC companion as a systemd user service and pairs it with the Frame.
#   bash pc/install-pc.sh [steamos@frame]
# The optional SSH target receives only the pairing token; omit it to pair later by copying
# ~/.config/framework-pc/pairing.json to the Frame's ~/.config/framework/pc_companion.json.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
dest="${XDG_DATA_HOME:-$HOME/.local/share}/framework-pc"
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
state="${XDG_CONFIG_HOME:-$HOME/.config}/framework-pc"
install -d -m 700 "$dest" "$state"
install -d "$units"
install -m 644 "$here/framework_pc.py" "$dest/framework_pc.py"
install -m 644 "$here/framework-pc.service" "$units/framework-pc.service"
if [[ ! -s "$state/token" ]]; then
  ( umask 077; python3 -c 'import secrets; print(secrets.token_urlsafe(32))' > "$state/token" )
fi
( umask 077; printf '{"token": "%s", "port": 47621}\n' "$(cat "$state/token")" > "$state/pairing.json" )
systemctl --user daemon-reload
systemctl --user enable --now framework-pc.service
systemctl --user restart framework-pc.service
echo "FrameWork PC companion is running on TCP 47621."
if [[ $# -ge 1 ]]; then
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
