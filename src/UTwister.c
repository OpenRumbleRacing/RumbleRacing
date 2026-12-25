/*
 * This file controls the twister, which is a power-up effect. Only one twister can exist at
 * a time. The twister moves at random near its start position, and it pushes and lifts the
 * vehicles that are near it. The file also makes the dust and the debris of the twister, and
 * it changes the sky while the twister is active. It draws the funnel as a curved tube with
 * a texture.
 */

#include "types.h"
#include "utumbler.h"

#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "lltexgrp.h"
#include "ucirc.h"
#include "ukernel.h"
#include "umath.h"
#include "umisc.h"
#include "uobject3d.h"
#include "uparticl.h"
#include "ures.h"
#include "utrkinfo.h"
#include "uvupkt.h"
#include "vu0.h"
#include "ucamera.h"
#include "uphyobj.h"
#include "usfx.h"
#include "utwister.h"

void Object_Init(void *object, Object3D *model, s32 flags);
void Object_vAddObjectAloneToDisplayList(Object *self, Camera *camera);

#define TWISTER_SEGMENTS 7

#define TWISTER_RINGS 16

#define LBF_TO_N 4.448f

Twister *gpTwister;
static f32 gUOffset;
static s32 iLastTwisterRenderedBuffer;
static u8 *xpLastTwisterRenderedBuffer;
static s32 iTwisterRenderBufferDataSize;
static f32 fpSegmentPointsCos_s[TWISTER_SEGMENTS];
static f32 fpSegmentPointsSin_s[TWISTER_SEGMENTS];
static u8 xpTwisterRenderBuffer[2][16000];
static s32 iLastTwisterRenderedFrame = -1;

static Mat44 gM = { {
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { -3.0f, 3.0f, 0.0f, 0.0f },
    { 3.0f, -6.0f, 3.0f, 0.0f },
    { -1.0f, 3.0f, -3.0f, 1.0f },
} };

extern f32 *FA_spCurrentFadeMgr_g;
extern TerrainEffect gTerrainData[];
extern Vec4 gvec4flt_zero;

void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
s32 Stream_GetRandomStreamIndex(s32 a0, s32 a1);
void Stream_RequestPlayBack(s32 index, Actor *actor, s32 a2);

extern Camera *gpCurrentCamera;
extern s32 gFrameIndex;

static inline f32 Degrees(f32 x)
{
    return PI / 180.0f * x;
}

static inline f32 Feet(f32 x)
{
    return 0.3125f * x;
}

