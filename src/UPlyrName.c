/*
 * This file makes a texture with the name of each player for the player's car. It copies the
 * letters of a font into an image and puts the name in the center. Then it calculates the
 * colors and sends the image to the video memory. A callback function replaces the name
 * texture of the car model with this texture.
 */

#include "types.h"
#include "ps2hw.h"

#include "llobj.h"
#include "ufont.h"
#include "ucirc.h"
#include "uactcar.h"
#include "fe_utils.h"
#include "sce.h"
#include "urace.h"

#define PN_WIDTH  128
#define PN_HEIGHT 32

typedef struct {
    s32  vram;
    s32  clutVram;
    s32  psm;
    s32  tbw;
    s32  tw;
    s32  th;
    u8   unk_18[8];
    Vec4 color;
} PN_Name;
ASSERT_SIZE(PN_Name, 0x30);

typedef struct {
    PN_Name names[2];
    s32     current;
    u8      unk_64[0xC];
} PN_PlayerNameTextureMgr;
ASSERT_SIZE(PN_PlayerNameTextureMgr, 0x70);

typedef struct {
    u8 *src;
    s32 srcWidth;
    s32 srcHeight;
    u8 *dst;
    s32 dstWidth;
    s32 dstHeight;
    s32 srcX;
    s32 srcY;
    s32 w;
    s32 h;
    s32 dstX;
    s32 dstY;
} PN_Blit;

typedef struct {
    u8 low : 4;
    u8 high : 4;
} PN_Pixels;

typedef struct {
    u8 unk_000[0x414];
} VA_ZMemoryMgr;

extern PN_PlayerNameTextureMgr *PN_gspCurrentPlayerNameTextureMgr;
extern u8            FO_gtCLUTs[3][0x40];
extern u8            VA_gsVMemoryMgr[0x410];
extern VA_ZMemoryMgr VA_gspZMemoryMgr[2];
extern s32           gNumPlayers;
extern CarActor     *gLocalPlayers[2];

void FO_vReleaseFontTextureMemory(void *font);
s32  VA_iTextureAllocZ(s16 width, s16 height);
s32  VA_iMemoryMgrAlloc(void *mgr, s32 blocks);
void VA_vMemoryMgrFree(void *mgr, s32 data);
void TX_vClearVRAMTextureZone(TX_TextureGroup *group, u32 id);
void *Mem_set(void *dst, s32 value, s32 size);

static inline FO_Font *PN_GetFont(void)
{
    return FO_sgspCurrentFontMgr->spFonts[FO_sgspCurrentFontMgr->current.font];
}

static inline char PN_ToUpper(char c)
{
    return c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c;
}

STATIC u8 PN_boTextureLookupCallback(OL_Element *element, s32 groupID, s32 textureID, s32 *context,
                                     u64 *tex0, u64 *miptbp1, u64 *clamp)
{
    TextureID id;
    PN_Name *name;

    if (groupID == 0) {
        id.pos.x = 0x50;
        id.pos.y = 0x20;
        if (textureID == id.id) {
            name = &PN_gspCurrentPlayerNameTextureMgr->names[PN_gspCurrentPlayerNameTextureMgr->current];
            *context = 1;
            *tex0 = (s64)name->vram | (s64)name->tbw << 14 | (s64)name->psm << 20 | (s64)name->tw << 26 |
                    (s64)name->th << 30 | (s64)1 << 34 | (s64)name->clutVram << 37 | (s64)1 << 61;
            *miptbp1 = 0;
            *clamp = 5;
            return 1;
        }
    }
    return 0;
}

STATIC void PN_vBuildPlayerNameTextureCLUT(u8 *src, u8 *dst, f32 *color)
{
    s32 i;

    for (i = 0; i < 16; i++) {
        dst[0] = FloatToInt((u32)src[0] * color[0]);
        dst[1] = FloatToInt((u32)src[1] * color[1]);
        dst[2] = FloatToInt((u32)src[2] * color[2]);
        dst[3] = FloatToInt((u32)src[3] * color[3]);
        src += 4;
        dst += 4;
    }
}

STATIC void PN_vUploadPlayerNameCLUT(s32 slot, void *clut)
{
    GsLoadImage image;
    PN_Name *name = &PN_gspCurrentPlayerNameTextureMgr->names[slot];

    sceGsSetDefLoadImage(&image, name->clutVram & ~0x30000, 1, 0, 0, 0, 8, 2);
    FlushCache(0);
    sceGsSyncPath(0, 0);
    sceGsExecLoadImage(&image, clut);
    sceGsSyncPath(0, 0);
}

