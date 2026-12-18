/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos/drivers/simon1/adlib.cpp)
 * and its OPL MIDI driver (audio/adlib_ms.cpp), Copyright (C) the ScummVM
 * Team, GPL-3.0-or-later
 */

/*
 * adlib_drv.c: the DOS version's AdLib music, as ScummVM plays it
 * (MidiDriver_Simon1_AdLib over MidiDriver_ADLIB_Multisource): MIDI
 * events to OPL2 register writes, with the game's own instruments from
 * MT_FM.IBK and the drum map and pitches from its program. Only what
 * Simon 1's music uses is kept: one source, an OPL2, rhythm mode always
 * on (so six melodic channels and five drums), an instrument written at
 * every note, no pitch bend (Simon 1's driver ignores it), and no
 * panning (an OPL2 has none).
 *
 * The music was written for an MT-32, so a drum's note off is ignored,
 * as the game's own driver ignores it: the drum is keyed off just before
 * it is struck again. A note's volume is its instrument's carrier level
 * scaled by its velocity, as the game's driver does, then by the music's
 * volume, as ScummVM's user volume does; channel volume is not used.
 * Then it is BOOST steps louder than either, because MD/SideBlaster's mix
 * leaves room for all 18 of an OPL3's channels, and Simon's music uses
 * nine.
 *
 * Every register write goes through a shadow and is made only when the
 * value changes, but for a key off forced at a stop.
 */

#include <string.h>
#include <stdl/stdl_math.h>

#include "adlib_drv.h"

#define MELODIC     6           /* OPL channels 0-5; 6-8 are the drums' */
#define RHYTHM_CH   9           /* MIDI's drum channel, counted from 0 */
#define NO_FREQ     0xFFFF

/* 12 steps of 0.75dB, 9dB. Rendered through the firmware's dbopl at its
 * scale, the 35 tracks went from rms 4.4 of 128 to 12.1, about the
 * speech's 11, with peaks still below the firmware's soft knee (96) but
 * on the loudest track. Heard on hardware as AGOS has it, the music was
 * very quiet under the speech */
#define BOOST       12

/* the drums, as ScummVM numbers them (OplInstrumentRhythmType) */
enum { RT_NONE, RT_HIHAT, RT_CYMBAL, RT_TOMTOM, RT_SNARE, RT_BASS };

/* each drum's OPL channel and first operator's register offset */
static const uint8 rhythm_channel[5] = { 7, 8, 8, 7, 6 };
static const uint8 rhythm_offset[5] = { 0x11, 0x15, 0x12, 0x14, 0x10 };

/* the drum map in Simon 1's program, MIDI notes 36-74: the MIDI channel
 * 11-15 that stands for a drum, the instrument, the note played */
static const uint8 rhythm_map[39][3] = {
    { 11, 123,  40 }, { 12, 127,  50 }, { 12, 124,   1 }, { 12, 124,  90 },
    { 13, 125,  50 }, { 13, 125,  25 }, { 15, 127,  80 }, { 13, 125,  25 },
    { 15, 127,  40 }, { 13, 125,  35 }, { 15, 127,  90 }, { 13, 125,  35 },
    { 13, 125,  45 }, { 14, 126,  90 }, { 13, 125,  45 }, { 15, 127,  90 },
    {  0,   0,   0 }, { 15, 127,  60 }, {  0,   0,   0 }, { 13, 125,  60 },
    {  0,   0,   0 }, {  0,   0,   0 }, {  0,   0,   0 }, { 13, 125,  45 },
    { 13, 125,  40 }, { 13, 125,  35 }, { 13, 125,  30 }, { 13, 125,  25 },
    { 13, 125,  80 }, { 13, 125,  40 }, { 13, 125,  80 }, { 13, 125,  40 },
    { 14, 126,  40 }, { 15, 127,  60 }, {  0,   0,   0 }, {  0,   0,   0 },
    { 14, 126,  80 }, {  0,   0,   0 }, { 13, 125, 100 },
};
#define RHYTHM_FIRST 36
#define RHYTHM_LAST  (RHYTHM_FIRST + 39 - 1)

