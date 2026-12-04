/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * subroutine.c: the tables heap and the subroutines in it. Each
 * subroutine is read from GAMEPC or from a TABLES resource (in SIMON.GME
 * on the CD, a file of its own on the floppy), its opcodes' arguments widened by the argument table into the form the
 * interpreter runs. From ScummVM's subroutine.cpp.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agos.h"

/* Script opcodes to load into memory: Simon 1's CD talkie */
static const char *const opcodeArgTable_simon1talkie[256] = {
    " ", "I ", "I ", "I ", "I ", "I ", "I ", "II ", "II ", "II ", "II ", "B ", "B ", "BN ", "BN ",
    "BN ", "BN ", "BB ", "BB ", "BB ", "BB ", "II ", "II ", "N ", "I ", "I ", "I ", "IN ", "IB ",
    "II ", "I ", "I ", "II ", "II ", "IBB ", "BIB ", "BB ", "B ", "BI ", "IB ", "B ", "B ", "BN ",
    "BN ", "BN ", "BB ", "BB ", "BN ", "BN ", "BB ", "BB ", "BN ", "BB ", "BN ", "B ", "I ", "IB ",
    "IB ", "II ", "I ", "I ", "IN ", "B ", "T ", "T ", "NNNNNB ", "BT ", "BTS ", "T ", " ", "B ",
    "N ", "IBN ", "I ", "I ", "I ", "NN ", " ", " ", "IT ", "II ", "I ", "B ", " ", "IB ", "IBB ",
    "IIB ", "T ", " ", " ", "IB ", "IB ", "IB ", "B ", "BB ", "IBB ", "NB ", "N ", "NBNNN ", "N ",
    " ", "BNNNNNN ", "B ", " ", "B ", "B ", "BB ", "NNNNNIN ", "N ", "N ", "N ", "NNN ", "NBNN ",
    "IBNN ", "IB ", "IB ", "IB ", "IB ", "N ", "N ", "N ", "BI ", " ", " ", "N ", "I ", "IBB ",
    "NN ", "N ", "N ", "Ban ", "BB ", " ", " ", " ", " ", "IB ", "B ", " ", "II ", " ", "BI ", "N ",
    "I ", "IB ", "IB ", "IB ", "IB ", "IB ", "IB ", "IB ", "BI ", "BB ", "B ", "B ", "B ", "B ",
    "IBB ", "IBN ", "IB ", "B ", "BNBN ", "BBTS ", "N ", " ", "Ian ", "B ", "B ", "B ", "B ", "T ",
    "T ", "B ", " ", "I ", " ", " ", "BBI ", "NNBB ", "BBB ", " ", " ", " ", " ", "N ", "N ", " ",
    " ",
};

/* and the floppy's: opcodes 67 and 162 have no speech's number */
static const char *const opcodeArgTable_simon1dos[256] = {
    " ", "I ", "I ", "I ", "I ", "I ", "I ", "II ", "II ", "II ", "II ", "B ", "B ", "BN ", "BN ",
    "BN ", "BN ", "BB ", "BB ", "BB ", "BB ", "II ", "II ", "N ", "I ", "I ", "I ", "IN ", "IB ",
    "II ", "I ", "I ", "II ", "II ", "IBB ", "BIB ", "BB ", "B ", "BI ", "IB ", "B ", "B ", "BN ",
    "BN ", "BN ", "BB ", "BB ", "BN ", "BN ", "BB ", "BB ", "BN ", "BB ", "BN ", "B ", "I ", "IB ",
    "IB ", "II ", "I ", "I ", "IN ", "B ", "T ", "T ", "NNNNNB ", "BT ", "BT ", "T ", " ", "B ",
    "N ", "IBN ", "I ", "I ", "I ", "NN ", " ", " ", "IT ", "II ", "I ", "B ", " ", "IB ", "IBB ",
    "IIB ", "T ", " ", " ", "IB ", "IB ", "IB ", "B ", "BB ", "IBB ", "NB ", "N ", "NBNNN ", "N ",
    " ", "BNNNNNN ", "B ", " ", "B ", "B ", "BB ", "NNNNNIN ", "N ", "N ", "N ", "NNN ", "NBNN ",
    "IBNN ", "IB ", "IB ", "IB ", "IB ", "N ", "N ", "N ", "BI ", " ", " ", "N ", "I ", "IBB ",
    "NN ", "N ", "N ", "Ban ", "BB ", " ", " ", " ", " ", "IB ", "B ", " ", "II ", " ", "BI ", "N ",
    "I ", "IB ", "IB ", "IB ", "IB ", "IB ", "IB ", "IB ", "BI ", "BB ", "B ", "B ", "B ", "B ",
    "IBB ", "IBN ", "IB ", "B ", "BNBN ", "BBT ", "N ", " ", "Ian ", "B ", "B ", "B ", "B ", "T ",
    "T ", "B ", " ", "I ", " ", " ", "BBI ", "NNBB ", "BBB ", " ", " ", " ", " ", "N ", "N ", " ",
    " ",
};

