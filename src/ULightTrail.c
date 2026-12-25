/*
 * This file draws the light trails that the lights near the track make when the camera
 * moves. It keeps the last screen positions of each light in a ring of points. For each
 * frame, it adds a new point and removes the points that are too old. Then it draws two
 * strips along the points, and the strips become transparent at their outer edges. The track
 * module adds the trails and gives the color, width and life of each one.
 */

#include "types.h"

#include "ucirc.h"
#include "lldisst.h"
#include "lllist.h"
#include "dsregs.h"
#include "ulighttrail.h"
#include "vu0.h"
#include "ucamera.h"

extern f32 LT_fpLightTrailMgr_s[11][2];

void VP_vBuildAndAddVUData_TriStrips(Vec4 *vertices, LT_Color *colors, s32 count);

#define LT_SCRATCHPAD 0x70000000

#define LT_SIDES(sides, px, py, x, y, half) \
    sides = 0;                              \
    if ((px) <= (x) - (half)) {             \
        sides |= 1;                         \
    }                                       \
    if (!((px) < (x) + (half))) {           \
        sides |= 2;                         \
    }                                       \
    if ((py) <= (y) - (half)) {             \
        sides |= 4;                         \
    }                                       \
    if (!((py) < (y) + (half))) {           \
        sides |= 8;                         \
    }

void LT_vInitModule(void)
{
    s32 i;

    LT_spCurrentLightTrailMgr_g->buffers = Circular_MemAllocFunc(2 * sizeof(LT_TrailBuffer), 2, 16);
    LT_spCurrentLightTrailMgr_g->numTrails = 0;
    LT_spCurrentLightTrailMgr_g->viewport = 0;
    LT_spCurrentLightTrailMgr_g->current = LT_spCurrentLightTrailMgr_g->buffers;
    for (i = 0; i < 2; i++) {
        LT_TrailBuffer *buffer = &LT_spCurrentLightTrailMgr_g->buffers[i];

        buffer->frame = 0;
        buffer->reset = 0;
    }
}

void LT_vCloseModule(void)
{
    Circular_MemFreeFunc(LT_spCurrentLightTrailMgr_g->buffers);
}

s32 LT_iGetLightTrail(LT_LightTrailDef *def)
{
    s32 i;

    for (i = 0; i < 2; i++) {
        LT_LightTrail *trail = &LT_spCurrentLightTrailMgr_g->buffers[i].trails[LT_spCurrentLightTrailMgr_g->numTrails];

        trail->def = *def;
        trail->color.r = FloatToInt(255.0f * def->color.x);
        trail->color.g = FloatToInt(255.0f * def->color.y);
        trail->color.b = FloatToInt(255.0f * def->color.z);
        trail->color.a = FloatToInt(255.0f * def->color.w);
        trail->newest = 0;
        trail->oldest = 1;
        trail->numPoints = 0;
        trail->age = 0.0f;
        trail->frame = 0;
    }
    LT_spCurrentLightTrailMgr_g->numTrails++;
    return LT_spCurrentLightTrailMgr_g->numTrails - 1;
}

STATIC void LT_vManageLightTrail(LT_LightTrail *trail, Camera *camera, f32 dt)
{
    trail->age += dt;
    if (trail->numPoints) {
        do {
            if (trail->age < trail->def.life && trail->numPoints != LT_MAX_POINTS) {
                break;
            }
            trail->age -= trail->points[trail->oldest].duration;
            trail->oldest++;
            if (trail->oldest == LT_MAX_POINTS) {
                trail->oldest = 0;
            }
            trail->numPoints--;
        } while (trail->numPoints);
    }
    trail->newest++;
    if (trail->newest == LT_MAX_POINTS) {
        trail->newest = 0;
    }
    trail->numPoints++;
    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&trail->points[trail->newest].position, &trail->def.position);
    trail->points[trail->newest].duration = dt;
}

void LT_vManageAllLightTrails(Camera *camera, s32 ticks)
{
    f32 dt = (1.0f / 1200.0f) * ticks;
    LT_TrailBuffer *buffer = LT_spCurrentLightTrailMgr_g->current;
    LT_LightTrail *trail;
    s32 lastFrame;
    u8 reset;

    buffer->frame++;
    reset = buffer->reset;
    buffer->reset = 0;
    if (!LT_spCurrentLightTrailMgr_g->numTrails) {
        return;
    }
    lastFrame = buffer->frame - 1;
    trail = buffer->first;
    for (;;) {
        if (!trail) {
            break;
        }
        if (trail->frame != lastFrame || reset) {
            trail->newest = 0;
            trail->oldest = 1;
            trail->numPoints = 0;
            trail->age = 0.0f;
            trail->frame = 0;
        }
        trail->frame = buffer->frame;
        LT_vManageLightTrail(trail, camera, dt);
        trail = trail->next;
    }
}

