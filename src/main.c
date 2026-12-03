/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * STregone's start on the Atari: the machine (sys_atari.c), then the
 * engine as AGOS runs it (agos.c), then back to the desktop.
 *
 * Its console lines, said before the screen is taken and after it is
 * given back, are what the Hatari tests wait for: STREGONE:ready and
 * STREGONE:exit. Anything printed between would land on the picture,
 * so warnings and the trace go to STREGONE.LOG.
 *
 * Arguments, for a run from a shell: -t traces the logic's opcodes and
 * subroutines to STREGONE.LOG, as ScummVM's --debugflags=opcode,
 * subroutine prints them; -s N seeds the random numbers.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mint/osbind.h>

#include "agos.h"
#include "sys.h"
#include "version.h"

/* libcmini takes the stack's size from here: the game's subroutines
 * recurse up to 40 deep */
long _stksize = 65536;

/* the largest free blocks, in K: ST-RAM, and alt-RAM (a TT's TT-RAM)
 * where there is any; Mxalloc is TOS 1.04's, and older has only
 * ST-RAM */
static void free_memory(long *st, long *alt)
{
    *st = (long)Mxalloc(-1L, 0);
    *alt = (long)Mxalloc(-1L, 1);
    if (*st < 0) {
        *st = (long)Malloc(-1L);
    }
    *st >>= 10;
    *alt = *alt > 0 ? *alt >> 10 : 0;
}

int main(int argc, char *argv[])
{
    long st, alt;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-t") == 0) {
            trace_channels |= (1u << kDebugOpcode) | (1u << kDebugSubroutine);
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            setRandomSeed((uint32)strtoul(argv[++i], NULL, 0));
        }
    }

    free_memory(&st, &alt);
    fprintf(stderr, "STREGONE %s\n", STREGONE_VERSION);
    fprintf(stderr, "STREGONE: largest free block %ldK ST-RAM, %ldK alt-RAM\n", st, alt);
    fprintf(stderr, "STREGONE:ready\n");
    if (!sys_init()) {
        return 1;
    }
    initState();
    if (agos_init() < 0) {
        sys_quit();
        return 1;
    }
    free_memory(&st, &alt);
    sys_log("STREGONE:started, largest free block %ldK ST-RAM, %ldK alt-RAM", st, alt);
    agos_go();
    agos_quit();
    sys_quit();
    fprintf(stderr, "STREGONE:exit\n");
    return 0;
}
