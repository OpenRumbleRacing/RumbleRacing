/*
 * This file controls the use of the video memory. It keeps a sorted list of the free blocks
 * and a sorted list of the used blocks. When a module needs memory, the file uses a free
 * block of the same size or a part of the largest free block. When a module releases a
 * block, the file joins it with the adjacent free blocks. The file can also find space for a
 * 4-bit image in the unused bits of a Z buffer. The textures, fonts, pictures and movies use
 * this memory.
 */

#include "llvmem.h"

extern s8           VA_sgBlockInterleavingIndex[4][8];
extern VA_MemoryMgr VA_gspZMemoryMgr[2];

s32      VA_iMemoryMgrGetBiggestBlockSize(VA_MemoryMgr *mgr);
VA_Node *VA_spMemoryMgrGetUnusedBlockStruct(VA_MemoryMgr *mgr);
VA_Node *VA_spMemoryMgrMerge(VA_MemoryMgr *mgr, VA_Node *head, VA_Node *freed);
void     VA_vListInsertBefore(VA_Node *node, VA_Node *added);
VA_Node *VA_spListInsertSorted(VA_Node *head, VA_Node *added);

static inline s32 VA_GetBiggestZBlockSize(s32 index)
{
    return VA_iMemoryMgrGetBiggestBlockSize(&VA_gspZMemoryMgr[(u8)index]);
}

void VA_vMemoryMgrInit(VA_MemoryMgr *mgr, s32 end, s32 base)
{
    VA_Node *block;
    s32 i;

    mgr->base = base;
    mgr->available = end - base;
    mgr->nodes[0].prev = mgr->nodes[0].next = mgr->unusedBlocks = &mgr->nodes[0];
    for (i = 1; i < 64; i++) {
        VA_vListInsertAfer(mgr->unusedBlocks, &mgr->nodes[i]);
    }
    mgr->used = NULL;
    block = VA_spMemoryMgrGetUnusedBlockStruct(mgr);
    block->size = mgr->available;
    block->start = 0;
    mgr->free = block;
}

void VA_vMemoryMgrClose(VA_MemoryMgr *mgr)
{
}

s32 VA_iMemoryMgrAlloc(VA_MemoryMgr *mgr, s32 blocks)
{
    VA_Node *first = mgr->free;
    VA_Node *best = first;
    VA_Node *block = first;
    VA_Node *used;

    do {
        if (block->size == blocks) {
            best = block;
            break;
        }
        if (best->size < block->size) {
            best = block;
        }
        block = block->next;
    } while (block != first);
    if (best->size == blocks) {
        mgr->free = VA_spListRemove(mgr->free, best);
        used = best;
    } else {
        used = VA_spMemoryMgrGetUnusedBlockStruct(mgr);
        used->size = blocks;
        used->start = best->start;
        best->size -= blocks;
        best->start += blocks;
    }
    mgr->used = VA_spListInsertSorted(mgr->used, used);
    mgr->available -= blocks;
    return used->start + mgr->base;
}

s32 VA_iMemoryMgrGetAvailableMemory(VA_MemoryMgr *mgr, s32 *biggest)
{
    if (biggest) {
        *biggest = VA_iMemoryMgrGetBiggestBlockSize(mgr);
    }
    return mgr->available;
}

void VA_vMemoryMgrFree(VA_MemoryMgr *mgr, s32 address)
{
    VA_Node *block = mgr->used;
    s32 start = address - mgr->base;

    do {
        if (block->start == start) {
            mgr->available += block->size;
            mgr->used = VA_spListRemove(mgr->used, block);
            mgr->free = VA_spListInsertSorted(mgr->free, block);
            mgr->free = VA_spMemoryMgrMerge(mgr, mgr->free, block);
            return;
        }
        block = block->next;
    } while (block != mgr->used);
}

s32 VA_iMemoryMgrGetBiggestBlockSize(VA_MemoryMgr *mgr)
{
    VA_Node *block;
    VA_Node *best;

    if (!mgr->available) {
        return 0;
    }
    best = mgr->free;
    block = best;
    do {
        if (block->size > best->size) {
            best = block;
        }
        block = block->next;
    } while (block != mgr->free);
    return best->size;
}

