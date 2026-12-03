/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * sys_atari.c: the machine, through STDL (sys.h).
 *
 * The screen. STDL's responsive screen, 320x200 in 256 colours on a TT
 * or a Falcon (8 planes) and in 16 on an ST (4 planes), two pages. The
 * engine draws into _screenSurface, a byte a pixel, and says where
 * (sys_mark). A present converts each 16-pixel group marked, if its
 * pixels differ from what was converted last time, into a planar copy
 * of the screen (the shadow), through a map from the 256 colours onto
 * the screen's: itself on 8 planes, the quantiser's 16 on an ST
 * (quant.c). Then it copies to the page about to be shown every group
 * the shadow changed in since that page was last shown, draws the
 * pointer on it, and flips. So the cost of a frame is what changed in
 * it, as AGOS's own dirty rectangles decide, and nothing else.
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
static uint32 marked[200];
static uint32 owed[2][200];
static bool any_marked;
static int page;                /* the page being drawn: 0 or 1 */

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
static int mouse_x, mouse_y;
static int drawn_x[2], drawn_y[2], drawn_w[2], drawn_h[2];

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
    screen = STDL_SetVideoMode(320, 200, 8, STDL_DOUBLEBUF);
    if (screen == NULL) {
        STDL_Quit();
        fprintf(stderr, "STREGONE: video: %s\n", STDL_GetError());
        return false;
    }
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

    /* both pages black, as the shadow is */
    STDL_FillRect(screen, NULL, 0);
    STDL_Flip();
    STDL_FillRect(screen, NULL, 0);
    STDL_Flip();
    page = 0;
    mouse_x = 160;
    mouse_y = 100;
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

void sys_delay(uint32 ms)
{
    uint32 end = STDL_GetTicks() + ms;

    /* the pointer moves at the display's rate while the engine waits */
    for (;;) {
        STDL_PumpEvents();
        track_mouse();
        if ((int32)(end - STDL_GetTicks()) <= 0) {
            break;
        }
        if (cur_moved && cur_show) {
            sys_present();
        } else {
            STDL_WaitVBL();
        }
    }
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

/* sixteen pixels into a group of 4 planes, noting their colours for
 * the quantiser */
static void conv4(const byte *src, uint16 *dst)
{
    byte *fresh = quant.fresh;
    uint32 a = 0, b = 0;
    int i;

    for (i = 0; i < 8; i++) {
        a = (a << 1) | c2p4[src[i]];
        fresh[src[i]] = 1;
    }
    for (i = 8; i < 16; i++) {
        b = (b << 1) | c2p4[src[i]];
        fresh[src[i]] = 1;
    }
    dst[0] = (uint16)(((a >> 16) & 0xFF00) | ((b >> 24) & 0xFF));
    dst[1] = (uint16)(((a >> 8) & 0xFF00) | ((b >> 16) & 0xFF));
    dst[2] = (uint16)((a & 0xFF00) | ((b >> 8) & 0xFF));
    dst[3] = (uint16)(((a << 8) & 0xFF00) | (b & 0xFF));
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
    int y, g;

    /* rows by pointer: no multiply a row */
    for (y = 0; y < 200; y++, src += 320, old += 320, dst += sstride) {
        uint32 bits = marked[y], done = 0;

        if (bits == 0) {
            continue;
        }
        marked[y] = 0;
        for (g = 0; g < 20; g++) {
            const uint32 *s, *o;

            if (!(bits & (1u << g))) {
                continue;
            }
            s = (const uint32 *)(src + g * 16);
            o = (const uint32 *)(old + g * 16);
            if (!remap_all && s[0] == o[0] && s[1] == o[1] && s[2] == o[2] && s[3] == o[3]) {
                continue;
            }
            memcpy(old + g * 16, src + g * 16, 16);
            if (deep) {
                conv8(src + g * 16, (uint16 *)(dst + g * 16));
            } else {
                conv4(src + g * 16, (uint16 *)(dst + g * 8));
            }
            done |= 1u << g;
            count++;
        }
        owed[0][y] |= done;
        owed[1][y] |= done;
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
}

/* copy what the page is owed from the shadow */
static void pay(int p)
{
    byte *row = screen->pixels;
    const byte *srow = shadow;
    int y;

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
                const byte *s = srow + (g << gshift);
                byte *d = row + (g << gshift);
                size_t len = (size_t)n << gshift;

                memcpy(d, s, len);
                if (doubled) {
                    memcpy(d + sstride, s, len);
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

static void draw_pointer(int p)
{
    int x, y;

    drawn_w[p] = 0;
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
    switch (quant_update(&quant, logical, target_set ? target : NULL,
                         colours_changed, groups, _screenSurface.pixels)) {
    case QUANT_REMAP:
        memcpy(map, quant.map, sizeof(map));
        build_c2p4();
        remap_all = true;
        sys_mark_all();
        convert();
        /* fall through */
    case QUANT_REGS:
        regs_owed = true;
        cur_map_stale = true;
        break;
    default:
        break;
    }
    colours_changed = false;
    target_set = false;
}

void sys_present(void)
{
    uint32 groups = 0;

    if (screen == NULL || _screenSurface.pixels == NULL) {
        return;
    }
    if (colours_changed) {
        cur_map_stale = true;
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
    if (cur_show && (drawn_w[page] == 0 || drawn_x[page] != mouse_x - cur_hx
                     || drawn_y[page] != mouse_y - cur_hy)) {
        cur_moved = true;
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
    STDL_Flip();
    page ^= 1;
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
    target_set = true;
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
    cur_moved = true;
    cur_map_stale = true;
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
    cur_map_stale = true;
    cur_moved = true;
}

void sys_show_cursor(bool show)
{
    if (show != cur_show) {
        cur_show = show;
        cur_moved = true;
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

void sys_speech_play(uint id)
{
}

void sys_speech_stop(void)
{
}

bool sys_speech_active(void)
{
    return false;
}
