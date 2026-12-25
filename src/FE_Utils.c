/*
 * This file contains the tools that the front end uses to draw its screens. It draws
 * backgrounds, pictures, lines, rectangles, frames, help text and strings. It also controls
 * the image slots, the car models that the front end loads, the passwords and the locks of
 * cars and tracks. Other functions receive the front end resources from the data stream and
 * keep pointers to them. The menu screens and the front end core call these functions.
 */

#include "fe_utils.h"
#include "fe_core.h"

#include "ures.h"
#include "ucirc.h"
#include "llinput.h"
#include "llpict.h"
#include "lllist.h"
#include "dsregs.h"
#include "lldisst.h"
#include "llprims.h"
#include "lltex.h"
#include "lltexgrp.h"
#include "ufont.h"
#include "uviewprt.h"
#include "umath.h"
#include "clib.h"
#include "uaudio.h"

#ifdef __MWERKS__
#pragma fast_fptosi on
#endif

static f32 gAlphaMod_TL;
static f32 gAlphaMod_TR;
static f32 gAlphaMod_BR;
static f32 gAlphaMod_BL;

extern DriverID pDriverID[36];

extern f32 gImgOpacity;
extern f32 gFntOpacity;
extern s32 gFrameIndex;
extern f32 gFntGlowOpacity;

void DS_vSetCurrentBuffer(s32 index);
void VM_vSetCurrentBuffer(s32 index);

typedef struct {
    u16 count;
    u8 shift;
    u8 unk_03;
    u8 *unk_04;
    u8 *unk_08;
    u16 data[1];
} FE_RLEData;

extern u8 gFEndVRAMLoc;
#ifdef VERSION_RELEASE
extern u8 gFEPollingCars;
extern u8 gFEDownloadingCar;
extern u8 gFECarLoading;
#endif
extern u32 feCounter;

void FE_PrepareCar(s32 slot, s32 arg);
void FE_CarInit(s32 player);
void FE_LoadCarResource(s32 player, s32 car, s32 skin);

int sprintf(char *out, const char *fmt, ...);
char *FE_FindTextRes(s32 id);
u8 FE_CheckInput(s32 buttons, s32 player, s32 repeat);
void FE_UnlockFeatures(void);
void FE_UnlockFeaturesForTopCup(s32 cup);
s32 RB_LoadResource(s32 stream, s32 car);
TX_TextureGroup *TX_spParseTextureGroupFromStream(u8 *p, s32 keep);
void TX_vFreeTextureGroup(TX_TextureGroup *group);
void TG_vFreeTextureGroupID(s32 id);
#ifdef VERSION_RELEASE
void TG_vSetTextureGroupIDOffset(s32 id, s32 offset);
void UAudio_SetMusicVolume(s32 volume);
s32 Stream_IsMusicActive(void);
void Stream_StartMusic(s32 flag);
#endif
void FO_vAddStringToDisplayList(f32 x, f32 y, const char *string);
s32 FO_iFindFontCharPosInString(FO_Font *font, FO_Packet *packet, const char *string, s32 start, s8 code,
                                f32 *x, f32 *width, f32 *offsetX, f32 *offsetY);

typedef struct PI_PictureFile PI_PictureFile;

PI_Picture *PI_spDecodePictureAndLoadIntoVRAM(PI_PictureFile *file, s32 size);

typedef struct {
    u8 type;
    s32 w;
    s32 h;
    s32 drawW;
    s32 drawH;
    f32 u;
    f32 v;
    s32 id;
    void *data;
} FE_ImageSlot;
ASSERT_SIZE(FE_ImageSlot, 0x24);

typedef struct {
    s32 x, y;
    s32 group;
    s32 slot;
    s32 w, h;
    s32 drawW, drawH;
    f32 dx, dy;
    char code;
} FE_FontImage;
ASSERT_SIZE(FE_FontImage, 0x2C);

typedef struct {
    f32 offset;
    f32 light;
} FE_GridPoint;

#define CAR_TEXTURE_GROUP       2
#define FE_CAR_LOCK(car, skin)  gFEData.locks.b[(car) * 3 + (skin)]
#define FE_TRACK_LOCK(group, n) (gFEData.locks.b + 0x6C + (group) * 2)[n]
#define FE_CUP_LOCK(cup)        gFEData.locks.b[0x7C + (cup) * 14]

static FE_ImageSlot gImgSlot[40];
extern PI_Picture *gCurBackgroundPic;
extern FE_FontImage gFontImg[10];
extern f32 gFntShadowDist;
extern f32 gFntShadowOpacity;
extern u8 gDrawSpecialChars;
extern u8 gDiscardComingCarData;
extern Vec4 gGrid_xpUVs[16][16][6];
extern Vec4 gGrid_xpColors[16][16][6];
extern Vec4 gGrid_xpVertices[16][16][6];
extern FE_GridPoint gBackGrid[17][17];
extern FE_TrackId pCupLayout[14][4];
extern s32 pCtrlLayoutMap_Dual[3][13];
extern s32 gUserKeysArray[2][13];
extern char *pButtonHelp[31];
extern u8 gInFrontEnd;
extern Variables *gGlobalsBuffer;
extern f32 gScrnX_ModScale;
extern f32 gScrnY_ModScale;
extern s32 gSimuTick;
extern s32 gSimuTickLastFrameDuration;

void FE_SelectFont(s32 font);
void FE_SetFontDropShadow(f32 distance, f32 opacity);
s32 FE_GetStringWidth(const char *string);
u8 FE_GetCarLock(s32 car, s32 player);
void FE_FillRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 alpha);
void FE_DrawLine(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 width, s32 alpha);
void FE_DecorateFrame(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 style);
s32 FE_DrawStringBox(s32 r, s32 g, s32 b, const char *str, s32 x0, s32 y0, s32 x1, s32 y1, s32 justify);
void FE_RenderImage(s32 slot, f32 x0, f32 y0, f32 x1, f32 y1, f32 z);
void FE_RenderHelp(s32 pad, const char *str, s32 x, s32 y, s32 left, s32 right, s32 arg6);
void FE_FindPulse(s32 *r, s32 *g, s32 *b, s8 on);
void FE_ClearImageSlot(s32 slot);
s32 FE_SetupCarImage(s32 picture, s32 slot);
void FE_RenderCarImage(s8 image, s8 car, s32 x, s32 y, s32 arg4, s32 clip);
s32 FE_ClipDrawString(s32 r, s32 g, s32 b, const char *str, s32 x, s32 y, s32 left, s32 right);
s32 FE_DrawString(s32 r, s32 g, s32 b, const char *str, s32 x, s32 y, s32 justify);

#define SCREEN_X(v)        (gScrnX_ModScale * (1.0f / 512.0f * (v)))
#define SCREEN_Y(v)        (gScrnY_ModScale * (1.0f / 448.5f * (v)))
#define COLOR(c)           (1.0f / 511.0f * (f32)(c))
#define CLAMP(v, min, max) ((v) < (min) ? (min) : (v) > (max) ? (max) \
                                                              : (v))

static inline void DS_SetTexA(u8 ta0, u8 ta1, u8 aem)
{
    DS_gspCurrentDisplayState->texaTa0 = ta0;
    DS_gspCurrentDisplayState->texaTa1 = ta1;
    DS_gspCurrentDisplayState->texaAem = aem;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TEXA;
}

static inline void DS_SetTex1Both(s64 filter, f32 k)
{
    DS_Context *context;
    DS_DisplayState *ds;
    s64 tex1;

    tex1 = (s64)FloatToInt(16.0f * k) << 32 | filter;
    ds = DS_gspCurrentDisplayState;
    context = ds->contexts;
    context->tex1 = tex1;
    context->changed |= DS_CTX_TEX1;
    context++;
    context->tex1 = tex1;
    context->changed |= DS_CTX_TEX1;
}

