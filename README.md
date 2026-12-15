# Simon ST

<img src="./docs/images/simon.png" alt="Simon's room, the first in the game, on an Atari ST in 16 colours and 16 more for the panel below it, and in 256 on a TT" width="1296" height="400"/>

Simon the Sorcerer engine for the Atari ST, TT & Falcon, by [Neil Rackett](https://neilrackett.com/atarist)

## Introduction

Simon the Sorcerer, the 1993 point-and-click adventure, on an Atari ST!

Simon ST is an engine of its own for Simon the Sorcerer, written in C for
the Atari ST family. It plays the
game's own data, from the DOS CD version or the Amiga's floppy disks, or
the CD's free demo, on any ST with 4MB of RAM:

- in 16 colours on an ST or an STE, with 16 more for the panel below the
  room, and in the game's own 256 on a TT or a Falcon, from one program
- with its music on the YM2149 of every machine, or the DOS CD's on an
  MD/SideBlaster's OPL3 or a MIDI synth
- with its speech and sound effects on the DMA sound of an STE, a TT or a
  Falcon

A plain ST plays the music, but has no DMA sound for the speech, and the
CD has text only for Simon's own replies: the other characters' lines
cannot be followed there. The Amiga's version has every line's text, in
32 colours, and its own music, but no speech: on an STE, a TT or a
Falcon its modules are played on the DMA sound as the Amiga played
them, and on a plain ST their conversion for the YM2149.

ScummVM already plays it on a TT or a Falcon, but needs 16MB or more to
do so. Simon ST is built for the machines the game could have come out on.

**Work in progress.** So far Simon ST plays the intro and reaches the
first room, in 16 colours on an ST and 256 on a TT or a Falcon, with its
music, speech and sound effects, and saves and loads the game; the
Amiga's version plays as far as its first rooms too, and the demo its
dungeon. It is not yet
ready to be played through, and has not yet been run on a real
machine. [AGENTS.md](AGENTS.md) has the design and what is still to do.

- [Building](docs/building.md): the game's files, and building
- [Testing](docs/testing.md): scripted test runs in Hatari
- [Checklist](docs/checklist.md): what to try on a real machine

## Run

Simon ST plays the game's own data, which isn't included here. You need
the DOS CD version of Simon the Sorcerer, or the Amiga's (OCS, on nine
disks, as disk images), or the CD's demo, which is free to download
from ScummVM. The easiest way to convert it is in your browser:

1. Drop the game's files, the Amiga's disk images or
   [the demo's zip](https://downloads.scummvm.org/frs/demos/agos/simon1-dos-cd-demo-en.zip),
   from [ScummVM's demos page](https://www.scummvm.org/demos/), on the
   [data converter](https://labs.neilrackett.com/atarist-simon/), which
   gives you a `SIMON` folder with the converted data in its `DATA`
   folder, and `SIMON.TOS` beside it; nothing is uploaded
1. Copy the folder to your Atari's hard disk and run `SIMON.TOS`

Or convert it with Python 3 on your computer:

1. Download `SIMON.TOS` and `tools.zip` from the
   [latest release](https://github.com/neilrackett/atarist-simon/releases/tag/latest)
1. Unzip `tools.zip`, then run `python3 convert.py CD DATA`, where `CD`
   is the folder with the game's files, the Amiga's disk images or the
   demo's zip in it (see [Building](docs/building.md) for which); add
   `--no-speech` for a plain ST or a small disk
1. Copy `SIMON.TOS` and the `DATA` folder to a folder on your Atari's
   hard disk and run `SIMON.TOS`

To build it yourself, see [Build](#build).

## Controls

Simon the Sorcerer is played with the mouse. To save, load or quit, use
the postcard in Simon's pocket. The keys, when it plays:

| Key | Action |
| --- | --- |
| Esc | Skip a cutscene |
| P | Pause |
| + / - | Music louder or quieter |
| M | Music on or off |
| S | Sound effects on or off |
| F1 / F2 / F3 | Text fast, medium or slow |
| F10 | Show what can be used |
| Alt and 1-0 | Quick save, in slots 1 to 10 |
| Ctrl and 1-0 | Quick load |
| Ctrl and F | Fast mode |

`SIMON.CFG`, beside the program, sets the volumes, turns the speech off
or the subtitles on, chooses the Amiga's version or the demo where
`DATA` has more than one, plays the Amiga's music on the YM2149
rather than as modules, and sends the CD's music to a MIDI synth:
`SIMON.CFG.template` has each setting.

## System requirements

- Any Atari ST, STE, Mega STE, TT or Falcon with 4MB of RAM, on a colour
  monitor; a TT with 2MB of ST-RAM and 4MB of TT-RAM will do
- TOS 1.04 or later, or EmuTOS
- A hard disk with about 10MB free, or 110MB with speech
- 16 colours on an ST or an STE, and 16 more for the interface below
  the room; 256 on a TT or a Falcon
- Music on the YM2149 of every machine; speech and sound effects on an
  STE, a TT or a Falcon, which for now are needed to follow what the
  other characters say
- Optional: the CD's music on an OPL3, the AdLib's, where an
  MD/SideBlaster cartridge is fitted to a machine with DMA sound, or on
  a General MIDI synth or an MT-32 on the MIDI port

## Build

1. Install [atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker),
   whose `stcmd` carries the `m68k-atari-mint` cross compiler, and
   `python3`
1. Copy the game's files from the CD, or from where it installed them,
   into `tmp/Simon1`, the Amiga's disk images into `tmp/amiga`, or the
   demo's zip into `tmp/demo` (see [Building](docs/building.md) for
   which)
1. Open the command line and navigate to the project directory
1. Run `./build.sh` to check and convert the game's files and compile
   the engine; it also fetches
   [STDL](https://github.com/neilrackett/atarist-stdl), a submodule
1. `SIMON.TOS` and its `DATA` folder will be created in `dist`

`stcmd make` compiles the program alone, into `dist/SIMON.TOS`. To
try it first, `make play` plays it in [Hatari](https://www.hatari-emu.org).

## Credits

- Created by [Neil Rackett](https://neilrackett.com/atarist)
- The game's behaviour follows [ScummVM](https://www.scummvm.org)'s AGOS
  engine, by the ScummVM Team
- Runs on [STDL](https://github.com/neilrackett/atarist-stdl), the planar
  library for the Atari ST family
- [Simon the Sorcerer](https://en.wikipedia.org/wiki/Simon_the_Sorcerer)
  (1993) by Adventure Soft, whose data it plays

Simon ST is not affiliated with or endorsed by the owners of Simon the
Sorcerer, whose name and content are the copyright and trademarks of their
respective owners. No game data is included: it plays the data from your
own CD or disks, or the demo as ScummVM offers it.

## License

Released under [GNU General Public License v3.0 or later](LICENSE)
