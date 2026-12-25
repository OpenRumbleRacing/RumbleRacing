/*
 * This file makes the motion blur of the picture. It draws the previous frame on top of the
 * current frame with a given weight. It can move the previous frame a small random distance
 * to shake the picture. The file also sets and clears the alpha channel of the frame buffer,
 * which controls the parts of the picture that get the blur.
 */

#include "types.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "dsregs.h"
#include "lllist.h"
#include "llprims.h"
#include "umisc.h"
#include "ucamera.h"
#include "uviewprt.h"

extern s32 gFrameIndex;

#define BL_FRAME_BASE(buffer) ((buffer) ? 0x700 : 0)

static inline void DS_SetFrame(s32 base, s32 width, u64 format, u64 mask)
{
    DS_Context *context;
    DS_DisplayState *ds;
    s64 frame;
    s64 fbp;
    s64 fbw;

    fbp = base >> 5;
    fbw = width;
    ds = DS_gspCurrentDisplayState;
    frame = fbp | fbw << 16;
    context = ds->contexts;
    context->frame = frame | (format << 24 | mask << 32);
    context->changed |= DS_CTX_FRAME;
    context++;
    context->frame = frame | (format << 24 | mask << 32);
    context->changed |= DS_CTX_FRAME;
}

static inline void DS_SetFrameNoAlpha(s32 base)
{
    DS_DisplayState *ds = DS_gspCurrentDisplayState;
    s64 frame = (s64)(base >> 5) | ((s64)8 << 16 | (s64)1 << 24 | (s64)0xFF000000 << 32);

    ds->contexts[0].frame = frame;
    ds->contexts[0].changed |= DS_CTX_FRAME;
    ds->contexts[1].frame = frame;
    ds->contexts[1].changed |= DS_CTX_FRAME;
}

static inline void DS_SetFbaBoth(u64 fba)
{
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].fba = fba;
    ds->contexts[0].changed |= DS_CTX_FBA;
    ds->contexts[1].fba = fba;
    ds->contexts[1].changed |= DS_CTX_FBA;
}

