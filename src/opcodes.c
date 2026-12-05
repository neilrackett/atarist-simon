/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * opcodes.c: Simon 1's script opcodes, the table of them and the
 * dispatch. The table is AGOSEngine_Simon1's (script_s1.cpp); the
 * opcodes are each in the version Simon 1 runs: the common ones from
 * script.cpp, then Elvira 1's (script_e1.cpp), Elvira 2's
 * (script_e2.cpp), Waxworks's (script_ww.cpp) and Simon 1's own
 * (script_s1.cpp).
 */

#include <stdio.h>

#include "agos.h"
#include "config.h"
#include "sys.h"

/* Engine::quitGame: the engine is asked to quit, and shouldQuit()
 * says so from then on */
static void quitGame(void)
{
    _quitRequested = true;
}

/* Common's ABS, for an int16: the result is an int16 too */
static inline int16 abs16(int16 x)
{
    return (x >= 0) ? x : -x;
}

/* --- the table (script_s1.cpp) ------------------------------------------ */

static const OpcodeProc opcodes[] = {
    /* 00 */
    o_invalid,
    o_at,
    o_notAt,
    o_invalid,
    /* 04 */
    o_invalid,
    o_carried,
    o_notCarried,
    o_isAt,
    /* 08 */
    o_invalid,
    o_invalid,
    o_invalid,
    o_zero,
    /* 12 */
    o_notZero,
    o_eq,
    o_notEq,
    o_gt,
    /* 16 */
    o_lt,
    o_eqf,
    o_notEqf,
    o_ltf,
    /* 20 */
    o_gtf,
    o_invalid,
    o_invalid,
    o_chance,
    /* 24 */
    o_invalid,
    o_isRoom,
    o_isObject,
    o_state,
    /* 28 */
    o_oflag,
    o_invalid,
    o_invalid,
    o_destroy,
    /* 32 */
    o_invalid,
    o_place,
    o_invalid,
    o_invalid,
    /* 36 */
    o_copyff,
    o_invalid,
    o_invalid,
    o_invalid,
    /* 40 */
    o_invalid,
    o_clear,
    o_let,
    o_add,
    /* 44 */
    o_sub,
    o_addf,
    o_subf,
    o_mul,
    /* 48 */
    o_div,
    o_mulf,
    o_divf,
    o_mod,
    /* 52 */
    o_modf,
    o_random,
    o_invalid,
    o_goto,
    /* 56 */
    o_oset,
    o_oclear,
    o_putBy,
    o_inc,
    /* 60 */
    o_dec,
    o_setState,
    o_print,
    o_message,
    /* 64 */
    o_msg,
    oww_addTextBox,
    oww_setShortText,
    oww_setLongText,
    /* 68 */
    o_end,
    o_done,
    oww_printLongText,
    o_process,
    /* 72 */
    o_invalid,
    o_invalid,
    o_invalid,
    o_invalid,
    /* 76 */
    o_when,
    o_if1,
    o_if2,
    o_isCalled,
    /* 80 */
    o_is,
    o_invalid,
    o_debug,
    oe1_rescan,
    /* 84 */
    o_invalid,
    o_invalid,
    o_invalid,
    o_comment,
    /* 88 */
    o_haltAnimation,
    o_restartAnimation,
    o_getParent,
    o_getNext,
    /* 92 */
    o_getChildren,
    o_invalid,
    o_invalid,
    o_invalid,
    /* 96 */
    o_picture,
    o_loadZone,
    os1_animate,
    oe1_stopAnimate,
    /* 100 */
    o_killAnimate,
    o_defWindow,
    o_window,
    o_cls,
    /* 104 */
    o_closeWindow,
    o_invalid,
    o_invalid,
    o_addBox,
    /* 108 */
    o_delBox,
    o_enableBox,
    o_disableBox,
    o_moveBox,
    /* 112 */
    o_invalid,
    o_invalid,
    o_doIcons,
    o_isClass,
    /* 116 */
    o_setClass,
    o_unsetClass,
    o_invalid,
    o_waitSync,
    /* 120 */
    o_sync,
    o_defObj,
    o_invalid,
    o_invalid,
    /* 124 */
    o_invalid,
    o_here,
    o_doClassIcons,
    o_playTune,
    /* 128 */
    o_invalid,
    o_invalid,
    o_setAdjNoun,
    o_invalid,
    /* 132 */
    o_saveUserGame,
    o_loadUserGame,
    o_invalid,
    os1_pauseGame,
    /* 136 */
    o_copysf,
    o_restoreIcons,
    o_freezeZones,
    o_placeNoIcons,
    /* 140 */
    o_clearTimers,
    o_setDollar,
    o_isBox,
    oe2_doTable,
    /* 144 */
    o_invalid,
    o_invalid,
    o_invalid,
    o_invalid,
    /* 148 */
    o_invalid,
    o_invalid,
    o_invalid,
    oe2_storeItem,
    /* 152 */
    oe2_getItem,
    oe2_bSet,
    oe2_bClear,
    oe2_bZero,
    /* 156 */
    oe2_bNotZero,
    oe2_getOValue,
    oe2_setOValue,
    o_invalid,
    /* 160 */
    oe2_ink,
    os1_screenTextBox,
    os1_screenTextMsg,
    os1_playEffect,
    /* 164 */
    oe2_getDollar2,
    oe2_isAdjNoun,
    oe2_b2Set,
    oe2_b2Clear,
    /* 168 */
    oe2_b2Zero,
    oe2_b2NotZero,
    o_invalid,
    o_invalid,
    /* 172 */
    o_invalid,
    o_invalid,
    o_invalid,
    oww_lockZones,
    /* 176 */
    oww_unlockZones,
    os1_screenTextPObj,
    os1_getPathPosn,
    os1_scnTxtLongText,
    /* 180 */
    os1_mouseOn,
    os1_mouseOff,
    os1_loadBeard,
    os1_unloadBeard,
    /* 184 */
    os1_unloadZone,
    os1_loadStrings,
    os1_unfreezeZones,
    os1_specialFade,
};

