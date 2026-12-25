/*
 * This file controls the static actors, which are the scenery of the track. It makes each
 * actor from the track data and puts it in a list for its track segment or zone. During the
 * race, it turns or swings some actors and changes their animation frames. It also controls
 * the sounds of the scenery near a camera. The viewport code calls this file to add the
 * visible actors.
 */

#include "types.h"
#include "umempool.h"
#include "ukernel.h"
#include "ures.h"
#include "ucirc.h"

#include "uactbase.h"
#include "umisc.h"
#include "uobject.h"
#include "uviewprt.h"
#include "ucamera.h"
#include "vu0extra.h"
#include "umath.h"
#include "utrkinfo.h"

typedef struct StaticActor {
    LightingEnv         lighting;
    Object              object;
    f32                 minX;
    f32                 minZ;
    f32                 maxX;
    f32                 maxZ;
    f32                 angleX;
    f32                 angleY;
    f32                 angleZ;
    f32                 scaleX;
    f32                 scaleY;
    f32                 scaleZ;
    f32                 speed;
    f32                 limit;
    s8                  motion;
    u8                  flags;
    s16                 unk_162;
    u16                 sound;
    s16                 soundHandle;
    f32                 frameRate;
    f32                 frame;
    Object3D_Array     *models;
    struct StaticActor *next;
    struct StaticActor *nextWithSound;
    struct StaticActor *nextMoving;
    s16                 segment;
    s16                 number;
} StaticActor;

#define STATIC_MIRRORED  0x01
#define STATIC_BACKLIT   0x04
#define STATIC_PINGPONG  0x08

enum {
    STATIC_SPIN_Z  = 1,
    STATIC_SPIN_X  = 2,
    STATIC_SPIN_Y  = 3,
    STATIC_SWING_Z = 4,
    STATIC_SWING_X = 5,
    STATIC_SWING_Y = 6
};

typedef struct {
    s32 number;
    u8  type;
    f32 position[3];
    s16 angleX;
    s16 angleY;
    s16 angleZ;
    s16 speed;
    s16 limit;
    s16 scaleX;
    s16 scaleY;
    s16 scaleZ;
    s16 zoneWidth;
    s16 zoneDepth;
    s16 offsetX;
    s16 offsetZ;
    s8  flags;
    s8  motion;
    s16 sound;
    s16 colorMin[3];
    s16 colorMax[3];
    s16 frameRate;
} StaticActorDef;

extern struct StaticActorLists {
    StaticActor *moving;
    StaticActor *withSound;
    StaticActor *inZones;
    StaticActor *bySegment[256];
    MemPool     *pool;
} gSAlist;

extern s32 gSimuTick;
extern s32 gGameTickLastFrameDuration;
extern s32 gNbStaticActor;
extern s32 gNb1PlayerOnlyStaticActor;
extern u8  gSkipSecondViewPort;
extern u8  gSplitScreen;

void Mem_set(void *dst, s32 value, s32 size);
void Mem_cpy(void *dst, const void *src, s32 size);
f32  fmodf(f32 x, f32 y);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
void Object_Init(void *object, Object3D *model, s32 flags);
s32  UAudio_AddTravelSound(u16 sound, Vec4 *position, f32 a, f32 b);
void UAudio_ChangeTravelSound(Vec4 *position, s32 handle, f32 a, f32 b);
void VM_vAddObjectToCurrentViewportObjectsList(void *object, s32 arg);

#ifdef __MWERKS__
static inline void Mat_ScaleColumns(void *m, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        lqc2 vf10, 0(m)
        vmul.xyzw vf12, vf10, vf9
        lqc2 vf11, 0x10(m)
        sqc2 vf12, 0(m)
        vmul.xyzw vf13, vf11, vf9
        lqc2 vf10, 0x20(m)
        sqc2 vf13, 0x10(m)
        vmul.xyzw vf12, vf10, vf9
        lqc2 vf11, 0x30(m)
        sqc2 vf12, 0x20(m)
        vmul.xyzw vf12, vf11, vf9
        sqc2 vf12, 0x30(m)
        .set reorder
    }
}
#else
static inline void Mat_ScaleColumns(void *m, const void *v)
{
    f32 *o = m;
    const f32 *p = v;
    s32 i;

    for (i = 0; i < 16; i++) {
        o[i] *= p[i % 4];
    }
}
#endif

#define STATIC_SWING(angle, limit) \
    angle = fmodf(angle, 2.0f * limit); \
    limit = angle > limit ? 2.0f * limit - angle : angle

void ActStat_InitModule(void)
{
    gSAlist.moving = NULL;
    gSAlist.withSound = NULL;
    gSAlist.inZones = NULL;
    Mem_set(gSAlist.bySegment, 0, sizeof(gSAlist.bySegment));
    gSAlist.pool = CreateMemPoolFunc(400, 400, 2);
}

