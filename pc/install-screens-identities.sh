#!/usr/bin/env bash
# Register visible names for the portal's per-capture application identities.
set -euo pipefail
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
install -d "$apps"
for slot in '' 1 2 3 4 5 6 7 8; do
  identity=org.framework.Screens
  title='FrameWork Monitors'
  if [[ -n "$slot" ]]; then identity+=".Virtual$slot"; title="FrameWork Virtual Monitor $slot"; fi
  temporary="$(mktemp "$apps/$identity.desktop.XXXXXX")"
  cat > "$temporary" <<ENTRY
[Desktop Entry]
Type=Application
Name=$title
Exec=false
NoDisplay=true
Icon=video-display
Categories=Utility;
ENTRY
  chmod 644 "$temporary"
  mv -f -- "$temporary" "$apps/$identity.desktop"
done
