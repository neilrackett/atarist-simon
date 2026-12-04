/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * debug.c: the trace, from debug.cpp and debug.h, for Simon 1's CD
 * alone. It prints the scripts' opcodes and subroutines and the video
 * scripts as ScummVM's --debugflags=opcode,subroutine,vga_opcode and
 * vga_script do, word for word, so that a run here diffs against one
 * there. debugN() writes to stdout; trace_channels says which of
 * agos.h's channels print.
 */

#include <stdio.h>
#include <stdarg.h>

#include "agos.h"

uint trace_channels;

void debugN(const char *fmt, ...)
{
    va_list va;

    va_start(va, fmt);
    vprintf(fmt, va);
    va_end(va);
}

/* Each name is the operands' letters, a bar, then the name. A script's
 * operands: B a byte, or [var] after 255; V a variable, [[var]] after
 * 255; W a word, [var] from 30000; w a signed word; I an item; J a
 * jump; T a string; x ends the line's script. */
static const char *const simon1talkie_opcodeNameTable[256] = {
    /* 0 */
    "|NOT",
    "IJ|AT",
    "IJ|NOT_AT",
    NULL,
    /* 4 */
    NULL,
    "IJ|CARRIED",
    "IJ|NOT_CARRIED",
    "IIJ|IS_AT",
    /* 8 */
    NULL,
    NULL,
    NULL,
    "VJ|IS_ZERO",
    /* 12 */
    "VJ|ISNOT_ZERO",
    "VWJ|IS_EQ",
    "VWJ|IS_NEQ",
    "VWJ|IS_LE",
    /* 16 */
    "VWJ|IS_GE",
    "VVJ|IS_EQF",
    "VVJ|IS_NEQF",
    "VVJ|IS_LEF",
    /* 20 */
    "VVJ|IS_GEF",
    NULL,
    NULL,
    "WJ|CHANCE",
    /* 24 */
    NULL,
    "IJ|IS_ROOM",
    "IJ|IS_OBJECT",
    "IWJ|ITEM_STATE_IS",
    /* 28 */
    "IBJ|OBJECT_HAS_FLAG",
    NULL,
    NULL,
    "I|SET_NO_PARENT",
    /* 32 */
    NULL,
    "II|SET_PARENT",
    NULL,
    NULL,
    /* 36 */
    "VV|MOVE",
    NULL,
    NULL,
    NULL,
    /* 40 */
    NULL,
    "V|ZERO",
    "VW|SET",
    "VW|ADD",
    /* 44 */
    "VW|SUB",
    "VV|ADDF",
    "VV|SUBF",
    "VW|MUL",
    /* 48 */
    "VW|DIV",
    "VV|MULF",
    "VV|DIVF",
    "VW|MOD",
    /* 52 */
    "VV|MODF",
    "VW|RANDOM",
    NULL,
    "I|SET_A_PARENT",
    /* 56 */
    "IB|SET_CHILD2_BIT",
    "IB|CLEAR_CHILD2_BIT",
    "II|MAKE_SIBLING",
    "I|INC_STATE",
    /* 60 */
    "I|DEC_STATE",
    "IW|SET_STATE",
    "V|SHOW_INT",
    "T|SHOW_STRING_NL",
    /* 64 */
    "T|SHOW_STRING",
    "WWWWWB|ADD_TEXT_BOX",
    "BT|SET_SHORT_TEXT",
    "BTw|SET_LONG_TEXT",
    /* 68 */
    "x|END",
    "x|DONE",
    "V|SHOW_STRING_AR3",
    "W|START_SUB",
    /* 72 */
    NULL,
    NULL,
    NULL,
    NULL,
    /* 76 */
    "WW|ADD_TIMEOUT",
    "J|IS_SUBJECT_ITEM_EMPTY",
    "J|IS_OBJECT_ITEM_EMPTY",
    "ITJ|CHILD_FR2_IS",
    /* 80 */
    "IIJ|IS_ITEM_EQ",
    NULL,
    "B|DEBUG",
    "|RESCAN",
    /* 84 */
    NULL,
    NULL,
    NULL,
    "W|COMMENT",
    /* 88 */
    "|STOP_ANIMATION",
    "|RESTART_ANIMATION",
    "IB|GET_PARENT",
    "IB|GET_NEXT",
    /* 92 */
    "IB|GET_CHILDREN",
    NULL,
    NULL,
    NULL,
    /* 96 */
    "WB|PICTURE",
    "W|LOAD_ZONE",
    "WBWWW|ANIMATE",
    "W|STOP_ANIMATE",
    /* 100 */
    "|KILL_ANIMATE",
    "BWWWWWW|DEFINE_WINDOW",
    "B|CHANGE_WINDOW",
    "|CLS",
    /* 104 */
    "B|CLOSE_WINDOW",
    NULL,
    NULL,
    "WWWWWIW|ADD_BOX",
    /* 108 */
    "W|DEL_BOX",
    "W|ENABLE_BOX",
    "W|DISABLE_BOX",
    "WWW|MOVE_BOX",
    /* 112 */
    NULL,
    NULL,
    "IB|DO_ICONS",
    "IBJ|IS_CLASS",
    /* 116 */
    "IB|SET_CLASS",
    "IB|UNSET_CLASS",
    NULL,
    "W|WAIT_SYNC",
    /* 120 */
    "W|SYNC",
    "BI|DEF_OBJ",
    NULL,
    NULL,
    /* 124 */
    NULL,
    "IJ|IS_SIBLING_WITH_A",
    "IBB|DO_CLASS_ICONS",
    "WW|PLAY_TUNE",
    /* 128 */
    NULL,
    NULL,
    "Bww|SET_ADJ_NOUN",
    NULL,
    /* 132 */
    "|SAVE_USER_GAME",
    "|LOAD_USER_GAME",
    "|STOP_TUNE",
    "|PAUSE",
    /* 136 */
    "IV|COPY_SF",
    "B|RESTORE_ICONS",
    "|FREEZE_ZONES",
    "II|SET_PARENT_SPECIAL",
    /* 140 */
    "|CLEAR_TIMERS",
    "BI|SET_M1_OR_M3",
    "WJ|IS_BOX",
    "I|START_ITEM_SUB",
    /* 144 */
    NULL,
    NULL,
    NULL,
    NULL,
    /* 148 */
    NULL,
    NULL,
    NULL,
    "BI|STORE_ITEM",
    /* 152 */
    "BB|GET_ITEM",
    "B|SET_BIT",
    "B|CLEAR_BIT",
    "BJ|IS_BIT_CLEAR",
    /* 156 */
    "BJ|IS_BIT_SET",
    "IBB|GET_ITEM_PROP",
    "IBW|SET_ITEM_PROP",
    NULL,
    /* 160 */
    "B|SET_INK",
    "BWBW|SETUP_TEXT",
    "BBTW|PRINT_STR",
    "W|PLAY_EFFECT",
    /* 164 */
    "|getDollar2",
    "IWWJ|IS_ADJ_NOUN",
    "B|SET_BIT2",
    "B|CLEAR_BIT2",
    /* 168 */
    "BJ|IS_BIT2_CLEAR",
    "BJ|IS_BIT2_SET",
    NULL,
    NULL,
    /* 172 */
    NULL,
    NULL,
    NULL,
    "|LOCK_ZONES",
    /* 176 */
    "|UNLOCK_ZONES",
    "BBI|SCREEN_TEXT_POBJ",
    "WWBB|GETPATHPOSN",
    "BBB|SCREEN_TEXT_LONG_TEXT",
    /* 180 */
    "|MOUSE_ON",
    "|MOUSE_OFF",
    "|LOAD_BEARD",
    "|UNLOAD_BEARD",
    /* 184 */
    "W|UNLOAD_ZONE",
    "W|LOAD_SOUND_FILES",
    "|UNFREEZE_ZONES",
    "|FADE_TO_BLACK",
};

