/*
 * This file declares the types and the functions of the particle systems in UParticl.c. It
 * gives the structures for one kind of particle, one particle, one particle system and the
 * settings that make a new system. It also gives the flags that control how particles move
 * and how the game draws them. The vehicle code, the twister and other effects use this
 * file.
 */

#ifndef UPARTICL_H
#define UPARTICL_H
#include "types.h"

#include "vu0.h"
#include "ps2hw.h"

typedef struct {
    s32   x;
    s32   y;
    s8    hasAlpha;
    s8    twoPlayer;
    u8    unk_0A[6];
    u128  tex0;
    u128  tex1;
    void *texture;
    u8    unk_34[0xC];
} ParticleTextureSource;
ASSERT_SIZE(ParticleTextureSource, 0x40);

typedef struct {
    s32  texture;
    s32  flags;
    f32  gravity;
    f32  drag;
    f32  size;
    f32  sizeVariance;
    f32  growth;
    f32  spin;
    f32  unk_20;
    f32  life;
    f32  bounce;
    u8   unk_2C[4];
    Vec4 color;
    Vec4 endColor;
    Vec4 fadeTime;
    Vec4 acceleration;
    Vec4 colorSpeed;
} ParticleInfo;
ASSERT_SIZE(ParticleInfo, 0x80);

#define PI_DIE_ON_GROUND    0x00000002
#define PI_BOUNCE           0x00000008
#define PI_STICK            0x00000020
#define PI_ON_GROUND        (PI_DIE_ON_GROUND | PI_BOUNCE | PI_STICK)
#define PI_ADD              0x00000080
#define PI_BLEND_100        0x00000100
#define PI_SPRITE           0x00000200
#define PI_TEMPERATURE      0x00000400
#define PI_RANDOM_ANGLE     0x00000800
#define PI_SUBTRACT         0x00001000
#define PI_RANDOM_SPIN      0x00002000
#define PI_ONE_PLAYER       0x00004000
#define PI_GLOW             0x00008000
#define PI_GLOW_SHAPE_7     0x00010000
#define PI_GLOW_RING        0x00020000
#define PI_GLOW_SHAPE_4     0x00040000
#define PI_GLOW_SHAPE_5     0x00080000
#define PI_GLOW_SHAPE_6     0x00100000
#define PI_LIVE_WHEN_FADED  0x20000000
#define PI_ACCELERATES      0x40000000
#define PI_INITIALIZED      0x80000000

typedef struct {
    s32    count;
    s32    next;
    void **models;
} ModelResourceList;

typedef struct {
    s32                type;
    s32                dampSpin;
    s32                flags;
    s32                maxParticles;
    f32                period;
    s32                kind;
    s32                burst;
    f32                angleX;
    f32                angleY;
    f32                angleZ;
    f32                speedMin;
    f32                speedMax;
    f32                radiusMin;
    f32                radiusMax;
    f32                coneMin;
    f32                coneMax;
    f32                turnSpeed;
    f32                spinX;
    f32                spinY;
    f32                spinZ;
    f32                unk_50;
    u8                 unk_54[0xC];
    Vec4               position;
    Mat44             *parent;
    Vec4              *velocity;
    Vec4              *angularVelocity;
    struct TrkPoly   **poly;
    ModelResourceList *models;
    u8                 unk_84[0xC];
    ParticleInfo       info;
} ParticleSystemInit;
ASSERT_SIZE(ParticleSystemInit, 0x110);

typedef struct {
#ifdef VERSION_RELEASE
    Vec4  position;
    f32   sin;
    f32   cos;
    u8    unk_18[4];
    f32   halfSize;
    Vec4  color;
    s32   kind;
    s32   flags;
    f32   life;
    f32   unk_0C;
    Vec4  velocity;
#else
    s32   kind;
    s32   flags;
    f32   life;
    f32   unk_0C;
    Vec4  velocity;
    Vec4  position;
    f32   sin;
    f32   cos;
    u8    unk_38[4];
    f32   halfSize;
    Vec4  color;
#endif
    f32   size;
    struct TrkPoly *poly;
    u8    unk_58[8];
    f32   angleX;
    f32   angleY;
    f32   angleZ;
    f32   spinX;
    f32   spinY;
    f32   spinZ;
    u8    unk_78[8];
} Particle;
#ifdef VERSION_RELEASE
#define SIMPLE_PARTICLE_SIZE 0x80
#else
#define SIMPLE_PARTICLE_SIZE 0x70
#endif
ASSERT_SIZE(Particle, 0x80);

#define PARTICLE_INFO_FLAGS 0xFFFF
#define P_NO_GROUND 0x00200000
#define P_RESTING   0x00400000
#define P_DEAD      0x04000000
#define P_FADED_A   0x08000000
#define P_FADED_R   0x10000000
#define P_FADED_G   0x20000000
#define P_FADED_B   0x40000000
#define P_FADED     (P_FADED_A | P_FADED_R | P_FADED_G | P_FADED_B)

