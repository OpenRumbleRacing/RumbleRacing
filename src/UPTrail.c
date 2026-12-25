/*
 * This file controls the pyro trails, which are lines of light behind objects that move. A
 * trail adds new points while its object moves. Each point changes its color and size, and
 * then the file removes the point. The file updates and draws all the trails in one list.
 * Vehicles and power-ups use these trails.
 */

#include "types.h"

#include "ucirc.h"
#include "lldisst.h"
#include "lllist.h"
#include "ps2hw.h"
#include "lltexgrp.h"
#include "umisc.h"
#include "usfx.h"
#include "uvupkt.h"
#include "ucamera.h"
#include "vu0extra.h"
#include "uparticl.h"

typedef struct {
    s32   count;
    s32   unk_04;
    Vec4 *positions;
    Vec4 *colors;
} TrailSequence;

#define TRAIL_MAX_POINTS 100

extern Camera   *gpCurrentCamera;
extern VP_Format spVUPacketFormats_g[];

u8          ObjectPool_Init(ObjectPool *pool, s32 size, s32 count);
void        ObjectPool_Free(ObjectPool *pool);
TrailPoint *ObjectPool_ActivateObject(ObjectPool *pool);
void        ObjectPool_DeactivateObject(ObjectPool *pool, TrailPoint *prev, TrailPoint *point);

void        mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);

static inline Camera *Trail_GetCamera(void)
{
    return gpCurrentCamera;
}

static inline void Trail_GetPosition(Vec4 *position, PyroTrail *trail)
{
    if (trail->matrix) {
        if (trail->flags & TRAIL_LOCAL) {
            Mat_Load(trail->matrix);
            Vec_TransformLoaded(position, &trail->position);
        } else {
            CopyQuad(position, &trail->position);
        }
    } else {
        CopyQuad(position, &trail->position);
    }
}
extern PyroTrail *gPyroTrailList;

void PyroTrail_KillAllSystems(void);

STATIC u8 UpdateColor(TrailPoint *point, f32 dr, f32 dg, f32 db, f32 r, f32 g, f32 b)
{
    u8 left = 3;
    f32 x;

    if (dr > 0.0f) {
        x = point->r + dr;
        if (x >= r) {
            point->r = r;
            left--;
        } else {
            point->r = x;
        }
    } else if (dr < 0.0f) {
        x = point->r + dr;
        if (x <= r) {
            point->r = r;
            left--;
        } else {
            point->r = x;
        }
    } else {
        left--;
    }
    if (dg > 0.0f) {
        x = point->g + dg;
        if (x >= g) {
            point->g = g;
            left--;
        } else {
            point->g = x;
        }
    } else if (dg < 0.0f) {
        x = point->g + dg;
        if (x <= g) {
            point->g = g;
            left--;
        } else {
            point->g = x;
        }
    } else {
        left--;
    }
    if (db > 0.0f) {
        x = point->b + db;
        if (x >= b) {
            point->b = b;
            left--;
        } else {
            point->b = x;
        }
    } else if (db < 0.0f) {
        x = point->b + db;
        if (x <= b) {
            point->b = b;
            left--;
        } else {
            point->b = x;
        }
    } else {
        left--;
    }
    return left;
}

STATIC void InitTrailPoint(PyroTrail *trail, TrailPoint *point, Vec4 *position)
{
    point->flags = 0;
    CopyQuad(&point->position, position);
    point->phase = 0;
    point->r = trail->r[point->phase];
    point->g = trail->g[point->phase];
    point->b = trail->b[point->phase];
    point->framesLeft = 0.0f;
    point->size = trail->startSize;
    if (trail->flags & TRAIL_MOVES) {
        if (trail->matrix) {
            if (trail->flags & TRAIL_LOCAL) {
                Mat_Load(trail->matrix);
                Vec_RotateLoaded(&point->velocity, &trail->velocity);
            } else {
                CopyQuad(&point->velocity, &trail->velocity);
            }
        } else {
            CopyQuad(&point->velocity, &trail->velocity);
        }
        if (trail->spread) {
            point->velocity.x += trail->spread * (1.0f - 2.0f * Misc_Rand2Float());
            point->velocity.y += trail->spread * (1.0f - 2.0f * Misc_Rand2Float());
            point->velocity.z += trail->spread * (1.0f - 2.0f * Misc_Rand2Float());
        }
    }
}