/* A video script's operands: b a byte; w a word, [var] if negative; d
 * and i signed words; v a variable; j a jump; q a list of points up to
 * 999; x the end */
static const char *const simon1_videoOpcodeNameTable[64] = {
    /* 0 */
    "x|RET",
    "ddd|FADEOUT",
    "w|CALL",
    "ddddd|NEW_SPRITE",
    /* 4 */
    "ddd|FADEIN",
    "vdj|IF_EQUAL",
    "dj|IF_OBJECT_HERE",
    "dj|IF_OBJECT_NOT_HERE",
    /* 8 */
    "ddj|IF_OBJECT_IS_AT",
    "ddj|IF_OBJECT_STATE_IS",
    "ddddd|DRAW",
    "|CLEAR_PATHFIND_ARRAY",
    /* 12 */
    "w|DELAY",
    "d|SET_SPRITE_OFFSET_X",
    "d|SET_SPRITE_OFFSET_Y",
    "d|SYNC",
    /* 16 */
    "d|WAIT_SYNC",
    "dq|SET_PATHFIND_ITEM",
    "i|JUMP_REL",
    "|CHAIN_TO",
    /* 20 */
    "dd|SET_REPEAT",
    "i|END_REPEAT",
    "dd|SET_PALETTE",
    "d|SET_PRIORITY",
    /* 24 */
    "wiid|SET_SPRITE_XY",
    "x|HALT_SPRITE",
    "ddddd|SET_WINDOW",
    "|RESET",
    /* 28 */
    "dddd|PLAY_SOUND",
    "|STOP_ALL_SOUNDS",
    "d|SET_FRAME_RATE",
    "d|SET_WINDOW",
    /* 32 */
    "vv|COPY_VAR",
    "|MOUSE_ON",
    "|MOUSE_OFF",
    "dd|CLEAR_WINDOW",
    /* 36 */
    "dd|SET_WINDOW_IMAGE",
    "v|SET_SPRITE_OFFSET_Y",
    "vj|IF_VAR_NOT_ZERO",
    "vd|SET_VAR",
    /* 40 */
    "vd|ADD_VAR",
    "vd|SUB_VAR",
    "vd|DELAY_IF_NOT_EQ",
    "dj|IF_BIT_SET",
    /* 44 */
    "dj|IF_BIT_CLEAR",
    "v|SET_SPRITE_X",
    "v|SET_SPRITE_Y",
    "vv|ADD_VAR_F",
    /* 48 */
    "|COMPUTE_YOFS",
    "d|SET_BIT",
    "d|CLEAR_BIT",
    "d|ENABLE_BOX",
    /* 52 */
    "d|PLAY_EFFECT",
    "dd|DUMMY_53",
    "ddd|DUMMY_54",
    "ddd|MOVE_BOX",
    /* 56 */
    "|DUMMY_56",
    "|BLACK_PALETTE",
    "|DUMMY_58",
    "j|IF_SPEECH",
    /* 60 */
    "d|STOP_ANIMATE",
    "wdd|MASK",
    "|FASTFADEOUT",
    "|FASTFADEIN",
};