void ActStat_CloseModule(void)
{
    StaticActor *actor;

    for (actor = gSAlist.withSound; actor; actor = actor->nextWithSound) {
        if (actor->soundHandle >= 0) {
            UAudio_DelTravelSound(actor->soundHandle);
        }
    }
    DeleteMemPool(gSAlist.pool);
#ifdef VERSION_RELEASE
    gSAlist.pool = NULL;
#endif
}

STATIC f32 ActStat_ComputeScaleFactor(s32 scale)
{
    f32 range;

    if (scale < 0) {
        range = 0.000244140625f * (f32)(-scale * 2);
        return 1.0f + range * (Misc_Rand2Float() - 0.5f);
    }
    return 0.000244140625f * scale;
}

STATIC f32 ActStat_ComputeAngle(s32 angle)
{
    if (angle < 0) {
        return 2.0f * PI * Misc_Rand2Float();
    }
    return PI / 180.0f * (0.0625f * angle);
}

s32 ActStat_GetActorNumber(void)
{
    return gSAlist.pool->count - gSAlist.pool->numFree;
}

static inline void Color_Random(f32 *color, f32 *low, f32 *high)
{
    f32 random;
    s32 i;

    for (i = 0; i <= 3; i++) {
        random = Misc_Rand2Float();
        color[i] = low[i] + random * (high[i] - low[i]);
    }
}

STATIC void ActStat_CreateStaticActor(StaticActorDef *def, Object3D *model, Object3D_Array *models)
{
    StaticActor *actor;
    Vec4 *color0;
    f32 scaleX, scaleY, scaleZ;
    f32 halfWidth, halfDepth;
    f32 ground;
    TrkPoly *poly;
    s32 segment;
    f32 colorMin[4];
    f32 colorMax[4];
    f32 color[4];
    Object3D *object;

    actor = AllocPoolMem(gSAlist.pool);
    if (!actor) {
        return;
    }
    if (models) {
        model = models->entries[0].object;
    }
    actor->models = models;
    Object_Init(&actor->object, model, 0);
    actor->frameRate = 0.001953125f * def->frameRate / 1200.0f;
    actor->frame = 0.0f;
    actor->number = def->number;
    actor->flags = def->flags;
    scaleX = actor->scaleX = ActStat_ComputeScaleFactor(def->scaleX);
    scaleY = actor->scaleY = ActStat_ComputeScaleFactor(def->scaleY);
    scaleZ = actor->scaleZ = ActStat_ComputeScaleFactor(def->scaleZ);
    if (actor->flags & STATIC_MIRRORED) {
        actor->scaleX = -actor->scaleX;
    }
    actor->object.lightEnv = &actor->lighting;
    TrkInfo_InitLightingEnv(actor->object.lightEnv);
    if (scaleY < scaleZ) {
        scaleY = scaleZ;
    }
    if (scaleY < scaleX) {
        scaleY = scaleX;
    }
    actor->object.flags |= 2;
    actor->object.scale = scaleY;
    actor->angleX = ActStat_ComputeAngle(def->angleX);
    actor->angleY = ActStat_ComputeAngle(def->angleY);
    actor->angleZ = ActStat_ComputeAngle(def->angleZ);
    if (def->zoneWidth && def->zoneDepth) {
        halfWidth = 0.5f * (0.0625f * def->zoneWidth);
        halfDepth = 0.5f * (0.0625f * def->zoneDepth);
        actor->object.matrix.row[3].x = def->position[0] + 0.0625f * def->offsetX;
        actor->object.matrix.row[3].y = def->position[1];
        actor->object.matrix.row[3].z = def->position[2] + 0.0625f * def->offsetZ;
        actor->minX = def->position[0] - halfWidth;
        actor->maxX = def->position[0] + halfWidth;
        actor->minZ = def->position[2] - halfDepth;
        actor->maxZ = def->position[2] + halfDepth;
        actor->next = gSAlist.inZones;
        gSAlist.inZones = actor;
        actor->segment = -1;
    } else {
        actor->object.matrix.row[3].x = def->position[0];
        actor->object.matrix.row[3].y = def->position[1];
        actor->object.matrix.row[3].z = def->position[2];
        segment = TrkInfo_FindClosestSegmentIndex(&actor->object.matrix.row[3]);
        actor->next = gSAlist.bySegment[segment];
        gSAlist.bySegment[segment] = actor;
        actor->segment = segment;
    }
    poly = NULL;
    ground = TrkInfo_GetTerrainInfoFunc(&poly, &actor->object.matrix.row[3], NULL, "UActStat.c", 335);
    if (actor->object.matrix.row[3].y == 0.0f && ground != NO_GROUND) {
        actor->object.matrix.row[3].y = ground + actor->object.model->boxMax.v[1] - actor->object.model->boxMin.v[1];
    }
    if (ground != NO_GROUND) {
        TrkInfo_ComputeLightingEnvironment(&actor->object, poly, 0);
    } else {
        Mem_cpy(&actor->lighting, &gDefaultLightEnv, sizeof(LightingEnv));
    }
    if (actor->flags & STATIC_BACKLIT) {
        if (actor->lighting.numLights == 1) {
            actor->lighting.numLights = 2;
        }
        Vec_Scale(&actor->lighting.directions[1], &actor->lighting.directions[0], -1.0f);
        color0 = &actor->lighting.colors.row[0];
        Vec_Scale(color0, color0, 0.7f);
        CopyQuad(&actor->lighting.colors.row[1], color0);
        color0 = &actor->lighting.colors.row[LIGHT_AMBIENT];
        Vec_Scale3(color0, color0, 1.75f);
    }
    actor->sound = def->sound;
    actor->soundHandle = -1;
    if (def->sound) {
        actor->nextWithSound = gSAlist.withSound;
        actor->sound = def->sound;
        gSAlist.withSound = actor;
    } else {
        actor->nextWithSound = NULL;
    }
    actor->speed = PI / 180.0f / 1200.0f * (0.0625f * def->speed);
    actor->limit = PI / 180.0f * (0.0625f * def->limit);
    actor->motion = def->motion;
    if (actor->motion || models) {
        actor->nextMoving = gSAlist.moving;
        gSAlist.moving = actor;
    } else {
        actor->nextMoving = NULL;
    }
    mat44flt_EulerAngles(actor->angleX, actor->angleZ, actor->angleY, &actor->object.matrix);
    Vec_Scale(&actor->object.matrix.row[0], &actor->object.matrix.row[0], actor->scaleX);
    Vec_Scale(&actor->object.matrix.row[1], &actor->object.matrix.row[1], actor->scaleY);
    Vec_Scale(&actor->object.matrix.row[2], &actor->object.matrix.row[2], actor->scaleZ);
    colorMin[0] = 0.000244140625f * def->colorMin[0];
    colorMin[1] = 0.000244140625f * def->colorMin[1];
    colorMin[2] = 0.000244140625f * def->colorMin[2];
    colorMin[3] = 0.0f;
    colorMax[0] = 0.000244140625f * def->colorMax[0];
    colorMax[1] = 0.000244140625f * def->colorMax[1];
    colorMax[2] = 0.000244140625f * def->colorMax[2];
    colorMax[3] = 0.0f;
    Color_Random(color, colorMin, colorMax);
    Mat_ScaleColumns(&actor->lighting.colors, color);
    actor->lighting.colors.row[LIGHT_AMBIENT].w = 1.0f;
    if (actor->scaleX != 1.0f || actor->scaleY != 1.0f || actor->scaleZ != 1.0f) {
        actor->lighting.scaled = 1;
        actor->lighting.invScale.x = 1.0f / actor->scaleX;
        actor->lighting.invScale.y = 1.0f / actor->scaleY;
        actor->lighting.invScale.z = 1.0f / actor->scaleZ;
    }
    if (!actor->motion) {
        TrkInfo_FreezeLightingEnvironment(&actor->object);
    }
}

