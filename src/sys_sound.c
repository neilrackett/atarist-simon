/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * sys_sound.c: the machine's sound, through STDL (sys.h).
 *
 * Music, on every machine: the track's YM2149 stream, MUSnn.STM in the
 * DATA folder (tools/gmf.py), loaded whole and played by STDL's replay
 * from the VBL. The Amiga's version, on a machine with DMA sound, plays
 * its own ProTracker modules instead, MUSnn.MOD, on STDL's four voices
 * (STDL_Module), which the DMA has to itself there: that version has no
 * effects or speech. The voices are paused while no tune plays.
 *
 * Speech and effects, where the machine has DMA sound (an STE, a Mega
 * STE, a TT or a Falcon): the DMA loops an 8K ring in ST-RAM at
 * 12,517Hz (STDL_PlaySampleLoop), and a VBL callback (STDL_AddVBL)
 * clears what it played since the last VBL and mixes up to LEAD samples
 * ahead of it, after STDL's examples/mixahead.c. Mixed in the VBL, the
 * sound goes on at the same pace however long a frame takes, and a
 * sound started now is heard within LEAD samples.
 *
 * Two channels, each a clip read from its file into a buffer of its
 * own by the main loop (sys_sound_service, sys_sound_fill), which the
 * VBL mixes from: the speech, from SPEECHn.DAT, and one effect at a
 * time, from EFFECTS.DAT. The VBL never reads a disk, and a load that
 * blocks the main loop for less than a buffer's 1.3 seconds does not
 * break the sound up, as the buffers are topped up before it. Both
 * channels sum, clamped: the speech peaks at 103 of 128 and the effects
 * are seldom loud, so a sum keeps each at its own level and clips
 * almost never, where halving both would make the speech quieter.
 *
 * The VBL and the main loop share each channel as one writer and one
 * reader: the main loop writes the bytes and then moves `head`, the VBL
 * mixes them and then moves `tail`, both words, which a 68000 writes at
 * once. `on` says the VBL may mix the channel: the main loop sets it
 * once the channel is ready, and either clears it. The VBL never runs
 * in the middle of the main loop's own statements, only between them,
 * so a channel the main loop has turned off is the main loop's alone.
 *
 * Where speech is not heard (no DMA sound, no SPEECHn.DAT, or turned
 * off), a line is timed by its length, as the game's scripts wait for
 * it to end.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mint/osbind.h>
#include <stdl/stdl.h>

#include "agos.h"
#include "config.h"
#include "sys.h"
#include "sys_sound.h"
#include "stream.h"

#define RATE    12517
#define MOD_RATE 6258           /* the modules' voices, at the DMA's
                                 * lowest rate, to spare an STE's CPU;
                                 * a Falcon, which has no 6258, plays
                                 * them at 12517 */
#define RING    8192            /* the DMA's loop, in ST-RAM: 0.65s */
#define LEAD    1536            /* mixed ahead of the DMA: 123ms */
#define RESTART 64              /* after a late VBL, mixing begins this
                                 * far ahead of the DMA */
#define BUF     16384           /* a channel's clip, read ahead: 1.3s */
#define READ_MIN 4096           /* the least the main loop reads at once,
                                 * but for a clip's end */
#define FILL_MIN 512            /* the same before a load */

/* the compiler keeps the stores before it before the stores after it:
 * a channel's bytes before its head, its state before its `on` */
#define BARRIER() __asm__ __volatile__("" ::: "memory")

typedef struct {
    int8 *buf;                  /* BUF bytes, a power of two */
    volatile uint16 head;       /* bytes read in, mod 65536: the main loop's */
    volatile uint16 tail;       /* bytes mixed, mod 65536: the VBL's */
    volatile uint8 on;          /* the VBL mixes it */
    volatile uint8 eof;         /* all of the clip is in the buffer */
    uint32 unread;              /* the clip's bytes still in the file */
    long fd;                    /* its file */
} Chan;

static bool samples;            /* the ring plays */
static bool speech_files;       /* SPEECH0.DAT is there */
static int8 *ring;
static Chan speech, effect;
static volatile uint8 paused;
static uint16 fill, last_play;  /* the VBL's */

/* the profile's counts, the VBL's: samples mixed of each channel, VBLs
 * that found the DMA past what was mixed, and samples a channel had not
 * yet read when they were due */