void setupOpcodes(void)
{
    int i;

    for (i = 0; i < ARRAYSIZE(_opcodesSimon1); i++) {
        _opcodesSimon1[i] = (i < ARRAYSIZE(opcodes)) ? opcodes[i] : NULL;
    }
    _numOpcodes = 188;
}

void executeOpcode(int opcode)
{
    OpcodeProc op = _opcodesSimon1[opcode];
    op();
}

/* --- the common opcodes (script.cpp) ------------------------------------- */

void o_invalid(void)
{
    error("Invalid opcode %d", _opcode);
}

void o_at(void)
{
    /* 1: ptrA parent is */
    setScriptCondition(me()->parent == getNextItemID());
}

void o_notAt(void)
{
    /* 2: ptrA parent is not */
    setScriptCondition(me()->parent != getNextItemID());
}

void o_carried(void)
{
    /* 5: parent is 1 */
    setScriptCondition(getNextItemPtr()->parent == 1);     /* getItem1ID() */
}

void o_notCarried(void)
{
    /* 6: parent isnot 1 */
    setScriptCondition(getNextItemPtr()->parent != 1);     /* getItem1ID() */
}

void o_isAt(void)
{
    /* 7: parent is */
    Item *item = getNextItemPtr();
    setScriptCondition(item->parent == getNextItemID());
}

void o_zero(void)
{
    /* 11: is zero */
    setScriptCondition(getNextVarContents() == 0);
}

void o_notZero(void)
{
    /* 12: isnot zero */
    setScriptCondition(getNextVarContents() != 0);
}

void o_eq(void)
{
    /* 13: equal */
    uint tmp = getNextVarContents();
    uint tmp2 = getVarOrWord();

    setScriptCondition(tmp == tmp2);
}

void o_notEq(void)
{
    /* 14: not equal */
    uint tmp = getNextVarContents();
    setScriptCondition(tmp != getVarOrWord());
}

void o_gt(void)
{
    /* 15: is greater */
    int16 tmp1 = getNextVarContents();
    int16 tmp2 = getVarOrWord();
    setScriptCondition(tmp1 > tmp2);
}

void o_lt(void)
{
    /* 16: is less */
    int16 tmp1 = getNextVarContents();
    int16 tmp2 = getVarOrWord();
    setScriptCondition(tmp1 < tmp2);
}

void o_eqf(void)
{
    /* 17: is eq f */
    uint tmp = getNextVarContents();
    setScriptCondition(tmp == getNextVarContents());
}

void o_notEqf(void)
{
    /* 18: is not equal f */
    uint tmp = getNextVarContents();
    setScriptCondition(tmp != getNextVarContents());
}

void o_ltf(void)
{
    /* 19: is greater f */
    int16 tmp1 = getNextVarContents();
    int16 tmp2 = getNextVarContents();
    setScriptCondition(tmp1 < tmp2);
}

void o_gtf(void)
{
    /* 20: is less f */
    int16 tmp1 = getNextVarContents();
    int16 tmp2 = getNextVarContents();
    setScriptCondition(tmp1 > tmp2);
}

void o_chance(void)
{
    /* 23: chance */
    int16 a = getVarOrWord();

    if (a == 0) {
        setScriptCondition(false);
        return;
    }

    if (a == 100) {
        setScriptCondition(true);
        return;
    }

    a += _chanceModifier;

    if (a <= 0) {
        _chanceModifier = 0;
        setScriptCondition(false);
    } else if ((int16)getRandomNumber(99) < a) {
        if (_chanceModifier <= 0) {
            _chanceModifier -= 5;
        } else {
            _chanceModifier = 0;
        }
        setScriptCondition(true);
    } else {
        if (_chanceModifier >= 0) {
            _chanceModifier += 5;
        } else {
            _chanceModifier = 0;
        }
        setScriptCondition(false);
    }
}

void o_isRoom(void)
{
    /* 25: is room */
    setScriptCondition(isRoom(getNextItemPtr()));
}

void o_isObject(void)
{
    /* 26: is object */
    setScriptCondition(isObject(getNextItemPtr()));
}

void o_state(void)
{
    /* 27: item state is */
    Item *item = getNextItemPtr();
    setScriptCondition((uint)item->state == getVarOrWord());
}

