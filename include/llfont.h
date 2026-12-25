/*
 * This file declares the structures of a font. They contain the size and the texture position
 * of each character, the texture of the font, and the packet that draws the text. The font
 * modules use these structures to load fonts and to draw text.
 */

#ifndef LLFONT_H
#define LLFONT_H
#include "types.h"

#pragma enumsalwaysint off
typedef enum { FO_DRAW_SPRITES, FO_DRAW_STRIPS } BYTE_ENUM FO_DrawMode;
#pragma enumsalwaysint reset
ASSERT_SIZE(FO_DrawMode, 1);

enum {
    FO_TEXT_RIGHT   = 1,
    FO_TEXT_CENTER  = 2,
    FO_TEXT_ALIGN_X = 4,
    FO_TEXT_BOTTOM  = 0x100,
    FO_TEXT_MIDDLE  = 0x200,
    FO_TEXT_ALIGN_Y = 0x400,
    FO_TEXT_SHADOW  = 0x10000
};

typedef struct {
    u8 code;
    u8 page;
    u8 width;
    u8 height;
    u8 u[2];
    u8 v[2];
    s8 advance;
    s8 offsetX;
    s8 offsetY;
    u8 unk_0B[5];
} FO_Glyph;
ASSERT_SIZE(FO_Glyph, 0x10);

typedef struct {
    f32       width;
    f32       height;
    s32       uv[4];
    f32       advance;
    f32       offsetX;
    f32       offsetY;
    FO_Glyph *glyph;
} FO_GlyphInfo;
ASSERT_SIZE(FO_GlyphInfo, 0x28);

typedef struct {
    u8  unk_00[4];
    s16 width;
    s16 height;
    u8  unk_08[8];
} FO_ImageHeader;
ASSERT_SIZE(FO_ImageHeader, 0x10);

#ifdef VERSION_RELEASE
#define FO_DMA_BUFFER_SIZE 100000
#else
#define FO_DMA_BUFFER_SIZE 80000
#endif

typedef struct {
    u8             unk_00000[FO_DMA_BUFFER_SIZE];
    f32            lineHeight;
    s32            antialias;
    u64           *gifTag;
    u32           *vifTag;
    FO_GlyphInfo  *map[256];
    FO_Glyph      *glyphs;
    FO_GlyphInfo  *infos;
    void          *start;
    u64           *write;
    FO_ImageHeader image;
    s32            vram;
    s32            psm;
    s32            bufferWidth;
    s32            tw;
    s32            th;
    s32            clutIndex;
    s32            clut;
    s32            count;
    void          *textureMemory;
    FO_DrawMode   drawMode;
    u8             unk_18AF5[0xB];
} FO_Font;
ASSERT_SIZE(FO_Font, FO_DMA_BUFFER_SIZE + 0x460);

void FO_vCreateCLUTs(s32 *cluts);
void FO_vFreeFont(FO_Font *font);
void FO_vStartFontDMASequence(FO_Font *font, void *buffer);
s32 FO_iEndFontDMASequence(FO_Font *font, void **data);

#endif