static volatile uint32 n_speech, n_effect, n_late, n_starved;

static long effects_fd = -1;
static uint32 *effects;         /* each entry's offset and length */
static uint16 effects_count;
static long speech_fd = -1;
static int speech_file = -1;    /* the n of the SPEECHn.DAT open */

static STDL_Music *music;
static STDL_Module *module;     /* the Amiga's tune, on the voices */

/* --- the VBL: the mix ------------------------------------------------- */

/* d[i] + s[i], clamped, n of them (1 or more). A byte's add sets the
 * overflow flag where the sum is out of range, which only a sum of two
 * of one sign can be, so its sign is the source's: 38 cycles a sample
 * where none overflows, against gcc's 70 or so for the C */
static void add_clamped(int8 *d, const int8 *s, uint16 n)
{
#ifdef __m68k__
    __asm__ __volatile__(
        "   subq.w  #1,%2\n"
        "1: move.b  (%1)+,%%d0\n"
        "   add.b   %%d0,(%0)+\n"
        "   bvs.s   3f\n"
        "2: dbra    %2,1b\n"
        "   bra.s   4f\n"
        "3: move.b  #127,-1(%0)\n"
        "   tst.b   %%d0\n"
        "   bpl.s   2b\n"
        "   move.b  #-128,-1(%0)\n"
        "   bra.s   2b\n"
        "4:\n"
        : "+a"(d), "+a"(s), "+d"(n)
        :
        : "d0", "cc", "memory");
#else
    do {
        int v = *d + *s++;

        *d++ = (int8)(v > 127 ? 127 : v < -128 ? -128 : v);
    } while (--n);
#endif
}

/* up to n of the channel's bytes into the ring at d, copied where the
 * ring is silent (first) and added where it is not; how many */
static uint16 mix_chan(Chan *c, int8 *d, uint16 n, bool first)
{
    uint16 avail = c->head - c->tail, m, done = 0;

    if (n > avail) {
        if (!c->eof) {
            n_starved += n - avail;
        }
        n = avail;
    }
    while (done < n) {
        uint16 at = (uint16)(c->tail & (BUF - 1));

        m = n - done;
        if (m > BUF - at) {
            m = BUF - at;
        }
        if (first) {
            memcpy(d + done, c->buf + at, m);
        } else {
            add_clamped(d + done, c->buf + at, m);
        }
        done += m;
        c->tail += m;
    }
    if (c->eof && c->head == c->tail) {
        c->on = 0;
    }
    return done;
}

/* n samples at the ring's pos, which the DMA has played since they
 * were last mixed, and so are silent */
static void mix_run(uint16 pos, uint16 n)
{
    int8 *d = ring + pos;
    bool first = true;

    if (paused) {
        return;
    }
    if (speech.on) {
        uint16 m = mix_chan(&speech, d, n, true);

        n_speech += m;
        first = m == 0;
    }
    if (effect.on) {
        n_effect += mix_chan(&effect, d, n, first);
    }
}

static void mix_vbl(void)
{
    int32 at = STDL_SamplePosition();
    uint16 play, played, mixed, ahead;

    if (at < 0) {
        return;
    }
    play = (uint16)at;
    played = (play - last_play) & (RING - 1);
    if (played) {
        uint16 first = RING - last_play < played ? RING - last_play : played;

        memset(ring + last_play, 0, first);
        if (played > first) {
            memset(ring, 0, played - first);
        }
    }
    mixed = (fill - last_play) & (RING - 1);
    if (played > mixed) {
        /* the DMA passed what was mixed: begin again just ahead of it */
        fill = (play + RESTART) & (RING - 1);
        n_late++;
    }
    ahead = (fill - play) & (RING - 1);
    while (ahead < LEAD) {
        uint16 n = LEAD - ahead;

        if (n > RING - fill) {
            n = RING - fill;
        }
        mix_run(fill, n);
        fill = (fill + n) & (RING - 1);
        ahead += n;
    }
    last_play = play;
}

/* --- the main loop: reading the clips ----------------------------------- */

static long open_data(const char *name)
{
    char path[64];

    snprintf(path, sizeof(path), "%s%s", data_dir, name);
    return Fopen(path, 0);
}

