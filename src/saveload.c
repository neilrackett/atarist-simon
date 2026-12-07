/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * saveload.c: Simon 1's save games and its save and load screen. The
 * files are SIMON1.001 and on, in AGOSEngine_Elvira2's format, which
 * Simon 1 uses: an 18-character caption, the timers, every item's
 * place and state, the variables, the item store and the bit arrays,
 * all big-endian. From ScummVM's saveload.cpp.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agos.h"

/* GUI::MessageDialog and TimedMessageDialog: Simon has no dialog of
 * its own, so the message goes to the console */
static void messageDialog(const char *msg)
{
    warning("%s", msg);
}

/* scumm_stricmp, as far as ASCII */
static int compareNoCase(const char *a, const char *b)
{
    int ca, cb;

    do {
        ca = (unsigned char)*a++;
        cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') {
            ca += 'a' - 'A';
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb += 'a' - 'A';
        }
    } while (ca == cb && ca != 0);

    return ca - cb;
}

/* FIXME: This code counts savegames, but callers in many cases assume
 * that the return value + 1 indicates an empty slot.
 *
 * AGOS lists the save files that match genSaveName's name for slot 998
 * with its extension starred, and counts slots 1 to 255 among them;
 * here each of those slots' files is looked for. */
int countSaveGames(void)
{
    uint numSaveGames = 1;
    uint s;

    for (s = 1; s < 256; s++) {
        if (save_exists(genSaveName(s))) {
            numSaveGames++;
        }
    }

    return numSaveGames;
}

/* AGOSEngine_Simon1's, into a static buffer ("simon1.%.3d"); the
 * demo's are AGOS's "simon1-demo.%.3d", in eight letters for GEMDOS */
const char *genSaveName(int slot)
{
    static char name[16];

    snprintf(name, sizeof(name), _gameDemo ? "simondem.%03d" : "simon1.%03d", slot);
    return name;
}

/* The function uses segments of code from the original game scripts
 * to allow quick loading and saving, but isn't perfect.
 *
 * Unfortuntely this allows loading and saving in locations,
 * which aren't supported, and will not restore correctly:
 * Various locations in Elvira 1/2 and Waxworks where saving
 * was disabled */
void quickLoadOrSave(void)
{
    bool success;
    char buf[80];
    char filename[16];

    /* Disable loading and saving when it was not possible in the original:
     * In copy protection, conversations and cut scenes */
    if (_mouseHideCount || _showPreposition) {
        messageDialog("Quick load or save game isn't supported in this location");
        return;
    }

    /* Check if Simon is walking, and stop when required */
    if (getBitFlag(11)) {
        vcStopAnimation(11, 1122);
        animate(4, 11, 1122, 0, 0, 2, false);
        waitForSync(1122);
    }

    snprintf(filename, sizeof(filename), "%s", genSaveName(_saveLoadSlot));
    buf[0] = 0;
    if (_saveLoadType == 2) {
        Subroutine *sub;
        success = loadGame(genSaveName(_saveLoadSlot), false);
        if (!success) {
            snprintf(buf, sizeof(buf), "Failed to load saved game from file:\n\n%s", filename);
        } else {
            drawIconArray(2, me(), 0, 0);
            setBitFlag(97, true);
            sub = getSubroutineByID(100);
            startSubroutine(sub);
        }
    } else {
        success = saveGame(_saveLoadSlot, _saveLoadName);
        if (!success) {
            snprintf(buf, sizeof(buf), "Failed to save game to file:\n\n%s", filename);
        }
    }

    if (!success) {
        messageDialog(buf);
    } else if (_saveLoadType == 1) {
        snprintf(buf, sizeof(buf), "Successfully saved game in file:\n\n%s", filename);
        messageDialog(buf);
    }

    _saveLoadType = 0;
}

/* AGOSEngine_Waxworks's: the game's own script asks */
bool confirmOverWrite(WindowBlock *window)
{
    Subroutine *sub = getSubroutineByID(80);
    if (sub != NULL) {
        startSubroutineEx(sub);
    }

    if (_variableArray[253] == 0) {
        return true;
    }

    return false;
}

