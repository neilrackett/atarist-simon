/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Simon's start on the Atari: the machine (sys_atari.c), then the
 * engine as AGOS runs it (agos.c), then back to the desktop.
 *
 * Its console lines, said before the screen is taken and after it is
 * given back, are what the Hatari tests wait for: SIMON:ready and
 * SIMON:exit. Anything printed between would land on the picture,
 * so warnings and the trace go to SIMON.LOG.
 *
 * SIMON.CFG, beside it, has its settings (config.h). Arguments, for
 * a run from a shell, override two: -t traces the logic's opcodes and
 * subroutines to SIMON.LOG, as ScummVM's --debugflags=opcode,
 * subroutine prints them; -s N seeds the random numbers.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mint/osbind.h>

#include "agos.h"
#include "config.h"
#include "stream.h"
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
    char bad[40];
    int i;

    config_read("SIMON.CFG", bad, sizeof(bad));
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-t") == 0) {
            config.trace = 1;
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            config.seed = strtol(argv[++i], NULL, 0);
        }
    }
    if (config.trace) {
        trace_channels |= (1u << kDebugOpcode) | (1u << kDebugSubroutine);
    }
    /* ScummVM seeds from the time unless told; 1 is its random_seed=1 */
    setRandomSeed(config.seed != 0 ? (uint32)config.seed : (uint32)Random());

    free_memory(&st, &alt);
    fprintf(stderr, "SIMON %s\n", SIMON_VERSION);
    fprintf(stderr, "SIMON: largest free block %ldK ST-RAM, %ldK alt-RAM\n", st, alt);
    if (!chooseVersion(config.amiga != 0, config.demo != 0)) {
        fprintf(stderr, "SIMON: no game in DATA: tools/convert.py puts the "
                        "CD's files in DATA\\DOSCD, the Amiga's in DATA\\OCS, "
                        "the demo's in DATA\\DEMO\n");
        return 1;
    }
    fprintf(stderr, "SIMON: the %s version, from %s\n",
            getPlatform() == kPlatformAmiga ? "Amiga's" : _gameDemo ? "CD demo's" : "DOS CD's",
            data_dir);
    fprintf(stderr, "SIMON:ready\n");
    if (!sys_init()) {
        return 1;
    }
    initState();
    if (agos_init() < 0) {
        sys_quit();
        return 1;
    }
    if (bad[0] != '\0') {
        sys_log("SIMON.CFG: \"%s\" is not a setting", bad);
    }
    free_memory(&st, &alt);
    sys_log("SIMON:started, largest free block %ldK ST-RAM, %ldK alt-RAM", st, alt);
    agos_go();
    agos_quit();
    sys_quit();
    fprintf(stderr, "SIMON:exit\n");
    return 0;
}