/* the clip's next bytes into the buffer, if it has room for at least
 * least of them, or for the rest of the clip */
static void chan_read(Chan *c, uint16 least)
{
    uint16 room, at, n, first;
    long got = 0;

    if (c->unread == 0) {
        return;
    }
    room = BUF - (uint16)(c->head - c->tail);
    if (room < least && room < c->unread) {
        return;
    }
    n = c->unread < room ? (uint16)c->unread : room;
    at = (uint16)(c->head & (BUF - 1));
    first = n < BUF - at ? n : BUF - at;
    got = Fread((short)c->fd, first, c->buf + at);
    if (got == first && n > first) {
        long more = Fread((short)c->fd, n - first, c->buf);

        got = more < 0 ? more : got + more;
    }
    if (got < 0) {
        got = 0;
    }
    BARRIER();
    c->head += (uint16)got;
    c->unread -= (uint32)got;
    if (got < n) {
        /* a short read: the clip ends there */
        c->unread = 0;
    }
    if (c->unread == 0) {
        BARRIER();
        c->eof = 1;
    }
}

/* the channel stopped, then started on LENGTH bytes at OFFSET in FD */
static void chan_start(Chan *c, long fd, uint32 offset, uint32 length)
{
    c->on = 0;
    BARRIER();
    c->head = c->tail = 0;
    c->eof = 0;
    c->unread = length;
    c->fd = fd;
    if (Fseek((long)offset, (short)fd, 0) != (long)offset) {
        return;
    }
    chan_read(c, 1);
    BARRIER();
    c->on = 1;
}

void sys_sound_service(void)
{
    if (!samples) {
        return;
    }
    if (speech.on) {
        chan_read(&speech, READ_MIN);
    }
    if (effect.on) {
        chan_read(&effect, READ_MIN);
    }
}

void sys_sound_fill(void)
{
    if (!samples) {
        return;
    }
    if (speech.on) {
        chan_read(&speech, FILL_MIN);
    }
    if (effect.on) {
        chan_read(&effect, FILL_MIN);
    }
}

/* --- start and end ------------------------------------------------------ */

/* memory the DMA can read: Mxalloc's ST-RAM, or where a TOS has no
 * Mxalloc (EINVFN), and so no alt-RAM, Malloc's; checked against the
 * top of ST-RAM all the same (PHYSTOP, read in supervisor mode, which
 * STDL runs the program in) */
static void *st_alloc(long bytes)
{
    long p = Mxalloc(bytes, 0);

    if (p == -32) {
        p = Malloc(bytes);
    }
    if (p <= 0) {
        return NULL;
    }
    if ((uint32)p + (uint32)bytes > *(volatile uint32 *)0x42EUL) {
        Mfree((void *)p);
        return NULL;
    }
    return (void *)p;
}

static bool effects_open(void)
{
    byte head[2];
    byte *table;
    uint16 i;

    effects_fd = open_data("EFFECTS.DAT");
    if (effects_fd < 0) {
        return false;
    }
    if (Fread((short)effects_fd, 2, head) != 2) {
        return false;
    }
    effects_count = read_be16(head);
    table = (byte *)malloc((size_t)effects_count * 8);
    effects = (uint32 *)malloc((size_t)effects_count * 8);
    if (table == NULL || effects == NULL
        || Fread((short)effects_fd, (long)effects_count * 8, table) != (long)effects_count * 8) {
        free(table);
        return false;
    }
    for (i = 0; i < effects_count; i++) {
        effects[2 * i] = read_be32(table + 8 * i);
        effects[2 * i + 1] = read_be32(table + 8 * i + 4);
    }
    free(table);
    return true;
}

/* the Amiga's version, which has no effects or speech: its modules
 * where they were converted and SIMON.CFG does not ask for the
 * YM2149's, on the voices, paused until a tune */
static void modules_open(void)
{
    long fd = config.modules != 0 ? open_data("MUS00.MOD") : -1;

    if (fd < 0) {
        sys_log("SIMON: music on the YM2149");
        return;
    }
    Fclose((short)fd);
    if (STDL_OpenVoices(MOD_RATE) < 0) {
        warning("No DMA sound for the modules: %s", STDL_GetError());
        return;
    }
    STDL_PauseVoices();
    sys_log("SIMON: the Amiga's modules on the DMA at %dHz", MOD_RATE);
}

