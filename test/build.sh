#!/bin/bash
# Builds the tests with zig's compiler, for Windows. Nothing of the library or the game is needed. The
# program carries the game's version, so that it can stand in for the game's file (dll.sh).
# On Linux, run.sh then runs them on Wine. On Windows (Git Bash), run harness.exe itself.
# Usage: bash build.sh <an output folder>
#   zig: pip install --require-hashes -r requirements.txt
set -e
native() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else echo "$1"; fi; }  # zig is a Windows program there, and wants Windows' own paths
if command -v cygpath >/dev/null; then python=python; else python=python3; fi
here=$(cd "$(dirname "$0")" && pwd); src=$here/../src; [ -d "$src" ] || src=$here/../repo/src  # in the repository, or in the hand-over folder
src=$(cd "$src" && pwd); mkdir -p "$1"; out=$(cd "$1" && pwd); cd "$here"
"$python" cut_main.py "$(native "$src/main.cpp")" "$(native "$out/main_cut.inl")"
sources=(); for one in Feet Globals Ground Guard Kinds Lists LogFile Marks Materials Memory Order Underfoot Worn; do sources+=("$(native "$src/$one.cpp")"); done
"$python" -m ziglang c++ -target x86_64-windows-gnu -std=c++23 -fms-extensions -O2 -Wall -Wextra -Wno-language-extension-token -Wno-unused-function -include pre.h \
	-I. -I"$(native "$src")" -I"$(native "$out")" harness.cpp loader_win.cpp bad_write.cpp stand_in.rc "${sources[@]}" -o "$(native "$out")/harness.exe" -lole32 -lshell32 -luuid
