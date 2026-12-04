/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * vga.c: the VGA script interpreter, Simon 1's table of video opcodes
 * and their handlers, and the helpers they share. From vga.cpp,
 * vga_s1.cpp, vga_ww.cpp and vga_e2.cpp, folded to Simon 1's DOS CD.
 *
 * Simon 1's table is AGOSEngine's with AGOSEngine_Simon1's entries over
 * it. The handlers that table does not reach (Elvira 2's and Waxworks's)
 * are here too, as agos.h declares them, after the ones it does.
 */

#include "agos.h"
#include "sys.h"

#define VGA_ASSERT(c) do { if (!(c)) { assert_bounds(false, __FILE__, __LINE__); } } while (0)

/* WRITE_LE_UINT16, a byte at a time */
static inline void write_le16(void *p, uint16 v)
{
    byte *b = (byte *)p;
    b[0] = (byte)v;
    b[1] = (byte)(v >> 8);
}

/* --- the table (vga.cpp, vga_s1.cpp) --------------------------------- */

void setupVideoOpcodes(VgaOpcodeProc *op)
{
    /* AGOSEngine::setupVideoOpcodes */
    op[1] = vc1_fadeOut;
    op[2] = vc2_call;
    op[3] = vc3_loadSprite;
    op[4] = vc4_fadeIn;
    op[5] = vc5_ifEqual;
    op[6] = vc6_ifObjectHere;
    op[7] = vc7_ifObjectNotHere;
    op[8] = vc8_ifObjectIsAt;
    op[9] = vc9_ifObjectStateIs;
    op[10] = vc10_draw;
    op[12] = vc12_delay;
    op[13] = vc13_addToSpriteX;
    op[14] = vc14_addToSpriteY;
    op[15] = vc15_sync;
    op[16] = vc16_waitSync;
    op[18] = vc18_jump;
    op[20] = vc20_setRepeat;
    op[21] = vc21_endRepeat;
    op[23] = vc23_setPriority;
    op[24] = vc24_setSpriteXY;
    op[25] = vc25_halt_sprite;
    op[26] = vc26_setSubWindow;
    op[27] = vc27_resetSprite;
    op[29] = vc29_stopAllSounds;
    op[30] = vc30_setFrameRate;
    op[31] = vc31_setWindow;
    op[33] = vc33_setMouseOn;
    op[34] = vc34_setMouseOff;
    op[35] = vc35_clearWindow;
    op[36] = vc36_setWindowImage;
    op[38] = vc38_ifVarNotZero;
    op[39] = vc39_setVar;
    op[40] = vc40_scrollRight;
    op[41] = vc41_scrollLeft;
    op[42] = vc42_delayIfNotEQ;
    op[43] = vc43_ifBitSet;
    op[44] = vc44_ifBitClear;
    op[45] = vc45_setSpriteX;
    op[46] = vc46_setSpriteY;
    op[47] = vc47_addToVar;
    op[49] = vc49_setBit;
    op[50] = vc50_clearBit;
    op[51] = vc51_enableBox;
    op[52] = vc52_playSound;
    op[55] = vc55_moveBox;

    /* AGOSEngine_Simon1::setupVideoOpcodes */
    op[11] = vc11_clearPathFinder;
    op[17] = vc17_setPathfinderItem;
    op[22] = vc22_setPalette;
    op[32] = vc32_copyVar;
    op[37] = vc37_addToSpriteY;
    op[48] = vc48_setPathFinder;
    op[59] = vc59_ifSpeech;
    op[60] = vc60_stopAnimation;
    op[61] = vc61_setMaskImage;
    op[62] = vc62_fastFadeOut;
    op[63] = vc63_fastFadeIn;

    /* AGOSEngine_Simon1::setupGame sets this */
    _numVideoOpcodes = 64;
}

void setupVgaOpcodes(void)
{
    memset(_vga_opcode_table, 0, sizeof(_vga_opcode_table));
    setupVideoOpcodes(_vga_opcode_table);
}

/* --- the interpreter (vga.cpp) --------------------------------------- */

void runVgaScript(void)
{
    for (;;) {
        uint opcode;

        if (debugChannelSet(kDebugVGAOpcode)) {
            if (_vcPtr != (const byte *)&_vcGetOutOfCode) {
                debugN("%.5d %.5X: %5d %4d ", _vgaTickCounter, (unsigned int)(_vcPtr - _curVgaFile1), _vgaCurSpriteId, _vgaCurZoneNum);
                dumpVideoScript(_vcPtr, true);
            }
        }

        opcode = read_be16(_vcPtr);
        _vcPtr += 2;

        if (opcode == 0) {
            return;
        }

        if (opcode >= _numVideoOpcodes || !_vga_opcode_table[opcode]) {
            error("runVgaScript: Invalid VGA opcode '%d' encountered", (int)opcode);
        }

        _vga_opcode_table[opcode]();
    }
}

bool ifObjectHere(uint16 a)
{
    Item *item;

    CHECK_BOUNDS(a, _objectArray);

    item = _objectArray[a];
    if (item == NULL) {
        return true;
    }

    return me()->parent == item->parent;
}

bool ifObjectAt(uint16 a, uint16 b)
{
    Item *item_a, *item_b;

    CHECK_BOUNDS(a, _objectArray);
    CHECK_BOUNDS(b, _objectArray);

    item_a = _objectArray[a];
    item_b = _objectArray[b];

    if (item_a == NULL || item_b == NULL) {
        return true;
    }

    return derefItem(item_a->parent) == item_b;
}

bool ifObjectState(uint16 a, int16 b)
{
    Item *item;

    CHECK_BOUNDS(a, _objectArray);

    item = _objectArray[a];
    if (item == NULL) {
        return true;
    }
    return item->state == b;
}

