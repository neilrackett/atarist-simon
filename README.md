# Simon ST

<img src="./docs/images/simon.png" alt="Simon's room, the first in the game, on an Atari ST in 16 colours and 16 more for the panel below it, and in 256 on a TT" width="1296" height="400"/>

Simon the Sorcerer for the Atari ST, TT & Falcon, by [Neil Rackett](https://neilrackett.com/atarist)

## Introduction

Simon the Sorcerer (Adventure Soft, 1993) finally arrives on the on the Atari ST!

Simon ST is an engine that enables you to play as everyone's favourite teenage sorceror on your Atari ST, TT or Falcon using the data from your original DOS CD (demo or full) or Amiga floppies, complete with full speech and original music! 

## Installing

Simon ST require data from the original DOS CD or Amiga floppies. The easiest way to convert it is [in your browser](http://labs.neilrackett.com/atarist-simon):

1. Drop the the Amiga floppy images or [the demo zip](https://downloads.scummvm.org/frs/demos/agos/simon1-dos-cd-demo-en.zip) on the [data converter](https://labs.neilrackett.com/atarist-simon/), which gives you everything you need to start playing
1. Copy the folder to your Atari's hard disk and run `SIMON.TOS`

For the full DOS CD version, use the scripts in `tools.zip`.

## Controls

Simon the Sorcerer is played with the mouse. To save, load or quit, use the postcard in Simon's pocket.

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

`SIMON.CFG` can be used to set the volume, turns speech off or subtitles on.

## System requirements

- Any ST, TT or Falcon with 4MB of RAM 
- Colour monitor
- TOS 1.04 or later
- 10MB (Amiga) or 110MB (DOS CD) hard disk space
- 32 colours on ST/STE: 16 for the game, 16 for the tool panel
- 256 colours on TT/Falcon
- Music
   - DOS CD: YM2149 on any ST, original OPL3 using [MD/SideBlaster](https://neilrackett.com/atarist/md-sideblaster), original MIDI if you connect a synth
   - Amiga floppies: YM2149 on any ST, original MODs on STE/TT/Falcon
- Speech and sound effects STE/TT/Falcon only

## Build

1. Install [atarist-toolkit-docker](https://github.com/neilrackett/atarist-toolkit-docker), whose `stcmd` carries the `m68k-atari-mint` cross compiler, and `python3`
1. Copy the game's files from the CD, or from where it installed them, into `tmp/Simon1`, the Amiga's disk images into `tmp/amiga`, or the
   demo's zip into `tmp/demo` (see [Building](docs/building.md) for which)
1. Open the command line and navigate to the project directory
1. Run `./build.sh` to check and convert the game's files and compile the engine and download the [STDL](https://github.com/neilrackett/atarist-stdl) submodule if needed
1. `SIMON.TOS` and the `DATA` folder will be created in `dist`

`stcmd make` compiles the program alone, into `dist/SIMON.TOS`. To try it first, `make play` plays it in [Hatari](https://www.hatari-emu.org).

## Credits

- Created by [Neil Rackett](https://neilrackett.com/atarist)
- The game's behaviour follows [ScummVM](https://www.scummvm.org)'s AGOS engine, by the ScummVM Team
- Runs on [STDL](https://github.com/neilrackett/atarist-stdl), the planar library for the Atari ST family
- [Simon the Sorcerer](https://en.wikipedia.org/wiki/Simon_the_Sorcerer) (1993) by Adventure Soft, whose data it plays

Simon ST is not affiliated with or endorsed by the owners of Simon the Sorcerer, whose name and content are the copyright and trademarks of their
respective owners. No game data is included.

## License

Released under [GNU General Public License v3.0 or later](LICENSE)
