/*
 * This file loads the fonts and draws text with them. It puts the font image and the color
 * palettes into the video memory. For each string, it makes a packet of glyphs for the
 * graphics hardware. It also measures strings, divides them into lines that fit a zone, and
 * calculates color changes across the text. UFont.c uses these functions.
 */

#include "types.h"
#include "ucirc.h"
#include "llfont.h"
#include "ufont.h"
#include "ps2hw.h"
#include "sce.h"
#include "umath.h"

typedef struct {
    u8  unk_00[0xA];
    u16 numGlyphs;
    s32 flags;
    u8  unk_10[3];
    s8  lineHeight;
    s32 glyphOffset;
    u8  unk_18[4];
    s32 imageOffset;
} FO_FontFile;

s32  VA_iTextureAllocZ(s16 width, s16 height);
void *Mem_cpy(void *dst, void *src, u32 size);

extern u8 VA_gsVMemoryMgr[0x410];

void VA_vMemoryMgrFree(void *mgr, void *data);

s32  VA_iMemoryMgrAlloc(void *mgr, s32 blocks);
void FO_vReleaseFontTextureMemory(FO_Font *font);
void FO_vAddPacketToFontDMASequence(FO_Font *font, FO_Packet *packet, const char *string);
f32  FO_fComputeStringSize(FO_Font *font, FO_Packet *packet, const char *string);
s32  FO_iManageZoneDisplay(FO_Font *font, FO_Packet *packet, s32 draw, const char *string);
u32  FO_uiComputeEnvColor(FO_Packet *packet, f32 invW, f32 invH, f32 x, f32 y);

extern u8  VA_gspZMemoryMgr[2][0x414];
extern u8  FO_gtCLUTs[3][0x40];
extern u32 FO_gtFontColors[19];

#ifdef VERSION_RELEASE
#define FO_CHAR(c) ((u8)(c))
#else
#define FO_CHAR(c) (c)
#endif

#define FO_PIXEL_OFFSET 1792.0f

#define FO_VRAM_ZONE(vram) ((vram) >> 16 & 3)
#define FO_VRAM_BASE(vram) ((vram) & ~0x30000)

#define FO_XYZ(x, y) ((u64)0xFFFFFF << 32 | (u32)((x) | (y) << 16))

typedef union {
    u8  c[4];
    u32 rgba;
} FO_ColorBytes;

typedef struct {
    u16 nloop : 15;
    u16 eop   : 1;
} FO_GifTag;

#define FO_MIX(color, a, b, t, i) \
    color[i] = FloatToInt((f32)(u32)(a)->color[i] + (t) * (f32)((b)->color[i] - (a)->color[i]))
#define FO_COPY_COLOR(d, s) d[0] = (s)->color[0]; d[1] = (s)->color[1]; d[2] = (s)->color[2]; d[3] = (s)->color[3]
#define FO_MIX_COLORS(d, a, b, t)       \
    if (1.0f == (t)) {                  \
        FO_COPY_COLOR(d, b);            \
    } else if (0.0f == (t)) {           \
        FO_COPY_COLOR(d, a);            \
    } else {                            \
        FO_MIX(d, a, b, t, 0);          \
        FO_MIX(d, a, b, t, 1);          \
        FO_MIX(d, a, b, t, 2);          \
        FO_MIX(d, a, b, t, 3);          \
    }

#ifdef __MWERKS__
static inline f32 FO_Fraction(f32 x)
{
    register f32 t;

    asm volatile {
        cvt.w.s t, x
        cvt.s.w t, t
        sub.s t, x, t
    }
    return t;
}
#else
static inline f32 FO_Fraction(f32 x)
{
    return x - (f32)(s32)x;
}
#endif

static inline f32 FO_GetAdvance(FO_Packet *packet, FO_GlyphInfo *info)
{
    return packet->advanceMode == FO_ADVANCE_GLYPH ? info->advance : packet->fixedAdvance;
}