void sys_sound_init(void)
{
    long fd;
    bool have_effects;

    if (!STDL_GetMachineInfo()->has_dma_sound) {
        sys_log("SIMON: music on the YM2149; no DMA sound: no effects, speech timed");
        return;
    }
    if (getPlatform() == kPlatformAmiga) {
        modules_open();
        return;
    }
    /* the files first: with neither, no ring and no mixer in the VBL */
    have_effects = effects_open();
    if (!have_effects) {
        effects_count = 0;
    }
    fd = open_data("SPEECH0.DAT");
    if (!have_effects && fd < 0) {
        sys_log("SIMON: music on the YM2149; no EFFECTS.DAT or SPEECH0.DAT: speech timed");
        return;
    }
    if (!have_effects) {
        warning("No EFFECTS.DAT: no sound effects");
    }
    if (fd >= 0) {
        speech_fd = fd;
        speech_file = 0;
        speech_files = true;
    }
    ring = (int8 *)st_alloc(RING);
    speech.buf = (int8 *)malloc(BUF);
    effect.buf = (int8 *)malloc(BUF);
    if (ring == NULL || speech.buf == NULL || effect.buf == NULL) {
        warning("No memory for the sound: music alone, speech timed");
        return;
    }
    memset(ring, 0, RING);
    if (STDL_PlaySampleLoop(ring, RING, RATE) < 0 || STDL_AddVBL(mix_vbl) < 0) {
        warning("No DMA sound: %s", STDL_GetError());
        STDL_StopSample();
        return;
    }
    samples = true;
    sys_log("SIMON: music on the YM2149; effects and speech on the DMA at %dHz: "
            "%u effects, %s", RATE, (uint)effects_count,
            speech_files ? "speech heard" : "no SPEECH0.DAT, speech timed");
}

void sys_sound_quit(void)
{
    sys_music_stop();
    STDL_CloseVoices();             /* the modules', where they were open */
    if (samples) {
        STDL_RemoveVBL(mix_vbl);
        STDL_StopSample();
        samples = false;
    }
    if (speech_fd >= 0) {
        Fclose((short)speech_fd);
        speech_fd = -1;
    }
    if (effects_fd >= 0) {
        Fclose((short)effects_fd);
        effects_fd = -1;
    }
}

bool sys_has_samples(void)
{
    return samples;
}

void sys_sound_profile(void)
{
    uint32 s, e, l, v;
    uint16 sr;

    if (!samples) {
        return;
    }
    /* the VBL held off while the counts are taken: a long is two words
     * to a 68000. The program runs in supervisor mode under STDL. */
    __asm__ __volatile__("move.w %%sr,%0\n\tori.w #0x0700,%%sr" : "=d"(sr) : : "memory");
    s = n_speech;
    e = n_effect;
    l = n_late;
    v = n_starved;
    n_speech = n_effect = n_late = n_starved = 0;
    __asm__ __volatile__("move.w %0,%%sr" : : "d"(sr) : "memory");
    sys_log("SIMON:sound: %lu samples of speech, %lu of effects, %lu late, %lu starved",
            (unsigned long)s, (unsigned long)e, (unsigned long)l, (unsigned long)v);
}

bool sys_has_speech(void)
{
    return samples && speech_files;
}

/* --- music -------------------------------------------------------------- */

void sys_music_play(uint track, bool loop)
{
    static bool warned;
    char path[64];

    sys_music_stop();
    sys_sound_fill();
    if (STDL_VoicesOpen()) {
        snprintf(path, sizeof(path), "%sMUS%02u.MOD", data_dir, track);
        module = STDL_LoadModule(path);
        if (module != NULL) {
            /* unconditionally, as STDL says: a pause asked for and not
             * yet taken is cancelled */
            STDL_ResumeVoices();
            STDL_PlayModule(module, loop ? -1 : 1);
            if (config.profile) {
                sys_log("SIMON:music %u%s, a module", track, loop ? ", looped" : "");
            }
            return;
        }
        /* none: its YM2149 stream, below */
    }
    snprintf(path, sizeof(path), "%sMUS%02u.STM", data_dir, track);
    music = STDL_LoadMusic(path);
    if (music == NULL) {
        if (!warned) {
            warned = true;
            warning("No %s: no music (tools/convert.py makes it)", path);
        }
        return;
    }
    STDL_PlayMusic(music, loop ? -1 : 1);
    if (config.profile) {
        sys_log("SIMON:music %u%s, %d frames", track, loop ? ", looped" : "",
                STDL_MusicLength(music));
    }
}

