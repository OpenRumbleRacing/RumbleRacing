/*
 * This file calculates pseudo-random numbers for the game. It has two independent number
 * tables and a function that fills them from one start value. Other modules call this file
 * when they need a random number.
 */

#include "umisc.h"

static s32 gRand = (s32)0x89696798;

s32 gRandIndexk2;
static s32 gRandTable2[RAND_TABLE_SIZE];
s32 gRandIndexk;
static s32 gRandTable[RAND_TABLE_SIZE];

s32 Misc_RandFunc(void)
{
    s32 j;
    s32 i;

    i = gRandIndexk - 1;
    j = i + RAND_LAG;
    if (i < 0) {
        i = RAND_TABLE_SIZE - 1;
    } else if (j > RAND_TABLE_SIZE - 1) {
        j -= RAND_TABLE_SIZE;
    }

    gRandIndexk = i;

    gRandTable[i] += gRandTable[j];
    return gRandTable[i];
}

s32 Misc_Rand2(void)
{
    s32 j;
    s32 i;

    i = gRandIndexk2 - 1;
    j = i + RAND_LAG;
    if (i < 0) {
        i = RAND_TABLE_SIZE - 1;
    } else if (j > RAND_TABLE_SIZE - 1) {
        j -= RAND_TABLE_SIZE;
    }
    gRandIndexk2 = i;
    gRandTable2[i] += gRandTable2[j];
    return gRandTable2[i];
}

s32 Misc_PMRand(void)
{
    u32 hi = (u32)gRand >> 16;
    u32 lo = (u32)gRand & 0xFFFF;
    u32 p_hi = PM_MULTIPLIER * hi;
    u32 p_lo = PM_MULTIPLIER * lo;

    gRand = (s32)((p_hi >> 15) + (((p_hi & 0x7FFF) << 16) + p_lo));
    if (gRand < 0) {
        gRand += PM_WRAP;
    }
    return gRand;
}

void Misc_SetSeed(s32 seed)
{
    s32 i;

    gRand = seed;
    gRandIndexk = RAND_TABLE_SIZE;
    gRandIndexk2 = RAND_TABLE_SIZE;

    for (i = 0; i < RAND_TABLE_SIZE; i++) {
        gRandTable[i] = Misc_PMRand();
    }
    for (i = 0; i < RAND_TABLE_SIZE; i++) {
        gRandTable2[i] = Misc_PMRand();
    }
}

void Misc_InitModule(s32 seed)
{
    Misc_SetSeed(seed);
}

void Misc_CloseModule(void)
{
}
