/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* config.h: SIMON.CFG's settings (config.c reads them) */

#ifndef SIMON_CONFIG_H
#define SIMON_CONFIG_H

typedef struct {
    long profile;   /* 1: a line to SIMON.LOG each 10 seconds of what
                     * the frames cost; 2: and a line for each choice
                     * of an ST's colours */
    long trace;     /* 1: the logic's opcodes and subroutines to
                     * SIMON.LOG, as ScummVM's opcode,subroutine */
    long seed;      /* the random numbers' seed */
    long music_volume;  /* ScummVM's: 0-256, 0 off; 192 */
    long sfx_volume;    /* the effects': 0-256, 0 off; 192 */
    long speech;        /* 0: the speech not heard, its text shown; 1 */
    long subtitles;     /* 1: a line's text shown as it is heard; 0 */
    long amiga;         /* 1: the Amiga's version where DATA has both; 0 */
    long demo;          /* 1: the CD's demo where DATA has a version of
                         * the game too; 0 */
    long modules;       /* 1: the Amiga's modules on DMA sound; 0: its
                         * music on the YM2149, as on an ST */
    long music;         /* the DOS versions' music: MUSIC_* */
} Config;

/* SIMON.CFG's music, by name */
enum {
    MUSIC_AUTO,         /* the OPL (MD/SideBlaster) where there is one */
    MUSIC_YM,           /* the YM2149 */
    MUSIC_MIDI,         /* the MIDI port, a General MIDI synth */
    MUSIC_MT32          /* the MIDI port, an MT-32 */
};

extern Config config;

/* reads PATH into config: the number of settings read, 0 without the
 * file; BAD gets the first line or name it did not know, or "" */
int config_read(const char *path, char *bad, int badlen);

#endif /* SIMON_CONFIG_H */