void VA_vMemoryMgrAddBlockToUnusedBlockStructs(VA_MemoryMgr *mgr, VA_Node *block)
{
    VA_vListInsertAfer(mgr->unusedBlocks, block);
}

static inline u8 VA_boIsAlone(VA_Node *node)
{
    return node->next == node;
}

VA_Node *VA_spMemoryMgrGetUnusedBlockStruct(VA_MemoryMgr *mgr)
{
    VA_Node *block = mgr->unusedBlocks;

    if (VA_boIsAlone(block)) {
        return NULL;
    }
    mgr->unusedBlocks = block->next;
    VA_vListDetach(block);
    return block;
}

VA_Node *VA_spMemoryMgrMerge(VA_MemoryMgr *mgr, VA_Node *head, VA_Node *freed)
{
    VA_Node *block = freed->prev;
    VA_Node *next;
    s32 i;

    for (i = 0; i < 2; i++) {
        if (head->next == head) {
            return head;
        }
        next = block->next;
        if (next->start == block->start + block->size) {
            block->size += next->size;
            head = VA_spListRemove(head, next);
            VA_vMemoryMgrAddBlockToUnusedBlockStructs(mgr, next);
        } else {
            block = next;
        }
    }
    return head;
}

void VA_vListInsertAfer(VA_Node *node, VA_Node *added)
{
    if (node) {
        added->next = node->next;
        added->prev = node;
        if (node->next) {
            node->next->prev = added;
        }
        node->next = added;
    }
}

void VA_vListInsertBefore(VA_Node *node, VA_Node *added)
{
    if (node) {
        added->next = node;
        added->prev = node->prev;
        if (node->prev) {
            node->prev->next = added;
        }
        node->prev = added;
    }
}

void VA_vListDetach(VA_Node *node)
{
    node->prev->next = node->next;
    node->next->prev = node->prev;
    node->prev = node;
    node->next = node;
}

VA_Node *VA_spListRemove(VA_Node *head, VA_Node *node)
{
    if (node == node->next) {
        head = NULL;
    } else {
        if (node == head) {
            head = node->next;
        }
        node->prev->next = node->next;
        node->next->prev = node->prev;
        node->prev = node;
        node->next = node;
    }
    return head;
}

VA_Node *VA_spListInsertSorted(VA_Node *head, VA_Node *added)
{
    VA_Node *node;

    if (!head) {
        return added;
    }
    node = head;
    do {
        if (added->start < node->start) {
            VA_vListInsertBefore(node, added);
            if (node == head) {
                head = added;
            }
            return head;
        }
        node = node->next;
    } while (node != head);
    VA_vListInsertBefore(node, added);
    return head;
}

s32 VA_iTextureAllocZ(s32 width, s32 height)
{
    s32 pagesX = (width + 63) / 64;
    s32 pagesY = (height + 31) / 32;
    s32 lastX = (width - 1) % 64 / 8;
    s32 lastY = (height - 1) % 32 / 8;
    s32 x;
    s32 y;
    s32 lastBlock = VA_sgBlockInterleavingIndex[0][0];
    s32 blocks;
    s32 size;
    s32 i;
    s32 best;
    s32 biggest;

    for (y = 0; y <= lastY; y++) {
        for (x = 0; x <= lastX; x++) {
            if (lastBlock < VA_sgBlockInterleavingIndex[y][x]) {
                lastBlock = VA_sgBlockInterleavingIndex[y][x];
            }
        }
    }
    blocks = lastBlock + 1 + (pagesX * pagesY * 32 - 1);
    biggest = VA_GetBiggestZBlockSize(best = 0);
    for (i = 0; i < 2; i++) {
        size = VA_GetBiggestZBlockSize(i);
        if (biggest < size) {
            biggest = size;
            best = i;
        }
    }
    size = VA_iMemoryMgrAlloc(&VA_gspZMemoryMgr[best], blocks);
    return size + (best << 16);
}

GLOBAL(s8 VA_sgBlockInterleavingIndex[4][8]);
GLOBAL(u8 VA_gsVMemoryMgr[0x414]);
GLOBAL(VA_MemoryMgr VA_gspZMemoryMgr[2]);
