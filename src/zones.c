/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-3.0-or-later
 */

/*
 * zones.c: the zone pool. A zone's two files (its VGA scripts and its
 * pictures) are loaded into one ring of _vgaMemSize bytes, and a new
 * block pushes out whatever zone it lands on, unless a zone in use or
 * a running animation holds it. From ScummVM's zones.cpp.
 */

#include <stdlib.h>

#include "agos.h"

void freezeBottom(void)
{
    _vgaMemBase = _vgaMemPtr;
    _vgaFrozenBase = _vgaMemPtr;
}

void unfreezeBottom(void)
{
    _vgaMemPtr = _vgaRealBase;
    _vgaMemBase = _vgaRealBase;
    _vgaFrozenBase = _vgaRealBase;
}

void loadZone(uint16 zoneNum, bool useError)
{
    VgaPointersEntry *vpe;

    CHECK_BOUNDS(zoneNum, _vgaBufferPointers);

    vpe = _vgaBufferPointers + zoneNum;
    if (vpe->vgaFile1 != NULL) {
        return;
    }

    /* Loading order is important due to resource management */

    loadVGAVideoFile(zoneNum, 2, useError);
    vpe->vgaFile2 = _block;
    vpe->vgaFile2End = _blockEnd;

    loadVGAVideoFile(zoneNum, 1, useError);
    vpe->vgaFile1 = _block;
    vpe->vgaFile1End = _blockEnd;

    vpe->sfxFile = NULL;

    if (loadVGASoundFile(zoneNum, 3)) {
        vpe->sfxFile = _block;
        vpe->sfxFileEnd = _blockEnd;
    }
}

void setZoneBuffers(void)
{
    _zoneBuffers = (byte *)malloc(_vgaMemSize);

    _vgaMemPtr = _zoneBuffers;
    _vgaMemBase = _zoneBuffers;
    _vgaFrozenBase = _zoneBuffers;
    _vgaRealBase = _zoneBuffers;
    _vgaMemEnd = _zoneBuffers + _vgaMemSize;
}

byte *allocBlock(uint32 size)
{
    for (;;) {
        _block = _vgaMemPtr;
        _blockEnd = _block + size;

        if (_blockEnd >= _vgaMemEnd) {
            _vgaMemPtr = _vgaMemBase;
        } else {
            _rejectBlock = false;
            checkNoOverWrite();
            if (_rejectBlock) {
                continue;
            }
            checkRunningAnims();
            if (_rejectBlock) {
                continue;
            }
            checkZonePtrs();
            _vgaMemPtr = _blockEnd;
            /* the pictures that were here are going (the Amiga's
             * converted ones; none is kept for the CD's) */
            amigaCacheForget(_block, _blockEnd);
            return _block;
        }
    }
}

void checkRunningAnims(void)
{
    VgaSprite *vsp;

    if (_videoLockOut & 0x20) {
        return;
    }

    for (vsp = _vgaSprites; vsp->id; vsp++) {
        checkAnims(vsp->zoneNum);
        if (_rejectBlock == true) {
            return;
        }
    }
}

void checkNoOverWrite(void)
{
    VgaPointersEntry *vpe;

    if (_noOverWrite == 0xFFFF) {
        return;
    }

    vpe = &_vgaBufferPointers[_noOverWrite];

    if (vpe->vgaFile1 < _blockEnd && vpe->vgaFile1End > _block) {
        _rejectBlock = true;
        _vgaMemPtr = vpe->vgaFile1End;
    } else if (vpe->vgaFile2 < _blockEnd && vpe->vgaFile2End > _block) {
        _rejectBlock = true;
        _vgaMemPtr = vpe->vgaFile2End;
    } else if (vpe->sfxFile && vpe->sfxFile < _blockEnd && vpe->sfxFileEnd > _block) {
        _rejectBlock = true;
        _vgaMemPtr = vpe->sfxFileEnd;
    } else {
        _rejectBlock = false;
    }
}

void checkAnims(uint a)
{
    VgaPointersEntry *vpe;

    vpe = &_vgaBufferPointers[a];

    if (vpe->vgaFile1 < _blockEnd && vpe->vgaFile1End > _block) {
        _rejectBlock = true;
        _vgaMemPtr = vpe->vgaFile1End;
    } else if (vpe->vgaFile2 < _blockEnd && vpe->vgaFile2End > _block) {
        _rejectBlock = true;
        _vgaMemPtr = vpe->vgaFile2End;
    } else if (vpe->sfxFile && vpe->sfxFile < _blockEnd && vpe->sfxFileEnd > _block) {
        _rejectBlock = true;
        _vgaMemPtr = vpe->sfxFileEnd;
    } else {
        _rejectBlock = false;
    }
}

void checkZonePtrs(void)
{
    uint count = ARRAYSIZE(_vgaBufferPointers);
    VgaPointersEntry *vpe = _vgaBufferPointers;
    do {
        if (((vpe->vgaFile1 < _blockEnd) && (vpe->vgaFile1End > _block)) ||
            ((vpe->vgaFile2 < _blockEnd) && (vpe->vgaFile2End > _block)) ||
            ((vpe->sfxFile < _blockEnd) && (vpe->sfxFileEnd > _block))) {
            vpe->vgaFile1 = NULL;
            vpe->vgaFile1End = NULL;
            vpe->vgaFile2 = NULL;
            vpe->vgaFile2End = NULL;
            vpe->sfxFile = NULL;
            vpe->sfxFileEnd = NULL;
        }
    } while (++vpe, --count);
}
