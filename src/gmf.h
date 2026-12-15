/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* gmf.h: a GMF track played as MIDI events while the game runs (gmf.c) */

#ifndef SIMON_GMF_H
#define SIMON_GMF_H

#include "agos.h"

/* what an event is handed to: its time on the caller's clock, in
 * microseconds, and its bytes, status and all (a SysEx's F0 to F7) */
typedef void (*GmfSend)(uint32 at, const uint8 *msg, uint16 len);

typedef struct {
    const uint8 *data;
    uint32 size;
    uint32 pos;             /* the next event's first byte */
    uint32 next;            /* its time, on the caller's clock */
    uint16 tick_us;         /* a tick's microseconds, and 256ths */
    uint8 tick_frac;
    uint8 frac;             /* the 256ths carried */
    uint8 running;          /* the running status */
    bool loop;
    bool done;
} Gmf;

/* DATA's SIZE bytes, as SIMON1_GMF_SIZE gives them, from NOW: false
 * where it is not a GMF track */
bool gmf_start(Gmf *g, const uint8 *data, uint32 size, uint32 now);

/* every event due by NOW handed to SEND, in order. At the end of the
 * data a looped track starts again, after an All Notes Off on each
 * channel, as AGOS's parser jumps back; another stops. False once it has
 * stopped */
bool gmf_run(Gmf *g, uint32 now, GmfSend send);

#endif /* SIMON_GMF_H */
