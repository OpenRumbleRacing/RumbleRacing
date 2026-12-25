/*
 * This file declares the loose objects that move when a car hits them, for example signs,
 * cones and grenades. It contains the data types for their shape, their behavior after a hit
 * and their current state. It also declares the functions that make, move and explode these
 * objects.
 */

#ifndef UTUMBLER_H
#define UTUMBLER_H
#include "types.h"

#include "ukernel.h"
#include "uobject.h"
#include "uobject3d.h"
#include "uparticl.h"
#include "uphysics.h"
#include "usfx.h"
#include "uvehicle.h"

struct Tumbler;
struct TumblerAssembly;
struct PhysicalObject;

typedef void (*TumblerAssemblyUpdate)(struct Tumbler *tumbler, f32 dt, struct TumblerAssembly *assembly);

typedef struct TumblerAssembly {
    Object *object;
    TumblerAssemblyUpdate update;
    void  (*render)(struct TumblerAssembly *assembly);
    void  (*destroy)(struct TumblerAssembly *assembly);
    s32     flags;
} TumblerAssembly;

#pragma enumsalwaysint off
typedef enum {
    TUMBLER_BOX      = 0,
    TUMBLER_CYLINDER = 1,
    TUMBLER_SPHERE   = 2
} BYTE_ENUM TumblerShape;
#pragma enumsalwaysint reset

typedef struct {
    s32          flags;
    TumblerShape shape;
    s16          life;
    f32          gravity;
    f32          bounce;
    f32          friction;
    f32          lifetime;
    f32          weight;
    f32          fragmentDrag;
    f32          speedMin;
    f32          speedRange;
    f32          riseMin;
    f32          riseRange;
    f32          spinMin;
    f32          spinRange;
    f32          scale;
    u8           unk_3C[2];
    s16          sound;
    u8           unk_40[4];
    s32          pieceKind;
} BouncerInfo;
ASSERT_SIZE(BouncerInfo, 0x48);

#define BOUNCER_FRAGMENTS_2  0x02
#define BOUNCER_FRAGMENTS_4  0x04
#define BOUNCER_BREAKS       0x08
#define BOUNCER_EXPLODES     0x10
#define BOUNCER_LASTS        0x20
#define BOUNCER_FIXED        0x40

typedef struct {
    ACTOR_FIELDS
    Object3D *fragments;
    u32    groundFlags;
    f32    wakeTimer;
    Actor *touching;
    s32    bouncerKind;
    s32    shape;
    s16    hitSound;
    s16    explodeSound;
    s16    unk_108;
    PyroTrail      *trail;
    ParticleSystem *freeze;
    u8     unk_114[0xC];
} GroundActor;
ASSERT_SIZE(GroundActor, 0x120);

#define TUMBLER(actor) ((Tumbler *)(actor)->vehicle)

#define GROUND_NO_TWISTER      0x00000002
#define GROUND_NO_SHOCKWAVE    0x00000004
#define GROUND_EXPLODES_SMALL  0x00000008
#define GROUND_EXPLODES_MEDIUM 0x00000010
#define GROUND_EXPLODES        0x00000038
#define GROUND_LEVEL           0x00000040
#define GROUND_PIECE           0x80000000

typedef struct Tumbler {
    struct Tumbler   *next;
    void            (*destroy)(struct PhysicalObject *self);
    u8              (*simulate)(struct Tumbler *self, f32 dt);
    Physics          *body;
    VehicleCollision *collision;
    TumblerAssembly  *assembly;
    struct PhysicalObject *other;
    s32               flags;
    u8                unk_20[0x10];
    void             *state;
    f32               lifetime;
    s32               tumblerFlags;
    s32               time;
    GroundActor      *actor;
    f32               hitTimer;
    Actor            *owner;
    f32               soundTimer;
} Tumbler;
ASSERT_SIZE(Tumbler, 0x50);

#define TUMBLER_BREAKS  0x02
#define TUMBLER_BOMB    0x04
#define TUMBLER_SPIN    0x08
#define TUMBLER_ICE     0x10

typedef struct {
    Object      *object;
    Object3D    *model;
    struct TrkPoly **poly;
    Vec4         position;
    TumblerShape shape;
    Vec4         unk_30;
    f32          mass;
    f32          gravity;
    f32          bounce;
    f32          friction;
    f32          lifetime;
    s32          tumblerFlags;
    s32          objectFlags;
} TumblerInit;
ASSERT_SIZE(TumblerInit, 0x60);

typedef struct {
    ActorDef base;
    u16      groundFlags;
    s16      yaw;
    s8       bouncerKind;
    s8       shape;
    s16      hitSound;
    s16      explodeSound;
    s16      unk_2E;
    u8       unk_30[4];
} GroundDef;

#define POUNDS_TO_MASS(pounds) (0.0009765625f * (209.97f * (4.448f * (pounds))) / (GRAVITY / 2.0f))

BouncerInfo *BouncerBehavior_GetInfoFromActor(GroundActor *actor);
BouncerInfo *BouncerBehavior_GetInfo(s32 kind);
Tumbler *Tumbler_Create(TumblerInit *init);
void Tumbler_WakeUp(GroundActor *actor);
void Tumbler_Explode(GroundActor *actor);

#endif