void ActStat_DownloadInstance(Resource *res)
{
    ResChunk *chunk;
    ActorResList *list;
    Resource *model;
    StaticActorDef *def;

    chunk = Resources_GetChunkInBuffer(res->data, res->size, 'aRSL', res->key2);
    list = (ActorResList *)&chunk->id;
    list->count = (chunk->size - sizeof(ResChunk)) / sizeof(ActorResRef);
    model = Resources_Get(list->refs[0].key1, (s32)(void *)list->refs[0].value);
    def = (StaticActorDef *)((u8 *)Resources_GetDataInBuffer(res->data, res->size, 'tACT', res->key2) - 4);
#ifndef VERSION_RELEASE
    gNbStaticActor++;
    if (def->flags & 8) {
        gNb1PlayerOnlyStaticActor++;
    }
#endif
    if (!gSplitScreen || !(def->flags & 2)) {
        if (list->refs[0].key1 == 'o3d ') {
            ActStat_CreateStaticActor(def, model->data, NULL);
        } else {
            ActStat_CreateStaticActor(def, NULL, model->data);
        }
    }
    Circular_MemFreeFunc(res);
}

static inline Vec4 *VM_Eye(s32 viewport)
{
    return &VM_gspCurrentViewportMgr->viewports[viewport].camera->world.row[3];
}

static inline s32 VM_NumUsed(void)
{
    return VM_gspCurrentViewportMgr->numUsed;
}

