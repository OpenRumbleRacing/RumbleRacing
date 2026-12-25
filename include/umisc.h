/*
 * This file declares the random number code of UMisc.c. The game has two random number
 * generators, and one function sets the seed of both. Two inline functions change a random
 * integer to a float from 0 to 1.
 */

#ifndef UMISC_H
#define UMISC_H
#include "types.h"

#define RAND_TABLE_SIZE 20
#define RAND_LAG        3
#define PM_MULTIPLIER   16807
#define PM_WRAP         0x80000001U

extern s32 gRandIndexk2;
extern s32 gRandIndexk;

s32 Misc_RandFunc(void);
s32 Misc_Rand2(void);
s32 Misc_PMRand(void);
void Misc_SetSeed(s32 seed);
void Misc_InitModule(s32 seed);
void Misc_CloseModule(void);

#ifdef __MWERKS__
static inline f32 Misc_RandFloat(void)
{
    register s32 bits = Misc_RandFunc();
    register f32 f;

    asm volatile {
        sll bits, bits, 9
        srl bits, bits, 9
        lui $8, 0x3F80
        or bits, bits, $8
        mtc1 bits, f
        mtc1 $8, $f4
        sub.s f, f, $f4
    }
    return f;
}
#else
static inline f32 Misc_RandFloat(void)
{
    union {
        u32 u;
        f32 f;
    } bits;

    bits.u = ((u32)Misc_RandFunc() << 9 >> 9) | 0x3F800000;
    return bits.f - 1.0f;
}
#endif

#ifdef __MWERKS__
static inline f32 Misc_Rand2Float(void)
{
    register s32 bits = Misc_Rand2();
    register f32 f;

    asm volatile {
        sll bits, bits, 9
        srl bits, bits, 9
        lui $8, 0x3F80
        or bits, bits, $8
        mtc1 bits, f
        mtc1 $8, $f4
        sub.s f, f, $f4
    }
    return f;
}
#else
static inline f32 Misc_Rand2Float(void)
{
    union {
        u32 u;
        f32 f;
    } bits;

    bits.u = ((u32)Misc_Rand2() << 9 >> 9) | 0x3F800000;
    return bits.f - 1.0f;
}
#endif

#endif
