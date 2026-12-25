/*
 * This file declares the data and the functions of the light trails. Lights near the track make
 * these trails when the camera moves. Each trail contains a ring of points, and each viewport has
 * its own set of trails.
 */

#ifndef ULIGHTTRAIL_H
#define ULIGHTTRAIL_H

#include "types.h"
#include "ucamera.h"

#define LT_MAX_POINTS 20
#define LT_MAX_TRAILS 500

typedef struct {
    Vec4 color;
    Vec4 position;
    f32  life;
    f32  width;
    f32  minDistance;
    f32  unk_2C;
} LT_LightTrailDef;

typedef struct {
    Vec4 position;
    f32  duration;
    u8   unk_14[0xC];
} LT_Point;

typedef struct {
    u32 r, g, b, a;
} __attribute__((aligned(16))) LT_Color;

typedef struct LT_LightTrail {
    LT_LightTrailDef def;
    LT_Color color;
    LT_Point points[LT_MAX_POINTS];
    struct LT_LightTrail *next;
    s8       newest;
    s8       oldest;
    s8       numPoints;
    s32      frame;
    f32      age;
} LT_LightTrail;
ASSERT_SIZE(LT_LightTrail, 0x2D0);

typedef struct {
    LT_LightTrail  trails[LT_MAX_TRAILS];
    LT_LightTrail *first;
    s32            frame;
    u8             reset;
} LT_TrailBuffer;
ASSERT_SIZE(LT_TrailBuffer, 0x57E50);

typedef struct {
    LT_TrailBuffer *buffers;
    s32             viewport;
    LT_TrailBuffer *current;
    s32             numTrails;
} LT_LightTrailMgr;

extern LT_LightTrailMgr *LT_spCurrentLightTrailMgr_g;

void LT_vInitModule(void);
void LT_vCloseModule(void);
s32  LT_iGetLightTrail(LT_LightTrailDef *def);
void LT_vManageAllLightTrails(Camera *camera, s32 ticks);
void LT_vRenderAllLightTrails(Camera *camera);

static inline void LT_SetCurrentViewport(s32 viewport)
{
    LT_spCurrentLightTrailMgr_g->viewport = viewport;
    LT_spCurrentLightTrailMgr_g->current = &LT_spCurrentLightTrailMgr_g->buffers[viewport];
}

#endif