void o_oflag(void)
{
    /* 28: item has prop */
    SubObject *subObject = (SubObject *)findChildOfType(getNextItemPtr(), kObjectType);
    uint num = getVarOrByte();
    setScriptCondition(subObject != NULL && (subObject->objectFlags & (1 << num)) != 0);
}

void o_destroy(void)
{
    /* 31: set no parent */
    setItemParent(getNextItemPtr(), NULL);
}

void o_place(void)
{
    /* 33: set item parent */
    Item *item = getNextItemPtr();
    setItemParent(item, getNextItemPtr());
}

void o_copyff(void)
{
    /* 36: copy var */
    uint value = getNextVarContents();
    writeNextVarContents(value);
}

void o_clear(void)
{
    /* 41: zero var */
    writeNextVarContents(0);
}

void o_let(void)
{
    /* 42: set var */
    uint var = getVarWrapper();
    uint value = getVarOrWord();

    writeVariable(var, value);
}

void o_add(void)
{
    /* 43: add */
    uint var = getVarWrapper();
    writeVariable(var, readVariable(var) + getVarOrWord());
}

void o_sub(void)
{
    /* 44: sub */
    uint var = getVarWrapper();
    writeVariable(var, readVariable(var) - getVarOrWord());
}

void o_addf(void)
{
    /* 45: add f */
    uint var = getVarWrapper();
    writeVariable(var, readVariable(var) + getNextVarContents());
}

void o_subf(void)
{
    /* 46: sub f */
    uint var = getVarWrapper();
    writeVariable(var, readVariable(var) - getNextVarContents());
}

/* The product is kept to its low 16 bits, all writeVariable keeps, so
 * the operands are 16-bit too: one mulu.w on a 68000 */
void o_mul(void)
{
    /* 47: mul */
    uint var = getVarWrapper();
    writeVariable(var, (uint)(uint16)readVariable(var) * (uint16)getVarOrWord());
}

void o_div(void)
{
    /* 48: div */
    uint var = getVarWrapper();
    int value = getVarOrWord();
    if (value == 0) {
        error("o_div: Division by zero");
    }
    writeVariable(var, readVariable(var) / value);
}

void o_mulf(void)
{
    /* 49: mul f */
    uint var = getVarWrapper();
    writeVariable(var, (uint)(uint16)readVariable(var) * (uint16)getNextVarContents());
}

void o_divf(void)
{
    /* 50: div f */
    uint var = getVarWrapper();
    int value = getNextVarContents();
    if (value == 0) {
        error("o_divf: Division by zero");
    }
    writeVariable(var, readVariable(var) / value);
}

void o_mod(void)
{
    /* 51: mod */
    uint var = getVarWrapper();
    int value = getVarOrWord();
    if (value == 0) {
        error("o_mod: Division by zero");
    }
    writeVariable(var, readVariable(var) % value);
}

void o_modf(void)
{
    /* 52: mod f */
    uint var = getVarWrapper();
    int value = getNextVarContents();
    if (value == 0) {
        error("o_modf: Division by zero");
    }
    writeVariable(var, readVariable(var) % value);
}

void o_random(void)
{
    /* 53: random */
    uint var = getVarWrapper();
    uint value = (uint16)getVarOrWord();
    writeVariable(var, getRandomNumber(value - 1));
}

void o_goto(void)
{
    /* 55: set itemA parent */
    uint item = getNextItemID();
    setItemParent(me(), _itemArrayPtr[item]);
}

void o_oset(void)
{
    /* 56: set child2 fr bit */
    SubObject *subObject = (SubObject *)findChildOfType(getNextItemPtr(), kObjectType);
    int value = getVarOrByte();
    if (subObject != NULL && value >= 16) {
        subObject->objectFlags |= (1 << value);
    }
}

void o_oclear(void)
{
    /* 57: clear child2 fr bit */
    SubObject *subObject = (SubObject *)findChildOfType(getNextItemPtr(), kObjectType);
    int value = getVarOrByte();
    if (subObject != NULL && value >= 16) {
        subObject->objectFlags &= ~(1 << value);
    }
}

void o_putBy(void)
{
    /* 58: make siblings */
    Item *item = getNextItemPtr();
    setItemParent(item, derefItem(getNextItemPtr()->parent));
}

void o_inc(void)
{
    /* 59: item inc state */
    Item *item = getNextItemPtr();
    if (item->state <= 30000) {
        setItemState(item, item->state + 1);
        synchChain(item);
    }
}

void o_dec(void)
{
    /* 60: item dec state */
    Item *item = getNextItemPtr();
    if (item->state >= 0) {
        setItemState(item, item->state - 1);
        synchChain(item);
    }
}

void o_setState(void)
{
    /* 61: item set state */
    Item *item = getNextItemPtr();
    int value = getVarOrWord();
    if (value < 0) {
        value = 0;
    }
    if (value > 30000) {
        value = 30000;
    }
    setItemState(item, value);
    synchChain(item);
}

void o_print(void)
{
    /* 62: show int */
    showMessageFormat("%d", getNextVarContents());
}

void o_message(void)
{
    /* 63: show string nl */
    showMessageFormat("%s\n", (const char *)getStringPtrByID(getNextStringID(), false));
}

