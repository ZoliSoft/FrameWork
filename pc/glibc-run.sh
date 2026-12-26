#!/usr/bin/env bash
# The AppImage brings its own C library for systems whose own is older than the one FrameWork is built
# against, or isn't glibc. There, install-pc.sh keeps a bundled program as NAME.bin and puts this script in
# its place. Newer systems use their own C library: their graphics drivers need it.
# Sourced (tools/appimage/AppRun), it only defines the function.
set -euo pipefail

# needs_bundled_glibc FOLDER: is this system's C library older than the one in FOLDER?
needs_bundled_glibc() {
  local host
  host="$(getconf GNU_LIBC_VERSION 2>/dev/null)" || return 0
  [[ "$host" == 'glibc '* ]] || return 0
  ! printf '%s\n' "$(<"$1/version")" "$host" | sort -V -C
}

if [[ "${BASH_SOURCE[0]}" != "$0" ]]; then return 0; fi
program="$(readlink -f -- "$0")"
folder="${program%/*}"
# Checked at every start: the system may have been upgraded since.
if needs_bundled_glibc "$folder/glibc"; then
  # The loader is copied beside the program and named after it: programs find their files, and are found
  # by name, through the file that was started. --library-path isn't passed on to the system's own programs.
  exec "$program.loader" --argv0 "$0" \
    --library-path "$folder/glibc${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$program.bin" "$@"
fi
exec -a "$0" "$program.bin" "$@"