Subroutine *getSubroutineByID(uint subroutineId)
{
    Subroutine *cur;

    for (cur = _subroutineList; cur; cur = cur->next) {
        if (cur->id == subroutineId) {
            return cur;
        }
    }

    if (loadXTablesIntoMem(subroutineId)) {
        for (cur = _subroutineList; cur; cur = cur->next) {
            if (cur->id == subroutineId) {
                return cur;
            }
        }
    }

    if (loadTablesIntoMem(subroutineId)) {
        for (cur = _subroutineList; cur; cur = cur->next) {
            if (cur->id == subroutineId) {
                return cur;
            }
        }
    }

    debug(0, "getSubroutineByID: subroutine %d not found", subroutineId);
    return NULL;
}

void alignTableMem(void)
{
    uintptr_t uptrVal = (uintptr_t)_tablesHeapPtr;
    size_t delta;

    if ((uptrVal & (sizeof(byte *) - 1)) != 0) {
        delta = (~uptrVal + 1) & (sizeof(byte *) - 1);
        _tablesHeapPtr += delta;
        _tablesHeapCurPos += delta;
    }
}

void *allocateTable(uint size)
{
    byte *org = _tablesHeapPtr;

    size = (size + 1) & ~1;

    _tablesHeapPtr += size;
    _tablesHeapCurPos += size;

    if (_tablesHeapCurPos > _tablesHeapSize) {
        error("Tablesheap overflow");
    }

    return org;
}

void allocTablesHeap(void)
{
    _tablesHeapSize = _tableMemSize;
    _tablesHeapCurPos = 0;
    _tablesHeapPtr = (byte *)calloc(_tableMemSize, 1);
    if (!_tablesHeapPtr) {
        error("Out Of Memory - Tables");
    }
}

void endCutscene(void)
{
    Subroutine *sub;

    snd_stopVoice();

    sub = getSubroutineByID(170);
    if (sub != NULL) {
        startSubroutineEx(sub);
    }

    _runScriptReturn1 = true;
}

/* openTablesFile_simon1: the floppy's TABLES are files of their own */
static Stream *openTablesFile_simon1(const char *filename)
{
    Stream *in = stream_open(filename);

    if (in == NULL)
        error("openTablesFile: Can't open '%s'", filename);
    return in;
}

/* openTablesFile_gme: a TABLES resource is read from SIMON.GME itself,
 * which is left at its start */
Stream *openTablesFile(const char *filename)
{
    uint res;
    uint32 offs;

    if (getFeatures() & GF_OLD_BUNDLE)
        return openTablesFile_simon1(filename);

    res = atoi(filename + 6) + _tableIndexBase - 1;
    offs = _gameOffsetsPtr[res];

    stream_seek(_gameFile, offs, SEEK_SET);
    return _gameFile;
}