FO_Font *FO_spLoadFontFromStream(u8 *p, s32 *cluts, s32 keep)
{
    u8 *base;
    s32 i;
    s32 size;
    s32 code;
    u8 *q;
    FO_Font *font;
    FO_FontFile *file;
    GsLoadImage image;

    base = p;
    file = (FO_FontFile *)p;
    q = Circular_MemAllocFunc(file->numGlyphs * sizeof(FO_Glyph) + sizeof(FO_Font) +
                                 file->numGlyphs * sizeof(FO_GlyphInfo), 2, 16);
    font = (FO_Font *)q;
    q += sizeof(FO_Font);
    font->glyphs = (FO_Glyph *)q;
    q += file->numGlyphs * sizeof(FO_Glyph);
    font->infos = (FO_GlyphInfo *)q;
    font->drawMode = FO_DRAW_SPRITES;
    for (i = 0; i < 256; i++) {
        font->map[i] = NULL;
    }

    i = 0;
    switch (file->flags & 6) {
    case 2:
        i = 2;
        break;
    case 4:
        i = 1;
        break;
    }
    font->clutIndex = i;
    font->clut = cluts[i];

    p = base + file->glyphOffset;
    for (i = 0; i < file->numGlyphs; i++) {
        font->glyphs[i] = *(FO_Glyph *)p;
        p += 0xB;
#ifdef VERSION_RELEASE
        code = font->glyphs[i].code + (font->glyphs[i].page << 8);
        font->map[code] = &font->infos[i];
#else
        font->map[(s8)font->glyphs[i].code + ((s8)font->glyphs[i].page << 8)] = &font->infos[i];
#endif
    }

    p = base + file->imageOffset;
    Mem_cpy(&font->image, p, sizeof(FO_ImageHeader));
    p += sizeof(FO_ImageHeader);
    if (keep) {
        size = font->image.width * font->image.height / 2;
        font->textureMemory = Circular_MemAllocFunc(size, 1, 16);
        Mem_cpy(font->textureMemory, p, size);
    } else {
        font->textureMemory = NULL;
    }

    font->vram = VA_iTextureAllocZ(font->image.width, font->image.height);
    font->psm = (font->vram >> 16 & 3) == 0 ? PSMT4HL : PSMT4HH;
    font->bufferWidth = (font->image.width + 63) / 64;
    font->tw = Log2(font->image.width);
    font->th = Log2(font->image.height);

    for (i = 0; i < file->numGlyphs; i++) {
        s32 u, v, u2, v2;

        font->infos[i].glyph = &font->glyphs[i];
        u = font->glyphs[i].u[0] + (font->glyphs[i].u[1] << 8);
        u2 = u + font->glyphs[i].width;
        v = font->glyphs[i].v[0] + (font->glyphs[i].v[1] << 8);
        v2 = v + font->glyphs[i].height;
        font->infos[i].uv[0] = (u << 4) + (v << 20);
        font->infos[i].uv[1] = (u2 << 4) + (v << 20);
        font->infos[i].uv[2] = (u << 4) + (v2 << 20);
        font->infos[i].uv[3] = (u2 << 4) + (v2 << 20);
        font->infos[i].advance = font->glyphs[i].advance / 512.0f;
        font->infos[i].offsetX = font->glyphs[i].offsetX / 512.0f;
        font->infos[i].offsetY = font->glyphs[i].offsetY / 448.0f;
        font->infos[i].width = (u32)font->glyphs[i].width / 512.0f;
        font->infos[i].height = (u32)font->glyphs[i].height / 448.0f;
    }

    font->lineHeight = file->lineHeight / 448.0f;
    font->antialias = file->flags & 1 ? PRMODE_AA1 : 0;
    sceGsSetDefLoadImage(&image, font->vram & ~0x30000, font->bufferWidth, font->psm, 0, 0, font->image.width,
                  font->image.height);
    FlushCache(0);
    sceGsExecLoadImage(&image, p);
    sceGsSyncPath(0, 0);
    return font;
}