typedef struct ParticleSystem {
    struct ParticleSystem *next;
    s32                    type;
    s32                    dampSpin;
    s32                    flags;
    ParticleInfo           info;
    f32                    period;
    f32                    timer;
    s32                    kind;
    s32                    burst;
    f32                    speedMin;
    f32                    speedMax;
    f32                    radiusMin;
    f32                    radiusMax;
    f32                    pitchMin;
    f32                    pitchMax;
    f32                    angleX;
    f32                    angleY;
    f32                    angleZ;
    f32                    turnSpeed;
    f32                    spinX;
    f32                    spinY;
    f32                    spinZ;
    f32                    radius;
    f32                    largestRadius;
    u8                     unk_DC[4];
    Vec4                   center;
    f32                    groundHeight;
    u8                     unk_F4[0xC];
    Vec4                   groundNormal;
    struct TrkPoly        *poly;
    u8                     unk_114[0xC];
    Mat44                  matrix;
    Mat44                 *parent;
    Vec4                  *velocity;
    Vec4                  *angularVelocity;
    struct TrkPoly       **polySource;
    s32                    first;
    s32                    capacity;
    s32                    count;
    s32                    capacityBlocks;
    ModelResourceList     *models;
    u8                    *particles;
    u8                     unk_188[8];
} ParticleSystem;
ASSERT_SIZE(ParticleSystem, 0x190);

#define PARTICLE_TYPE_SIMPLE   0
#define PARTICLE_TYPE_ROTATING 2
#define PARTICLE_TYPE_O3D      3

#define PARTICLE_NOT_SORTED      0x00000400
#define PARTICLE_NO_GROUND       0x00000800
#define PARTICLE_STILL_WHEN_HIDDEN 0x00001000
#define PARTICLE_FROM_SURFACE    0x00002000
#define PARTICLE_CENTER_MODELS   0x00004000
#define PARTICLE_NOT_DRAWN       0x00008000
#define PARTICLE_LOCAL           0x00020000
#define PARTICLE_LOCAL_POSITION  0x00040000
#define PARTICLE_LOCAL_MATRIX    0x00080000
#define PARTICLE_GROUND_RELATIVE 0x00100000
#define PARTICLE_STOPPING        0x00200000
#define PARTICLE_EMIT_WORLD      0x00400000
#define PARTICLE_EMIT_ROTATED    0x00800000
#define PARTICLE_PAUSED          0x01000000
#define PARTICLE_OVERWRITE       0x02000000
#define PARTICLE_SQRT_RADIUS     0x08000000
#define PARTICLE_DRAWN           0x10000000
#define PARTICLE_DESTROY         0x20000000
#define PARTICLE_STARTED         0x40000000

typedef struct {
    f32 size;
    f32 speed;
    s32 fireKind;
    s32 turboKind;
    s32 shake;
} ExhaustInfo;

extern ParticleInfo gParticleInfo[64];
extern s32          gNumParticleTypes;

void *ParticleSystem_GetTexture(s32 index);
void ParticleSystem_InitParticles(void);
void ParticleSystemInit_SetupExplosionBehavior(ParticleSystemInit *init, s32 kind, s32 count, f32 speed, f32 radius);
void ParticleSystemInit_SetupFountainBehavior(ParticleSystemInit *init, s32 kind, s32 count, f32 angleX, f32 angleY,
                                              f32 turnSpeed, f32 cone, f32 speed);
void ParticleSystemInit_SetupTurboBehavior(ParticleSystemInit *init, ExhaustInfo *info, void *parent, Vec4 *velocity,
                                           Vec4 *angularVelocity, f32 pitch, f32 yaw);
void ParticleSystemInit_SetupExhaustFireBehavior(ParticleSystemInit *init, ExhaustInfo *info, void *parent,
                                                 Vec4 *velocity, Vec4 *angularVelocity, f32 pitch, f32 yaw);
void ParticleSystemInit_SetupTwisterDebriBehavior(f32 speed, f32 coneMin, f32 coneMax, ParticleSystemInit *init,
                                                  s32 kind, Mat44 *parent, f32 turnSpeed, ModelResourceList *models);
void ParticleSystemInit_SetupTwisterDustBehavior(ParticleSystemInit *init, s32 kind, Mat44 *parent);
void ParticleSystemInit_SetupShockwaveDustBehavior(ParticleSystemInit *init);
void ParticleSystemInit_SetupTwisterParticlesBehavior(ParticleSystemInit *init, s32 kind, Mat44 *parent);
void ParticleSystemInit_SetDefaultParticleInfo(ParticleSystemInit *init, s32 kind);
ParticleSystem *ParticleSystem_Create(ParticleSystemInit *init);
void ParticleSystem_Destroy(ParticleSystem *system);
void ParticleSystem_AddParticle(ParticleSystem *system, s32 kind, const Vec4 *position, const Vec4 *velocity);
void ParticleSystem_AddBurst(ParticleSystem *system, s32 kind, const Vec4 *position, const Vec4 *velocity, s32 count);
void ParticleSystem_Simulate(ParticleSystem *system, f32 dt);
ParticleSystem *ParticleSystem_AddParticleSystem(ParticleSystemInit *init);
void ParticleSystem_KillDeadSystems(void);
void ParticleSystem_UpdateAll(f32 dt);
#ifdef VERSION_RELEASE
void ParticleFountain_PostLoad(void);
#endif
void ParticleFountain_StartFinishLineFountains(s32 player);

ModelResourceList *ModelResourceList_CreateFromGlobals(s32 first, s32 last);
void ModelResourceList_Destroy(ModelResourceList *list);
void *ModelResourceList_GetNewModel(ModelResourceList *list);
void ParticleSystem_InitModule(void);

#endif