void o_msg(void)
{
    /* 64: show string */
    showMessageFormat("%s", (const char *)getStringPtrByID(getNextStringID(), false));
}

void o_end(void)
{
    /* 68: exit interpreter */
    quitGame();
    /* Make sure the quit event is processed immediately. */
    delay(0);
}

void o_done(void)
{
    /* 69: return 1 */
    setScriptReturn(1);
}

void o_process(void)
{
    /* 71: start subroutine */
    uint16 id = getVarOrWord();
    Subroutine *sub = getSubroutineByID(id);
    if (sub != NULL) {
        startSubroutine(sub);
    }
}

void o_when(void)
{
    /* 76: add timeout */
    uint16 timeout = getVarOrWord();
    addTimeEvent(timeout, getVarOrWord());
}

void o_if1(void)
{
    /* 77: has item minus 1 */
    setScriptCondition(_subjectItem != NULL);
}

void o_if2(void)
{
    /* 78: has item minus 3 */
    setScriptCondition(_objectItem != NULL);
}

void o_isCalled(void)
{
    /* 79: childstruct fr2 is */
    SubObject *subObject = (SubObject *)findChildOfType(getNextItemPtr(), kObjectType);
    uint stringId = getNextStringID();
    setScriptCondition((subObject != NULL) && subObject->objectName == stringId);
}

void o_is(void)
{
    /* 80: item equal */
    setScriptCondition(getNextItemPtr() == getNextItemPtr());
}

void o_debug(void)
{
    /* 82: debug opcode */
    getVarOrByte();
}

void o_comment(void)
{
    /* 87: comment */
    getNextStringID();
}

void o_haltAnimation(void)
{
    /* 88: stop animation */
    VgaTimerEntry *vte;

    _videoLockOut |= 0x10;

    vte = _vgaTimerList;
    while (vte->delay) {
        if (vte->type == ANIMATE_EVENT) {
            vte->delay += 10;
        }
        vte++;
    }

    _scrollCount = 0;
    _scrollFlag = 0;
}

void o_restartAnimation(void)
{
    /* 89: restart animation */
    _videoLockOut &= ~0x10;
}

void o_getParent(void)
{
    /* 90: set minusitem to parent */
    Item *i = getNextItemPtr();
    if (getVarOrByte() == 1) {
        _subjectItem = derefItem(i->parent);
    } else {
        _objectItem = derefItem(i->parent);
    }
}

void o_getNext(void)
{
    /* 91: set minusitem to next */
    Item *i = getNextItemPtr();
    if (getVarOrByte() == 1) {
        _subjectItem = derefItem(i->next);
    } else {
        _objectItem = derefItem(i->next);
    }
}

void o_getChildren(void)
{
    /* 92: set minusitem to child */
    Item *i = getNextItemPtr();
    if (getVarOrByte() == 1) {
        _subjectItem = derefItem(i->child);
    } else {
        _objectItem = derefItem(i->child);
    }
}

void o_picture(void)
{
    /* 96 */
    uint vga_res = getVarOrWord();
    uint mode = getVarOrByte();

    /* WORKAROUND: For a script bug in the Amiga AGA/CD32 versions
     * When selecting locations on the magical map, the script looks
     * for vga_res 12701, but only vga_res 12700 exists. */
    if (getPlatform() == kPlatformAmiga && vga_res == 12701) {
        return;
    }

    if (mode == 4 && config.profile) {
        /* a room's picture, in window 4: what the tests wait on */
        sys_log("SIMON:room %u", vga_res);
    }
    setWindowImageEx(mode, vga_res);
}

void o_loadZone(void)
{
    /* 97: load zone */
    uint vga_res = getVarOrWord();

    _videoLockOut |= 0x80;

    loadZone(vga_res, true);

    _videoLockOut &= ~0x80;
}

void o_killAnimate(void)
{
    /* 100: kill animations */
    _videoLockOut |= 0x8000;
    vc27_resetSprite();
    _videoLockOut &= ~0x8000;
}

void o_defWindow(void)
{
    /* 101: define window */
    uint num = getVarOrByte();
    uint x = getVarOrWord();
    uint y = getVarOrWord();
    uint w = getVarOrWord();
    uint h = getVarOrWord();
    uint flags = getVarOrWord();
    uint color = getVarOrWord();

    uint fillColor, textColor;
    fillColor = color;
    textColor = 0;

    num &= 7;

    if (_windowArray[num]) {
        closeWindow(num);
    }

    _windowArray[num] = openWindow(x, y, w, h, flags, fillColor, textColor);

    if (num == _curWindow) {
        _textWindow = _windowArray[num];
        justifyStart();
    }
}

void o_window(void)
{
    /* 102 */
    changeWindow(getVarOrByte() & 7);
}

void o_cls(void)
{
    /* 103 */
    mouseOff();
    removeIconArray(_curWindow);
    showMessageFormat("\x0C");
    mouseOn();
}

void o_closeWindow(void)
{
    /* 104 */
    closeWindow(getVarOrByte() & 7);
}