const byte *dumpOpcode(const byte *p)
{
    uint16 opcode;
    const char *s, *st;

    opcode = *p++;
    if (opcode == 255) {
        return NULL;
    }

    st = s = simon1talkie_opcodeNameTable[opcode];
    /* the floppy's (simon1dos_opcodeNameTable): the same, but that 67
     * and 162 have no speech's number */
    if (!(getFeatures() & GF_TALKIE) && opcode == 67) {
        st = s = "BT|SET_LONG_TEXT";
    } else if (!(getFeatures() & GF_TALKIE) && opcode == 162) {
        st = s = "BBT|PRINT_STR";
    }

    if (s == NULL) {
        error("dumpOpcode: INVALID OPCODE %d", opcode);
    }

    while (*st != '|') {
        st++;
    }
    debugN("%s ", st + 1);

    for (;;) {
        switch (*s++) {
        case 'x':
            debugN("\n");
            return NULL;
        case '|':
            debugN("\n");
            return p;
        case 'B': {
                byte b = *p++;
                if (b == 255) {
                    debugN("[%d] ", *p++);
                } else {
                    debugN("%d ", b);
                }
                break;
            }
        case 'V': {
                byte b = *p++;
                if (b == 255) {
                    debugN("[[%d]] ", *p++);
                } else {
                    debugN("[%d] ", b);
                }
                break;
            }

        case 'W': {
                uint16 n = read_be16(p);
                p += 2;
                if (n >= 30000 && n < 30512) {
                    debugN("[%d] ", n - 30000);
                } else {
                    debugN("%d ", n);
                }
                break;
            }

        case 'w': {
                int n = (int16)read_be16(p);
                p += 2;
                debugN("%d ", n);
                break;
            }

        case 'I': {
                int n = (int16)read_be16(p);
                p += 2;
                if (n == -1) {
                    debugN("SUBJECT_ITEM ");
                } else if (n == -3) {
                    debugN("OBJECT_ITEM ");
                } else if (n == -5) {
                    debugN("ME_ITEM ");
                } else if (n == -7) {
                    debugN("ACTOR_ITEM ");
                } else if (n == -9) {
                    debugN("ITEM_A_PARENT ");
                } else {
                    debugN("<%d> ", n);
                }
                break;
            }

        case 'J': {
                debugN("-> ");
            }
            break;

        case 'T': {
                uint n = read_be16(p);
                p += 2;
                if (n != 0xFFFF) {
                    debugN("\"%s\"(%d) ", (const char *)getStringPtrByID(n, false), n);
                } else {
                    debugN("NULL_STRING ");
                }
            }
            break;

        default:
            break;
        }
    }
}

void dumpSubroutineLine(SubroutineLine *sl, Subroutine *sub)
{
    const byte *p;

    debugN("; ****\n");

    p = (const byte *)sl + SUBROUTINE_LINE_SMALL_SIZE;
    if (sub->id == 0) {
        debugN("; verb=%d, noun1=%d, noun2=%d\n", sl->verb, sl->noun1, sl->noun2);
        p = (const byte *)sl + SUBROUTINE_LINE_BIG_SIZE;
    }

    for (;;) {
        p = dumpOpcode(p);
        if (p == NULL) {
            break;
        }
    }
}