void FO_vCreateCLUTs(s32 *cluts)
{
    GsLoadImage image;
    s32 i;

    for (i = 0; i < 3; i++) {
        cluts[i] = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, 1);
        sceGsSetDefLoadImage(&image, cluts[i], 1, 0, 0, 0, 8, 2);
        FlushCache(0);
        sceGsExecLoadImage(&image, FO_gtCLUTs[i]);
        sceGsSyncPath(0, 0);
    }
}

void FO_vFreeCLUTs(void **cluts)
{
    s32 i;

    for (i = 0; i < 3; i++) {
        VA_vMemoryMgrFree(VA_gsVMemoryMgr, cluts[i]);
    }
}

void FO_vReleaseFontTextureMemory(FO_Font *font)
{
    if (font->textureMemory) {
        Circular_MemFreeFunc(font->textureMemory);
        font->textureMemory = NULL;
    }
}

void FO_vFreeFont(FO_Font *font)
{
    VA_vMemoryMgrFree(VA_gspZMemoryMgr[FO_VRAM_ZONE(font->vram)], (void *)FO_VRAM_BASE(font->vram));
    FO_vReleaseFontTextureMemory(font);
    Circular_MemFreeFunc(font);
}

void FO_vStartFontDMASequence(FO_Font *font, void *buffer)
{
    s32 prim;
    u64 *out;

    if (!buffer) {
        font->start = font;
    } else {
        font->start = buffer;
    }
    out = font->start;
    font->write = out;
    font->count = 0;
    font->vifTag = (u32 *)out;
    ((u32 *)out)[0] = 0;
    ((u32 *)out)[1] = 0;
    ((u32 *)out)[2] = VIF_FLUSHA;
    ((u32 *)out)[3] = 0;
    prim = font->antialias | PRMODE_FST | PRMODE_ABE | PRMODE_TME | PRMODE_IIP;
    switch (font->drawMode) {
    case FO_DRAW_SPRITES:
        out[2] = (s64)(prim | 6) << 47 | 0x1000400000000005;
        break;
    case FO_DRAW_STRIPS:
        prim &= ~PRMODE_AA1;
        out[2] = (s64)(prim | 4) << 47 | 0x1000400000000005;
        break;
    }
    out[3] = 0xE;
    out[4] = (s64)FO_VRAM_BASE(font->vram) | (s64)font->bufferWidth << 14 | (s64)font->psm << 20 |
             (s64)font->tw << 26 | (s64)font->th << 30 | (s64)1 << 34 | (s64)font->clut << 37 | (s64)1 << 61;
    out[5] = GS_TEX0_1;
    out[6] = 0x60;
    out[7] = GS_TEX1_1;
    out[8] = ALPHA_BLEND;
    out[9] = GS_ALPHA_1;
    out[10] = 0xFF00008000;
    out[11] = GS_TEXA;
    out[12] = (s64)prim;
    out[13] = GS_PRMODE;
    font->gifTag = out + 14;
    switch (font->drawMode) {
    case FO_DRAW_SPRITES:
        out[14] = 0x5400000000008000;
        out[15] = 0x43431;
        break;
    case FO_DRAW_STRIPS:
        out[14] = 0xC400000000008000;
        out[15] = 0x431431C31C31;
        break;
    }
    font->write = out + 16;
}