#ifdef VERSION_RELEASE
Twister *Twister_Create(Vehicle *owner, u8 team, Vec4 *position, void *model1, void *model2)
#else
Twister *Twister_Create(Vehicle *owner, Vec4 *position, void *model1, void *model2)
#endif
{
    ParticleSystemInit init;
    u32 i;
    ModelResourceList *models1;
    Twister *twister;
    Object3D *model;
    ModelResourceList *models2;

    if (gpTwister) {
        Twister_Destroy(gpTwister);
        gpTwister = NULL;
    }
    twister = Circular_MemAllocFunc(sizeof(Twister), 2, OBJECT_ALIGN);
    if (!twister) {
        return NULL;
    }
    Mat_SetIdentity(&twister->matrix);
    CopyQuad(&twister->home, position);
    CopyQuad(&twister->matrix.row[3], position);
    twister->owner = owner;
    if (twister->owner) {
        twister->owner->flags |= OBJECT_MADE_TWISTER;
    }
#ifdef VERSION_RELEASE
    twister->team = team;
#endif
    for (i = 0; i < TWISTER_PARTS; i++) {
        model = Resources_Get(TAG_O3D, i + 5001)->data;
        OL_vSetElementAndSonsFlags(model->lods[0], OL_USE_CURRENT_LIST, 1);
        Object_Init(&twister->objects[i], model, 0);
        twister->angle[i] = 0.0f;
        twister->objects[i].lod = 0;
    }
    twister->spin[0] = 3.0f * PI;
    twister->spin[1] = PI;
    twister->spin[2] = PI / 2.0f;
    twister->spin[3] = PI / 12.0f;

    ParticleSystemInit_SetupTwisterDustBehavior(&init, 31, &twister->matrix);
    Vec_SetOrigin(&init.position);
    twister->dust = ParticleSystem_AddParticleSystem(&init);
    if (twister->dust) {
        models1 = ModelResourceList_CreateFromGlobals(5050, 5065);
        models2 = ModelResourceList_CreateFromGlobals(5050, 5065);
        if (models1) {
#ifdef VERSION_RELEASE
            {
                f32 coneMin = PI / 8.0f;
                f32 turnSpeed = Degrees(180.0f);

                ParticleSystemInit_SetupTwisterDebriBehavior(Feet(20.0f), coneMin, Degrees(90.0f), &init, 32,
                                                             &twister->matrix, turnSpeed, models1);
            }
#else
            ParticleSystemInit_SetupTwisterDebriBehavior(Feet(20.0f), PI / 8.0f, Degrees(90.0f), &init, 32,
                                                         &twister->matrix, Degrees(180.0f), models1);
#endif
            init.poly = &twister->dust->poly;
            Vec_SetOrigin(&init.position);
            twister->debris1 = ParticleSystem_AddParticleSystem(&init);
            if (!twister->debris1) {
                Circular_MemFreeFunc(models1);
            } else {
                ParticleSystem_AddBurst(twister->debris1, 32, &gvec4flt_zero, 0, 16);
            }
        } else {
            twister->debris1 = NULL;
        }
        /*
         * PROBABLE BUG (release and prototype): If there is no memory for the second model list, debris2 gets no
         * value. The code below then uses this unknown pointer. The first list has an else branch that sets debris1
         * to NULL.
         */
        if (models2) {
            ParticleSystemInit_SetupTwisterDebriBehavior(11.875f, PI / 4.0f, 3.0f * PI / 8.0f, &init, 32,
                                                         &twister->matrix, PI / 2.0f, models2);
            init.poly = &twister->dust->poly;
            Vec_SetOrigin(&init.position);
            twister->debris2 = ParticleSystem_AddParticleSystem(&init);
            if (!twister->debris2) {
                Circular_MemFreeFunc(models2);
            } else {
                ParticleSystem_AddBurst(twister->debris2, 32, &gvec4flt_zero, 0, 24);
            }
        }
    } else {
        twister->debris1 = NULL;
        twister->debris2 = NULL;
    }
    ParticleSystemInit_SetupTwisterParticlesBehavior(&init, -2, &twister->matrix);
    Vec_SetOrigin(&init.position);
    twister->particles = NULL;
    if (twister->debris1) {
        twister->debris1->flags |= PARTICLE_PAUSED;
    }
    if (twister->debris2) {
        twister->debris2->flags |= PARTICLE_PAUSED;
    }
    if (twister->dust) {
        twister->dust->flags |= PARTICLE_PAUSED;
    }
    twister->offset.x = -0.625f;
    twister->offset.y = 0.0f;
    twister->offset.z = 0.0f;
    twister->offset.w = 0.0f;
    twister->height = 7.8125f;
    twister->unk_074 = 2.1875f;
    twister->leash = 1.25f;
    twister->turnTimer = 0.0f;
    twister->rise = 4.6875f;
    ClearQuad(&twister->accel);
    ClearQuad(&twister->velocity);
    twister->lowerTangent = 3.125f;
    twister->upperTangent = 2.5f;
    twister->bottomRadius = 0.3125f;
    twister->topRadius = 2.25f;
    twister->poly = NULL;
    twister->flags = 0;
    twister->bob = 0.0f;
    twister->bobVelocity = 0.0f;
    twister->bobAccel = 0.0f;
    twister->fadeTime = 3.0f;
    gpTwister = twister;
    return twister;
}

void Twister_Destroy(Twister *twister)
{
    if (twister->owner) {
        twister->owner->flags &= ~OBJECT_MADE_TWISTER;
    }
    if (twister->debris1) {
        twister->debris1->flags |= PARTICLE_DESTROY;
    }
    if (twister->debris2) {
        twister->debris2->flags |= PARTICLE_DESTROY;
    }
    if (twister->dust) {
        twister->dust->flags |= PARTICLE_DESTROY;
    }
    if (twister->particles) {
        twister->particles->flags |= PARTICLE_DESTROY;
    }
    Circular_MemFreeFunc(twister);
    gpTwister = NULL;
}