/* AGOSEngine_Waxworks's, which Simon 1 uses: TBLLIST is a list of
 * resource names, each followed by the ranges of subroutines it holds */
bool loadTablesIntoMem(uint16 subrId)
{
    byte *p;
    uint min_num, max_num;
    Stream *in;
    char filename[30];
    uint n;

    p = _tblList;
    if (p == NULL) {
        return 0;
    }

    while (*p) {
        for (n = 0; *p; p++) {
            if (n < sizeof(filename) - 1) {
                filename[n++] = *p;
            }
        }
        filename[n] = 0;
        p++;

        for (;;) {
            min_num = read_be16(p);
            p += 2;
            if (min_num == 0) {
                break;
            }

            max_num = read_be16(p);
            p += 2;

            if (subrId >= min_num && subrId <= max_num) {
                _subroutineList = _subroutineListOrg;
                _tablesHeapPtr = _tablesHeapPtrOrg;
                _tablesHeapCurPos = _tablesHeapCurPosOrg;
                _stringIdLocalMin = 1;
                _stringIdLocalMax = 0;

                in = openTablesFile(filename);
                readSubroutineBlock(in);
                closeTablesFile(in);

                alignTableMem();

                _tablesheapPtrNew = _tablesHeapPtr;
                _tablesHeapCurPosNew = _tablesHeapCurPos;

                if (_tablesHeapCurPos > _tablesHeapSize) {
                    error("loadTablesIntoMem: Out of table memory");
                }
                return 1;
            }
        }
    }

    debug(1, "loadTablesIntoMem: didn't find %d", subrId);
    return 0;
}

/* Simon 1 has no XTBLLIST, so _xtblList stays NULL */
bool loadXTablesIntoMem(uint16 subrId)
{
    byte *p;
    int i;
    uint min_num, max_num;
    char filename[30];
    Stream *in;

    p = _xtblList;
    if (p == NULL) {
        return 0;
    }

    while (*p) {
        for (i = 0; *p; p++, i++) {
            filename[i] = *p;
        }
        filename[i] = 0;
        p++;

        for (;;) {
            min_num = read_be16(p);
            p += 2;

            if (min_num == 0) {
                break;
            }

            max_num = read_be16(p);
            p += 2;

            if (subrId >= min_num && subrId <= max_num) {
                _subroutineList = _xsubroutineListOrg;
                _tablesHeapPtr = _xtablesHeapPtrOrg;
                _tablesHeapCurPos = _xtablesHeapCurPosOrg;
                _stringIdLocalMin = 1;
                _stringIdLocalMax = 0;

                in = openTablesFile(filename);
                readSubroutineBlock(in);
                closeTablesFile(in);

                alignTableMem();

                _subroutineListOrg = _subroutineList;
                _tablesHeapPtrOrg = _tablesHeapPtr;
                _tablesHeapCurPosOrg = _tablesHeapCurPos;
                _tablesheapPtrNew = _tablesHeapPtr;
                _tablesHeapCurPosNew = _tablesHeapCurPos;

                return 1;
            }
        }
    }

    debug(1, "loadXTablesIntoMem: didn't find %d", subrId);
    return 0;
}

/* The GME stays open: only a separate TABLES file is closed */
void closeTablesFile(Stream *in)
{
    if (getFeatures() & GF_OLD_BUNDLE) {
        stream_close(in);
    }
}

Subroutine *createSubroutine(uint16 id)
{
    Subroutine *sub;

    alignTableMem();

    sub = (Subroutine *)allocateTable(sizeof(Subroutine));
    sub->id = id;
    sub->first = 0;
    sub->next = _subroutineList;
    _subroutineList = sub;
    return sub;
}

