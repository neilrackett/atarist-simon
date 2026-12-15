/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* adlib_drv.h: Simon 1's DOS AdLib music driver, MIDI to OPL2 register
 * writes (adlib_drv.c) */

#ifndef SIMON_ADLIB_DRV_H
#define SIMON_ADLIB_DRV_H

#include "agos.h"

/* where the register writes go */
typedef void (*AdlWrite)(uint8 reg, uint8 val);

/* MT_FM.IBK's SIZE bytes as its instruments, the chip set up as the
 * game's driver sets it (rhythm mode on), its writes to WRITE: false
 * where it is not an instrument bank */
bool adl_open(const uint8 *ibk, uint32 size, AdlWrite write);

/* a MIDI message, status and all */
void adl_send(const uint8 *msg, uint16 len);

/* a track's start: every note off, and each channel's program, volume
 * and panning as AGOS sets them for the AdLib */
void adl_defaults(void);

/* every note off, the drums' too */
void adl_stop(void);

/* the music's volume, 0-256 (ScummVM's user volume; 256 is the
 * driver's own), the notes playing rewritten */
void adl_volume(uint16 volume);

#endif /* SIMON_ADLIB_DRV_H */
