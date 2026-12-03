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
# A script is run.sh's commands, one a line (waitfor, waitfile, sleep,
# shot, key, keydown, keyup, click, text, fifo), with # comments; @DIST@
# is the drive (dist), for waitfile. Four kinds of line are not sent:
# cfg lines are written to dist/STREGONE.CFG for the run (and it is
# removed after), env lines (env FF=off) set the run's environment where
# the caller has not, expect names text the program's console must have
# printed by the end, and expectlog text its STREGONE.LOG must hold. A
# run passes when every one is found. Its console log, STREGONE.LOG,
# screenshots and save games go to tmp/runs/NAME-MACHINE, and with SOUND
# on, what `fifo hatari-shortcut recsound` records, as sound.wav. A
# STREGONE.CFG or save games already in dist are kept aside, and put
# back after the runs.
#
# Environment: FF (fast-forward, default on), SOUND (off, the default,
# or on), MONITOR, TOS and HATARI as hatari.sh has them.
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
CMDS=$(grep -v '^[[:space:]]*\(#\|$\|expect \|expectlog \|cfg \|env \)' "$SCRIPT_FILE" \
       | sed "s#@DIST@#$REPO/dist#g" | paste -sd ';' -)
EXPECTS=$(sed -n 's/^[[:space:]]*expect //p' "$SCRIPT_FILE")
EXPECTLOGS=$(sed -n 's/^[[:space:]]*expectlog //p' "$SCRIPT_FILE")
CFGS=$(sed -n 's/^[[:space:]]*cfg //p' "$SCRIPT_FILE")
# the script's environment, under the caller's
while IFS='=' read -r k v; do
  [ -n "$k" ] && [ -z "${!k:-}" ] && export "$k=$v"
done <<< "$(sed -n 's/^[[:space:]]*env //p' "$SCRIPT_FILE")"

# dist doubles as Hatari's drive, and the runs write their own settings
# and save games there: the player's are kept aside while the tests run
# and put back after. A run killed before it could put them back leaves
# them in KEEP, and the next puts them back first, over the run's own.
KEEP=$REPO/tmp/runs/kept
put_back() {
  [ -d "$KEEP" ] || return 0
  find "$KEEP" -maxdepth 1 -type f -exec mv -f {} "$REPO/dist/" \;
  rmdir "$KEEP" 2>/dev/null
  return 0
}
put_back
mkdir -p "$KEEP"
find "$REPO/dist" -maxdepth 1 \( -iname 'simon1.[0-9][0-9][0-9]' -o -iname STREGONE.CFG \) \
  -exec mv {} "$KEEP/" \;
trap put_back EXIT
trap 'exit 130' INT TERM

failed=0
for m in $MACHINES; do
  (
    MACHINE=$m
    . "$REPO/tools/hatari.sh"
    R=$REPO/tmp/runs/$NAME-$m
    rm -rf "$R"
    mkdir -p "$R"
    # Hatari records its sound where its configuration says
    printf '[Sound]\nszYMCaptureFileName = %s/sound.wav\n' "$R" > "$R/hatari.cfg"
    rm -f "$REPO/dist/STREGONE.LOG" "$REPO/dist/STREGONE.CFG"
    # save games, in whatever case Hatari's drive gave their names
    find "$REPO/dist" -maxdepth 1 -iname 'simon1.[0-9][0-9][0-9]' -delete
    [ -n "$CFGS" ] && printf '%s\n' "$CFGS" > "$REPO/dist/STREGONE.CFG"
    case $m in
      tt)     late="--memsize 2 --ttram 4 --addr24 off" ;;
      falcon) late="--memsize 4" ;;
      *)      late="--memsize 4 --cpu-exact on" ;;
    esac
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HATARI=$HATARI TOS=$TOS \
      MACHINE=$m MONITOR=$MONITOR FF=${FF:-on} SOUND=${SOUND:-off} \
      EXTRA="--configfile $R/hatari.cfg" \
      LATE="$late" "$RUN" "$NAME-$m" "$REPO/dist/STREGONE.TOS" 3 "$CMDS" \
      > "$R/run.txt" 2>&1
    OUT=$REPO/extern/stdl/tests/hatari/out
    cp "$OUT/$NAME-$m.log" "$R/console.txt" 2>/dev/null
    cp "$OUT/shots_$NAME-$m"/* "$R/" 2>/dev/null
    cp "$REPO/dist/STREGONE.LOG" "$R/log.txt" 2>/dev/null
    find "$REPO/dist" -maxdepth 1 -iname 'simon1.[0-9][0-9][0-9]' -exec mv {} "$R/" \;
    rm -f "$REPO/dist/STREGONE.CFG"
    tr -d '\r' < "$R/console.txt" 2>/dev/null | grep 'STREGONE' | sed "s/^/$m: /"
    ok=1
    while IFS= read -r want; do
      [ -z "$want" ] && continue
      grep -qF "$want" "$R/console.txt" 2>/dev/null || { echo "$m: missing \"$want\""; ok=0; }
    done <<< "$EXPECTS"
    while IFS= read -r want; do
      [ -z "$want" ] && continue
      grep -qF "$want" "$R/log.txt" 2>/dev/null || { echo "$m: missing \"$want\" in STREGONE.LOG"; ok=0; }
    done <<< "$EXPECTLOGS"
    grep 'STREGONE:\(started\|profile\)' "$R/log.txt" 2>/dev/null | sed "s/^/$m: /"
    if [ $ok = 1 ]; then echo "$m: pass ($R)"; else echo "$m: FAIL ($R)"; exit 1; fi
  ) || failed=1
done
exit $failed
