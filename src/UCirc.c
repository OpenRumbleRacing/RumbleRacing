/*
 * This file controls the main memory buffer of the game. It gives memory blocks from the start
 * or the end of the buffer, and it makes them free again. If the buffer has no space, it uses
 * the memory of the system. It also calculates the total free memory and finds the largest
 * free block. Most modules get their memory here.
 */

#include "ucirc.h"

#include "llmem.h"

#define MAX_BOUNDS 0x403

typedef struct FillBlock {
    s32 size;
    struct FillBlock *next;
} FillBlock;

extern u8    gCircularInitiated;
extern s32   gAllocatedStandard;
extern s32   gAllocatedCircular;
extern s32   gBufferSize;
extern void *gMemoCircularBuffer;
extern s32   gMaxFragmentation75Percent;
extern s32   gMaxFragmentation;
extern s32   gCurrentBlock;
extern s32   gNbBlocks;
extern s32  *gInfoBlocks;

void *Mem_set(void *p, s32 value, s32 size);
void *Mem_cpy(void *dst, void *src, s32 size);
void *Mem_move(void *dst, void *src, s32 size);

#pragma pack(1)
typedef struct {
    s32 value;
} CrashCode;
#pragma pack()
#define CRASH(code) (((CrashCode *)1)->value = (code))

static inline void DisableInterrupts(void)
{
#ifdef __MWERKS__
    register u32 status;

    do {
        asm {
            .p2align 3
            di
            sync.p
            mfc0 status, $12
        }
    } while (status & 0x10000);
#endif
}

static inline void EnableInterrupts(void)
{
#ifdef __MWERKS__
    asm {
        ei
    }
#endif
}

s32 Circular_GetFragmentationState(void)
{
    return gNbBlocks >= gMaxFragmentation75Percent;
}

void Circular_FinalCleanUp(void)
{
    if (gMemoCircularBuffer) {
        Mem_FreeFunc(gMemoCircularBuffer);
    }
    if (gInfoBlocks) {
        Mem_FreeFunc(gInfoBlocks);
    }
    gMemoCircularBuffer = NULL;
    gInfoBlocks = NULL;
}

void Circular_InitOnceAfterBoot(void)
{
    gMaxFragmentation = MAX_BOUNDS;
    gMaxFragmentation75Percent = MAX_BOUNDS * 3 / 4;
    gMemoCircularBuffer = NULL;
    gInfoBlocks = NULL;
    gInfoBlocks = Mem_AllocFunc((MAX_BOUNDS + 1) * sizeof(s32), 16);
    gBufferSize = 0x1C6F000;
    gMemoCircularBuffer = Mem_AllocFunc(gBufferSize, 16);
    if (gMemoCircularBuffer == NULL) {
        while (gMemoCircularBuffer == NULL) {
            gBufferSize -= 0x1000;
            gMemoCircularBuffer = Mem_AllocFunc(gBufferSize, 16);
        }
    }
}

void Circular_InitModule(void)
{
    s32 size = gBufferSize;

#ifndef VERSION_RELEASE
    gAllocatedCircular = 0;
    gAllocatedStandard = 0;
#endif
    Mem_set(gMemoCircularBuffer, 0, size);
    gInfoBlocks[0] = (s32)gMemoCircularBuffer;
    gInfoBlocks[1] = (s32)gMemoCircularBuffer;
    gInfoBlocks[2] = (s32)gMemoCircularBuffer + size;
    gInfoBlocks[3] = gInfoBlocks[2];
    gNbBlocks = 3;
    gCurrentBlock = 1;
#ifndef VERSION_RELEASE
    gCircularInitiated = 1;
#endif
}

void Circular_CloseModule(void)
{
#ifndef VERSION_RELEASE
    gCircularInitiated = 0;
#endif
}

STATIC s32 Circular_FindNextFreeBloc(s32 size)
{
    s32 *p;
    s32 i;

    p = gInfoBlocks + gCurrentBlock;
    for (i = gCurrentBlock; i < gNbBlocks; i += 2) {
        if (p[1] - p[0] >= size) {
            return i;
        }
        p += 2;
    }
    p = gInfoBlocks + 1;
    for (i = 1; i < gCurrentBlock; i += 2) {
        if (p[1] - p[0] >= size) {
            return i;
        }
        p += 2;
    }
    return -1;
}

s32 Circular_ComputeTotalFreeMem(void)
{
    s32 *p = gInfoBlocks + 1;
    s32 total = 0;
    s32 i;

    for (i = 1; i < gNbBlocks; i += 2) {
        total += p[1] - p[0];
        p += 2;
    }
    return total;
}

