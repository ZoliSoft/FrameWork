#!/usr/bin/env bash
# Called before installing the matching binary; never opens a runtime connection.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
target="${1:?native install directory}/input-r18"
install -d -m 700 "$target"
for source in "$here"/input/*.json; do
  temporary="$(mktemp "$target/$(basename "$source").XXXXXX")"
  install -m 644 "$source" "$temporary"
  mv -f -- "$temporary" "$target/$(basename "$source")"
done
