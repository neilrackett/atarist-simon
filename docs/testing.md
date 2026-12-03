# Testing STregone

STregone is tested in [Hatari](https://www.hatari-emu.org), headless, by
scripts in `tests/`, on the machines it is for: an ST and a Falcon with
4MB, the least it needs, and a TT with 2MB of ST-RAM and 4MB of TT-RAM,
as real ones are often fitted. On a TT the program and its heap go in
TT-RAM, and ST-RAM keeps the screen and the sound.

## TOS images

The scripts run EmuTOS, which is free: `etos256uk.img` for an ST or an
STE and `etos512uk.img` for a TT or a Falcon, from
[EmuTOS's downloads](https://emutos.sourceforge.io/download.html), in
`tmp/tos`. `TOS=` runs another image.

## Running a script

```
tools/test_hatari.sh smoke                 # an ST, a TT and a Falcon
tools/test_hatari.sh smoke ste megaste     # other machines
make test                                  # build.sh, then smoke
```

Each run starts `dist/STREGONE.TOS` with `dist` as the drive, through
STDL's driver (`extern/stdl/tests/hatari/run.sh`), fast-forwarded
(`FF=off` for real time). Its console's log and screenshots go to
`tmp/runs/NAME-MACHINE`, and each machine's lines from STREGONE are shown
with whether it passed.

## Writing a script

A script is the driver's commands, one a line, with `#` comments:

| Command | What it does |
| --- | --- |
| `waitfor TEXT` | waits until the console has printed TEXT |
| `sleep N` | waits N seconds |
| `shot` | takes a screenshot |
| `key VAL`, `keydown VAL`, `keyup VAL` | an ST scancode (0x01 is Esc); a key is `keydown`, `sleep 0.3`, `keyup`, as a press and release in one frame can be lost |
| `click` | a double left click |
| `text STR` | types STR |
| `expect TEXT` | not sent: the run passes only if the console has printed TEXT by its end |

## The scripts

| Script | What it checks |
| --- | --- |
| `smoke` | the screen each machine gives (16 colours on an ST, 256 on a TT or a Falcon), and the game's index read from `DATA\SIMON.GME` |

`make play` plays the build in a window instead: `MACHINE=st`, `ste` (the
default), `megaste`, `tt` or `falcon`, and `MONITOR=rgb` or `vga`.