void o_addBox(void)
{
    /* 107: add item box */
    uint flags = 0;
    uint id = getVarOrWord();
    uint params = id / 1000;
    uint x, y, w, h, verb;
    Item *item;

    id = id % 1000;

    if (params & 1) {
        flags |= kBFInvertTouch;
    }
    if (params & 2) {
        flags |= kBFNoTouchName;
    }
    if (params & 4) {
        flags |= kBFBoxItem;
    }
    if (params & 8) {
        flags |= kBFTextBox;
    }
    if (params & 16) {
        flags |= kBFDragBox;
    }

    x = getVarOrWord();
    y = getVarOrWord();
    w = getVarOrWord();
    h = getVarOrWord();
    item = getNextItemPtrStrange();
    verb = getVarOrWord();
    if (x >= 1000) {
        verb += 0x4000;
        x -= 1000;
    }
    defineBox(id, x, y, w, h, flags, verb, item);
}

void o_delBox(void)
{
    /* 108: delete box */
    undefineBox(getVarOrWord());
}

void o_enableBox(void)
{
    /* 109: enable box */
    enableBox(getVarOrWord());
}

void o_disableBox(void)
{
    /* 110: set hitarea bit 0x40 */
    disableBox(getVarOrWord());
}

void o_moveBox(void)
{
    /* 111: set hitarea xy */
    uint hitarea_id = getVarOrWord();
    uint x = getVarOrWord();
    uint y = getVarOrWord();
    moveBox(hitarea_id, x, y);
}

void o_doIcons(void)
{
    /* 114 */
    Item *item = getNextItemPtr();
    uint num = getVarOrByte();
    mouseOff();
    drawIconArray(num, item, 0, 0);
    mouseOn();
}

void o_isClass(void)
{
    /* 115: item has flag */
    Item *item = getNextItemPtr();
    setScriptCondition((item->classFlags & (1 << getVarOrByte())) != 0);
}

void o_setClass(void)
{
    /* 116: item set flag */
    Item *item = getNextItemPtr();
    item->classFlags |= (1 << getVarOrByte());
}

void o_unsetClass(void)
{
    /* 117: item clear flag */
    Item *item = getNextItemPtr();
    item->classFlags &= ~(1 << getVarOrByte());
}

void o_waitSync(void)
{
    /* 119: wait vga */
    uint var = getVarOrWord();
    _scriptVar2 = (var == 200);

    if (var != 200 || !_skipVgaWait) {
        waitForSync(var);
    }
    _skipVgaWait = false;
}

void o_sync(void)
{
    /* 120: sync */
    sendSync(getVarOrWord());
}

void o_defObj(void)
{
    /* 121: set vga item */
    uint slot = getVarOrByte();
    _objectArray[slot] = getNextItemPtr();
}

void o_here(void)
{
    /* 125: item is sibling with item 1 */
    Item *item = getNextItemPtr();
    setScriptCondition(me()->parent == item->parent);
}

void o_doClassIcons(void)
{
    /* 126: do class icons */
    Item *item = getNextItemPtr();
    uint num = getVarOrByte();
    uint a = getVarOrByte();

    mouseOff();
    drawIconArray(num, item, 0, 1 << a);
    mouseOn();
}

void o_playTune(void)
{
    /* 127: play tune */
    uint16 music = getVarOrWord();
    uint16 track = getVarOrWord();

    if (music != _lastMusicPlayed) {
        _lastMusicPlayed = music;
        playMusic(music, track);
    }
}

void o_setAdjNoun(void)
{
    /* 130: set adj noun */
    uint var = getVarOrByte();
    if (var == 1) {
        _scriptAdj1 = getNextWord();
        _scriptNoun1 = getNextWord();
    } else {
        _scriptAdj2 = getNextWord();
        _scriptNoun2 = getNextWord();
    }
}

/* AGOS also turns the virtual keyboard on and the keymapper's shortcuts
 * off around the save and load screens; there are neither here */
/* AGOS's enterSaveLoadScreen: the game's keys off while a name is
 * typed, so P, S, M and the rest go into it */
void o_saveUserGame(void)
{
    /* 132: save user game */
    setGameKeymapEnabled(false);
    userGame(false);
    setGameKeymapEnabled(true);
}

void o_loadUserGame(void)
{
    /* 133: load user game */
    setGameKeymapEnabled(false);
    userGame(true);
    setGameKeymapEnabled(true);
}

void o_copysf(void)
{
    /* 136: set var to item unk3 */
    Item *item = getNextItemPtr();
    writeNextVarContents(item->state);
}

void o_restoreIcons(void)
{
    /* 137 */
    uint num = getVarOrByte();
    WindowBlock *window = _windowArray[num & 7];
    if (window->iconPtr) {
        drawIconArray(num, window->iconPtr->itemRef, window->iconPtr->line, window->iconPtr->classMask);
    }
}

/* the floppy's copy protection, skipped as AGOS skips it: the talkie
 * has none */
void o_freezeZones(void)
{
    /* 138: freeze zones */
    freezeBottom();

    if (!_copyProtection && !(getFeatures() & GF_TALKIE) && _currentTable) {
        if (_currentTable->id == 2924) {
            _variableArray[134] = 3;
            _variableArray[135] = 3;
            setBitFlag(135, 1);
            setScriptCondition(0);
        }
    }
}