static inline void DS_SetTex1FilterFirst(s64 filter, f32 k)
{
    DS_DisplayState *ds;
    s64 tex1;

    tex1 = (s64)FloatToInt(16.0f * k) << 32 | filter;
    ds = DS_gspCurrentDisplayState;
    ds->contexts[0].tex1 = tex1;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void DS_SetPicture(PI_Picture *picture)
{
    DS_Context *context;
    s64 tex0;
    s64 clamp;

    tex0 = (s64)picture->vram | (s64)picture->bufferWidth << 14 | (s64)picture->psm << 20 |
           (s64)picture->tw << 26 | (s64)picture->th << 30 | (s64)0x80000004 << 32;
    clamp = 5;
    context = DS_gspCurrentDisplayState->contexts;
    context->tex0 = tex0;
    context->clamp = clamp;
    context->textureRegs = 2;
    context->changed |= DS_CTX_TEXTURE;
    context++;
    context->tex0 = tex0;
    context->clamp = clamp;
    context->textureRegs = 2;
    context->changed |= DS_CTX_TEXTURE;
}

static inline void FE_SetCorners(Vec4 *v, f32 x0, f32 y0, f32 x1, f32 y1)
{
    if (v != NULL) {
        v[0].x = x0;
        v[0].y = y0;
        v[0].z = 1.0f;
        v[0].w = 1.0f;
        v[1].x = x1;
        v[1].y = y1;
        v[1].z = 1.0f;
        v[1].w = 1.0f;
    }
}

static inline void FE_SetCornersInt(Vec4 *v, s32 x0, s32 y0, s32 x1, s32 y1)
{
    if (v != NULL) {
        v[0].x = x0;
        v[0].y = y0;
        v[0].z = 1.0f;
        v[0].w = 1.0f;
        v[1].x = x1;
        v[1].y = y1;
        v[1].z = 1.0f;
        v[1].w = 1.0f;
    }
}

static inline f32 FE_Sin(f32 angle)
{
    return MA_fpSinTable_g[FloatToInt(ANGLE_UNITS * angle) & 0x3FFF];
}

static inline void PR_SetScale(f32 x, f32 y)
{
    PR_gspCurrentPrimitiveMgr->scaleX = x;
    PR_gspCurrentPrimitiveMgr->scaleY = y;
    PR_vBuildTransformationAndClippingMatrices();
}

static inline void FE_SetTextColor(const Vec4 *color)
{
    FO_Packet *packet = &FO_sgspCurrentFontMgr->current;
    u8 *out;

    packet->colorIndex = FO_COLOR_CUSTOM;
    packet = &FO_sgspCurrentFontMgr->current;
    out = (u8 *)&packet->color;
    out[0] = 255.0f * color->x;
    out[1] = 255.0f * color->y;
    out[2] = 255.0f * color->z;
    out[3] = 255.0f * color->w;
}

static inline s32 FE_FindChar(const char *str, s32 start, s8 code, f32 *x, f32 *width, f32 *ox, f32 *oy)
{
    FO_Font *font = FO_sgspCurrentFontMgr->spFonts[FO_sgspCurrentFontMgr->current.font];
    FO_Packet *packet = &FO_sgspCurrentFontMgr->current;

    return FO_iFindFontCharPosInString(font, packet, str, start, code, x, width, ox, oy);
}

static inline void FE_SetTextColorRGBA(f32 r, f32 g, f32 b, f32 a)
{
    u8 *out;

    FO_sgspCurrentFontMgr->current.colorIndex = FO_COLOR_CUSTOM;
    out = (u8 *)&FO_sgspCurrentFontMgr->current.color;
    out[0] = 255.0f * r;
    out[1] = 255.0f * g;
    out[2] = 255.0f * b;
    out[3] = 255.0f * a;
}

STATIC void FO_vUpdatePacketEnvelopeIntervalData(FO_EnvelopeInterval *e)
{
    e->invLength = 1.0f / (e->end - e->start);
}

void FE_InitImageSlots(void)
{
    s32 i, j;

    for (i = 0; i < 40; i++) {
        gImgSlot[i].type = 0;
        gImgSlot[i].data = NULL;
    }
    for (i = 0; i <= 16; i++) {
        for (j = 0; j <= 16; j++) {
            gBackGrid[j][i].light = 1.0f;
            gBackGrid[j][i].offset = 0.0f;
            if (i < 16 && j < 16) {
                gGrid_xpVertices[j][i][0].z = 1.0f;
                gGrid_xpVertices[j][i][0].w = 1.0f;
                gGrid_xpVertices[j][i][1].z = 1.0f;
                gGrid_xpVertices[j][i][1].w = 1.0f;
                gGrid_xpVertices[j][i][2].z = 1.0f;
                gGrid_xpVertices[j][i][2].w = 1.0f;
                gGrid_xpVertices[j][i][3].z = 1.0f;
                gGrid_xpVertices[j][i][3].w = 1.0f;
                gGrid_xpVertices[j][i][4].z = 1.0f;
                gGrid_xpVertices[j][i][4].w = 1.0f;
                gGrid_xpVertices[j][i][5].z = 1.0f;
                gGrid_xpVertices[j][i][5].w = 1.0f;
                gGrid_xpColors[j][i][0].w = 1.0f;
                gGrid_xpColors[j][i][1].w = 1.0f;
                gGrid_xpColors[j][i][2].w = 1.0f;
                gGrid_xpColors[j][i][3].w = 1.0f;
                gGrid_xpColors[j][i][4].w = 1.0f;
                gGrid_xpColors[j][i][5].w = 1.0f;
            }
        }
    }
}

void FE_CloseImageSlots(s32 all)
{
    s32 i;

    for (i = 0; i < (all ? 40 : 10); i++) {
        if (gImgSlot[i].type) {
            FE_ClearImageSlot(i);
        }
    }
    for (i = 0; i < 1; i++) {
        if (pFEndData->txfGroups[i]) {
            TX_vFreeTextureGroup(pFEndData->txfGroups[i]);
            pFEndData->txfGroups[i] = NULL;
        }
    }
}

void FE_ClearImageSlot(s32 slot)
{
    if (gImgSlot[slot].data) {
        switch (gImgSlot[slot].type) {
        case 1:
        case 2:
            PI_vFreePicture(gImgSlot[slot].data);
            break;
        case 3:
            break;
        }
        gImgSlot[slot].data = NULL;
    }
    gImgSlot[slot].type = 0;
}

void FE_ClearScreen(f32 r, f32 g, f32 b)
{
    Vec4 corners[2];
    Vec4 color;

    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_SetPrimMode(0);
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DS_vAddChangingStates();
    DS_FlushStates();
    color.x = r;
    color.y = g;
    color.z = b;
    color.w = 1.0f;
    corners[0].x = 0.0f;
    corners[0].y = 0.0f;
    corners[0].z = 0.0f;
    corners[0].w = 1.0f;
    corners[1].x = 1.0f;
    corners[1].y = 1.0f;
    corners[1].z = 0.0f;
    corners[1].w = 1.0f;
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(PRIM_SPRITES, corners, NULL, NULL, 2);
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
}

void FE_SwapAllBuffers(void)
{
    DS_vSetCurrentBuffer(gFrameIndex & 1);
    DL_vSetCurrentBuffer(gFrameIndex & 1);
    PR_vSetCurrentBuffer(gFrameIndex & 1);
    VM_vSetCurrentBuffer(gFrameIndex & 1);
}

u8 FE_SetupBackground(s32 id)
{
    if (id == -1) {
        if (pFEndData) {
            pFEndData->background = -1;
        }
        if (gCurBackgroundPic) {
            PI_vFreePicture(gCurBackgroundPic);
            gCurBackgroundPic = NULL;
        }
        return 1;
    }
    if (pFEndData->background != id && pFEndData->backgrounds[id]) {
        if (gCurBackgroundPic) {
            PI_vFreePicture(gCurBackgroundPic);
            gCurBackgroundPic = NULL;
        }
        gCurBackgroundPic = PI_spDecodePictureAndLoadIntoVRAM(pFEndData->backgrounds[id]->data,
                                                              pFEndData->backgrounds[id]->size);
        pFEndData->background = id;
    }
    return pFEndData->backgrounds[id] ? 1 : 0;
}

void FE_RenderBackground(s32 depth)
{
    Vec4 corners[2];
    Vec4 uv[2];
    s32 j, i;
    s64 tick;
    PI_Picture *picture;
    u8 *mask;
    f32 sum, z;

    z = (f32)depth / 2048.0f;
    tick = gSimuTick;
    if (!gCurBackgroundPic) {
        return;
    }
    z = CLAMP(z, 0.0f, 1.0f);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetPrimMode(PRMODE_TME | PRMODE_IIP);
    DS_SetTex1FilterFirst(0x60, -4.0f);
    DS_SetPicture(gCurBackgroundPic);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_gspCurrentPrimitiveMgr->color.x = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.y = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.z = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.w = 1.0f;
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    if (pFEndData && pFEndData->background >= 0 && pFEndData->motionMasks[pFEndData->background]) {
        mask = pFEndData->motionMasks[pFEndData->background];
        for (i = 1; i < 16; i++) {
            for (j = 1; j < 16; j++) {
                sum = (f32)(u32)mask[i * 32 + j * 2];
                sum += (f32)(u32)mask[i * 32 + j * 2 + 1];
                sum += (f32)(u32)mask[i * 32 + j * 2 + 32];
                sum += (f32)(u32)mask[i * 32 + j * 2 + 33];
                sum /= 1020.0f;
                if (sum < 0.8f) {
                    sum = 0.0f;
                }
                gBackGrid[j][i].offset =
                    sum * (0.01f * FE_Sin(0.017453292f * (f32)(tick / 20 + i * 45)));
                gBackGrid[j][i].light = 1.0f + sum * (20.0f * gBackGrid[j][i].offset);
            }
        }
        for (i = 0; i < 16; i++) {
            for (j = 0; j < 16; j++) {
                gGrid_xpVertices[j][i][0].x = 1.0f / 16.0f * (f32)j;
                gGrid_xpVertices[j][i][0].y = 1.0f / 16.0f * (f32)i;
                gGrid_xpVertices[j][i][0].z = 1.0f - z;
                gGrid_xpVertices[j][i][1].x = 1.0f / 16.0f * (f32)(j + 1);
                gGrid_xpVertices[j][i][1].y = 1.0f / 16.0f * (f32)i;
                gGrid_xpVertices[j][i][1].z = 1.0f - z;
                gGrid_xpVertices[j][i][2].x = 1.0f / 16.0f * (f32)j;
                gGrid_xpVertices[j][i][2].y = 1.0f / 16.0f * (f32)(i + 1);
                gGrid_xpVertices[j][i][2].z = 1.0f - z;
                gGrid_xpVertices[j][i][3].x = 1.0f / 16.0f * (f32)(j + 1);
                gGrid_xpVertices[j][i][3].y = 1.0f / 16.0f * (f32)(i + 1);
                gGrid_xpVertices[j][i][3].z = 1.0f - z;
                gGrid_xpVertices[j][i][4].x = 1.0f / 16.0f * (f32)j;
                gGrid_xpVertices[j][i][4].y = 1.0f / 16.0f * (f32)(i + 1);
                gGrid_xpVertices[j][i][4].z = 1.0f - z;
                gGrid_xpVertices[j][i][5].x = 1.0f / 16.0f * (f32)(j + 1);
                gGrid_xpVertices[j][i][5].y = 1.0f / 16.0f * (f32)i;
                gGrid_xpVertices[j][i][5].z = 1.0f - z;

                gGrid_xpUVs[j][i][0].x = 1.0f / 16.0f * (f32)j * gCurBackgroundPic->maxU;
                gGrid_xpUVs[j][i][0].y = 1.0f / 16.0f * (f32)i * gCurBackgroundPic->maxV;
                gGrid_xpUVs[j][i][0].y += gBackGrid[j][i].offset;
                gGrid_xpUVs[j][i][1].x = 1.0f / 16.0f * (f32)(j + 1) * gCurBackgroundPic->maxU;
                gGrid_xpUVs[j][i][1].y = 1.0f / 16.0f * (f32)i * gCurBackgroundPic->maxV;
                gGrid_xpUVs[j][i][1].y += gBackGrid[j + 1][i].offset;
                gGrid_xpUVs[j][i][2].x = 1.0f / 16.0f * (f32)j * gCurBackgroundPic->maxU;
                gGrid_xpUVs[j][i][2].y = 1.0f / 16.0f * (f32)(i + 1) * gCurBackgroundPic->maxV;
                gGrid_xpUVs[j][i][2].y += gBackGrid[j][i + 1].offset;
                gGrid_xpUVs[j][i][3].x = 1.0f / 16.0f * (f32)(j + 1) * gCurBackgroundPic->maxU;
                gGrid_xpUVs[j][i][3].y = 1.0f / 16.0f * (f32)(i + 1) * gCurBackgroundPic->maxV;
                gGrid_xpUVs[j][i][3].y += gBackGrid[j + 1][i + 1].offset;
                gGrid_xpUVs[j][i][4].x = 1.0f / 16.0f * (f32)j * gCurBackgroundPic->maxU;
                gGrid_xpUVs[j][i][4].y = 1.0f / 16.0f * (f32)(i + 1) * gCurBackgroundPic->maxV;
                gGrid_xpUVs[j][i][4].y += gBackGrid[j][i + 1].offset;
                gGrid_xpUVs[j][i][5].x = 1.0f / 16.0f * (f32)(j + 1) * gCurBackgroundPic->maxU;
                gGrid_xpUVs[j][i][5].y = 1.0f / 16.0f * (f32)i * gCurBackgroundPic->maxV;
                gGrid_xpUVs[j][i][5].y += gBackGrid[j + 1][i].offset;

                gGrid_xpColors[j][i][0].x = 0.5f * gBackGrid[j][i].light;
                gGrid_xpColors[j][i][0].y = 0.5f * gBackGrid[j][i].light;
                gGrid_xpColors[j][i][0].z = 0.5f * gBackGrid[j][i].light;
                gGrid_xpColors[j][i][1].x = 0.5f * gBackGrid[j + 1][i].light;
                gGrid_xpColors[j][i][1].y = 0.5f * gBackGrid[j + 1][i].light;
                gGrid_xpColors[j][i][1].z = 0.5f * gBackGrid[j + 1][i].light;
                gGrid_xpColors[j][i][2].x = 0.5f * gBackGrid[j][i + 1].light;
                gGrid_xpColors[j][i][2].y = 0.5f * gBackGrid[j][i + 1].light;
                gGrid_xpColors[j][i][2].z = 0.5f * gBackGrid[j][i + 1].light;
                gGrid_xpColors[j][i][3].x = 0.5f * gBackGrid[j + 1][i + 1].light;
                gGrid_xpColors[j][i][3].y = 0.5f * gBackGrid[j + 1][i + 1].light;
                gGrid_xpColors[j][i][3].z = 0.5f * gBackGrid[j + 1][i + 1].light;
                gGrid_xpColors[j][i][4].x = 0.5f * gBackGrid[j][i + 1].light;
                gGrid_xpColors[j][i][4].y = 0.5f * gBackGrid[j][i + 1].light;
                gGrid_xpColors[j][i][4].z = 0.5f * gBackGrid[j][i + 1].light;
                gGrid_xpColors[j][i][5].x = 0.5f * gBackGrid[j + 1][i].light;
                gGrid_xpColors[j][i][5].y = 0.5f * gBackGrid[j + 1][i].light;
                gGrid_xpColors[j][i][5].z = 0.5f * gBackGrid[j + 1][i].light;
            }
        }
        PR_vAddPrimsToDisplayList(PRIM_TRIANGLES, gGrid_xpVertices[0][0], gGrid_xpColors[0][0], gGrid_xpUVs[0][0], 0x600);
    } else {
        FE_SetCorners(corners, 0.0f, 0.0f, 1.0f, 1.0f);
        corners[0].z = corners[1].z = 1.0f - z;
        uv[0].x = 0.0f;
        uv[0].y = 0.0f;
        uv[0].z = 0.0f;
        uv[0].w = 1.0f;
        picture = gCurBackgroundPic;
        uv[1].x = picture->maxU;
        uv[1].y = picture->maxV;
        uv[1].z = 0.0f;
        uv[1].w = 1.0f;
        PR_vAddPrimsToDisplayList(PRIM_SPRITES, corners, NULL, uv, 2);
    }
}

void FE_RenderImage(s32 slot, f32 x0, f32 y0, f32 x1, f32 y1, f32 z)
{
    Vec4 corners[2];
    Vec4 uv[2];
    Vec4 colors[2];
    Vec4 vertices[6];
    Vec4 vertexColors[6];
    Vec4 vertexUVs[6];
    PI_Picture *picture;
    TX_TextureGroup *group;
    TX_Texture *texture;
    s64 tex0, miptbp1, clamp;
    u32 id;

    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    if (z == 1.0f) {
        DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    } else {
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    }
    DS_SetAlpha(ALPHA_BLEND);
    DS_SetPrimMode(PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    if (slot < 10) {
        DS_SetTex1Both(0x60, -4.0f);
    } else {
        DS_SetTex1Both(0, -4.0f);
    }
    switch (gImgSlot[slot].type) {
    case 1:
        DS_SetPicture(gImgSlot[slot].data);
        picture = gImgSlot[slot].data;
        uv[0].x = 0.0f;
        uv[0].y = 0.0f;
        uv[0].z = 0.0f;
        uv[0].w = 1.0f;
        uv[1].x = picture->maxU;
        uv[1].y = picture->maxV;
        uv[1].z = 0.0f;
        uv[1].w = 1.0f;
        break;
    case 2:
        DS_SetPicture(gImgSlot[slot].data);
        uv[0].x = 0.0f;
        uv[0].y = 0.0f;
        uv[1].x = gImgSlot[slot].u;
        uv[1].y = gImgSlot[slot].v;
        break;
    case 3:
        DS_SetTexA(0x80, 0x40, 1);
        id = gImgSlot[slot].id;
        group = gImgSlot[slot].data;
        texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, id)];
        tex0 = TX_GetTex0(texture, group);
        clamp = TX_GetClamp(texture);
        miptbp1 = TX_GetMiptbp1(texture);
        DS_SetTexture(tex0, miptbp1, clamp);
        uv[0].x = 0.0f;
        uv[0].y = 0.0f;
        uv[1].x = gImgSlot[slot].u;
        uv[1].y = gImgSlot[slot].v;
        break;
    }
    DS_vAddChangingStates();
    DS_FlushStates();
    x0 += 0.5f;
    y0 += 0.5f;
    x1 += 0.5f;
    y1 += 0.5f;
    FE_SetCorners(corners, x0, y0, x1, y1);
    corners[0].z = corners[1].z = 1.0f - z;
    colors[1].x = colors[0].x = 0.5f;
    colors[1].y = colors[0].y = 0.5f;
    colors[1].z = colors[0].z = 0.5f;
    colors[1].w = colors[0].w = 0.5f * gImgOpacity;
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_SetScale(1.0f / 512.0f * gScrnX_ModScale, 1.0f / 448.5f * gScrnY_ModScale);
    vertices[0].x = corners[0].x;
    vertices[0].y = corners[0].y;
    vertices[0].z = corners[0].z;
    vertices[0].w = corners[0].w;
    vertices[1].x = corners[1].x;
    vertices[1].y = corners[0].y;
    vertices[1].z = 1.0f - z;
    vertices[1].w = 1.0f;
    vertices[2].x = corners[1].x;
    vertices[2].y = corners[1].y;
    vertices[2].z = corners[1].z;
    vertices[2].w = corners[1].w;
    vertices[3].x = corners[1].x;
    vertices[3].y = corners[1].y;
    vertices[3].z = corners[1].z;
    vertices[3].w = corners[1].w;
    vertices[4].x = corners[0].x;
    vertices[4].y = corners[1].y;
    vertices[4].z = 1.0f - z;
    vertices[4].w = 1.0f;
    vertices[5].x = corners[0].x;
    vertices[5].y = corners[0].y;
    vertices[5].z = corners[0].z;
    vertices[5].w = corners[0].w;
    vertexUVs[0].x = uv[0].x;
    vertexUVs[0].y = uv[0].y;
    vertexUVs[1].x = uv[1].x;
    vertexUVs[1].y = uv[0].y;
    vertexUVs[2].x = uv[1].x;
    vertexUVs[2].y = uv[1].y;
    vertexColors[0].x = vertexColors[0].y = vertexColors[0].z = 0.5f;
    vertexUVs[3].x = uv[1].x;
    vertexUVs[3].y = uv[1].y;
    vertexUVs[4].x = uv[0].x;
    vertexUVs[4].y = uv[1].y;
    vertexUVs[5].x = uv[0].x;
    vertexUVs[5].y = uv[0].y;
    vertexColors[1].x = vertexColors[1].y = vertexColors[1].z = 0.5f;
    vertexColors[2].x = vertexColors[2].y = vertexColors[2].z = 0.5f;
    vertexColors[3].x = vertexColors[3].y = vertexColors[3].z = 0.5f;
    vertexColors[4].x = vertexColors[4].y = vertexColors[4].z = 0.5f;
    vertexColors[5].x = vertexColors[5].y = vertexColors[5].z = 0.5f;
    vertexColors[0].w = 0.5f * gAlphaMod_TL * gImgOpacity;
    vertexColors[1].w = 0.5f * gAlphaMod_TR * gImgOpacity;
    vertexColors[2].w = 0.5f * gAlphaMod_BR * gImgOpacity;
    vertexColors[3].w = 0.5f * gAlphaMod_BR * gImgOpacity;
    vertexColors[4].w = 0.5f * gAlphaMod_BL * gImgOpacity;
    vertexColors[5].w = 0.5f * gAlphaMod_TL * gImgOpacity;
    PR_vAddPrimsToDisplayList(PRIM_TRIANGLES, vertices, vertexColors, vertexUVs, 6);
    PR_SetScale(1.0f, 1.0f);
}

