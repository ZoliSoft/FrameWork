#!/usr/bin/env bash
# Fetches KnockThru's Steam Frame motion recordings (MIT, github.com/VioletTides/KnockThru) into
# tests/data/knocks for tests/test_native_gestures.py. Pinned to one commit and checked by SHA-256.
set -euo pipefail
COMMIT=a7a13941e0a997637c6d1c47f58de78a5887d225
DEST="$(cd "$(dirname "$0")/.." && pwd)/tests/data/knocks"
mkdir -p "$DEST"
while read -r sum name; do
  if [[ -f "$DEST/$name" ]] && echo "$sum  $DEST/$name" | sha256sum -c --quiet - 2>/dev/null; then continue; fi
  curl -fsSL -o "$DEST/$name.part" "https://raw.githubusercontent.com/VioletTides/KnockThru/$COMMIT/tests/data/$name"
  echo "$sum  $DEST/$name.part" | sha256sum -c --quiet -
  mv "$DEST/$name.part" "$DEST/$name"
  echo "fetched $name"
done <<'SUMS'
f881bcd9be3b295aad4466c92d100b557d82ae28460ae7b75359ad9bce951e3c fast.csv.gz
a89f3db6ed1bcf6eb6cfbadab64df82e3b02053970bbc4421aa11d6a576a3c3e headset.csv.gz
87c01f53f5a418ac76b39aee301970176c059c8fc7c01898f6bb7bef5c1b1a59 play.csv.gz
d786f754dc8a8636ca04977aa33d71cf3ead0e42e1354fb2badd54a685ac999d noise.csv.gz
78e8fe4b245b646ba0de9a26779ebb546fc7f7e86c4c5b3f14bfac59ce881cb5 straps.csv.gz
76c534f2f5b09eef567dd12c9e81e7c6088e955062aca7d8e43789f593818e9c surface.csv.gz
9db6a1880d887f2378260fbdb5404a44897d9567fc0a3b52b9ff833d3bad6d22 together.csv.gz
SUMS