void dumpSubroutine(Subroutine *sub)
{
    SubroutineLine *sl;

    debugN("\n******************************************\n;Subroutine, ID=%d:\nSUB_%d:\n", sub->id, sub->id);
    sl = (SubroutineLine *)((byte *)sub + sub->first);
    for (; (byte *)sl != (byte *)sub; sl = (SubroutineLine *)((byte *)sub + sl->next)) {
        dumpSubroutineLine(sl, sub);
    }
    debugN("\nEND ******************************************\n");
}

/* Alt+U */
void dumpAllSubroutines(void)
{
    int i;

    for (i = 0; i < 65536; i++) {
        Subroutine *sub = getSubroutineByID(i);
        if (sub != NULL) {
            dumpSubroutine(sub);
        }
    }
}

void dumpVideoScript(const byte *src, bool singeOpcode)
{
    uint16 opcode;
    const char *str, *strn;
    int end;

    do {
        opcode = read_be16(src);
        src += 2;

        if (opcode >= _numVideoOpcodes) {
            error("dumpVideoScript: Opcode %d out of range (%d)", opcode, _numVideoOpcodes);
        }

        strn = str = simon1_videoOpcodeNameTable[opcode];

        if (strn == NULL) {
            error("dumpVideoScript: Invalid Opcode %d", opcode);
        }

        while (*strn != '|') {
            strn++;
        }
        debugN("%.2d: %s ", opcode, strn + 1);

        end = 999;
        for (; *str != '|'; str++) {
            switch (*str) {
            case 'x':
                debugN("\n");
                return;
            case 'b': {
                debugN("%d ", *src++);
                break;
                }
            case 'w': {
                int16 v = (int16)readUint16Wrapper(src);
                src += 2;
                if (v < 0) {
                    debugN("[%d] ", -v);
                } else {
                    debugN("%d ", v);
                }
                break;
                }
            case 'd': {
                debugN("%d ", (int16)readUint16Wrapper(src));
                src += 2;
                break;
                }
            case 'v': {
                debugN("[%d] ", readUint16Wrapper(src));
                src += 2;
                break;
                }
            case 'i': {
                debugN("%d ", (int16)readUint16Wrapper(src));
                src += 2;
                break;
                }
            case 'j': {
                debugN("-> ");
                break;
                }
            case 'q': {
                while (readUint16Wrapper(src) != end) {
                    debugN("(%d,%d) ", readUint16Wrapper(src),
                           readUint16Wrapper(src + 2));
                    src += 4;
                }
                src += 2;
                break;
                }
            default:
                error("dumpVideoScript: Invalid fmt string '%c' in decompile VGA", *str);
            }
        }

        debugN("\n");
    } while (!singeOpcode);
}

void dumpVgaScript(const byte *ptr, uint16 res, uint16 id)
{
    dumpVgaScriptAlways(ptr, res, id);
}

void dumpVgaScriptAlways(const byte *ptr, uint16 res, uint16 id)
{
    debugN("; address=%x, vgafile=%d  vgasprite=%d\n",
           (unsigned int)(ptr - _vgaBufferPointers[res].vgaFile1), res, id);
    dumpVideoScript(ptr, false);
    debugN("; end\n");
}

/* Alt+V */
void dumpAllVgaScriptFiles(void)
{
    const uint8 start = 2;
    int z;

    for (z = start; z < _numZone; z++) {
        uint16 zoneNum = z;
        VgaPointersEntry *vpe;

        loadZone(z, false);

        vpe = &_vgaBufferPointers[zoneNum];
        if (vpe->vgaFile1 != NULL) {
            _curVgaFile1 = vpe->vgaFile1;
            dumpVgaFile(_curVgaFile1);
        }
    }
}

/* AGOSEngine_Simon1's. A zone's first file starts with a header whose
 * offset is at 4: its image count at 2 and table at 10, its animation
 * count at 6 and table at 14. An animation's entry is 6 bytes, its id
 * at 0 and script at 4; an image's is 8, its id at 0 and script at 6. */
void dumpVgaFile(const byte *vga)
{
    const byte *pp;
    const byte *p;
    int16 count;

    pp = vga;
    p = pp + read_be16(pp + 4);
    count = read_be16(p + 6);
    p = pp + read_be16(p + 14);

    while (--count >= 0) {
        uint16 id = read_be16(p);

        dumpVgaScriptAlways(vga + read_be16(p + 4), id / 100, id);
        p += 6;
    }

    pp = vga;
    p = pp + read_be16(pp + 4);
    count = read_be16(p + 2);
    p = pp + read_be16(p + 10);

    while (--count >= 0) {
        uint16 id = read_be16(p);

        dumpVgaScriptAlways(vga + read_be16(p + 6), id / 100, id);
        p += 8;
    }
}