void FE_DrawLine(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 width, s32 alpha)
{
    Vec4 corners[2];
    Vec4 colors[2];
    f32 opacity;

    if (width > 1) {
        if (x0 == x1) {
            x1 += width;
        } else if (y0 == y1) {
            y1 += width;
        }
    }
    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    if (alpha < 0) {
        DS_SetAlpha(ALPHA_BLEND);
    } else {
        DS_SetAlpha(ALPHA_ADD);
    }
    if (alpha) {
        DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
    } else {
        DS_SetPrimMode(PRMODE_IIP);
    }
    DS_SetTexA(0x40, 0x80, 0);
    DS_vAddChangingStates();
    DS_FlushStates();
    x0 += 0.5f;
    y0 += 0.5f;
    x1 += 0.5f;
    y1 += 0.5f;
    FE_SetCornersInt(corners, x0, y0, x1, y1);
    colors[1].x = colors[0].x = COLOR(r);
    colors[1].y = colors[0].y = COLOR(g);
    colors[1].z = colors[0].z = COLOR(b);
    if (alpha == 1) {
        opacity = 0.35f;
    } else if (alpha < 0) {
        opacity = -1.0f * (f32)alpha / 512.0f;
    } else {
        opacity = 1.0f;
    }
    colors[1].w = colors[0].w = opacity;
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_SetScale(1.0f / 512.0f * gScrnX_ModScale, 1.0f / 448.5f * gScrnY_ModScale);
    PR_vAddPrimsToDisplayList(width > 1 ? 6 : 1, corners, colors, NULL, 2);
    PR_SetScale(1.0f, 1.0f);
}

void FE_FrameRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 width, s32 alpha)
{
    FE_DrawLine(r, g, b, x0, y0, x1 + 1, y0, width, alpha);
    FE_DrawLine(r, g, b, x1 - (width - 1), y1, x1 - (width - 1), y0 - 1, width, alpha);
    FE_DrawLine(r, g, b, x0, y1 - (width - 1), x1, y1 - (width - 1), width, alpha);
    FE_DrawLine(r, g, b, x0, y1, x0, y0, width, alpha);
}

void FE_FillRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 alpha)
{
    Vec4 corners[2];
    Vec4 colors[2];
    f32 opacity;

    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    if (alpha < 0) {
        DS_SetAlpha(ALPHA_BLEND);
    } else {
        DS_SetAlpha(ALPHA_ADD);
    }
    if (alpha) {
        DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
    } else {
        DS_SetPrimMode(PRMODE_IIP);
    }
    DS_SetTexA(0x40, 0x80, 0);
    DS_vAddChangingStates();
    DS_FlushStates();
    x0 += 0.5f;
    y0 += 0.5f;
    x1 += 0.5f;
    y1 += 0.5f;
    FE_SetCornersInt(corners, x0, y0, x1, y1);
    colors[1].x = colors[0].x = COLOR(r);
    colors[1].y = colors[0].y = COLOR(g);
    colors[1].z = colors[0].z = COLOR(b);
    if (alpha == 1) {
        opacity = 0.35f;
    } else if (alpha < 0) {
        opacity = -1.0f * (f32)alpha / 512.0f;
    } else {
        opacity = 1.0f;
    }
    colors[1].w = colors[0].w = opacity;
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_SetScale(1.0f / 512.0f * gScrnX_ModScale, 1.0f / 448.5f * gScrnY_ModScale);
    PR_vAddPrimsToDisplayList(PRIM_SPRITES, corners, colors, NULL, 2);
    PR_SetScale(1.0f, 1.0f);
}

void FE_SetAlphaModifier(f32 tl, f32 tr, f32 br, f32 bl)
{
    gAlphaMod_TL = tl;
    gAlphaMod_TR = tr;
    gAlphaMod_BR = br;
    gAlphaMod_BL = bl;
}

s32 FE_DrawTime(s32 r, s32 g, s32 b, s32 x, s32 y, s32 time)
{
    char text[16];
    s32 seconds = time / 100;
    s32 hundredths = time - seconds * 100;
    s32 minutes = seconds / 60;

    seconds -= minutes * 60;
    sprintf(text, "%02ld:%02ld.%02ld", minutes, seconds, hundredths);
    if (r >= 0 && g >= 0 && b >= 0) {
        FE_DrawString(r, g, b, text, x, y, 0);
    }
    return FE_GetStringWidth(text);
}