int16 matchSaveGame(const char *name, uint16 max)
{
    Stream *in;
    char dst[10];
    uint16 slot;

    memset(dst, 0, sizeof(dst));
    for (slot = 0; slot < max; slot++) {
        if ((in = stream_open_save(genSaveName(slot)))) {
            stream_read(in, dst, 8);
            stream_close(in);

            if (!compareNoCase(name, dst)) {
                return slot;
            }
        }
    }

    return -1;
}

/* AGOSEngine_Simon1's: six slots a page in window 5, from
 * _saveLoadRowCurPos */
void listSaveGames(void)
{
    Stream *in;
    uint16 i, slot, lastSlot;
    char *dst = _saveBuf;

    disableFileBoxes();

    showMessageFormat("\xC");

    memset(dst, 0, 108);

    slot = _saveLoadRowCurPos;
    while (_saveLoadRowCurPos + 6 > slot) {
        if (!(in = stream_open_save(genSaveName(slot)))) {
            break;
        }

        stream_read(in, dst, 18);
        stream_close(in);

        lastSlot = slot;
        if (slot < 10) {
            showMessageFormat(" ");
        }

        showMessageFormat("%d", lastSlot);
        showMessageFormat(".%s\n", dst);
        dst += 18;
        slot++;
    }

    if (!_saveOrLoad) {
        if (_saveLoadRowCurPos + 6 == slot) {
            slot++;
        } else {
            if (slot < 10) {
                showMessageFormat(" ");
            }
            showMessageFormat("%d.\n", slot);
        }
    } else {
        if (_saveLoadRowCurPos + 6 == slot) {
            if ((in = stream_open_save(genSaveName(slot)))) {
                slot++;
                stream_close(in);
            }
        }
    }

    _saveDialogFlag = true;

    i = slot - _saveLoadRowCurPos;
    if (i != 7) {
        i++;
        if (!_saveOrLoad) {
            i++;
        }
        _saveDialogFlag = false;
    }

    if (!--i) {
        return;
    }

    do {
        enableBox(208 + i - 1);
    } while (--i);
}

/* AGOSEngine_Simon1's */
void userGame(bool load)
{
    uint32 saveTime;
    int i, numSaveGames, result;
    WindowBlock *window;
    char *name;
    bool b;
    int maxChar;

    memset(_saveBuf, 0, sizeof(_saveBuf));
    maxChar = 128;

    _saveOrLoad = load;

    saveTime = getTime();

    numSaveGames = countSaveGames();
    if (!load) {
        numSaveGames++;
    }
    numSaveGames -= 6;
    if (numSaveGames < 0) {
        numSaveGames = 0;
    }
    numSaveGames++;
    _numSaveGameRows = numSaveGames;

    _saveLoadRowCurPos = 1;
    if (!load) {
        _saveLoadRowCurPos = numSaveGames;
    }

    _saveLoadEdit = false;

restart:;
    i = userGameGetKey(&b, maxChar);

    if (i == 205) {
        goto get_out;
    }
    if (!load) {
        /* if_1 */
if_1:;
        result = i;

        disableBox(208 + i);
        leaveHitAreaById(208 + i);

        window = _windowArray[5];

        window->textRow = result;

        /* init x offset with a 2 character savegame number + a period (18 pix) */
        window->textColumn = 2;
        window->textColumnOffset = 2;
        window->textLength = 3;

        name = _saveBuf + i * 18;

        /* now process entire savegame name to get correct x offset for cursor */
        _saveGameNameLen = 0;
        while (name[_saveGameNameLen]) {
            window->textLength++;
            window->textColumnOffset += 6;
            if (name[_saveGameNameLen] == 'i' || name[_saveGameNameLen] == 'l') {
                window->textColumnOffset -= 2;
            }
            if (window->textColumnOffset >= 8) {
                window->textColumnOffset -= 8;
                window->textColumn++;
            }
            _saveGameNameLen++;
        }

        while (!shouldQuit()) {
            windowPutChar(window, 127, 0);

            _saveLoadEdit = true;

            i = userGameGetKey(&b, maxChar);

            if (b) {
                if (i == 205) {
                    goto get_out;
                }
                enableBox(208 + result);
                if (_saveLoadEdit) {
                    userGameBackSpace(_windowArray[5], 8, 0);
                }
                goto if_1;
            }

            if (!_saveLoadEdit) {
                enableBox(208 + result);
                goto restart;
            }

            userGameBackSpace(_windowArray[5], 8, 0);
            if (i == 10 || i == 13) {
                break;
            } else if (i == 8) {
                /* do_backspace */
                if (_saveGameNameLen) {
                    byte m, x;

                    _saveGameNameLen--;
                    m = name[_saveGameNameLen];

                    x = (name[_saveGameNameLen] == 'i' || name[_saveGameNameLen] == 'l') ? 1 : 8;

                    name[_saveGameNameLen] = 0;

                    userGameBackSpace(_windowArray[5], x, m);
                }
            } else if (i >= 32 && _saveGameNameLen != 17) {
                name[_saveGameNameLen++] = i;

                windowPutChar(_windowArray[5], i, 0);
            }
        }

        if (!saveGame(_saveLoadRowCurPos + result, _saveBuf + result * 18)) {
            fileError(_windowArray[5], true);
        }
    } else {
        if (!loadGame(genSaveName(_saveLoadRowCurPos + i), false)) {
            fileError(_windowArray[5], false);
        }
    }

get_out:;
    disableFileBoxes();

    _gameStoppedClock = getTime() - saveTime + _gameStoppedClock;
}