SubroutineLine *createSubroutineLine(Subroutine *sub, int where)
{
    SubroutineLine *sl, *cur_sl = NULL, *last_sl = NULL;

    if (sub->id == 0) {
        sl = (SubroutineLine *)allocateTable(SUBROUTINE_LINE_BIG_SIZE);
    } else {
        sl = (SubroutineLine *)allocateTable(SUBROUTINE_LINE_SMALL_SIZE);
    }

    /* where is what offset to insert the line at, locate the proper beginning line */
    if (sub->first != 0) {
        cur_sl = (SubroutineLine *)((byte *)sub + sub->first);
        while (where) {
            last_sl = cur_sl;
            cur_sl = (SubroutineLine *)((byte *)sub + cur_sl->next);
            if ((byte *)cur_sl == (byte *)sub) {
                break;
            }
            where--;
        }
    }

    if (last_sl != NULL) {
        /* Insert the subroutine line in the middle of the link */
        last_sl->next = (byte *)sl - (byte *)sub;
        sl->next = (byte *)cur_sl - (byte *)sub;
    } else {
        /* Insert the subroutine line at the head of the link */
        sl->next = sub->first;
        sub->first = (byte *)sl - (byte *)sub;
    }

    return sl;
}

void runSubroutine101(void)
{
    Subroutine *sub;

    sub = getSubroutineByID(101);
    if (sub != NULL) {
        startSubroutineEx(sub);
    }

    permitInput();
}

int startSubroutine(Subroutine *sub)
{
    int result = -1;
    SubroutineLine *sl = (SubroutineLine *)((byte *)sub + sub->first);

    const byte *old_code_ptr = _codePtr;
    Subroutine *old_currentTable = _currentTable;
    SubroutineLine *old_currentLine = _currentLine;
    SubroutineLine *old_classLine = _classLine;
    int16 old_classMask = _classMask;
    int16 old_classMode1 = _classMode1;
    int16 old_classMode2 = _classMode2;

    _classLine = NULL;
    _classMask = 0;
    _classMode1 = 0;
    _classMode2 = 0;

    if (debugChannelSet(kDebugSubroutine)) {
        dumpSubroutine(sub);
    }

    if (++_recursionDepth > 40) {
        error("Recursion error");
    }

    _currentTable = sub;
restart:

    if (shouldQuit()) {
        return result;
    }

    while ((byte *)sl != (byte *)sub) {
        _currentLine = sl;
        if (checkIfToRunSubroutineLine(sl, sub)) {
            _codePtr = (byte *)sl;
            if (sub->id) {
                _codePtr += 2;
            } else {
                _codePtr += 8;
            }

            debugC(kDebugOpcode, "; %d", sub->id);
            result = runScript();
            if (result != 0) {
                break;
            }
        }
        sl = (SubroutineLine *)((byte *)sub + sl->next);
    }

    if (_classMode1) {
        _subjectItem = nextInByClass(_subjectItem, _classMask);
        if (!_subjectItem) {
            _classMode1 = 0;
        } else {
            delay(0);
            sl = _classLine;    /* Rescanner */
            goto restart;
        }
    }
    if (_classMode2) {
        _objectItem = nextInByClass(_objectItem, _classMask);
        if (!_objectItem) {
            _classMode2 = 0;
        } else {
            delay(0);
            sl = _classLine;    /* Rescanner */
            goto restart;
        }
    }

    /* result -10 means restart subroutine */
    if (result == -10) {
        delay(0);
        sl = (SubroutineLine *)((byte *)sub + sub->first);
        goto restart;
    }

    /* the two modes are restored crossed, as AGOS does */
    _codePtr = old_code_ptr;
    _currentLine = old_currentLine;
    _currentTable = old_currentTable;
    _classLine = old_classLine;
    _classMask = old_classMask;
    _classMode1 = old_classMode2;
    _classMode2 = old_classMode1;
    _findNextPtr = NULL;

    _recursionDepth--;
    return result;
}

int startSubroutineEx(Subroutine *sub)
{
    return startSubroutine(sub);
}

