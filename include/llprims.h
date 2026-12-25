/*
 * This file declares the module that draws simple primitives, for example rectangles and
 * triangles. It contains the structure of the primitive manager and small functions that set
 * the color and the corners of a rectangle. The modules that draw on the screen use these
 * declarations.
 */

#ifndef LLPRIMS_H
#define LLPRIMS_H
#include "types.h"

#include "vu0.h"

typedef struct {
    u8 data[104000];
} PR_Buffer;

typedef struct {
    Mat44      toScreen;
    Mat44      toGSClip;
    PR_Buffer *spBuffers;
    PR_Buffer *spCurrentBuffer;
    s32        numWords;
    s32        bufferIndex;
    Mat44     *matrix;
    s32        viewX;
    s32        viewY;
    s32        viewW;
    s32        viewH;
    s32        frameW;
    s32        frameH;
    f32        frameRatioX;
    f32        frameRatioY;
    f32        scaleX;
    f32        scaleY;
    u8         unk_BC[4];
    Vec4       color;
} PR_PrimitiveMgr;
ASSERT_SIZE(PR_PrimitiveMgr, 0xD0);

extern PR_PrimitiveMgr *PR_gspCurrentPrimitiveMgr;

void PR_vClearCurrentBuffer(void);
void PR_vAddPrimsToDisplayList(s32 type, Vec4 *vertices, Vec4 *colors, Vec4 *texCoords, s32 count);

static inline void PR_SetColor(const Vec4 *color)
{
    if (color == NULL) {
        PR_gspCurrentPrimitiveMgr->color.x = 0.5f;
        PR_gspCurrentPrimitiveMgr->color.y = 0.5f;
        PR_gspCurrentPrimitiveMgr->color.z = 0.5f;
        PR_gspCurrentPrimitiveMgr->color.w = 1.0f;
    } else {
        CopyQuad(&PR_gspCurrentPrimitiveMgr->color, color);
    }
}

typedef struct {
    Vec4 v[2];
} PR_Corners;
ASSERT_SIZE(PR_Corners, 0x20);

static inline void PR_SetCorners(PR_Corners *corners, f32 x0, f32 y0, f32 x1, f32 y1)
{
    if (corners != NULL) {
        corners->v[0].x = x0;
        corners->v[0].y = y0;
        corners->v[0].z = 1.0f;
        corners->v[0].w = 1.0f;
        corners->v[1].x = x1;
        corners->v[1].y = y1;
        corners->v[1].z = 1.0f;
        corners->v[1].w = 1.0f;
    }
}

void PR_vInitModule(void);
void PR_vCloseModule(void);
void PR_vSetCurrentBuffer(s32 index);
void PR_vSetCurrentViewport(s32 x, s32 y, s32 w, s32 h);
void PR_vGetCurrentViewport(s32 *x, s32 *y, s32 *w, s32 *h);
void PR_vBuildTransformationAndClippingMatrices(void);
void PR_vSetCurrentFrameBuffer(s32 w, s32 h, f32 ratioX, f32 ratioY);

#endif