void o_placeNoIcons(void)
{
    /* 139: set parent special */
    Item *item = getNextItemPtr();
    _noParentNotify = true;
    setItemParent(item, getNextItemPtr());
    _noParentNotify = false;
}

void o_clearTimers(void)
{
    /* 140: clear timers */
    killAllTimers();

    addTimeEvent(3, 160);
}

void o_setDollar(void)
{
    /* 141: set m1 to m3 */
    uint which = getVarOrByte();
    Item *item = getNextItemPtr();
    if (which == 1) {
        _subjectItem = item;
    } else {
        _objectItem = item;
    }
}

void o_isBox(void)
{
    /* 142: is box dead */
    setScriptCondition(isBoxDead(getVarOrWord()));
}

/* --- Elvira 1's (script_e1.cpp) ------------------------------------------ */

void oe1_rescan(void)
{
    /* 164: restart subroutine */
    setScriptReturn(-10);
}

void oe1_stopAnimate(void)
{
    /* 227: stop animate */
    stopAnimate(getVarOrWord());
}

/* --- Elvira 2's (script_e2.cpp) ------------------------------------------ */

void oe2_doTable(void)
{
    /* 143: start item sub */
    Item *i = getNextItemPtr();

    SubRoom *r = (SubRoom *)findChildOfType(i, kRoomType);
    if (r != NULL) {
        Subroutine *sub = getSubroutineByID(r->subroutine_id);
        if (sub) {
            startSubroutine(sub);
            return;
        }
    }
}

void oe2_storeItem(void)
{
    /* 151: set array6 to item */
    uint var = getVarOrByte();
    Item *item = getNextItemPtr();
    _itemStore[var] = item;
}

void oe2_getItem(void)
{
    /* 152: set m1 to m3 to array 6 */
    Item *item = _itemStore[getVarOrByte()];
    uint var = getVarOrByte();
    if (var == 1) {
        _subjectItem = item;
    } else {
        _objectItem = item;
    }
}

void oe2_bSet(void)
{
    /* 153: set bit */
    setBitFlag(getVarWrapper(), true);
}

void oe2_bClear(void)
{
    /* 154: clear bit */
    setBitFlag(getVarWrapper(), false);
}

void oe2_bZero(void)
{
    /* 155: is bit clear */
    setScriptCondition(!getBitFlag(getVarWrapper()));
}

void oe2_bNotZero(void)
{
    /* 156: is bit set */
    uint bit = getVarWrapper();

    /* WORKAROUND: Enable copy protection again, in cracked version. */
    if (_currentTable && _currentTable->id == 2962 && bit == 63) {
        bit = 50;
    }

    setScriptCondition(getBitFlag(bit));
}

void oe2_getOValue(void)
{
    /* 157: get item int prop */
    Item *item = getNextItemPtr();
    SubObject *subObject = (SubObject *)findChildOfType(item, kObjectType);
    uint prop = getVarOrByte();

    if (subObject != NULL && (subObject->objectFlags & (1 << prop)) && prop < 16) {
        uint offs = getOffsetOfChild2Param(subObject, 1 << prop);
        writeNextVarContents(subObject->objectFlagValue[offs]);
    } else {
        writeNextVarContents(0);
    }
}

void oe2_setOValue(void)
{
    /* 158: set item prop */
    Item *item = getNextItemPtr();
    SubObject *subObject = (SubObject *)findChildOfType(item, kObjectType);
    uint prop = getVarOrByte();
    int value = getVarOrWord();

    if (subObject != NULL && (subObject->objectFlags & (1 << prop)) && prop < 16) {
        uint offs = getOffsetOfChild2Param(subObject, 1 << prop);
        subObject->objectFlagValue[offs] = value;
    }
}

void oe2_ink(void)
{
    /* 160 */
    setTextColor(getVarOrByte());
}

void oe2_getDollar2(void)
{
    /* 175 */
    _showPreposition = true;

    setup_cond_c_helper();

    _objectItem = _hitAreaObjectItem;

    if (_objectItem == _dummyItem2) {
        _objectItem = me();
    }

    if (_objectItem == _dummyItem3) {
        _objectItem = derefItem(me()->parent);
    }

    if (_objectItem != NULL) {
        _scriptNoun2 = _objectItem->noun;
        _scriptAdj2 = _objectItem->adjective;
    } else {
        _scriptNoun2 = -1;
        _scriptAdj2 = -1;
    }

    _showPreposition = false;
}

void oe2_isAdjNoun(void)
{
    /* 179: item unk1 unk2 is */
    Item *item = getNextItemPtr();
    int16 a = getNextWord();
    int16 n = getNextWord();

    if (item == NULL) {
        error("oe2_isAdjNoun: no item");    /* assert(item) */
    }
    setScriptCondition(item->adjective == a && item->noun == n);
}

void oe2_b2Set(void)
{
    /* 180: set bit2 */
    uint bit = getVarOrByte();
    _bitArrayTwo[bit / 16] |= (1 << (bit & 15));
}

void oe2_b2Clear(void)
{
    /* 181: clear bit2 */
    uint bit = getVarOrByte();
    _bitArrayTwo[bit / 16] &= ~(1 << (bit & 15));
}

