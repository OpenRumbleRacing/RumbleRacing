/*
 * This file draws simple 2D primitives, such as lines, triangles and rectangles. It moves the
 * vertices from viewport coordinates to screen coordinates and makes a packet for the graphics
 * hardware. Then it adds the packet to the display list. It also keeps the current viewport,
 * frame size and default color. The menus, the race display and some effects use this module.
 */

#include "llprims.h"

#include "ucirc.h"
#include "lllist.h"
#include "ucamera.h"

PR_PrimitiveMgr *PR_gspCurrentPrimitiveMgr;

extern u8 PR_gipDawingKick[7][2];

typedef union {
    u32 word[4];
    u64 dword[2];
    f32 f[4];
    s32 i[4];
} PR_Quad;

typedef struct {
    PR_Quad vertices[4000];
    PR_Quad texCoords[4000];
} PR_PrimInfo;

extern PR_PrimInfo gPrimInfo;

static inline u32 *PR_WordAt(s32 index)
{
    s32 offset = index * 4;

    return (u32 *)((u32)PR_gspCurrentPrimitiveMgr->spCurrentBuffer + offset);
}

static inline void PR_AddWord(u32 word)
{
    *PR_WordAt(PR_gspCurrentPrimitiveMgr->numWords) = word;
    PR_gspCurrentPrimitiveMgr->numWords++;
}

static inline void PR_AddFirstWord(u32 word)
{
    u32 value = word;
    s32 index = PR_gspCurrentPrimitiveMgr->numWords * 4;

    *(u32 *)((u32)PR_gspCurrentPrimitiveMgr->spCurrentBuffer + index) = value;
    PR_gspCurrentPrimitiveMgr->numWords++;
}

static inline s32 PR_AddWordAt(u32 word)
{
    PR_AddWord(word);
    return PR_gspCurrentPrimitiveMgr->numWords - 1;
}

static inline u32 *PR_WordOf(PR_PrimitiveMgr *mgr, s32 index)
{
    s32 offset = index * 4;

    return (u32 *)((u32)mgr->spCurrentBuffer + offset);
}

#define PR_ADD_QUAD(quad)                                                        \
    {                                                                            \
        u32 *dest = PR_WordAt(PR_gspCurrentPrimitiveMgr->numWords);              \
                                                                                 \
        dest[0] = (quad).word[0];                                                \
        dest[1] = (quad).word[1];                                                \
        dest[2] = (quad).word[2];                                                \
        dest[3] = (quad).word[3];                                                \
        PR_gspCurrentPrimitiveMgr->numWords += 4;                                \
    }

static inline void PR_ConvertColor(const void *color, void *d)
{
#ifdef __MWERKS__
    asm {
        .set noreorder
        lqc2 vf9, 0(color)
        lui $8, 0x437F
        ctc2 $8, $vi21
        vnop
        vmuli.xyzw vf9, vf9, I
        vftoi0.xyzw vf9, vf9
        sqc2 vf9, 0(d)
        .set reorder
    }
#else
    s32 i;

    for (i = 0; i < 4; i++) {
        ((s32 *)d)[i] = (s32)(255.0f * ((const f32 *)color)[i]);
    }
#endif
}

STATIC void PR_vAllocateDataBuffers(void)
{
    PR_gspCurrentPrimitiveMgr->spBuffers = Circular_MemAllocFunc(2 * sizeof(PR_Buffer), 2, 16);
}

STATIC void PR_vReleaseDataBuffers(void)
{
    Circular_MemFreeFunc(PR_gspCurrentPrimitiveMgr->spBuffers);
}