void PyroTrail_Simulate(PyroTrail *trail, f32 dt)
{
    Vec4 step;
    Vec4 position;
    Vec4 next;
    f32 growth = trail->sizeRate * dt;
    u8 lastPhase = 3;
    u8 dead;
    TrailPoint *point;
    TrailPoint *nextPoint;
    TrailPoint *prev = NULL;
    f32 length;
    f32 dr;
    f32 dg;
    f32 db;
    u8 done;

    dead = 0;
    if (!trail->pool.active) {
        if (trail->flags & TRAIL_ENDS_EMPTY) {
            trail->flags |= TRAIL_ENDED;
        }
    }
    Trail_GetPosition(&position, trail);
    point = trail->pool.active;
    while (point) {
        nextPoint = point->next;
        if (point->framesLeft > 0.0f) {
            point->framesLeft -= 1.0f;
            if (point->framesLeft <= 0.0f) {
                point->flags |= 1;
            }
        }
        if (point->flags & 1) {
            dead = 1;
        }
        if (point->phase < 3) {
            dr = trail->rateR[point->phase] * dt;
            dg = trail->rateG[point->phase] * dt;
            db = trail->rateB[point->phase] * dt;
            if (point->phase == 2) {
                done = !UpdateColor(point, dr, dg, db, 0.0f, 0.0f, 0.0f);
            } else {
                done = !UpdateColor(point, dr, dg, db, trail->r[point->phase + 1], trail->g[point->phase + 1],
                                    trail->b[point->phase + 1]);
            }
            if (done) {
                point->phase++;
                if (point->phase < 3) {
                    point->r = trail->r[point->phase];
                    point->g = trail->g[point->phase];
                    point->b = trail->b[point->phase];
                }
            }
        }
        point->size += growth;
        if (trail->flags & TRAIL_MOVES) {
            if (trail->gravity) {
                point->velocity.y += trail->gravity * dt;
            }
            if (trail->drag) {
                point->velocity.x -= point->velocity.x * trail->drag;
                point->velocity.y -= point->velocity.y * trail->drag;
                point->velocity.z -= point->velocity.z * trail->drag;
            }
            point->position.x += point->velocity.x * dt;
            point->position.y += point->velocity.y * dt;
            point->position.z += point->velocity.z * dt;
        }
        if (dead || point->phase + lastPhase == 6) {
            ObjectPool_DeactivateObject(&trail->pool, prev, point);
            if (!trail->pool.active && trail->flags & TRAIL_ENDS_EMPTY) {
                trail->flags |= TRAIL_ENDED;
                return;
            }
        } else {
            prev = point;
        }
        lastPhase = point->phase;
        point = nextPoint;
    }
    if (trail->flags & TRAIL_STOPPED) {
        return;
    }
    if (!trail->pool.active) {
        TrailPoint *added;

        if ((added = ObjectPool_ActivateObject(&trail->pool)) != NULL) {
            InitTrailPoint(trail, added, &position);
        }
    } else {
        Vec_SubTo(&step, &position, &trail->pool.active->position);
        length = Vec_Length(&step);
        if (length > 0.000001f) {
            Vec_Scale(&step, &step, 1.0f / length);
        }
        if (trail->flags & TRAIL_ONE_POINT) {
            return;
        }
        if (length < trail->spacing) {
            return;
        }
        if (length < trail->spacing) {
            return;
        }
        Vec_Scale(&step, &step, trail->spacing);
        CopyQuad(&next, &trail->pool.active->position);
        while (length >= trail->spacing) {
            TrailPoint *added;

            length -= trail->spacing;
            if ((added = ObjectPool_ActivateObject(&trail->pool)) != NULL) {
                Vec_Add(&next, &step, &next);
                InitTrailPoint(trail, added, &next);
            }
        }
    }
}

