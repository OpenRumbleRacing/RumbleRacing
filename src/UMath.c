/*
 * This file makes the tables for fast sine, arctangent and logarithm calculations. The game
 * makes the tables one time, at the start. The file also contains the function that finds an
 * arctangent in the tables.
 */

#include "umath.h"
#include "llmem.h"
#include "clib.h"

f32 logf(f32 x);
f32 atanf(f32 x);

extern f32 *MA_fpAtanTable4_g;
extern f32 *MA_fpAtanTable3_g;
extern f32 *MA_fpAtanTable2_g;
extern f32 *MA_fpAtanTable1_g;
extern f32 *MA_fpLog2Table_g;

STATIC void MF_vInitFastLog2Table(void)
{
    f32 *table = MA_fpLog2Table_g;
    u32 i;

    for (i = 0; i < 0x400; i++) {
        u32 bits = (i << 13) | 0x3F800000;

        *table++ = 1.442695f * logf(*(f32 *)&bits);
    }
}

void MF_vInitOnce(void)
{
    s32 i;

    MA_fpSinTable_g = Mem_AllocFunc(0x10000, 0x10);
    MA_fpAtanTable1_g = Mem_AllocFunc(0x10000, 0x10);
    MA_fpAtanTable2_g = Mem_AllocFunc(0x10000, 0x10);
    MA_fpAtanTable3_g = Mem_AllocFunc(0x10000, 0x10);
    MA_fpAtanTable4_g = Mem_AllocFunc(0x10000, 0x10);
    MA_fpLog2Table_g = Mem_AllocFunc(0x1000, 0x10);
    for (i = 0; i < 0x4000; i++) {
        MA_fpSinTable_g[i] = sinf(2.0f * 3.14159265f / 16384.0f * i);
    }
    for (i = 0; i < 0x4000; i++) {
        MA_fpAtanTable1_g[i] = atanf(1.0f / 16384.0f * i);
    }
    for (i = 0; i < 0x4000; i++) {
        MA_fpAtanTable2_g[i] = atanf(1.0f + 3.0f / 16384.0f * i);
    }
    for (i = 0; i < 0x4000; i++) {
        MA_fpAtanTable3_g[i] = atanf(3.0f + 50.0f / 16384.0f * i);
    }
    for (i = 0; i < 0x4000; i++) {
        MA_fpAtanTable4_g[i] = atanf(50.0f + 1000.0f / 16384.0f * i);
    }
    MF_vInitFastLog2Table();
}

void MF_vCloseOnce(void)
{
    Mem_FreeFunc(MA_fpAtanTable1_g);
    Mem_FreeFunc(MA_fpAtanTable2_g);
    Mem_FreeFunc(MA_fpAtanTable3_g);
    Mem_FreeFunc(MA_fpAtanTable4_g);
    Mem_FreeFunc(MA_fpSinTable_g);
}

void MF_vInitModule(void)
{
}

void MF_vCloseModule(void)
{
}

f32 float_Atan(f32 x)
{
    u8 negative = 0;
    f32 angle;

    if (x < 0.0f) {
        x = -x;
        negative = 1;
    }
    if (x >= 1000.0f) {
        angle = 3.14159265f / 2.0f;
    } else if (x >= 50.0f) {
        angle = MA_fpAtanTable4_g[FloatToInt(16.384f * (x - 50.0f))];
    } else if (x >= 3.0f) {
        angle = MA_fpAtanTable3_g[FloatToInt(327.68f * (x - 3.0f))];
    } else if (x >= 1.0f) {
        angle = MA_fpAtanTable2_g[FloatToInt(5461.3335f * (x - 1.0f))];
    } else {
        angle = MA_fpAtanTable1_g[FloatToInt(16384.0f * x)];
    }
    if (negative) {
        angle = -angle;
    }
    return angle;
}

GLOBAL(f32 *MA_fpLog2Table_g);
GLOBAL(f32 *MA_fpAtanTable4_g);
GLOBAL(f32 *MA_fpAtanTable3_g);
GLOBAL(f32 *MA_fpAtanTable2_g);
GLOBAL(f32 *MA_fpAtanTable1_g);
GLOBAL(f32 *MA_fpSinTable_g);
