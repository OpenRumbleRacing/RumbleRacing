/*
 * This file prepares the VU1 vector processor, which calculates the vertices that the game
 * draws. It sends the microcode program to VU1 and sets the buffer addresses. Then it writes
 * the constant values that the program uses to clip polygons. In each frame, the game calls
 * this file to read and clear the counters that VU1 keeps.
 */

#include "ps2hw.h"
#include "sce.h"

extern u8 gVu1_code[];

#define VU1_DATA(address) (*(volatile u128 *)(0x11008000 + (address)))

#define VU1_WORD(address)  (*(u32 *)(0x11008000 + (address)))
#define VU1_FLOAT(address) (*(volatile f32 *)(0x11008000 + (address)))

typedef union {
    u128 quad;
    struct {
        u32 loop;
        u32 prim;
        u64 regs;
    } tag;
} LLVU1_Tag;

typedef struct {
    u32 data[4];
} LLVU1_CollectData;

extern LLVU1_CollectData gCollectData[3];
extern LLVU1_Tag gClipTagMemo[2];

s32 LLVU1_ReadAndResetCollectDataCounter(void);

STATIC void LLVU1_vUploadMicroCode(void)
{
    D1_QWC = 0;
    D1_TADR = (u32)gVu1_code & 0x0FFFFFFF;
    D_STAT = D_STAT_VIF1;
    D1_CHCR = CHCR_STR | CHCR_TTE | CHCR_CHAIN | CHCR_DIR;
    sceGsSyncPath(0, 0);
}

STATIC void LLVU1_vSetVU1BaseOffset(void)
{
    *(u128 *)0x70000000 = 0;
    *(u32 *)0x70000000 = 0x70000001;
    *(u32 *)0x70000010 = 0;
    *(u32 *)0x70000014 = VIF_FLUSHE;
    *(u32 *)0x70000018 = 0x03000080;
    *(u32 *)0x7000001C = 0x020001C0;
    D1_QWC = 0;
    D1_TADR = 0xF0000000;
    D_STAT = D_STAT_VIF1;
    D1_CHCR = CHCR_STR | CHCR_CHAIN | CHCR_DIR;
    sceGsSyncPath(0, 0);
}

#ifndef VERSION_RELEASE
s32 LLVU1_ReadAndResetCollectDataCounter(void)
{
    LLVU1_Tag tags[2];

    *(u128 *)&gCollectData[0] = VU1_DATA(0x47B0);
    *(u128 *)&gCollectData[1] = VU1_DATA(0x47C0);
    *(u128 *)&gCollectData[2] = VU1_DATA(0x47D0);
    VU1_DATA(0x47D0) = 0;
    VU1_DATA(0x47C0) = 0;
    VU1_DATA(0x47B0) = 0;
    tags[0].quad = VU1_DATA(0x4450);
    tags[1].quad = VU1_DATA(0x45E0);
    if (tags[0].tag.prim != gClipTagMemo[0].tag.prim || tags[0].tag.regs != gClipTagMemo[0].tag.regs ||
        tags[1].tag.prim != gClipTagMemo[1].tag.prim || tags[1].tag.regs != gClipTagMemo[1].tag.regs) {
        return 0;
    }
    return 1;
}
#endif

void LLVU1_InitModule(void)
{
    LLVU1_vUploadMicroCode();
    LLVU1_vSetVU1BaseOffset();
    VU1_WORD(0x4450) = 0x8004;
    VU1_WORD(0x4454) = 0x300EC000;
    VU1_WORD(0x4458) = 0x412;
    VU1_WORD(0x445C) = 0;
    VU1_WORD(0x45E0) = 0x8004;
    VU1_WORD(0x45E4) = 0x300EC000;
    VU1_WORD(0x45E8) = 0x412;
    VU1_WORD(0x45EC) = 0;
    VU1_FLOAT(0x47A0) = 128.0f;
    VU1_FLOAT(0x47A4) = 128.0f;
    VU1_FLOAT(0x47A8) = 128.0f;
    VU1_FLOAT(0x47AC) = 128.0f;
#ifndef VERSION_RELEASE
    gClipTagMemo[0].quad = VU1_DATA(0x4450);
    gClipTagMemo[1].quad = VU1_DATA(0x45E0);
    LLVU1_ReadAndResetCollectDataCounter();
    *(u128 *)&gCollectData[2] = 0;
    *(u128 *)&gCollectData[1] = 0;
    *(u128 *)&gCollectData[0] = 0;
#endif
}

GLOBAL(LLVU1_CollectData gCollectData[3]);
GLOBAL(LLVU1_Tag gClipTagMemo[2]);
