/*
 * This file declares the types for textures, color tables and texture groups. It also contains
 * macros that calculate the texture register values of the Graphics Synthesizer (GS). The
 * modules that load or draw textures use this file.
 */

#ifndef LLTEX_H
#define LLTEX_H
#include "ps2hw.h"
#include "types.h"

#define TX_INVALID_INDEX 0x80000000U

typedef struct {
    s32 offset;
    u8  unk_04[2];
    s16 mipHeight;
    s16 tbp;
    s16 tbw;
    u8  unk_0C[8];
    s16 mipTbp1;
    s16 mipTbw1;
    u8  unk_18[8];
    s16 mipTbp2;
    s16 mipTbw2;
    u8  unk_24[8];
    s16 mipTbp3;
    s16 mipTbw3;
    s8  psm;
    s8  numLevels;
    u8  unk_32[2];
    u16 id;
    u8  unk_36[8];
    u16 width;
    u16 height;
    s8  tw;
    s8  th;
    s8  clut;
    s8  hasAlpha;
    u8  unk_46;
    s8  wrapFlags;
} TX_Texture;
ASSERT_SIZE(TX_Texture, 0x48);

typedef struct {
    s32 offset;
    u8  unk_04[2];
    s16 height;
    s16 tbp;
    s16 tbw;
} TX_Mip;
ASSERT_SIZE(TX_Mip, 0xC);

typedef struct {
    s32 offset;
    u8  unk_04[2];
    s16 cbp;
    s16 numColors;
    s16 cpsm;
} TX_Clut;
ASSERT_SIZE(TX_Clut, 0xC);

typedef struct {
    s16 numBlocks;
    s16 numTextures;
    s8  numCluts;
    s8  numChunks;
    s8  numIds;
    s8  unk_07;
} TX_GroupHeader;

typedef struct {
    s16         numBlocks;
    s16         numTextures;
    s8          numCluts;
    s8          numChunks;
    s8          numIds;
    s8          unk_07;
    s32        *ids;
    TX_Texture *spTextures;
    TX_Clut    *spCluts;
    s32         vramBase;
    void       *pixels;
    void       *clutData;
} TX_TextureGroup;
ASSERT_SIZE(TX_TextureGroup, 0x20);

typedef union {
    struct {
        u16 y : 6;
        u16 x : 10;
    } pos;
    u16 id;
} TextureID;

#define TX_TEX0(tex, clut)                                                  \
    ((s64)(tex)->tbp | (s64)(tex)->tbw << 14 | (s64)(tex)->psm << 20 |      \
     (s64)(tex)->tw << 26 | (s64)(tex)->th << 30 | (s64)1 << 34 |           \
     (s64)(clut)->cbp << 37 | (s64)(clut)->cpsm << 51 | (s64)1 << 61)
#define TX_MIPTBP1(tex)                                                     \
    ((s64)(tex)->mipTbp1 | (s64)(tex)->mipTbw1 << 14 |                      \
     (s64)(tex)->mipTbp2 << 20 | (s64)(tex)->mipTbw2 << 34 |                \
     (s64)(tex)->mipTbp3 << 40 | (s64)(tex)->mipTbw3 << 54)
#define TX_CLAMP(tex)                                                       \
    ((s64)((tex)->wrapFlags & 1 ? 1 : 0) | (s64)((tex)->wrapFlags & 2 ? 1 : 0) << 2)

u32 TX_uiFindTextureIndexFromID(TX_TextureGroup *group, u32 id);

#endif
