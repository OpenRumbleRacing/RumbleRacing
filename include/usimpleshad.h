/*
 * This file declares the data and the functions of the simple shadows. Each object that has a
 * simple shadow keeps a buffer with its last shadow packet, the size of the shadow and
 * the shadow texture.
 */

#ifndef USIMPLESHAD_H
#define USIMPLESHAD_H

#include "types.h"

#include "ushadow.h"
#include "ucamera.h"
#include "uobject.h"

#pragma enumsalwaysint off
typedef enum {
    SHADOW_NONE   = 0,
    SHADOW_MOVING = 1,
    SHADOW_STILL  = 2
} BYTE_ENUM ShadowKind;
#pragma enumsalwaysint reset

typedef struct {
    u8   packets[2][0x12C0];
    s32  packetSize;
    s32  index;
    u8   unk_2588[8];
    Vec4 center;
    f32  radius;
    u8   clipping;
    u8   unk_25A5[3];
    f32  alpha;
    u8   unk_25AC[4];
    Vec4 halfSize;
    Vec4 scaledHalfSize;
    f32  objectRadius;
    f32  scaledRadius;
    u8   texture;
    ShadowKind kind;
    u8   unk_25DA[2];
    s32  frame;
} SS_ShadowBuffer;
ASSERT_SIZE(SS_ShadowBuffer, 0x25E0);

typedef struct {
    TrkCell       *cells[80];
    Vec4           minStart;
    Vec4           maxStart;
    Vec4           scale;
    ShadowPolygon *polygons;
    s32            numPolygons;
    s32            frame;
    u8             unk_17C[4];
} SS_SimpleShadowMgr;
ASSERT_SIZE(SS_SimpleShadowMgr, 0x180);

extern SS_SimpleShadowMgr *SS_gspCurrentSimpleShadowMgr;

SS_ShadowBuffer *SS_spCreateSimpleShadowBuffer(void);
void SS_vReleaseSimpleShadowBuffer(void *buffer);
void SS_vBuildAndAddShadowToDisplayList(SS_ShadowBuffer *buffer, Camera *camera, Mat44 *matrix, Vec4 *position,
                                        f32 ground);
void SS_vAddCurrentSimpleShadowBufferDataToDisplay(SS_ShadowBuffer *buffer, Camera *camera, Vec4 *position, f32 ground);

static inline u8 SS_IsCurrent(SS_ShadowBuffer *buffer)
{
    if (buffer->frame == SS_gspCurrentSimpleShadowMgr->frame) {
        return 1;
    }
    return 0;
}

static inline void Object_AddSimpleShadow(Object *self, Camera *camera, Vec4 *position, ShadowKind kind)
{
    SS_ShadowBuffer *buffer = self->shadowBuffer;
    f32 ground = self->ground;

    if (!buffer) {
        return;
    }
    switch (buffer->kind) {
    case SHADOW_NONE:
    case SHADOW_MOVING:
        if (SS_IsCurrent(buffer)) {
            SS_vAddCurrentSimpleShadowBufferDataToDisplay(buffer, camera, position, ground);
        } else {
            SS_vBuildAndAddShadowToDisplayList(buffer, camera, &self->matrix, position, ground);
        }
        break;
    case SHADOW_STILL:
        if (kind == SHADOW_MOVING) {
            if (SS_IsCurrent(buffer)) {
                SS_vAddCurrentSimpleShadowBufferDataToDisplay(buffer, camera, position, ground);
            } else {
                SS_vBuildAndAddShadowToDisplayList(buffer, camera, &self->matrix, position, ground);
            }
        } else {
            SS_vAddCurrentSimpleShadowBufferDataToDisplay(buffer, camera, position, ground);
        }
        break;
    }
    buffer->kind = kind;
}

void SS_vInitModule(void);
void SS_vCloseModule(void);

#endif
