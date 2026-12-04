/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * res.c: the game's files. GAMEPC (the items, the text and the first
 * subroutines), TBLLIST and STRIPPED.TXT, SIMON.GME's index, and the
 * zones read from it. From ScummVM's res.cpp, with createPlayer from
 * items.cpp and loadVGASoundFile from res_snd.cpp.
 *
 * Simon 1's CD keeps everything in SIMON.GME; the Amiga's floppy has a
 * file for each zone (GF_OLD_BUNDLE), crunched on its disks and
 * unpacked by tools/convert.py, so those two branches are here and not
 * AGOS's others.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agos.h"

uint16 to16Wrapper(uint value)
{
    /* TO_BE_16: a value whose bytes in memory are big-endian, as the
     * VGA scripts it is handed to are */
    uint16 v;

    write_be16(&v, (uint16)value);
    return v;
}

uint16 readUint16Wrapper(const void *src)
{
    return read_be16(src);
}

uint32 readUint32Wrapper(const void *src)
{
    return read_be32(src);
}

int allocGamePcVars(Stream *in)
{
    uint32 itemArraySize, itemArrayInited, stringTableNum;
    uint32 version;
    uint32 i;

    itemArraySize = stream_readUint32BE(in);
    version = stream_readUint32BE(in);
    itemArrayInited = stream_readUint32BE(in);
    stringTableNum = stream_readUint32BE(in);

    /* First two items are predefined */
    itemArrayInited += 2;
    itemArraySize += 2;

    if (version != 0x80) {
        error("allocGamePcVars: Not a runtime database");
    }

    _itemArrayPtr = (Item **)calloc(itemArraySize, sizeof(Item *));
    if (_itemArrayPtr == NULL) {
        error("allocGamePcVars: Out of memory for Item array");
    }

    _itemArraySize = itemArraySize;
    _itemArrayInited = itemArrayInited;

    for (i = 1; i < itemArrayInited; i++) {
        _itemArrayPtr[i] = (Item *)allocateItem(sizeof(Item));
    }

    /* The rest is cleared automatically by calloc */
    allocateStringTable(stringTableNum + 10);
    _stringTabNum = stringTableNum;

    return itemArrayInited;
}

void loadGamePcFile(void)
{
    Stream *in;
    int fileSize;

    /* Read main gamexx file */
    in = stream_open(getFileName(GAME_BASEFILE));
    if (in == NULL) {
        error("loadGamePcFile: Can't load gamexx file '%s'", getFileName(GAME_BASEFILE));
    }
    readGamePcFile(in);
    stream_close(in);

    /* Read list of TABLE resources */
    in = stream_open(getFileName(GAME_TBLFILE));
    if (in == NULL) {
        error("loadGamePcFile: Can't load table resources file '%s'", getFileName(GAME_TBLFILE));
    }

    fileSize = stream_size(in);

    _tblList = (byte *)malloc(fileSize);
    if (_tblList == NULL) {
        error("loadGamePcFile: Out of memory for strip table list");
    }
    stream_read(in, _tblList, fileSize);
    stream_close(in);

    /* Remember the current state */
    _subroutineListOrg = _subroutineList;
    _tablesHeapPtrOrg = _tablesHeapPtr;
    _tablesHeapCurPosOrg = _tablesHeapCurPos;

    /* Read list of TEXT resources. agos.h's GAME_* has no GAME_STRFILE,
     * so the name is the detection table's own. */
    in = stream_open("STRIPPED.TXT");
    if (in == NULL) {
        error("loadGamePcFile: Can't load text resources file '%s'", "STRIPPED.TXT");
    }

    fileSize = stream_size(in);
    _strippedTxtMem = (byte *)malloc(fileSize);
    if (_strippedTxtMem == NULL) {
        error("loadGamePcFile: Out of memory for strip text list");
    }
    stream_read(in, _strippedTxtMem, fileSize);
    stream_close(in);

    /* Simon 1 has no room state, room item or xtable files */
}

void readGamePcFile(Stream *in)
{
    int num_inited_objects;
    int i;

    num_inited_objects = allocGamePcVars(in);

    createPlayer();
    readGamePcText(in);

    for (i = 2; i < num_inited_objects; i++) {
        readItemFromGamePc(in, _itemArrayPtr[i]);
    }

    readSubroutineBlock(in);
}

void readGamePcText(Stream *in)
{
    _textSize = stream_readUint32BE(in);
    _textMem = (byte *)malloc(_textSize);
    if (_textMem == NULL) {
        error("readGamePcText: Out of text memory");
    }

    stream_read(in, _textMem, _textSize);

    setupStringTable(_textMem, _stringTabNum);
}

