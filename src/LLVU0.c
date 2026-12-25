/*
 * This file prepares the VU0 vector processor. When the game starts, it sends the VU0
 * microcode program to the processor.
 */

#include "ps2hw.h"
#include "sce.h"

void LLVU0_vUploadMicroCode(void);

extern u8 gVu0_code[];

STATIC void LLVU0_vUploadMicroCode(void)
{
    D0_QWC = 0;
    D0_TADR = (u32)gVu0_code & 0x0FFFFFFF;
    D_STAT = 2;
    D0_CHCR = CHCR_STR | CHCR_TTE | CHCR_CHAIN | CHCR_DIR;
    sceGsSyncPath(0, 0);
}

void LLVU0_InitModule(void)
{
    LLVU0_vUploadMicroCode();
}
