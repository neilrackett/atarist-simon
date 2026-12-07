/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * host_main.c: the engine on the host, headless, for traces and
 * pictures. Run from the repository's top, with the game's files in
 * dist/DATA (make data):
 *
 *   build/host/simon [options]
 *     -t        trace the logic: opcodes and subroutines, as ScummVM's
 *               --debugflags=opcode,subroutine prints them
 *     -v        trace the VGA scripts' opcodes too (vga_opcode)
 *     -V        and dump each VGA script as it starts (vga_script)
 *     -s SEED   the random numbers' seed (default 0)
 *     -n MS     quit at MS virtual milliseconds
 *     -e FILE   events from FILE (sys_host.c says how)
 *     -d MS     a picture every MS virtual milliseconds
 *     -o DIR    where the pictures go (default tmp/host)
 *     -q        pictures in an STE's 16 colours
 *     -Q        pictures in a plain ST's 16, of 8 levels a channel
 *     -i        beside each picture NAME.idx (its logical colours a
 *               byte a pixel, then the 256 colours) and NAME.txt (the
 *               sprites shown and an ST's choice), for measuring it
 *     -m        report screen writes the engine left unmarked
 *     -S        pretend to have DMA sound: effects, and speech heard
 *     -a        the Amiga's version (dist/DATA/OCS), not the CD's
 *     -D        the CD's demo (dist/DATA/DEMO)
 *     -E -P -A  trace events, palette changes, sound
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agos.h"
#include "sys.h"
#include "host.h"
#include "quant.h"

static void usage(void)
{
    fprintf(stderr, "usage: simon [-t] [-v] [-V] [-s SEED] [-n MS] [-e FILE] "
                    "[-d MS] [-o DIR] [-q] [-Q] [-i] [-m] [-S] [-a] [-D] [-E] [-P] [-A]\n");
    exit(2);
}

int main(int argc, char *argv[])
{
    int i;
    bool amiga = false;
    bool demo = false;

    host.out_dir = "tmp/host";
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;

        if (strcmp(a, "-t") == 0) {
            trace_channels |= (1u << kDebugOpcode) | (1u << kDebugSubroutine);
        } else if (strcmp(a, "-v") == 0) {
            trace_channels |= 1u << kDebugVGAOpcode;
        } else if (strcmp(a, "-V") == 0) {
            trace_channels |= 1u << kDebugVGAScript;
        } else if (strcmp(a, "-q") == 0) {
            host.st = true;
        } else if (strcmp(a, "-Q") == 0) {
            host.st = true;
            host.plain = true;
        } else if (strcmp(a, "-i") == 0) {
            host.state = true;
        } else if (strcmp(a, "-m") == 0) {
            host.check_marks = true;
        } else if (strcmp(a, "-S") == 0) {
            host.samples = true;
        } else if (strcmp(a, "-a") == 0) {
            amiga = true;
        } else if (strcmp(a, "-D") == 0) {
            demo = true;
        } else if (strcmp(a, "-E") == 0) {
            host.trace_events = true;
        } else if (strcmp(a, "-P") == 0) {
            host.trace_palette = true;
        } else if (strcmp(a, "-A") == 0) {
            host.trace_sound = true;
        } else if (v == NULL) {
            usage();
        } else if (strcmp(a, "-s") == 0) {
            setRandomSeed((uint32)strtoul(v, NULL, 0));
            i++;
        } else if (strcmp(a, "-n") == 0) {
            host.stop_at = (uint32)strtoul(v, NULL, 0);
            i++;
        } else if (strcmp(a, "-e") == 0) {
            host_load_events(v);
            i++;
        } else if (strcmp(a, "-d") == 0) {
            host.dump_every = (uint32)strtoul(v, NULL, 0);
            i++;
        } else if (strcmp(a, "-o") == 0) {
            host.out_dir = v;
            i++;
        } else {
            usage();
        }
    }

    if (!chooseVersion(amiga, demo) || (amiga && getPlatform() != kPlatformAmiga) ||
        (demo && !_gameDemo)) {
        fprintf(stderr, "simon: no %s in dist/DATA (make data)\n",
                amiga ? "Amiga version" : demo ? "demo" : "game");
        return 1;
    }
    if (!sys_init()) {
        return 1;
    }
    quant_levels(host.plain ? 8 : 16);
    initState();
    if (agos_init() < 0) {
        return 1;
    }
    agos_go();
    agos_quit();
    sys_quit();
    return 0;
}