s32 FE_RenderQuestion(s32 x, s32 y, const char *str, s8 *answer, s32 player)
{
    s32 middle, yes, r, x0, no;
    u8 change;
    s32 y0, g, b, y1, selected, result, blue, x1;

    result = -1;
    pFEndData->questionOpen = 0;
    if (!x) {
        x = 158;
    }
    if (!y) {
        y = 81;
    }
    x0 = x;
    x0 = (s16)x0;
    y0 = y + 16;
    y0 = (s16)y0;
    x1 = x + 204;
    x1 = (s16)x1;
    y1 = y + 126;
    y1 = (s16)y1;
    FE_FillRect(75, 75, 75, x0, y0, x1 + 1, y1, 0);
    FE_FillRect(0, 0, 0, x0, y1 - 23, x1 + 1, y1, 0);
    if (!answer) {
        FE_SelectFont(0);
    }
    FE_RenderHelp(player, pButtonHelp[answer ? 28 : 29], x0 + 6, y1 - 19, x0 + 5, x1 - 4, 0);
    FE_DrawLine(100, 100, 100, x0, y1 - 23, x1, y1 - 23, 1, 0);
    FE_DecorateFrame(150, 150, 150, x0, y0, x1, y1, 1);
    FE_SelectFont(0);
    FE_FindPulse(&r, &g, &b, 1);
    blue = b + 20;
    FE_DrawStringBox(224, 224, 10, str, x0 + 10, y0 + 4, x1 - 10, y1 - 21, 1);
    FE_SelectFont(1);
    if (answer) {
        middle = (x0 + x1) / 2;
        yes = middle - 30;
        no = middle + 30;
        if (*answer) {
            FE_FillRect(0, 0, 0, yes - 22, y1 - 52, yes + 22, y1 - 31, 0);
            FE_DecorateFrame(48, 48, 58, yes - 22, y1 - 52, yes + 22, y1 - 31, 0);
        } else {
            FE_FillRect(0, 0, 0, no - 22, y1 - 52, no + 22, y1 - 31, 0);
            FE_DecorateFrame(48, 48, 58, no - 22, y1 - 52, no + 22, y1 - 31, 0);
        }
        selected = *answer;
        FE_DrawString(selected ? r * 3 + 184 : 160, selected ? r * 3 + 184 : 160, selected ? blue : 160,
                      FE_FindTextRes(4005), yes - 2, y1 - 52, 1);
        selected = !*answer;
        FE_DrawString(selected ? r * 3 + 184 : 160, selected ? r * 3 + 184 : 160, selected ? blue : 160,
                      FE_FindTextRes(4006), no - 2, y1 - 52, 1);
    } else {
        middle = (x0 + x1) / 2;
        FE_FillRect(0, 0, 0, middle - 22, y1 - 52, middle + 22, y1 - 31, 0);
        FE_DecorateFrame(48, 48, 58, middle - 22, y1 - 52, middle + 22, y1 - 31, 0);
        FE_DrawString(192, 192, blue, FE_FindTextRes(4007), middle - 2, y1 - 52, 1);
    }
    if (FE_CheckInput(PAD_CROSS, player, 1)) {
        if (!answer || *answer) {
            UAudio_AddCockpitSound(72, -1);
            result = 1;
        } else {
cancel:
            UAudio_AddCockpitSound(92, -1);
            result = 0;
        }
    } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
        goto cancel;
    } else if (answer) {
        change = 0;
        if (FE_CheckInput(PAD_LEFT, player, 1) && !*answer) {
            change = 1;
        } else if (FE_CheckInput(PAD_RIGHT, player, 1) && *answer) {
            change = 1;
        }
        if (change) {
            *answer = !*answer;
            pFEndData->changed = 1;
        }
    }
    pFEndData->demoTimer = 0;
    pFEndData->idleTime = 0;
    pFEndData->questionOpen = result == -1 ? 1 : 0;
    return result;
}

void FE_RenderHelp(s32 pad, const char *str, s32 x, s32 y, s32 left, s32 right, s32 arg6)
{
    s32 type, i, n, width, scroll, space;
    const char *text;
    char c;

    if (pad != 1) {
        pad = 0;
    }
    type = Input_GetPadType(pad);
    if (!str || type <= 1 || pFEndData->padMissing || Input_GetPadType(0) <= 1) {
        return;
    }
    if (type == 10) {
        n = 0;
        pFEndData->text[0] = 0;
        width = strlen(str);
        for (i = 0; i < width; i++) {
            c = str[i];
            switch (c) {
            case '@':
                pFEndData->text[n++] = 'A';
                break;
            case '#':
                pFEndData->text[n++] = ' ';
                pFEndData->text[n++] = 'I';
                pFEndData->text[n++] = ' ';
                pFEndData->text[n++] = 'I';
                break;
            case '*':
                pFEndData->text[n++] = ' ';
                pFEndData->text[n++] = 'I';
                break;
            case '~':
                pFEndData->text[n++] = ' ';
                pFEndData->text[n++] = 'B';
                break;
            case 'L':
                pFEndData->text[n++] = 'L';
                if (str[i + 1] == '1') {
                    i++;
                }
                break;
            case 'R':
                pFEndData->text[n++] = 'R';
                if (str[i + 1] == '1') {
                    i++;
                    pFEndData->text[n++] = ' ';
                }
                break;
            default:
                pFEndData->text[n++] = c;
                break;
            }
            pFEndData->text[n] = 0;
        }
    } else {
        strcpy(pFEndData->text, str);
    }
    text = pFEndData->text;
    FE_SelectFont(0);
    width = FE_GetStringWidth(text);
    space = right - left;
    if (space && pFEndData->questionOpen) {
        return;
    }
    if (space < width && space > 0) {
        width = FloatToInt((f32)width + 4.0f * (f32)FE_GetStringWidth(" "));
        gDrawSpecialChars = 0;
        scroll = gSimuTick * 5 / 76 % width;
        FE_ClipDrawString(5, 5, 5, text, left - scroll + 1, y + 1, FloatToInt((f32)left), FloatToInt((f32)right));
        FE_ClipDrawString(5, 5, 5, text, width + (left - scroll) + 1, y + 1, FloatToInt((f32)left),
                          FloatToInt((f32)right));
        gDrawSpecialChars = 1;
        FE_ClipDrawString(224, 224, 10, text, left - scroll, y, FloatToInt((f32)left), FloatToInt((f32)right));
        FE_ClipDrawString(224, 224, 10, text, width + (left - scroll), y, FloatToInt((f32)left),
                          FloatToInt((f32)right));
    } else {
        FE_SetFontDropShadow(1.0f, 0.9f);
        FE_DrawString(224, 224, 10, text, x, y, 0);
        FE_SetFontDropShadow(0.0f, 0.0f);
    }
}

void FE_DecorateFrame(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 style)
{
    switch (style) {
    case 1:
        FE_RenderImage(11, x0 - 6, y0 - 5, x0, y0 + 1, 0.0f);
        FE_RenderImage(14, x1 - 35, y0 - 16, x1 + 10, y0 + 16, 0.0f);
        FE_RenderImage(13, x0 - 6, y1 - 13, x0 + 38, y1 + 19, 0.0f);
        FE_RenderImage(12, x1 - 2, y1 - 4, x1 + 10, y1 + 8, 0.0f);
        FE_RenderImage(15, x0, y0 - 5, x1 - 35, y0 + 1, 0.0f);
        FE_RenderImage(17, x0 + 38, y1 - 1, x1 - 2, y1 + 8, 0.0f);
        FE_RenderImage(16, x0 - 6, y0 + 1, x0, y1 - 13, 0.0f);
        FE_RenderImage(18, x1, y0 + 16, x1 + 10, y1 - 4, 0.0f);
        break;
    case 2:
        FE_RenderImage(19, x0 - 4, y0 - 4, x0 + 1, y0 + 1, 0.0f);
        FE_RenderImage(20, x1 + 2, y0 + 2, x1 - 14, y0 - 7, 0.0f);
        FE_RenderImage(20, x0 - 3, y1 - 3, x0 + 13, y1 + 6, 0.0f);
        FE_RenderImage(19, x1 + 3, y1 + 3, x1 - 2, y1 - 2, 0.0f);
        FE_RenderImage(22, x0, y0 - 4, x1 - 13, y0, 0.0f);
        FE_RenderImage(22, x0 + 12, y1 + 3, x1 - 1, y1 - 1, 0.0f);
        FE_RenderImage(21, x0 - 4, y0, x0, y1 - 2, 0.0f);
        FE_RenderImage(21, x1 + 3, y0 + 1, x1 - 1, y1 - 1, 0.0f);
        break;
    default:
        FE_RenderImage(22, x0, y0 - 4, x1 - 1, y0, 0.0f);
        FE_RenderImage(22, x0, y1 + 3, x1 - 1, y1 - 1, 0.0f);
        FE_RenderImage(21, x0 - 4, y0, x0, y1 - 1, 0.0f);
        FE_RenderImage(21, x1 + 3, y0, x1 - 1, y1 - 1, 0.0f);
        FE_RenderImage(19, x0 - 4, y0 - 4, x0 + 1, y0 + 1, 0.0f);
        FE_RenderImage(19, x1 + 3, y0 - 4, x1 - 2, y0 + 1, 0.0f);
        FE_RenderImage(19, x0 - 4, y1 + 3, x0 + 1, y1 - 2, 0.0f);
        FE_RenderImage(19, x1 + 3, y1 + 3, x1 - 2, y1 - 2, 0.0f);
        break;
    }
}

s32 FE_DrawString(s32 r, s32 g, s32 b, const char *str, s32 x, s32 y, s32 justify)
{
    Vec4 color;
    f32 d, w, h;
    f32 fx, fy, width, dy, py, dx, px;
    s32 i;

    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    color.x = COLOR(r);
    color.y = COLOR(g);
    color.z = COLOR(b);
    color.w = gFntOpacity;
    FE_SetTextColor(&color);
    switch (justify) {
    case 1:
        FO_vSetCurrentTextMode(FO_TEXT_CENTER);
        break;
    case 2:
        FO_vSetCurrentTextMode(FO_TEXT_RIGHT);
        break;
    default:
        FO_vSetCurrentTextMode(0);
        break;
    }
    if (gFntGlowOpacity > 0.0f) {
        color.x = COLOR(130);
        color.y = COLOR(90);
        color.z = COLOR(24);
        for (i = 2; i < 5; i++) {
            d = 1.5f * (f32)i;
            color.w = gFntOpacity * (0.024f * (f32)(6 - i) * gFntGlowOpacity);
            FE_SetTextColor(&color);
            FO_vAddStringToDisplayList(SCREEN_X((f32)x - d), SCREEN_Y((f32)y - d), str);
            FO_vAddStringToDisplayList(SCREEN_X((f32)x + d), SCREEN_Y((f32)y - d), str);
            FO_vAddStringToDisplayList(SCREEN_X((f32)x - d), SCREEN_Y((f32)y + d), str);
            FO_vAddStringToDisplayList(SCREEN_X((f32)x + d), SCREEN_Y((f32)y + d), str);
            FO_vAddStringToDisplayList(SCREEN_X((f32)x - d), 1.0f / 448.5f * (f32)y * gScrnY_ModScale, str);
            FO_vAddStringToDisplayList(SCREEN_X((f32)x + d), 1.0f / 448.5f * (f32)y * gScrnY_ModScale, str);
        }
    }
    if (gFntShadowDist > 0.0f) {
        color.x = 0.0f;
        color.y = 0.0f;
        color.z = 0.0f;
        color.w = gFntOpacity * gFntShadowOpacity;
        FE_SetTextColor(&color);
        if (gFntGlowOpacity > 0.0f) {
            FO_vAddStringToDisplayList(SCREEN_X((f32)x - gFntShadowDist / fabsf(gFntShadowDist)),
                                       SCREEN_Y((f32)y - gFntShadowDist / fabsf(gFntShadowDist)), str);
        }
        FO_vAddStringToDisplayList(SCREEN_X((f32)x + gFntShadowDist), SCREEN_Y((f32)y + gFntShadowDist), str);
    }
    color.x = COLOR(r);
    color.y = COLOR(g);
    color.z = COLOR(b);
    color.w = gFntOpacity;
    FE_SetTextColor(&color);
    FO_vAddStringToDisplayList(1.0f / 512.0f * (f32)x * gScrnX_ModScale, 1.0f / 448.5f * (f32)y * gScrnY_ModScale, str);
    if (!pFEndData || pFEndData->screen != FE_SCREEN_CAR_SELECT) {
        FO_vAddAllToMainDisplayList();
    }
    width = (f32)FloatToInt(512.0f * FO_fGetStringSize(str));
    if (gDrawSpecialChars) {
        fx = x;
        fy = y;
        if (justify == 1) {
            fx -= 0.5f * width;
        }
        for (i = 0; i < 10; i++) {
            if (FE_FindChar(str, 0, gFontImg[i].code, &d, NULL, &w, &h) != -1) {
                px = fx + 512.0f * (d + w);
                dx = gFontImg[i].dx;
                py = fy + 448.0f * h;
                dy = gFontImg[i].dy;
                FE_RenderImage(gFontImg[i].slot, px + dx, py + dy, dx + (px + (f32)gFontImg[i].drawW), dy + (py + (f32)gFontImg[i].drawH), 0.0f);
            }
        }
    }
    return (s32)width;
}