/* Simon 1's F-numbers for an octave's notes */
static const uint16 freq_table[13] = {
    0x0157, 0x016B, 0x0181, 0x0198, 0x01B0, 0x01CA, 0x01E5, 0x0202,
    0x0220, 0x0241, 0x0263, 0x0287, 0x2100
};

/* An instrument: MT_FM.IBK's 16 bytes, of which the first 11 are used:
 * each operator's multiple, level, attack/decay, sustain/release and
 * waveform, interleaved, then the feedback and connection */
enum { I_MULT, I_LEVEL = 2, I_AD = 4, I_SR = 6, I_WAVE = 8, I_CONN = 10 };
#define IBK_ENTRY 16

typedef struct {
    const uint8 *inst;          /* its instrument, or NULL */
    uint8 type;                 /* RT_*, the drum it plays as */
    uint8 note;                 /* the note it plays */
} Instrument;

typedef struct {
    bool active, sustained, allocated;
    uint8 note, velocity, channel;
    uint8 opl_note;
    uint16 opl_freq;
    uint32 counter;
    Instrument ins;
} Note;

typedef struct {
    uint8 program;
    bool sustain;
} Channel;

static uint8 bank[128 * IBK_ENTRY];
static Instrument rhythm_bank[39];
static Note notes[MELODIC], drums[5];
static Channel chans[16];
static uint8 shadow[256];
static uint32 counter = 1;
static uint16 user_volume = 256;
static AdlWrite out;

static void reg(uint8 r, uint8 v, bool force)
{
    if (force || shadow[r] != v) {
        shadow[r] = v;
        out(r, v);
    }
}

static bool inst_empty(const Instrument *in)
{
    const uint8 *p = in->inst;
    int op;

    for (op = 0; op < (in->type == RT_NONE || in->type == RT_BASS ? 2 : 1); op++) {
        if (p[I_MULT + op] | p[I_LEVEL + op] | p[I_AD + op] | p[I_SR + op] |
            p[I_WAVE + op]) {
            return false;
        }
    }
    return true;
}

static uint8 operators(const Instrument *in)
{
    return in->type == RT_NONE || in->type == RT_BASS ? 2 : 1;
}

static uint8 op_offset(uint8 ch, uint8 op, uint8 type)
{
    if (type != RT_NONE) {
        return (uint8)(rhythm_offset[type - 1] + (type == RT_BASS && op == 1 ? 3 : 0));
    }
    return (uint8)((ch / 3) * 8 + ch % 3 + op * 3);
}

/* a carrier's (or an additive operator's) level is the note's volume;
 * a modulator keeps its instrument's */
static bool volume_applies(const Instrument *in, uint8 op)
{
    if (in->type != RT_NONE) {
        return in->type != RT_BASS || op == 1;
    }
    return (in->inst[I_CONN] & 1) || op == 1;
}

/* MidiDriver_Simon1_AdLib::calculateUnscaledVolume, then the base's
 * calculateVolume with the user's volume */
static uint8 level(const Note *n, uint8 op)
{
    uint8 inst = n->ins.inst[I_LEVEL + op] & 0x3F;
    uint8 vel = n->velocity, v;

    if (!volume_applies(&n->ins, op)) {
        return inst;
    }
    if (n->channel == RHYTHM_CH) {
        vel >>= 1;              /* the game's driver halves the drums' */
    }
    v = (uint8)(STDL_MulU16(vel | 0x80, 0x3F - inst) >> 8);
    v = (uint8)(STDL_MulU16(v, user_volume) >> 8);
    if (v != 0) {
        v += BOOST;             /* silent stays silent: the music off */
    }
    if (v > 0x3F) {
        v = 0x3F;
    }
    return (uint8)(0x3F - v);
}