void FO_vAddPacketToFontDMASequence(FO_Font *font, FO_Packet *packet, const char *string)
{
    FO_GlyphInfo *info;
    f32 heightX;
    u32 color;
    u64 *out;
    s32 iy3;
    s32 ix3;
    s32 iy0;
    f32 cosA;
    u32 firstColor;
    u32 c0;
    f32 heightY;
    u32 c1;
    u32 c2;
    f32 x3;
    s32 ix1;
    s32 iy1;
    f32 spacing;
    s32 ix2;
    s32 iy2;
    s32 ix0;
    f32 x;
    f32 y;
    f32 unitX;
    f32 penY;
    f32 unitY;
    f32 width;
    f32 invW;
    f32 invH;
    f32 x2;
    f32 scaleY;
    f32 penX;
    f32 ax;
    f32 ay;
    f32 u0;
    f32 u1;
    f32 offsetY;
    f32 v1;
    f32 x0;
    f32 scaleX;
    f32 *table;
    f32 offsetX;
    f32 adv;
    f32 sinA;
    f32 ox;
    f32 x1;
    f32 y2;
    u32 c3;
    f32 v0;
    s32 c;
    f32 ry;
    f32 y1;
    f32 widthX;
    f32 widthY;
    s32 angle;
    u8 measured;
    f32 rx;
    f32 lineHeight;
    f32 oy;
    f32 height;
    f32 y0;
    f32 y3;
    f32 glyphHeight;

    if (packet->zoneEnabled && !string) {
        FO_iManageZoneDisplay(font, packet, 1, NULL);
        return;
    }
    if (packet->textMode & FO_TEXT_SHADOW) {
        FO_ColorIndex savedIndex = packet->colorIndex;
        FO_Color savedColor = packet->color;

        x = packet->x;
        y = packet->y;
        packet->colorIndex = packet->shadowColorIndex;
        packet->color = packet->shadowColor;
        packet->x += packet->shadowX;
        packet->y += packet->shadowY;
        packet->textMode &= ~FO_TEXT_SHADOW;
        FO_vAddPacketToFontDMASequence(font, packet, string);
        packet->colorIndex = savedIndex;
        packet->color = savedColor;
        packet->x = x;
        packet->y = y;
        packet->textMode |= FO_TEXT_SHADOW;
    }
    string = string != NULL ? string : packet->string;

    measured = 0;
    scaleX = packet->fScaleX;
    scaleY = packet->fScaleY;
    unitX = 16.0f * ((f32)packet->viewW * scaleX);
    unitY = 16.0f * (packet->fbRatioY * ((f32)packet->viewH * scaleY));
    ax = 0.0f;
    ay = 0.0f;
    if (packet->textMode & 0xFF) {
        width = FO_fComputeStringSize(font, packet, string);
        measured = 1;
        if (packet->textMode & FO_TEXT_RIGHT) {
            ax = 1.0f;
        } else if (packet->textMode & FO_TEXT_CENTER) {
            ax = 0.5f;
        } else if (packet->textMode & FO_TEXT_ALIGN_X) {
            ax = packet->alignX;
        }
    }
    if (packet->textMode & 0xFF00) {
        if (packet->textMode & FO_TEXT_BOTTOM) {
            ay = 1.0f;
        } else if (packet->textMode & FO_TEXT_MIDDLE) {
            ay = 0.5f;
        } else if (packet->textMode & FO_TEXT_ALIGN_Y) {
            ay = packet->alignY;
        }
    }

    x = packet->x;
    y = packet->y;
    if (packet->angle != 0.0f) {
        table = MA_fpSinTable_g;
        angle = FloatToInt(ANGLE_UNITS * packet->angle);
        sinA = table[angle & 0x3FFF];
        cosA = table[(angle + 0x1000) & 0x3FFF];
        if (ax != 0.0f) {
            width = FO_fComputeStringSize(font, packet, string);
            measured = 1;
            x -= cosA * (width * ax);
            y += sinA * (width * ax);
        }
        lineHeight = font->lineHeight * scaleY;
        height = lineHeight * ay;
        x -= sinA * height;
        y -= cosA * height;
    } else {
        if (ax != 0.0f) {
            width = FO_fComputeStringSize(font, packet, string);
            measured = 1;
            x -= width * ax;
        }
        lineHeight = font->lineHeight * scaleY;
        y -= lineHeight * ay;
    }

    x = 16.0f * ((f32)packet->viewX + (x * (f32)packet->viewW + FO_PIXEL_OFFSET));
    y = (2048.0f - 224.0f * packet->fbRatioY) + packet->fbRatioY * (y * (f32)packet->viewH);
    y = 16.0f * (y + (f32)packet->viewY * packet->fbRatioY);
    penX = 0.0f;
    penY = 0.0f;
    spacing = packet->fSpacingScale;
    if (packet->useEnvelope) {
        if (!measured && packet->useEnvelope) {
            width = FO_fComputeStringSize(font, packet, string);
        }
        invW = 1.0f / (width / scaleX);
        invH = 1.0f / font->lineHeight;
    }
    if (packet->colorIndex == FO_COLOR_CUSTOM) {
        color = packet->color.rgba;
    } else {
        color = FO_gtFontColors[packet->colorIndex];
    }
    firstColor = color;
    out = font->write;

    for (;;) {
        switch (*string) {
        case 1:
            color = FO_gtFontColors[string[1]];
            string += 2;
            break;
        case 2:
            color = firstColor;
            string++;
            break;
        }
        if (!(c = *string)) {
            break;
        }
        info = font->map[FO_CHAR(*string)];
        if (info) {
            offsetX = info->offsetX;
            offsetY = info->offsetY;
            ox = offsetX * unitX;
            oy = offsetY * unitY;
            if (c != ' ') {
                switch (font->drawMode) {
                case FO_DRAW_SPRITES:
                    *out++ = color;
                    *out++ = (u32)info->uv[0];
                    *out++ = FO_XYZ(FloatToInt(x + ox), FloatToInt(y + oy));
                    *out++ = (u32)info->uv[3];
                    *out++ = FO_XYZ(FloatToInt(x + ox + info->width * unitX),
                                    FloatToInt(y + oy + info->height * unitY));
                    break;
                case FO_DRAW_STRIPS:
                    if (packet->angle != 0.0f) {
                        glyphHeight = info->height;
                        heightX = sinA * glyphHeight;
                        widthX = cosA * info->width;
                        heightY = cosA * glyphHeight;
                        widthY = -sinA * info->width;
                        rx = sinA * offsetY + cosA * offsetX;
                        x0 = x + rx * unitX;
                        x1 = x0 + widthX * unitX;
                        ry = cosA * offsetY - sinA * offsetX;
                        y0 = y + ry * unitY;
                        y1 = y0 + widthY * unitY;
                        x2 = x0 + heightX * unitX;
                        y2 = y0 + heightY * unitY;
                        y3 = y1 + heightY * unitY;
                        x3 = x1 + heightX * unitX;
                        ix0 = FloatToInt(x0);
                        iy0 = FloatToInt(y0);
                        ix1 = FloatToInt(x1);
                        iy1 = FloatToInt(y1);
                        ix2 = FloatToInt(x2);
                        iy2 = FloatToInt(y2);
                        ix3 = FloatToInt(x3);
                        iy3 = FloatToInt(y3);
                    } else {
                        x0 = x + ox;
                        y0 = y + oy;
                        x3 = x0 + info->width * unitX;
                        y3 = y0 + info->height * unitY;
                        ix0 = FloatToInt(x0);
                        iy0 = FloatToInt(y0);
                        ix3 = FloatToInt(x3);
                        iy3 = FloatToInt(y3);
                        ix1 = ix3;
                        iy1 = iy0;
                        ix2 = ix0;
                        iy2 = iy3;
                    }
                    if (packet->useEnvelope) {
                        if (packet->useEnvelope & 4) {
                            u0 = 0.5f * info->width + (penX + offsetX);
                            v0 = 0.5f * info->height + (penY + offsetY);
                            c0 = c1 = c2 = c3 = FO_uiComputeEnvColor(packet, invW, invH, u0, v0);
                        } else {
                            u0 = penX + offsetX;
                            v0 = penY + offsetY;
                            u1 = u0 + info->width;
                            v1 = v0 + info->height;
                            c0 = FO_uiComputeEnvColor(packet, invW, invH, u0, v0);
                            c1 = FO_uiComputeEnvColor(packet, invW, invH, u1, v0);
                            c2 = FO_uiComputeEnvColor(packet, invW, invH, u0, v1);
                            c3 = FO_uiComputeEnvColor(packet, invW, invH, u1, v1);
                        }
                    } else {
                        c0 = c1 = c2 = c3 = color;
                    }
                    *out++ = c0;
                    *out++ = (u32)info->uv[0];
                    *out++ = FO_XYZ(ix0, iy0);
                    *out++ = c1;
                    *out++ = (u32)info->uv[1];
                    *out++ = FO_XYZ(ix1, iy1);
                    *out++ = c2;
                    *out++ = (u32)info->uv[2];
                    *out++ = FO_XYZ(ix2, iy2);
                    *out++ = c3;
                    *out++ = (u32)info->uv[3];
                    *out++ = FO_XYZ(ix3, iy3);
                    break;
                }
                font->count++;
            }
            adv = FO_GetAdvance(packet, info) * spacing;
            penX += adv;
            if (packet->angle != 0.0f) {
                x += unitX * (cosA * adv);
                y += unitY * (-sinA * adv);
            } else {
                x += adv * unitX;
            }
        }
        string++;
    }
    font->write = out;
}