STATIC void ActStat_HandleTravelSound(void)
{
    StaticActor *actor;
    Vec4 *camera1;
    Vec4 *camera2;
    f32 nearest;
    f32 distance;
    Vec4 squares;

    actor = gSAlist.withSound;
    if (!actor) {
        return;
    }
    camera1 = camera2 = VM_Eye(0);
    if (VM_NumUsed() == 2 && !gSkipSecondViewPort) {
        camera2 = VM_Eye(1);
    }
    nearest = 1600.0f;
    for (; actor; actor = actor->nextWithSound) {
        Vec_SquareDifference(&squares, &actor->object.matrix.row[3], camera1);
        distance = squares.x + squares.y + squares.z;
        if (distance < nearest) {
            nearest = distance;
        }
        if (camera2 != camera1) {
            Vec_SquareDifference(&squares, &actor->object.matrix.row[3], camera2);
            distance = squares.x + squares.y + squares.z;
            if (distance < nearest) {
                nearest = distance;
            }
        }
        if (nearest < 1600.0f) {
            if (actor->soundHandle < 0) {
                actor->soundHandle = (s8)UAudio_AddTravelSound(actor->sound, &actor->object.matrix.row[3], 1.0f, 1.0f);
            } else {
                UAudio_ChangeTravelSound(&actor->object.matrix.row[3], actor->soundHandle, 1.0f, 1.0f);
            }
            nearest = 1600.0f;
        } else if (actor->soundHandle >= 0) {
            UAudio_DelTravelSound(actor->soundHandle);
            actor->soundHandle = -1;
        }
    }
}

void ActStat_SimulateAll(void)
{
    StaticActor *actor;
    f32 time;
    f32 elapsed;
    f32 angle;
    f32 x, z, y;
    f32 frame;
    s32 count;
    s32 last;
    s32 index;

    time = gSimuTick;
    elapsed = gGameTickLastFrameDuration;
    actor = gSAlist.moving;
    if (gGameTickLastFrameDuration > 120) {
        elapsed = 120.0f;
    } else if (gGameTickLastFrameDuration < 0) {
        elapsed = 0.0f;
    }
    for (; actor; actor = actor->nextMoving) {
        if (actor->motion) {
            angle = time * actor->speed;
            x = 0.0f;
            z = 0.0f;
            y = 0.0f;
            switch (actor->motion) {
            case STATIC_SPIN_Z:
                z = angle;
                break;
            case STATIC_SPIN_X:
                x = angle;
                break;
            case STATIC_SPIN_Y:
                y = angle;
                break;
            case STATIC_SWING_Z:
                z = actor->limit;
                STATIC_SWING(angle, z);
                break;
            case STATIC_SWING_X:
                x = actor->limit;
                STATIC_SWING(angle, x);
                break;
            case STATIC_SWING_Y:
                y = actor->limit;
                STATIC_SWING(angle, y);
                break;
            }
            mat44flt_EulerAngles(actor->angleX + x, actor->angleZ + z, actor->angleY + y, &actor->object.matrix);
            Vec_Scale(&actor->object.matrix.row[0], &actor->object.matrix.row[0], actor->scaleX);
            Vec_Scale(&actor->object.matrix.row[1], &actor->object.matrix.row[1], actor->scaleY);
            Vec_Scale(&actor->object.matrix.row[2], &actor->object.matrix.row[2], actor->scaleZ);
        }
        if (actor->models) {
            count = actor->models->count;
            frame = actor->frameRate * elapsed;
            frame += actor->frame;
            index = FloatToInt(frame);
            if (actor->flags & STATIC_PINGPONG) {
                last = count * 2 - 1;
                if (index >= last) {
                    index -= last;
                    frame -= last;
                }
                if (index >= count) {
                    index = last - index;
                }
                actor->object.model = actor->models->entries[index].object;
            } else if (FloatToInt(frame) >= count) {
                index -= count;
                frame -= count;
            }
            actor->frame = frame;
            actor->object.model = actor->models->entries[index].object;
        }
    }
    ActStat_HandleTravelSound();
}

void ActStat_RenderActorOnSegment(s32 segment)
{
    StaticActor *actor;

    for (actor = gSAlist.bySegment[segment]; actor; actor = actor->next) {
        VM_vAddObjectToCurrentViewportObjectsList(&actor->object, -1);
    }
}

void ActStat_RenderActorInZone(Vec4 *position)
{
    StaticActor *actor;
    f32 x = position->x;
    f32 z = position->z;

    for (actor = gSAlist.inZones; actor; actor = actor->next) {
        if (actor->minX <= x && x <= actor->maxX && actor->minZ <= z && z <= actor->maxZ) {
            VM_vAddObjectToCurrentViewportObjectsList(&actor->object, -1);
        }
    }
}

GLOBAL(struct StaticActorLists gSAlist);