void readItemFromGamePc(Stream *in, Item *item)
{
    uint32 type;

    item->adjective = stream_readUint16BE(in);
    item->noun = stream_readUint16BE(in);
    item->state = stream_readUint16BE(in);
    item->next = (uint16)fileReadItemID(in);
    item->child = (uint16)fileReadItemID(in);
    item->parent = (uint16)fileReadItemID(in);
    stream_readUint16BE(in);
    item->classFlags = stream_readUint16BE(in);
    item->children = NULL;

    type = stream_readUint32BE(in);
    while (type) {
        type = stream_readUint16BE(in);
        if (type != 0) {
            readItemChildren(in, item, type);
        }
    }
}

/* AGOSEngine_Elvira2's, which Simon 1 uses */
void readItemChildren(Stream *in, Item *item, uint type)
{
    if (type == kRoomType) {
        uint fr1 = stream_readUint16BE(in);
        uint fr2 = stream_readUint16BE(in);
        uint i, size;
        uint j, k;
        SubRoom *subRoom;

        size = SubRoom_SIZE;
        for (i = 0, j = fr2; i != 6; i++, j >>= 2) {
            if (j & 3) {
                size += sizeof(subRoom->roomExit[0]);
            }
        }

        subRoom = (SubRoom *)allocateChildBlock(item, kRoomType, size);
        subRoom->subroutine_id = fr1;
        subRoom->roomExitStates = fr2;

        for (i = k = 0, j = fr2; i != 6; i++, j >>= 2) {
            if (j & 3) {
                subRoom->roomExit[k++] = (uint16)fileReadItemID(in);
            }
        }
    } else if (type == kObjectType) {
        uint32 fr = stream_readUint32BE(in);
        uint i, k, size;
        SubObject *subObject;

        size = SubObject_SIZE;
        for (i = 0; i != 16; i++) {
            if (fr & (1 << i)) {
                size += sizeof(subObject->objectFlagValue[0]);
            }
        }

        subObject = (SubObject *)allocateChildBlock(item, kObjectType, size);
        subObject->objectFlags = fr;

        k = 0;
        if (fr & 1) {
            subObject->objectFlagValue[k++] = (uint16)stream_readUint32BE(in);
        }
        for (i = 1; i != 16; i++) {
            if (fr & (1 << i)) {
                subObject->objectFlagValue[k++] = stream_readUint16BE(in);
            }
        }

        subObject->objectName = (uint16)stream_readUint32BE(in);
    } else if (type == kContainerType) {
        SubContainer *container = (SubContainer *)allocateChildBlock(item, kContainerType, sizeof(SubContainer));
        container->volume = stream_readUint16BE(in);
        container->flags = stream_readUint16BE(in);
    } else if (type == kChainType) {
        SubChain *chain = (SubChain *)allocateChildBlock(item, kChainType, sizeof(SubChain));
        chain->chChained = (uint16)fileReadItemID(in);
    } else if (type == kUserFlagType) {
        setUserFlag(item, 0, stream_readUint16BE(in));
        setUserFlag(item, 1, stream_readUint16BE(in));
        setUserFlag(item, 2, stream_readUint16BE(in));
        setUserFlag(item, 3, stream_readUint16BE(in));
    } else if (type == kInheritType) {
        SubInherit *inherit = (SubInherit *)allocateChildBlock(item, kInheritType, sizeof(SubInherit));
        inherit->inMaster = (uint16)fileReadItemID(in);
    } else {
        /* kSuperRoomType is Elvira 2's alone: AGOS asserts on it */
        error("readItemChildren: invalid type %d", type);
    }
}

uint fileReadItemID(Stream *in)
{
    uint32 val = stream_readUint32BE(in);
    if (val == 0xFFFFFFFF) {
        return 0;
    }
    return val + 2;
}

/* items.cpp's: the player, item 1 */
void createPlayer(void)
{
    SubPlayer *p;

    _currentPlayer = _itemArrayPtr[1];
    _currentPlayer->adjective = -1;
    _currentPlayer->noun = 10000;

    p = (SubPlayer *)allocateChildBlock(_currentPlayer, kPlayerType, sizeof(SubPlayer));
    if (p == NULL) {
        error("createPlayer: player create failure");
    }

    p->size = 0;
    p->weight = 0;
    p->strength = 6000;
    p->flags = 1; /* Male */
    p->level = 1;
    p->score = 0;

    setUserFlag(_currentPlayer, 0, 0);
}

