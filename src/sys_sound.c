/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The MT-32 to General MIDI map and an MT-32's own instruments are
 * ScummVM's (audio/mididrv.cpp, audio/mt32gm.cpp), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * sys_sound.c: the machine's sound, through STDL (sys.h).
 *
 * Music, on every machine: the track's YM2149 stream, MUSnn.STM in the
 * DATA folder (tools/gmf.py), loaded whole and played by STDL's replay
 * from the VBL. The DOS versions' music can be MIDI instead, its GMF
 * track played as the game runs (gmf.c) from a VBL routine of its own
 * (music_vbl), timed by _hz_200:
 *
 *  - The OPL, where SIMON.CFG's music is auto, there is an SBLA cookie
 *    with an OPL (MD/SideBlaster) and the effects' ring is playing: the
 *    game's own AdLib driver (adlib_drv.c) with its instruments,
 *    MT_FM.IBK, writes the chip through STDL_OplWrite, with
 *    STDL_OplDelay between the events, so they keep their spacing. The
 *    chip's sound is read into the ring at 12,517Hz (STDL_OplOwnMix,
 *    STDL_OplRead) as its first channel, under the speech and effects.
 *  - The MIDI port, where music is midi (a General MIDI synth, the
 *    programs mapped from the MT-32's) or mt32 (an MT-32, as written),
 *    on any machine: written straight to the MIDI ACIA from the VBL,
 *    so its events land to the VBL.
 *
 * The VBL routine is the only one to write the chip or the port while a
 * track plays: the main line sets `busy` round anything it writes, and
 * the VBL leaves both alone meanwhile, its time kept for the next.
 *
 * The Amiga's version, on a machine with DMA sound, plays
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

#include "adlib_drv.h"
#include "agos.h"
#include "config.h"
#include "gmf.h"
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

/* the music's output: the YM2149's STM, the OPL or the MIDI port */
enum { OUT_YM, OUT_OPL, OUT_MIDI };
static uint8 music_out;
static Gmf gmf;
static volatile uint8 busy;     /* the main line is writing: the VBL waits */
static volatile uint8 seq_on;   /* a track plays */
static volatile uint8 seq_paused;
static uint32 seq_now;          /* the track's clock, in microseconds */
static uint32 opl_at;           /* how far its delays have taken the OPL */
static uint32 last_hz;          /* _hz_200 at the last VBL */
static uint16 music_vol = 255;  /* 0-255: AGOS's 0-192, as for the STM */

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

    if (music_out == OUT_OPL) {
        /* read whatever else is paused: the music waits for the reads */
        (void)STDL_OplRead(d, n);
        first = false;
    }
    if (paused) {
        return;
    }
    if (speech.on) {
        uint16 m = mix_chan(&speech, d, n, first);

        n_speech += m;
        first = first && m == 0;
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

/* --- the music as MIDI: the OPL or the MIDI port ------------------------- */

#define HZ200       (*(volatile uint32 *)0x4BAUL)
#define MIDI_CTRL   (*(volatile uint8 *)0xFFFFFC04UL)
#define MIDI_DATA   (*(volatile uint8 *)0xFFFFFC06UL)
#define MIDI_RING   1024        /* bytes waiting for the port */
#define MIDI_BURST  32          /* the most a VBL sends: 10ms */

/* audio/mididrv.cpp's _mt32ToGm, for a General MIDI synth */
static const uint8 mt32_to_gm[128] = {
    0, 1, 0, 2, 4, 4, 5, 3, 16, 17, 18, 16, 16, 19, 20, 21,
    6, 6, 6, 7, 7, 7, 8, 112, 62, 62, 63, 63, 38, 38, 39, 39,
    88, 95, 52, 98, 97, 99, 14, 54, 102, 96, 53, 102, 81, 100, 14, 80,
    48, 48, 49, 45, 41, 40, 42, 42, 43, 46, 45, 24, 25, 28, 27, 104,
    32, 32, 34, 33, 36, 37, 35, 35, 79, 73, 72, 72, 74, 75, 64, 65,
    66, 67, 71, 71, 68, 69, 70, 22, 56, 59, 57, 57, 60, 60, 58, 61,
    61, 11, 11, 98, 14, 9, 14, 13, 12, 107, 107, 77, 78, 78, 76, 76,
    47, 117, 127, 118, 118, 116, 115, 119, 115, 112, 55, 124, 123, 0, 14, 117,
};

/* audio/mt32gm.cpp: an MT-32's own instruments on channels 2-9, which
 * AGOS sets at a track's start */
static const uint8 mt32_programs[8] = { 0x44, 0x30, 0x5F, 0x4E, 0x29, 0x03, 0x6E, 0x7A };

static uint8 midi_ring[MIDI_RING];
static volatile uint16 midi_head, midi_tail;
static bool midi_gm;            /* the programs mapped for General MIDI */
static uint8 chan_vol[16];      /* each channel's volume, as the track set it */

static void midi_put(const uint8 *b, uint16 n)
{
    while (n-- > 0) {
        uint16 next = (uint16)((midi_head + 1) & (MIDI_RING - 1));

        if (next == midi_tail) {
            return;             /* full: dropped */
        }
        midi_ring[midi_head] = *b++;
        midi_head = next;
    }
}

/* what waits, to the port, as fast as it takes it, up to MIDI_BURST
 * bytes: from the VBL */
static void midi_drain(void)
{
    uint8 n;

    for (n = 0; n < MIDI_BURST && midi_tail != midi_head; n++) {
        uint16 spin = 0;

        while (!(MIDI_CTRL & 2)) {
            if (++spin == 0) {
                return;         /* the port takes nothing */
            }
        }
        MIDI_DATA = midi_ring[midi_tail];
        midi_tail = (uint16)((midi_tail + 1) & (MIDI_RING - 1));
    }
}

static void midi_cc(uint8 ch, uint8 c, uint8 v)
{
    uint8 b[3];

    b[0] = (uint8)(0xB0 | ch);
    b[1] = c;
    b[2] = v;
    midi_put(b, 3);
}

/* a channel's volume as the track set it, scaled by the music's, as
 * ScummVM's user volume scales it */
static void midi_volume(uint8 ch)
{
    midi_cc(ch, 7, (uint8)(STDL_MulU16(chan_vol[ch], music_vol) >> 8));
}

static void midi_event(uint32 at, const uint8 *msg, uint16 len)
{
    uint8 b[2];

    (void)at;
    switch (msg[0] & 0xF0) {
    case 0xC0:
        b[0] = msg[0];
        b[1] = midi_gm && (msg[0] & 0x0F) != 9 ? mt32_to_gm[msg[1] & 0x7F] : msg[1];
        midi_put(b, 2);
        return;
    case 0xB0:
        if (msg[1] == 7) {
            chan_vol[msg[0] & 0x0F] = msg[2];
            midi_volume(msg[0] & 0x0F);
            return;
        }
        break;
    case 0xF0:
        if (midi_gm) {
            return;             /* an MT-32's SysEx means nothing to it */
        }
        break;
    }
    midi_put(msg, len);
}

/* every note off, on every channel */
static void midi_notes_off(void)
{
    uint8 ch;

    for (ch = 0; ch < 16; ch++) {
        midi_cc(ch, 123, 0);
    }
}

/* a track's start, as AGOS sets the channels for an MT-32 or a General
 * MIDI synth: the MT-32's own programs on 2-9, volume 100, centred */
static void midi_defaults(void)
{
    uint8 ch, b[2];

    midi_notes_off();
    for (ch = 0; ch < 16; ch++) {
        if (ch >= 1 && ch <= 8) {
            b[0] = (uint8)(0xC0 | ch);
            b[1] = midi_gm ? mt32_to_gm[mt32_programs[ch - 1]] : mt32_programs[ch - 1];
            midi_put(b, 2);
        }
        chan_vol[ch] = 100;
        midi_volume(ch);
        midi_cc(ch, 10, 64);
    }
}

/* an event for the OPL, at its time: the delay since the last, then
 * its writes */
static void opl_event(uint32 at, const uint8 *msg, uint16 len)
{
    if ((int32)(at - opl_at) > 0) {
        STDL_OplDelay(at - opl_at);
        opl_at = at;
    }
    adl_send(msg, len);
}

/* the VBL: the port fed, and the track's events since the last VBL
 * played. The OPL's time goes on while the music is paused or between
 * tracks, as its clock is the program's */
static void music_vbl(void)
{
    uint32 hz, d, until;

    if (music_out == OUT_MIDI) {
        midi_drain();
    }
    if (busy) {
        return;
    }
    hz = HZ200;
    d = hz - last_hz;
    last_hz = hz;
    if (d > 40) {
        d = 40;                 /* no more than 200ms at once */
    }
    d = STDL_MulU16((uint16)d, 5000);
    if (!seq_on || seq_paused) {
        if (music_out == OUT_OPL) {
            STDL_OplDelay(d);
        }
        return;
    }
    until = seq_now + d;
    if (!gmf_run(&gmf, until, music_out == OUT_OPL ? opl_event : midi_event)) {
        seq_on = 0;
    }
    if (music_out == OUT_OPL && (int32)(until - opl_at) > 0) {
        STDL_OplDelay(until - opl_at);
    }
    seq_now = opl_at = until;
}

/* the OPL, for the DOS versions on a machine whose ring plays: an SBLA
 * cookie with an OPL, and the game's instruments */
static bool opl_open(void)
{
    uint8 *ibk;
    long fd, n;
    bool ok;

    fd = open_data("MT_FM.IBK");
    if (fd < 0) {
        return false;
    }
    ibk = (uint8 *)malloc(4096);
    n = ibk != NULL ? Fread((short)fd, 4096, ibk) : 0;
    Fclose((short)fd);
    STDL_OplOwnMix(RATE);
    STDL_OplReset();
    ok = n > 0 && STDL_OplIsFM() && adl_open(ibk, (uint32)n, STDL_OplWrite);
    free(ibk);
    return ok;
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

/* the DOS versions' music: the MIDI port where SIMON.CFG asks for it,
 * the OPL where it is to hand and the ring plays, the YM2149 otherwise */
static void music_init(void)
{
    if (config.music == MUSIC_MIDI || config.music == MUSIC_MT32) {
        static const uint8 gm_on[6] = { 0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7 };

        music_out = OUT_MIDI;
        midi_gm = config.music == MUSIC_MIDI;
        if (midi_gm) {
            midi_put(gm_on, sizeof(gm_on));
        }
    } else if (config.music == MUSIC_AUTO && samples && opl_open()) {
        music_out = OUT_OPL;
    }
    if (music_out != OUT_YM) {
        last_hz = HZ200;
        if (STDL_AddVBL(music_vbl) < 0) {
            warning("No VBL for the music: %s", STDL_GetError());
            music_out = OUT_YM;
        }
    }
    sys_log("SIMON: music %s", music_out == OUT_OPL ? "on MD/SideBlaster's OPL, in the DMA's mix"
            : music_out == OUT_YM ? "on the YM2149"
            : midi_gm ? "on the MIDI port, for a General MIDI synth"
            : "on the MIDI port, for an MT-32");
}

/* the speech and effects, on a machine with DMA sound */
static void samples_init(void)
{
    long fd;
    bool have_effects;

    if (!STDL_GetMachineInfo()->has_dma_sound) {
        sys_log("SIMON: no DMA sound: no effects, speech timed");
        return;
    }
    /* the files first: with neither, no ring and no mixer in the VBL */
    have_effects = effects_open();
    if (!have_effects) {
        effects_count = 0;
    }
    fd = open_data("SPEECH0.DAT");
    if (!have_effects && fd < 0) {
        sys_log("SIMON: no EFFECTS.DAT or SPEECH0.DAT: speech timed");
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
    sys_log("SIMON: effects and speech on the DMA at %dHz: %u effects, %s", RATE,
            (uint)effects_count, speech_files ? "speech heard" : "no SPEECH0.DAT, speech timed");
}

void sys_sound_init(void)
{
    if (getPlatform() == kPlatformAmiga) {
        if (STDL_GetMachineInfo()->has_dma_sound) {
            modules_open();
        } else {
            sys_log("SIMON: music on the YM2149; no DMA sound");
        }
        return;
    }
    samples_init();
    music_init();
}

void sys_sound_quit(void)
{
    sys_music_stop();
    if (music_out != OUT_YM) {
        uint32 t0 = sys_millis();

        busy = 1;
        /* the port's last notes off sent, for a quarter second at most */
        while (music_out == OUT_MIDI && midi_tail != midi_head
               && sys_millis() - t0 < 250) {
        }
        STDL_RemoveVBL(music_vbl);
        music_out = OUT_YM;
    }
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

bool sys_music_midi(void)
{
    return music_out != OUT_YM;
}

void sys_music_play_gmf(uint track, const uint8 *data, uint32 size)
{
    busy = 1;
    seq_on = 0;
    seq_paused = 0;
    if (music_out == OUT_OPL) {
        adl_defaults();
    } else {
        midi_defaults();
    }
    opl_at = seq_now;
    if (gmf_start(&gmf, data, size, seq_now)) {
        seq_on = 1;
    }
    busy = 0;
    if (config.profile) {
        sys_log("SIMON:music %u%s, %s", track, gmf.loop ? ", looped" : "",
                music_out == OUT_OPL ? "the OPL" : "the MIDI port");
    }
}

void sys_music_stop(void)
{
    if (music_out != OUT_YM) {
        busy = 1;
        seq_on = 0;
        if (music_out == OUT_OPL) {
            adl_stop();
        } else {
            midi_notes_off();
        }
        busy = 0;
        return;
    }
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

    /* as for the STM, AGOS's default, 192, is the music as written: the
     * driver's and the synth's full volume */
    music_vol = (uint16)(STDL_MulU16((uint16)(volume > 192 ? 192 : volume), 341) >> 8);
    if (music_out != OUT_YM) {
        uint8 ch;

        busy = 1;
        if (music_out == OUT_OPL) {
            adl_volume(music_vol);
        } else {
            for (ch = 0; ch < 16; ch++) {
                midi_volume(ch);
            }
        }
        busy = 0;
        return;
    }

    STDL_VolumeMusic((int)v);       /* 128 at most: 192 * 171 >> 8 */
    STDL_VolumeModule((int)v);
}

void sys_music_pause(bool pause)
{
    if (music_out != OUT_YM) {
        busy = 1;
        if (pause && !seq_paused) {
            if (music_out == OUT_OPL) {
                adl_stop();
            } else {
                midi_notes_off();
            }
        }
        seq_paused = pause;
        busy = 0;
        return;
    }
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