void sys_music_stop(void)
{
    if (module != NULL) {
        STDL_FreeModule(module);    /* halted first */
        module = NULL;
        STDL_PauseVoices();
    }
    if (music != NULL) {
        STDL_HaltMusic();
        STDL_FreeMusic(music);
        music = NULL;
    }
}

/* STDL's volumes are 0-128 and outlive a track. The music's scales the
 * YM2149's volume registers, whose steps are already a few decibels
 * each, so AGOS's default, 192, is the music as converted (volume *
 * 2/3, as * 171 >> 8), and each 16 of AGOS's below it a little over a
 * step. A module's, the same: 128 is its four channels at their full
 * range together */
void sys_music_volume(uint volume)
{
    uint v = STDL_MulU16((uint16)(volume > 192 ? 192 : volume), 171) >> 8;

    STDL_VolumeMusic((int)v);       /* 128 at most: 192 * 171 >> 8 */
    STDL_VolumeModule((int)v);
}

void sys_music_pause(bool pause)
{
    if (module != NULL) {
        if (pause) {
            STDL_PauseModule();
            STDL_PauseVoices();
        } else {
            STDL_ResumeVoices();
            STDL_ResumeModule();
        }
        return;
    }
    if (music == NULL) {
        return;
    }
    if (pause) {
        STDL_PauseMusic();
    } else {
        STDL_ResumeMusic();
    }
}

/* --- effects ------------------------------------------------------------ */

void sys_effect_play(uint id)
{
    if (!samples || id >= effects_count || effects[2 * id + 1] == 0) {
        return;
    }
    chan_start(&effect, effects_fd, effects[2 * id], effects[2 * id + 1]);
}

void sys_effect_stop(void)
{
    effect.on = 0;
}

bool sys_effect_active(void)
{
    return effect.on != 0;
}

/* --- speech --------------------------------------------------------------- */

/* speech not heard: timed by its length */
static bool timed_on;
static uint32 timed_end, timed_left;

void sys_speech_play(uint file, uint32 offset, uint32 length, bool heard)
{
    uint32 n = length >> 4;

    sys_speech_stop();
    if (heard && sys_has_speech()) {
        if (speech_file != (int)file) {
            char name[16];

            if (speech_fd >= 0) {
                Fclose((short)speech_fd);
            }
            snprintf(name, sizeof(name), "SPEECH%u.DAT", file);
            speech_fd = open_data(name);
            speech_file = speech_fd >= 0 ? (int)file : -1;
        }
        if (speech_fd >= 0) {
            chan_start(&speech, speech_fd, offset, length);
            if (speech.on) {
                return;
            }
        }
    }
    /* ms = length * 1000 / 12517, as length / 16 * 5235 / 4096, in 16
     * bits: a clip is at most 42 seconds, 33K sixteens */
    if (n > 0xFFFF) {
        n = 0xFFFF;
    }
    timed_left = STDL_MulU16((uint16)n, 5235) >> 12;
    timed_end = sys_millis() + timed_left;
    timed_on = true;
}

void sys_speech_stop(void)
{
    speech.on = 0;
    timed_on = false;
}

bool sys_speech_active(void)
{
    if (speech.on) {
        return true;
    }
    if (timed_on && !paused && (int32)(sys_millis() - timed_end) >= 0) {
        timed_on = false;
    }
    return timed_on;
}

/* AGOS's _mixer->pauseAll: the speech and the effect held where they
 * are, a timed line's time with them */
void sys_sound_pause(bool pause)
{
    if (pause == (paused != 0)) {
        return;
    }
    if (pause) {
        if (timed_on) {
            int32 left = (int32)(timed_end - sys_millis());

            timed_left = left > 0 ? (uint32)left : 0;
        }
        paused = 1;
    } else {
        timed_end = sys_millis() + timed_left;
        paused = 0;
    }
}