void FE_DrawInt32(s32 r, s32 g, s32 b, s32 value, s32 x, s32 y, s32 justify)
{
    char text[16];

    sprintf(text, "%i", value);
    FE_DrawString(r, g, b, text, x, y, justify);
}

void FE_DecorateString(s32 style, const char *str, s32 x, s32 y)
{
    s16 screen;
    s32 frameR;
    s32 frameB;
    u8 alpha;
    s32 fillR;
    s32 frameG;
    s32 fillB;
    s32 textB;
    s32 fillG;
    s32 width;
    s32 textG;
    s32 textR;

    screen = pFEndData->screen;
    pFEndData->screen = -1;
    FE_SelectFont(0);
    width = FE_GetStringWidth(str);
    if (width < 16) {
        width = 16;
    }
    if (style == 0) {
        fillR = frameR = 160;
        frameB = 170;
        frameG = 160;
        fillG = 160;
        fillB = 170;
        textR = textG = textB = 1;
        alpha = 1;
    } else if (style == 1) {
        fillR = fillG = fillB = 40;
        frameR = 160;
        frameG = 160;
        frameB = 170;
        textR = 30;
        textG = 25;
        textB = 21;
        alpha = 0;
    } else if (style == 2 || style == 3) {
        fillR = fillG = fillB = 30;
        frameB = 110;
        frameG = 110;
        frameR = 110;
        textG = textR = 29;
        textB = 0;
        alpha = 0;
    }
    FE_FillRect(fillR, fillG, fillB, x - width / 2 - 5, y - 3 - (style == 3 ? 5 : 0), x + width / 2 + 6,
                y + 17 + (style == 3 ? 5 : 0), alpha);
    FE_DecorateFrame(frameR, frameG, frameB, x - width / 2 - 6, y - 3 - (style == 3 ? 5 : 0), x + width / 2 + 6,
                     y + 17 + (style == 3 ? 5 : 0), 0);
    FE_DrawString(textR * 8, textG * 8, textB * 8, str, x, y, 1);
    pFEndData->screen = screen;
}

s32 FE_DrawStringBox(s32 r, s32 g, s32 b, const char *str, s32 x0, s32 y0, s32 x1, s32 y1, s32 justify)
{
    f32 black;
    s32 lines;
    f32 distance, x, y;

    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    switch (justify) {
    case 1:
        FO_vSetCurrentTextMode(FO_TEXT_CENTER);
        x = 0.5f;
        y = 0.0f;
        break;
    case 2:
        FO_vSetCurrentTextMode(FO_TEXT_RIGHT);
        x = 1.0f;
        y = 0.0f;
        break;
    default:
        FO_vSetCurrentTextMode(0);
        x = 0.0f;
        y = 0.0f;
        break;
    }
    FO_vEnableDisplayZone(1);
    FO_vSetCurrentDisplayZone(1.0f / 512.0f * (f32)x0 * gScrnX_ModScale, 1.0f / 448.5f * (f32)y0 * gScrnY_ModScale,
                              SCREEN_X((f32)(x1 - x0)), SCREEN_Y((f32)(y1 - y0)));
    lines = FO_iGetStringLines(str);
    if (lines == -1) {
        lines = 99999;
    }
    if ((x0 || y0) && gFntShadowDist > 0.0f) {
        black = 0.0f;
        FE_SetTextColorRGBA(black, black, black, gFntOpacity * gFntShadowOpacity);
        if (gFntGlowOpacity > 0.0f) {
            distance = gFntShadowDist;
            FO_vAddStringToDisplayList(x - 1.0f / (f32)(x1 - x0) * (gFntShadowDist / fabsf(distance)),
                                       y - 1.0f / (f32)(y1 - y0) * (distance / fabsf(distance)), str);
        }
        FO_vAddStringToDisplayList(x + gFntShadowDist * (1.0f / (f32)(x1 - x0)), y + gFntShadowDist * (1.0f / (f32)(y1 - y0)), str);
    }
    FE_SetTextColorRGBA(COLOR(r), COLOR(g), COLOR(b), gFntOpacity);
    if (x0 || y0) {
        FO_vAddStringToDisplayList(x, y, str);
    }
    FO_vEnableDisplayZone(0);
    if (x0 || y0) {
        FO_vAddAllToMainDisplayList();
    }
    return lines;
}

