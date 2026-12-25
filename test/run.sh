#!/bin/bash
# Runs the tests on Wine. On Windows itself, run harness.exe.
# Usage: bash run.sh <the output folder> [a test's number, or nothing for all of them but the DLL's own]
#   wine64 9.0: apt install wine64
# Wine needs a runtime folder of its own, or it dies at once with "free(): invalid pointer".
set -e
out=$(cd "$1" && pwd)
export LC_ALL=C.UTF-8 XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)} WINEARCH=win64 WINEPREFIX=${WINEPREFIX:-$out/prefix} WINEDEBUG=${WINEDEBUG:--all} WINEDLLOVERRIDES="mscoree=;mshtml=;winedbg.exe=d"
mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
wine=$(command -v wine64 || echo /usr/lib/wine/wine64); cd "$out"
[ -d "$WINEPREFIX/drive_c/windows" ] || timeout 120 "$wine" wineboot -i >/dev/null 2>&1 || true
timeout 600 "$wine" "${UNDERFOOT_PROGRAM:-harness.exe}" $2 2>/dev/null | tr -d '\r'
