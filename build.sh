#!/bin/bash
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later

# build.sh [SRC]
#
# Builds STregone into dist, the folder to copy to the Atari:
# STREGONE.TOS and, in its DATA folder, the game's files.
#
#   1. Fetches STDL (extern/stdl, a submodule) if this clone lacks it.
#   2. Checks, copies and converts the game's files from SRC (default:
#      tmp/Simon1), the DOS CD version of Simon the Sorcerer, into
#      dist/DATA (tools/convert.py). Without them it builds the program
#      alone, and says so.
#   3. Compiles STREGONE.TOS with the m68k-atari-mint cross compiler
#      through stcmd (atarist-toolkit-docker); set CROSS=direct to run
#      make with the compiler on the PATH instead.
#
# Stops at the first step that fails. Needs python3.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
SRC=${1:-tmp/Simon1}

if [ ! -f extern/stdl/include/stdl/stdl.h ]; then
  echo "Fetching STDL..."
  git submodule update --init --recursive
fi

if [ -d "$SRC" ]; then
  python3 -I tools/convert.py "$SRC" dist/DATA
else
  echo "No game files in $SRC: building the program alone (see docs/building.md)." >&2
fi

if [ "${CROSS:-}" = direct ]; then
  make
else
  STCMD_NO_TTY=1 stcmd make
fi
