/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * sys_atari.c: the machine, through STDL (sys.h).
 *
 * The screen. STDL's responsive screen, 320x200 in 256 colours on a TT
 * or a Falcon (8 planes) and in 16 on an ST (4 planes), three pages
 * where STDL has the memory for them, else two: with three, a present
 * does not wait for the blank before the engine goes on. The
 * engine draws into _screenSurface, a byte a pixel, and says where
 * (sys_mark). A present converts each 16-pixel group marked, if its
 * pixels differ from what was converted last time, into a planar copy
 * of the screen (the shadow), through a map from the 256 colours onto
 * the screen's: itself on 8 planes, the quantiser's 16 on an ST
 * (quant.c). Then it copies to the page about to be shown every group
 * the shadow changed in since that page was last shown, draws the
 * pointer on it, and flips. So the cost of a frame is what changed in
 * it, as AGOS's own dirty rectangles decide, and nothing else; a
 * present with nothing changed, the pointer where it was, is not made.
 *
 * On a TT the page's rows are each two display lines, the second
 * stride/2 on, and the copies write both, so nothing is left for STDL
 * to report (stdl_responsive.h); the pointer is STDL's own blit, which
 * STDL tracks itself.
 *
 * Time is STDL's millisecond clock; events are STDL's, in the shape
 * AGOS reads them (sys.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <mint/osbind.h>
#include <stdl/stdl.h>

#include "config.h"
#include "sys.h"
#include "quant.h"

uint32 sys_frames;

static STDL_Surface *screen;
static bool deep;               /* 8 planes */
static bool doubled;            /* a TT: each row on two display lines */
static int gbytes;              /* bytes a group: 8 or 16 */
static int gshift;              /* their log2: 3 or 4 */
static int sstride;             /* the shadow's bytes a row */
static byte *shadow;            /* the screen in planes, always current */
static byte *shown;             /* the pixels the shadow was made from */

/* groups marked by the engine, and groups each page still needs; a
 * bit a group, 20 a row */
#define PAGES 3
static uint32 marked[200];
static uint32 owed[PAGES][200];
static bool owes[PAGES];        /* any bit in owed[p] */
static bool any_marked;
static int pages;               /* 2 or 3 */
static int page;                /* the page being drawn */

/* the colours */
static byte logical[256 * 3];
static bool colours_changed;
static Quant quant;
static byte map[256];           /* logical colour -> the screen's */
static uint32 c2p4[256];        /* an ST's: a colour's four plane bits */
static bool remap_all;
static byte target[256 * 3];    /* where a fade is heading */
static bool target_set;

/* the pointer */
static byte cur_idx[32 * 32];   /* 0 transparent, else 1-15 */
static byte cur_col[16];        /* the colour of each index: logical, or
                                 * the pointer's own once it has some */
static byte cur_pal[16 * 3];    /* the pointer's own colours */
static bool cur_has_pal;
static byte cur_map[16];        /* each index's colour on the screen */
static bool cur_map_stale = true;
static int cur_w, cur_h, cur_hx, cur_hy;
static bool cur_show, cur_moved;
static bool cur_stale[PAGES];   /* the pointer's look changed since the
                                 * page's was drawn */
static int mouse_x, mouse_y;
static int drawn_x[PAGES], drawn_y[PAGES], drawn_w[PAGES], drawn_h[PAGES];

/* --- messages ----------------------------------------------------------- */

static FILE *logf;

/* warnings and errors to STREGONE.LOG, with the trace when there is
 * one (stdout, sent there by sys_init) */
static void log_open(void)
{
    if (logf == NULL) {
        logf = trace_channels != 0 ? stdout : fopen("STREGONE.LOG", "w");
    }
}

void sys_log(const char *fmt, ...)
{
    va_list ap;

    log_open();
    if (logf == NULL) {
        return;
    }
    va_start(ap, fmt);
    vfprintf(logf, fmt, ap);
    va_end(ap);
    fputc('\n', logf);
    fflush(logf);
}

void warning(const char *fmt, ...)
{
    va_list ap;

    log_open();
    if (logf == NULL) {
        return;
    }
    fputs("WARNING: ", logf);
    va_start(ap, fmt);
    vfprintf(logf, fmt, ap);
    va_end(ap);
    fputc('\n', logf);
    fflush(logf);
}

void error(const char *fmt, ...)
{
    va_list ap;

    log_open();
    if (logf != NULL) {
        fputs("ERROR: ", logf);
        va_start(ap, fmt);
        vfprintf(logf, fmt, ap);
        va_end(ap);
        fputc('\n', logf);
    }
    sys_quit();
    fputs("STREGONE: error: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

void assert_bounds(bool ok, const char *file, int line)
{
    if (!ok) {
        error("bounds check failed at %s:%d", file, line);
    }
}

/* --- start and end ------------------------------------------------------ */

bool sys_init(void)
{
    int i;

    if (STDL_Init(STDL_INIT_VIDEO | STDL_INIT_AUDIO) < 0) {
        fprintf(stderr, "STREGONE: %s\n", STDL_GetError());
        return false;
    }
    STDL_UseResponsive(STDL_RESPONSIVE_COLOUR);
    screen = STDL_SetVideoMode(320, 200, 8, STDL_TRIPLEBUF);
    if (screen == NULL) {
        STDL_Quit();
        fprintf(stderr, "STREGONE: video: %s\n", STDL_GetError());
        return false;
    }
    pages = (screen->flags & STDL_TRIPLEBUF) ? 3 : 2;
    deep = screen->format->BitsPerPixel == 8;
    gbytes = deep ? 16 : 8;
    gshift = deep ? 4 : 3;
    sstride = 20 * gbytes;
    doubled = deep && screen->pitch == 2 * sstride;
    STDL_StagePalette(1);
    for (i = 0; i < 256; i++) {
        map[i] = (byte)i;
    }

    shadow = (byte *)calloc(200, (size_t)sstride);
    shown = (byte *)calloc(200, 320);
    if (shadow == NULL || shown == NULL) {
        STDL_Quit();
        fprintf(stderr, "STREGONE: out of memory for the screen\n");
        return false;
    }
    /* a trace (debug.c's debugN, to stdout) goes to a file: the console
     * would write over the picture */
    if (trace_channels != 0) {
        freopen("STREGONE.LOG", "w", stdout);
    }

    /* every page black, as the shadow is */
    for (i = 0; i < pages; i++) {
        STDL_FillRect(screen, NULL, 0);
        STDL_Flip();
    }
    page = 0;
    mouse_x = 160;
    mouse_y = 100;
    sys_log("STREGONE: %d planes, %d pages", deep ? 8 : 4, pages);
    return true;
}

void sys_quit(void)
{
    if (screen != NULL) {
        screen = NULL;
        STDL_Quit();
    }
    if (logf != NULL) {
        fflush(logf);
        if (logf != stdout) {
            fclose(logf);
        }
        logf = NULL;
    }
    fflush(stdout);
}

/* --- time ------------------------------------------------------------- */

uint32 sys_millis(void)
{
    return STDL_GetTicks();
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* the pointer follows the mouse, read from STDL's state rather than
 * the queue, which is the engine's to take */
static void track_mouse(void)
{
    int x, y;

    STDL_GetMouseState(&x, &y);
    x = clampi(x, 0, 319);
    y = clampi(y, 0, 199);
    if (x != mouse_x || y != mouse_y) {
        mouse_x = x;
        mouse_y = y;
        cur_moved = true;
    }
}

/* the profile's sums (profile_log) */
static uint32 prof_start, prof_frames, prof_work, prof_most, prof_groups;
static uint32 prof_timer, prof_remaps, prof_remap_work, prof_idle, prof_marked;

/* the pointer moves at the display's rate while the engine waits: a
 * blank at a time, and what is left of one less than a blank on the
 * clock, as a blank can be 20ms away */
void sys_delay(uint32 ms)
{
    uint32 end = STDL_GetTicks() + ms;

    for (;;) {
        int32 left;
        uint32 t0;

        STDL_PumpEvents();
        track_mouse();
        left = (int32)(end - STDL_GetTicks());
        if (left <= 0) {
            break;
        }
        if (cur_moved && cur_show) {
            sys_present();
            continue;
        }
        t0 = config.profile ? STDL_GetHz38400() : 0;
        if (left >= 20) {
            STDL_WaitVBL();
        } else {
            while ((int32)(end - STDL_GetTicks()) > 0) {
            }
        }
        if (config.profile) {
            prof_idle += STDL_GetHz38400() - t0;
        }
    }
}

void sys_delay_tick(uint32 ms, uint32 tick)
{
    sys_delay(tick < ms ? tick : ms);
}

/* --- the screen ---------------------------------------------------------- */

void sys_mark(int x, int y, int w, int h)
{
    uint32 bits;
    int g0, g1;

    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > 320) {
        w = 320 - x;
    }
    if (y + h > 200) {
        h = 200 - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }
    g0 = x >> 4;
    g1 = (x + w - 1) >> 4;
    bits = (g1 >= 31 ? 0xFFFFFFFFu : ((1u << (g1 + 1)) - 1)) & ~((1u << g0) - 1);
    while (h--) {
        marked[y++] |= bits;
    }
    any_marked = true;
}

void sys_mark_all(void)
{
    sys_mark(0, 0, 320, 200);
}

void sys_mark_groups(int y, uint32 groups)
{
    if (y >= 0 && y < 200 && groups != 0) {
        marked[y] |= groups & 0xFFFFF;
        any_marked = true;
    }
}

/* the four plane bits of an ST colour slot, each in the low bit of a
 * byte of a long, plane 0 in the top byte */
static void build_c2p4(void)
{
    int c;

    for (c = 0; c < 256; c++) {
        uint32 s = map[c];

        c2p4[c] = ((s & 1) << 24) | ((s & 2) << 15) | ((s & 4) << 6) | ((s & 8) >> 3);
    }
}

/* sixteen pixels into a group of 4 planes, noting their colours for the
 * quantiser, unless they are what OLD shows already (and FORCE is 0):
 * nonzero if converted, and OLD then has them.
 *
 * In assembly: in C, gcc 4.6 kept its sums on the stack and called
 * memcpy for the copy, about 3,000 cycles a group on an ST. Each pixel
 * is its slot's four plane bits from c2p4, one in the low bit of each
 * byte of a long, shifted into one of two sums (pixels 0-7 and 8-15);
 * each sum's bytes are then its pixels' plane bytes, which two movep.l
 * put in the high and low bytes of the group's four plane words. */
static int conv4(const byte *src, byte *old, uint16 *dst, int force)
{
    __asm__ volatile(
        "tst.w %1\n\t"
        "jne 1f\n\t"
        "move.l (%0),%%d0\n\t"
        "cmp.l (%2),%%d0\n\t"
        "jne 1f\n\t"
        "move.l 4(%0),%%d0\n\t"
        "cmp.l 4(%2),%%d0\n\t"
        "jne 1f\n\t"
        "move.l 8(%0),%%d0\n\t"
        "cmp.l 8(%2),%%d0\n\t"
        "jne 1f\n\t"
        "move.l 12(%0),%%d0\n\t"
        "cmp.l 12(%2),%%d0\n\t"
        "jne 1f\n\t"
        "moveq #0,%1\n\t"
        "jra 9f\n"
        "1:\n\t"
        "move.l (%0),(%2)\n\t"
        "move.l 4(%0),4(%2)\n\t"
        "move.l 8(%0),8(%2)\n\t"
        "move.l 12(%0),12(%2)\n\t"
        "moveq #-1,%%d3\n\t"
        "moveq #0,%%d1\n\t"
        ".rept 8\n\t"
        "moveq #0,%%d0\n\t"
        "move.b (%0)+,%%d0\n\t"
        "move.b %%d3,(%5,%%d0.w)\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.l %%d1,%%d1\n\t"
        "or.l (%4,%%d0.w),%%d1\n\t"
        ".endr\n\t"
        "moveq #0,%%d2\n\t"
        ".rept 8\n\t"
        "moveq #0,%%d0\n\t"
        "move.b (%0)+,%%d0\n\t"
        "move.b %%d3,(%5,%%d0.w)\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.l %%d2,%%d2\n\t"
        "or.l (%4,%%d0.w),%%d2\n\t"
        ".endr\n\t"
        "movep.l %%d1,0(%3)\n\t"
        "movep.l %%d2,1(%3)\n\t"
        "moveq #1,%1\n"
        "9:"
        : "+a"(src), "+d"(force)
        : "a"(old), "a"(dst), "a"(c2p4), "a"(quant.fresh)
        : "d0", "d1", "d2", "d3", "cc", "memory");
    return force;
}

/* conv4 for a remap, which converts every group: no compare, and no
 * colours noted, as the quantiser forgets them after a remap */
static void conv4_all(const byte *src, byte *old, uint16 *dst)
{
    __asm__ volatile(
        "move.l (%0),(%1)\n\t"
        "move.l 4(%0),4(%1)\n\t"
        "move.l 8(%0),8(%1)\n\t"
        "move.l 12(%0),12(%1)\n\t"
        "moveq #0,%%d1\n\t"
        ".rept 8\n\t"
        "moveq #0,%%d0\n\t"
        "move.b (%0)+,%%d0\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.l %%d1,%%d1\n\t"
        "or.l (%3,%%d0.w),%%d1\n\t"
        ".endr\n\t"
        "moveq #0,%%d2\n\t"
        ".rept 8\n\t"
        "moveq #0,%%d0\n\t"
        "move.b (%0)+,%%d0\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.w %%d0,%%d0\n\t"
        "add.l %%d2,%%d2\n\t"
        "or.l (%3,%%d0.w),%%d2\n\t"
        ".endr\n\t"
        "movep.l %%d1,0(%2)\n\t"
        "movep.l %%d2,1(%2)"
        : "+a"(src)
        : "a"(old), "a"(dst), "a"(c2p4)
        : "d0", "d1", "d2", "cc", "memory");
}

/* sixteen pixels into a group of 8 planes */
static void conv8(const byte *src, uint16 *dst)
{
    uint16 p[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    int i, k;

    for (i = 0; i < 16; i++) {
        uint16 c = src[i];

        for (k = 0; k < 8; k++) {
            p[k] = (uint16)((p[k] << 1) | ((c >> k) & 1));
        }
    }
    for (k = 0; k < 8; k++) {
        dst[k] = p[k];
    }
}

/* convert what was marked into the shadow, where it changed; the
 * number of groups converted */
static uint32 convert(void)
{
    uint32 count = 0;
    const byte *src = _screenSurface.pixels;
    byte *old = shown, *dst = shadow;
    int y;

    /* rows by pointer, and a row's groups by shifting its bits out: no
     * multiply, and no shift by a count, which a 68000 pays for */
    for (y = 0; y < 200; y++, src += 320, old += 320, dst += sstride) {
        uint32 bits = marked[y], done = 0, bit = 1;
        const byte *gs = src;
        byte *go = old, *gd = dst;

        if (bits == 0) {
            continue;
        }
        marked[y] = 0;
        for (; bits != 0; bits >>= 1, bit <<= 1, gs += 16, go += 16, gd += gbytes) {
            if (!(bits & 1)) {
                continue;
            }
            prof_marked++;
            if (!deep) {
                if (remap_all) {
                    conv4_all(gs, go, (uint16 *)gd);
                } else if (!conv4(gs, go, (uint16 *)gd, 0)) {
                    continue;
                }
            } else {
                const uint32 *s = (const uint32 *)gs;
                uint32 *o = (uint32 *)go;

                if (!remap_all && s[0] == o[0] && s[1] == o[1] && s[2] == o[2] && s[3] == o[3]) {
                    continue;
                }
                o[0] = s[0];
                o[1] = s[1];
                o[2] = s[2];
                o[3] = s[3];
                conv8(gs, (uint16 *)gd);
            }
            done |= bit;
            count++;
        }
        if (done != 0) {
            owed[0][y] |= done;
            owed[1][y] |= done;
            owed[2][y] |= done;
        }
    }
    if (count != 0) {
        owes[0] = owes[1] = owes[2] = true;
    }
    any_marked = false;
    remap_all = false;
    return count;
}

/* the groups a box covers, owed again to a page */
static void owe_box(int p, int x, int y, int w, int h)
{
    uint32 bits;
    int g0, g1;

    if (w <= 0 || h <= 0) {
        return;
    }
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > 320) {
        w = 320 - x;
    }
    if (y + h > 200) {
        h = 200 - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }
    g0 = x >> 4;
    g1 = (x + w - 1) >> 4;
    bits = ((1u << (g1 + 1)) - 1) & ~((1u << g0) - 1);
    while (h--) {
        owed[p][y++] |= bits;
    }
    owes[p] = true;
}

/* copy what the page is owed from the shadow */
static void pay(int p)
{
    byte *row = screen->pixels;
    const byte *srow = shadow;
    int y;

    if (!owes[p]) {
        return;
    }
    owes[p] = false;
    for (y = 0; y < 200; y++, row += screen->pitch, srow += sstride) {
        uint32 bits = owed[p][y];
        int g = 0;

        if (bits == 0) {
            continue;
        }
        owed[p][y] = 0;
        while (bits) {
            int n;

            while (!(bits & 1)) {
                bits >>= 1;
                g++;
            }
            for (n = 0; bits & 1; n++) {
                bits >>= 1;
            }
            {
                const uint32 *s = (const uint32 *)(srow + (g << gshift));
                uint32 *d = (uint32 *)(row + (g << gshift));
                int k = n << (gshift - 2);  /* longs */

                /* a long at a time: memcpy's call and checks cost more
                 * than a group of 8 bytes */
                if (doubled) {
                    uint32 *d2 = (uint32 *)((byte *)d + sstride);

                    do {
                        *d2++ = *s;
                        *d++ = *s++;
                    } while (--k);
                } else {
                    do {
                        *d++ = *s++;
                    } while (--k);
                }
            }
            g += n;
        }
    }
}

/* the screen's colour nearest an r, g, b: of the 256 on 8 planes, of
 * the quantiser's 16 on an ST */
static byte nearest_shown(const byte *c)
{
    const byte *pal = deep ? logical : quant.slot;
    int n = deep ? 256 : 16, i, best = 0;
    long bestd = 0x7FFFFFFFL;

    for (i = 0; i < n; i++) {
        int dr = pal[i * 3] - c[0], dg = pal[i * 3 + 1] - c[1], db = pal[i * 3 + 2] - c[2];
        long d = (long)STDL_MulS16(dr, dr) + STDL_MulS16(dg, dg) + STDL_MulS16(db, db);

        if (d < bestd) {
            bestd = d;
            best = i;
        }
    }
    return (byte)best;
}

static void build_cur_map(void)
{
    int i;

    for (i = 0; i < 16; i++) {
        cur_map[i] = cur_has_pal ? nearest_shown(&cur_pal[(cur_col[i] & 15) * 3])
                                 : map[cur_col[i]];
    }
    cur_map_stale = false;
}

/* the pointer's look changed: every page's to be drawn again */
static void pointer_stale(void)
{
    cur_map_stale = true;
    cur_moved = true;
    cur_stale[0] = cur_stale[1] = cur_stale[2] = true;
}

/* whether page P's pointer is not the one to be shown, or where */
static bool pointer_owed(int p)
{
    if (!cur_show || cur_w == 0) {
        return drawn_w[p] != 0;
    }
    return cur_stale[p] || drawn_w[p] == 0 || drawn_x[p] != mouse_x - cur_hx
           || drawn_y[p] != mouse_y - cur_hy;
}

static void draw_pointer(int p)
{
    int x, y;

    drawn_w[p] = 0;
    cur_stale[p] = false;
    if (!cur_show || cur_w == 0) {
        return;
    }
    if (cur_map_stale) {
        build_cur_map();
    }
    x = mouse_x - cur_hx;
    y = mouse_y - cur_hy;
    STDL_BlitIndexed8(screen, cur_idx, cur_w, x, y, cur_w, cur_h, cur_map, 0);
    drawn_x[p] = x;
    drawn_y[p] = y;
    drawn_w[p] = cur_w;
    drawn_h[p] = cur_h;
}

/* the colours to the screen: on 8 planes as they are, on an ST
 * through the quantiser, which may move the map (and so every pixel
 * shown) or only the registers. They are staged just before the Flip:
 * staging writes them in the next blank, and Flip holds back only what
 * was staged once it is called, so colours staged before a picture's
 * conversion (a TT's whole screen takes frames) showed the page before
 * it in them */
static bool regs_owed;

static void set_registers(const byte *rgb, int n)
{
    STDL_Colour c[256];
    int i;

    for (i = 0; i < n; i++) {
        c[i].r = rgb[i * 3];
        c[i].g = rgb[i * 3 + 1];
        c[i].b = rgb[i * 3 + 2];
        c[i].unused = 0;
    }
    STDL_SetColours(screen, c, 0, n);
}

static void update_colours_st(uint32 groups)
{
    uint32 t0 = config.profile ? STDL_GetHz38400() : 0;

    switch (quant_update(&quant, logical, target_set ? target : NULL,
                         colours_changed, groups, _screenSurface.pixels)) {
    case QUANT_REMAP:
        if (config.profile > 1) {
            sys_log("STREGONE:remap chosen in %lu 38400ths, %s",
                    (unsigned long)(STDL_GetHz38400() - t0), quant_why);
        }
        memcpy(map, quant.map, sizeof(map));
        build_c2p4();
        remap_all = true;
        sys_mark_all();
        convert();
        if (config.profile > 1) {
            sys_log("STREGONE:remap converted at %lu 38400ths",
                    (unsigned long)(STDL_GetHz38400() - t0));
        }
        /* the screen as it was, in new colours: nothing drawn */
        memset(quant.fresh, 0, sizeof(quant.fresh));
        if (config.profile) {
            prof_remaps++;
            prof_remap_work += STDL_GetHz38400() - t0;
        }
        /* fall through */
    case QUANT_REGS:
        regs_owed = true;
        pointer_stale();
        break;
    default:
        break;
    }
    colours_changed = false;
    target_set = false;
}

/* the profile (STREGONE.CFG's profile = 1): each 10 seconds, the
 * frames shown, the presenter's work a frame and its most (converting,
 * the colours, the copies and the pointer: everything but the Flip's
 * wait), the groups converted, the VGA's timer runs against the 200
 * that 10 seconds should have, the remaps and what they cost, and the
 * time the engine waited in sys_delay. Timed by STDL's 38,400Hz clock. */

static void __attribute__((noinline)) profile_log(uint32 now)
{
    uint32 secs = (now - prof_start) / 1000;
    uint32 f = prof_frames != 0 ? prof_frames : 1;
    /* 38,400ths to hundredths of a millisecond: * 100 / 38.4 */
    uint32 avg = prof_work * 125 / 48 / f;
    uint32 most = prof_most * 125 / 48;
    uint32 remap = prof_remaps != 0 ? prof_remap_work * 125 / 48 / prof_remaps : 0;
    uint32 idle = prof_idle * 5 / 192;      /* milliseconds */

    sys_log("STREGONE:profile %lus: %lu frames, work %lu.%02lums a frame "
            "(most %lu.%02lu), %lu of %lu groups marked a frame, timer %lu of %lu, "
            "%lu remaps of %lu.%02lums, idle %lums",
            (unsigned long)secs, (unsigned long)prof_frames,
            (unsigned long)(avg / 100), (unsigned long)(avg % 100),
            (unsigned long)(most / 100), (unsigned long)(most % 100),
            (unsigned long)(prof_groups / f), (unsigned long)(prof_marked / f),
            (unsigned long)(sys_timer_runs - prof_timer),
            (unsigned long)((now - prof_start) / 50),
            (unsigned long)prof_remaps,
            (unsigned long)(remap / 100), (unsigned long)(remap % 100),
            (unsigned long)idle);
    prof_start = now;
    prof_frames = prof_work = prof_most = prof_groups = 0;
    prof_remaps = prof_remap_work = prof_idle = prof_marked = 0;
    prof_timer = sys_timer_runs;
}

void sys_present(void)
{
    uint32 groups = 0;
    uint32 t0 = config.profile ? STDL_GetHz38400() : 0;

    if (screen == NULL || _screenSurface.pixels == NULL) {
        return;
    }
    /* nothing to show: the page as it is will do */
    if (!any_marked && !colours_changed && !target_set && !regs_owed
        && !owes[page] && !pointer_owed(page)) {
        cur_moved = false;
        return;
    }
    if (colours_changed) {
        pointer_stale();
    }
    if (deep && colours_changed) {
        regs_owed = true;
        colours_changed = false;
    }
    if (any_marked) {
        groups = convert();
    }
    if (!deep) {
        update_colours_st(groups);
    }
    /* the pointer where this page last had it, then whatever it owes */
    owe_box(page, drawn_x[page], drawn_y[page], drawn_w[page], drawn_h[page]);
    pay(page);
    draw_pointer(page);
    if (regs_owed) {
        if (deep) {
            set_registers(logical, 256);
        } else {
            set_registers(quant.slot, 16);
        }
        regs_owed = false;
    }
    if (config.profile) {
        uint32 now = STDL_GetTicks(), work = STDL_GetHz38400() - t0;

        prof_frames++;
        prof_work += work;
        prof_groups += groups;
        if (work > prof_most) {
            prof_most = work;
        }
        if (prof_start == 0) {
            prof_start = now;
            prof_timer = sys_timer_runs;
        } else if (now - prof_start >= 10000) {
            profile_log(now);
        }
    }
    STDL_Flip();
    page = page + 1 == pages ? 0 : page + 1;
    sys_frames++;
    cur_moved = false;
}

void sys_fade_target(const byte *rgb, uint num)
{
    if (num > 256) {
        num = 256;
    }
    memcpy(target, logical, sizeof(target));
    memcpy(target, rgb, num * 3);
    target_set = !deep;         /* only the quantiser wants it */
}

void sys_set_palette(const byte *rgb, uint first, uint num)
{
    if (first >= 256) {
        return;
    }
    if (first + num > 256) {
        num = 256 - first;
    }
    if (memcmp(&logical[first * 3], rgb, num * 3) != 0) {
        memcpy(&logical[first * 3], rgb, num * 3);
        colours_changed = true;
    }
}

/* --- the pointer -------------------------------------------------------- */

void sys_set_cursor(const byte *pixels, uint w, uint h, int hotx, int hoty, byte key)
{
    uint i, n = 1;

    if (w > 32) {
        w = 32;
    }
    if (h > 32) {
        h = 32;
    }
    memset(cur_col, 0, sizeof(cur_col));
    for (i = 0; i < (uint)STDL_MulU16(w, h); i++) {
        byte c = pixels[i];
        uint k;

        if (c == key) {
            cur_idx[i] = 0;
            continue;
        }
        for (k = 1; k < n; k++) {
            if (cur_col[k] == c) {
                break;
            }
        }
        if (k == n) {
            if (n < 16) {
                cur_col[n++] = c;
            } else {
                k = 15;         /* more than 15 colours: rare, share the last */
            }
        }
        cur_idx[i] = (byte)k;
    }
    cur_w = (int)w;
    cur_h = (int)h;
    cur_hx = hotx;
    cur_hy = hoty;
    pointer_stale();
}

void sys_set_cursor_palette(const byte *rgb, uint first, uint num)
{
    if (first >= 16) {
        return;
    }
    if (first + num > 16) {
        num = 16 - first;
    }
    memcpy(&cur_pal[first * 3], rgb, num * 3);
    cur_has_pal = true;
    pointer_stale();
}

void sys_show_cursor(bool show)
{
    static bool logged;

    if (show != cur_show) {
        cur_show = show;
        cur_moved = true;
    }
    /* the first time: the game can be played, which the tests wait for */
    if (show && !logged) {
        logged = true;
        sys_log("STREGONE:pointer");
    }
}

void sys_warp_mouse(int x, int y)
{
    mouse_x = clampi(x, 0, 319);
    mouse_y = clampi(y, 0, 199);
    STDL_WarpMouse((uint16_t)mouse_x, (uint16_t)mouse_y);
    cur_moved = true;
}

/* --- events ------------------------------------------------------------- */

bool sys_poll_event(SysEvent *e)
{
    STDL_Event ev;

    track_mouse();
    while (STDL_PollEvent(&ev)) {
        memset(e, 0, sizeof(*e));
        switch (ev.type) {
        case STDL_KEYDOWN:
        case STDL_KEYUP:
            e->type = ev.type == STDL_KEYDOWN ? SYS_EV_KEYDOWN : SYS_EV_KEYUP;
            e->kbd.keycode = ev.key.keysym.sym;
            e->kbd.ascii = ev.key.keysym.unicode;
            if (ev.key.keysym.mod & STDL_KMOD_CTRL) {
                e->kbd.flags |= KBD_CTRL;
            }
            if (ev.key.keysym.mod & STDL_KMOD_ALT) {
                e->kbd.flags |= KBD_ALT;
            }
            if (ev.key.keysym.mod & STDL_KMOD_SHIFT) {
                e->kbd.flags |= KBD_SHIFT;
            }
            break;
        case STDL_MOUSEMOTION:
            e->type = SYS_EV_MOUSEMOVE;
            e->x = (int16)clampi(ev.motion.x, 0, 319);
            e->y = (int16)clampi(ev.motion.y, 0, 199);
            break;
        case STDL_MOUSEBUTTONDOWN:
        case STDL_MOUSEBUTTONUP:
            e->x = (int16)clampi(ev.button.x, 0, 319);
            e->y = (int16)clampi(ev.button.y, 0, 199);
            if (ev.button.button == STDL_BUTTON_LEFT) {
                e->type = ev.type == STDL_MOUSEBUTTONDOWN ? SYS_EV_LBUTTONDOWN : SYS_EV_LBUTTONUP;
            } else if (ev.button.button == STDL_BUTTON_RIGHT) {
                e->type = ev.type == STDL_MOUSEBUTTONDOWN ? SYS_EV_RBUTTONDOWN : SYS_EV_RBUTTONUP;
            } else {
                continue;
            }
            break;
        case STDL_QUIT:
            e->type = SYS_EV_QUIT;
            break;
        default:
            continue;
        }
        if (e->type != SYS_EV_MOUSEMOVE && e->type != SYS_EV_LBUTTONDOWN
            && e->type != SYS_EV_LBUTTONUP && e->type != SYS_EV_RBUTTONDOWN
            && e->type != SYS_EV_RBUTTONUP) {
            e->x = (int16)mouse_x;
            e->y = (int16)mouse_y;
        }
        return true;
    }
    return false;
}

/* --- sound: Phase 4 ----------------------------------------------------- */

bool sys_has_samples(void)
{
    return false;
}

void sys_music_play(uint track, bool loop)
{
}

void sys_music_stop(void)
{
}

void sys_music_pause(bool pause)
{
}

void sys_effect_play(uint id)
{
}

void sys_effect_stop(void)
{
}

bool sys_effect_active(void)
{
    return false;
}

/* speech, until DMA sound plays it: timed by its length, as the game's
 * scripts wait for it to end */
static bool speech_on;
static uint32 speech_end;

void sys_speech_play(uint file, uint32 offset, uint32 length, bool heard)
{
    uint32 n = length >> 4;

    /* ms = length * 1000 / 12517, as length / 16 * 5235 / 4096, in 16
     * bits: a clip is at most 42 seconds, 33K sixteens */
    if (n > 0xFFFF) {
        n = 0xFFFF;
    }
    speech_end = sys_millis() + (STDL_MulU16((uint16)n, 5235) >> 12);
    speech_on = true;
}

void sys_speech_stop(void)
{
    speech_on = false;
}

bool sys_speech_active(void)
{
    if (speech_on && (int32)(sys_millis() - speech_end) >= 0) {
        speech_on = false;
    }
    return speech_on;
}
