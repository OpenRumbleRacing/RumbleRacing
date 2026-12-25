/*
 * This file declares the data of the power-ups. It contains the number of each power-up
 * type, the times of a power-up and the state of an active power-up. It also contains the
 * structure of the box that gives a power-up to a car.
 */

#ifndef UPOWERUP_H
#define UPOWERUP_H
#include "types.h"
#include "uactbase.h"
#ifdef VERSION_RELEASE
#include "uobject.h"
#endif

enum {
    POWERUP_GRENADE    = 0,
    POWERUP_1          = 1,
    POWERUP_ICE        = 2,
    POWERUP_MINE       = 3,
    POWERUP_JOKER      = 4,
    POWERUP_JUNK       = 5,
    POWERUP_TURBO      = 6,
    POWERUP_SPIN       = 7,
    POWERUP_INVINCIBLE = 8,
    POWERUP_SHOCKWAVE  = 9,
    POWERUP_TIRES      = 10,
    POWERUP_TWISTER    = 11,
    POWERUP_KINDS      = 12
};

typedef struct {
    s32 amount;
    s32 time;
    s16 stream;
    s16 unk_0A;
} PowerUpInfo;

#define POWERUP_EFFECT_SLOTS 4

typedef struct {
    s8  type;
    u8  unk_01[3];
    s32 time;
} PowerUpEffect;

#define PICKUP_RETURNS    1
#define PICKUP_PLAYERS    2

typedef struct {
    ACTOR_FIELDS
    s32   delay;
    u16   pickupFlags;
    s16   savedTravelSound;
    f32   angle;
    f32   glowSize;
    s32   unk_FC;
    f32   unk_100;
    struct InvincibleSFX *invincible;
    s32   invincibleOn;
#ifdef VERSION_RELEASE
    Object base;
    s32   unk_1A0;
    s32   unk_1A4;
#endif
} PowerUpActor;

typedef struct {
    ACTOR_FIELDS
    u8               kind;
    u8               bounces;
    s32              ownerDelay;
    struct CarActor *owner;
    s32              made;
    f32              floor;
    f32              fallSpeed;
    struct PyroTrail *trail;
    struct ParticleSystem *freeze;
} PickupActor;

void PowerUp_InitModule(void);

#endif
