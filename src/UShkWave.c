/*
 * This file controls the shock waves of explosions and hard hits. A shock wave is a ring that
 * becomes larger and follows the ground. The module pushes the vehicles and the scenery that
 * the ring touches, and it decreases their life. It also adds dust particles to the ring and
 * draws the ring. The other modules add a shock wave, and the module removes it when it is at
 * its maximum radius.
 */

#include "types.h"
#include "lldisst.h"
#include "lllist.h"
#include "ps2hw.h"
#include "ucirc.h"
#include "umath.h"
#include "umisc.h"
#include "uparticl.h"
#include "uphyobj.h"
#include "usfx.h"
#include "utrkinfo.h"
#include "utumbler.h"
#include "uvupkt.h"
#include "ucamera.h"
#include "vu0extra.h"

#define SHOCKWAVE_SEGMENTS 40
#define SHOCKWAVE_POINTS   3
#define SHOCKWAVE_VERTICES ((SHOCKWAVE_SEGMENTS + 1) * SHOCKWAVE_POINTS)

typedef struct Shockwave {
    struct Shockwave *next;
    s32 flags;
    Mat44 matrix;
    Vec4 velocity;
    f32 width;
    f32 radius;
    f32 speed;
    f32 height;
    f32 heightSpeed;
    u8 unk_074[4];
    f32 unk_078;
    u8 unk_07C[4];
    u32 red;
    u32 green;
    u32 blue;
    u8 unk_08C[4];
    f32 alpha;
    f32 alphaSpeed;
    f32 maxRadius;
    Vec4 *vertices;
    VP_Color *colors;
    TrkPoly *poly;
    f32 ground[SHOCKWAVE_SEGMENTS];
    TrkPoly *polys[SHOCKWAVE_SEGMENTS];
    ParticleSystem *dust;
    f32 dustTimer;
    f32 dustPeriod;
    f32 dustSpread;
    u16 number;
#ifdef VERSION_RELEASE
    u8 team;
#endif
    s32 unk_1FC;
    f32 force;
    u8 unk_204[0xC];
} Shockwave;
ASSERT_SIZE(Shockwave, 0x210);

extern struct Shockwave *gShockwaveList;
extern Camera *gpCurrentCamera;

void Shockwave_KillAllSystems(void);

