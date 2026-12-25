/*
 * This file draws the fade of the picture. It draws one rectangle of the fade color on a
 * player view or on the full screen. The caller gives the weight of the fade color.
 */

#include "types.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "dsregs.h"
#include "lllist.h"
#include "llprims.h"
#include "ucamera.h"
#include "uviewprt.h"

typedef struct {
    f32 v[4];
} FA_Color;

typedef struct {
    s32      unk_00;
    u8       unk_04[0xC];
    FA_Color color;
} FA_FadeMgr;

extern FA_FadeMgr *FA_spCurrentFadeMgr_g;

void FA_vInitModule(void)
{
    FA_Color color;

    FA_spCurrentFadeMgr_g->unk_00 = 0;
    color.v[0] = 0.1f;
    color.v[1] = 0.1f;
    color.v[2] = 0.0f;
    color.v[3] = 1.0f;
    CopyQuad(&FA_spCurrentFadeMgr_g->color, &color);
}

void FA_vCloseModule(void)
{
}

void FA_vAddFadeSpriteToViewport(s32 viewport, f32 alpha)
{
    PR_Corners corners;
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
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
    DS_SetPrimMode(PRMODE_ABE);
    DS_SetAlphaFix(alpha);
    PR_SetCorners(&corners, x0, y0, x1, y1);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    PR_SetColor((Vec4 *)&FA_spCurrentFadeMgr_g->color);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, NULL, 2);
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
}

GLOBAL(FA_FadeMgr *FA_spCurrentFadeMgr_g);
GLOBAL(u8 FA_sFadeMgr_g[0x20]);