static inline Physics *Vehicle_GetPhysics(Vehicle *vehicle)
{
    return vehicle->body;
}

void Twister_Update(void *self, f32 dt)
{
    Vec4 normal;
    Vec4 move;
    Vec4 gust;
    Vec4 delta;
    Vec4 force;
    Vec4 kick;
    s32 i;
    Vehicle *vehicle;
    Actor *actor;
    TerrainEffect *surface;
    f32 ground;
    f32 length;
    f32 distSq;
    f32 dist;
    f32 rise;
    f32 strength;
    f32 push;
    s32 stream;
    Twister *twister = self;

    if (twister->flags & TWISTER_DYING) {
        f32 scale;

        if (twister->debris1) {
            twister->debris1->flags |= PARTICLE_DESTROY;
            twister->debris1 = NULL;
        }
        if (twister->debris2) {
            twister->debris2->flags |= PARTICLE_DESTROY;
            twister->debris2 = NULL;
        }
        if (twister->dust) {
            /*
             * PROBABLE BUG (release and prototype): The stopping flag lets the particle module free the dust system
             * when it has no more particles. The twister keeps the old pointer. If a high load stopped the dust
             * before the fade, this code can write to free memory.
             */
            twister->dust->timer = 0.0f;
            twister->dust->period = 0.0f;
            twister->dust->flags |= PARTICLE_STOPPING;
        }
        if (self) {
            scale = 1.0f;
        }
        twister->fadeTime -= dt;
        scale = twister->fadeTime / 3.0f;
        twister->alpha = 128.0f * scale;
        twister->bottomRadius = 0.3125f * scale;
        twister->rise = 4.6875f - 4.6875f * scale;
        TrkInfo_SetLowerSkyLayerTranslucencyLevel(0.5f * scale);
        TrkInfo_SetSkyLayersAdditionalRotationSpeed(0.0015f * scale);
        *FA_spCurrentFadeMgr_g = 0.25f * scale;
        if (twister->fadeTime <= 0.0f) {
            TrkInfo_SetLowerSkyLayerTranslucencyLevel(0.0f);
            TrkInfo_SetSkyLayersAdditionalRotationSpeed(0.0f);
            *FA_spCurrentFadeMgr_g = 0.0f;
            Twister_Destroy(twister);
            gpTwister = NULL;
            return;
        }
    }
    if (twister->rise > 0.0f) {
        twister->alpha = 128.0f - 128.0f * (twister->rise / 4.6875f);
    } else {
        twister->alpha = 128;
    }
    gUOffset += 0.5f * (6.0f * dt);
    if (gUOffset > 0.5f) {
        gUOffset = 0.0f;
    }

    if (twister->rise > 0.0f && !(twister->flags & TWISTER_DYING)) {
        f32 scale = 1.0f - twister->rise / 4.6875f;
        TrkInfo_SetLowerSkyLayerTranslucencyLevel(0.5f * scale);
        TrkInfo_SetSkyLayersAdditionalRotationSpeed(0.0015f * scale);
        *FA_spCurrentFadeMgr_g = 0.25f * scale;
        twister->rise -= 1.875f * dt;
        if (twister->rise <= 0.0f) {
            TrkInfo_SetLowerSkyLayerTranslucencyLevel(0.5f);
            TrkInfo_SetSkyLayersAdditionalRotationSpeed(0.0015f);
            *FA_spCurrentFadeMgr_g = 0.25f * scale;
            twister->rise = 0.0f;
            if (twister->debris1) {
                twister->debris1->flags &= ~PARTICLE_PAUSED;
            }
            if (twister->debris2) {
                twister->debris2->flags &= ~PARTICLE_PAUSED;
            }
            if (twister->dust) {
                twister->dust->flags &= ~PARTICLE_PAUSED;
            }
        }
    }

    twister->turnTimer -= dt;
    if ((twister->flags & TWISTER_TURN) || twister->turnTimer <= 0.0f) {
        twister->turnTimer = 2.0f;
        twister->accel.x = 0.625f * (1.0f - 2.0f * Misc_RandFloat());
        twister->accel.z = 0.625f * (1.0f - 2.0f * Misc_RandFloat());
        twister->bobAccel = 0.625f * (1.0f - 2.0f * Misc_RandFloat());
        if (twister->flags & TWISTER_AT_EDGE) {
            if (twister->accel.x * twister->offset.x + twister->accel.z * twister->offset.z > 0.0f) {
                twister->accel.x = -twister->accel.x;
                twister->accel.y = -twister->accel.y;
                twister->accel.z = -twister->accel.z;
                twister->accel.w = -twister->accel.w;
            }
        }
        twister->flags &= ~TWISTER_TURN;
    }

    twister->bobVelocity += twister->bobAccel * dt;
    if (twister->bobVelocity > 0.625f) {
        twister->bobVelocity = 0.625f;
    } else if (twister->bobVelocity < -0.625f) {
        twister->bobVelocity = -0.625f;
    }
    twister->bob += twister->bobVelocity * dt;
    if (twister->bob > 0.625f) {
        twister->bob = 0.625f;
    } else if (twister->bob < -0.625f) {
        twister->bob = -0.625f;
    }
    twister->bobVelocity += twister->bobAccel * dt;

    Vec_Scale(&gust, &twister->accel, dt);
    Vec_Add(&twister->velocity, &gust, &twister->velocity);
    length = Vec_Length(&twister->velocity);
    if (length > 1.25f) {
        Vec_Normalize(&twister->velocity, &twister->velocity);
        Vec_Scale(&twister->velocity, &twister->velocity, 1.25f);
    }
    Vec_Scale(&move, &twister->velocity, dt);
    Vec_Add(&twister->offset, &move, &twister->offset);
    length = Vec_Length(&twister->offset);
    if (length > twister->leash) {
        Vec_Normalize(&twister->offset, &twister->offset);
        Vec_Scale(&twister->offset, &twister->offset, twister->leash);
    }
    if (length > 0.75f * twister->leash) {
        twister->flags |= TWISTER_AT_EDGE;
        if (twister->accel.x * twister->offset.x + twister->accel.z * twister->offset.z > 0.0f) {
            twister->flags |= TWISTER_TURN;
        }
    } else {
        twister->flags &= ~TWISTER_AT_EDGE;
    }

    Vec_Add(&twister->matrix.row[3], &twister->offset, &twister->home);
    ground = TrkInfo_GetTerrainInfoFunc(&twister->poly, &twister->matrix.row[3], &normal, "UTwister.c", 342);
    normal.w = 0.0f;
    if (twister->poly) {
        twister->surface = twister->poly ? twister->poly->surface : 0;
        surface = twister->surface >= 20 ? NULL : &gTerrainData[twister->surface];
        if (twister->particles) {
            twister->particles->kind = surface->particleKind;
        }
    } else if (twister->particles) {
        twister->particles->kind = -2;
    }
    if (twister->poly) {
        twister->matrix.row[3].y = ground;
    }
    twister->matrix.row[3].y += twister->rise;
    CopyQuad(&twister->top, &twister->home);
    twister->top.y += twister->height;
    for (i = 0; i < TWISTER_PARTS; i++) {
        twister->angle[i] += twister->spin[i] * dt;
        mat44flt_EulerAngles(twister->angle[i], 0.0f, 0.0f, &twister->objects[i].matrix);
        CopyQuad(&twister->objects[i].matrix.row[3], &twister->top);
    }

    for (actor = Kernel_ReturnActorList(); actor; actor = actor->next) {
#ifdef VERSION_RELEASE
        if (twister->team == actor->team) {
            continue;
        }
#endif
        if (actor->type == ACTOR_SIMPLE_GROUND && (((GroundActor *)actor)->groundFlags & GROUND_NO_TWISTER)) {
            continue;
        }
        vehicle = (void *)actor->vehicle;
        if (vehicle) {
            if (vehicle->body->flags & PHYSICS_FIXED) {
                continue;
            }
            if (vehicle->flags & OBJECT_MADE_TWISTER) {
                continue;
            }
            if ((vehicle->flags & OBJECT_VEHICLE) && (vehicle->powerups & VEHICLE_POWERUP_INVINCIBLE)) {
                continue;
            }
            Vec_Sub(&delta, &vehicle->body->matrix.row[3], &twister->matrix.row[3]);
            distSq = delta.x * delta.x + delta.z * delta.z;
            if (distSq < 39.0625f) {
                if (vehicle->flags & OBJECT_REMOVE) {
                    continue;
                }
                force.w = 0.0f;
                rise = 1.5625f + delta.y;
                if (rise > 1.5625f) {
                    continue;
                }
                dist = sqrtf(distSq);
                delta.x /= dist;
                delta.z /= dist;
                if (dist < 0.0625f) {
                    force.x = LBF_TO_N * (1100.0f * -delta.x);
                    force.z = LBF_TO_N * (1100.0f * -delta.z);
                } else {
                    strength = 1.0f - (dist - 0.0625f) / 6.1875f;
                    push = 1000.0f * LBF_TO_N + (1100.0f * LBF_TO_N - 1000.0f * LBF_TO_N) * strength;
                    force.x = delta.x * push;
                    force.z = delta.z * push;
                }
                force.x = force.x - 0.5f * force.z;
                /*
                 * PROBABLE BUG (release and prototype): This line uses the new value of force.x, but a correct turn
                 * of the force needs the old value. Thus the pull of the twister is not the same in all directions.
                 */
                force.z = force.z + 0.5f * force.x;
                if (distSq > 14.0625f) {
                    force.y = 0.0f;
                } else {
                    force.y = 900.0f * LBF_TO_N * (rise / 1.5625f);
                    force.y *= 1.0f - distSq / 39.0625f;
                    vehicle->flags |= OBJECT_IN_TWISTER | OBJECT_TIPPED;
#ifdef VERSION_RELEASE
                    if (actor->type == ACTOR_PLAYER_CAR) {
                        stream = Stream_GetRandomStreamIndex(0x31, 15);
                        if (stream >= 0) {
                            Stream_RequestPlayBack(stream, actor, 1);
                        }
                    }
#endif
                }
                Vec_Scale(&force, &force, vehicle->body->mass / 453.4f);
                Physics_AddForce(vehicle->body, &force);
                Physics_AddDampeningForce(vehicle->body, 640.0f * (vehicle->body->mass / 453.4f));
                Vec_Scale(&kick, &force, 0.0625f);
                Vec_Add(&Vehicle_GetPhysics(vehicle)->torque, &kick, &Vehicle_GetPhysics(vehicle)->torque);
                Vec_AddScaled(&vehicle->body->torque, &vehicle->body->spin, &vehicle->body->torque, -(50.0f * (vehicle->body->mass / 453.4f)));
                if (!(actor->flags & 4)) {
                    actor->life--;
                }
            } else {
                vehicle->flags &= ~(OBJECT_IN_TWISTER | OBJECT_REMOVE);
                ((PhysicalObject *)vehicle)->removeTimer = 0.0f;
            }
        } else if (actor->type == ACTOR_SIMPLE_GROUND) {
            Vec_Sub(&delta, &actor->position, &twister->matrix.row[3]);
            if (delta.x * delta.x + delta.z * delta.z < 39.0625f) {
                if (((GroundActor *)actor)->bouncerKind >= 0) {
                    actor->cmd(ACTOR_CMD_COLLISION, actor, 0, 0);
                }
                if (!(actor->flags & 4)) {
                    actor->life--;
                }
            }
        }
    }
}