static Note *note_of(uint8 ch, uint8 type)
{
    return type == RT_NONE ? &notes[ch] : &drums[type - 1];
}

static void write_volume(uint8 ch, uint8 op, uint8 type)
{
    const Note *n = note_of(ch, type);

    reg((uint8)(0x40 + op_offset(ch, op, type)),
        (uint8)(level(n, op) | (n->ins.inst[I_LEVEL + op] & 0xC0)), false);
}

static void write_rhythm(bool force)
{
    uint8 v = 0xE0;             /* deep AM and vibrato, rhythm mode */
    int i;

    for (i = 0; i < 5; i++) {
        if (drums[i].active) {
            v |= (uint8)(1 << i);
        }
    }
    reg(0xBD, v, force);
}

static void key_off(uint8 ch, uint8 type, bool force)
{
    Note *n = note_of(ch, type);

    if (type == RT_NONE && n->opl_freq != NO_FREQ) {
        reg((uint8)(0xB0 + ch), (uint8)((n->opl_freq >> 8) & 0x1F), force);
    }
    n->active = false;
    n->sustained = false;
    n->counter = counter;
    if (type != RT_NONE) {
        write_rhythm(false);
    }
}

static void write_instrument(uint8 ch, const Note *n)
{
    const uint8 *p = n->ins.inst;
    uint8 type = n->ins.type, op;

    for (op = 0; op < operators(&n->ins); op++) {
        uint8 o = op_offset(ch, op, type);

        reg((uint8)(0x20 + o), p[I_MULT + op], false);
        write_volume(ch, op, type);
        reg((uint8)(0x60 + o), p[I_AD + op], false);
        reg((uint8)(0x80 + o), p[I_SR + op], false);
        reg((uint8)(0xE0 + o), p[I_WAVE + op], false);
    }
    /* an OPL2 has no panning: the feedback and connection alone */
    reg((uint8)(0xC0 + (type != RT_NONE ? rhythm_channel[type - 1] : ch)),
        (uint8)(p[I_CONN] & 0x0F), false);
}

/* MidiDriver_Simon1_AdLib::calculateFrequency: the game's table, an
 * octave a block */
static uint16 frequency(uint8 note)
{
    uint8 octave = note < 12 ? 0 : (uint8)(STDL_DivU16(note, 12) - 1);
    uint8 within = note >= 120 ? 12 : (uint8)(note - STDL_MulU16(STDL_DivU16(note, 12), 12));

    if (octave > 7) {
        octave = 7;
    }
    return (uint16)((octave << 10) | freq_table[within]);
}

static void write_frequency(uint8 ch, uint8 type)
{
    Note *n = note_of(ch, type);
    uint16 f;

    if (type != RT_NONE) {
        ch = rhythm_channel[type - 1];
    }
    f = frequency(n->opl_note);
    n->opl_freq = f;
    reg((uint8)(0xA0 + ch), (uint8)f, false);
    reg((uint8)(0xB0 + ch), (uint8)((f >> 8) | (type == RT_NONE && n->active ? 0x20 : 0)), false);
}

/* the instrument a note on CH plays: its program's, or on the drum
 * channel the drum the note stands for */
static Instrument instrument(uint8 ch, uint8 note)
{
    Instrument in = { NULL, RT_NONE, note };

    if (ch == RHYTHM_CH) {
        if (note >= RHYTHM_FIRST && note <= RHYTHM_LAST) {
            in = rhythm_bank[note - RHYTHM_FIRST];
        }
        return in;
    }
    in.inst = bank + STDL_MulU16(chans[ch].program & 0x7F, IBK_ENTRY);
    return in;
}

/* MidiDriver_Simon1_AdLib::allocateOplChannel: a channel this MIDI
 * channel has and is not playing, else a free one, else one not
 * playing, else channel 0's note is cut off */