/* AGOSEngine_Simon1's: a key while a name is edited, or a box: 205
 * cancels, 206 and 207 page, 208 to 213 are the slots */
int userGameGetKey(bool *b, uint maxChar)
{
    HitArea *ha;
    *b = true;

    if (!_saveLoadEdit) {
        listSaveGames();
    }

    /* _keyPressed.reset() */
    memset(&_keyPressed, 0, sizeof(_keyPressed));

    while (!shouldQuit()) {
        _lastHitArea = NULL;
        _lastHitArea3 = NULL;

        do {
            if (_saveLoadEdit && _keyPressed.ascii && _keyPressed.ascii < maxChar) {
                *b = false;
                return _keyPressed.ascii;
            }
            delay(10);
        } while (_lastHitArea3 == NULL && !shouldQuit());

        ha = _lastHitArea;
        if (ha == NULL || ha->id < 205) {
        } else if (ha->id == 205) {
            return ha->id;
        } else if (ha->id == 206) {
            if (_saveLoadRowCurPos != 1) {
                if (_saveLoadRowCurPos < 7) {
                    _saveLoadRowCurPos = 1;
                } else {
                    _saveLoadRowCurPos -= 6;
                }

                _saveLoadEdit = false;
                listSaveGames();
            }
        } else if (ha->id == 207) {
            if (_saveDialogFlag) {
                _saveLoadRowCurPos += 6;
                if (_saveLoadRowCurPos >= _numSaveGameRows) {
                    _saveLoadRowCurPos = _numSaveGameRows;
                }

                _saveLoadEdit = false;
                listSaveGames();
            }
        } else if (ha->id < 214) {
            return ha->id - 208;
        }
    }

    return 205;
}

void disableFileBoxes(void)
{
    int i;

    for (i = 208; i != 214; i++) {
        disableBox(i);
    }
}

void userGameBackSpace(WindowBlock *window, int x, byte b)
{
    byte oldTextColor;

    windowPutChar(window, x, b);
    oldTextColor = window->textColor;
    window->textColor = window->fillColor;

    x += 120;
    if (x != 128) {
        x = 129;
    }

    windowPutChar(window, x, 0);

    window->textColor = oldTextColor;
    windowPutChar(window, 8, 0);
}