s32 FE_ClipDrawString(s32 r, s32 g, s32 b, const char *str, s32 x, s32 y, s32 left, s32 right)
{
    Vec4 color;
    f32 width, start, end, fade;
    FO_Packet *packet;

    width = 512.0f * FO_fGetStringSize(str);
    if (x > right) {
        return FloatToInt(width);
    }
    if ((f32)x + width < (f32)left) {
        return FloatToInt(width);
    }
    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetScissor(left, right, 0.0f, 224.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
    if (pFEndData->screen == FE_SCREEN_CAR_SELECT && pFEndData->savedNumPlayers == 2) {
        FE_DrawString(r, g, b, str, x, y, 0);
    } else {
        start = (f32)(left - x) / width;
        end = start + (f32)(right - left) / width;
        fade = 32.0f / width * (width / (f32)(right - left));
        FO_vSetCurrentEnvelopeUsage(5);
        packet = &FO_sgspCurrentFontMgr->current;
        packet->interval.start = start;
        packet->interval.end = end;
        FO_vUpdatePacketEnvelopeIntervalData(&packet->interval);
        color.x = COLOR(r);
        color.y = COLOR(g);
        color.z = COLOR(b);
        color.w = 0.0f;
        FO_vSetWidthEnvelopeSectionEntry(0, 0.0f, &color.x);
        color.w = 0.75f;
        FO_vSetWidthEnvelopeSectionEntry(1, fade, &color.x);
        color.w = 0.75f;
        FO_vSetWidthEnvelopeSectionEntry(2, 1.0f - fade, &color.x);
        color.w = 0.0f;
        FO_vSetWidthEnvelopeSectionEntry(3, 1.0f, &color.x);
        FE_DrawString(r, g, b, str, x, y, 0);
        FO_vSetCurrentEnvelopeUsage(0);
    }
    if (pFEndData->screen == FE_SCREEN_CAR_SELECT) {
        FO_vAddAllToMainDisplayList();
    }
    DS_SetScissor(0.0f, 512.0f, 0.0f, 224.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
    return FloatToInt(width);
}

void FE_FindPulse(s32 *r, s32 *g, s32 *b, s8 on)
{
    if (on == 1) {
        if (feCounter % 56 > 27) {
            *r = *g = *b = 27 - feCounter % 28;
        } else {
            *r = *g = *b = feCounter % 28;
        }
    } else if (on == 2) {
        if (feCounter / 2 % 42 > 20) {
            *r = 28 - feCounter / 2 % 21;
            *g = 20 - feCounter / 2 % 21;
            *b = 20 - feCounter / 2 % 21;
        } else {
            *r = feCounter / 2 % 21 + 8;
            *g = feCounter / 2 % 21;
            *b = feCounter / 2 % 21;
        }
    } else {
        *r = 21;
        *g = 21;
        *b = 0;
    }
}

void FE_SetChampName(char *name, CarSelection *racer)
{
    if (racer->player == -1) {
        name[0] = 0xDE;
        name[1] = racer->carType + 1;
        name[2] = 0;
    } else if (racer->player >= 0 && racer->player < 2) {
        strcpy(name, gFEData.names[racer->player].name);
    } else {
        strcpy(name, FE_FindTextRes(2603));
    }
}

char *FE_GetChampName(u8 *name)
{
    return name[0] == 0xDE ? pDriverID[name[1] - 1].name : (char *)name;
}

void FE_RoamGrid(s32 half, s32 player)
{
    s32 dx, dy, column, row;

    column = pFEndData->column[half];
    row = pFEndData->row[half];
    dy = 0;
    dx = 0;
    if (FE_CheckInput(PAD_UP, player, 1)) {
        dy = -1;
    } else if (FE_CheckInput(PAD_DOWN, player, 1)) {
        dy = 1;
    }
    if (FE_CheckInput(PAD_LEFT, player, 1)) {
        dx = -1;
    } else if (FE_CheckInput(PAD_RIGHT, player, 1)) {
        dx = 1;
    }
    if (dy) {
        row += dy;
        row = row < 0 ? row + 5 : row >= 5 ? row - 5
                                           : row;
    }
    if (dx) {
        if (row == 4) {
            dx *= 3;
        }
        column += dx;
        column = column < 0 ? column + 9 : column >= 9 ? column - 9
                                                       : column;
    }
    if (row == 4) {
        column = column / 3 * 3;
    }
    if (column != pFEndData->column[half] || row != pFEndData->row[half]) {
        pFEndData->column[half] = column;
        pFEndData->row[half] = row;
        if (dx) {
            UAudio_AddCockpitSound(71, -1);
#ifdef VERSION_RELEASE
        } else if (dy) {
#else
        }
        if (dy) {
#endif
            UAudio_AddCockpitSound(70, -1);
        }
    }
}

void FE_SelectFont(s32 font)
{
    FO_vSetCurrentFont(font);
    switch (font) {
    case 0:
    case 4:
        FO_vSetCurrentSpacingScaleFactor(1.1f);
        FO_vSetCurrentScaleFactor(1.0f, gScrnY_ModScale);
        break;
    default:
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        FO_vSetCurrentScaleFactor(1.0f, gScrnY_ModScale);
        break;
    }
}

void FE_SetFontOpacity(f32 opacity)
{
    gFntOpacity = opacity < 0.0f ? 0.0f : opacity > 1.0f ? 1.0f
                                                         : opacity;
}

void FE_SetFontDropShadow(f32 distance, f32 opacity)
{
    gFntShadowDist = CLAMP(distance, -128.0f, 128.0f);
    gFntShadowOpacity = CLAMP(opacity, 0.0f, 1.0f);
}

void FE_SetFontGlow(f32 glow)
{
    gFntGlowOpacity = glow < 0.0f ? 0.0f : glow > 3.0f ? 3.0f
                                                       : glow;
}

s32 FE_GetStringWidth(const char *string)
{
    return FloatToInt(512.0f * FO_fGetStringSize(string));
}

void FE_GetPassword(s32 id)
{
    s32 i;

    if (id == -2) {
        strcpy(pFEndData->currentPassword, FE_FindTextRes(2110));
    } else if (id == -1) {
        for (i = 1; i < 13; i++) {
            if (!FE_CUP_LOCK(i)) {
                break;
            }
        }
        if (FE_TRACK_LOCK(pCupLayout[13][0].group, pCupLayout[13][0].track - 1) == 1) {
            i++;
        }
        strcpy(pFEndData->currentPassword, FE_FindTextRes(i + 2119));
    } else {
        strcpy(pFEndData->currentPassword, FE_FindTextRes(id + 2140));
    }
}

u8 FE_VerifyPassword(char *password)
{
    s32 i;

    if (strcmp(password, FE_FindTextRes(2110)) == 0) {
        return 1;
    }
    for (i = 0; i <= 13; i++) {
        if (strcmp(password, FE_FindTextRes(i + 2120)) == 0) {
            return 1;
        }
    }
    for (i = 0; i < 36; i++) {
        if (strcmp(password, FE_FindTextRes(i + 2140)) == 0) {
            return 1;
        }
    }
    return 0;
}

void FE_SetPassword(char *password)
{
    s32 i;

    if (strcmp(password, FE_FindTextRes(2110)) == 0) {
        FE_UnlockFeatures();
        return;
    }
    for (i = 0; i <= 13; i++) {
        if (strcmp(password, FE_FindTextRes(i + 2120)) == 0) {
            FE_UnlockFeaturesForTopCup(i);
            return;
        }
    }
    for (i = 0; i < 36; i++) {
        if (strcmp(password, FE_FindTextRes(i + 2140)) == 0) {
            FE_CAR_LOCK(i, 0) = 1;
            if (FE_CAR_LOCK(0, 1) == 1) {
                FE_CAR_LOCK(i, 1) = 1;
            }
            if (FE_CAR_LOCK(0, 2) == 1) {
                FE_CAR_LOCK(i, 2) = 1;
            }
            return;
        }
    }
}

#ifdef VERSION_RELEASE
void FE_FadeMusic(s32 direction)
{
    if (direction == 1) {
        if (gFEData.volume[2]) {
            if (!pFEndData->musicFade) {
                pFEndData->musicFadeTime = 0;
                UAudio_SetMusicVolume(1);
            }
            if (!(u8)Stream_IsMusicActive()) {
                UAudio_SetMusicVolume(1);
                Stream_StartMusic(0);
            }
            pFEndData->musicFade = 1;
        }
    } else if (direction == -1) {
        if (gFEData.volume[2]) {
            if (!pFEndData->musicFade) {
                pFEndData->musicFadeTime = 120;
            }
            pFEndData->musicFade = -1;
        }
    }
}
#endif

s32 FE_FindPlayer(s32 player)
{
    s32 i;

    if (player < 0) {
        player = -1 - player;
        for (i = 0; i < 3; i++) {
            if (gCarSetup.cars[pFEndData->teams[i][0]].player == player ||
                gCarSetup.cars[pFEndData->teams[i][1]].player == player) {
                return i;
            }
        }
    } else {
        for (i = 0; i < gCarSetup.count; i++) {
            if (gCarSetup.cars[i].player == player) {
                return i;
            }
        }
    }
    return -1;
}

u8 FE_GetCarLock(s32 car, s32 player)
{
    return (gFEData.locks.b + car * 3)[player];
}

u8 FE_GetTrackLock(s32 group, s32 track)
{
    u8 locked = 0;

    if (gFEData.championship) {
        if (FE_CUP_LOCK(group) == 1) {
            locked = 1;
        }
    } else if (FE_TRACK_LOCK(group, track) == 1) {
        locked = 1;
    }
    return locked;
}

void FE_ConfigController(s32 player, s32 a, s32 layout)
{
    s32 *src, *dst;
    s32 i, type;

    if (!gFEData.state) {
        return;
    }
    if (player == -1) {
        for (i = 0; i < 2; i++) {
            switch (Input_GetPadType(i)) {
            case 2:
                type = 2;
                break;
            case 3:
                type = 0;
                break;
            case 4:
                type = 1;
                break;
            default:
                type = 0;
                break;
            }
            if (gFEData.controllerType[i] != type) {
                gFEData.controllerType[i] = type;
                if (gFEData.controllerConfig[i] >= 3) {
                    gFEData.controllerConfig[i] = 0;
                }
            }
        }
        return;
    }
    if (layout == -1) {
        src = pCtrlLayoutMap_Dual[gFEData.controllerConfig[player]];
    } else {
        src = pCtrlLayoutMap_Dual[layout];
    }
    dst = gUserKeysArray[player];
    for (i = 0; i < 13; i++) {
        dst[i] = src[i];
    }
    if (gInFrontEnd || !gGlobalsBuffer->replay) {
        Input_SetVibrationStatus(player, gFEData.vibration[player]);
    } else {
        Input_SetVibrationStatus(player, 0);
    }
}

void FE_RenderCarSlots(s32 player, s32 first, s32 last, s32 moving)
{
    s32 i, x, y, step;

    if (pFEndData->savedNumPlayers == 1) {
        step = 107;
        x = first * step + 130;
        y = 35;
    } else {
        step = 91;
        x = first * step + 174;
        y = (player ? -9 : 0) + 26;
    }
    if (moving) {
        x += pFEndData->carX[player];
    }
    for (i = first; i <= last; i++) {
        FE_RenderCarImage(pFEndData->carSlots[player][i].image, pFEndData->carSlots[player][i].car, x, y, 0, 1);
        x += step;
    }
}

void FE_GotoCar(s32 player, s32 car, s32 skin)
{
    s32 i;

    if (car == -1 && skin == -1) {
        if (pFEndData->carMode[player] == FE_CAR_OWN) {
            gFEData.playerCar[player] = pFEndData->car[player];
            gFEData.playerSkin[player] = pFEndData->carSkin[player];
        } else if (pFEndData->carMode[player] == FE_CAR_TEAMMATE) {
            gFEData.teammateCar[player] = pFEndData->car[player];
            gFEData.teammateSkin[player] = pFEndData->carSkin[player];
        } else if (pFEndData->carMode[0] > 0 && pFEndData->carMode[0] <= 7) {
            gFEData.rivalCar[pFEndData->carMode[0] - 1] = pFEndData->car[0];
            gFEData.rivalSkin[pFEndData->carMode[0] - 1] = pFEndData->carSkin[0];
        }
    } else if (!pFEndData->carSpeed[player]) {
        pFEndData->car[player] = car;
        pFEndData->carSkin[player] = skin;
        pFEndData->carSlots[player][0].car = pFEndData->car[player] == 0 ? 35 : pFEndData->car[player] - 1;
        pFEndData->carSlots[player][1].car = pFEndData->car[player];
        pFEndData->carSlots[player][2].car = pFEndData->car[player] == 35 ? 0 : pFEndData->car[player] + 1;
        pFEndData->carSlots[player][3].car = 0;
        for (i = 0; i < 4; i++) {
            pFEndData->carSlots[player][i].skin = pFEndData->carSkin[player];
            if (pFEndData->entering) {
                pFEndData->carSlots[player][i].image = player * 4 + i;
            }
            FE_SetupCarImage(pFEndData->carPictures[(u8)pFEndData->carSlots[player][i].car]
                                                   [(u8)pFEndData->carSlots[player][i].skin]
                                                       .id,
                             (u8)pFEndData->carSlots[player][i].image);
        }
        FE_LoadCarResource(player, pFEndData->car[player], pFEndData->carSkin[player]);
    }
}

void FE_PollCarLoading(s32 reset)
{
#ifndef VERSION_RELEASE
    u8 previous;
#endif
    s32 j, i, k;

#ifdef VERSION_RELEASE
    gFEPollingCars = 1;
#endif
    if (!reset) {
        if (pFEndData->leaving) {
            gDiscardComingCarData = 1;
        } else {
            gDiscardComingCarData = 0;
        }
        for (i = 0; i < 3; i++) {
            if (pFEndData->slots[i].state == 2 && !pFEndData->slots[i].loaded) {
                break;
            }
        }
#ifdef VERSION_RELEASE
        if (i == 3 && !gFECarLoading) {
            for (j = 0; j < 3; j++) {
                if (pFEndData->slots[j].state == 1 && !pFEndData->slots[j].loaded) {
                    for (i = 0; i < 3; i++) {
                        pFEndData->slots[i].wanted = 0;
                    }
                    gFECarLoading = 1;
                    gFEndVRAMLoc = j;
                    pFEndData->slots[j].state = 2;
                    if (!RB_LoadResource(pFEndData->carPictures[pFEndData->slots[j].car][pFEndData->slots[j].skin].file, 0)) {
                        pFEndData->slots[j].state = 1;
                        gFECarLoading = 0;
                    }
                    break;
                }
            }
        }
        if (pFEndData->leaving) {
            gFECarLoading = 0;
        }
#else
        if (i == 3) {
            for (j = 0; j < 3; j++) {
                if (pFEndData->slots[j].state > 0 && !pFEndData->slots[j].loaded) {
                    previous = gFEndVRAMLoc;
                    gFEndVRAMLoc = j;
                    if (RB_LoadResource(pFEndData->carPictures[pFEndData->slots[j].car][pFEndData->slots[j].skin].file, 0)) {
                        pFEndData->slots[j].state = 2;
                    } else {
                        gFEndVRAMLoc = previous;
                    }
                    break;
                }
            }
        }
#endif
        for (k = 0; k < 2; k++) {
            pFEndData->lockTime[k] -= (f32)(gSimuTickLastFrameDuration * 28) * (pFEndData->lockDir[k] > 0 ? 0.24f : -1.5f);
            pFEndData->lockTime[k] = CLAMP(pFEndData->lockTime[k], 0, FE_SLIDE_END);
            if (pFEndData->slideDir[k]) {
                if (pFEndData->slideDir[k] > 0 && pFEndData->slide[k] == FE_SLIDE_END) {
                } else if (pFEndData->slideDir[k] < 0 && pFEndData->slide[k] == 0) {
                    UAudio_AddCockpitSound(83, -1);
                }
                pFEndData->slide[k] -= (f32)(gSimuTickLastFrameDuration * 28) * (pFEndData->slideDir[k] > 0 ? 0.24f : -2.0f);
                if (pFEndData->slide[k] < 0) {
                    pFEndData->slide[k] = 0;
                    pFEndData->slideDir[k] = 0;
                } else if (pFEndData->slide[k] > FE_SLIDE_END) {
                    pFEndData->slide[k] = FE_SLIDE_END;
                    if (pFEndData->slideDir[k] == -2) {
                        pFEndData->slideDir[k] = 1;
                    } else {
                        pFEndData->slideDir[k] = 0;
                    }
                }
            }
        }
    } else {
        for (i = 0; i < 3; i++) {
            FE_PrepareCar(i, 1);
            pFEndData->slots[i].state = 0;
            pFEndData->slots[i].loaded = 0;
            pFEndData->slots[i].used[1] = 0;
            pFEndData->slots[i].used[0] = 0;
        }
        pFEndData->slots[i].loaded = 0;
        for (i = 0; i < 2; i++) {
            pFEndData->slide[i] = FE_SLIDE_END;
            pFEndData->slideDir[i] = 0;
            pFEndData->lockShown[i] = 1;
            pFEndData->lockDir[i] = 1;
            pFEndData->lockTime[i] = 0;
            pFEndData->vehicles[i] = 0;
        }
    }
#ifdef VERSION_RELEASE
    gFEPollingCars = 0;
#endif
}

void FE_LoadCarResource(s32 player, s32 car, s32 skin)
{
    s32 count;
    s32 i;
    s32 j;
    u32 idCar;
    s32 key;
    s32 unused[3];
    s32 id;

    if (FE_GetCarLock(pFEndData->car[player], pFEndData->carSkin[player]) == 0) {
        pFEndData->slideDir[player] = -1;
    }
#ifdef VERSION_RELEASE
    if (!gFECarLoading)
#endif
        for (i = 0; i < 3; i++) {
            if (!pFEndData->slots[i].state && pFEndData->slots[i].res) {
                id = pFEndData->slots[i].res->key2 - 10000;
                idCar = (u32)id / 3;
                key = id - idCar * 3;
                if (key + idCar * 3 == skin + pDriverID[car].id * 3) {
                    for (j = 0; j < 3; j++) {
                        if (j != i) {
                            if (pFEndData->slots[j].used[player] &&
                                (pFEndData->slots[j].loaded || pFEndData->slots[j].state)) {
                                pFEndData->slots[j].used[player] = 0;
                                if (!pFEndData->slots[j].used[0] && !pFEndData->slots[j].used[1]) {
                                    pFEndData->slots[j].loaded = 0;
                                    pFEndData->slots[j].state = 0;
                                }
                            }
                        }
                    }
#ifdef VERSION_RELEASE
                    pFEndData->slots[i].used[player] = 1;
                    pFEndData->slots[i].loaded = 1;
                    pFEndData->slots[i].state = 0;
                    pFEndData->slots[i].time = feCounter;
                    pFEndData->vehicles[player] = (s32)pFEndData->slots[i].vehicle;
                    FE_CarInit(player);
#else
                pFEndData->vehicles[player] = (s32)pFEndData->slots[i].vehicle;
                FE_CarInit(player);
                pFEndData->slots[i].used[player] = 1;
                pFEndData->slots[i].loaded = 1;
                pFEndData->slots[i].time = feCounter;
#endif
                    if (FE_GetCarLock(pFEndData->car[player], pFEndData->carSkin[player]) == 1) {
                        if (pFEndData->slideDir[player] == -1) {
                            pFEndData->slideDir[player] = -2;
                        } else {
                            pFEndData->slideDir[player] = 1;
                        }
                    }
                    return;
                }
            }
        }
    for (i = 0; i < 3; i++) {
        if (pFEndData->slots[i].state && !pFEndData->slots[i].loaded && pFEndData->slots[i].used[player]) {
            if (pFEndData->slots[i].car != car || pFEndData->slots[i].skin != skin) {
                pFEndData->slots[i].car = car;
                pFEndData->slots[i].skin = skin;
            }
            pFEndData->slots[i].state = 1;
            return;
        }
    }
    count = 0;
    for (i = 0; i < 3; i++) {
        if (!pFEndData->slots[i].state && !pFEndData->slots[i].loaded) {
            unused[count++] = i;
        }
    }
    if (count == 0) {
        pFEndData->waitingCar = car;
        pFEndData->waitingSkin = skin;
        pFEndData->waitingPlayer = player;
        pFEndData->loadWaiting = 1;
        pFEndData->slideDir[player] = -1;
        return;
    }
    j = 0;
    for (i = 1; i < count; i++) {
        if (pFEndData->slots[unused[i]].time < pFEndData->slots[unused[j]].time) {
            j = i;
        }
    }
    pFEndData->slots[unused[j]].used[0] = pFEndData->slots[unused[j]].used[1] = 0;
    pFEndData->slots[unused[j]].used[player] = 1;
    pFEndData->slots[unused[j]].car = car;
    pFEndData->slots[unused[j]].skin = skin;
    pFEndData->slots[unused[j]].state = 1;
    pFEndData->slideDir[player] = -1;
}

void FE_SetImageOpacity(f32 opacity)
{
    gImgOpacity = opacity < 0.0f ? 0.0f : opacity > 1.0f ? 1.0f
                                                         : opacity;
}

s32 FE_SetupCarImage(s32 picture, s32 slot)
{
    FE_ClearImageSlot(slot);
    if (pFEndData->cars[picture]) {
        gImgSlot[slot].data = PI_spDecodePictureAndLoadIntoVRAM(pFEndData->cars[picture]->data,
                                                                pFEndData->cars[picture]->size);
        gImgSlot[slot].type = 1;
        gImgSlot[slot].w = 115;
        gImgSlot[slot].h = 72;
        return 1;
    }
    return 0;
}

s32 FE_SetupTrackImage(s32 track, s32 slot)
{
    FE_ClearImageSlot(slot);
    if (pFEndData->tracks[track]) {
        gImgSlot[slot].data = PI_spDecodePictureAndLoadIntoVRAM(pFEndData->tracks[track]->data,
                                                                pFEndData->tracks[track]->size);
        gImgSlot[slot].type = 1;
        gImgSlot[slot].w = 115;
        gImgSlot[slot].h = 72;
        return 1;
    }
    return 0;
}

s32 FE_SetupCupImage(s32 cup, s32 slot)
{
    FE_ClearImageSlot(slot);
    if (pFEndData->cups[cup]) {
        gImgSlot[slot].data = PI_spDecodePictureAndLoadIntoVRAM(pFEndData->cups[cup]->data,
                                                                pFEndData->cups[cup]->size);
        gImgSlot[slot].type = 2;
        gImgSlot[slot].w = 128;
        gImgSlot[slot].h = 128;
        gImgSlot[slot].drawW = 128;
        gImgSlot[slot].drawH = 88;
        gImgSlot[slot].u = 1.0f;
        gImgSlot[slot].v = 0.6875f;
        return 1;
    }
    return 0;
}

s32 FE_SetupGenImage(s32 image, s32 slot, s32 w, s32 h, s32 drawW, s32 drawH)
{
    f32 u, v;

    FE_ClearImageSlot(slot);
    if (pFEndData->generals[image]) {
        gImgSlot[slot].data = PI_spDecodePictureAndLoadIntoVRAM(pFEndData->generals[image]->data,
                                                                pFEndData->generals[image]->size);
        gImgSlot[slot].type = 1;
        gImgSlot[slot].w = w;
        gImgSlot[slot].h = h;
        gImgSlot[slot].drawW = drawW;
        gImgSlot[slot].drawH = drawH;
        v = ((PI_Picture *)gImgSlot[slot].data)->maxV * ((f32)drawH / (f32)h);
        u = ((PI_Picture *)gImgSlot[slot].data)->maxU * ((f32)drawW / (f32)w);
        ((PI_Picture *)gImgSlot[slot].data)->maxU = u;
        ((PI_Picture *)gImgSlot[slot].data)->maxV = v;
        return 1;
    }
    return 0;
}

s32 FE_SetupTXFImage(s32 x, s32 y, s32 group, s32 slot, s32 w, s32 h, s32 drawW, s32 drawH)
{
    TextureID id;

    FE_ClearImageSlot(slot);
    if (group >= 2) {
        if (!pFEndData->txfGroups[group - 2]) {
            pFEndData->txfGroups[group - 2] =
                TX_spParseTextureGroupFromStream(pFEndData->txfData[group - 2], 0);
        }
        gImgSlot[slot].data = pFEndData->txfGroups[group - 2];
    } else {
        gImgSlot[slot].data = TG_spGetTextureGroup(group);
    }
    gImgSlot[slot].type = 3;
    gImgSlot[slot].w = w;
    gImgSlot[slot].h = h;
    gImgSlot[slot].drawW = drawW;
    gImgSlot[slot].drawH = drawH;
    gImgSlot[slot].u = (f32)drawW / (f32)w;
    gImgSlot[slot].v = (f32)drawH / (f32)h;
    id.pos.x = x >> 4;
    id.pos.y = y >> 4;
    gImgSlot[slot].id = id.id;
    return 0;
}

void FE_RenderCarImage(s8 image, s8 car, s32 x, s32 y, s32 arg4, s32 clip)
{
    s32 x0, w, left, right, y0, width;
    f32 fade0;
    s32 h, x1;
    f32 fade1;

    if (image < 0) {
        return;
    }
    fade0 = 1.0f;
    fade1 = 1.0f;
    if (pFEndData->savedNumPlayers == 1) {
        w = 103;
        h = 64;
        left = 130;
        right = 447;
    } else {
        w = 87;
        h = 54;
        left = 174;
        right = 443;
    }
    if (x + w > right && clip) {
        x0 = x;
        y0 = y;
        width = w - (x + w - right);
    } else if (x < left && clip) {
        width = w - (left - x);
        y0 = y;
        x0 = left;
    } else {
        x0 = x;
        y0 = y;
        width = w;
    }
    x1 = x0 + width;
    if (right - x1 <= w) {
        fade0 = (f32)(right - x0) / (f32)w;
        fade0 = CLAMP(fade0, 0.0f, 1.0f);
        fade1 = (f32)(right - (x + w)) / (f32)w;
        fade1 = CLAMP(fade1, 0.0f, 1.0f);
    } else if (x0 - left <= w) {
        fade0 = (f32)(x0 - left) / (f32)w;
        fade0 = CLAMP(fade0, 0.0f, 1.0f);
        fade1 = (f32)(x + w - left) / (f32)w;
        fade1 = CLAMP(fade1, 0.0f, 1.0f);
    }
    FE_SetAlphaModifier(fade0, fade1, fade1, fade0);
    FE_RenderImage(image, x0, y0, x1, y0 + h, 0.0f);
    FE_SetAlphaModifier(1.0f, 1.0f, 1.0f, 1.0f);
}

void FE_RenderTrackImage(s32 slot, s32 x, s32 y, s32 arg3, s32 tall)
{
    s32 left, right, x0, y0, w, h;
    f32 fade0;
    s32 x1;
    f32 fade1;

    left = 0;
    right = 320;
    if (slot < 0) {
        return;
    }
    fade0 = 1.0f;
    fade1 = 1.0f;
    if (pFEndData->screen == FE_SCREEN_TRACK_SELECT) {
        left = 78;
        right = 431;
    } else if (pFEndData->screen == FE_SCREEN_HALL_OF_CHAMPS) {
        left = 78;
        right = 431;
    }
    if (x + 115 > right) {
        w = x > right ? 0 : 115 - (x + 115 - right);
        h = (tall == 1 ? 8 : 0) + 72;
        y0 = y;
        x0 = x;
    } else if (x < left) {
        w = x + 115 < left ? 0 : 115 - (left - x);
        h = (tall == 1 ? 8 : 0) + 72;
        y0 = y;
        x0 = left;
    } else {
        w = 115;
        h = (tall == 1 ? 8 : 0) + 72;
        y0 = y;
        x0 = x;
    }
    x1 = x0 + w;
    if (right - x1 <= 115) {
        fade0 = (f32)(right - x0) / 115.0f;
        fade0 = CLAMP(fade0, 0.0f, 1.0f);
        fade1 = (f32)(right - (x + 115)) / 115.0f;
        fade1 = CLAMP(fade1, 0.0f, 1.0f);
    } else if (x0 - left <= 115) {
        fade0 = (f32)(x0 - left) / 115.0f;
        fade0 = CLAMP(fade0, 0.0f, 1.0f);
        fade1 = (f32)(x + 115 - left) / 115.0f;
        fade1 = CLAMP(fade1, 0.0f, 1.0f);
    }
    FE_SetAlphaModifier(fade0, fade1, fade1, fade0);
    FE_RenderImage(slot, x0, y0, x1, y0 + h, 0.0f);
    FE_SetAlphaModifier(1.0f, 1.0f, 1.0f, 1.0f);
}

#ifdef VERSION_RELEASE
s32 FE_AcceptCarTexture(void)
{
    if (pFEndData->screen == FE_SCREEN_CAR_SELECT || pFEndData->screen == FE_SCREEN_CHAMP_AWARDS || pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        if (pFEndData->slots[gFEndVRAMLoc].state == 2 && !pFEndData->slots[gFEndVRAMLoc].loaded) {
            if (TG_spGetTextureGroup(gFEndVRAMLoc + 2)) {
                TG_vFreeTextureGroupID(gFEndVRAMLoc + 2);
            }
            TG_vSetTextureGroupIDOffset(CAR_TEXTURE_GROUP, gFEndVRAMLoc);
            return gFEndVRAMLoc;
        }
    }
    return -1;
}
#else
u8 FE_AcceptCarTexture(void)
{
    u8 accepted = 0;
    s32 i;

    if (pFEndData->screen == FE_SCREEN_CAR_SELECT || pFEndData->screen == FE_SCREEN_CHAMP_AWARDS || pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        for (i = 0; i < 3; i++) {
            if (pFEndData->slots[i].state == 2 && !pFEndData->slots[i].loaded && !accepted) {
                if (TG_spGetTextureGroup(i + 2)) {
                    TG_vFreeTextureGroupID(i + 2);
                }
                pFEndData->slots[i].wanted = 1;
                accepted = 1;
            } else {
                pFEndData->slots[i].wanted = 0;
            }
        }
    }
    return accepted;
}
#endif

#ifdef VERSION_RELEASE
s32 FE_AcceptCarObject(void)
{
    s32 i;

    for (i = 0; i < 3; i++) {
        pFEndData->slots[i].wanted = 0;
    }
    if (pFEndData->screen == FE_SCREEN_CAR_SELECT || pFEndData->screen == FE_SCREEN_CHAMP_AWARDS || pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        if (pFEndData->slots[gFEndVRAMLoc].state == 2 && !pFEndData->slots[gFEndVRAMLoc].loaded) {
            pFEndData->slots[gFEndVRAMLoc].wanted = 1;
            return gFEndVRAMLoc;
        }
    }
    gFECarLoading = 0;
    return -1;
}
#else
s32 FE_AcceptCarObject(void)
{
    s32 i;

    if (pFEndData->screen == FE_SCREEN_CAR_SELECT || pFEndData->screen == FE_SCREEN_CHAMP_AWARDS || pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        for (i = 0; i < 3; i++) {
            if (pFEndData->slots[i].wanted) {
                return 1;
            }
        }
    }
    return 0;
}
#endif

#ifdef VERSION_RELEASE
void FE_DownloadCarObject(Resource *res, u32 key)
{
    s32 slot, i, j;
    u8 done = 0;

    if (!res || key < 10000) {
        return;
    }
    while (gFEPollingCars) {
    }
    gFEDownloadingCar = 1;
    if (pFEndData->screen == FE_SCREEN_CAR_SELECT || pFEndData->screen == FE_SCREEN_CHAMP_AWARDS || pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        slot = gFEndVRAMLoc;
        if (pFEndData->slots[slot].state == 2) {
            if (pFEndData->slots[slot].wanted) {
                FE_PrepareCar(slot, 2);
                pFEndData->slots[slot].res = res;
                FE_PrepareCar(slot, 0);
                for (i = 0; i < gFEData.numPlayers; i++) {
                    if (pFEndData->slots[slot].used[i]) {
                        pFEndData->vehicles[i] = (s32)pFEndData->slots[slot].vehicle;
                        FE_CarInit(i);
                        for (j = 0; j < 3; j++) {
                            if (j != slot) {
                                if (pFEndData->slots[j].used[i] &&
                                    (pFEndData->slots[j].loaded || pFEndData->slots[j].state)) {
                                    pFEndData->slots[j].used[i] = 0;
                                    if (!pFEndData->slots[j].used[0] && !pFEndData->slots[j].used[1]) {
                                        pFEndData->slots[j].loaded = 0;
                                        pFEndData->slots[j].state = 0;
                                    }
                                }
                            }
                        }
                        if (FE_GetCarLock(pFEndData->car[i], pFEndData->carSkin[i]) == 1) {
                            if (pFEndData->slideDir[i] == -1) {
                                pFEndData->slideDir[i] = -2;
                            } else {
                                pFEndData->slideDir[i] = 1;
                            }
                        }
                    }
                }
                pFEndData->slots[slot].loaded = 1;
                pFEndData->slots[slot].state = 0;
                pFEndData->slots[slot].time = feCounter;
                done = 1;
            } else {
                pFEndData->slots[slot].state = 0;
            }
        }
    }
    if (!done) {
        res->destroy(res);
        Circular_MemFreeFunc(res);
    }
    gFEDownloadingCar = 0;
    if (pFEndData->loadWaiting) {
        pFEndData->loadWaiting = 0;
        FE_LoadCarResource(pFEndData->waitingPlayer, pFEndData->waitingCar, pFEndData->waitingSkin);
    }
    gFECarLoading = 0;
}
#else
void FE_DownloadCarObject(Resource *res, u32 key)
{
    s32 slot, i, j;

    if (!res || key < 10000) {
        return;
    }
    slot = 0;
    if (pFEndData->screen == FE_SCREEN_CAR_SELECT || pFEndData->screen == FE_SCREEN_CHAMP_AWARDS || pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        for (slot = 0; slot < 3; slot++) {
            if (pFEndData->slots[slot].state == 2) {
                if (pFEndData->slots[slot].wanted) {
                    FE_PrepareCar(slot, 2);
                    pFEndData->slots[slot].res = res;
                    FE_PrepareCar(slot, 0);
                    for (i = 0; i < gFEData.numPlayers; i++) {
                        if (pFEndData->slots[slot].used[i]) {
                            pFEndData->vehicles[i] = (s32)pFEndData->slots[slot].vehicle;
                            FE_CarInit(i);
                            for (j = 0; j < 3; j++) {
                                if (j != slot) {
                                    if (pFEndData->slots[j].used[i] &&
                                        (pFEndData->slots[j].loaded || pFEndData->slots[j].state)) {
                                        pFEndData->slots[j].used[i] = 0;
                                        if (!pFEndData->slots[j].used[0] && !pFEndData->slots[j].used[1]) {
                                            pFEndData->slots[j].loaded = 0;
                                            pFEndData->slots[j].state = 0;
                                        }
                                    }
                                }
                            }
                            if (FE_GetCarLock(pFEndData->car[i], pFEndData->carSkin[i]) == 1) {
                                if (pFEndData->slideDir[i] == -1) {
                                    pFEndData->slideDir[i] = -2;
                                } else {
                                    pFEndData->slideDir[i] = 1;
                                }
                            }
                        }
                    }
                    pFEndData->slots[slot].loaded = 1;
                    pFEndData->slots[slot].state = 0;
                    pFEndData->slots[slot].time = feCounter;
                    break;
                } else {
                    pFEndData->slots[slot].state = 0;
                }
            }
        }
    } else {
        slot = 3;
    }
    if (pFEndData->loadWaiting) {
        pFEndData->loadWaiting = 0;
        FE_LoadCarResource(pFEndData->waitingPlayer, pFEndData->waitingCar, pFEndData->waitingSkin);
    }
    if (slot == 3) {
        Circular_MemFreeFunc(res);
    }
}
#endif

void FE_DownloadBackgroundImage(Resource *res)
{
    pFEndData->backgrounds[pFEndData->numBackgrounds++] = res;
}

void FE_DownloadMotionMask(Resource *res)
{
    pFEndData->motionMasks[res->key2] = res->data;
}

void FE_DownloadLocaleImage(Resource *res)
{
    pFEndData->locales[pFEndData->numLocales++] = res;
}

void FE_DownloadTrackImage(Resource *res)
{
    pFEndData->tracks[pFEndData->numTracks++] = res;
}

void FE_DownloadCupImage(Resource *res)
{
    pFEndData->cups[pFEndData->numCups++] = res;
}

void FE_DownloadGeneralImage(Resource *res)
{
    pFEndData->generals[pFEndData->numGenerals++] = res;
}

void FE_DownloadCarImage(Resource *res)
{
    pFEndData->cars[pFEndData->numCars++] = res;
}

void FE_DownloadMemCardIcons(Resource *res)
{
    pFEndData->memCardIcons = res->data;
}

void FE_DownloadTxfData(Resource *res)
{
    void *data = res->data;

    res = (Resource *)(res->key2 - 2);
    pFEndData->txfData[(s32)res] = data;
    pFEndData->txfGroups[(s32)res] = NULL;
}

void FE_DownloadRLEData(Resource *res)
{
    FE_RLEData *rle;

    Resources_Add(res);
    rle = res->data;
    pFEndData->rleData = rle;
    rle->unk_04 = (u8 *)rle + rle->count * (1 << rle->shift) * 2 + 0xC;
    rle->unk_08 = rle->unk_04 + rle->count * 4;
}

void FE_DownloadTexRData(Resource *res)
{
    s32 i, n;

    pFEndData->texRData = res->data;
    pFEndData->texRSize = res->size;
    i = 0;
    n = 0;
    while (i < pFEndData->texRSize) {
        while (pFEndData->texRData[i++]) {
        }
        n++;
    }
    pFEndData->texRCount = n;
    pFEndData->texR = NULL;
    pFEndData->texR = Circular_MemAllocFunc(n * sizeof(FE_TexR), 2, 16);
    i = 0;
    n = 0;
    while (i < pFEndData->texRSize) {
        s32 id = 0;

        while (pFEndData->texRData[i] != ' ') {
            id = id * 10 + ((u8)pFEndData->texRData[i] - '0');
            i++;
            if (i >= pFEndData->texRSize) {
                break;
            }
        }
        pFEndData->texR[n].id = id;
        pFEndData->texR[n].text = &pFEndData->texRData[i + 1];
        while (pFEndData->texRData[i++]) {
        }
        n++;
    }
}

void FE_DownloadIconData(Resource *res)
{
    pFEndData->iconData[res->key2] = res->data;
    pFEndData->iconSize[res->key2] = res->size;
}

#ifdef VERSION_RELEASE
char *FE_FindTextRes(s32 id)
{
    s32 i;
    s32 step;
    s32 count;

    count = pFEndData->texRCount;
    if (id < 0) {
        id = 0;
    }
    i = step = count / 2;
    do {
        if (pFEndData->texR[i].id == id) {
            return pFEndData->texR[i].text;
        }
        step = step / 2;
        if (step <= 0) {
            step = 1;
        }
        if (id < pFEndData->texR[i].id) {
            i -= step;
        } else {
            i += step;
        }
    } while (i < count);
    return NULL;
}
#else
char *FE_FindTextRes(s32 id)
{
    s32 i, count;

    count = pFEndData->texRCount;
    for (i = 0; i < count; i++) {
        if (pFEndData->texR[i].id == id) {
            return pFEndData->texR[i].text;
        }
    }
    return NULL;
}
#endif

#ifdef VERSION_RELEASE
s32 PV_boVideoSequenceCallback(s32 frame, s32 *released)
{
    s32 buttons1, buttons2;
    u8 released1, released2;

    if (released) {
        released1 = *released & 1;
        released2 = *released & 2;
    } else {
        released2 = released1 = 1;
    }
    Input_Update();
    buttons1 = Input_ReadControlPad(0);
    buttons2 = Input_ReadControlPad(1);
    if (!released1) {
        if (!(buttons1 & PAD_START) && !(buttons1 & PAD_CROSS)) {
            *released |= 1;
        }
        buttons1 = 0;
    }
    if (!released2) {
        if (!(buttons2 & PAD_START) && !(buttons2 & PAD_CROSS)) {
            *released |= 2;
        }
        buttons2 = 0;
    }
    if (buttons1 & PAD_START || buttons1 & PAD_CROSS || buttons2 & PAD_START || buttons2 & PAD_CROSS) {
        return 1;
    }
    return 0;
}
#else
s32 PV_boVideoSequenceCallback(void)
{
    s32 buttons1, buttons2;

    Input_Update();
    buttons1 = Input_ReadControlPad(0);
    buttons2 = Input_ReadControlPad(1);
    if (buttons1 & PAD_START || buttons1 & PAD_CROSS || buttons2 & PAD_START || buttons2 & PAD_CROSS) {
        return 1;
    }
    return 0;
}
#endif

GLOBAL(u8 gDiscardComingCarData);
GLOBAL(u8 gDrawSpecialChars);
GLOBAL(FE_FontImage gFontImg[10]);
GLOBAL(f32 gImgOpacity);
GLOBAL(f32 gFntOpacity);
GLOBAL(PI_Picture *gCurBackgroundPic);
GLOBAL(f32 gFntShadowDist);
GLOBAL(f32 gFntShadowOpacity);
GLOBAL(f32 gFntGlowOpacity);
GLOBAL(u8 gFEndVRAMLoc);
GLOBAL(Vec4 gGrid_xpUVs[16][16][6]);
GLOBAL(Vec4 gGrid_xpColors[16][16][6]);
GLOBAL(Vec4 gGrid_xpVertices[16][16][6]);
GLOBAL(FE_GridPoint gBackGrid[17][17]);
