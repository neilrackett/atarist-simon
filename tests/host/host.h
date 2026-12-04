/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* host.h: the host's machine (sys_host.c) and its options (host_main.c) */

#ifndef SIMON_HOST_H
#define SIMON_HOST_H

#include "agos.h"

typedef struct HostOptions {
    uint32 stop_at;         /* virtual ms at which the run quits; 0 never */
    uint32 dump_every;      /* a picture every so many ms; 0 none */
    const char *out_dir;    /* where pictures go */
    bool st;                /* pictures through the ST's quantiser */
    bool plain;             /* and a plain ST's 8 levels, not an STE's 16 */
    bool samples;           /* pretend to be a DMA machine */
    bool check_marks;       /* report screen writes left unmarked */
    bool state;             /* beside each picture, what it was made of */
    bool trace_events;
    bool trace_palette;
    bool trace_sound;
} HostOptions;

extern HostOptions host;

void host_load_events(const char *path);
void host_dump(const char *name);

#endif /* SIMON_HOST_H */