void fileError(WindowBlock *window, bool saveError)
{
    const char *message1, *message2;

    if (saveError) {
        message1 = "\r       Save failed.";
        message2 = "\r       Disk error.";
    } else {
        message1 = "\r       Load failed.";
        message2 = "\r     File not found.";
    }

    windowPutChar(window, 12, 0);

    for (; *message1; message1++) {
        windowPutChar(window, *message1, 0);
    }
    for (; *message2; message2++) {
        windowPutChar(window, *message2, 0);
    }

    waitWindow(window);
}

/* AGOSEngine_Elvira2's, which Simon 1 uses. A restart state would be
 * one of the game's own files; Simon 1 never asks for one. */
bool loadGame(const char *filename, bool restartMode)
{
    char ident[100];
    Stream *f = NULL;
    uint num, item_index, i, j;

    _videoLockOut |= 0x100;

    if (restartMode) {
        /* Load restart state */
        f = stream_open(filename);
    } else {
        f = stream_open_save(filename);
    }

    if (f == NULL) {
        _videoLockOut &= ~0x100;
        return false;
    }

    stream_read(f, ident, 18);

    num = stream_readUint32BE(f);

    if (stream_readUint32BE(f) != 0xFFFFFFFF || num != _itemArrayInited - 1) {
        stream_close(f);
        _videoLockOut &= ~0x100;
        return false;
    }

    stream_readUint32BE(f);
    stream_readUint32BE(f);
    _noParentNotify = true;

    /* add all timers */
    killAllTimers();
    for (num = stream_readUint32BE(f); num; num--) {
        /* WORKAROUND for older (corrupt) savegames. Games with short timer intervals may write negative timeouts into the save files. The
         * original interpreter does that, too. I have checked it in the DOSBox debugger. We didn't handle this well, treating the negative
         * values as very large positive values. This effectively disabled the timers. In most cases this seems to have gone unnoticed, but
         * it also caused bug #14886 ("Waxworks crashing at Egypt Level 3, corrupting save file"). Waxworks runs a timer every 10 seconds
         * that cleans up the items chain and failure to do so causes that bug. The design of the timers in the original interpreter is poor,
         * but at least it somehow survives. Now, unfortunately, we don't have savegame versioning in this engine, so I can't simply limit
         * a fix to old savegames. However, it is so highly unlikely that a valid timer would exceed 32767 seconds (= 9 hours) that I
         * consider this safe. */
        int32 timeout = (int16)(int32)stream_readUint32BE(f);
        uint16 subroutine_id = stream_readUint16BE(f);
        addTimeEvent(timeout, subroutine_id);
    }

    item_index = 1;
    for (num = _itemArrayInited - 1; num; num--) {
        Item *item = _itemArrayPtr[item_index++], *parent_item;
        SubRoom *r;
        SubObject *o;
        SubUserFlag *u;
        uint parent = stream_readUint16BE(f);
        uint next = stream_readUint16BE(f);

        parent_item = derefItem(parent);
        setItemParent(item, parent_item);

        if (parent_item == NULL) {
            item->parent = parent;
            item->next = next;
        }

        item->state = stream_readUint16BE(f);
        item->classFlags = stream_readUint16BE(f);

        r = (SubRoom *)findChildOfType(item, kRoomType);
        if (r) {
            r->roomExitStates = stream_readUint16BE(f);
        }

        /* (Elvira 2's super rooms: Simon 1 has none) */

        o = (SubObject *)findChildOfType(item, kObjectType);
        if (o) {
            o->objectFlags = stream_readUint32BE(f);
            i = o->objectFlags & 1;

            for (j = 1; j < 16; j++) {
                if (o->objectFlags & (1 << j)) {
                    o->objectFlagValue[i++] = stream_readUint16BE(f);
                }
            }
        }

        u = (SubUserFlag *)findChildOfType(item, kUserFlagType);
        if (u) {
            for (i = 0; i != 4; i++) {
                u->userFlags[i] = stream_readUint16BE(f);
            }
        }
    }

    /* read the variables */
    for (i = 0; i != _numVars; i++) {
        writeVariable(i, stream_readUint16BE(f));
    }

    /* read the items in item store */
    for (i = 0; i != _numItemStore; i++) {
        _itemStore[i] = derefItem(stream_readUint16BE(f));
    }

    /* Read the bits in array 1 */
    for (i = 0; i != _numBitArray1; i++) {
        _bitArray[i] = stream_readUint16BE(f);
    }

    /* Read the bits in array 2 */
    for (i = 0; i != _numBitArray2; i++) {
        _bitArrayTwo[i] = stream_readUint16BE(f);
    }

    /* Read the bits in array 3 */
    for (i = 0; i != _numBitArray3; i++) {
        _bitArrayThree[i] = stream_readUint16BE(f);
    }

    /* AGOS stops here with error("load failed") if the stream had a
     * read error (err(), not end of file); a Stream has no such flag */

    stream_close(f);

    _noParentNotify = false;

    _videoLockOut &= ~0x100;

    return true;
}

