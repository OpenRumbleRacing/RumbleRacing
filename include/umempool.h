/*
 * This file declares the memory pool, which contains a fixed number of blocks of the same
 * size. Other modules use its functions to create a pool, to get a block and to return a
 * block.
 */

#ifndef UMEMPOOL_H
#define UMEMPOOL_H
#include "types.h"

typedef struct PoolBlock {
    struct PoolBlock *next;
} PoolBlock;

typedef struct {
    s32        blockSize;
    u8        *end;
    u16        count;
    u16        numFree;
    PoolBlock *firstFree;
} MemPool;

MemPool *CreateMemPoolFunc(s32 count, s32 size, s32 flags);
void  DeleteMemPool(MemPool *pool);
void *AllocPoolMem(MemPool *pool);
void  ReturnPoolMem(MemPool *pool, void *block);

#endif