s32 FO_iEndFontDMASequence(FO_Font *font, void **data)
{
    s32 size;

    if (!font->count) {
        return 0;
    }
    if ((u32)font->write & 0xF) {
        *font->write++ = 0;
    }
    size = (u32)((u8 *)font->write - (u8 *)font->start) >> 4;
    font->vifTag[3] = (size - 1) | VIF_DIRECT;
    ((FO_GifTag *)font->gifTag)->nloop = font->count;
    *data = font->start;
    return size;
}

s32 FO_iFindFontCharPosInString(FO_Font *font, FO_Packet *packet, const char *string, s32 pos, s8 c, f32 *x,
                                f32 *width, f32 *offsetX, f32 *offsetY)
{
    FO_GlyphInfo *info;
    u8 found;
    f32 size;
    f32 advance;
    f32 scale;

    scale = packet->fSpacingScale * packet->fScaleX;
    string += pos;
    found = 0;
    size = 0.0f;
    while (*string) {
        info = font->map[FO_CHAR(*string)];
        if (info) {
            advance = scale * FO_GetAdvance(packet, info);
            if (*string == c) {
                found = 1;
                break;
            }
            size += advance;
            pos++;
        }
        string++;
    }
    if (!found) {
        return -1;
    }
    if (x) {
        *x = size;
    }
    if (width) {
        *width = advance;
    }
    if (offsetX) {
        *offsetX = info->offsetX * scale;
    }
    if (offsetY) {
        *offsetY = info->offsetY * scale;
    }
    return pos;
}