void dirtyBackGround(void)
{
    AnimTable *animTable = _screenAnim1;
    while (animTable->srcPtr) {
        if (animTable->id == _vgaCurSpriteId && animTable->zoneNum == _vgaCurZoneNum) {
            animTable->windowNum |= 0x8000;
            break;
        }
        animTable++;
    }
}

VgaSprite *findCurSprite(void)
{
    VgaSprite *vsp = _vgaSprites;
    while (vsp->id) {
        if (vsp->id == _vgaCurSpriteId && vsp->zoneNum == _vgaCurZoneNum) {
            break;
        }
        vsp++;
    }
    return vsp;
}

bool isSpriteLoaded(uint16 id, uint16 zoneNum)
{
    VgaSprite *vsp = _vgaSprites;
    while (vsp->id) {
        if (vsp->id == id && vsp->zoneNum == zoneNum) {
            return true;
        }
        vsp++;
    }
    return false;
}

/* getBitFlag and setBitFlag, also vga.cpp's, are in script.c */

int vcReadVarOrWord(void)
{
    int16 var = (int16)vcReadNextWord(false);
    if (var < 0) {
        var = (int16)vcReadVar(-var);
    }
    return var;
}

/* readUint16Wrapper is READ_BE_UINT16 for every game but the Feeble
 * Files'. FROM_BE_16 swaps only on a little-endian machine, and nothing
 * Simon 1 runs passes forceLERead. */
uint vcReadNextWord(bool forceLERead)
{
    uint a;
    a = read_be16(_vcPtr);
    _vcPtr += 2;
    return a;
}

uint vcReadNextByte(void)
{
    return *_vcPtr++;
}

uint vcReadVar(uint var)
{
    VGA_ASSERT(var < _numVars);
    return (uint16)_variableArrayPtr[var];
}

void vcWriteVar(uint var, int16 value)
{
    VGA_ASSERT(var < _numVars);
    _variableArrayPtr[var] = value;
}

void vcSkipNextInstruction(void)
{
    static const byte opcodeParamLenSimon1[] = {
        0, 6,  2, 10, 6, 4, 2, 2,
        4, 4, 10,  0, 2, 2, 2, 2,
        2, 0,  2,  0, 4, 2, 4, 2,
        8, 0, 10,  0, 8, 0, 2, 2,
        4, 0,  0,  4, 4, 2, 2, 4,
        4, 4,  4,  2, 2, 2, 2, 4,
        0, 2,  2,  2, 2, 4, 6, 6,
        0, 0,  0,  0, 2, 6, 0, 0,
    };

    uint16 opcode;
    opcode = vcReadNextWord(false);
    _vcPtr += opcodeParamLenSimon1[opcode];

    if (debugChannelSet(kDebugVGAOpcode)) {
        debugN("; skipped\n");
    }
}

/* --- the commands (vga.cpp) ------------------------------------------ */

void vc1_fadeOut(void)
{
    /* dummy opcode */
    _vcPtr += 6;
}

void vc2_call(void)
{
    uint16 num;
    byte *old_file_1, *old_file_2;

    num = vcReadVarOrWord();

    old_file_1 = _curVgaFile1;
    old_file_2 = _curVgaFile2;

    setImage(num, true);

    _curVgaFile1 = old_file_1;
    _curVgaFile2 = old_file_2;
}

void vc3_loadSprite(void)
{
    uint16 windowNum, zoneNum, palette, vgaSpriteId;
    int16 x, y;
    byte *old_file_1;

    windowNum = vcReadNextWord(false);
    if (windowNum == 3) {
        _window3Flag = 1;
    }

    vgaSpriteId = vcReadNextWord(false);
    zoneNum = vgaSpriteId / 100;

    x = vcReadNextWord(false);
    y = vcReadNextWord(false);
    palette = vcReadNextWord(false);

    old_file_1 = _curVgaFile1;

    animate(windowNum, zoneNum, vgaSpriteId, x, y, palette, true);

    _curVgaFile1 = old_file_1;
}

void vc4_fadeIn(void)
{
    /* a dummy here: it fades only Personal Nightmare's day and night
     * palettes */
    _vcPtr += 6;
}

void vc5_ifEqual(void)
{
    uint16 var, value;

    var = vcReadNextWord(false);

    value = vcReadNextWord(false);
    if (vcReadVar(var) != value) {
        vcSkipNextInstruction();
    }
}

void vc6_ifObjectHere(void)
{
    if (!ifObjectHere(vcReadNextWord(false))) {
        vcSkipNextInstruction();
    }
}

void vc7_ifObjectNotHere(void)
{
    if (ifObjectHere(vcReadNextWord(false))) {
        vcSkipNextInstruction();
    }
}

void vc8_ifObjectIsAt(void)
{
    uint16 a = vcReadNextWord(false);
    uint16 b = vcReadNextWord(false);
    if (!ifObjectAt(a, b)) {
        vcSkipNextInstruction();
    }
}

void vc9_ifObjectStateIs(void)
{
    uint16 a = vcReadNextWord(false);
    uint16 b = vcReadNextWord(false);
    if (!ifObjectState(a, b)) {
        vcSkipNextInstruction();
    }
}

void vc10_draw(void)
{
    uint16 palette, x, y, flags;
    int16 image;

    image = (int16)vcReadNextWord(false);

    palette = _vcPtr[1];
    _vcPtr += 2;

    x = (int16)vcReadNextWord(false);
    y = (int16)vcReadNextWord(false);

    flags = vcReadNextWord(false);

    drawImage_init(image, palette, x, y, flags);
}