STATIC void PN_vUploadPlayerNameTexture(s32 slot, void *pixels)
{
    GsLoadImage image;
    PN_Name *name = &PN_gspCurrentPlayerNameTextureMgr->names[slot];

    sceGsSetDefLoadImage(&image, name->vram & ~0x30000, name->tbw, name->psm, 0, 0, PN_WIDTH, PN_HEIGHT);
    FlushCache(0);
    sceGsSyncPath(0, 0);
    sceGsExecLoadImage(&image, pixels);
    sceGsSyncPath(0, 0);
}

STATIC void PN_vBlit(PN_Blit *blit)
{
    u8 *srcRow;
    s32 srcOdd;
    u8 *dstRow;
    s32 dstOdd;
    u8 *src;
    s32 srcNibble;
    u8 *dst;
    s32 dstNibble;
    s32 srcPitch;
    s32 dstPitch;
    s32 h;
    s32 w;

    srcPitch = blit->srcWidth / 2;
    srcRow = blit->src + srcPitch * blit->srcY + blit->srcX / 2;
    srcOdd = blit->srcX & 1;
    dstPitch = blit->dstWidth / 2;
    dstRow = blit->dst + dstPitch * blit->dstY + blit->dstX / 2;
    dstOdd = blit->dstX & 1;
    for (h = blit->h; h > 0; h--) {
        src = srcRow;
        srcNibble = srcOdd;
        dst = dstRow;
        dstNibble = dstOdd;
        for (w = blit->w; w > 0; w--) {
            if (dstNibble) {
                ((PN_Pixels *)dst)->high = srcNibble ? ((PN_Pixels *)src)->high : ((PN_Pixels *)src)->low;
            } else {
                ((PN_Pixels *)dst)->low = srcNibble ? ((PN_Pixels *)src)->high : ((PN_Pixels *)src)->low;
            }
            if (!srcNibble) {
                srcNibble++;
            } else {
                src++;
                srcNibble = 0;
            }
            if (!dstNibble) {
                dstNibble++;
            } else {
                dst++;
                dstNibble = 0;
            }
        }
        srcRow += srcPitch;
        dstRow += dstPitch;
    }
}

#ifdef VERSION_RELEASE
#define PN_CODE(c) (u8)(c)
#else
#define PN_CODE(c) (c)
#endif

static inline FO_GlyphInfo *PN_Info(FO_Font *font, char c)
{
    return font->map[PN_CODE(c)];
}

STATIC void PN_vDrawNameInPlayerNameTexture(char *name, u8 *src, s32 srcWidth, s32 srcHeight, u8 *dst, s32 dstWidth,
                                            s32 dstHeight)
{
    PN_Blit blit;
    s32 top;
    char *p;
    s32 width;
    FO_Glyph *glyph;
    FO_GlyphInfo *info;
    s32 y;
    s32 bottom;

    blit.src = src;
    blit.srcWidth = srcWidth;
    blit.srcHeight = srcHeight;
    blit.dst = dst;
    blit.dstWidth = dstWidth;
    blit.dstHeight = dstHeight;

    p = name;
    width = 0;
    info = PN_GetFont()->map[PN_CODE(*name)];
    glyph = info ? info->glyph : NULL;
    top = glyph->offsetY;
    bottom = glyph->offsetY + glyph->height;
    for (; *p; p++) {
        info = PN_GetFont()->map[PN_CODE(PN_ToUpper(*p))];
        glyph = info ? info->glyph : NULL;
        width += glyph->advance;
        if (glyph->offsetY < top) {
            top = glyph->offsetY;
        }
        if (glyph->offsetY + glyph->height > bottom) {
            bottom = glyph->offsetY + glyph->height;
        }
    }
    width = (dstWidth - (width + glyph->offsetX + 1)) / 2;
    y = (dstHeight - (bottom - top + 1)) / 2 - top;

    for (p = name; *p; p++) {
        info = PN_Info(PN_GetFont(), PN_ToUpper(*p));
        glyph = info ? info->glyph : NULL;
        blit.srcX = glyph->u[0] + (glyph->u[1] << 8);
        blit.srcY = glyph->v[0] + (glyph->v[1] << 8);
        blit.w = glyph->width;
        blit.h = glyph->height;
        blit.dstX = width + glyph->offsetX;
        blit.dstY = y + glyph->offsetY;
        PN_vBlit(&blit);
        width += glyph->advance;
    }
}

