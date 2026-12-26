# Testing Simon

Simon is tested in [Hatari](https://www.hatari-emu.org), headless, by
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
tools/test_hatari.sh intro                 # an ST, a TT and a Falcon
tools/test_hatari.sh intro ste megaste     # other machines
make test                                  # build.sh, then intro
```

Each run starts `dist/SIMON.TOS` with `dist` as the drive, through
STDL's driver (`extern/stdl/tests/hatari/run.sh`), fast-forwarded
(`FF=off` for real time). Its console's log (`console.txt`), the program's own
`SIMON.LOG` (`log.txt`) and the screenshots go to
`tmp/runs/NAME-MACHINE`, and each machine's lines from SIMON are shown
with whether it passed.

## Writing a script

A script is the driver's commands, one a line, with `#` comments:

| Command | What it does |
| --- | --- |
| `waitfor TEXT` | waits until the console has printed TEXT |
| `waitfile TEXT PATH` | waits until the file PATH holds TEXT; `@DIST@` is the drive, so `@DIST@/SIMON.LOG` is the program's log |
| `sleep N` | waits N seconds |
| `shot` | takes a screenshot |
| `key VAL`, `keydown VAL`, `keyup VAL` | an ST scancode (0x01 is Esc); a key is `keydown`, `sleep 0.3`, `keyup`, as a press and release in one frame can be lost |
| `click` | a double left click |
| `mouse X Y` | puts the pointer at X,Y in the game's 320x200: moves it to the top left corner, where it stops, and on from there; needs EmuMD's Hatari (below) |
| `lclick`, `rclick` | presses the left or right button for a fifth of a second, where the pointer is; EmuMD's Hatari |
| `text STR` | types STR |
| `fifo hatari-shortcut recsound` | starts recording the sound, and stops it the second time; with `SOUND=on`, to `sound.wav` in the run's folder |
| `expect TEXT` | not sent: the run passes only if the console has printed TEXT by its end |
| `expectlog TEXT` | not sent: the run passes only if `SIMON.LOG` holds TEXT by its end |
| `cfg LINE` | not sent: a line of `dist/SIMON.CFG` for the run, which is removed after it (`SIMON.CFG.template` has the settings); a `SIMON.CFG` of your own, and your save games, are kept aside and put back after the runs |
| `env NAME=VALUE` | not sent: the run's `FF` or `SOUND`, where the command line does not set it |

`waitfile` takes one word: a `.` stands for a space, as in
`waitfile SIMON:room.3300 @DIST@/SIMON.LOG`.

### The mouse

Hatari's own scripts cannot move the mouse. The fork that
[EmuMD](https://github.com/neilrackett/emumd) builds, Hatari 2.6.1 with
a few changes, can: its command fifo takes `mousemove DX DY`,
`leftdown` and `leftup`, which `mouse`, `lclick` and `rclick` are made
into. Build it with EmuMD's `make hatari`, which puts it in
`~/.cache/emumd/hatari-fork` (or under `$EMUMD_CACHE`). A script with
any of the three runs in that one where `HATARI` is not set, and says
so and stops where it is not built. The moves are relative, so `mouse`
first moves the pointer 400 left and 300 up, where STDL holds it in
the corner, waits for the program to take that, and then moves it to
X,Y; give it time before `lclick`.

With `profile = 1`, `SIMON.LOG` names each room's picture as it is
shown (`SIMON:room 3300` is the outside of Simon's house): a script
waits for one with `waitfile`, and expects one with `expectlog`.

## The scripts

| Script | What it checks |
| --- | --- |
| `intro` | the engine starts and plays the start of the intro, in 16 colours on an ST and 256 on a TT or a Falcon; `SIMON.LOG` gives the memory left once it has started |
| `room` | Esc skips the intro to the first room, Simon's, where the game shows the pointer; two pictures of it, and the frames' cost in `SIMON.LOG` |
| `sound` | the intro at its own speed, its sound recorded to `sound.wav` for 60 seconds: music on every machine, and on an STE, a TT or a Falcon effects and speech, which `SIMON.LOG` counts (below) |
| `save` | Esc to the first room, then Alt and 1 saves the game and Ctrl and 1 loads it; the save is kept in the run's folder |
| `amiga` | the Amiga's version (`DATA/OCS`), chosen by `amiga = 1` in `SIMON.CFG`: two pictures of the intro, then Esc to Simon's room and two of it, with the frames' cost in `SIMON.LOG` |
| `amigamusic` | the Amiga's version's intro at its own speed, its music, tune 7, recorded to `sound.wav` for 60 seconds: the YM2149's version on any machine (`modules = 0`) |
| `amigamod` | the same on an STE, a TT or a Falcon with the module itself on the DMA sound, recorded for 30 seconds; a plain ST has no DMA sound |
| `rooms` | the first rooms played with the mouse, as `tests/host/rooms.txt` plays them on the host: the magnet, outside, the map, the village, the shop, the shopkeeper and his first reply, a picture at each step; it waits for each room's picture and expects them in `SIMON.LOG`. EmuMD's Hatari |
| `amigarooms` | the same clicks in the Amiga's version, whose rooms and panel are where the CD's are. EmuMD's Hatari |
| `demo` | the CD's demo (`DATA/DEMO`), chosen by `demo = 1` in `SIMON.CFG`: it opens in the Goblins' dungeon, where Simon looks at the guard and then talks to him, a picture at each step; it expects the dungeon's picture in `SIMON.LOG`. EmuMD's Hatari |
| `profile` | Hatari's profile of the first room (below); not one of the tests |

`make play` plays the build in a window instead: `MACHINE=st`, `ste` (the
default), `megaste`, `tt` or `falcon`, and `MONITOR=rgb` or `vga`.

## What a frame costs

`profile = 1` in `SIMON.CFG` (the `room` script sets it) has the
program write a line to `SIMON.LOG` every 10 seconds:

```
SIMON:profile 10s: 64 frames, work 38.95ms a frame (most 153.95), 34 of 97 groups marked a frame, timer 128 of 201, 0 remaps of 0.00ms, idle 0ms
```

The frames shown; the presenter's work a frame, and its most (all but
the flip's wait); the groups converted of those the engine marked; the
VGA's timer runs against the 200 that 10 seconds should have, which is
the game's speed; an ST's new choices of colour and what each cost; and
the time the engine waited for its next tick. `profile = 2` adds a line
for each choice. On a machine with DMA sound, a second line counts what
the mixer mixed in those seconds:

```
SIMON:sound: 34870 samples of speech, 32752 of effects, 0 late, 0 starved
```

`late` counts the blanks that found the DMA past what was mixed, and
`starved` the samples a channel had not yet read from the disk when
they were due: both should be 0 once the game has started. Each music
track is logged as it starts. Hatari's numbers compare one build with another; they
do not say what a real machine's frame costs.

To see where the time goes, Hatari's profiler needs the program with its
symbols, which the build strips from `dist/SIMON.TOS`:

```
cp build/SIMON.ELF dist/SIMON.TOS
tools/test_hatari.sh profile st
python3 tools/hatari_profile.py tmp/profile.txt
rm dist/SIMON.TOS && STCMD_NO_TTY=1 stcmd make     # stripped again
```

`hatari_profile.py` lists the functions that took the most cycles, each
with its own and with what it called.

## The music as MIDI

No script covers it yet: both need more than Hatari.

**The OPL3.** [EmuMD](https://github.com/neilrackett/emumd) runs
MD/SideBlaster's firmware beside Hatari. From an MD/SideBlaster
checkout, with `dist` as drive C:

```
emu/emumd/tools/mdfw run --machine ste --harddrive /path/to/simon/dist \
    -- --memsize 4 --auto 'C:\SIMON.TOS'
```

Esc leaves the cartridge's screen for the desktop, and Simon starts.
`-O pads=emu/pads.txt` connects a pad, which leaves it by itself after
10 seconds. `SIMON.LOG` says `music on MD/SideBlaster's OPL, in the DMA's
mix`. A plain ST has no DMA for the mix, so it plays the YM2149.
`--headless --frames 5500 --record simon.avi -- --fast-forward off`
records the intro: the firmware's OPL keeps time only in real time.

**The MIDI port.** `music = midi` or `mt32` in `SIMON.CFG`, and a Hatari
that writes MIDI to a file, such as EmuMD's:

```
hatari --midi-in /dev/null --midi-out midi.out dist/SIMON.TOS
```

Without `--midi-in`, Hatari opens Linux's MIDI device for input, and on
a Mac that fails and turns MIDI off. `midi.out` is the bytes the port
sent, with no timing.

## On the host

The engine also builds for the computer it is written on, headless,
with ASan and UBSan: the same files, with `tests/host` standing in for
the machine (`main.c`, `sys_atari.c`, `sys_sound.c` and `nr_logo.c` left
out). It is how the engine is checked against ScummVM, and a quicker way
than any emulator to see a picture. It reads the game's files from
`dist/DATA` (`make data`).

```
make host                                  # build/host/simon
make hosttest                              # 125 seconds, seed 1, the trace in tmp/host/trace.txt
make hostrooms                             # the first rooms played, pictures in tmp/host/rooms
make hostdemo                              # the CD's demo played, pictures in tmp/host/demo
build/host/simon -n 30000 -d 250        # a picture every quarter second, in tmp/host
build/host/simon -q -n 30000 -d 250     # the same in an STE's 16 colours
build/host/simon -Q -n 30000 -d 250     # and in a plain ST's
```

Time there is virtual: it moves only when the engine waits, so a run
is the same every time, and as fast as the host can go. The pictures
are PPM files of what the presenter would show, named by the
millisecond.

`tests/host/rooms.txt` (`make hostrooms`) plays the first rooms with
the mouse: Simon picks up the magnet, goes outside, takes the map to
the village, goes into the shop and talks to the shopkeeper, with a
picture at each step. `tests/rooms.txt` plays the same clicks in
EmuMD's Hatari. `tests/host/demo.txt` (`make hostdemo`) plays the CD's
demo: Simon looks at the Goblins' guard, then talks to him. Any
undefined behaviour stops it, and `demo.yml` runs it on GitHub with
the demo fetched from ScummVM, so it is the one test there that plays
the game. To find what can be clicked in a room, hover over
a grid of points with `move` and `dump`, and compare the sentence line
(rows 131 to 140) of the pictures.

| Option | What it does |
| --- | --- |
| `-t` | traces the logic's opcodes and subroutines, as ScummVM's `--debugflags=opcode,subroutine` |
| `-v`, `-V` | traces the VGA scripts' opcodes (`vga_opcode`), and dumps each script as it starts (`vga_script`) |
| `-s SEED` | seeds the random numbers (0 if not given) |
| `-n MS` | quits at MS virtual milliseconds |
| `-e FILE` | plays the events in FILE, a line each, the time in milliseconds first: `move X Y`, `click X Y`, `rclick X Y`, `key CODE [CH]`, `altkey CODE` and `ctrlkey CODE` (with Alt or Ctrl held), `dump NAME` (a picture) and `quit` |
| `-d MS`, `-o DIR` | a picture every MS milliseconds, into DIR |
| `-q` | pictures in an STE's colours, through the quantiser: 16 for the room and 16 for the panel below it where an ST splits the screen |
| `-Q` | the same at a plain ST's 8 levels a channel, which the quantiser chooses for there, not an STE's 16 |
| `-i` | beside each picture, what it was made of: `NAME.idx` (its logical colours, a byte a pixel, then the 256 colours) and `NAME.txt` (the sprites shown, with their zones and banks and the colours each shows, which an ST's choice weighs more, and with `-q` or `-Q` each half's slots and every colour's slot and weight) |
| `-m` | reports any screen write the engine did not mark |
| `-S` | pretends to have DMA sound: effects, and the speech heard; it is timed by its length in `SPEECH.IDX` either way |
| `-a` | plays the Amiga's version, from `dist/DATA/OCS`; the CD's is played otherwise, or the Amiga's where there is no CD's, or the demo where there is neither. `tests/host/rooms.txt` plays its first rooms too, as its rooms and its panel are where the CD's are |
| `-D` | plays the CD's demo, from `dist/DATA/DEMO` |
| `-E`, `-P`, `-A` | traces events, palette changes and sound |

### Against ScummVM

ScummVM's trace of the same game comes from `scummvm --random-seed=1
--debugflags=opcode,subroutine -d 1` (add `vga_opcode` for the VGA
scripts), with its own start-up lines taken out. The host's `-t -s 1`
prints the same lines; the first 125 seconds were the same line for
line, but for a blank first line (December 2026). The VGA traces start
each line with the tick, which differs; compared without it, they were
the same for 1,259 lines, until speech, which the host does not play,
decides how long a script waits.