void oe2_b2Zero(void)
{
    /* 182: is bit2 clear */
    uint bit = getVarOrByte();
    setScriptCondition((_bitArrayTwo[bit / 16] & (1 << (bit & 15))) == 0);
}

void oe2_b2NotZero(void)
{
    /* 183: is bit2 set */
    uint bit = getVarOrByte();
    setScriptCondition((_bitArrayTwo[bit / 16] & (1 << (bit & 15))) != 0);
}

/* --- Waxworks's (script_ww.cpp) ------------------------------------------ */

void oww_addTextBox(void)
{
    /* 65: add hit area */
    uint id = getVarOrWord();
    uint x = getVarOrWord();
    uint y = getVarOrWord();
    uint w = getVarOrWord();
    uint h = getVarOrWord();
    uint number = getVarOrByte();
    if (number < _numTextBoxes) {
        defineBox(id, x, y, w, h, (number << 8) + 129, 208, _dummyItem2);
    }
}

void oww_setShortText(void)
{
    /* 66: set item name */
    uint var = getVarOrByte();
    uint stringId = getNextStringID();
    if (var < _numTextBoxes) {
        _shortText[var] = stringId;
    }
}

void oww_setLongText(void)
{
    /* 67: set item description */
    uint var = getVarOrByte();
    uint stringId = getNextStringID();
    if (getFeatures() & GF_TALKIE) {
        uint speechId = getNextWord();
        if (var < _numTextBoxes) {
            _longText[var] = stringId;
            _longSound[var] = speechId;
        }
    } else {
        if (var < _numTextBoxes) {
            _longText[var] = stringId;
        }
    }
}

void oww_printLongText(void)
{
    /* 70: show string from array */
    const char *str = (const char *)getStringPtrByID(_longText[getVarOrByte()], false);
    showMessageFormat("%s\n", str);
}

void oww_lockZones(void)
{
    /* 189: lock zone */
    _vgaMemBase = _vgaMemPtr;
}

void oww_unlockZones(void)
{
    /* 190: unlock zone */
    _vgaMemPtr = _vgaFrozenBase;
    _vgaMemBase = _vgaFrozenBase;
}

/* --- Simon 1's own (script_s1.cpp) --------------------------------------- */

void os1_animate(void)
{
    /* 98: animate */
    uint16 vgaSpriteId = getVarOrWord();
    uint16 windowNum = getVarOrByte();
    int16 x = getVarOrWord();
    int16 y = getVarOrWord();
    uint16 palette = (getVarOrWord() & 15);

    if ((getFeatures() & GF_TALKIE) && vgaSpriteId >= 400) {
        _lastVgaWaitFor = 0;
    }

    _videoLockOut |= 0x40;
    animate(windowNum, vgaSpriteId / 100, vgaSpriteId, x, y, palette, false);
    _videoLockOut &= ~0x40;
}

/* AGOS turns the virtual keyboard and the keymapper's yes and no on for
 * this; English's yes and no are Y and N */
void os1_pauseGame(void)
{
    /* 135: pause game */
    const uint16 keyYes = 'y', keyNo = 'n';

    while (!shouldQuit()) {
        delay(1);
        if (_keyPressed.keycode == keyYes || _action == kActionKeyYes) {
            quitGame();
        } else if (_keyPressed.keycode == keyNo || _action == kActionKeyNo) {
            break;
        }
    }

    _action = kActionNone;
}

void os1_screenTextBox(void)
{
    /* 161: setup text */
    TextLocation *tl = getTextLocation(getVarOrByte());

    tl->x = getVarOrWord();
    tl->y = getVarOrByte();
    tl->width = getVarOrWord();
}

void os1_screenTextMsg(void)
{
    /* 162: print string */
    uint vgaSpriteId = getVarOrByte();
    uint color = getVarOrByte();
    uint stringId = getNextStringID();
    const byte *stringPtr = NULL;
    uint speechId = 0;
    TextLocation *tl;

    if (stringId != 0xFFFF) {
        stringPtr = getStringPtrByID(stringId, false);
    }

    if (getFeatures() & GF_TALKIE) {
        speechId = (uint16)getNextWord();
    }

    tl = getTextLocation(vgaSpriteId);
    if (_speech && speechId != 0) {
        playSpeech(speechId, vgaSpriteId);
    }

    if (stringPtr != NULL && stringPtr[0] != 0 && (speechId == 0 || _subtitles || _speechText)) {
        printScreenText(vgaSpriteId, color, (const char *)stringPtr, tl->x, tl->y, tl->width);
    }
}

void os1_playEffect(void)
{
    /* 163: play sound */
    uint16 soundId = getVarOrWord();

    snd_playEffects(soundId);
}

