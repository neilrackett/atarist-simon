/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos) and its MIDI parser
 * (audio/midiparser.cpp), Copyright (C) the ScummVM Team,
 * GPL-3.0-or-later
 */

/*
 * gmf.c: a GMF track, Simon 1's DOS music, played as MIDI events while
 * the game runs, for an output that takes MIDI: the OPL's driver
 * (adlib_drv.c) or the MIDI port. Read as AGOS's MidiParser_GMF reads it,
 * as tools/gmf.py does: a 7-byte header ("GMF", a version, a tempo of
 * 2-8 and a loop byte), then one track of SMF events with no
 * end-of-track event, its size from the original program's list
 * (SIMON1_GMF_SIZE) and zero bytes at its end. Its pitch bends have no
 * data bytes, and are skipped. The DOS tempos, as AGOS has them.
 *
 * Time is the caller's, in microseconds, so an event's time is exact
 * whatever the caller's rate: a tick is the tempo / 192, kept as whole
 * microseconds and 256ths, through the 68000's own 16-bit multiplies
 * and divides (stdl_math.h).
 */

#include <string.h>
#include <stdl/stdl_math.h>

#include "gmf.h"

#define HEADER  7
#define PPQN    192
#define SYSEX_MAX 64            /* a longer SysEx is skipped */

/* n / d, 32 bits by 16, as two divides of the 68000's */
static uint32 divu32(uint32 n, uint16 d)
{
    uint16 qh = STDL_DivU16(n >> 16, d);
    uint32 r = (n >> 16) - STDL_MulU16(qh, d);
    uint16 ql = STDL_DivU16((r << 16) | (n & 0xFFFF), d);

    return ((uint32)qh << 16) | ql;
}

/* a quarter note's microseconds for a header's tempo: midiparser_gmf.cpp's
 * DOS tempos, measured from the DOS version in DOSBox, 330,000 + (t - 2)
 * * 105,000 below 6 and 750,000 + (t - 6) * 125,000 from it */
static const uint32 tempo_table[16] = {
     120000,  225000,  330000,  435000,
     540000,  645000,  750000,  875000,
    1000000, 1125000, 1250000, 1375000,
    1500000, 1625000, 1750000, 1875000,
};

static uint32 tempo_us(uint8 t)
{
    return tempo_table[t > 15 ? 15 : t];
}

static void set_tempo(Gmf *g, uint32 us)
{
    uint32 q;

    if (us > 0xBFFFFF) {
        us = 0xBFFFFF;          /* a tick's whole microseconds in 16 bits */
    }
    q = divu32(us, PPQN);
    g->tick_us = (uint16)q;
    g->tick_frac = (uint8)STDL_DivU16(STDL_MulU16((uint16)(us - STDL_MulU16((uint16)q, PPQN)),
                                                  256), PPQN);
}

/* a variable-length number at pos; false where it runs past the end */
static bool read_vlq(Gmf *g, uint32 *v)
{
    uint32 n = 0;
    uint8 b;

    do {
        if (g->pos >= g->size) {
            return false;
        }
        b = g->data[g->pos++];
        n = (n << 7) | (b & 0x7F);
    } while (b & 0x80);
    *v = n;
    return true;
}

static bool zeros_left(const Gmf *g)
{
    uint32 i;

    for (i = g->pos; i < g->size; i++) {
        if (g->data[i] != 0) {
            return false;
        }
    }
    return true;
}

/* the next delta, its time added to next. The data ends within 5 bytes
 * of its size, with nothing but zeros left (MidiParser_GMF): there
 * `running` is set to 0xFF, the end, at that time */
static void step(Gmf *g)
{
    uint32 dt;

    if (!read_vlq(g, &dt)) {
        g->running = 0xFF;
        return;
    }
    while (dt != 0) {
        uint16 c = dt > 0xFFFF ? 0xFFFF : (uint16)dt;
        uint32 acc = g->frac + STDL_MulU16(c, g->tick_frac);

        g->next += STDL_MulU16(c, g->tick_us) + (acc >> 8);
        g->frac = (uint8)acc;
        dt -= c;
    }
    if (g->pos + 5 > g->size && zeros_left(g)) {
        g->running = 0xFF;
    }
}

static void rewind(Gmf *g)
{
    g->pos = HEADER;
    g->running = 0;
    set_tempo(g, tempo_us(g->data[5]));
    step(g);
}

bool gmf_start(Gmf *g, const uint8 *data, uint32 size, uint32 now)
{
    memset(g, 0, sizeof(*g));
    if (size < HEADER + 1 || memcmp(data, "GMF", 3) != 0) {
        g->done = true;
        return false;
    }
    g->data = data;
    g->size = size;
    g->loop = data[6] == 1;
    g->next = now;
    rewind(g);
    return true;
}

/* the event at pos, handed to send; false at the end of the data */
static bool event(Gmf *g, GmfSend send)
{
    uint8 msg[SYSEX_MAX];
    uint8 b, status, kind;
    uint32 n;

    if (g->pos >= g->size) {
        return false;
    }
    b = g->data[g->pos];
    if (b >= 0x80) {
        g->pos++;
        if ((b & 0xF0) == 0xE0) {
            /* a pitch bend with no data: AGOS skips it, and leaves the
             * running status as it was */
            return true;
        }
        if (b < 0xF0) {
            g->running = b;
        }
        status = b;
    } else {
        if (g->running == 0) {
            return false;       /* data with no status */
        }
        status = g->running;
    }
    kind = status & 0xF0;
    if (status == 0xFF) {
        uint8 type;

        if (g->pos >= g->size) {
            return false;
        }
        type = g->data[g->pos++];
        if (!read_vlq(g, &n) || g->pos + n > g->size) {
            return false;
        }
        if (type == 0x51 && n == 3) {
            const uint8 *p = g->data + g->pos;

            set_tempo(g, ((uint32)p[0] << 16) | ((uint32)p[1] << 8) | p[2]);
        }
        g->pos += n;
        return type != 0x2F;
    }
    if (status == 0xF0 || status == 0xF7) {
        if (!read_vlq(g, &n) || g->pos + n > g->size) {
            return false;
        }
        if (status == 0xF0 && n + 1 <= SYSEX_MAX) {
            msg[0] = 0xF0;
            memcpy(msg + 1, g->data + g->pos, n);
            send(g->next, msg, (uint16)(n + 1));
        }
        g->pos += n;
        return true;
    }
    n = kind == 0xC0 || kind == 0xD0 ? 1 : 2;
    if (g->pos + n > g->size) {
        return false;
    }
    msg[0] = status;
    memcpy(msg + 1, g->data + g->pos, n);
    g->pos += n;
    send(g->next, msg, (uint16)(n + 1));
    return true;
}

bool gmf_run(Gmf *g, uint32 now, GmfSend send)
{
    uint8 loops = 0;

    while (!g->done && (int32)(now - g->next) >= 0) {
        if (g->running != 0xFF) {
            if (event(g, send)) {
                step(g);
            } else {
                g->running = 0xFF;      /* ends here, at its time */
            }
            continue;
        }
        /* a track with no length would loop for ever */
        if (!g->loop || ++loops > 2) {
            g->done = true;
            break;
        }
        {
            uint8 off[3] = { 0xB0, 123, 0 };

            for (off[0] = 0xB0; off[0] <= 0xBF; off[0]++) {
                send(g->next, off, 3);
            }
        }
        rewind(g);
    }
    return !g->done;
}