Shockwave *Shockwave_Create(ShockwaveInit *init)
{
    VP_Color edge __attribute__((aligned(16)));
    ParticleSystemInit dust;
    Shockwave *wave;
    f32 ground;
    s32 i;

    wave = Circular_MemAllocFunc(sizeof(Shockwave), 2, OBJECT_ALIGN);
    if (!wave) {
        return NULL;
    }
    wave->vertices = Circular_MemAllocFunc(SHOCKWAVE_VERTICES * sizeof(Vec4), 2, OBJECT_ALIGN);
    if (!wave->vertices) {
        Circular_MemFreeFunc(wave);
        return NULL;
    }
    wave->colors = Circular_MemAllocFunc(SHOCKWAVE_VERTICES * sizeof(VP_Color), 2, OBJECT_ALIGN);
    if (!wave->colors) {
        Circular_MemFreeFunc(wave->vertices);
        Circular_MemFreeFunc(wave);
        return NULL;
    }
    wave->flags = init->flags;
#ifdef VERSION_RELEASE
    wave->team = init->team;
#endif
    wave->number = init->number;
    if (init->vehicle) {
        CopyQuad(&wave->velocity, &((PhysicalObject *)init->vehicle)->body->velocity);
    } else {
        ClearQuad(&wave->velocity);
    }
    wave->force = init->force;
    wave->width = init->width;
    wave->radius = init->radius;
    wave->speed = init->speed;
    wave->height = init->height;
    wave->heightSpeed = init->heightSpeed;
    wave->maxRadius = init->maxRadius;
    wave->red = (u32)(255.0f * init->red);
    wave->green = (u32)(255.0f * init->green);
    wave->blue = (u32)(255.0f * init->blue);
    wave->alpha = init->alpha;
    wave->poly = NULL;
    wave->unk_1FC = init->unk_24;
    wave->unk_078 = 0.5f * wave->speed / wave->width;
    wave->alphaSpeed = -(wave->alpha * wave->speed) / (wave->maxRadius - wave->radius);
    Mat_SetIdentity(&wave->matrix);
    if (init->vehicle) {
        Vec_Add(&wave->matrix.row[3], &((PhysicalObject *)init->vehicle)->body->matrix.row[3], &init->position);
        wave->matrix.row[3].w = 1.0f;
    } else {
        CopyQuad(&wave->matrix.row[3], &init->position);
    }
    edge.r = edge.g = edge.a = 0;
    edge.b = 1;
    for (i = 0; i < SHOCKWAVE_SEGMENTS + 1; i++) {
        wave->colors[i * 3].r = edge.r;
        wave->colors[i * 3].g = edge.g;
        wave->colors[i * 3].b = edge.b;
        wave->colors[i * 3].a = edge.a;
        wave->colors[i * 3 + 1].r = FloatToInt(255.0f * init->red);
        wave->colors[i * 3 + 1].g = FloatToInt(255.0f * init->green);
        wave->colors[i * 3 + 1].b = FloatToInt(255.0f * init->blue) | 1;
        wave->colors[i * 3 + 1].a = 255;
        wave->colors[i * 3 + 2].r = edge.r;
        wave->colors[i * 3 + 2].g = edge.g;
        wave->colors[i * 3 + 2].b = edge.b;
        wave->colors[i * 3 + 2].a = edge.a;
    }
    if (wave->flags & SHOCKWAVE_ON_GROUND) {
        ground = TrkInfo_GetTerrainInfoFunc(&wave->poly, &wave->matrix.row[3], NULL, "UShkWave.c", 97);
        if (wave->matrix.row[3].y - ground > 0.375f && !(wave->flags & SHOCKWAVE_ABOVE_GROUND)) {
            wave->flags &= ~SHOCKWAVE_ON_GROUND;
        } else {
            if (wave->poly) {
                wave->matrix.row[3].y = ground;
            }
            for (i = 0; i < SHOCKWAVE_SEGMENTS; i++) {
                wave->ground[i] = wave->matrix.row[3].y;
                wave->polys[i] = NULL;
            }
        }
    }
    if (wave->flags & SHOCKWAVE_DUST) {
        ParticleSystemInit_SetupShockwaveDustBehavior(&dust);
        CopyQuad(&dust.position, &init->position);
        /*
         * BUG (release and prototype): If no camera sees the center of the wave, the dust system refuses all
         * particles. The game removes this system only after it gets a particle. Thus the system of an unseen ice
         * explosion keeps its memory until the race ends.
         */
        wave->dust = ParticleSystem_AddParticleSystem(&dust);
        wave->dustSpread = 0.5f;
        wave->dustTimer = 0.0f;
        wave->dustPeriod = wave->dustSpread / wave->speed;
    } else {
        wave->dust = NULL;
    }
    wave->next = NULL;
    return wave;
}

STATIC void Shockwave_Destroy(Shockwave *system)
{
    if (system->colors) {
        Circular_MemFreeFunc(system->colors);
    }
    if (system->vertices) {
        Circular_MemFreeFunc(system->vertices);
    }
    Circular_MemFreeFunc(system);
}

#ifdef __MWERKS__
static inline void Vec_AddR(const void *b, const void *a, void *d)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vadd.xyzw vf10, vf9, vf10
        sqc2 vf10, 0(d)
        .set reorder
    }
}
#else
#define Vec_AddR(b, a, d) Vec_Add(d, b, a)
#endif