static inline void DS_SetFirstTex1(s32 mxl, s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | ((s64)l << 19 | (s64)mxl << 2) | 0x60;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline s32 HeightBit(s32 x)
{
#ifdef __MWERKS__
    register s32 n;

    asm {
        .set noreorder
        plzcw n, x
        .set reorder
    }
    n = 30 - n;
    return n;
#else
    return HighestBit(x);
#endif
}

static inline s32 HeightLog2(s32 x)
{
    s32 n = HeightBit(x);

    if (x == 1 << n) {
        return n;
    }
    return n + 1;
}

static inline void DS_SetTextureFromVRAM(s32 base, s32 width, s32 w, s32 h)
{
    DS_Context *context;
    s64 *tex0;
    s32 tw;
    s32 th;
    s32 tbw;

    tbw = width;
    tw = Log2(w);
    th = HeightLog2(h);
    context = DS_gspCurrentDisplayState->contexts;
    tex0 = &context->tex0;
    *tex0 = (s64)base | (s64)tbw << 14 | (s64)tw << 26 | (s64)th << 30 | 0x2000000400000000;
    context->textureRegs = DS_TEXTURE_TEX0;
    context->changed |= DS_CTX_TEXTURE;
    context++;
    tex0 = &context->tex0;
    *tex0 = (s64)base | (s64)tbw << 14 | (s64)tw << 26 | (s64)th << 30 | 0x2000000400000000;
    context->textureRegs = DS_TEXTURE_TEX0;
    context->changed |= DS_CTX_TEXTURE;
}

void BL_vClearFrameBufferAlphaChannel(void)
{
    PR_Corners corners;
    Vec4 color;

    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    /*
     * BUG (release and prototype): This function must clear the alpha channel, but the 24-bit format does not write
     * alpha. The mask also stops the colors, thus the function clears nothing. Pixels of a light trail from two
     * frames before keep their alpha bit. The game does not draw a detailed shadow on these pixels.
     */
    DS_SetFrame(BL_FRAME_BASE(gFrameIndex & 1), 8, PSMCT24, 0x00FFFFFF);
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetPrimMode(PRMODE_ABE);
    DS_SetAlpha(ALPHA_ABCD(2, 2, 2, 2));
    PR_SetCorners(&corners, 0.0f, 0.0f, 1.0f, 1.0f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 0.0f;
    PR_SetColor(&color);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, NULL, 2);
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_SetFrame(BL_FRAME_BASE(gFrameIndex & 1), 8, PSMCT24, 0xFF000000);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void BL_vRemoveCameraZoneFromBluring(s32 buffer, Camera *camera)
{
    PR_Corners corners;
    Vec4 color;
    f32 x0, y0, x1, y1;

    x0 = (1.0f / 512.0f) * camera->viewX;
    y0 = (1.0f / 448.0f) * camera->viewY;
    x1 = (1.0f / 512.0f) * (camera->viewX + camera->viewW);
    y1 = (1.0f / 448.0f) * (camera->viewY + camera->viewH);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetFrame(BL_FRAME_BASE(buffer), 8, PSMCT32, 0x00FFFFFF);
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetPrimMode(PRMODE_ABE);
    DS_SetAlpha(ALPHA_ABCD(2, 2, 0, 2));
    PR_SetCorners(&corners, x0, y0, x1, y1);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 0.0f;
    PR_SetColor(&color);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, NULL, 2);
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_SetFrame(BL_FRAME_BASE(buffer), 8, PSMCT32, 0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void BL_vSetupFrameBufferBluring(s32 buffer, s32 viewport)
{
    PR_Corners corners;
    Vec4 color;
    Camera *camera;
    f32 x0, y0, x1, y1;

    if (viewport) {
        camera = VM_GetCurrentCamera();
        x0 = (1.0f / 512.0f) * camera->viewX;
        y0 = (1.0f / 448.0f) * camera->viewY;
        x1 = (1.0f / 512.0f) * (camera->viewX + camera->viewW);
        y1 = (1.0f / 448.0f) * (camera->viewY + camera->viewH);
        DL_vSetCurrentDisplayList(1);
    } else {
        x0 = 0.0f;
        y0 = 0.0f;
        x1 = 1.0f;
        y1 = 1.0f;
        DL_vSetCurrentDisplayListOffset(0);
        DL_vSetCurrentDisplayList(1);
    }
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetFrame(BL_FRAME_BASE(buffer), 8, PSMCT32, 0x00FFFFFF);
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetPrimMode(PRMODE_ABE);
    DS_SetAlpha(ALPHA_ABCD(2, 2, 2, 2));
    PR_SetCorners(&corners, x0, y0, x1, y1);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 0.0f;
    PR_SetColor(&color);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, NULL, 2);
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_SetFba(1);
    DS_SetFrame(BL_FRAME_BASE(buffer), 8, PSMCT32, 0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void BL_vRestoreFrameBufferBluring(s32 buffer, s32 viewport)
{
    if (viewport) {
        DL_vSetCurrentDisplayList(1);
    } else {
        DL_vSetCurrentDisplayListOffset(0);
        DL_vSetCurrentDisplayList(1);
    }
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetFrameNoAlpha(BL_FRAME_BASE(buffer));
    DS_SetFbaBoth(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void BL_vAddBluringSpriteToViewport(s32 buffer, s32 viewport, f32 alpha, f32 shake)
{
    PR_Corners corners;
    PR_Corners texCoords;
    Vec4 color;
    f32 x0, y0, x1, y1;
    f32 dx, dy;
    Camera *camera;

    if (viewport) {
        camera = VM_GetCurrentCamera();
        x0 = (1.0f / 512.0f) * camera->viewX;
        y0 = (1.0f / 448.0f) * camera->viewY;
        x1 = (1.0f / 512.0f) * (camera->viewX + camera->viewW);
        y1 = (1.0f / 448.0f) * (camera->viewY + camera->viewH);
        DL_vSetCurrentDisplayList(1);
    } else {
        x0 = 0.0f;
        y0 = 0.0f;
        x1 = 1.0f;
        y1 = 1.0f;
        DL_vSetCurrentDisplayListOffset(0);
        DL_vSetCurrentDisplayList(1);
    }
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetZMask(1);
    DS_SetPrimMode(PRMODE_ABE | PRMODE_TME);
    DS_SetAlphaFix(alpha);
    DS_SetTest(TEST_ALPHA(ATST_LESS, 0x80, AFAIL_KEEP) | TEST_DATE | TEST_Z(ZTST_ALWAYS));
    DS_SetClamp(5);
    DS_SetFirstTex1(3, camera->mipL, camera->mipK);
    DS_SetTextureFromVRAM(buffer ? 0 : 0x700, 8, 512, 256);
    DS_SetFrame(BL_FRAME_BASE(buffer), 8, PSMCT32, 0xFF000000);
    PR_SetCorners(&corners, x0, y0, x1, y1);
    texCoords.v[0].x = corners.v[0].x;
    texCoords.v[0].y = corners.v[0].y;
    texCoords.v[1].x = corners.v[1].x;
    texCoords.v[1].y = corners.v[1].y;
    texCoords.v[0].y *= 0.875f;
    texCoords.v[1].y *= 0.875f;
    dx = shake * (Misc_Rand2Float() - 0.5f);
    dy = shake * (Misc_Rand2Float() - 0.5f);
    corners.v[0].x += dx;
    corners.v[0].y += dy;
    corners.v[1].x += dx;
    corners.v[1].y += dy;
    PR_vSetCurrentViewport(0, 0, 512, 448);
    color.x = 0.5f;
    color.y = 0.5f;
    color.z = 0.5f;
    color.w = 1.0f;
    PR_SetColor(&color);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, texCoords.v, 2);
    DS_SetFrame(BL_FRAME_BASE(buffer), 8, PSMCT24, 0xFF000000);
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
}
