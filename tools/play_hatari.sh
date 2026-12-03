#!/bin/bash
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later

# play_hatari.sh
#
# Plays the build (build.sh) in a Hatari window, with dist as its drive
# and STREGONE.TOS started. The machine is hatari.sh's: MACHINE=st, ste
# (the default), megaste, tt or falcon, with hatari.sh's memory.
set -eu
. "$(dirname "$0")/hatari.sh"
[ -f "$REPO/dist/STREGONE.TOS" ] || { echo "No build: run build.sh first." >&2; exit 1; }
mkdir -p "$REPO/tmp"
CFG=$REPO/tmp/hatari-play.cfg
: > "$CFG"
exec "$HATARI" --configfile "$CFG" --tos "$TOS" "${MACHINE_FLAGS[@]}" \
  --monitor "$MONITOR" --fast-boot on --confirm-quit false --sound 44100 \
  "$REPO/dist/STREGONE.TOS"