void openGameFile(void)
{
    uint32 size;
    uint r;

    _gameFile = stream_open(getFileName(GAME_GMEFILE));

    if (_gameFile == NULL) {
        error("openGameFile: Can't load game file '%s'", getFileName(GAME_GMEFILE));
    }

    /* the index's first offset is its own size */
    size = stream_readUint32LE(_gameFile);

    _gameOffsetsPtr = (uint32 *)malloc(size);
    if (_gameOffsetsPtr == NULL) {
        error("openGameFile: Out of memory, game offsets");
    }

    stream_seek(_gameFile, 0, SEEK_SET);

    for (r = 0; r < size / 4; r++) {
        _gameOffsetsPtr[r] = stream_readUint32LE(_gameFile);
    }
}

void readGameFile(void *dst, uint32 offs, uint32 size)
{
    stream_seek(_gameFile, offs, SEEK_SET);
    if (stream_read(_gameFile, dst, size) != size) {
        error("readGameFile: Read failed (%d,%d)", (int)offs, (int)size);
    }
}

void loadVGABeardFile(uint16 id)
{
    uint32 offs, size;

    if (getFeatures() & GF_OLD_BUNDLE) {
        Stream *in;
        char filename[15];

        if (id == 23)
            id = 112;
        else if (id == 328)
            id = 119;

        /* the Amiga's "0%d.pkd", unpacked by tools/convert.py and named
         * as the DOS floppy's */
        snprintf(filename, sizeof(filename), "0%d.VGA", id);

        in = stream_open(filename);
        if (in == NULL)
            error("loadSimonVGAFile: Can't load %s", filename);

        size = stream_size(in);
        if (getFeatures() & GF_PLANAR) {
            amigaCacheForget(_vgaBufferPointers[11].vgaFile2,
                             _vgaBufferPointers[11].vgaFile2 + size);
        }
        if (stream_read(in, _vgaBufferPointers[11].vgaFile2, size) != size)
            error("loadSimonVGAFile: Read failed");
        stream_close(in);
    } else {
        offs = _gameOffsetsPtr[id];
        size = _gameOffsetsPtr[id + 1] - offs;
        readGameFile(_vgaBufferPointers[11].vgaFile2, offs, size);
    }
}

void loadVGAVideoFile(uint16 id, uint8 type, bool useError)
{
    byte *dst;
    uint32 offs, dstSize;
    uint extraBuffer = 0;

    if (id == 2 && type == 2) {
        /* WORKAROUND: For the extra long strings in foreign languages
         * Allocate more space for text to cope with foreign languages that use
         * up more space than English. I hope 6400 bytes are enough. This number
         * is base on: 2 (lines) * 320 (screen width) * 10 (textheight) -- olki */
        extraBuffer += 6400;
    }

    if (getFeatures() & GF_OLD_BUNDLE) {
        Stream *in;
        char filename[15];

        /* the Amiga's "%.3d%d.pkd", unpacked by tools/convert.py and
         * named as the DOS floppy's */
        snprintf(filename, sizeof(filename), "%03d%d.VGA", id, type);

        in = stream_open(filename);
        if (in == NULL) {
            if (useError)
                error("loadVGAVideoFile: Can't load %s", filename);

            _block = _blockEnd = NULL;
            return;
        }

        dstSize = stream_size(in);
        dst = allocBlock(dstSize + extraBuffer);
        if (stream_read(in, dst, dstSize) != dstSize)
            error("loadVGAVideoFile: Read failed");
        stream_close(in);
        return;
    }

    id = id * 2 + (type - 1);
    offs = _gameOffsetsPtr[id];
    dstSize = _gameOffsetsPtr[id + 1] - offs;

    if (!dstSize) {
        if (useError) {
            error("loadVGAVideoFile: Can't load id %d type %d", id, type);
        }

        _block = _blockEnd = NULL;
        return;
    }

    dst = allocBlock(dstSize + extraBuffer);
    readGameFile(dst, offs, dstSize);
}

/* res_snd.cpp's. Zones' sounds in files of their own: the CD has none,
 * as its effects are in EFFECTS.VOC, but AGOS looks for one each zone
 * it loads, so this does too. */
bool loadVGASoundFile(uint16 id, uint8 type)
{
    Stream *in;
    char filename[15];
    byte *dst;
    uint32 dstSize;

    /* "%.3d%d.VGA" */
    snprintf(filename, sizeof(filename), "%03d%d.VGA", id, type);

    in = stream_open(filename);
    if (in == NULL) {
        return false;
    }
    if (stream_size(in) == 0) {
        stream_close(in);
        return false;
    }

    dstSize = stream_size(in);
    dst = allocBlock(dstSize);
    if (stream_read(in, dst, dstSize) != dstSize) {
        error("loadVGASoundFile: Read failed");
    }
    stream_close(in);

    return true;
}
