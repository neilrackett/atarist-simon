# STregone's data

What `tools/convert.py` puts in `dist/DATA`, from the game's own files
in `tmp/Simon1` ([Building](building.md)). Every word and long is
big-endian, as a 68000 reads them; the engine reads them a byte at a
time all the same.

## Copied as they are

| File | What the engine reads in it |
| --- | --- |
| `SIMON.GME` | 425 little-endian offsets (swapped at load), then the zones' scripts, headers, palettes and pictures, the beard, the music, the text and the tables |
| `GAMEPC` | the items, their text and the scripts |
| `ICON.DAT` | the inventory's icons |
| `TBLLIST` | which TABLES file each script is in |
| `STRIPPED.TXT` | which TEXT file each string is in |

## Music

`MUS00.STM` to `MUS34.STM`: the 35 music tracks, about 715K in all,
from the GMF tracks in `SIMON.GME` (`tools/gmf.py`). Each is a YM2149
register stream in STDL's STM format (STDL's `docs/format.md`), fifty
frames a second, which loops from its first frame.

A GMF track is a 7-byte header (`GMF`, a version, a tempo of 2 to 8, a
loop byte) and one track of MIDI events with no end-of-track event: its
length comes from a list in the original program, as ScummVM has it.
The tracks were written for a Roland MT-32, so their instruments go
through ScummVM's MT-32 to General MIDI map before STDL's converter
arranges them for the YM2149's three voices. `tools/gmf.py SIMON.GME
DIR` writes each track as a MIDI file and an STM, to listen to on the
computer.

## Sound

`EFFECTS.VOC` and `SIMON.VOC` hold clips of unsigned 8-bit samples at
21,739Hz (one speech clip is at 22,222Hz). `tools/voc.py` converts them
to signed 8-bit mono at 12,517Hz, a rate the DMA sound of an STE, a TT
and a Falcon all have. A clip's length at 12,517Hz is worked out from
its own length alone, `n * 12517 // rate`, then rounded up to even, as
the DMA wants. Several entries can share a clip.

### EFFECTS.DAT

The 127 sound effects, about 2MB.

| Offset | Size | What |
| --- | --- | --- |
| 0 | 2 | N, the entries |
| 2 | 8 each | N entries: the clip's offset from the file's start (4 bytes), then its length in bytes (4); 0 and 0 for an entry with no clip |
| 2 + 8N | | the clips, each at an even offset |

### SPEECH.IDX and SPEECHn.DAT

The 3,596 lines of speech: an index, and the clips in files of at most
15MB each, about 98MB in all. A clip never crosses two files.

`SPEECH.IDX`:

| Offset | Size | What |
| --- | --- | --- |
| 0 | 2 | N, the entries |
| 2 | 10 each | N entries: the file the clip is in (1 byte: 0 is `SPEECH0.DAT`), a byte of 0, the clip's offset in it (4 bytes) and its length in bytes (4); all 0 for an entry with no clip |

`SPEECH0.DAT`, `SPEECH1.DAT` and on are the clips, one after another.

`convert.py --no-speech` writes `SPEECH.IDX` alone, the same file, and
no `SPEECHn.DAT`. The engine times each line by its length where the
speech is not heard (a plain ST, or speech turned off), as the game's
scripts wait for their speech to end. The CD has text for few of its
lines (Simon's replies), so there the other characters' are lost.
