#!/bin/bash
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later

# build.sh [SRC...]
#
# Builds Simon into dist, the folder to copy to the Atari:
# SIMON.TOS and, in its DATA folder, the game's files.
#
#   1. Fetches STDL (extern/stdl, a submodule) if this clone lacks it.
#   2. Checks, copies and converts the game's files from each SRC
#      (default: tmp/Simon1, tmp/amiga and tmp/demo, where they are),
#      the DOS CD version of Simon the Sorcerer, the Amiga's disks or
#      the CD demo's zip from ScummVM, into dist/DATA/DOSCD,
#      dist/DATA/OCS or dist/DATA/DEMO (tools/convert.py). Without
#      them it builds the program alone, and says so.
#   3. Compiles SIMON.TOS with the m68k-atari-mint cross compiler
#      through stcmd (atarist-toolkit-docker); set CROSS=direct to run
#      make with the compiler on the PATH instead.
#
# Stops at the first step that fails. Needs python3.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
if [ $# -gt 0 ]; then
  SRCS=("$@")
else
  SRCS=()
  for d in tmp/Simon1 tmp/amiga tmp/demo; do
    [ -d "$d" ] && SRCS+=("$d")
  done
fi

if [ ! -f extern/stdl/include/stdl/stdl.h ]; then
  echo "Fetching STDL..."
  git submodule update --init --recursive
fi

if [ ${#SRCS[@]} -eq 0 ]; then
  echo "No game files in tmp/Simon1, tmp/amiga or tmp/demo: building the program alone (see docs/building.md)." >&2
fi
for src in "${SRCS[@]+"${SRCS[@]}"}"; do
  if [ -d "$src" ]; then
    python3 -I tools/convert.py "$src" dist/DATA
  else
    echo "No game files in $src: building the program alone (see docs/building.md)." >&2
  fi
done

if [ "${CROSS:-}" = direct ]; then
  make
else
  STCMD_NO_TTY=1 stcmd make
fi
