/*
 * This file declares the video memory manager of LLVMem.c. The manager keeps a list of the
 * free areas and a list of the used areas. The file also declares the functions that add a
 * node to these lists or remove a node from them.
 */

#ifndef LLVMEM_H
#define LLVMEM_H
#include "types.h"

typedef struct VA_Node {
    struct VA_Node *next;
    struct VA_Node *prev;
    s32 size;
    s32 start;
} VA_Node;

typedef struct {
    VA_Node *free;
    VA_Node *used;
    s32      available;
    VA_Node  nodes[64];
    VA_Node *unusedBlocks;
    s32      base;
} VA_MemoryMgr;
ASSERT_SIZE(VA_MemoryMgr, 0x414);

void VA_vListInsertAfer(VA_Node *node, VA_Node *added);
void VA_vListDetach(VA_Node *node);
VA_Node *VA_spListRemove(VA_Node *head, VA_Node *node);
void VA_vMemoryMgrInit(VA_MemoryMgr *mgr, s32 end, s32 base);
void VA_vMemoryMgrClose(VA_MemoryMgr *mgr);

#endif