void PyroTrail_InitColorShifting(PyroTrail *trail, f32 *times)
{
    s32 i;
    f32 total;

    for (i = 0; i < 3; i++) {
        if (times[i] < 0.0625f) {
            trail->rateR[i] = 0.0f;
            trail->rateG[i] = 0.0f;
            trail->rateB[i] = 0.0f;
        } else if (i == 2) {
            trail->rateR[i] = -trail->r[i] / times[i];
            trail->rateG[i] = trail->g[i] / times[i];
            trail->rateB[i] = -trail->b[i] / times[i];
        } else {
            trail->rateR[i] = (trail->r[i + 1] - trail->r[i]) / times[i];
            trail->rateG[i] = (trail->g[i + 1] - trail->g[i]) / times[i];
            trail->rateB[i] = (trail->b[i + 1] - trail->b[i]) / times[i];
        }
    }
    total = times[0] + times[1] + times[2];
    trail->sizeRate = total;
    if (total) {
        trail->sizeRate = (trail->endSize - trail->startSize) / total;
    }
}

PyroTrail *PyroTrail_Create(PyroTrailInit *init)
{
    PyroTrail *trail;
    Mat44 matrix;
    f32 times[3];
    f32 yaw;
    f32 pitch;

    trail = Circular_MemAllocFunc(sizeof(PyroTrail), 2, OBJECT_ALIGN);
    if (!trail) {
        return NULL;
    }
    if (ObjectPool_Init(&trail->pool, sizeof(TrailPoint), TRAIL_MAX_POINTS) != 1) {
        Circular_MemFreeFunc(trail);
        return NULL;
    }
    trail->matrix = init->matrix;
    CopyQuad(&trail->position, &init->position);
    trail->startSize = init->startSize;
    trail->endSize = init->endSize;
    trail->spacing = init->spacing;
    trail->spread = init->spread;
    trail->gravity = init->gravity;
    trail->drag = init->drag;
    trail->alpha = 0.5f;
    yaw = init->yaw;
    if (yaw < 0.0f) {
        yaw = -init->yaw * Misc_Rand2Float();
    }
    pitch = init->pitch;
    if (pitch < 0.0f) {
        pitch = -init->pitch * Misc_Rand2Float();
    }
    mat44flt_EulerAngles(yaw, -pitch, 0.0f, &matrix);
    trail->velocity.x = matrix.row[2].x * init->speed;
    trail->velocity.y = matrix.row[2].y * init->speed;
    trail->velocity.z = matrix.row[2].z * init->speed;
    trail->r[0] = init->colors[0][0];
    trail->g[0] = init->colors[0][1];
    trail->b[0] = init->colors[0][2];
    trail->r[1] = init->colors[1][0];
    trail->g[1] = init->colors[1][1];
    trail->b[1] = init->colors[1][2];
    trail->r[2] = init->colors[2][0];
    trail->g[2] = init->colors[2][1];
    trail->b[2] = init->colors[2][2];
    times[0] = init->times[0];
    times[1] = init->times[1];
    times[2] = init->times[2];
    PyroTrail_InitColorShifting(trail, times);
    trail->flags = init->flags |
                   ((0.0f != init->speed) | (0.0f != init->spread) | (0.0f != init->gravity) ? TRAIL_MOVES : 0);
    if (init->speed * (times[0] + times[1] + times[2]) > init->spacing) {
        trail->flags |= TRAIL_LONG;
    }
    trail->next = NULL;
    return trail;
}

void PyroTrail_Destroy(PyroTrail *trail)
{
    ObjectPool_Free(&trail->pool);
    Circular_MemFreeFunc(trail);
}

