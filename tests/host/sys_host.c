/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * sys_host.c: the machine on the host (sys.h), headless and repeatable.
 *
 * Time is virtual: it moves only when the engine waits (sys_delay), so
 * a run is the same run every time, as fast as the host goes. Events
 * come from a script, each at a time of its own. Frames can be written
 * out as pictures (PPM), in the game's 256 colours or through the ST's
 * quantiser, as an ST shows them: split at the panel into two halves of
 * 16 colours each where sys_atari.c splits it. host_main.c reads the
 * options.
 *
 * The pictures are what the Atari's presenter would show: only the
 * 16-pixel groups the engine marked (sys_mark) reach them, as only
 * those are converted there. -m checks it: at each present, any group
 * of the screen that differs from what was shown and was not marked is
 * a write the engine forgot to mark, and is reported.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>

#include "sys.h"
#include "quant.h"
#include "host.h"

uint32 sys_frames;

HostOptions host;

static uint32 now;              /* virtual milliseconds */
static uint32 spins;            /* sys_millis calls since time moved */
static byte logical[256 * 3];
static bool colours_changed;
/* an ST's two halves, as sys_atari.c has them: [0] the picture above
 * the split, or all of it unsplit, [1] from the split down */
static Quant quant[2] = { { .bonus = spriteBonus } };  /* as sys_atari.c's */
static bool split;
static byte shown_st[2][256 * 3];   /* what an ST's registers show a colour as */
static uint32 next_dump;
static uint32 marked[200];      /* groups marked: a bit each, 20 a row */
static byte shown[320 * 200];   /* the picture as the presenter has it */
static uint32 unmarked_reports;
static byte target[256 * 3];
static bool target_set;
static int mouse_x = 160, mouse_y = 100;

static byte cursor[32 * 32];
static int cur_w, cur_h, cur_hx, cur_hy;
static byte cur_key;
static bool cur_show;
static byte cur_pal[16 * 3];
static bool cur_has_pal;

/* --- messages ----------------------------------------------------------- */

