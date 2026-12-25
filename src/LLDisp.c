/*
 * This file controls the display hardware. It starts the graphics hardware, clears the frame
 * buffer and sets the two display buffers. At the end of each frame, it waits for the
 * vertical blank and changes the display buffers. It also gives the positions of the Z
 * buffer and of the free video memory.
 */

#include "lldisp.h"
#include "ps2hw.h"

typedef struct {
    u64 regs[8][2];
} GsDrawEnv;

typedef struct {
    u8  r, g, b, a;
    f32 q;
} GsRgbaq;

typedef struct {
    u64 testa[2];
    u64 prim[2];
    GsRgbaq rgbaq;
    u64 rgbaqReg;
    u64 regs[3][2];
} GsClear;

typedef struct {
    u64       disp[2][5];
    u64       tag0[2];
    GsDrawEnv draw01;
    GsDrawEnv draw02;
    GsClear   clear0;
    u64       tag1[2];
    GsDrawEnv draw11;
    GsDrawEnv draw12;
    GsClear   clear1;
} Displ_DoubleBuffer;
ASSERT_SIZE(Displ_DoubleBuffer, 0x330);

extern Displ_DoubleBuffer gDB;
extern s32 gFrameIndex;

s32  sceGsSetDefDrawEnv(GsDrawEnv *env, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm);
s32  sceGsSetDefClear(GsClear *clear, s16 ztest, s16 x, s16 y, s16 w, s16 h, u8 r, u8 g, u8 b, u8 a, u32 z);
void sceGsResetPath(void);
void sceGsResetGraph(s16 mode, s16 inter, s16 omode, s16 ffmode);
void sceGsSetDefDBuffDc(Displ_DoubleBuffer *db, s16 psm, s16 w, s16 h, s16 ztest, s16 zpsm, s16 clear);
void sceGsSetHalfOffset(GsDrawEnv *env, s16 x, s16 y, s16 field);
void sceGsSetHalfOffset2(GsDrawEnv *env, s16 x, s16 y, s16 field);
void sceGsSwapDBuffDc(Displ_DoubleBuffer *db, s32 id);
s32  sceGsSyncPath(s32 mode, s32 timeout);
void FlushCache(s32 mode);
extern s16 gOdev;
s32 sceGsSyncV(s32 mode);

STATIC void Displ_ClearFrameBuffer(void)
{
    struct {
        u64       tag[2];
        GsDrawEnv env;
        GsClear   clear;
    } packet;
    s32 n;

    n = sceGsSetDefDrawEnv(&packet.env, PSMCT32, 512, 448, 0, 0);
    n += sceGsSetDefClear(&packet.clear, 0, 0x700, 0x720, 512, 448, 0, 0, 0, 0, 0);
    ((u64 *)&packet)[0] = (s64)n | ((u64)0x10000000 << 32 | 0x8000);
    ((u64 *)&packet)[1] = 0xE;
    Displ_WaitVBL();
    FlushCache(0);
    D2_QWC = n + 1;
    D2_MADR = (u32)&packet;
    D_STAT = D_STAT_GIF;
    D2_CHCR = CHCR_STR | CHCR_DIR;
    while (!(D_STAT & D_STAT_GIF)) {
    }
}

s32 Displ_InitModule(void)
{
    sceGsResetPath();
    sceGsResetGraph(0, 1, 2, 1);
    sceGsSetDefDBuffDc(&gDB, PSMCT24, 512, 224, ZTST_GEQUAL, PSMZ24, 0);
    *(u64 *)&gDB.clear0.rgbaq = 0x3F80000080201010;
    *(u64 *)&gDB.clear1.rgbaq = 0x3F80000080201010;
    gFrameIndex = 0;
    gOdev = !sceGsSyncV(0);
    Displ_ClearFrameBuffer();
    return 0;
}

u32 Displ_GetZBuffInfo(void)
{
    return 0x31000070;
}

s32 Displ_CloseModule(void)
{
    return 0;
}

void Displ_SwapScreens(void)
{
    sceGsSetHalfOffset((gFrameIndex & 1) ? &gDB.draw11 : &gDB.draw01, 0x800, 0x800, gOdev);
    sceGsSetHalfOffset2((gFrameIndex & 1) ? &gDB.draw12 : &gDB.draw02, 0x800, 0x800, gOdev);
    gFrameIndex++;
    gOdev = !sceGsSyncV(0);
    FlushCache(0);
    sceGsSwapDBuffDc(&gDB, gFrameIndex);
    sceGsSyncPath(0, 0);
}

void Displ_WaitVBL(void)
{
    gOdev = !sceGsSyncV(0);
}

s32 Displ_GetFrameBufferInformation(s32 *a, s32 *b)
{
    *a = 0xE00;
    *b = 0x14FF;
    return 0x1500;
}

GLOBAL(Displ_DoubleBuffer gDB);
GLOBAL(s16 gOdev);
GLOBAL(s32 gFrameIndex);