static uint8 allocate(uint8 ch)
{
    uint8 i, found = 0xFF, free_ch = 0xFF, idle = 0xFF;

    for (i = 0; i < MELODIC; i++) {
        const Note *n = &notes[i];

        if (n->allocated && n->channel == ch && !n->active) {
            found = i;
            break;
        }
        if (!n->allocated && free_ch == 0xFF) {
            free_ch = i;
        }
        if (!n->active && idle == 0xFF) {
            idle = i;
        }
    }
    if (found == 0xFF) {
        found = free_ch != 0xFF ? free_ch : idle != 0xFF ? idle : 0;
    }
    if (notes[found].active) {
        key_off(found, RT_NONE, false);
    }
    notes[found].allocated = true;
    notes[found].channel = ch;
    return found;
}

static void note_off(uint8 ch, uint8 note)
{
    uint8 i;

    if (ch == RHYTHM_CH) {
        return;                 /* a drum's note off is ignored */
    }
    for (i = 0; i < MELODIC; i++) {
        Note *n = &notes[i];

        if (n->active && n->channel == ch && n->note == note) {
            if (chans[ch].sustain) {
                n->sustained = true;
            } else {
                key_off(i, RT_NONE, false);
            }
        }
    }
}

static void note_on(uint8 ch, uint8 note, uint8 velocity)
{
    Instrument in;
    Note *n;
    uint8 oc;

    if (velocity == 0) {
        note_off(ch, note);
        return;
    }
    in = instrument(ch, note);
    if (in.inst == NULL || inst_empty(&in) || (ch == RHYTHM_CH && in.type == RT_NONE)) {
        return;
    }
    if (in.type != RT_NONE) {
        oc = rhythm_channel[in.type - 1];
    } else {
        oc = allocate(ch);
    }
    n = note_of(oc, in.type);
    if (n->active) {
        key_off(oc, in.type, false);
    }
    n->active = true;
    n->sustained = false;
    n->note = note;
    n->velocity = velocity;
    n->channel = ch;
    n->opl_note = in.note;
    n->counter = counter++;
    n->ins = in;
    write_instrument(oc, n);
    write_frequency(oc, in.type);
    if (in.type != RT_NONE) {
        write_rhythm(false);
    }
}

static void all_notes_off(uint8 ch)
{
    uint8 i;

    for (i = 0; i < MELODIC; i++) {
        if (notes[i].active && !notes[i].sustained && notes[i].channel == ch) {
            note_off(ch, notes[i].note);
        }
    }
}

static void control(uint8 ch, uint8 c, uint8 v)
{
    uint8 i;

    switch (c) {
    case 64:                    /* sustain */
        if (v >= 0x40) {
            chans[ch].sustain = true;
        } else if (chans[ch].sustain) {
            chans[ch].sustain = false;
            for (i = 0; i < MELODIC; i++) {
                if (notes[i].active && notes[i].sustained && notes[i].channel == ch) {
                    key_off(i, RT_NONE, false);
                }
            }
        }
        break;
    case 120:                   /* all sound off: the notes keyed off */
        for (i = 0; i < MELODIC; i++) {
            if (notes[i].active && notes[i].channel == ch) {
                key_off(i, RT_NONE, false);
            }
        }
        break;
    case 121:                   /* reset all controllers */
        control(ch, 64, 0);
        break;
    case 123: case 124: case 125: case 126: case 127:
        all_notes_off(ch);
        break;
    default:                    /* volume, panning and the rest: unused */
        break;
    }
}

/* MidiDriver_Simon1_AdLib::programChange: the program set, and this
 * channel's idle OPL channels let go */
static void program(uint8 ch, uint8 p)
{
    uint8 i;

    chans[ch].program = p;
    for (i = 0; i < MELODIC; i++) {
        if (notes[i].allocated && !notes[i].active && notes[i].channel == ch) {
            notes[i].allocated = false;
        }
    }
}

