/*
 * This file controls memory pools. A memory pool is one memory block that contains many
 * small blocks of the same size. The file makes and deletes a pool, gives a free block to
 * the caller and puts a block back into the pool. The stream code, the kernel and the static
 * actors use these pools.
 */

#include "umempool.h"
#include "ucirc.h"

MemPool *CreateMemPoolFunc(s32 count, s32 size, s32 flags)
{
    MemPool *pool;
    PoolBlock *block;
    PoolBlock *next;
    s32 total;
    s32 blockSize;

    blockSize = (size + 15) & ~15;
    total = count * blockSize + sizeof(MemPool);
    pool = Circular_MemAllocFunc(total, flags, 16);
    if (pool) {
        pool->count = count;
        pool->numFree = count;
        pool->blockSize = blockSize;
        pool->end = (u8 *)(total + (s32)pool);
        next = NULL;
        block = (PoolBlock *)(pool + 1);
        while (count--) {
            block->next = next;
            next = block;
            block = (PoolBlock *)((u8 *)block + blockSize);
        }
        pool->firstFree = next;
    }
    return pool;
}

void DeleteMemPool(MemPool *pool)
{
    Circular_MemFreeFunc(pool);
}

void *AllocPoolMem(MemPool *pool)
{
    PoolBlock *block = pool->firstFree;

    if (block) {
        pool->firstFree = block->next;
        pool->numFree--;
    }
    return block;
}

void ReturnPoolMem(MemPool *pool, void *block)
{
    ((PoolBlock *)block)->next = pool->firstFree;
    pool->firstFree = (PoolBlock *)block;
    pool->numFree++;
}