STATIC s32 Circular_FindPreviousFreeBloc(s32 size)
{
    s32 i;
    s32 *p;

    i = gCurrentBlock - 2;
    p = gInfoBlocks + i;
    while (i > 0) {
        if (p[1] - p[0] >= size) {
            return i;
        }
        i -= 2;
        p -= 2;
    }
    i = gNbBlocks - 2;
    p = gInfoBlocks + i;
    while (i >= gCurrentBlock) {
        if (p[1] - p[0] >= size) {
            return i;
        }
        p -= 2;
        i -= 2;
    }
    return -1;
}

STATIC s32 Circular_FindPreviousSmallestFreeBloc(s32 size)
{
    s32 *p;
    s32 i;
    s32 free;
    s32 smallest = 0x40000000;
    s32 best = -1;

    i = gCurrentBlock - 2;
    p = gInfoBlocks + i;
    while (i > 0) {
        free = p[1] - p[0];
        if (free == size) {
            return i;
        }
        if (free >= size && free <= smallest) {
            smallest = free;
            best = i;
        }
        i -= 2;
        p -= 2;
    }
    i = gNbBlocks - 2;
    p = gInfoBlocks + i;
    while (i >= gCurrentBlock) {
        free = p[1] - p[0];
        if (free == size) {
            return i;
        }
        if (free >= size && free <= smallest) {
            smallest = free;
            best = i;
        }
        p -= 2;
        i -= 2;
    }
    return best;
}

void *Circular_MemAllocFunc(s32 size, s32 flags, s32 align)
{
    s32 *header;
    s32 block;
    s32 *p;
    s32 wanted;
    s32 retry;

    DisableInterrupts();
    if (align < 2) {
        align = 16;
    }
    wanted = size;
#ifndef VERSION_RELEASE
    if (flags && !gCircularInitiated) {
        return NULL;
    }
#endif
    if (size == 0) {
        return NULL;
    }
    retry = 1;
    p = NULL;
again:
    switch (flags) {
    case 0:
        p = Mem_AllocFunc(size, (u8)align);
        if (p == NULL && retry) {
            flags = 2;
            retry = 0;
            goto again;
        }
#ifndef VERSION_RELEASE
        gAllocatedStandard += size;
#endif
        break;
    case 2:
        size += align + 7;
        if (size % 4) {
            size += 4 - size % 4;
        }
        block = Circular_FindNextFreeBloc(size);
        if (block < 0) {
            size = wanted;
            flags = 0;
            retry = 0;
            goto again;
        }
        gCurrentBlock = block;
        p = (s32 *)gInfoBlocks[block];
        header = p + 2;
        p = header;
        if ((s32)header & (align - 1)) {
            header = (s32 *)((s32)header + (align - ((s32)header & (align - 1))));
            p = header;
        }
        *--header = size;
        *--header = gInfoBlocks[block];
        gInfoBlocks[block] += size;
        if (gInfoBlocks[block] == gInfoBlocks[block + 1] && gNbBlocks > 3) {
            Mem_cpy(gInfoBlocks + block, gInfoBlocks + block + 2, (gNbBlocks - block - 1) * sizeof(s32));
            gNbBlocks -= 2;
        }
#ifndef VERSION_RELEASE
        gAllocatedCircular += size;
#endif
        break;
    case 1:
    case 4:
        size += align + 7;
        if (size % 4) {
            size += 4 - size % 4;
        }
        if (flags == 1) {
            block = Circular_FindPreviousFreeBloc(size);
        } else {
            block = Circular_FindPreviousSmallestFreeBloc(size);
        }
        if (block < 0) {
            size = wanted;
            flags = 0;
            retry = 0;
            goto again;
        }
        gInfoBlocks[block + 1] -= size;
        p = (s32 *)gInfoBlocks[block + 1];
        header = p + 2;
        p = header;
        if ((s32)header & (align - 1)) {
            header = (s32 *)((s32)header + (align - ((s32)header & (align - 1))));
            p = header;
        }
        *--header = size;
        *--header = gInfoBlocks[block + 1];
        if (gInfoBlocks[block] == gInfoBlocks[block + 1] && gNbBlocks > 3) {
            Mem_cpy(gInfoBlocks + block, gInfoBlocks + block + 2, (gNbBlocks - block - 1) * sizeof(s32));
            gNbBlocks -= 2;
            if (gCurrentBlock >= block + 2) {
                gCurrentBlock -= 2;
            }
        }
#ifndef VERSION_RELEASE
        gAllocatedCircular += size;
#endif
        break;
    }
    EnableInterrupts();
    return p;
}

