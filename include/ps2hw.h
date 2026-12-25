/*
 * This file defines names for the hardware registers and codes of the PlayStation 2. It
 * contains the registers of the DMA controller, the VIF codes and the register numbers of the
 * Graphics Synthesizer. The graphics modules use these names when they make packets and start
 * transfers.
 */

#ifndef PS2HW_H
#define PS2HW_H
#include "types.h"

#define D0_CHCR (*(volatile u32 *)0x10008000)
#define D0_QWC  (*(volatile u32 *)0x10008020)
#define D0_TADR (*(volatile u32 *)0x10008030)
#define D1_CHCR (*(volatile u32 *)0x10009000)
#define D1_QWC  (*(volatile u32 *)0x10009020)
#define D1_TADR (*(volatile u32 *)0x10009030)
#define D2_CHCR (*(volatile u32 *)0x1000A000)
#define D2_MADR (*(volatile u32 *)0x1000A010)
#define D2_QWC  (*(volatile u32 *)0x1000A020)
#define D2_TADR (*(volatile u32 *)0x1000A030)
#define D3_CHCR (*(volatile u32 *)0x1000B000)
#define D3_MADR (*(volatile u32 *)0x1000B010)
#define D3_QWC  (*(volatile u32 *)0x1000B020)
#define D4_CHCR (*(volatile u32 *)0x1000B400)
#define D4_MADR (*(volatile u32 *)0x1000B410)
#define D4_QWC  (*(volatile u32 *)0x1000B420)
#define D4_TADR (*(volatile u32 *)0x1000B430)
#define D8_CHCR (*(volatile u32 *)0x1000D000)
#define D8_MADR (*(volatile u32 *)0x1000D010)
#define D8_QWC  (*(volatile u32 *)0x1000D020)
#define D8_SADR (*(volatile u32 *)0x1000D080)

#define CHCR_DIR   0x001
#define CHCR_CHAIN 0x004
#define CHCR_TTE   0x040
#define CHCR_STR   0x100

typedef struct {
    u32 enable : 1;
    u32 release : 1;
    u32 other : 30;
} DmaControl;
#define D_CTRL (*(volatile DmaControl *)0x1000E000)

#define D_STAT          (*(volatile u32 *)0x1000E010)
#define D_STAT_VIF1     0x002
#define D_STAT_GIF      0x004
#define D_STAT_FROM_IPU 0x008
#define D_STAT_TO_IPU   0x010
#define D_STAT_FROM_SPR 0x100

#define VIF_FLUSHE       0x10000000
#define VIF_FLUSHA       0x13000000
#define VIF_MSCAL        0x14000000
#define VIF_MSCNT        0x17000000
#define VIF_STMASK       0x20000000
#define VIF_DIRECT       0x50000000
#define VIF_UNPACK_V4_32 0x6C000000
#define VIF_UNPACK_V4_8  0x6E000000
#define VIF_UNPACK_V2_32 0x74000000

#define GS_RGBAQ      0x01
#define GS_UV         0x03
#define GS_XYZ2       0x05
#define GS_TEX0_1     0x06
#define GS_CLAMP_1    0x08
#define GS_TEX1_1     0x14
#define GS_XYOFFSET_1 0x18
#define GS_PRMODECONT 0x1A
#define GS_PRMODE     0x1B
#define GS_SCANMSK    0x22
#define GS_MIPTBP1_1  0x34
#define GS_TEXA       0x3B
#define GS_TEXFLUSH   0x3F
#define GS_SCISSOR_1  0x40
#define GS_ALPHA_1    0x42
#define GS_DTHE       0x45
#define GS_COLCLAMP   0x46
#define GS_TEST_1     0x47
#define GS_PABE       0x49
#define GS_FBA_1      0x4A
#define GS_FRAME_1    0x4C
#define GS_ZBUF_1     0x4E
#define GS_BITBLTBUF  0x50
#define GS_TRXPOS     0x51
#define GS_TRXREG     0x52
#define GS_TRXDIR     0x53

#define PRMODE_IIP  0x008
#define PRMODE_TME  0x010
#define PRMODE_ABE  0x040
#define PRMODE_AA1  0x080
#define PRMODE_FST  0x100
#define PRMODE_CTXT 0x200

enum {
    PRIM_POINTS,
    PRIM_LINES,
    PRIM_LINE_STRIP,
    PRIM_TRIANGLES,
    PRIM_TRIANGLE_STRIP,
    PRIM_TRIANGLE_FAN,
    PRIM_SPRITES
};

enum {
    PSMCT32 = 0x00,
    PSMCT24 = 0x01,
    PSMCT16 = 0x02,
    PSMT8 = 0x13,
    PSMT4 = 0x14,
    PSMT8H = 0x1B,
    PSMT4HL = 0x24,
    PSMT4HH = 0x2C,
    PSMZ32 = 0x30,
    PSMZ24 = 0x31
};

#define TEST_ALPHA(atst, aref, afail)     (1 | (atst) << 1 | (aref) << 4 | (afail) << 12)
#define TEST_ALPHA_OFF(atst, aref, afail) ((atst) << 1 | (aref) << 4 | (afail) << 12)
#define TEST_DATE                         0x4000
#define TEST_Z(ztst)                      (0x10000 | (ztst) << 17)
enum {
    ATST_NEVER,
    ATST_ALWAYS,
    ATST_LESS,
    ATST_LEQUAL,
    ATST_EQUAL,
    ATST_GEQUAL,
    ATST_GREATER,
    ATST_NOTEQUAL
};
enum {
    AFAIL_KEEP,
    AFAIL_FB_ONLY,
    AFAIL_ZB_ONLY,
    AFAIL_RGB_ONLY
};
enum {
    ZTST_NEVER,
    ZTST_ALWAYS,
    ZTST_GEQUAL,
    ZTST_GREATER
};

#define ALPHA_ABCD(a, b, c, d) ((a) | (b) << 2 | (c) << 4 | (d) << 6)
#define ALPHA_BLEND            ALPHA_ABCD(0, 1, 0, 1)
#define ALPHA_ADD              ALPHA_ABCD(0, 2, 0, 1)
#define ALPHA_SUBTRACT         ALPHA_ABCD(2, 0, 0, 1)
#define ALPHA_BLEND_FIX        ALPHA_ABCD(0, 1, 2, 1)

#endif
