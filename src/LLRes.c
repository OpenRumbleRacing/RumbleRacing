/*
 * This file clears the screen and changes the display mode. It can clear the frame buffer
 * immediately, or make the picture black in 30 steps. The front end uses this file to change
 * to a mode with a full-height frame buffer. The file can also set the display back to the
 * mode with two half-height buffers.
 */

#include "types.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "dsregs.h"
#include "lllist.h"
#include "llprims.h"
#include "sce.h"
#include "lldisp.h"
#include "llinput.h"

typedef struct {
    u64 regs[5];
} GsDispEnv;

extern s16 gOdev;

void sceGsSetDefDispEnv(GsDispEnv *env, s16 psm, s16 w, s16 h, s16 dx, s16 dy);
void sceGsPutDispEnv(GsDispEnv *env);

static inline void DS_SetFrame(s32 base, s32 width, u64 format)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->frame = (s64)base | (s64)width << 16 | format;
    context->changed |= DS_CTX_FRAME;
    context++;
    context->frame = (s64)base | (s64)width << 16 | format;
    context->changed |= DS_CTX_FRAME;
}

static inline void DS_SetXYOffset(u32 ofx, u32 ofy)
{
    DS_Context *context;
    u32 x = ofx;
    u32 y = ofy;

    context = DS_gspCurrentDisplayState->contexts;
    context->xyoffset = (s64)x | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
    context++;
    context->xyoffset = (s64)x | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
}

STATIC void RE_vInitDisplayForFieldMode(void);
STATIC void RE_vInitDisplayStatesForFieldMode(void);
STATIC void RE_vRestoreDisplayStatesAfterFieldMode(void);

STATIC void RE_vInitDisplayForFieldMode(void)
{
    GsDispEnv env;

    Displ_WaitVBL();
    sceGsResetGraph(0, 1, 2, 0);
    sceGsSetDefDispEnv(&env, PSMCT24, 512, 448, 0, 0);
    sceGsPutDispEnv(&env);
}

STATIC void RE_vRestoreDisplayAfterFieldMode(void)
{
    Displ_WaitVBL();
    sceGsResetGraph(0, 1, 2, 1);
    Displ_WaitVBL();
}

STATIC void RE_vRestoreDisplayStatesAfterFieldMode(void)
{
    DL_vWaitForEndOfDrawing();
    DS_vClearCurrentBuffer();
    DL_vClearCurrentBuffer();
    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetZMaskBoth(0);
    DS_SetTestBoth(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_SetXYOffsetBoth(0x7000, 0x7900);
    PR_vSetCurrentFrameBuffer(512, 224, 1.0f, 0.5f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vDisplayAllDisplayLists();
    DL_vWaitForEndOfDrawing();
}

STATIC void RE_vInitDisplayStatesForFieldMode(void)
{
    DL_vWaitForEndOfDrawing();
    DS_vClearCurrentBuffer();
    DL_vClearCurrentBuffer();
    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    {
        s32 base;
        s32 width;

        DS_SetFrame(base = 0, width = 8, 0xFF00000001000000);
    }
    DS_SetPrimMode(PRMODE_TME);
    DS_SetMipBias(-4.0f);
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetXYOffset(0x7000, 0x7200);
    DS_SetScissor(0.0f, 511.0f, 0.0f, 447.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vDisplayAllDisplayLists();
    DL_vWaitForEndOfDrawing();
    PR_vSetCurrentFrameBuffer(512, 448, 1.0f, 1.0f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    PR_gspCurrentPrimitiveMgr->color.x = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.y = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.z = 0.5f;
    PR_gspCurrentPrimitiveMgr->color.w = 1.0f;
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
}

void RE_vClearCurrentFrameBuffer(s32 swap, s32 slow)
{
    Vec4 v[2];
    Vec4 color;
    s32 i;
    s32 n;

    DL_vSetCurrentDisplayList(0);
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    Vec4_Assign(&color, 0.0f, 0.0f, 0.0f, slow ? 0.39f : 0.0f);
    PR_SetColor(&color);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    Rect_Set(v, 0.0f, 0.0f, 1.0f, 1.0f);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DL_vWaitForEndOfDrawing();
    n = slow ? 30 : swap ? 2
                         : 1;
    for (i = 0; i < n; i++) {
        DL_vClearCurrentBuffer();
        DS_vClearCurrentBuffer();
        PR_vClearCurrentBuffer();
        if (swap) {
            DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
        } else {
            DS_SetScissor(0.0f, 511.0f, 0.0f, 447.0f);
        }
        DS_SetAlpha(ALPHA_ABCD(1, 2, 0, 2));
        DS_SetPrimMode(PRMODE_ABE);
        DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
        DS_vAddChangingStates();
        DS_FlushStates();
        PR_vAddPrimsToDisplayList(6, v, NULL, NULL, 2);
        Input_Update();
        if (!swap) {
            Displ_WaitVBL();
        }
        DL_vDisplayAllDisplayLists();
        DL_vWaitForEndOfDrawing();
        if (swap) {
            Displ_SwapScreens();
        }
    }
    DL_vClearCurrentBuffer();
    DS_vClearCurrentBuffer();
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vDisplayAllDisplayLists();
    DL_vWaitForEndOfDrawing();
}

void RE_vSetFieldMode(void)
{
    RE_vInitDisplayForFieldMode();
    RE_vInitDisplayStatesForFieldMode();
}

void RE_vRestoreFieldMode(void)
{
    RE_vRestoreDisplayStatesAfterFieldMode();
    RE_vRestoreDisplayAfterFieldMode();
}
