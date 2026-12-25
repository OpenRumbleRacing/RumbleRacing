/*
 * This file contains small inline functions that set graphics registers in the current display
 * state. These registers control, for example, the scissor area, the texture mode, the
 * transparency and the depth buffer. Only some of the files that draw use them.
 */

#ifndef DSREGS_H
#define DSREGS_H
#include "lldisst.h"
#include "ps2hw.h"

#define TEX1_BILINEAR  0x60
#define TEX1_TRILINEAR 0x160

extern s16 gOdev;

static inline void DS_SetScissor(f32 x0, f32 x1, f32 y0, f32 y1)
{
    s32 ix0 = FloatToInt(x0);
    s32 ix1 = FloatToInt(x1);
    s32 iy0 = FloatToInt(y0);
    s32 iy1 = FloatToInt(y1);
    DS_Context *context;
    DS_DisplayState *ds = DS_gspCurrentDisplayState;
    s64 scissor = (s64)ix0 | (s64)ix1 << 16 | (s64)iy0 << 32 | (s64)iy1 << 48;

    context = ds->contexts;
    context->scissor = scissor;
    context->changed |= DS_CTX_SCISSOR;
    context++;
    context->scissor = scissor;
    context->changed |= DS_CTX_SCISSOR;
}

static inline void DS_SetClamp(s64 clamp)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->clamp = clamp;
    context->changed |= DS_CTX_CLAMP;
    context++;
    context->clamp = clamp;
    context->changed |= DS_CTX_CLAMP;
}

static inline void DS_SetFba(u64 fba)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->fba = fba;
    context->changed |= DS_CTX_FBA;
    context++;
    context->fba = fba;
    context->changed |= DS_CTX_FBA;
}

static inline void DS_SetAlphaFix(f32 fix)
{
    s32 i = FloatToInt(255.0f * fix);
    DS_Context *context;
    DS_DisplayState *ds = DS_gspCurrentDisplayState;
    u64 alpha = (s64)i << 32 | ALPHA_BLEND_FIX;

    context = ds->contexts;
    context->alpha = alpha;
    context->changed |= DS_CTX_ALPHA;
    context++;
    context->alpha = alpha;
    context->changed |= DS_CTX_ALPHA;
}

static inline void DS_SetTestBoth(u64 test)
{
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].test = test;
    ds->contexts[0].changed |= DS_CTX_TEST;
    ds->contexts[1].test = test;
    ds->contexts[1].changed |= DS_CTX_TEST;
}

static inline void DS_SetZMaskBoth(u8 mask)
{
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].zmask = mask;
    ds->contexts[0].changed |= DS_CTX_ZBUF;
    ds->contexts[1].zmask = mask;
    ds->contexts[1].changed |= DS_CTX_ZBUF;
}

static inline void DS_SetMipBias(f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | 0x6C;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void DS_SetXYOffsetBoth(s32 ofx, s32 ofy)
{
    s32 y;
    s16 y0;
    DS_Context *context;
    u16 x0;

    y = (y0 = ofy) & 0xFFFF;
    y += !gOdev << 3;
    x0 = ofx;
    context = DS_gspCurrentDisplayState->contexts;
    context->xyoffset = (s64)x0 | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
    context++;
    context->xyoffset = (s64)x0 | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
}

static inline void DS_SetTex1First(s32 mxl, s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | ((s64)l << 19 | (s64)mxl << 2) | 0x160;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void Vec4_Assign(Vec4 *v, f32 x, f32 y, f32 z, f32 w)
{
    v->x = x;
    v->y = y;
    v->z = z;
    v->w = w;
}

static inline void Rect_Set(Vec4 *v, f32 x0, f32 y0, f32 x1, f32 y1)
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

#endif