void os1_screenTextPObj(void)
{
    /* 177: inventory descriptions */
    uint vgaSpriteId = getVarOrByte();
    uint color = getVarOrByte();

    SubObject *subObject = (SubObject *)findChildOfType(getNextItemPtr(), kObjectType);
    if (getFeatures() & GF_TALKIE) {
        if (subObject != NULL && (subObject->objectFlags & kOFVoice)) {
            uint offs = getOffsetOfChild2Param(subObject, kOFVoice);
            playSpeech(subObject->objectFlagValue[offs], vgaSpriteId);
        } else if (subObject != NULL && (subObject->objectFlags & kOFNumber)) {
            uint offs = getOffsetOfChild2Param(subObject, kOFNumber);
            playSpeech(subObject->objectFlagValue[offs] + 3550, vgaSpriteId);
        }
    }

    if (subObject != NULL && (subObject->objectFlags & kOFText) && (_subtitles || _speechText)) {
        const char *stringPtr = (const char *)getStringPtrByID(subObject->objectFlagValue[0], false);
        TextLocation *tl = getTextLocation(vgaSpriteId);
        char buf[256];

        if (subObject->objectFlags & kOFNumber) {
            snprintf(buf, sizeof(buf), "%d%s", subObject->objectFlagValue[getOffsetOfChild2Param(subObject, kOFNumber)], stringPtr);
            stringPtr = buf;
        }
        if (stringPtr != NULL && stringPtr[0] != 0) {
            printScreenText(vgaSpriteId, color, stringPtr, tl->x, tl->y, tl->width);
        }
    }
}

/* The path's points are words of the game's data, read a byte at a time
 * (readUint16Wrapper, big-endian in Simon 1). Divided and multiplied by
 * 4 only, unsigned: shifts. */
void os1_getPathPosn(void)
{
    /* 178: path find */
    uint x = getVarOrWord();
    uint y = getVarOrWord();
    uint var_1 = getVarOrByte();
    uint var_2 = getVarOrByte();

    const uint16 *p;
    uint i, j;
    uint prev_i;
    uint x_diff, y_diff;
    uint best_i = 0, best_j = 0, best_dist = 0xFFFFFFFF;
    uint maxPath = 20;

    int end = 999;
    prev_i = maxPath + 1 - readVariable(12);
    for (i = maxPath; i != 0; --i) {
        p = (const uint16 *)_pathFindArray[maxPath - i];
        if (!p) {
            continue;
        }
        for (j = 0; read_be16(&p[0]) != end; j++, p += 2) {
            x_diff = abs16((int16)(read_be16(&p[0]) - x));
            y_diff = abs16((int16)(read_be16(&p[1]) - 12 - y));

            if (x_diff < y_diff) {
                x_diff /= 4;
                y_diff *= 4;
            }
            x_diff += y_diff /= 4;

            if ((x_diff < best_dist) || ((x_diff == best_dist) && (prev_i == i))) {
                best_dist = x_diff;
                best_i = maxPath + 1 - i;
                best_j = j;
            }
        }
    }

    writeVariable(var_1, best_i);
    writeVariable(var_2, best_j);
}

void os1_scnTxtLongText(void)
{
    /* 179: conversation responses and room descriptions */
    uint vgaSpriteId = getVarOrByte();
    uint color = getVarOrByte();
    uint stringId = getVarOrByte();
    uint speechId = 0;
    TextLocation *tl;

    const char *stringPtr = (const char *)getStringPtrByID(_longText[stringId], false);
    if (getFeatures() & GF_TALKIE) {
        speechId = _longSound[stringId];
    }

    tl = getTextLocation(vgaSpriteId);

    if (_speech && speechId != 0) {
        playSpeech(speechId, vgaSpriteId);
    }
    if (stringPtr != NULL && stringPtr[0] != 0 && (_subtitles || _speechText)) {
        printScreenText(vgaSpriteId, color, stringPtr, tl->x, tl->y, tl->width);
    }
}

void os1_mouseOn(void)
{
    /* 180: force mouseOn */
    _mouseHideCount = 0;
}

void os1_mouseOff(void)
{
    /* 181: force mouseOff */
    scriptMouseOff();
}

void os1_loadBeard(void)
{
    /* 182: load beard */
    if (_beardLoaded == false) {
        _beardLoaded = true;
        _videoLockOut |= 0x8000;
        loadVGABeardFile(328);
        _videoLockOut &= ~0x8000;
    }
}

void os1_unloadBeard(void)
{
    /* 183: unload beard */
    if (_beardLoaded == true) {
        _beardLoaded = false;
        _videoLockOut |= 0x8000;
        loadVGABeardFile(23);
        _videoLockOut &= ~0x8000;
    }
}

void os1_unloadZone(void)
{
    /* 184: unload zone */
    uint a = getVarOrWord();
    VgaPointersEntry *vpe = &_vgaBufferPointers[a];

    vpe->sfxFile = NULL;
    vpe->vgaFile1 = NULL;
    vpe->vgaFile2 = NULL;
}

void os1_loadStrings(void)
{
    /* 185: load sound files */
    _soundFileId = getVarOrWord();
}

void os1_unfreezeZones(void)
{
    /* 186: freeze zone */
    unfreezeBottom();
}

void os1_specialFade(void)
{
    /* 187: fade to black */
    uint i;

    for (i = 32; i != 0; --i) {
        paletteFadeOut(_currentPalette, 32, 8);
        paletteFadeOut(_currentPalette + 3 * 48, 144, 8);
        paletteFadeOut(_currentPalette + 3 * 208, 48, 8);
        sys_set_palette(_currentPalette, 0, 256);
        delay(5);
    }

    memcpy(_displayPalette, _currentPalette, sizeof(_currentPalette));
}
