/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Derived from ScummVM's AGOS engine (engines/agos), Copyright (C) the
 * ScummVM Team, GPL-2.0-or-later
 */

/*
 * items.c: the items, their children and the tree they make: allocating
 * them, finding a child of a type, moving an item to a new parent. From
 * items.cpp, as far as Simon 1 reaches it; its createPlayer is in res.c,
 * with the rest of reading GAMEPC, and getNextItemPtr and its kind are
 * in script.c, with the rest of reading a script. Nothing in rooms.cpp or
 * contain.cpp is reached by Simon 1: their doors, exits, super rooms,
 * room files and container sizes and weights are other games'.
 */

#include <stdlib.h>

#include "agos.h"

/* --- the item heap ------------------------------------------------------- */

Child *allocateChildBlock(Item *i, uint type, uint size)
{
    Child *child = (Child *)allocateItem(size);
    child->next = i->children;
    i->children = child;
    child->type = type;
    return child;
}

/* new byte[size](), zeroed, kept in _itemHeap to be freed at the end */
void *allocateItem(uint size)
{
    byte *item = (byte *)calloc(1, size);

    if (item == NULL) {
        error("allocateItem: Out of memory for %u bytes", size);
    }
    if (_itemHeapCount == _itemHeapCap) {
        uint cap = (_itemHeapCap != 0) ? _itemHeapCap * 2 : 256;
        byte **heap = (byte **)realloc(_itemHeap, cap * sizeof(byte *));

        if (heap == NULL) {
            error("allocateItem: Out of memory for the item heap");
        }
        _itemHeap = heap;
        _itemHeapCap = cap;
    }
    _itemHeap[_itemHeapCount++] = item;
    return item;
}

/* Common::Array::clear: the list goes, the items in it stay */
void allocItemHeap(void)
{
    free(_itemHeap);
    _itemHeap = NULL;
    _itemHeapCount = 0;
    _itemHeapCap = 0;
}

/* --- icons (Elvira 2's, which Simon 1 inherits) -------------------------- */

bool hasIcon(Item *item)
{
    SubObject *child = (SubObject *)findChildOfType(item, kObjectType);
    return (child && (child->objectFlags & kOFIcon) != 0);
}

uint itemGetIconNumber(Item *item)
{
    SubObject *child = (SubObject *)findChildOfType(item, kObjectType);
    uint offs;

    if (child == NULL || !(child->objectFlags & kOFIcon)) {
        return 0;
    }

    offs = getOffsetOfChild2Param(child, 0x10);
    return child->objectFlagValue[offs];
}

/* --- items and their children -------------------------------------------- */

void setItemState(Item *item, int value)
{
    item->state = value;
}

Child *findChildOfType(Item *i, uint type)
{
    Item *b = NULL;
    Child *child = i->children;

    for (; child; child = child->next) {
        if (child->type == type) {
            return child;
        }
        if (child->type == 255) {
            b = derefItem(((SubInherit *)(child))->inMaster);
        }
    }
    if (b) {
        child = b->children;
        for (; child; child = child->next) {
            if (child->type == type) {
                return child;
            }
        }
    }

    return NULL;
}

void setUserFlag(Item *item, int a, int b)
{
    SubUserFlag *subUserFlag;

    subUserFlag = (SubUserFlag *)findChildOfType(item, kUserFlagType);
    if (subUserFlag == NULL) {
        subUserFlag = (SubUserFlag *)allocateChildBlock(item, kUserFlagType, sizeof(SubUserFlag));
    }

    if (a < 0 || a > 7) {
        return;
    }

    subUserFlag->userFlags[a] = b;
}

bool isRoom(Item *item)
{
    return findChildOfType(item, kRoomType) != NULL;
}

bool isObject(Item *item)
{
    return findChildOfType(item, kObjectType) != NULL;
}

/* where the value of a property is among an object's values: one for
 * each flag set below it */
uint getOffsetOfChild2Param(SubObject *child, uint prop)
{
    uint m = 1;
    uint offset = 0;
    while (m != prop) {
        if (child->objectFlags & m) {
            offset++;
        }
        m *= 2;
    }
    return offset;
}

Item *me(void)
{
    if (_currentPlayer) {
        return _currentPlayer;
    }
    return _dummyItem1;
}

Item *actor(void)
{
    error("actor: is this code ever used?");
}

/* --- the tree ------------------------------------------------------------ */

void setItemParent(Item *item, Item *parent)
{
    Item *old_parent = derefItem(item->parent);

    if (item == parent) {
        error("setItemParent: Trying to set item as its own parent");
    }

    /* unlink it if it has a parent */
    if (old_parent) {
        unlinkItem(item);
    }
    itemChildrenChanged(old_parent);
    linkItem(item, parent);
    itemChildrenChanged(parent);
}

void itemChildrenChanged(Item *item)
{
    int i;
    WindowBlock *window;

    if (_noParentNotify) {
        return;
    }

    mouseOff();

    for (i = 0; i != 8; i++) {
        window = _windowArray[i];
        if (window && window->iconPtr && window->iconPtr->itemRef == item) {
            if (_fcsData1[i]) {
                _fcsData2[i] = true;
            } else {
                _fcsData2[i] = false;
                drawIconArray(i, item, window->iconPtr->line, window->iconPtr->classMask);
            }
        }
    }

    mouseOn();
}

void unlinkItem(Item *item)
{
    Item *first, *parent, *next;

    /* can't unlink item without parent */
    if (item->parent == 0) {
        return;
    }

    /* get parent and first child of parent */
    parent = derefItem(item->parent);
    first = derefItem(parent->child);

    /* the node to remove is first in the parent's children? */
    if (first == item) {
        parent->child = item->next;
        item->parent = 0;
        item->next = 0;
        return;
    }

    for (;;) {
        if (!first) {
            error("unlinkItem: parent empty");
        }
        if (first->next == 0) {
            error("unlinkItem: parent does not contain child");
        }

        next = derefItem(first->next);
        if (next == item) {
            first->next = next->next;
            item->parent = 0;
            item->next = 0;
            return;
        }
        first = next;
    }
}

void linkItem(Item *item, Item *parent)
{
    uint id;
    /* Don't allow that an item that is already linked is relinked */
    if (item->parent) {
        return;
    }

    id = itemPtrToID(parent);
    item->parent = id;

    if (parent != NULL) {
        item->next = parent->child;
        parent->child = itemPtrToID(item);
    } else {
        item->next = 0;
    }
}

Item *derefItem(uint item)
{
    if (item >= _itemArraySize) {
        error("derefItem: invalid item %d", item);
    }
    return _itemArrayPtr[item];
}

/* the next of the items findInByClass started on (subroutine.c's
 * rescanner); nothing in Simon 1 starts one, so _findNextPtr stays
 * as it is */
Item *nextInByClass(Item *i, int16 m)
{
    i = _findNextPtr;
    while (i) {
        if (i->classFlags & m) {
            _findNextPtr = derefItem(i->next);
            return i;
        }
        if (m == 0) {
            _findNextPtr = derefItem(i->next);
            return i;
        }
        i = derefItem(i->next);
    }
    return NULL;
}

uint itemPtrToID(Item *id)
{
    uint i;
    for (i = 0; i != _itemArraySize; i++) {
        if (_itemArrayPtr[i] == id) {
            return i;
        }
    }
    error("itemPtrToID: not found");
}