void PyroTrail_Render(PyroTrail *system)
{
    Vec4 position;
    TrailSequence sequence;
    Vec4 colors[TRAIL_MAX_POINTS];
    Vec4 positions[TRAIL_MAX_POINTS];
    Camera *camera = Trail_GetCamera();
    s32 count = 0;
    TrailPoint *point = system->pool.active;
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;
    TX_Texture *texture;
    TX_TextureGroup *group;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;
    u32 alpha;

    if (!point) {
        return;
    }
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    texture = ParticleSystem_GetTexture(20);
    group = TG_spGetTextureGroup(0);
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_SetAlpha(ALPHA_ADD);
    DS_SetVuProgram(VU_FLAT_CYLINDER);
    DS_SetNoClip(0);
    if (system->flags & TRAIL_DRAW_LOCAL) {
        Camera_SetupTransformation(NULL, system->matrix);
    } else {
        Camera_SetupTransformation(NULL, NULL);
    }
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_SetZMask(1);
    DS_SetCylinderClipBox(2048.0f, 2048.0f, 2000.01f, 2000.0f);
    DS_SetCylinderProjection(camera->distance, camera->aspectY * camera->invPixelRatio);
    DS_vAddChangingStates();
    DS_FlushStates();
    VP_SetFormat(mgr, 5, &spVUPacketFormats_g[5]);
    mgr->format->initDataSequence((VP_DataSequence *)&sequence);
    Trail_GetPosition(&position, system);
    alpha = FloatToInt(255.0f * system->alpha) & 0xFF;
    if (!(system->flags & TRAIL_STOPPED)) {
        colors[count].x = 255.0f * system->r[0];
        colors[count].y = 255.0f * system->g[0];
        colors[count].z = 255.0f * system->b[0];
        colors[count].w = alpha;
        CopyQuad(&positions[count], &position);
        positions[count].w = system->startSize;
        count++;
    }
    while (point) {
        if (point->flags & 1) {
            break;
        }
        colors[count].x = 255.0f * point->r;
        colors[count].y = 255.0f * point->g;
        colors[count].z = 255.0f * point->b;
        colors[count].w = alpha;
        CopyQuad(&positions[count], &point->position);
        positions[count].w = point->size;
        count++;
        if (count >= TRAIL_MAX_POINTS) {
            break;
        }
        point = point->next;
    }
    sequence.unk_04 = 0;
    sequence.count = count;
    sequence.positions = positions;
    sequence.colors = colors;
    mgr->format->addDataSequence((VP_DataSequence *)&sequence);
    VP_vFlushCurrentVUData();
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

PyroTrail *PyroTrail_Add(PyroTrailInit *init)
{
    PyroTrail *trail = PyroTrail_Create(init);

    if (!trail) {
        return NULL;
    }
    if (gPyroTrailList) {
        trail->next = gPyroTrailList;
    }
    gPyroTrailList = trail;
    return trail;
}

STATIC void PyroTrail_KillDeadSystems(void)
{
    PyroTrail *next;
    PyroTrail *prev = NULL;
    PyroTrail *system = gPyroTrailList;

    while (system) {
        next = system->next;
        if (system->flags & TRAIL_ENDED) {
            if (prev) {
                prev->next = next;
            } else {
                gPyroTrailList = next;
            }
            PyroTrail_Destroy(system);
        } else {
            prev = system;
        }
        system = next;
    }
}

void PyroTrail_UpdateAll(f32 dt)
{
    PyroTrail *system;

    for (system = gPyroTrailList; system; system = system->next) {
        PyroTrail_Simulate(system, dt);
    }
    PyroTrail_KillDeadSystems();
}

void PyroTrail_RenderAll(void)
{
    PyroTrail *system;

    for (system = gPyroTrailList; system; system = system->next) {
        PyroTrail_Render(system);
    }
}

void PyroTrail_KillAllSystems(void)
{
    PyroTrail *system = gPyroTrailList;

    while (system) {
        PyroTrail *next = system->next;

        PyroTrail_Destroy(system);
        system = next;
    }
    gPyroTrailList = NULL;
}

void PyroTrail_InitModule(void)
{
    gPyroTrailList = NULL;
}

void PyroTrail_CloseModule(void)
{
    PyroTrail_KillAllSystems();
}

GLOBAL(PyroTrail *gPyroTrailList);