void adl_send(const uint8 *msg, uint16 len)
{
    uint8 ch = msg[0] & 0x0F;

    if (len < 2) {
        return;
    }
    switch (msg[0] & 0xF0) {
    case 0x80:
        note_off(ch, msg[1]);
        break;
    case 0x90:
        if (len >= 3) {
            note_on(ch, msg[1], msg[2]);
        }
        break;
    case 0xB0:
        if (len >= 3) {
            control(ch, msg[1], msg[2]);
        }
        break;
    case 0xC0:
        program(ch, msg[1]);
        break;
    default:                    /* aftertouch, pitch bend, SysEx: unused */
        break;
    }
}

void adl_stop(void)
{
    uint8 i;

    for (i = 0; i < MELODIC; i++) {
        key_off(i, RT_NONE, true);
    }
    for (i = 0; i < 5; i++) {
        drums[i].active = false;
    }
    write_rhythm(true);
}

void adl_defaults(void)
{
    uint8 i;

    adl_stop();
    for (i = 0; i < 16; i++) {
        chans[i].program = 0;
        chans[i].sustain = false;
    }
    for (i = 0; i < MELODIC; i++) {
        notes[i].allocated = false;
    }
}

void adl_volume(uint16 volume)
{
    uint8 i, op;

    user_volume = volume > 256 ? 256 : volume;
    for (i = 0; i < MELODIC; i++) {
        if (notes[i].active) {
            for (op = 0; op < 2; op++) {
                write_volume(i, op, RT_NONE);
            }
        }
    }
    for (i = 0; i < 5; i++) {
        if (drums[i].active) {
            for (op = 0; op < operators(&drums[i].ins); op++) {
                write_volume(rhythm_channel[i], op, (uint8)(i + 1));
            }
        }
    }
}

/* MidiDriver_ADLIB_Multisource::initOpl for an OPL2, then rhythm mode
 * on, as MidiDriver_Simon1_AdLib::open sets it */
static void init_opl(void)
{
    static const uint8 ops[5] = { 0x20, 0x40, 0x60, 0x80, 0xE0 };
    uint8 i, j;

    reg(0x01, 0x20, true);      /* waveform select on */
    reg(0x02, 0, true);
    reg(0x03, 0, true);
    reg(0x04, 0x60, true);
    reg(0x04, 0x80, true);
    reg(0x08, 0, true);
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 9; j++) {
            uint8 v = ops[i] == 0x40 ? 0x3F : 0;

            reg((uint8)(ops[i] + op_offset(j, 0, RT_NONE)), v, true);
            reg((uint8)(ops[i] + op_offset(j, 1, RT_NONE)), v, true);
        }
    }
    for (j = 0; j < 9; j++) {
        reg((uint8)(0xA0 + j), 0, true);
        reg((uint8)(0xB0 + j), 0, true);
        reg((uint8)(0xC0 + j), 0, true);
    }
    write_rhythm(true);
}

bool adl_open(const uint8 *ibk, uint32 size, AdlWrite write)
{
    uint8 i;

    if (size < 4 + sizeof(bank) || memcmp(ibk, "IBK\x1A", 4) != 0) {
        return false;
    }
    memcpy(bank, ibk + 4, sizeof(bank));
    for (i = 0; i < 39; i++) {
        const uint8 *m = rhythm_map[i];

        rhythm_bank[i].inst = m[0] != 0 ? bank + STDL_MulU16(m[1], IBK_ENTRY) : NULL;
        /* MIDI channels 11-15: bass drum, snare, tom, cymbal, hi-hat */
        rhythm_bank[i].type = m[0] != 0 ? (uint8)(6 - (m[0] - 10)) : RT_NONE;
        rhythm_bank[i].note = m[2];
    }
    out = write;
    memset(notes, 0, sizeof(notes));
    memset(drums, 0, sizeof(drums));
    for (i = 0; i < MELODIC; i++) {
        notes[i].channel = 0xFF;
    }
    counter = 1;
    init_opl();
    adl_defaults();
    return true;
}
