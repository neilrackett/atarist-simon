# STregone

Simon the Sorcerer engine for the Atari ST, TT & Falcon, by [Neil Rackett](https://neilrackett.com/atarist)

## Introduction

Simon the Sorcerer, the 1993 point-and-click adventure, on an Atari ST!

STregone (from _stregone_, streh-GOH-neh, Italian for sorcerer) is an engine of its own
for Simon the Sorcerer, written in C for the Atari ST family. It plays the
game's own data, from the DOS CD version, on any ST with 4MB of RAM:

- in 16 colours on an ST or an STE, and in the game's own 256 on a TT or
  a Falcon, from one program
- with its music on the YM2149 of every machine
- with its speech and sound effects on the DMA sound of an STE, a TT or a
  Falcon, and subtitles on a plain ST

ScummVM already plays it on a TT or a Falcon, but needs 16MB or more to
do so. STregone is built for the machines the game could have come out on.

**Work in progress.** So far STregone plays the intro and reaches the
first room, in 16 colours on an ST and 256 on a TT or a Falcon, with its
music, speech and sound effects; it is not yet ready to be played. [AGENTS.md](AGENTS.md) has the design
and what is still to do.

- [Building](docs/building.md): the game's files, and building
- [Testing](docs/testing.md): scripted test runs in Hatari

## Run

STregone plays the game's own data, which isn't included here. You need
the DOS CD version of Simon the Sorcerer.

1. Copy the game's files from the CD, or from where it installed them,
   into `tmp/Simon1` (see [Building](docs/building.md) for which)
1. Run `./build.sh` (see [Building](docs/building.md)), which also
   fetches [STDL](https://github.com/neilrackett/atarist-stdl), a
   submodule
1. Copy `STREGONE.TOS` and the `DATA` folder in `dist` to a folder on
   your Atari's hard disk and run `STREGONE.TOS`

To try it first, `make play` plays it in [Hatari](https://www.hatari-emu.org).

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

`STREGONE.CFG`, beside the program, sets the volumes, and turns the
speech off or the subtitles on: `STREGONE.CFG.template` has each
setting.

## System requirements

- Any Atari ST, STE, Mega STE, TT or Falcon with 4MB of RAM, on a colour
  monitor; a TT with 2MB of ST-RAM and 4MB of TT-RAM will do
- TOS 1.04 or later, or EmuTOS
- A hard disk with about 10MB free, or 110MB with speech
- 16 colours on an ST or an STE (16 more for the interface); 256 on a TT
  or a Falcon
- Music on the YM2149 of every machine; speech and sound effects on an
  STE, a TT or a Falcon

## Build

1. Install [atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker),
   whose `stcmd` carries the `m68k-atari-mint` cross compiler, and
   `python3`
1. Open the command line and navigate to the project directory
1. Run `./build.sh` to check and copy the game's files and compile the
   engine
1. `STREGONE.TOS` and its `DATA` folder will be created in `dist`

`stcmd make` compiles the program alone, into `dist/STREGONE.TOS`.

## Credits

- Created by [Neil Rackett](https://neilrackett.com/atarist)
- The game's behaviour follows [ScummVM](https://www.scummvm.org)'s AGOS
  engine, by the ScummVM Team
- Runs on [STDL](https://github.com/neilrackett/atarist-stdl), the planar
  library for the Atari ST family
- [Simon the Sorcerer](https://en.wikipedia.org/wiki/Simon_the_Sorcerer)
  (1993) by Adventure Soft, whose data it plays

STregone is not affiliated with or endorsed by the owners of Simon the
Sorcerer, whose name and content are the copyright and trademarks of their
respective owners. No game data is included: it plays the data from your
own CD.

## License

Released under [GNU General Public License v3.0 or later](LICENSE)