void sys_log(const char *fmt, ...)
{
    va_list ap;

    fflush(stdout);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void warning(const char *fmt, ...)
{
    va_list ap;

    fflush(stdout);
    fputs("WARNING: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

void error(const char *fmt, ...)
{
    va_list ap;

    fflush(stdout);
    fprintf(stderr, "ERROR at %ums: ", now);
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

/* --- start and end, time ----------------------------------------------- */

bool sys_init(void)
{
    next_dump = host.dump_every;
    return true;
}

void sys_quit(void)
{
    fflush(stdout);
}

uint32 sys_millis(void)
{
    /* a loop that waits on the clock without waiting would never end:
     * let time creep on */
    if (++spins > 100000) {
        spins = 0;
        now++;
    }
    return now;
}

void sys_delay(uint32 ms)
{
    now += ms ? ms : 1;
    spins = 0;
}

void sys_delay_tick(uint32 ms, uint32 tick)
{
    (void)tick;
    sys_delay(ms);
}

/* --- pictures ----------------------------------------------------------- */

/* each colour as its slot shows it: the slots are at the machine's
 * levels (quant_levels, -q or -Q), which its registers show exactly */
static void st_colours(void)
{
    int h, i;

    for (h = 0; h < 2; h++) {
        const Quant *q = &quant[split ? h : 0];

        for (i = 0; i < 256; i++) {
            memcpy(&shown_st[h][i * 3], &q->slot[q->map[i] * 3], 3);
        }
    }
}

/* beside a picture, for measuring it (-i): NAME.idx the screen's
 * logical colours, a byte a pixel, and then the 256 colours; NAME.txt
 * the sprites shown (id, zone, bank, where and how big), whether an ST
 * splits the picture, and each half's choice (the slots, the colours
 * they are, each colour's slot and weight) */
static void host_dump_state(const char *name)
{
    char path[512];
    const VgaSprite *vsp;
    FILE *f;
    int h, i;

    snprintf(path, sizeof(path), "%s/%s.idx", host.out_dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        warning("cannot write %s", path);
        return;
    }
    fwrite(shown, 1, sizeof(shown), f);
    fwrite(logical, 1, sizeof(logical), f);
    fclose(f);
    snprintf(path, sizeof(path), "%s/%s.txt", host.out_dir, name);
    f = fopen(path, "w");
    if (f == NULL) {
        warning("cannot write %s", path);
        return;
    }
    for (vsp = _vgaSprites; vsp->id != 0; vsp++) {
        const byte *file2 = _vgaBufferPointers[vsp->zoneNum].vgaFile2;
        const uint16 *vlut = &_videoWindows[(vsp->windowNum & 0x7FFF) * 4];
        int image = vsp->image, w = 0, ht = 0;

        if (image < 0) {
            image = (int)vcReadVar((uint)-image);
        }
        if (file2 != NULL && image != 0) {
            w = read_be16(file2 + image * 8 + 6);
            ht = file2[image * 8 + 5];
        }
        fprintf(f, "sprite %u zone %u bank %u window %u image %d at %d %d size %d %d "
                "flags %u priority %u\n", vsp->id, vsp->zoneNum, vsp->palette,
                vsp->windowNum & 0x7FFF, image, (vlut[0] * 2 + vsp->x - _scrollX) * 8,
                vlut[1] + vsp->y - _scrollY, w, ht, vsp->flags, vsp->priority);
        if (image != 0) {
            /* the colours it shows, which an ST's choice weighs more
             * (spriteBonus) */
            uint base;
            const uint32 m = spriteColours(vsp, &base);

            fprintf(f, "colours %u", vsp->id);
            for (i = 0; i < 32; i++) {
                if (m & (1UL << i)) {
                    fprintf(f, " %u", base + (uint)i);
                }
            }
            fprintf(f, "\n");
        }
    }
    fprintf(f, "split %d\n", split);
    for (h = 0; host.st && h < (split ? 2 : 1); h++) {
        const Quant *q = &quant[h];

        fprintf(f, "half %d used %d\n", h, q->used);
        for (i = 0; i < 16; i++) {
            fprintf(f, "slot %d rep %u rgb %u %u %u\n", i, q->rep[i], q->slot[i * 3],
                    q->slot[i * 3 + 1], q->slot[i * 3 + 2]);
        }
        for (i = 0; i < 256; i++) {
            fprintf(f, "colour %d slot %u weight %u\n", i, q->map[i], q->weight[i]);
        }
    }
    fclose(f);
}

void host_dump(const char *name)
{
    char path[512];
    FILE *f;
    int x, y;

    if (_screenSurface.pixels == NULL) {
        return;
    }
    if (host.st) {
        st_colours();
    }
    snprintf(path, sizeof(path), "%s/%s.ppm", host.out_dir, name);
    f = fopen(path, "wb");
    if (f == NULL) {
        warning("cannot write %s", path);
        return;
    }
    if (host.state) {
        host_dump_state(name);
    }
    fprintf(f, "P6\n320 200\n255\n");
    for (y = 0; y < 200; y++) {
        const byte *pal = !host.st ? logical : shown_st[y >= QUANT_SPLIT];

        for (x = 0; x < 320; x++) {
            byte c = shown[y * 320 + x];
            int cx = x - (mouse_x - cur_hx), cy = y - (mouse_y - cur_hy);

            if (cur_show && cx >= 0 && cy >= 0 && cx < cur_w && cy < cur_h
                && cursor[cy * cur_w + cx] != cur_key) {
                c = cursor[cy * cur_w + cx];
                if (cur_has_pal) {
                    fwrite(&cur_pal[(c & 15) * 3], 1, 3, f);
                    continue;
                }
            }
            fwrite(&pal[c * 3], 1, 3, f);
        }
    }
    fclose(f);
}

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
    bits = ((1u << (g1 + 1)) - 1) & ~((1u << g0) - 1);
    while (h--) {
        marked[y++] |= bits;
    }
}

void sys_mark_all(void)
{
    sys_mark(0, 0, 320, 200);
}

void sys_mark_groups(int y, uint32 groups)
{
    if (y >= 0 && y < 200) {
        marked[y] |= groups & 0xFFFFF;
    }
}

/* the presenter's conversion: marked groups that changed reach shown,
 * every group of rows y0 to end with all; how many did, a half each */
static void convert(int y0, int end, bool all, uint32 *counts)
{
    int y, g;

    counts[0] = counts[1] = 0;
    for (y = 0; y < 200; y++) {
        const int h = split && y >= QUANT_SPLIT;
        const bool every = all && y >= y0 && y < end;

        for (g = 0; g < 20; g++) {
            const byte *s = _screenSurface.pixels + y * 320 + g * 16;
            byte *d = shown + y * 320 + g * 16;
            bool differs = memcmp(s, d, 16) != 0;

            if (!(marked[y] & (1u << g)) && !every) {
                if (differs && host.check_marks && unmarked_reports < 20) {
                    unmarked_reports++;
                    fprintf(stderr, "UNMARKED at %ums: group %d,%d (x %d-%d)\n",
                            now, g, y, g * 16, g * 16 + 15);
                }
                continue;
            }
            if (differs || every) {
                int i;

                memcpy(d, s, 16);
                counts[h]++;
                for (i = 0; i < 16; i++) {
                    quant[h].fresh[s[i]] = 1;
                }
            }
        }
        marked[y] = 0;
    }
}

/* the two lines above the panel all black, as quant_gap has them: the
 * split, where the pointer is shown, as sys_atari.c decides it */
static void set_split(bool on)
{
    if (on) {
        quant_rows(&quant[0], 0, QUANT_SPLIT);
        quant_rows(&quant[1], QUANT_SPLIT, 200 - QUANT_SPLIT);
    } else {
        quant_rows(&quant[0], 0, 200);
    }
    split = on;
    if (host.trace_palette) {
        printf("; ST split %s at %ums\n", on ? "on" : "off", now);
    }
}

void sys_present(void)
{
    uint32 groups[2], again[2];
    int h, y0 = 200, end = 0;
    bool gap;

    sys_frames++;
    if (_screenSurface.pixels == NULL) {
        return;
    }
    gap = (marked[QUANT_SPLIT - 1] | marked[QUANT_SPLIT]) != 0;
    convert(0, 0, false, groups);
    if (host.st && (split ? gap && !quant_gap(_screenSurface.pixels)
                          : cur_show && quant_gap(_screenSurface.pixels))) {
        set_split(!split);
    }
    for (h = 0; host.st && h < (split ? 2 : 1); h++) {
        Quant *const q = &quant[h];
        int r = quant_update(q, logical, target_set ? target : NULL,
                             colours_changed, groups[h], _screenSurface.pixels);

        if (host.trace_palette && r != QUANT_SAME) {
            extern uint32 follow_all, follow_bad;
            static byte prev_map[2][256];
            uint32 moved = 0, regroup = 0;
            int i, y, g;

            if (r == QUANT_REMAP) {
                /* the colours whose slot changed, and the groups shown
                 * with one: what a remap has to convert again */
                byte chg[256];

                for (i = 0; i < 256; i++) {
                    chg[i] = prev_map[h][i] != q->map[i];
                    moved += chg[i];
                }
                for (y = q->y0; y < q->y0 + (q->rows ? q->rows : 200); y++) {
                    for (g = 0; g < 20; g++) {
                        for (i = 0; i < 16; i++) {
                            if (chg[shown[y * 320 + g * 16 + i]]) {
                                regroup++;
                                break;
                            }
                        }
                    }
                }
                memcpy(prev_map[h], q->map, sizeof(prev_map[h]));
            }
            printf("; ST %s %d at %ums: %u groups, %d slots, %s (far %u of %u), "
                   "%u colours moved, %u groups to convert\n",
                   r == QUANT_REMAP ? "remap" : "registers", h, now, groups[h],
                   q->used, quant_why, follow_bad, follow_all, moved, regroup);
        }
        if (r == QUANT_REMAP) {
            y0 = q->y0 < y0 ? q->y0 : y0;
            end = q->y0 + (q->rows ? q->rows : 200);
        }
    }
    /* both halves chosen, then their rows converted, as sys_atari.c
     * does it */
    if (end != 0) {
        convert(y0, end, true, again);
        /* the screen as it was, in new colours: nothing drawn */
        memset(quant[0].fresh, 0, sizeof(quant[0].fresh));
        memset(quant[1].fresh, 0, sizeof(quant[1].fresh));
    }
    colours_changed = false;
    target_set = false;
    if (host.dump_every != 0 && now >= next_dump) {
        char name[32];

        snprintf(name, sizeof(name), "f%07u", now);
        host_dump(name);
        while (next_dump <= now) {
            next_dump += host.dump_every;
        }
    }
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
    if (host.trace_palette) {
        printf("; palette %u+%u at %ums\n", first, num, now);
    }
}

void sys_set_cursor(const byte *pixels, uint w, uint h, int hotx, int hoty, byte key)
{
    if (w > 32) {
        w = 32;
    }
    if (h > 32) {
        h = 32;
    }
    memcpy(cursor, pixels, w * h);
    cur_w = (int)w;
    cur_h = (int)h;
    cur_hx = hotx;
    cur_hy = hoty;
    cur_key = key;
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
}

void sys_show_cursor(bool show)
{
    cur_show = show;
}

void sys_warp_mouse(int x, int y)
{
    mouse_x = x;
    mouse_y = y;
}

/* --- events: a script ----------------------------------------------------
 *
 * One event a line: a time in milliseconds, a verb and its arguments,
 * # for comments. The verbs:
 *   move X Y       the mouse to X, Y
 *   click X Y      the mouse there, the left button down, and up 50ms on
 *   rclick X Y     the same with the right
 *   key CODE [CH]  a key down and up: CODE agos.h's KEYCODE_ number,
 *                  CH its character (a letter or a number)
 *   dump NAME      the screen to NAME.ppm
 *   quit           the end of the run
 */

typedef struct Ev {
    uint32 at;
    SysEvent e;
    char dump[32];
} Ev;

static Ev *evs;
static int nev, next_ev;

static void add(uint32 at, int type, int x, int y, int code, int ch, const char *dump)
{
    Ev *v;

    evs = (Ev *)realloc(evs, sizeof(Ev) * (size_t)(nev + 1));
    v = &evs[nev++];
    memset(v, 0, sizeof(*v));
    v->at = at;
    v->e.type = type;
    v->e.x = (int16)x;
    v->e.y = (int16)y;
    v->e.kbd.keycode = code;
    v->e.kbd.ascii = (uint16)ch;
    if (dump != NULL) {
        snprintf(v->dump, sizeof(v->dump), "%s", dump);
    }
}

static int by_time(const void *a, const void *b)
{
    const Ev *x = (const Ev *)a, *y = (const Ev *)b;

    return x->at < y->at ? -1 : x->at > y->at ? 1 : 0;
}

void host_load_events(const char *path)
{
    char line[256];
    FILE *f = fopen(path, "r");
    int n = 0;

    if (f == NULL) {
        fprintf(stderr, "no events file %s\n", path);
        exit(2);
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        unsigned at;
        char verb[32], arg[64];
        int x = 0, y = 0;

        n++;
        if (line[0] == '#' || sscanf(line, "%u %31s", &at, verb) != 2) {
            continue;
        }
        if (strcmp(verb, "move") == 0 && sscanf(line, "%*u %*s %d %d", &x, &y) == 2) {
            add(at, SYS_EV_MOUSEMOVE, x, y, 0, 0, NULL);
        } else if (strcmp(verb, "click") == 0 && sscanf(line, "%*u %*s %d %d", &x, &y) == 2) {
            add(at, SYS_EV_MOUSEMOVE, x, y, 0, 0, NULL);
            add(at, SYS_EV_LBUTTONDOWN, x, y, 0, 0, NULL);
            add(at + 50, SYS_EV_LBUTTONUP, x, y, 0, 0, NULL);
        } else if (strcmp(verb, "rclick") == 0 && sscanf(line, "%*u %*s %d %d", &x, &y) == 2) {
            add(at, SYS_EV_MOUSEMOVE, x, y, 0, 0, NULL);
            add(at, SYS_EV_RBUTTONDOWN, x, y, 0, 0, NULL);
            add(at + 50, SYS_EV_RBUTTONUP, x, y, 0, 0, NULL);
        } else if (strcmp(verb, "key") == 0 && sscanf(line, "%*u %*s %d %63s", &x, arg) >= 1) {
            /* a key's character, as ScummVM gives it: Backspace, Tab,
             * Return and Esc have theirs */
            int ch = (x >= 32 && x < 127) || x == 8 || x == 9 || x == 13 || x == 27 ? x : 0;

            if (sscanf(line, "%*u %*s %*d %63s", arg) == 1) {
                ch = (unsigned char)arg[0];
            }
            add(at, SYS_EV_KEYDOWN, -1, -1, x, ch, NULL);
            add(at + 50, SYS_EV_KEYUP, -1, -1, x, ch, NULL);
        } else if ((strcmp(verb, "altkey") == 0 || strcmp(verb, "ctrlkey") == 0)
                   && sscanf(line, "%*u %*s %d", &x) == 1) {
            /* a key with Alt or Ctrl held: the quick saves and loads */
            int flags = verb[0] == 'a' ? KBD_ALT : KBD_CTRL;

            add(at, SYS_EV_KEYDOWN, -1, -1, x, 0, NULL);
            evs[nev - 1].e.kbd.flags = (uint16)flags;
            add(at + 50, SYS_EV_KEYUP, -1, -1, x, 0, NULL);
            evs[nev - 1].e.kbd.flags = (uint16)flags;
        } else if (strcmp(verb, "dump") == 0 && sscanf(line, "%*u %*s %63s", arg) == 1) {
            add(at, SYS_EV_NONE, -1, -1, 0, 0, arg);
        } else if (strcmp(verb, "quit") == 0) {
            add(at, SYS_EV_QUIT, -1, -1, 0, 0, NULL);
        } else {
            fprintf(stderr, "%s:%d: not understood\n", path, n);
            exit(2);
        }
    }
    fclose(f);
    qsort(evs, (size_t)nev, sizeof(Ev), by_time);
}

bool sys_poll_event(SysEvent *e)
{
    if (host.stop_at != 0 && now >= host.stop_at) {
        memset(e, 0, sizeof(*e));
        e->type = SYS_EV_QUIT;
        e->x = (int16)mouse_x;
        e->y = (int16)mouse_y;
        return true;
    }
    while (next_ev < nev && evs[next_ev].at <= now) {
        Ev *v = &evs[next_ev++];

        if (v->dump[0] != '\0') {
            host_dump(v->dump);
            continue;
        }
        *e = v->e;
        if (e->x >= 0) {
            mouse_x = e->x;
            mouse_y = e->y;
        }
        e->x = (int16)mouse_x;
        e->y = (int16)mouse_y;
        if (host.trace_events) {
            printf("; event %d at %ums (%d,%d) key %d\n", e->type, now,
                   mouse_x, mouse_y, e->kbd.keycode);
        }
        return true;
    }
    return false;
}

/* --- sound: none here, unless asked to pretend ------------------------- */

static uint32 speech_until;

bool sys_has_samples(void)
{
    return host.samples;
}

bool sys_has_speech(void)
{
    return host.samples;
}

void sys_sound_pause(bool pause)
{
}

void sys_sound_fill(void)
{
}

void sys_music_play(uint track, bool loop)
{
    if (host.trace_sound) {
        printf("; music %u%s at %ums\n", track, loop ? " looped" : "", now);
    }
}

bool sys_music_midi(void)
{
    return false;
}

void sys_music_play_gmf(uint track, const uint8 *data, uint32 size)
{
}

void sys_music_stop(void)
{
}

void sys_music_pause(bool pause)
{
}

void sys_music_volume(uint volume)
{
}

void sys_effect_play(uint id)
{
    if (host.trace_sound) {
        printf("; effect %u at %ums\n", id, now);
    }
}

void sys_effect_stop(void)
{
}

bool sys_effect_active(void)
{
    return false;
}

/* speech is timed by its length, heard or not */
void sys_speech_play(uint file, uint32 offset, uint32 length, bool heard)
{
    if (host.trace_sound) {
        printf("; speech %u:%u, %ums%s, at %ums\n", file, offset,
               length * 1000 / 12517, heard ? "" : " (not heard)", now);
    }
    speech_until = now + length * 1000 / 12517;
}

void sys_speech_stop(void)
{
    speech_until = now;
}

bool sys_speech_active(void)
{
    return now < speech_until;
}
