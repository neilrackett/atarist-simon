# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later

# hatari.sh: sourced by play_hatari.sh and test_hatari.sh.
#
# Sets REPO (the project's folder), HATARI, TOS, MACHINE, MONITOR and
# MACHINE_FLAGS, Hatari's options for the machine STregone is to run on,
# with EmuTOS: 4MB of ST-RAM on an ST and a Falcon, as the least it
# needs, and on a TT 2MB of ST-RAM and 4MB of TT-RAM, as a real one has.
# TT-RAM needs 32-bit addressing, and Hatari stops to ask without it.
#
# Environment:
#   MACHINE  st, ste (the default), megaste, tt or falcon
#   MONITOR  vga or rgb (default: vga on a TT or a Falcon, rgb otherwise);
#            tv too for a Falcon
#   TOS      the TOS image (default: EmuTOS's in tmp/tos, etos256uk.img
#            for an ST or an STE, etos512uk.img for a TT or a Falcon;
#            docs/testing.md says where to get them)
#   HATARI   the emulator (default: hatari on the PATH, else the Mac app)
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
HATARI=${HATARI:-$(command -v hatari || echo /Applications/Hatari.app/Contents/MacOS/hatari)}
MACHINE=${MACHINE:-ste}
case $MACHINE in
  tt)     TOS=${TOS:-$REPO/tmp/tos/etos512uk.img}; MONITOR=${MONITOR:-vga}
          MACHINE_FLAGS=(--machine tt --mmu off --memsize 2 --ttram 4 --addr24 off) ;;
  falcon) TOS=${TOS:-$REPO/tmp/tos/etos512uk.img}; MONITOR=${MONITOR:-vga}
          MACHINE_FLAGS=(--machine falcon --mmu off --fpu none --memsize 4) ;;
  st|ste|megaste)
          TOS=${TOS:-$REPO/tmp/tos/etos256uk.img}; MONITOR=${MONITOR:-rgb}
          MACHINE_FLAGS=(--machine "$MACHINE" --memsize 4) ;;
  *)      echo "MACHINE is st, ste, megaste, tt or falcon" >&2; exit 2 ;;
esac
[ -f "$TOS" ] || { echo "No TOS image at $TOS: set TOS to one (docs/testing.md)." >&2; exit 1; }
