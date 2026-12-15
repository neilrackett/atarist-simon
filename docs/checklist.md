# Checklist for a real machine

Hatari runs the tests ([Testing](testing.md)), but only a real machine
says how Simon plays: its speed, its sound, and its hard disk. Each
release is tried on these, with the full `DATA` folder (speech and all):

| Machine | Memory |
| --- | --- |
| ST | 4MB |
| STE | 4MB |
| TT | 2MB of ST-RAM and 4MB of TT-RAM |
| Falcon | 4MB |

Put `profile = 1` in `SIMON.CFG` beside the program first, so that
`SIMON.LOG` records what each 10 seconds cost. Keep the log of each
machine, with its TOS and its hard disk driver.

## Starting

- [ ] `SIMON.TOS` starts, printing its version, and `SIMON.LOG`
      says what it found: the screen's planes, the sound, and the
      memory left once it has started (`SIMON:started`)
- [ ] The intro's pictures and fades: 16 colours on an ST or an STE, 256
      on a TT or a Falcon
- [ ] The music plays from the start of the intro. Nobody has listened
      to the YM2149's arrangement yet: note any track that sounds wrong
- [ ] On an STE, a TT or a Falcon, the speech is heard, and the mouths
      move with it; the effects play. On an ST, each line takes as long
      as it would be spoken, and Simon's replies are shown as text (the
      CD has none for the other characters' lines)
- [ ] Esc skips the intro to Simon's room

## Playing

- [ ] The pointer moves smoothly, and the verbs light as it passes
- [ ] Simon walks where he is sent, and round what is in his way
- [ ] Look at, Pick up and Use work on the room's things, and the
      inventory's arrows scroll it
- [ ] The room plays at the game's speed: compare with the log's `work`
      and `timer` (docs/testing.md has the line)
- [ ] On an ST or an STE, the panel below the room in colours of its
      own (the verbs purple, the icons' own colours), and the line
      between the two steady, with no colours flickering across it,
      while Simon walks and the pointer moves over it
- [ ] A room change: the next room's picture, colours and music

## Keys and settings

- [ ] P pauses the game, its music and its speech, and P again goes on
- [ ] M turns the music off and on; + and -, and the keypad's, change
      its volume
- [ ] S turns the effects off and on
- [ ] F1, F2 and F3 change how long the text stays
- [ ] `speech = 0` in `SIMON.CFG`: the speech not heard, Simon's
      replies shown as text; `subtitles = 1`: his replies' text shown
      while they are heard
- [ ] With an MD/SideBlaster fitted to an STE, a TT or a Falcon, and
      `MT_FM.IBK` in `DATA\DOSCD`: `SIMON.LOG` says the music is on its
      OPL, the music plays under the speech and the effects, and P, M,
      + and - work on it. Note its level against the speech
- [ ] `music = midi` with a General MIDI synth on the MIDI port, and
      `music = mt32` with an MT-32: the music plays on it, and P, M, +
      and - work on it. A room change changes the track
- [ ] `music = ym` with an MD/SideBlaster fitted: the YM2149 plays it

## Saving and loading

- [ ] Alt and 1 saves (`SIMON1.001` beside the program); Ctrl and 1
      loads it back
- [ ] The postcard in Simon's pocket: Save, a name typed, then Load from
      its list
- [ ] Quit, from the postcard, returns to the desktop, with its colours
      and the sound as they were

## The Amiga's version

With the Amiga's files in `DATA\OCS` (and `amiga = 1` in `SIMON.CFG`
where `DATA\DOSCD` is there too):

- [ ] `SIMON.LOG` names the Amiga's version, from `DATA\OCS\`
- [ ] The intro's pictures in the Amiga's colours, every line's text
      shown, and its own music, not the CD's: on an ST on the YM2149,
      on an STE, a TT or a Falcon the module itself, which the log
      names (`a module`)
- [ ] On an STE, a TT or a Falcon, listen to the modules: in time,
      with no notes missing or out of tune, and where tunes 20 and 26
      play, a dragon's breath and a door's creak in them; with
      `modules = 0` in `SIMON.CFG`, the YM2149's version instead
- [ ] On an STE, Simon's room with the modules and with `modules = 0`:
      the log's `timer` with each
- [ ] Esc skips the intro to Simon's room, with no copy protection's
      question: it is passed, as ScummVM passes it
- [ ] The panel's verbs in the Amiga's script, purple, and its icons;
      on an ST or an STE in colours of their own below the room
- [ ] Simon's room at the game's speed: the log's `timer` near 200 of
      200

## The CD's demo

With the demo's files in `DATA\DEMO` (and `demo = 1` in `SIMON.CFG`
where another version is there too):

- [ ] `SIMON.LOG` names the CD demo's version, from `DATA\DEMO\`
- [ ] It opens in the Goblins' dungeon, with its music, and on an STE, a
      TT or a Falcon its speech and effects
- [ ] Look at and Talk to the guard: his replies heard, or on an ST
      timed as they would be spoken
- [ ] Alt and 1 saves as `SIMONDEM.001`, not `SIMON1.001`; Ctrl and 1
      loads it back
- [ ] The dungeon at the game's speed: the log's `timer`, which on an
      ST in Hatari is about half of 200