STATIC s32 Circular_FindBloc(s32 address)
{
    s32 high;
    s32 *p;
    s32 low;
    s32 middle;

    high = gNbBlocks - 1;
    low = 0;
    p = gInfoBlocks;
    while (high - low >= 2) {
        middle = (low + high) / 2;
        if (address < p[middle]) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return p[high] <= address ? high : low;
}

void Circular_MemFreeFunc(void *ptr)
{
    s32 *p = ptr;
    s32 bound;
    s32 start;
    s32 end;
#ifndef VERSION_RELEASE
    u32 code;
#endif

    DisableInterrupts();
    if ((s32)p >= gInfoBlocks[0] && (s32)p < gInfoBlocks[gNbBlocks]) {
#ifndef VERSION_RELEASE
        gAllocatedCircular -= p[-1];
#endif
        start = p[-2];
        end = start + p[-1];
        bound = Circular_FindBloc(start);
        if (start == gInfoBlocks[bound]) {
            if (end == gInfoBlocks[bound + 1]) {
                if (bound != 0 && bound != gNbBlocks - 1) {
                    Mem_cpy(gInfoBlocks + bound, gInfoBlocks + bound + 2, (gNbBlocks - bound - 1) * sizeof(s32));
                    gNbBlocks -= 2;
                    if (gCurrentBlock >= bound) {
                        gCurrentBlock -= 2;
                    }
                } else if (bound == 0) {
                    gInfoBlocks[1] = start;
                } else {
                    gInfoBlocks[bound] = end;
                }
            } else if (bound > 0) {
                gInfoBlocks[bound] = end;
            } else {
#ifndef VERSION_RELEASE
                if (gNbBlocks >= gMaxFragmentation) {
                    code = 0xDEADBEE1;
                    goto crash;
                }
#endif
                Mem_move(&gInfoBlocks[3], &gInfoBlocks[1], gNbBlocks * sizeof(s32));
                gInfoBlocks[1] = start;
                gInfoBlocks[2] = end;
                gNbBlocks += 2;
                gCurrentBlock += 2;
            }
        } else if (end == gInfoBlocks[bound + 1]) {
            if (bound + 1 < gNbBlocks) {
                gInfoBlocks[bound + 1] = start;
            } else {
#ifndef VERSION_RELEASE
                if (gNbBlocks >= gMaxFragmentation) {
                    code = 0xDEADBEE2;
                    goto crash;
                }
#endif
                gInfoBlocks[gNbBlocks + 2] = gInfoBlocks[gNbBlocks];
                gInfoBlocks[gNbBlocks] = start;
                gInfoBlocks[gNbBlocks + 1] = end;
                gNbBlocks += 2;
            }
        } else {
#ifndef VERSION_RELEASE
            if (gNbBlocks >= gMaxFragmentation) {
                code = 0xDEADBEE3;
                goto crash;
            }
#endif
            Mem_move(gInfoBlocks + bound + 3, gInfoBlocks + bound + 1, (gNbBlocks - bound) * sizeof(s32));
            gNbBlocks += 2;
            if (bound < gCurrentBlock) {
                gCurrentBlock += 2;
            }
            gInfoBlocks[bound + 1] = start;
            gInfoBlocks[bound + 2] = end;
        }
    } else {
#ifndef VERSION_RELEASE
        gAllocatedStandard -= Mem_Size(p);
#endif
        Mem_FreeFunc(p);
    }
    EnableInterrupts();
#ifndef VERSION_RELEASE
    return;
crash:
    CRASH(code);
#endif
}

FillBlock *Fill(s32 *total)
{
    FillBlock *block;
    s32 sum;
    FillBlock *first;
    FillBlock *last;
    s32 size;

    sum = 0;
    size = 0x800000;
    last = NULL;
    first = NULL;
    do {
        size *= 2;
        do {
            size >>= 1;
            block = Mem_AllocFunc(size, 4);
        } while (block == NULL && size > 8);
        if (block) {
            block->size = size;
            sum += size;
            block->next = NULL;
            if (first) {
                last->next = block;
            } else {
                first = block;
            }
            last = block;
        }
    } while (size - 0x400 > 0);
    *total = sum;
    return first;
}

void Release(FillBlock *block)
{
    FillBlock *next;

    if (!block) {
        return;
    }
    do {
        next = block->next;
        Mem_FreeFunc(block);
        block = next;
    } while (block);
}

s32 Circular_GetBiggerBlock(void)
{
    s32 i;
    s32 *p = gInfoBlocks + 2;
    s32 biggest = 0;

    for (i = 2; i <= gNbBlocks; i += 2) {
        if (p[0] - p[-1] > biggest) {
            biggest = p[0] - p[-1];
        }
        p += 2;
    }
    return biggest;
}

GLOBAL(u8 gCircularInitiated);
GLOBAL(s32 gAllocatedStandard);
GLOBAL(s32 gAllocatedCircular);
GLOBAL(s32 gBufferSize);
GLOBAL(void *gMemoCircularBuffer);
GLOBAL(s32 gMaxFragmentation75Percent);
GLOBAL(s32 gMaxFragmentation);
GLOBAL(s32 gCurrentBlock);
GLOBAL(s32 gNbBlocks);
GLOBAL(s32 *gInfoBlocks);