void Twister_InitModule(void)
{
    s32 i;
    f32 angle = 0.0f;
    f32 step = 0.5235988f;
    f32 *table;
    s32 index;

    for (i = 0; i < TWISTER_SEGMENTS; i++) {
        table = MA_fpSinTable_g;
        index = FloatToInt(angle * ANGLE_UNITS);
        fpSegmentPointsSin_s[i] = table[index & 0x3FFF];
        fpSegmentPointsCos_s[i] = table[(index + 0x1000) & 0x3FFF];
        angle += step;
    }
}

void Twister_CloseModule(void)
{
}

static inline Camera *Camera_GetSelected(void)
{
    return gpCurrentCamera;
}

void Twister_Render(Twister *twister)
{
    Mat44 coefficients;
    Mat44 curve;
    Vec4 points[TWISTER_RINGS];
    Vec4 powers;
    Vec4 center;
    VP_DataSequence sequence;
    VP_TexCoord texCoords[TWISTER_SEGMENTS * 2];
    VP_Color colors[TWISTER_SEGMENTS * 2];
    Vec4 vertices[TWISTER_SEGMENTS * 2];
    Vec4 right;
    Vec4 up;
    Vec4 toPoint;
    Vec4 along;
    Vec4 spoke;
    s32 oldRoom;
    Camera *camera;
    VP_VUPacketMgr *mgr;
    s32 n;
    u8 *oldBuffer;
    TX_Texture *texture;
    s32 i;
    f32 step = 1.0f / 15.0f;
    f32 t = step;
    f32 u = 0.0f;
    f32 v = 0.0f;
    f32 uStep = 1.0f / 12.0f;
    f32 dark;
    f32 light;
    f32 darkStep;
    f32 lightStep;
    f32 scale;
    f32 radius;
    TX_TextureGroup *group;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    camera = Camera_GetSelected();
    mgr = VP_spCurrentVUPacketMgr_g;
    CopyQuad(&curve.row[0], &twister->matrix.row[3]);
    CopyQuad(&curve.row[3], &twister->top);
    curve.row[1].x = curve.row[0].x;
    curve.row[1].z = curve.row[0].z;
    curve.row[1].y = twister->bob + (curve.row[0].y + twister->lowerTangent);
    curve.row[1].w = 1.0f;
    curve.row[2].x = curve.row[3].x;
    curve.row[2].z = curve.row[3].z;
    curve.row[2].y = curve.row[3].y - twister->upperTangent - twister->bob;
    curve.row[2].w = 1.0f;
    CopyQuad(&points[0], &curve.row[0]);
    CopyQuad(&points[TWISTER_RINGS - 1], &curve.row[3]);
    Mat_Load(&gM);
    Mat_MulLoaded(&coefficients, &curve);
    powers.x = 1.0f;
    for (n = 1; n < TWISTER_RINGS - 1; n++) {
        powers.y = t;
        powers.z = t * t;
        powers.w = powers.z * t;
        Mat_Load(&coefficients);
        Vec_TransformLoaded(&points[n], &powers);
        t += step;
    }

    DL_vSetCurrentDisplayList(1);
    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&center, &twister->matrix.row[3]);
    DL_vSetDisplayListPosition(DL_SORTED, center.z);
    if (twister->alpha == 128) {
        DS_SetPrimMode(PRMODE_CTXT | PRMODE_TME | PRMODE_IIP);
    } else {
        DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    }
    texture = ParticleSystem_GetTexture(1);
    group = TG_spGetTextureGroup(0);
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_SetAlpha(ALPHA_BLEND);
    DS_SetVuProgram(VU_PRELIT);
    DS_SetNoClip(0);
    Camera_SetupTransformation(NULL, 0);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, 0);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();

    if (iLastTwisterRenderedFrame != gFrameIndex) {
        iLastTwisterRenderedBuffer ^= 1;
        xpLastTwisterRenderedBuffer = xpTwisterRenderBuffer[iLastTwisterRenderedBuffer];
        VP_SetFormat(mgr, 1, &spVUPacketFormats_g[1]);
        oldBuffer = VP_GetBuffer(mgr, &oldRoom);
        VP_SetBuffer(mgr, xpLastTwisterRenderedBuffer, 1000);
        mgr->format->initDataSequence(&sequence);
        sequence.texCoords = texCoords;
        sequence.colors = colors;
        sequence.vertices = vertices;
        sequence.count = TWISTER_SEGMENTS * 2;
        dark = 0.0f;
        darkStep = 128.0f / 3.0f;
        lightStep = 64.0f / 3.0f;
        light = 64.0f;

        colors[7].r = colors[7].g = colors[7].b = 128;
        colors[7].b |= 1;
        colors[7].a = twister->alpha;
        colors[6].r = colors[6].g = colors[6].b = 128;
        colors[6].b |= 1;
        colors[6].a = twister->alpha;
        for (i = 0; i < TWISTER_SEGMENTS * 2; i++) {
            texCoords[i].u = u + gUOffset;
            texCoords[i].v = v;
            if (v == 0.0f) {
                v = 1.0f;
            } else {
                u += uStep;
                v = 0.0f;
            }
        }
        for (i = 1; i < 3; i++) {
            s32 a = i * 2;
            s32 b = a + 1;
            s32 c = 13 - a;
            s32 d = 13 - b;

            colors[a].r = colors[a].g = colors[a].b = FloatToInt(dark);
            colors[a].b |= 1;
            colors[a].a = twister->alpha;
            *(u32 *)&colors[b] = *(u32 *)&colors[a];
            colors[c].r = colors[c].g = colors[c].b = FloatToInt(light);
            colors[c].b |= 1;
            colors[c].a = twister->alpha;
            *(u32 *)&colors[d] = *(u32 *)&colors[c];
            dark += darkStep;
            light += lightStep;
        }
        *(u32 *)&colors[0] = 0x10000;
        *(u32 *)&colors[1] = 0x10000;
        *(u32 *)&colors[13] = 0x10000;
        *(u32 *)&colors[12] = 0x10000;

        scale = twister->topRadius - twister->bottomRadius;
        scale = sqrtf(sqrtf(scale)) / 16.0f;
        for (i = 0; i < TWISTER_RINGS; i++) {
            s32 side;
            s32 edge;
            s32 k;
            f32 *cos;
            s32 odd = i & 1;
            f32 *sin;
            s32 j;

            if (i < TWISTER_RINGS - 1) {
                radius = scale * i;
                radius *= radius;
                radius *= radius;
                radius += twister->bottomRadius;
            }
            Vec_Sub(&toPoint, &points[i], &camera->world.row[3]);
            if (i < TWISTER_RINGS - 1) {
                Vec_Sub(&along, &points[i], &points[i + 1]);
                Vec_Cross(&right, &along, &toPoint);
                Vec_Normalize(&right, &right);
                Vec_Cross(&up, &right, &along);
                Vec_Normalize(&up, &up);
            }
            sin = fpSegmentPointsSin_s;
            cos = fpSegmentPointsCos_s;
            for (j = 0; j < TWISTER_SEGMENTS; j++) {
                k = j * 2;
                if (odd) {
                    k++;
                }
                Vec_Combine(&spoke, &up, &right, *sin++ * radius, *cos++ * radius);
                Vec_Add(&vertices[k], &spoke, &points[i]);
            }
            if (i > 0) {
                for (side = 1; side < 6; side++) {
                    if (i > 2) {
                        edge = side * 2;
                        if (odd) {
                            edge++;
                        }
                        colors[edge].r += 13;
                        colors[edge].g += 13;
                        colors[edge].b += 13;
                        colors[edge].b |= 1;
                        if (colors[edge].r > 128) {
                            colors[edge].r = 128;
                        }
                        if (colors[edge].g > 128) {
                            colors[edge].g = 128;
                        }
                        if (colors[edge].b > 128) {
                            colors[edge].b = 129;
                        }
                    }
                }
                mgr->format->addDataSequence(&sequence);
            }
        }
        VP_vFlushCurrentVUData();
        iTwisterRenderBufferDataSize = (mgr->cursor - xpLastTwisterRenderedBuffer) / 16;
        VP_SetBuffer(mgr, oldBuffer, oldRoom);
        iLastTwisterRenderedFrame = gFrameIndex;
    }
    DL_vAddDataToDisplayList(xpLastTwisterRenderedBuffer, iTwisterRenderBufferDataSize);
    DS_vAddChangingStates();
    DS_FlushStates();
    for (n = 3; n >= 0; n--) {
        Object_vAddObjectAloneToDisplayList(&twister->objects[3 - n], camera);
    }
}