bool checkIfToRunSubroutineLine(SubroutineLine *sl, Subroutine *sub)
{
    if (sub->id) {
        return true;
    }

    if (sl->verb != -1 && sl->verb != _scriptVerb &&
            (sl->verb != -2 || _scriptVerb != -1)) {
        return false;
    }

    if (sl->noun1 != -1 && sl->noun1 != _scriptNoun1 &&
            (sl->noun1 != -2 || _scriptNoun1 != -1)) {
        return false;
    }

    if (sl->noun2 != -1 && sl->noun2 != _scriptNoun2 &&
            (sl->noun2 != -2 || _scriptNoun2 != -1)) {
        return false;
    }

    return true;
}

void readSubroutineBlock(Stream *in)
{
    while (stream_readUint16BE(in) == 0) {
        readSubroutine(in, createSubroutine(stream_readUint16BE(in)));
    }
}

void readSubroutine(Stream *in, Subroutine *sub)
{
    while (stream_readUint16BE(in) == 0) {
        readSubroutineLine(in, createSubroutineLine(sub, 0xFFFF), sub);
    }
}

void readSubroutineLine(Stream *in, SubroutineLine *sl, Subroutine *sub)
{
    /* static rather than on the stack, as AGOS has it: tables load
     * deep in the scripts' recursion, and this is never re-entered */
    static byte line_buffer[2048];
    byte *q = line_buffer;
    int size;

    if (sub->id == 0) {
        sl->verb = stream_readUint16BE(in);
        sl->noun1 = stream_readUint16BE(in);
        sl->noun2 = stream_readUint16BE(in);
    }

    while ((*q = stream_readByte(in)) != 0xFF) {
        if (*q == 87) {
            stream_readUint16BE(in);
        } else {
            q = readSingleOpcode(in, q);
        }
    }

    size = (q - line_buffer + 2);
    memcpy(allocateTable(size), line_buffer, size);
}

byte *readSingleOpcode(Stream *in, byte *ptr)
{
    int i, l;
    const char *stringPtr;
    uint16 opcode, val;

    const char *const *table;

    if (getFeatures() & GF_TALKIE)
        table = opcodeArgTable_simon1talkie;
    else
        table = opcodeArgTable_simon1dos;

    i = 0;
    opcode = *ptr++;

    stringPtr = table[opcode];
    if (!stringPtr) {
        error("Unable to locate opcode table. Perhaps you are using the wrong game target?");
    }

    for (;;) {
        if (stringPtr[i] == ' ') {
            return ptr;
        }

        l = stringPtr[i++];

        switch (l) {
        case 'F':
        case 'N':
        case 'S':
        case 'a':
        case 'n':
        case 'p':
        case 'v':
        case '3':
            val = stream_readUint16BE(in);
            write_be16(ptr, val);
            ptr += 2;
            break;

        case 'B':
            *ptr++ = stream_readByte(in);
            if (ptr[-1] == 0xFF) {
                *ptr++ = stream_readByte(in);
            }
            break;

        case 'I':
            val = stream_readUint16BE(in);
            switch (val) {
            case 1:
                val = 0xFFFF;
                break;
            case 3:
                val = 0xFFFD;
                break;
            case 5:
                val = 0xFFFB;
                break;
            case 7:
                val = 0xFFF9;
                break;
            case 9:
                val = 0xFFF7;
                break;
            default:
                val = fileReadItemID(in);
                break;
            }
            write_be16(ptr, val);
            ptr += 2;
            break;

        case 'T':
            val = stream_readUint16BE(in);
            switch (val) {
            case 0:
                val = 0xFFFF;
                break;
            case 3:
                val = 0xFFFD;
                break;
            default:
                val = (uint16)stream_readUint32BE(in);
                break;
            }
            write_be16(ptr, val);
            ptr += 2;
            break;
        default:
            error("readSingleOpcode: Bad cmd table entry %c", l);
        }
    }
}