STATIC void LT_vPrepareLightTrailsRendering(Camera *camera)
{
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    Camera_SetupTransformation(camera, &camera->world);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
    DS_vSetCameraClippingPlanes(camera);
    DS_SetAlpha(ALPHA_ADD);
    DS_SetZMask(1);
    DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
    DS_SetNoClip(0);
    DS_SetVuProgram(VU_PRELIT);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_SetTex1First(3, camera->mipL, camera->mipK);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void LT_vRestoreRenderingStates(void)
{
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void LT_vRenderLightTrail(LT_LightTrail *trail, Camera *camera)
{
    Vec4 center;
    Vec4 edge;
    LT_Point *last;
    LT_Color *colors1;
    LT_Point *point;
    Vec4 *vertices1;
    s32 count;
    s32 index;
    Vec4 *v1;
    LT_Color *c1;
    Vec4 *v2;
    LT_Color *c2;
    LT_Point *beforeLast;
    s32 numRows;
    Vec4 *vertices2;
    LT_Color *colors2;
    f32 life;
    f32 invLife;
    f32 half;
    f32 width;
    f32 minDistance;
    f32 x;
    f32 y;
    f32 bright;
    f32 nextX;
    f32 nextY;
    f32 dx;
    f32 dy;
    f32 offsetX;
    f32 offsetY;
    f32 atPoint;
    f32 fade;

    count = trail->numPoints;
    if (count != 1) {
        life = trail->def.life;
        v1 = (Vec4 *)LT_SCRATCHPAD;
        c1 = (LT_Color *)(v1 + 2 * LT_MAX_POINTS);
        width = trail->def.width;
        colors1 = c1;
        vertices1 = v1;
        invLife = 1.0f / life;
        half = 0.5f * width;
        last = NULL;
        v2 = (Vec4 *)(colors1 + 2 * LT_MAX_POINTS);
        c2 = (LT_Color *)(v2 + 2 * LT_MAX_POINTS);
        minDistance = trail->def.minDistance;
        index = trail->newest;
        point = &trail->points[index];
        vertices2 = v2;
        colors2 = c2;
        numRows = 0;
        bright = point->position.z;
        if (!(bright <= 10.0f) || bright <= 0.0f) {
            return;
        }
        bright = 1.0f - 0.1f * bright;
        for (; count > 0; count--) {
            s32 sides;

            life -= point->duration;
            beforeLast = last;
            last = point;
            index--;
            if (index == -1) {
                index = LT_MAX_POINTS - 1;
            }
            point = &trail->points[index];
            x = last->position.x;
            y = last->position.y;
            nextX = point->position.x;
            nextY = point->position.y;
            if (AbsFloat(x - nextX) < minDistance && AbsFloat(y - nextY) < minDistance) {
                point = last;
                last = beforeLast;
            } else {
                if (!beforeLast) {
                    LT_SIDES(sides, nextX, nextY, x, y, half);
                    dx = LT_fpLightTrailMgr_s[sides][0];
                    dy = LT_fpLightTrailMgr_s[sides][1];
                } else {
                    f32 lastX = beforeLast->position.x;
                    f32 lastY = beforeLast->position.y;
                    s32 lastSides;

                    LT_SIDES(lastSides, lastX, lastY, x, y, half);
                    if (count == 1) {
                        dx = -LT_fpLightTrailMgr_s[lastSides][0];
                        dy = -LT_fpLightTrailMgr_s[lastSides][1];
                    } else {
                        s32 both;

                        LT_SIDES(sides, nextX, nextY, x, y, half);
                        both = lastSides & sides;
                        dx = LT_fpLightTrailMgr_s[sides][0];
                        dy = LT_fpLightTrailMgr_s[sides][1];
                        if (both) {
                            dx = LT_fpLightTrailMgr_s[both][0];
                            dy = LT_fpLightTrailMgr_s[both][1];
                        }
                    }
                }
                atPoint = bright;
                if (!(bright <= 0.3f)) {
                    atPoint = 0.3f;
                }
                fade = atPoint * (life * invLife);
                offsetX = fade * (-dy * width);
                offsetY = fade * (dx * width);

                center.x = x;
                center.y = y;
                center.z = last->position.z;
                center.w = last->position.w;
                edge.x = x - offsetX;
                edge.y = y - offsetY;
                edge.z = last->position.z;
                edge.w = last->position.w;
                CopyQuad(v1, &center);
                *c1 = trail->color;
                c1->a = FloatToInt(c1->a * fade);
                v1++;
                c1++;
                CopyQuad(v1, &edge);
                ClearQuad(c1);
                v1++;
                c1++;

                center.x = x;
                center.y = y;
                center.z = last->position.z;
                center.w = last->position.w;
                edge.x = x + offsetX;
                edge.y = y + offsetY;
                edge.z = last->position.z;
                edge.w = last->position.w;
                CopyQuad(v2, &center);
                *c2 = trail->color;
                c2->a = FloatToInt(c2->a * fade);
                v2++;
                c2++;
                CopyQuad(v2, &edge);
                ClearQuad(c2);
                v2++;
                c2++;
                numRows++;
            }
        }
        if (numRows >= 2) {
            VP_vBuildAndAddVUData_TriStrips(vertices1, colors1, numRows * 2);
            VP_vBuildAndAddVUData_TriStrips(vertices2, colors2, numRows * 2);
        }
    }
}

void LT_vRenderAllLightTrails(Camera *camera)
{
    LT_LightTrail *trail;

    if (!LT_spCurrentLightTrailMgr_g->numTrails) {
        return;
    }
    LT_vPrepareLightTrailsRendering(camera);
    trail = LT_spCurrentLightTrailMgr_g->current->first;
    for (;;) {
        if (!trail) {
            break;
        }
        LT_vRenderLightTrail(trail, camera);
        trail = trail->next;
    }
    LT_vRestoreRenderingStates();
}

GLOBAL(f32 LT_fpLightTrailMgr_s[11][2]);
GLOBAL(LT_LightTrailMgr *LT_spCurrentLightTrailMgr_g);
GLOBAL(u8 LT_sLightTrailMgr_g[0x10]);
