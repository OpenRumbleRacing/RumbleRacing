/*
 * This file declares the curved transparent surfaces that some special effects use. A
 * surface is a grid of points, and its edges can have a different brightness from its
 * center. A caller gives the radius, the angles, the color and the number of rows and
 * columns.
 */

#ifndef USURFACE_H
#define USURFACE_H
#include "types.h"

#include "uvupkt.h"
#include "vu0.h"

typedef void (*SFXSurfaceRadiusFunc)(Vec4 *out, f32 pitch, f32 yaw, f32 radius);

#define SURFACE_COLORED 1

typedef struct {
    SFXSurfaceRadiusFunc radiusFunc;
    f32  radius;
    f32  yawMin;
    f32  yawMax;
    f32  pitchMin;
    f32  pitchMax;
    s32  columns;
    s32  rows;
    Vec4 color;
    f32  sideScale;
    f32  endScale;
    Vec4 position;
    s32  flags;
    s8   unk_54;
    s32  unk_58;
} SFXSurfaceInit;

typedef struct SFXSurface {
    Mat44     matrix;
    Vec4     *vertices;
    VP_Color *colors;
    u8       *packet;
    s32       packetSize;
    s32       columns;
    s32       rows;
    u8        unk_58[8];
    Vec4      color;
    f32       sideScale;
    f32       endScale;
    f32       radius;
    u8        unk_7C[4];
    Vec4      unitSize;
    Vec4      size;
    Vec4      invSize;
    u8        unk_B0[0x10];
    s32       flags;
    s8        unk_C4;
    s32       unk_C8;
    u8        unk_CC[4];
} SFXSurface;
ASSERT_SIZE(SFXSurface, 0xD0);

SFXSurface *SFXSurface_Create(SFXSurfaceInit *init);
void SFXSurface_Destroy(SFXSurface *surface);
void SFXSurface_ConstantRadiusFunction(Vec4 *out, f32 pitch, f32 yaw, f32 radius);
void SFXSurface_RenderAll(void);

#endif
