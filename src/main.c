/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * STregone's start, for now a smoke test of the machine and the data.
 * It asks STDL for 256 colours, takes whatever screen the machine gives
 * (256 colours on a TT or a Falcon, 16 on an ST) and fills it with every
 * colour it has, says what it found on the console, and checks that the
 * game's index can be read from DATA\SIMON.GME. Esc, or a click, quits.
 */

#include <stdio.h>
#include <mint/osbind.h>
#include <stdl/stdl.h>

#include "version.h"

/* libcmini takes the stack's size from here: the game's subroutines
 * recurse up to 40 deep */
long _stksize = 65536;

/* the ST's 16, a spectrum and its greys */
static const STDL_Colour st_colours[16] = {
    {   0,   0,   0, 0 }, { 255, 255, 255, 0 }, { 219,  36,  36, 0 },
    { 255, 146,  36, 0 }, { 255, 219,  36, 0 }, { 146, 219,  36, 0 },
    {  36, 182,  73, 0 }, {  36, 182, 182, 0 }, {  36, 146, 255, 0 },
    {  73,  73, 219, 0 }, { 146,  73, 219, 0 }, { 219,  73, 182, 0 },
    { 146,  73,  36, 0 }, {  73,  73,  73, 0 }, { 146, 146, 146, 0 },
    { 219, 219, 219, 0 }
};

static STDL_Rect rect(int x, int y, int w, int h)
{
    STDL_Rect r;

    r.x = (int16_t)x;
    r.y = (int16_t)y;
    r.w = (uint16_t)w;
    r.h = (uint16_t)h;
    return r;
}

/* 0-15 the ST's own, then fifteen ramps of sixteen shades of them */
static void set_colours(STDL_Surface *s, int deep)
{
    static STDL_Colour all[256];
    int i, j;

    for (i = 0; i < 16; i++) {
        all[i] = st_colours[i];
    }
    if (deep) {
        for (i = 1; i < 16; i++) {
            const STDL_Colour *c = &st_colours[i];

            for (j = 0; j < 16; j++) {
                STDL_Colour *d = &all[i * 16 + j];

                d->r = (uint8_t)((c->r * (j + 1)) >> 4);
                d->g = (uint8_t)((c->g * (j + 1)) >> 4);
                d->b = (uint8_t)((c->b * (j + 1)) >> 4);
                d->unused = 0;
            }
        }
    }
    STDL_SetColours(s, all, 0, deep ? 256 : 16);
}

/* every colour the screen has: 16 bars, or a grid of 16 by 16 */
static void draw_colours(STDL_Surface *s, int deep)
{
    int i, j;

    if (!deep) {
        for (i = 0; i < 16; i++) {
            STDL_Rect r = rect(i * 20, 0, 20, 200);

            STDL_FillRect(s, &r, (uint8_t)i);
        }
        return;
    }
    for (i = 0; i < 16; i++) {
        for (j = 0; j < 16; j++) {
            STDL_Rect r = rect(j * 20, 4 + i * 12, 20, 12);

            STDL_FillRect(s, &r, (uint8_t)(i * 16 + j));
        }
    }
}

/* the largest free blocks: ST-RAM, and alt-RAM (a TT's TT-RAM) where
 * there is any; Mxalloc is TOS 1.04's, and older has only ST-RAM */
static void report_memory(void)
{
    long st = (long)Mxalloc(-1L, 0);
    long alt = (long)Mxalloc(-1L, 1);

    if (st < 0) {
        st = (long)Malloc(-1L);
    }
    fprintf(stderr, "STREGONE: largest free block %ldK ST-RAM, %ldK alt-RAM\n",
            st >> 10, alt > 0 ? alt >> 10 : 0L);
}

/* the GME's index: little-endian offsets, the first of which is the
 * index's own size */
static void check_data(void)
{
    unsigned char b[4];
    unsigned long first, size;
    FILE *f = fopen("DATA\\SIMON.GME", "rb");

    if (f == NULL) {
        fprintf(stderr, "STREGONE: no DATA\\SIMON.GME (make data)\n");
        return;
    }
    if (fread(b, 1, 4, f) != 4) {
        fprintf(stderr, "STREGONE: DATA\\SIMON.GME is empty\n");
        fclose(f);
        return;
    }
    first = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
          | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
    fseek(f, 0, SEEK_END);
    size = (unsigned long)ftell(f);
    fclose(f);
    fprintf(stderr, "STREGONE: SIMON.GME %lu bytes, %lu entries\n",
            size, first >> 2);
}

int main(int argc, char *argv[])
{
    const STDL_MachineInfo *m;
    STDL_Surface *s;
    int deep, page, quit = 0;

    (void)argc;
    (void)argv;
    if (STDL_Init(STDL_INIT_VIDEO | STDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "STREGONE: %s\n", STDL_GetError());
        return 1;
    }
    STDL_UseResponsive(STDL_RESPONSIVE_COLOUR);
    s = STDL_SetVideoMode(320, 200, 8, STDL_DOUBLEBUF);
    if (s == NULL) {
        STDL_Quit();
        fprintf(stderr, "STREGONE: video: %s\n", STDL_GetError());
        return 1;
    }
    deep = s->format->BitsPerPixel == 8;
    m = STDL_GetMachineInfo();
    fprintf(stderr, "STREGONE %s\n", STREGONE_VERSION);
    fprintf(stderr, "STREGONE: _MCH %08lx, CPU %u, %s%s\n",
            (unsigned long)m->mch_cookie, (unsigned)m->cpu,
            m->is_falcon ? "Falcon" : m->is_tt ? "TT"
            : m->is_megaste ? "Mega STE" : m->is_ste ? "STE" : "ST",
            m->has_dma_sound ? ", DMA sound" : "");
    report_memory();
    check_data();

    /* said before the pages are drawn, which cover what TOS prints */
    fprintf(stderr, "STREGONE:ready 320x%d, %d colours\n", s->h,
            deep ? 256 : 16);
    set_colours(s, deep);
    for (page = 0; page < 2; page++) {
        STDL_FillRect(s, NULL, 0);
        draw_colours(s, deep);
        STDL_Flip();
    }

    while (!quit) {
        STDL_Event e;

        while (STDL_PollEvent(&e)) {
            if ((e.type == STDL_KEYDOWN && e.key.keysym.sym == STDLK_ESCAPE)
                || e.type == STDL_MOUSEBUTTONDOWN) {
                quit = 1;
            }
        }
        STDL_WaitVBL();
    }
    STDL_Quit();
    fprintf(stderr, "STREGONE:exit\n");
    return 0;
}