STATIC void Shockwave_Simulate(Shockwave *wave, f32 dt)
{
    Vec4 point;
    Vec4 step;
    f32 sin;
    Vec4 up;
    Vec4 move;
    Vec4 still;
    Vec4 position;
    Vec4 direction;
    Vec4 force;
    Vec4 torque;
    Vec4 probe;
    s32 i;
    PhysicalObject *object;
    Actor *actor;
    f32 *table;
    f32 angleStep;
    f32 angle;
    f32 halfWidth;
    f32 phase;
    f32 half;
    f32 inner;
    f32 distance;
    f32 height;
    f32 scale;
    f32 ratio;
    f32 cos;
    f32 y;
    f32 size;
    s32 index;
    s32 j;
    s32 k;

    angleStep = 2.0f * PI / SHOCKWAVE_SEGMENTS;
    angle = 0.0f;
    Vec_Scale(&move, &wave->velocity, dt);
    Vec_Add(&wave->matrix.row[3], &move, &wave->matrix.row[3]);
    if (wave->flags & SHOCKWAVE_STARTED && wave->dust) {
        wave->dustTimer -= dt;
        if (wave->dustTimer <= 0.0f) {
            wave->dustTimer = wave->dustPeriod;
            ClearQuad(&still);
            for (i = 0; i < SHOCKWAVE_SEGMENTS; i++) {
                CopyQuad(&position, &wave->vertices[i * 3]);
                position.x += wave->dustSpread * (1.0f - 2.0f * Misc_Rand2Float());
                position.z += wave->dustSpread * (1.0f - 2.0f * Misc_Rand2Float());
                ParticleSystem_AddParticle(wave->dust, 33, &position, &still);
            }
        }
    }
    if (wave->force > 0.0f) {
        actor = Kernel_ReturnActorList();
        halfWidth = wave->width / 2.0f;
        for (; actor; actor = actor->next) {
#ifdef VERSION_RELEASE
            /*
             * BUG (release only): An explosion without an owner has team 0xFF. Objects without a team also have team
             * 0xFF, thus this test ignores them. The explosion of an old mine or of an explosive object does not push
             * or damage the scenery. The prototype has no team test.
             */
            if (actor->number == wave->number || actor->team == wave->team ||
                (actor->type == ACTOR_SIMPLE_GROUND && ((GroundActor *)actor)->groundFlags & GROUND_NO_SHOCKWAVE)) {
#else
            if (actor->number == wave->number || (actor->type == ACTOR_SIMPLE_GROUND && ((GroundActor *)actor)->groundFlags & GROUND_NO_SHOCKWAVE)) {
#endif
                continue;
            }
            object = (PhysicalObject *)actor->vehicle;
            if (object && !(object->body->flags & PHYSICS_FIXED) && !(object->flags & OBJECT_SHOCKED) &&
                !(object->flags & OBJECT_VEHICLE && ((Vehicle *)object)->powerups & VEHICLE_POWERUP_INVINCIBLE)) {
                Vec_Sub(&direction, &wave->matrix.row[3], &object->body->matrix.row[3]);
                distance = Vec_Length(&direction);
                if (distance > 0.000001f) {
                    Vec_Scale(&direction, &direction, 1.0f / distance);
                }
                size = object->collision->radius;
                if (distance < size + (wave->radius + halfWidth)) {
                    if (object->body->matrix.row[3].y + size >= wave->matrix.row[3].y &&
                        object->body->matrix.row[3].y - size < 0.125f + (wave->matrix.row[3].y + wave->height)) {
                        if (distance < 0.1875f) {
                            force.x = force.z = force.w = 0.0f;
                            force.y = 10944.687f * wave->force;
                        } else {
                            Vec_Scale(&force, &direction, 7296.4575f * wave->force);
                            force.y += 5472.3433f * wave->force;
                        }
                        if (force.y > 10944.687f) {
                            force.y = 10944.687f;
                        }
                        scale = object->body->mass / 1541.0f;
                        if (object->body->mass < 1541.0f) {
                            ratio = 1541.0f / object->body->mass;
                            if (ratio > 2.0f) {
                                scale *= 2.0f;
                            } else {
                                scale *= ratio;
                            }
                        }
                        Vec_ScaleTo(&force, &force, scale);
                        Physics_AddForce(object->body, &force);
                        if (distance < 0.1875f) {
                            Vec_Scale(&torque, &object->body->matrix.row[0], 0.0625f * (10944.687f * wave->force));
                        } else {
                            torque.x = 0.125f * force.z;
                            torque.z = 0.125f * -force.x;
                            torque.y = torque.w = 0.0f;
                        }
                        Vec_AddTo(&object->body->torque, &object->body->torque, &torque);
                        if (wave->force > 0.25f) {
                            object->flags |= OBJECT_TIPPED | OBJECT_SHOCKED;
                            if (!(actor->flags & ACTOR_FLAG_INDESTRUCTIBLE)) {
                                actor->life--;
                            }
                        }
                    }
                }
            } else if (actor->type == ACTOR_SIMPLE_GROUND) {
                Vec_Sub(&direction, &wave->matrix.row[3], &actor->position);
                distance = Vec_Length(&direction);
                if (distance > 0.000001f) {
                    Vec_Scale(&direction, &direction, 1.0f / distance);
                }
                if (distance < actor->radius + (wave->radius + halfWidth)) {
                    if (((GroundActor *)actor)->bouncerKind >= 0) {
                        actor->cmd(ACTOR_CMD_COLLISION, actor, NULL, NULL);
                    }
                    if (!(actor->flags & ACTOR_FLAG_INDESTRUCTIBLE)) {
                        actor->life--;
                    }
                }
            }
        }
    }
    wave->radius += wave->speed * dt;
    if (wave->radius > wave->maxRadius) {
        wave->flags |= SHOCKWAVE_DESTROY;
        return;
    }
    wave->height += wave->heightSpeed * dt;
    wave->alpha += wave->alphaSpeed * dt;
    halfWidth = wave->width / 2.0f;
    step.w = point.w = 0.0f;
    half = PI;
    step.y = point.y = 0.0f;
    /*
     * PROBABLE BUG (release and prototype): This calculation uses the height of the wave, but the collision test uses
     * half of the width. Thus the game draws the ring a small distance outside the area that pushes objects.
     */
    ratio = wave->height / 2.0f;
    inner = wave->radius - ratio;
    up.y = up.w = 1.0f;
    for (i = 0; i < SHOCKWAVE_SEGMENTS; i++) {
        table = MA_fpSinTable_g;
        index = FloatToInt(ANGLE_UNITS * angle);
        phase = -PI / 2.0f;
        sin = table[index & 0x3FFF];
        cos = table[(index + 0x1000) & 0x3FFF];
        point.x = cos * inner;
        point.z = sin * inner;
        step.x = cos * halfWidth;
        step.z = sin * halfWidth;
        if (wave->flags & SHOCKWAVE_ON_GROUND) {
            probe.x = wave->matrix.row[3].x + point.x + step.x;
            probe.z = wave->matrix.row[3].z + point.z + step.z;
            height = TrkInfo_GetTerrainInfoFunc(&wave->polys[i], &probe, NULL, "UShkWave.c", 309);
            if (wave->polys[i]) {
                wave->ground[i] = height;
                if (wave->flags & SHOCKWAVE_ABOVE_GROUND) {
                    wave->ground[i] += 0.125f;
                }
            } else {
                height = wave->ground[i];
            }
            for (j = 0; j < SHOCKWAVE_POINTS; j++) {
                k = j + i * 3;
                if (j == 1) {
                    wave->vertices[k].y = wave->height + height;
                } else {
                    wave->vertices[k].y = height;
                }
                wave->vertices[k].x = wave->matrix.row[3].x + point.x;
                wave->vertices[k].z = wave->matrix.row[3].z + point.z;
                wave->vertices[k].w = 1.0f;
                point.x += step.x;
                point.z += step.z;
                phase += half;
            }
        } else {
            for (j = 0; j < SHOCKWAVE_POINTS; j++) {
                if (j == 1) {
                    point.y = wave->height;
                } else {
                    point.y = 0.0f;
                }
                Vec_AddR(&point, &wave->matrix.row[3], &wave->vertices[j + i * 3]);
                point.x += step.x;
                point.z += step.z;
                phase += half;
            }
        }
        angle += angleStep;
    }
    for (j = 0; j < SHOCKWAVE_POINTS; j++) {
        CopyQuadTo(&wave->vertices[0], &wave->vertices[SHOCKWAVE_SEGMENTS * 3]);
        CopyQuadTo(&wave->vertices[1], &wave->vertices[SHOCKWAVE_SEGMENTS * 3 + 1]);
        CopyQuadTo(&wave->vertices[2], &wave->vertices[SHOCKWAVE_SEGMENTS * 3 + 2]);
    }
    wave->flags |= SHOCKWAVE_STARTED;
}

STATIC void Shockwave_Render(Shockwave *system)
{
    VP_ColorSequence sequence;
    s32 i;
    VP_VUPacketMgr *mgr;
    Camera *camera;
    s32 alpha;

    camera = gpCurrentCamera;
    mgr = VP_spCurrentVUPacketMgr_g;
    Camera_SetupTransformation(NULL, NULL);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
    DS_SetTest(TEST_Z(2));
    if (system->flags & SHOCKWAVE_SUBTRACT) {
        alpha = FloatToInt(255.0f * system->alpha);
        DS_SetAlpha((s64)alpha << 32 | ALPHA_SUBTRACT);
    } else {
        alpha = FloatToInt(255.0f * system->alpha);
        DS_SetAlpha((s64)alpha << 32 | ALPHA_ABCD(0, 2, 2, 1));
    }
    DS_SetVuProgram(VU_PRELIT);
    DS_SetNoClip(0);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_SetZMask(1);
    DS_vAddChangingStates();
    DS_FlushStates();
    VP_SetFormat(mgr, 2, &spVUPacketFormats_g[2]);
    mgr->format->initDataSequence((VP_DataSequence *)&sequence);
    sequence.count = (SHOCKWAVE_SEGMENTS + 1) * 2;
    sequence.vertexSkip = SHOCKWAVE_POINTS - 1;
    sequence.colorSkip = SHOCKWAVE_POINTS - 1;
    sequence.vertices = system->vertices;
    sequence.colors = system->colors;
    for (i = 0; i < SHOCKWAVE_POINTS - 1; i++) {
        sequence.firstVertex = i;
        sequence.firstColor = i;
        mgr->format->addDataSequence((VP_DataSequence *)&sequence);
        VP_vFlushCurrentVUData();
    }
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void *Shockwave_Add(ShockwaveInit *init)
{
    Shockwave *wave = Shockwave_Create(init);

    if (wave) {
        if (gShockwaveList) {
            wave->next = gShockwaveList;
        }
        gShockwaveList = wave;
    }
    return wave;
}

STATIC void Shockwave_KillDeadSystems(void)
{
    Shockwave *next;
    Shockwave *previous = NULL;
    Shockwave *system = gShockwaveList;

    while (system) {
        next = system->next;
        if (system->flags & SHOCKWAVE_DESTROY) {
            if (previous) {
                previous->next = next;
            } else {
                gShockwaveList = next;
            }
            Shockwave_Destroy(system);
        } else {
            previous = system;
        }
        system = next;
    }
}

void Shockwave_SimulateAll(f32 dt)
{
    Shockwave *system;

    for (system = gShockwaveList; system; system = system->next) {
        Shockwave_Simulate(system, dt);
    }
    Shockwave_KillDeadSystems();
}

void Shockwave_RenderAll(void)
{
    Shockwave *system;

    for (system = gShockwaveList; system; system = system->next) {
        Shockwave_Render(system);
    }
}

void Shockwave_KillAllSystems(void)
{
    Shockwave *system = gShockwaveList;

    while (system) {
        Shockwave *next = system->next;

        Shockwave_Destroy(system);
        system = next;
    }
    gShockwaveList = NULL;
}

void Shockwave_InitModule(void)
{
    gShockwaveList = NULL;
}

void Shockwave_CloseModule(void)
{
    Shockwave_KillAllSystems();
}

GLOBAL(struct Shockwave *gShockwaveList);
