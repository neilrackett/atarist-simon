/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * script.c: the script interpreter. runScript, the readers of a line's
 * arguments, the variables, the bit flags, and the helpers the opcodes
 * share for syncs, animations and the items a script names. From
 * script.cpp, with getNextItemPtr and its kind from items.cpp, the bit
 * flags from vga.cpp and scriptMouseOff from script_s1.cpp. The opcodes
 * themselves are in opcodes.c.
 */

#include "agos.h"

/* --- the condition and the return of the line running ------------------ */

void setScriptCondition(bool cond)
{
    _runScriptCondition[_recursionDepth] = cond;
}

bool getScriptCondition(void)
{
    return _runScriptCondition[_recursionDepth];
}

void setScriptReturn(int ret)
{
    _runScriptReturn[_recursionDepth] = ret;
}

int getScriptReturn(void)
{
    return _runScriptReturn[_recursionDepth];
}

/* --- reading the script --------------------------------------------------- */

byte getByte(void)
{
    return *_codePtr++;
}

int getNextWord(void)
{
    int16 a = (int16)read_be16(_codePtr);
    _codePtr += 2;
    return a;
}

uint getNextStringID(void)
{
    return (uint16)getNextWord();
}

uint getVarOrByte(void)
{
    uint a = *_codePtr++;
    if (a != 255) {
        return a;
    }
    return readVariable(*_codePtr++);
}

uint getVarOrWord(void)
{
    uint a = read_be16(_codePtr);
    _codePtr += 2;
    if (a >= 30000 && a < 30512) {
        return readVariable(a - 30000);
    }
    return a;
}

uint getVarWrapper(void)
{
    return getVarOrByte();
}

uint getNextVarContents(void)
{
    return (uint16)readVariable(getVarWrapper());
}

/* An int16 widened to a uint, negative values and all, as AGOS has it */
uint readVariable(uint16 variable)
{
    if (variable >= _numVars) {
        error("readVariable: Variable %d out of range", variable);
    }

    return _variableArray[variable];
}

void writeNextVarContents(uint16 contents)
{
    writeVariable(getVarWrapper(), contents);
}

void writeVariable(uint16 variable, uint16 contents)
{
    if (variable >= _numVars) {
        error("writeVariable: Variable %d out of range", variable);
    }

    _variableArray[variable] = contents;
}

/* --- the items a script names (items.cpp) ------------------------------- */

Item *getNextItemPtr(void)
{
    int a = getNextWord();
    switch (a) {
    case -1:
        return _subjectItem;
    case -3:
        return _objectItem;
    case -5:
        return me();
    case -7:
        return actor();
    case -9:
        return derefItem(me()->parent);
    default:
        return derefItem(a);
    }
}

Item *getNextItemPtrStrange(void)
{
    int a = getNextWord();
    switch (a) {
    case -1:
        return _subjectItem;
    case -3:
        return _objectItem;
    case -5:
        return _dummyItem2;
    case -7:
        return NULL;
    case -9:
        return _dummyItem3;
    default:
        return derefItem(a);
    }
}

uint getNextItemID(void)
{
    int a = getNextWord();
    switch (a) {
    case -1:
        return itemPtrToID(_subjectItem);
    case -3:
        return itemPtrToID(_objectItem);
    case -5:
        return 1;                   /* getItem1ID() */
    case -7:
        return 0;
    case -9:
        return me()->parent;
    default:
        return a;
    }
}

/* --- the interpreter ------------------------------------------------------ */

int runScript(void)
{
    bool flag;

    if (shouldQuit()) {
        return 1;
    }

    do {
        if (debugChannelSet(kDebugOpcode)) {
            dumpOpcode(_codePtr);
        }

        _opcode = getByte();
        if (_opcode == 0xFF) {
            return 0;
        }

        if (_runScriptReturn1) {
            return 1;
        }

        /* Invert condition? */
        flag = false;
        if (_opcode == 0) {
            flag = true;
            _opcode = getByte();
            if (_opcode == 0xFF) {
                return 0;
            }
        }

        setScriptCondition(true);
        setScriptReturn(0);

        if (_opcode > _numOpcodes) {
            error("Invalid opcode '%d' encountered", _opcode);
        }

        executeOpcode(_opcode);
    } while (getScriptCondition() != flag && !getScriptReturn() && !shouldQuit());

    return (shouldQuit()) ? 1 : getScriptReturn();
}

/* --- the bit flags (vga.cpp) --------------------------------------------- */

bool getBitFlag(uint bit)
{
    uint16 *bits = &_bitArray[bit / 16];
    return (*bits & (1 << (bit & 15))) != 0;
}

void setBitFlag(uint bit, bool value)
{
    uint16 *bits = &_bitArray[bit / 16];
    *bits = (*bits & ~(1 << (bit & 15))) | (value << (bit & 15));
}

/* --- helpers the opcodes share ------------------------------------------- */

static Child *nextSub(Child *sub, int16 key)
{
    Child *a = sub->next;
    while (a) {
        if (a->type == key) {
            return a;
        }
        a = a->next;
    }
    return NULL;
}

void synchChain(Item *i)
{
    SubChain *c = (SubChain *)findChildOfType(i, kChainType);
    while (c) {
        setItemState(derefItem(c->chChained), i->state);
        c = (SubChain *)nextSub((Child *)c, kChainType);
    }
}

/* AGOS points _vcPtr at a word on its stack, made big-endian by
 * to16Wrapper, for the VGA opcode to read as if from a script. Here the
 * word is written big-endian a byte at a time, and kept static so that
 * _vcPtr is never left pointing at a stack that has gone. */
void sendSync(uint a)
{
    static byte id[2];

    write_be16(id, (uint16)a);
    _videoLockOut |= 0x8000;
    _vcPtr = id;
    vc15_sync();
    _videoLockOut &= ~0x8000;
}

void stopAnimate(uint16 a)
{
    static byte b[2];

    write_be16(b, a);
    _videoLockOut |= 0x8000;
    _vcPtr = b;
    vc60_stopAnimation();
    _videoLockOut &= ~0x8000;
}

void waitForSync(uint a)
{
    const uint maxCount = 1000;

    if ((getFeatures() & GF_TALKIE) && a != 200) {
        uint16 tmp = _lastVgaWaitFor;
        _lastVgaWaitFor = 0;
        if (tmp == a) {
            return;
        }
    }

    _vgaWaitFor = a;
    _syncCount = 0;
    _exitCutscene = false;
    _rightButtonDown = false;

    while (_vgaWaitFor != 0 && !shouldQuit()) {
        if (_rightButtonDown) {
            if (_vgaWaitFor == 200 && !getBitFlag(14)) {
                skipSpeech();
                break;
            }
        }
        if (_exitCutscene) {
            if (getBitFlag(9)) {
                endCutscene();
                break;
            }
        }
        processSpecialKeys();

        if (_syncCount >= maxCount) {
            warning("waitForSync: wait timed out");
            break;
        }

        delay(1);
    }
}

/* script_s1.cpp */
void scriptMouseOff(void)
{
    _videoLockOut |= 0x8000;
    vc34_setMouseOff();
    _videoLockOut &= ~0x8000;
}