#ifdef __MWERKS__
static inline s32 PN_Log2(s32 x)
{
    register s32 n;

    asm {
        .set noreorder
        plzcw n, x
        .set reorder
    }
    n = 30 - n;
    return 1 << n == x ? n : n + 1;
}
#else
#define PN_Log2 Log2
#endif

void PN_vInitModule(void)
{
    PN_Name *name;
    s32 i;

    name = PN_gspCurrentPlayerNameTextureMgr->names;
    PN_gspCurrentPlayerNameTextureMgr->current = 0;
    for (i = 0; i < 2; i++, name++) {
        ClearQuad(&name->color);
        name->vram = VA_iTextureAllocZ(PN_WIDTH, PN_HEIGHT);
        name->clutVram = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, 1);
        name->psm = (name->vram >> 16 & 3) == 0 ? PSMT4HL : PSMT4HH;
        name->tbw = PN_WIDTH / 64;
        name->tw = PN_Log2(PN_WIDTH);
        name->th = PN_Log2(PN_HEIGHT);
    }
}

void PN_vCloseModule(void)
{
    PN_Name *name;
    s32 i;

    name = PN_gspCurrentPlayerNameTextureMgr->names;
    for (i = 0; i < 2; i++, name++) {
        VA_vMemoryMgrFree(&VA_gspZMemoryMgr[name->vram >> 16 & 3], name->vram & ~0x30000);
        name->vram = 0;
        VA_vMemoryMgrFree(VA_gsVMemoryMgr, name->clutVram);
        name->clutVram = 0;
    }
}

void PN_vEnableTextureLookupCallback(s32 on)
{
    if (on) {
        OL_gspCurrentObjMgr->lookup = PN_boTextureLookupCallback;
    } else {
        OL_gspCurrentObjMgr->lookup = NULL;
    }
}

void PN_vReleasPlayerNameFontTextureMemory(void)
{
    FO_vSetCurrentFont(4);
    FO_vReleaseFontTextureMemory(FO_sgspCurrentFontMgr->spFonts[FO_sgspCurrentFontMgr->current.font]);
}

void PN_vClearGlobalPlayerNameTexture(void)
{
    TextureID id;

    id.pos.x = 0x50;
    id.pos.y = 0x20;
    TX_vClearVRAMTextureZone(TG_spGetTextureGroup(0), id.id);
}

void PN_vBuildPlayerNameTexture(s32 slot, char *name)
{
    FO_Font *font;
    u8 *pixels;
    u8 *clut;
    s32 width;
    s32 height;
    void *src;
    u8 *fontClut;

    FO_vSetCurrentFont(4);
    font = FO_sgspCurrentFontMgr->spFonts[FO_sgspCurrentFontMgr->current.font];
    width = font->image.width;
    height = font->image.height;
    src = font->textureMemory;
    fontClut = FO_gtCLUTs[font->clutIndex];
    pixels = Circular_MemAllocFunc(PN_WIDTH * PN_HEIGHT / 2, 1, 16);
    Mem_set(pixels, 0, PN_WIDTH * PN_HEIGHT / 2);
    clut = Circular_MemAllocFunc(0x40, 1, 16);
    PN_vDrawNameInPlayerNameTexture(name, src, width, height, pixels, PN_WIDTH, PN_HEIGHT);
    PN_vBuildPlayerNameTextureCLUT(fontClut, clut, &PN_gspCurrentPlayerNameTextureMgr->names[slot].color.x);
    PN_vUploadPlayerNameTexture(slot, pixels);
    PN_vUploadPlayerNameCLUT(slot, clut);
    Circular_MemFreeFunc(clut);
    Circular_MemFreeFunc(pixels);
}

void PN_vBuildPlayerNameTextures(void)
{
    s32 i;

    for (i = 0; i < gNumPlayers; i++) {
        PN_vBuildPlayerNameTexture(i, gFEData.names[gCarSetup.cars[gLocalPlayers[i]->selection].player].name);
    }
}

GLOBAL(PN_PlayerNameTextureMgr *PN_gspCurrentPlayerNameTextureMgr);
GLOBAL(u8 PN_gsPlayerNameTextureMgr[0x70]);
