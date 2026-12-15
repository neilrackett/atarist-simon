/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * sys.h: what the engine asks of the machine. Two of them answer it:
 * sys_atari.c through STDL, and tests/host/sys_host.c on the host,
 * headless, for traces and pictures of frames. The engine itself (the
 * other files in src) calls nothing else.
 *
 * The screen is the engine's own: _screenSurface, 320 by 200 and a byte
 * a pixel, the screen AGOS's getBackendSurface() locks. The engine says
 * which parts it wrote (sys_mark), and sys_present shows them: on an
 * ST through the colour map onto 16 colours, on a TT or a Falcon as
 * they are, in 256.
 */

#ifndef SIMON_SYS_H
#define SIMON_SYS_H

#include "agos.h"

/* the machine, once at the start; false having said why */
bool sys_init(void);
void sys_quit(void);

/* a line in the log: SIMON.LOG on the Atari, stderr on the host */
void sys_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* milliseconds since the start (OSystem::getMillis) */
uint32 sys_millis(void);
/* give the machine a moment: wait up to ms, coming back early only
 * for an event (OSystem::delayMillis) */
void sys_delay(uint32 ms);
/* sys_delay(ms) in the engine's loop (delay), where the VGA's next tick
 * is due in TICK ms: a machine slower than the game wakes for it rather
 * than sleep past it; the host sleeps ms, as ScummVM does */
void sys_delay_tick(uint32 ms, uint32 tick);

/* the screen: the box of _screenSurface the engine wrote */
void sys_mark(int x, int y, int w, int h);
void sys_mark_all(void);
/* the groups of row Y (bit g is x 16g to 16g+15) */
void sys_mark_groups(int y, uint32 groups);
/* shows what was marked, and the pointer; at most once a frame */
void sys_present(void);
/* the logical colours (6 bits a channel times 4, as AGOS keeps them):
 * num triples of r, g, b from first */
void sys_set_palette(const byte *rgb, uint first, uint num);
/* the colours a fade that starts now is heading for (num triples from
 * colour 0): the palettes that follow are steps towards them. An ST
 * chooses its 16 for them once, and follows the steps on its
 * registers. */
void sys_fade_target(const byte *rgb, uint num);

/* the pointer, as CursorMan has it: a w by h byte-a-pixel picture in
 * the logical colours, key the transparent value */
void sys_set_cursor(const byte *pixels, uint w, uint h, int hotx, int hoty, byte key);
void sys_show_cursor(bool show);
void sys_warp_mouse(int x, int y);
/* the pointer's own colours (CursorMan.replaceCursorPalette): num
 * triples of r, g, b from first. Once given, the pointer's pixels are
 * in these, not the game's; the machine shows each as the nearest
 * colour it has. */
void sys_set_cursor_palette(const byte *rgb, uint first, uint num);

/* events (Common::Event, as far as AGOS reads them) */
enum {
    SYS_EV_NONE,
    SYS_EV_KEYDOWN,
    SYS_EV_KEYUP,
    SYS_EV_MOUSEMOVE,
    SYS_EV_LBUTTONDOWN,
    SYS_EV_LBUTTONUP,
    SYS_EV_RBUTTONDOWN,
    SYS_EV_RBUTTONUP,
    SYS_EV_WHEELUP,
    SYS_EV_WHEELDOWN,
    SYS_EV_QUIT
};

typedef struct SysEvent {
    int type;
    int16 x, y;             /* the mouse, for every event */
    KeyState kbd;           /* for the keys */
} SysEvent;

bool sys_poll_event(SysEvent *e);

/* sound: music on the YM2149 everywhere, effects where the machine has
 * DMA sound (sys_has_samples). Speech is played everywhere: LENGTH
 * samples at 12,517Hz from OFFSET in SPEECHn.DAT (n FILE), heard where
 * the machine has DMA sound and the speech's files (sys_has_speech) and
 * HEARD says so, and otherwise timed by its length, as the game's
 * scripts wait for it to end */
bool sys_has_samples(void);
bool sys_has_speech(void);
void sys_music_play(uint track, bool loop);
void sys_music_stop(void);
void sys_music_pause(bool pause);
/* 0-256, AGOS's: it holds from one track to the next */
void sys_music_volume(uint volume);
/* the DOS versions' music played as MIDI, on the OPL or the MIDI port,
 * rather than as the YM2149's STM: then the music is played by handing
 * over its GMF track, SIZE bytes at DATA, kept until the next track */
bool sys_music_midi(void);
void sys_music_play_gmf(uint track, const uint8 *data, uint32 size);
void sys_effect_play(uint id);
void sys_effect_stop(void);
bool sys_effect_active(void);
void sys_speech_play(uint file, uint32 offset, uint32 length, bool heard);
void sys_speech_stop(void);
bool sys_speech_active(void);
/* AGOS's _mixer->pauseAll: the speech and the effect held */
void sys_sound_pause(bool pause);
/* before a read that blocks the engine: the sound's own reading done
 * first, so that the sound plays on through it (stream_read) */
void sys_sound_fill(void);

/* the frame's bookkeeping, for the logs: a counter of presents, and the
 * engine's of timerProc's runs (event.c), the VGA's 20 a second */
extern uint32 sys_frames;
extern uint32 sys_timer_runs;

#endif /* SIMON_SYS_H */