void checkOnStopTable(void)
{
    VgaSleepStruct *vfs = _onStopTable, *vfs_tmp;
    while (vfs->ident != 0) {
        if (vfs->ident == _vgaCurSpriteId) {
            VgaSprite *vsp = findCurSprite();
            animate(vsp->windowNum, vsp->zoneNum, vfs->id, vsp->x, vsp->y, vsp->palette, true);
            vfs_tmp = vfs;
            do {
                memcpy(vfs_tmp, vfs_tmp + 1, sizeof(VgaSleepStruct));
                vfs_tmp++;
            } while (vfs_tmp->ident != 0);
        } else {
            vfs++;
        }
    }
}

void vc12_delay(void)
{
    uint16 num;

    /* the low 16 bits of the product, as AGOS keeps; one mulu.w */
    num = (uint16)((uint16)vcReadVarOrWord() * (uint16)_frameCount);

    num += _vgaBaseDelay;

    addVgaEvent(num, ANIMATE_EVENT, _vcPtr, _vgaCurSpriteId, _vgaCurZoneNum);
    _vcPtr = (const byte *)&_vcGetOutOfCode;
}

void vc13_addToSpriteX(void)
{
    VgaSprite *vsp = findCurSprite();
    vsp->x += (int16)vcReadNextWord(false);

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc14_addToSpriteY(void)
{
    VgaSprite *vsp = findCurSprite();
    vsp->y += (int16)vcReadNextWord(false);

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc15_sync(void)
{
    VgaSleepStruct *vfs = _waitSyncTable, *vfs_tmp;
    uint16 id;

    id = vcReadNextWord(false);

    while (vfs->ident != 0) {
        if (vfs->ident == id) {
            addVgaEvent(_vgaBaseDelay, ANIMATE_EVENT, vfs->codePtr, vfs->id, vfs->zoneNum);
            vfs_tmp = vfs;
            do {
                memcpy(vfs_tmp, vfs_tmp + 1, sizeof(VgaSleepStruct));
                vfs_tmp++;
            } while (vfs_tmp->ident != 0);
        } else {
            vfs++;
        }
    }

    _lastVgaWaitFor = id;
    /* clear a wait event */
    if (id == _vgaWaitFor) {
        _vgaWaitFor = 0;
    }
}

void vc16_waitSync(void)
{
    VgaSleepStruct *vfs = _waitSyncTable;
    while (vfs->ident) {
        vfs++;
    }

    vfs->ident = vcReadNextWord(false);
    vfs->codePtr = _vcPtr;
    vfs->id = _vgaCurSpriteId;
    vfs->zoneNum = _vgaCurZoneNum;

    _vcPtr = (const byte *)&_vcGetOutOfCode;
}

void checkWaitEndTable(void)
{
    VgaSleepStruct *vfs = _waitEndTable, *vfs_tmp;
    while (vfs->ident != 0) {
        if (vfs->ident == _vgaCurSpriteId) {
            addVgaEvent(_vgaBaseDelay, ANIMATE_EVENT, vfs->codePtr, vfs->id, vfs->zoneNum);
            vfs_tmp = vfs;
            do {
                memcpy(vfs_tmp, vfs_tmp + 1, sizeof(VgaSleepStruct));
                vfs_tmp++;
            } while (vfs_tmp->ident != 0);
        } else {
            vfs++;
        }
    }
}

void vc18_jump(void)
{
    int16 offs = vcReadNextWord(false);
    _vcPtr += offs;
}

void vc20_setRepeat(void)
{
    /* Sets counter used by the endRepeat opcode below. */
    uint16 a = vcReadNextWord(false);
    write_le16((byte *)_vcPtr, a);
    _vcPtr += 2;
}

void vc21_endRepeat(void)
{
    int16 a = vcReadNextWord(false);
    const byte *tmp = _vcPtr + a;
    uint16 val;

    tmp += 4;

    val = read_le16(tmp);
    if (val != 0) {
        /* Decrement counter */
        write_le16((byte *)tmp, val - 1);
        _vcPtr = tmp + 2;
    }
}

void vc23_setPriority(void)
{
    VgaSprite *vsp = findCurSprite(), *vus2;
    uint16 pri = vcReadNextWord(false);
    VgaSprite bak;

    if (vsp->id == 0) {
        return;
    }

    memcpy(&bak, vsp, sizeof(bak));
    bak.priority = pri;
    bak.windowNum |= 0x8000;

    vus2 = vsp;

    if (vsp != _vgaSprites && pri < vsp[-1].priority) {
        do {
            vsp--;
        } while (vsp != _vgaSprites && pri < vsp[-1].priority);
        do {
            memcpy(vus2, vus2 - 1, sizeof(VgaSprite));
        } while (--vus2 != vsp);
        memcpy(vus2, &bak, sizeof(VgaSprite));
    } else if (vsp[1].id != 0 && pri >= vsp[1].priority) {
        do {
            vsp++;
        } while (vsp[1].id != 0 && pri >= vsp[1].priority);
        do {
            memcpy(vus2, vus2 + 1, sizeof(VgaSprite));
        } while (++vus2 != vsp);
        memcpy(vus2, &bak, sizeof(VgaSprite));
    } else {
        vsp->priority = pri;
    }
    _vgaSpriteChanged++;
}

void vc24_setSpriteXY(void)
{
    VgaSprite *vsp = findCurSprite();

    vsp->image = vcReadVarOrWord();

    vsp->x += (int16)vcReadNextWord(false);
    vsp->y += (int16)vcReadNextWord(false);
    vsp->flags = vcReadNextWord(false);

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc25_halt_sprite(void)
{
    VgaSprite *vsp;

    checkWaitEndTable();
    checkOnStopTable();

    vsp = findCurSprite();
    while (vsp->id != 0) {
        memcpy(vsp, vsp + 1, sizeof(VgaSprite));
        vsp++;
    }
    _vcPtr = (const byte *)&_vcGetOutOfCode;

    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc26_setSubWindow(void)
{
    uint16 *as = &_videoWindows[vcReadNextWord(false) * 4]; /* number */
    as[0] = vcReadNextWord(false); /* x */
    as[1] = vcReadNextWord(false); /* y */
    as[2] = vcReadNextWord(false); /* width */
    as[3] = vcReadNextWord(false); /* height */
}

void vc27_resetSprite(void)
{
    VgaSprite *vsp;
    VgaSleepStruct *vfs;
    VgaTimerEntry *vte, *vte2;

    _videoLockOut |= 8;

    _lastVgaWaitFor = 0;

    /* AGOS keeps a copy of sprite 100 here for Elvira 2's heart; in
     * Simon 1 there is none to put back */
    vsp = _vgaSprites;
    while (vsp->id) {
        vsp->id = 0;
        vsp++;
    }

    vfs = _waitEndTable;
    while (vfs->ident) {
        vfs->ident = 0;
        vfs++;
    }

    vfs = _waitSyncTable;
    while (vfs->ident) {
        vfs->ident = 0;
        vfs++;
    }

    vfs = _onStopTable;
    while (vfs->ident) {
        vfs->ident = 0;
        vfs++;
    }

    vte = _vgaTimerList;
    while (vte->delay) {
        /* Skip the animateSprites event in earlier games */
        if (vte->type == ANIMATE_INT) {
            vte++;
        } else {
            vte2 = vte;
            while (vte2->delay) {
                memcpy(vte2, vte2 + 1, sizeof(VgaTimerEntry));
                vte2++;
            }
        }
    }

    if (_videoLockOut & 0x20) {
        AnimTable *animTable = _screenAnim1;
        while (animTable->srcPtr) {
            animTable->srcPtr = NULL;
            animTable++;
        }
    }

    _videoLockOut &= ~8;
}

void vc29_stopAllSounds(void)
{
    snd_stopVoice();

    stopAllSfx();
}

void vc30_setFrameRate(void)
{
    _frameCount = vcReadNextWord(false);
}

void vc31_setWindow(void)
{
    _windowNum = vcReadNextWord(false);
}

void vc33_setMouseOn(void)
{
    if (_mouseHideCount != 0) {
        _mouseHideCount = 1;
        mouseOn();
    }
}

void vc34_setMouseOff(void)
{
    mouseOff();
    _mouseHideCount = 200;
    _leftButtonDown = false;
}

void clearVideoBackGround(uint16 num, uint16 color)
{
    const uint16 *vlut = &_videoWindows[num * 4];
    byte *dst = surfaceBasePtr(_backGroundBuf, vlut[0] * 16, vlut[1]);
    uint h;

    for (h = 0; h < vlut[3]; h++) {
        memset(dst, color, vlut[2] * 16);
        dst += _backGroundBuf->pitch;
    }
}

void clearVideoWindow(uint16 num, uint16 color)
{
    const uint16 *vlut;
    uint16 xoffs, yoffs, dstWidth;
    byte *dst;
    uint h;

    if (num != 4) {
        return;
    }

    vlut = &_videoWindows[num * 4];
    xoffs = (vlut[0] - _videoWindows[16]) * 16;
    yoffs = (vlut[1] - _videoWindows[17]);
    dstWidth = _videoWindows[18] * 16;
    /* TODO: Is there any known connection between dstWidth and the pitch
     * of the _window4BackScn Surface? If so, we might be able to pass
     * yoffs as proper y parameter to getBasePtr. */
    dst = surfaceBasePtr(_window4BackScn, xoffs, 0) + yoffs * dstWidth;

    setMoveRect(0, 0, vlut[2] * 16, vlut[3]);

    for (h = 0; h < vlut[3]; h++) {
        memset(dst, color, vlut[2] * 16);
        dst += dstWidth;
    }

    _window4Flag = 1;
}

void vc35_clearWindow(void)
{
    uint16 num = vcReadNextWord(false);
    uint16 color = vcReadNextWord(false);

    /* Clear video background */
    if (num != 4) {
        return;
    }

    /* Clear video window */
    clearVideoWindow(num, color);
    clearVideoBackGround(num, color);
    _vgaSpriteChanged++;
}

void vc36_setWindowImage(void)
{
    uint16 vga_res, windowNum;

    _displayFlag = 0;
    vga_res = vcReadNextWord(false);
    windowNum = vcReadNextWord(false);
    setWindowImage(windowNum, vga_res, false);
}

void vc38_ifVarNotZero(void)
{
    uint16 var;
    var = vcReadNextWord(false);

    if (vcReadVar(var) == 0) {
        vcSkipNextInstruction();
    }
}

void vc39_setVar(void)
{
    uint16 var;
    int16 value;
    var = vcReadNextWord(false);

    value = vcReadNextWord(false);
    vcWriteVar(var, value);
}

void vc40_scrollRight(void)
{
    uint16 var = vcReadNextWord(false);
    int16 value = vcReadVar(var) + vcReadNextWord(false);

    vcWriteVar(var, value);
}

void vc41_scrollLeft(void)
{
    uint16 var = vcReadNextWord(false);
    int16 value = vcReadVar(var) - vcReadNextWord(false);

    vcWriteVar(var, value);
}

void vc42_delayIfNotEQ(void)
{
    uint16 val = vcReadVar(vcReadNextWord(false));
    if (val != vcReadNextWord(false)) {
        addVgaEvent(_frameCount + 1, ANIMATE_EVENT, _vcPtr - 4, _vgaCurSpriteId, _vgaCurZoneNum);
        _vcPtr = (const byte *)&_vcGetOutOfCode;
    }
}

/* --- the commands (vga_e2.cpp) --------------------------------------- */

void vc43_ifBitSet(void)
{
    if (!getBitFlag(vcReadNextWord(false))) {
        vcSkipNextInstruction();
    }
}

void vc44_ifBitClear(void)
{
    if (getBitFlag(vcReadNextWord(false))) {
        vcSkipNextInstruction();
    }
}

void vc49_setBit(void)
{
    uint16 bit = vcReadNextWord(false);
    setBitFlag(bit, true);
}

void vc50_clearBit(void)
{
    uint16 bit = vcReadNextWord(false);
    setBitFlag(bit, false);
}

void vc51_enableBox(void)
{
    enableBox(vcReadNextWord(false));
}

void vc52_playSound(void)
{
    uint16 sound = vcReadNextWord(false);
    if (sound >= 0x8000) {
        /* ambient, which only Simon 2 plays apart */
        sound = -sound;
    }

    snd_playEffects(sound);
}

void vc55_moveBox(void)
{
    HitArea *ha = _hitAreas;
    uint count = ARRAYSIZE(_hitAreas);
    uint16 id = vcReadNextWord(false);
    int16 x = vcReadNextWord(false);
    int16 y = vcReadNextWord(false);

    for (;;) {
        if (ha->id == id) {
            ha->x += x;
            ha->y += y;
            break;
        }
        ha++;
        if (!--count) {
            break;
        }
    }

    _needHitAreaRecalc++;
}

/* --- the commands (vga_s1.cpp) --------------------------------------- */

void vc11_clearPathFinder(void)
{
    memset(&_pathFindArray, 0, sizeof(_pathFindArray));
}

void vc17_setPathfinderItem(void)
{
    uint16 a = vcReadNextWord(false);
    _pathFindArray[a - 1] = (const uint16 *)_vcPtr;

    while (read_be16(_vcPtr) != 999) {
        _vcPtr += 4;
    }
    _vcPtr += 2;
}

/* the Amiga's colours for its panel, at 208 */
static const uint8 customPalette[96] = {
    0x00, 0x00, 0x00,
    0x99, 0x22, 0xFF,
    0x66, 0xCC, 0xFF,
    0xFF, 0x99, 0xFF,
    0xFF, 0xFF, 0xFF,
    0x66, 0x44, 0xBB,
    0x77, 0x55, 0xCC,
    0x88, 0x77, 0xCC,
    0xCC, 0xAA, 0xDD,
    0x33, 0x00, 0x09,
    0x66, 0x44, 0xCC,
    0x88, 0x55, 0xCC,
    0xAA, 0x77, 0xEE,
    0x00, 0x00, 0x00,
    0x00, 0x00, 0x00,
    0x00, 0x00, 0x00,
    0x00, 0x00, 0x00,
    0xFF, 0xFF, 0xFF,
    0x33, 0x00, 0x00,
    0xCC, 0xCC, 0xDD,
    0x88, 0x99, 0xBB,
    0x44, 0x77, 0xAA,
    0x44, 0x44, 0x66,
    0x44, 0x44, 0x00,
    0x44, 0x66, 0x00,
    0x88, 0x99, 0x00,
    0x99, 0x44, 0x00,
    0xBB, 0x44, 0x22,
    0xFF, 0x55, 0x33,
    0xFF, 0x88, 0x88,
    0xFF, 0xBB, 0x33,
    0xFF, 0xFF, 0x77,
};

/* AGOSEngine_Simon1::vc22_setPalette */
void vc22_setPalette(void)
{
    byte *offs, *palptr = NULL, *src;
    uint16 a = 0, b, num, palSize = 0;

    a = vcReadNextWord(false);
    b = vcReadNextWord(false);

    num = a == 0 ? 32 : 16;
    palSize = 96;

    palptr = &_displayPalette[(a * 3 * 16)];

    offs = _curVgaFile1 + 6;
    src = offs + b * palSize;

    do {
        palptr[0] = src[0] * 4;
        palptr[1] = src[1] * 4;
        palptr[2] = src[2] * 4;

        palptr += 3;
        src += 3;
    } while (--num);

    if (getFeatures() & GF_32COLOR) {
        /* Custom palette used for verb area */
        uint8 c;

        palptr = &_displayPalette[(13 * 3 * 16)];
        for (c = 0; c < 32; c++) {
            palptr[0] = customPalette[c * 3 + 0];
            palptr[1] = customPalette[c * 3 + 1];
            palptr[2] = customPalette[c * 3 + 2];

            palptr += 3;
        }
    }

    _paletteFlag = 2;
    _vgaSpriteChanged++;
}

void vc32_copyVar(void)
{
    uint16 a = vcReadVar(vcReadNextWord(false));
    vcWriteVar(vcReadNextWord(false), a);
}

void vc37_addToSpriteY(void)
{
    VgaSprite *vsp = findCurSprite();
    vsp->y += vcReadVar(vcReadNextWord(false));

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc45_setSpriteX(void)
{
    VgaSprite *vsp = findCurSprite();
    vsp->x = vcReadVar(vcReadNextWord(false));

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc46_setSpriteY(void)
{
    VgaSprite *vsp = findCurSprite();
    vsp->y = vcReadVar(vcReadNextWord(false));

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

void vc47_addToVar(void)
{
    uint16 var = vcReadNextWord(false);
    vcWriteVar(var, vcReadVar(var) + vcReadVar(vcReadNextWord(false)));
}

void vc48_setPathFinder(void)
{
    uint16 a = (uint16)_variableArrayPtr[12];
    const uint16 *p;
    uint b;
    int c;
    int step;
    int y1, y2;
    int16 *vp;

    /* WORKAROUND: Check if the selected path is valid. There are cases
     * where an invalid path is selected, such as when loading a save in
     * the Dwarf Cave in Simon 1 (bug #6356). In such cases, we select
     * the first available path, which fixes the problem in Simon 1. */
    if (!_pathFindArray[a - 1]) {
        warning("vc48_setPathFinder: Invalid path, attempting to correct");
        a = 1;
    }

    /* p only points into the script: every word goes through read_be16 */
    p = _pathFindArray[a - 1];

    b = (uint16)_variableArray[13];
    p += b * 2 + 1;
    c = _variableArray[14];

    step = 2;
    if (c < 0) {
        c = -c;
        step = -2;
    }

    vp = &_variableArray[20];

    do {
        y2 = read_be16(p);
        p += step;
        y1 = read_be16(p) - y2;

        vp[0] = y1 / 2;
        vp[1] = y1 - (y1 / 2);

        vp += 2;
    } while (--c);
}

void vc59_ifSpeech(void)
{
    if (!snd_isVoiceActive()) {
        vcSkipNextInstruction();
    }
}

void vc61_setMaskImage(void)
{
    VgaSprite *vsp = findCurSprite();

    vsp->image = vcReadVarOrWord();
    vsp->x += vcReadNextWord(false);
    vsp->y += vcReadNextWord(false);
    vsp->flags = kDFMasked | kDFSkipStoreBG;

    vsp->windowNum |= 0x8000;
    dirtyBackGround();
    _vgaSpriteChanged++;
}

/* --- the commands (vga_ww.cpp) --------------------------------------- */

/* AGOSEngine_Simon1::vcStopAnimation */
void vcStopAnimation(uint16 zone, uint16 sprite)
{
    uint16 oldCurSpriteId, oldCurZoneNum;
    VgaSleepStruct *vfs;
    VgaSprite *vsp;
    VgaTimerEntry *vte;
    const byte *vcPtrOrg;

    oldCurSpriteId = _vgaCurSpriteId;
    oldCurZoneNum = _vgaCurZoneNum;
    vcPtrOrg = _vcPtr;

    _vgaCurZoneNum = zone;
    _vgaCurSpriteId = sprite;

    vfs = _waitSyncTable;
    while (vfs->ident != 0) {
        if (vfs->id == _vgaCurSpriteId && vfs->zoneNum == _vgaCurZoneNum) {
            while (vfs->ident != 0) {
                memcpy(vfs, vfs + 1, sizeof(VgaSleepStruct));
                vfs++;
            }
            break;
        }
        vfs++;
    }

    vsp = findCurSprite();
    if (vsp->id) {
        vc25_halt_sprite();

        vte = _vgaTimerList;
        while (vte->delay) {
            if (vte->id == _vgaCurSpriteId && vte->zoneNum == _vgaCurZoneNum) {
                deleteVgaEvent(vte);
                break;
            }
            vte++;
        }
    }

    _vgaCurZoneNum = oldCurZoneNum;
    _vgaCurSpriteId = oldCurSpriteId;
    _vcPtr = vcPtrOrg;
}

void vc60_stopAnimation(void)
{
    uint16 sprite, zoneNum;

    sprite = vcReadNextWord(false);
    zoneNum = sprite / 100;

    vcStopAnimation(zoneNum, sprite);
}

void vc62_fastFadeOut(void)
{
    vc29_stopAllSounds();

    if (!_neverFade && !_fastFadeOutFlag) {
        uint i, fadeSize, fadeCount;

        _fastFadeCount = 256;
        if (_windowNum == 4) {
            _fastFadeCount = 208;
        }

        fadeCount = 64;
        fadeSize = 4;

        for (i = fadeCount; i != 0; --i) {
            paletteFadeOut(_currentPalette, _fastFadeCount, fadeSize);
            sys_set_palette(_currentPalette, 0, _fastFadeCount);
            delay(5);
        }
    }

    if (!_fastFadeOutFlag) {
        if (_windowNum != 4) {
            clearSurfaces();
        }
    }
}

void vc63_fastFadeIn(void)
{
    _fastFadeInFlag = 208;
    if (_windowNum != 4) {
        _fastFadeInFlag = 256;
    }
    _fastFadeOutFlag = false;
}

/* --- not in Simon 1's table ------------------------------------------ */

/*
 * Elvira 2's and Waxworks's handlers (vga.cpp, vga_e2.cpp, vga_ww.cpp),
 * with the helpers only they use. Simon 1's scripts never reach them.
 */

void vc17_waitEnd(void)
{
    uint16 id = vcReadNextWord(false);
    uint16 zoneNum = id / 100;

    VgaSleepStruct *vfs = _waitEndTable;
    while (vfs->ident) {
        vfs++;
    }

    if (isSpriteLoaded(id, zoneNum)) {
        vfs->ident = id;
        vfs->codePtr = _vcPtr;
        vfs->id = _vgaCurSpriteId;
        vfs->zoneNum = _vgaCurZoneNum;
        _vcPtr = (const byte *)&_vcGetOutOfCode;
    }
}

/* VgaFile1Header_Common: animationCount at 6, animationTable at 14;
 * AnimationHeader_WW: id at 0, scriptOffs at 6, 8 bytes */
void vc19_loop(void)
{
    uint16 count;
    byte *b, *bb;

    bb = _curVgaFile1;
    b = _curVgaFile1 + read_be16(bb + 10);
    b += 20;

    count = read_be16(b + 6);
    b = bb + read_be16(b + 14);

    while (count--) {
        if (read_be16(b + 0) == _vgaCurSpriteId) {
            break;
        }
        b += 8;
    }
    VGA_ASSERT(read_be16(b + 0) == _vgaCurSpriteId);

    _vcPtr = _curVgaFile1 + read_be16(b + 6);
}

void vc28_playSFX(void)
{
    uint16 sound = vcReadNextWord(false);
    uint16 freq, flags;

    vcReadNextWord(false);  /* channels */
    freq = vcReadNextWord(false);
    flags = vcReadNextWord(false);

    /* Waxworks uses 2 opcodes to play SFX: vc28 for digital SFX and vc52
     * for MIDI SFX. If a sound effect has both a MIDI and a digital
     * version, both opcodes are triggered. Only one of them should play
     * a sound effect. */
    playSfx(sound, freq, flags, false, false);
}

void vc32_saveScreen(void)
{
    uint16 xoffs = _videoWindows[4 * 4 + 0] * 16;
    uint16 yoffs = _videoWindows[4 * 4 + 1];
    uint16 width = _videoWindows[4 * 4 + 2] * 16;
    uint16 height = _videoWindows[4 * 4 + 3];

    byte *dst = surfaceBasePtr(_backGroundBuf, xoffs, yoffs);
    byte *src = _window4BackScn->pixels;
    uint16 srcWidth = _videoWindows[4 * 4 + 2] * 16;
    for (; height > 0; height--) {
        memcpy(dst, src, width);
        dst += _backGroundBuf->pitch;
        src += srcWidth;
    }
}

void vc37_pokePalette(void)
{
    uint16 offs = vcReadNextWord(false);
    uint16 color = vcReadNextWord(false);

    byte *palptr = _displayPalette + offs * 3;
    palptr[0] = ((color & 0xf00) >> 8) * 32;
    palptr[1] = ((color & 0x0f0) >> 4) * 32;
    palptr[2] = ((color & 0x00f) >> 0) * 32;

    if (!(_videoLockOut & 0x20)) {
        _paletteFlag = 1;
        _displayFlag++;
    }
}

void vc45_setWindowPalette(void)
{
    uint16 num = vcReadNextWord(false);
    uint16 color = vcReadNextWord(false);

    const uint16 *vlut = &_videoWindows[num * 4];
    uint8 width = vlut[2] * 8;
    uint8 height = vlut[3];
    uint8 h, w;

    if (num == 4) {
        byte *dst = _window4BackScn->pixels;

        noteWindow4(0, 0, width * 2, height);

        for (h = 0; h < height; h++) {
            for (w = 0; w < width; w++) {
                uint16 val = read_le16(dst + w * 2);
                val &= 0xF0F;
                val |= color * 16;
                write_le16(dst + w * 2, val);
            }
            dst += width * 2;
        }
    } else {
        Surface *screen = getBackendSurface();
        byte *dst = surfaceBasePtr(screen, vlut[0] * 16, vlut[1]);
        Rect r;

        for (h = 0; h < height; h++) {
            for (w = 0; w < width; w++) {
                uint16 val = read_le16(dst + w * 2);
                val &= 0xF0F;
                val |= color * 16;
                write_le16(dst + w * 2, val);
            }
            dst += screen->pitch;
        }

        r.top = vlut[1];
        r.left = vlut[0] * 16;
        r.bottom = r.top + height;
        r.right = r.left + width * 2;
        updateBackendSurface(&r);
    }
}

void setPaletteSlot(uint16 srcOffs, uint8 dstOffs)
{
    byte *offs, *palptr, *src;
    uint16 num;

    palptr = _displayPalette + dstOffs * 3 * 16;
    offs = _curVgaFile1 + read_be16(_curVgaFile1 + 6);
    src = offs + srcOffs * 32;
    num = 16;

    do {
        uint16 color = read_be16(src);
        palptr[0] = ((color & 0xf00) >> 8) * 32;
        palptr[1] = ((color & 0x0f0) >> 4) * 32;
        palptr[2] = ((color & 0x00f) >> 0) * 32;

        palptr += 3;
        src += 2;
    } while (--num);

    _paletteFlag = 2;
}

void vc46_setPaletteSlot1(void)
{
    uint16 srcOffs = vcReadNextWord(false);
    setPaletteSlot(srcOffs, 1);
}

void vc47_setPaletteSlot2(void)
{
    uint16 srcOffs = vcReadNextWord(false);
    setPaletteSlot(srcOffs, 2);
}

void vc48_setPaletteSlot3(void)
{
    uint16 srcOffs = vcReadNextWord(false);
    setPaletteSlot(srcOffs, 3);
}

void vc53_dissolveIn(void)
{
    uint16 num = vcReadNextWord(false);
    uint16 speed = vcReadNextWord(false) + 1;

    byte *src, *dst, *srcOffs, *srcOffs2, *dstOffs, *dstOffs2;
    int16 xoffs, yoffs;
    uint8 color = 0;
    uint16 dissolveX, dissolveY, dissolveCheck, dissolveDelay, dissolveCount;
    int16 x, y;
    uint16 count;
    Rect r;

    /* Only uses Video Window 4 */
    num = 4;

    dissolveX = _videoWindows[num * 4 + 2] * 8;
    dissolveY = (_videoWindows[num * 4 + 3] + 1) / 2;
    dissolveCheck = dissolveY * dissolveX * 4;
    dissolveDelay = dissolveCheck * 2 / speed;
    dissolveCount = dissolveCheck * 2 / speed;

    x = _videoWindows[num * 4 + 0] * 16;
    y = _videoWindows[num * 4 + 1];

    /* the window, which every pixel written is in */
    r.top = y;
    r.left = x;
    r.bottom = y + dissolveY * 2;
    r.right = x + dissolveX * 2;

    count = dissolveCheck * 2;
    while (count--) {
        Surface *screen = getBackendSurface();
        byte *dstPtr = surfaceBasePtr(screen, x, y);

        yoffs = getRandomNumber(dissolveY);
        dst = dstPtr + yoffs * (int16)screen->pitch;
        src = surfaceBasePtr(_window4BackScn, 0, yoffs);

        xoffs = getRandomNumber(dissolveX);
        dst += xoffs;
        src += xoffs;

        *dst &= color;
        *dst |= *src & 0xF;

        dstOffs = dst;
        srcOffs = src;

        xoffs = dissolveX * 2 - 1 - (xoffs * 2);
        dst += xoffs;
        src += xoffs;

        *dst &= color;
        *dst |= *src & 0xF;

        srcOffs2 = src;
        dstOffs2 = dst;

        yoffs = (dissolveY - 1) * 2 - (yoffs * 2);
        src = srcOffs + yoffs * (int16)_window4BackScn->pitch;
        dst = dstOffs + yoffs * (int16)screen->pitch;

        color = 0xF0;
        *dst &= color;
        *dst |= *src & 0xF;

        dst = dstOffs2 + yoffs * (int16)screen->pitch;
        src = srcOffs2 + yoffs * (int16)_window4BackScn->pitch;

        *dst &= color;
        *dst |= *src & 0xF;

        updateBackendSurface(&r);

        dissolveCount--;
        if (!dissolveCount) {
            if (count >= dissolveCheck) {
                dissolveDelay++;
            }

            dissolveCount = dissolveDelay;
            delay(1);
        }
    }
}

void vc54_dissolveOut(void)
{
    uint16 num = vcReadNextWord(false);
    uint16 color = vcReadNextWord(false);
    uint16 speed = vcReadNextWord(false) + 1;

    byte *dst, *dstOffs;
    int16 xoffs, yoffs;
    uint16 dissolveX, dissolveY, dissolveCheck, dissolveDelay, dissolveCount;
    int16 x, y;
    uint16 count;
    Rect r;

    dissolveX = _videoWindows[num * 4 + 2] * 8;
    dissolveY = (_videoWindows[num * 4 + 3] + 1) / 2;
    dissolveCheck = dissolveY * dissolveX * 4;
    dissolveDelay = dissolveCheck * 2 / speed;
    dissolveCount = dissolveCheck * 2 / speed;

    x = _videoWindows[num * 4 + 0] * 16;
    y = _videoWindows[num * 4 + 1];

    /* the window, which every pixel written is in */
    r.top = y;
    r.left = x;
    r.bottom = y + dissolveY * 2;
    r.right = x + dissolveX * 2;

    count = dissolveCheck * 2;
    while (count--) {
        Surface *screen = getBackendSurface();
        byte *dstPtr = surfaceBasePtr(screen, x, y);
        color |= dstPtr[0] & 0xF0;

        yoffs = getRandomNumber(dissolveY);
        xoffs = getRandomNumber(dissolveX);
        dst = dstPtr + xoffs + yoffs * (int16)screen->pitch;
        *dst = color;

        dstOffs = dst;

        xoffs = dissolveX * 2 - 1 - (xoffs * 2);
        dst += xoffs;
        *dst = color;

        yoffs = (dissolveY - 1) * 2 - (yoffs * 2);
        dst = dstOffs + yoffs * (int16)screen->pitch;
        *dst = color;

        dst += xoffs;
        *dst = color;

        updateBackendSurface(&r);

        dissolveCount--;
        if (!dissolveCount) {
            if (count >= dissolveCheck) {
                dissolveDelay++;
            }

            dissolveCount = dissolveDelay;
            delay(1);
        }
    }
}

void fullFade(void)
{
    uint8 *srcPal, *dstPal;
    int c, p;

    for (c = 64; c != 0; c--) {
        srcPal = _curVgaFile2 + 32;
        dstPal = _currentPalette;
        for (p = 768; p != 0; p -= 3) {
            uint8 r = srcPal[0] * 4;
            uint8 g, b;
            if (dstPal[0] != r) {
                dstPal[0] += 4;
            }
            g = srcPal[1] * 4;
            if (dstPal[1] != g) {
                dstPal[1] += 4;
            }
            b = srcPal[2] * 4;
            if (dstPal[2] != b) {
                dstPal[2] += 4;
            }
            srcPal += 3;
            dstPal += 3;
        }
        sys_set_palette(_currentPalette, 0, 256);
        delay(5);
    }
}

void vc56_fullScreen(void)
{
    Surface *screen = getBackendSurface();
    byte *dst = screen->pixels;
    byte *src = _curVgaFile2 + 800;
    int i;

    for (i = 0; i < _screenHeight; i++) {
        memcpy(dst, src, _screenWidth);
        src += 320;
        dst += screen->pitch;
    }
    updateBackendSurface(NULL);

    fullFade();
}

void vc57_blackPalette(void)
{
    memset(_currentPalette, 0, sizeof(_currentPalette));
    sys_set_palette(_currentPalette, 0, 256);
}

void vc58_checkCodeWheel(void)
{
    _variableArray[0] = 0;
}

void vc59_ifEGA(void)
{
    /* Skip if not EGA */
    vcSkipNextInstruction();
}

void vc61(void)
{
    uint16 a = vcReadNextWord(false);
    byte *src, *dst, *dstPtr;
    uint h, tmp;
    int i;

    Surface *screen = getBackendSurface();
    dstPtr = screen->pixels;

    if (a == 6) {
        src = _curVgaFile2 + 800;
        dst = dstPtr;

        for (i = 0; i < _screenHeight; i++) {
            memcpy(dst, src, _screenWidth);
            src += 320;
            dst += screen->pitch;
        }

        tmp = 4 - 1;
    } else {
        tmp = a - 1;
    }

    src = _curVgaFile2 + 3840 * 16 + 3360;
    while (tmp--) {
        src += 1536 * 16 + 1712;
    }

    src += 800;

    if (a != 5) {
        dst = dstPtr + (uint16)23 * screen->pitch + 88;
        for (h = 0; h < 177; h++) {
            memcpy(dst, src, 144);
            src += 144;
            dst += screen->pitch;
        }

        if (a != 6) {
            updateBackendSurface(NULL);
            return;
        }

        src = _curVgaFile2 + 9984 * 16 + 15344;
    }

    dst = dstPtr + (uint16)157 * screen->pitch + 56;
    for (h = 0; h < 17; h++) {
        memcpy(dst, src, 208);
        src += 208;
        dst += screen->pitch;
    }

    updateBackendSurface(NULL);

    if (a == 6) {
        fullFade();
    }
}
