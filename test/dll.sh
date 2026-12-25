#!/bin/bash
# Runs the plugin's own DLL in a stand-in for the game: the tests' program, by the game's name, with the
# DLL where the game would have it. On Linux it runs on Wine (run.sh says what that needs), on Windows
# (Git Bash) by itself.
# Usage: bash dll.sh <the output folder of build.sh> <Underfoot.dll>
set -e
here=$(cd "$(dirname "$0")" && pwd); out=$(cd "$1" && pwd); dll=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
mkdir -p "$out/game/Data/F4SE/Plugins"; cp "$out/harness.exe" "$out/game/Fallout4.exe"; cp "$dll" "$out/game/Data/F4SE/Plugins/Underfoot.dll"
[ -f "$out/d3dcompiler_47.dll" ] && cp "$out/d3dcompiler_47.dll" "$out/game/"  # the library asks for it, and Wine has none of its own
if command -v cygpath >/dev/null; then cd "$out/game"; set +e; ./Fallout4.exe dll | tr -d '\r'; exit "${PIPESTATUS[0]}"; fi
UNDERFOOT_PROGRAM=Fallout4.exe WINEPREFIX=${WINEPREFIX:-$out/prefix} bash "$here/run.sh" "$out/game" dll