f32 FO_fComputeStringSize(FO_Font *font, FO_Packet *packet, const char *string)
{
    f32 size;
    f32 scale;
    FO_GlyphInfo *info;

    scale = packet->fSpacingScale * packet->fScaleX;
    size = 0.0f;
    while (*string) {
        info = font->map[FO_CHAR(*string)];
        if (info) {
            size += scale * FO_GetAdvance(packet, info);
        }
        string++;
    }
    return size;
}

s32 FO_iManageZoneDisplay(FO_Font *font, FO_Packet *packet, s32 draw, const char *string)
{
    char *start;
    char *p;
    char *space;
    s32 lines;
    f32 lineHeight;
    char c;
    char ch;
    s32 n;
    char *end;

    if (packet->zone[2] <= 0.0f || packet->zone[3] <= 0.0f) {
        return 0;
    }
    lineHeight = font->lineHeight * packet->fScaleY;
    lines = 0;
    packet->x = packet->zone[0] + packet->zone[2] * packet->x;
    packet->y = packet->zone[1] + packet->zone[3] * packet->y;
    if (!string) {
        string = packet->string;
    }
    start = (char *)string;
    p = (char *)string;
    space = NULL;
    for (;;) {
        c = *p;
        if (c == ' ' || c == '\n' || c == 0) {
            *p = 0;
            if (FO_fComputeStringSize(font, packet, start) <= packet->zone[2]) {
                *p = c;
                space = p;
                if (*p == 0) {
                    if (draw) {
                        FO_vAddPacketToFontDMASequence(font, packet, start);
                    }
                    break;
                }
                if (*p == '\n') {
                    *p = 0;
                    if (draw) {
                        FO_vAddPacketToFontDMASequence(font, packet, start);
                    }
                    *p = c;
                    packet->y += lineHeight;
                    lines++;
                    if (draw && !(packet->y + lineHeight <= packet->zone[1] + packet->zone[3])) {
                        return lines;
                    }
                    for (; *p; p++) {
                        if (*p != ' ' && *p != '\n') {
                            break;
                        }
                    }
                    start = p;
                    p--;
                    space = NULL;
                }
            } else {
                *p = c;
                if (!space) {
                    n = p - start - 1;
                    for (; n > 0; n--) {
                        end = start + n;
                        ch = *end;
                        *end = 0;
                        if (FO_fComputeStringSize(font, packet, start) <= packet->zone[2]) {
                            if (draw) {
                                FO_vAddPacketToFontDMASequence(font, packet, start);
                            }
                            packet->y += lineHeight;
                            lines++;
                            if (draw && !(packet->y + lineHeight <= packet->zone[1] + packet->zone[3])) {
                                return lines;
                            }
                            start += n;
                            *end = ch;
                            p = start;
                            break;
                        }
                        *end = ch;
                    }
                    if (n == 0) {
                        return -1;
                    }
                } else {
                    ch = *space;
                    *space = 0;
                    if (draw) {
                        FO_vAddPacketToFontDMASequence(font, packet, start);
                    }
                    *space = ch;
                    packet->y += lineHeight;
                    lines++;
                    if (draw && !(packet->y + lineHeight <= packet->zone[1] + packet->zone[3])) {
                        return lines;
                    }
                    for (; *space; space++) {
                        if (*space != ' ' && *space != '\n') {
                            break;
                        }
                    }
                    p = space - 1;
                    start = space;
                    space = NULL;
                }
            }
        }
        p++;
    }
    return lines;
}

