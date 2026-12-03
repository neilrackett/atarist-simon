#!/bin/bash
# Copyright (C) 2026 Neil Rackett
# SPDX-License-Identifier: GPL-3.0-or-later

# test_hatari.sh NAME [MACHINE...]
#
# Runs tests/NAME.txt headless in Hatari on each MACHINE (default: st tt
# falcon, with EmuTOS: 4MB on an ST and a Falcon, 2MB of ST-RAM and 4MB
# of TT-RAM on a TT, as hatari.sh sets them up), through
# STDL's driver, extern/stdl/tests/hatari/run.sh, with dist as the drive
# and STREGONE.TOS started.
#
# A script is run.sh's commands, one a line (waitfor, sleep, shot, key,
# keydown, keyup, click, text), with # comments, and expect lines that
# are not sent: each names text the program's console must have printed
# by the end. A run passes when every expect is found. Its console log
# and screenshots go to tmp/runs/NAME-MACHINE.
#
# Environment: FF (fast-forward, default on), MONITOR, TOS and HATARI as
# hatari.sh has them.
set -u
NAME=$1
shift
MACHINES=${*:-st tt falcon}
REPO=$(cd "$(dirname "$0")/.." && pwd)
SCRIPT_FILE=$REPO/tests/$NAME.txt
RUN=$REPO/extern/stdl/tests/hatari/run.sh
[ -f "$SCRIPT_FILE" ] || { echo "No $SCRIPT_FILE" >&2; exit 2; }
[ -f "$REPO/dist/STREGONE.TOS" ] || { echo "No build: run build.sh first." >&2; exit 2; }

# the commands, joined for run.sh; the expectations, one a line
CMDS=$(grep -v '^[[:space:]]*\(#\|$\|expect \)' "$SCRIPT_FILE" | paste -sd ';' -)
EXPECTS=$(sed -n 's/^[[:space:]]*expect //p' "$SCRIPT_FILE")

failed=0
for m in $MACHINES; do
  (
    MACHINE=$m
    . "$REPO/tools/hatari.sh"
    R=$REPO/tmp/runs/$NAME-$m
    rm -rf "$R"
    mkdir -p "$R"
    : > "$R/hatari.cfg"
    case $m in
      tt)     late="--memsize 2 --ttram 4 --addr24 off" ;;
      falcon) late="--memsize 4" ;;
      *)      late="--memsize 4 --cpu-exact on" ;;
    esac
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HATARI=$HATARI TOS=$TOS \
      MACHINE=$m MONITOR=$MONITOR FF=${FF:-on} EXTRA="--configfile $R/hatari.cfg" \
      LATE="$late" "$RUN" "$NAME-$m" "$REPO/dist/STREGONE.TOS" 3 "$CMDS" \
      > "$R/run.txt" 2>&1
    OUT=$REPO/extern/stdl/tests/hatari/out
    cp "$OUT/$NAME-$m.log" "$R/console.txt" 2>/dev/null
    cp "$OUT/shots_$NAME-$m"/* "$R/" 2>/dev/null
    tr -d '\r' < "$R/console.txt" 2>/dev/null | grep 'STREGONE' | sed "s/^/$m: /"
    ok=1
    while IFS= read -r want; do
      [ -z "$want" ] && continue
      grep -qF "$want" "$R/console.txt" 2>/dev/null || { echo "$m: missing \"$want\""; ok=0; }
    done <<< "$EXPECTS"
    if [ $ok = 1 ]; then echo "$m: pass ($R)"; else echo "$m: FAIL ($R)"; exit 1; fi
  ) || failed=1
done
exit $failed