/* AGOSEngine_Elvira2's, which Simon 1 uses */
bool saveGame(uint slot, const char *caption)
{
    WStream *f;
    uint item_index, num_item, i, j;
    TimeEvent *te;
    uint32 curTime = getTime();
    uint32 gsc = _gameStoppedClock;
    bool result;

    _videoLockOut |= 0x100;

    f = wstream_create_save(genSaveName(slot));
    if (f == NULL) {
        _videoLockOut &= ~0x100;
        return false;
    }

    wstream_write(f, caption, 18);

    wstream_writeUint32BE(f, _itemArrayInited - 1);
    wstream_writeUint32BE(f, 0xFFFFFFFF);
    wstream_writeUint32BE(f, curTime);
    wstream_writeUint32BE(f, 0);

    i = 0;
    for (te = _firstTimeStruct; te; te = te->next) {
        i++;
    }
    wstream_writeUint32BE(f, i);

    for (te = _firstTimeStruct; te; te = te->next) {
        wstream_writeUint32BE(f, te->time - curTime + gsc);
        wstream_writeUint16BE(f, te->subroutine_id);
    }

    item_index = 1;
    for (num_item = _itemArrayInited - 1; num_item; num_item--) {
        Item *item = _itemArrayPtr[item_index++];
        SubRoom *r;
        SubObject *o;
        SubUserFlag *u;

        wstream_writeUint16BE(f, item->parent);
        wstream_writeUint16BE(f, item->next);

        wstream_writeUint16BE(f, item->state);
        wstream_writeUint16BE(f, item->classFlags);

        r = (SubRoom *)findChildOfType(item, kRoomType);
        if (r) {
            wstream_writeUint16BE(f, r->roomExitStates);
        }

        /* (Elvira 2's super rooms: Simon 1 has none) */

        o = (SubObject *)findChildOfType(item, kObjectType);
        if (o) {
            wstream_writeUint32BE(f, o->objectFlags);
            i = o->objectFlags & 1;

            for (j = 1; j < 16; j++) {
                if (o->objectFlags & (1 << j)) {
                    wstream_writeUint16BE(f, o->objectFlagValue[i++]);
                }
            }
        }

        u = (SubUserFlag *)findChildOfType(item, kUserFlagType);
        if (u) {
            for (i = 0; i != 4; i++) {
                wstream_writeUint16BE(f, u->userFlags[i]);
            }
        }
    }

    /* write the variables */
    for (i = 0; i != _numVars; i++) {
        wstream_writeUint16BE(f, readVariable(i));
    }

    /* write the items in item store */
    for (i = 0; i != _numItemStore; i++) {
        wstream_writeUint16BE(f, itemPtrToID(_itemStore[i]));
    }

    /* Write the bits in array 1 */
    for (i = 0; i != _numBitArray1; i++) {
        wstream_writeUint16BE(f, _bitArray[i]);
    }

    /* Write the bits in array 2 */
    for (i = 0; i != _numBitArray2; i++) {
        wstream_writeUint16BE(f, _bitArrayTwo[i]);
    }

    /* Write the bits in array 3 */
    for (i = 0; i != _numBitArray3; i++) {
        wstream_writeUint16BE(f, _bitArrayThree[i]);
    }

    /* finalize(), err() and delete */
    result = wstream_close(f);
    _videoLockOut &= ~0x100;

    return result;
}