u32 FO_uiComputeEnvColor(FO_Packet *packet, f32 invW, f32 invH, f32 x, f32 y)
{
    u32 color[4];
    FO_ColorBytes result;
    FO_WidthSection *next;
    FO_WidthSection *cur;
    FO_WidthSection *bottom;
    FO_WidthSection *top;
    f32 t;
    s32 i;

    cur = packet->sections;
    next = cur + 1;
    top = packet->heightSections;
    bottom = top + 1;
    x *= invW;
    x = packet->interval.invLength * (x - packet->interval.start);
    y *= invH;
    x = FO_Fraction(x);
    if (x < 0.0f) {
        x = 1.0f + x;
    }
    y = FO_Fraction(y);
    if (y < 0.0f) {
        y = 1.0f + y;
    }
    if (packet->useEnvelope & 1) {
        for (i = 0; i < 4; i++) {
            if (x <= next->start) {
                t = cur->invWidth * (x - cur->start);
                FO_MIX_COLORS(color, cur, next, t);
                break;
            }
            cur++;
            next++;
        }
    }
    if (packet->useEnvelope & 2) {
        FO_MIX_COLORS(color, top, bottom, y);
    }
    result.c[0] = color[0] & 0xFF;
    result.c[1] = color[1] & 0xFF;
    result.c[2] = color[2] & 0xFF;
    result.c[3] = color[3] & 0xFF;
    return result.rgba;
}

GLOBAL(u8 FO_gtCLUTs[3][0x40]);
GLOBAL(u32 FO_gtFontColors[19]);