void PR_vInitModule(void)
{
    PR_vAllocateDataBuffers();
    PR_gspCurrentPrimitiveMgr->scaleX = 1.0f;
    PR_gspCurrentPrimitiveMgr->scaleY = 1.0f;
    PR_vBuildTransformationAndClippingMatrices();
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_vSetCurrentFrameBuffer(512, 224, 1.0f, 0.5f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    PR_gspCurrentPrimitiveMgr->color.x = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.y = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.z = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.w = 1.0f;
    PR_vSetCurrentBuffer(0);
}

void PR_vCloseModule(void)
{
    PR_vReleaseDataBuffers();
}

void PR_vSetCurrentBuffer(s32 index)
{
    PR_gspCurrentPrimitiveMgr->bufferIndex = index;
    PR_vClearCurrentBuffer();
}

void PR_vClearCurrentBuffer(void)
{
    PR_gspCurrentPrimitiveMgr->spCurrentBuffer =
        &PR_gspCurrentPrimitiveMgr->spBuffers[PR_gspCurrentPrimitiveMgr->bufferIndex];
    PR_gspCurrentPrimitiveMgr->numWords = 0;
}

void PR_vAddPrimsToDisplayList(s32 type, Vec4 *vertices, Vec4 *colors, Vec4 *texCoords, s32 count)
{
    s32 size;
    PR_Quad quad;
    PR_Quad *vertex;
    s32 draws;
    s32 start;
    s32 i;
    Mat44 *matrix;
    PR_PrimitiveMgr *mgr = PR_gspCurrentPrimitiveMgr;
    PR_PrimInfo *info = &gPrimInfo;
    s32 tag;
    s32 previous;
    s32 clipped;

    if (mgr->matrix == NULL) {
        matrix = &mgr->toScreen;
    } else {
        matrix = mgr->matrix;
    }
    Mat_Load(matrix);
    for (i = 0; i < count; i++) {
        Vec_TransformLoaded(&info->vertices[i], &vertices[i]);
        vertex = &info->vertices[i];
        if (vertex->f[3] != 1.0f) {
            f32 q = 1.0f / vertex->f[3];

            vertex->f[0] *= q;
            vertex->f[1] *= q;
            vertex->f[2] *= q;
            vertex->f[3] = q;
            if (texCoords) {
                info->texCoords[i].f[0] = q * texCoords[i].x;
                info->texCoords[i].f[1] = q * texCoords[i].y;
            }
        } else if (texCoords) {
            info->texCoords[i].f[0] = texCoords[i].x;
            info->texCoords[i].f[1] = texCoords[i].y;
        }
    }

    start = mgr->numWords;
    PR_AddFirstWord(0x13000000);
    tag = PR_AddWordAt(0);
    quad.dword[0] = (u64)0x10000000 << 32 | 1;
    quad.dword[1] = 0xE;
    PR_ADD_QUAD(quad);
    quad.dword[0] = 0;
    quad.dword[1] = 0x3F;
    PR_ADD_QUAD(quad);
    quad.dword[0] = (s64)count | ((u64)0x4000 << 32 | 0x8000) | (u64)(u8)type << 47 | (u64)0x30000000 << 32;
    quad.dword[1] = 0x412;
    PR_ADD_QUAD(quad);

    previous = 0;
    for (i = 0; i < count; i++) {
        quad.word[0] = *(u32 *)&info->texCoords[i].f[0];
        quad.word[1] = *(u32 *)&info->texCoords[i].f[1];
        quad.word[2] = info->vertices[i].word[3];
        quad.word[3] = 0;
        PR_ADD_QUAD(quad);
        PR_ConvertColor(colors ? &colors[i] : &mgr->color, &quad);
        PR_ADD_QUAD(quad);

        clipped = 0;
        if (info->vertices[i].f[0] < 0.0f || info->vertices[i].f[1] < 0.0f || info->vertices[i].f[2] < 0.0f ||
            !(info->vertices[i].f[0] < 4096.0f) || !(info->vertices[i].f[1] < 4096.0f)) {
            clipped = 1;
        }
        quad.i[0] = FloatToInt(16.0f * info->vertices[i].f[0]);
        quad.i[1] = FloatToInt(16.0f * info->vertices[i].f[1]);
        quad.i[2] = FloatToInt(info->vertices[i].f[2]) << 4;
        quad.i[3] = (previous | clipped) << 15;
        if (previous) {
            if (i == PR_gipDawingKick[(u8)type][0]) {
                draws = 1;
            } else if (i > PR_gipDawingKick[(u8)type][0] &&
                       (i - PR_gipDawingKick[(u8)type][0]) % PR_gipDawingKick[(u8)type][1] == 0) {
                draws = 1;
            }
        }
        PR_ADD_QUAD(quad);
        previous = clipped;
    }

    type = tag * 4;
    *(u32 *)((u32)PR_gspCurrentPrimitiveMgr->spCurrentBuffer + type) =
        (u32)(mgr->numWords - tag - 1) >> 2 | 0x50000000;
    while ((size = mgr->numWords - start) & 3) {
        PR_AddWord(0);
    }
    DL_vAddDataToDisplayList(PR_WordOf(mgr, start), size / 4);
}

void PR_vSetCurrentViewport(s32 x, s32 y, s32 w, s32 h)
{
    PR_PrimitiveMgr *mgr = PR_gspCurrentPrimitiveMgr;

    mgr->viewX = x;
    mgr->viewY = y;
    mgr->viewW = w;
    mgr->viewH = h;
    PR_vBuildTransformationAndClippingMatrices();
}

void PR_vGetCurrentViewport(s32 *x, s32 *y, s32 *w, s32 *h)
{
    PR_PrimitiveMgr *mgr = PR_gspCurrentPrimitiveMgr;

    *x = mgr->viewX;
    *y = mgr->viewY;
    *w = mgr->viewW;
    *h = mgr->viewH;
    PR_vBuildTransformationAndClippingMatrices();
}

void PR_vSetCurrentViewportFromCamera(Camera *camera)
{
    PR_vSetCurrentViewport(FloatToInt(camera->viewX), FloatToInt(camera->viewY),
                            FloatToInt(camera->viewW), FloatToInt(camera->viewH));
}

void PR_vBuildTransformationAndClippingMatrices(void)
{
    PR_PrimitiveMgr *mgr = PR_gspCurrentPrimitiveMgr;

    Mat_SetIdentity(&mgr->toScreen);
    mgr->toScreen.row[3].x = 2048.0f - (f32)(mgr->frameW / 2) + (f32)mgr->viewX * mgr->frameRatioX;
    mgr->toScreen.row[3].y = 2048.0f - (f32)(mgr->frameH / 2) + (f32)mgr->viewY * mgr->frameRatioY;
    mgr->toScreen.row[0].x = mgr->frameRatioX * ((f32)mgr->viewW * mgr->scaleX);
    mgr->toScreen.row[1].y = mgr->frameRatioY * ((f32)mgr->viewH * mgr->scaleY);
    mgr->toScreen.row[2].z = 16777215.0f;
    Mat_SetIdentity(&mgr->toGSClip);
    mgr->toGSClip.row[0].x = mgr->frameRatioX * ((f32)mgr->viewW * mgr->scaleX) / 1748.0f;
    mgr->toGSClip.row[1].y = mgr->frameRatioY * ((f32)mgr->viewH * mgr->scaleY) / 1748.0f;
    mgr->toGSClip.row[2].z = 1.0f;
}

void PR_vSetCurrentFrameBuffer(s32 w, s32 h, f32 ratioX, f32 ratioY)
{
    PR_PrimitiveMgr *mgr = PR_gspCurrentPrimitiveMgr;

    mgr->frameW = w;
    mgr->frameH = h;
    mgr->frameRatioX = ratioX;
    mgr->frameRatioY = ratioY;
    PR_vBuildTransformationAndClippingMatrices();
}

GLOBAL(u8 PR_gipDawingKick[7][2]);
GLOBAL(u8 PR_gsPrimitiveMgr[0xD0]);
GLOBAL(PR_PrimInfo gPrimInfo);
