/*
 * This file controls the power-ups of the game. It gives power-ups to the cars, starts them,
 * counts their time, and stops their effects. It calculates the effect of a grenade on the
 * cars near the explosion. It also contains the actors for the power-ups on the track, the
 * stopwatches, the twisters, and the grenades and mines that wait for a car. The car module
 * calls this file in each simulation step.
 */

#include "types.h"
#include "vu0extra.h"
#include "llinput.h"
#include "uactbase.h"
#include "uactcar.h"
#include "umisc.h"
#include "uparticl.h"
#include "uphysics.h"
#include "upowerup.h"
#include "ures.h"
#include "usfx.h"
#include "utumbler.h"
#include "utwister.h"
#include "uvehicle.h"
#include "urace.h"
#include "uphyobj.h"
#include "umath.h"
#include "utrkinfo.h"
#include "uobject3d.h"
#include "ucamera.h"
#include "uhudmain.h"

#define TICKS 1200

#define PICKUP_ACTOR_SIZE 0x110
#define SCRIPT_NUMBER     0x8000

#ifdef VERSION_RELEASE
#define EXPLOSION_SOUND 0x16
#define PICKUP_HEIGHT   0.15625f
#else
#define EXPLOSION_SOUND 0x2B
#define PICKUP_HEIGHT   0.08125f
#endif

#define SET_TOP_SPEED(who, mph) \
    top = VEHICLE_ENGINE_TOP((who)->car); \
    if (top > MPH(210.0f)) { \
        top = MPH(210.0f); \
    } else if (top < MPH(50.0f)) { \
        top = MPH(50.0f); \
    } \
    (who)->car->topSpeed = MPH(0.75f) + MPH(mph); \
    if ((who)->car->topSpeed > top) { \
        (who)->car->enginePower = 1.0f + ((who)->car->topSpeed - top) / (MPH(210.0f) - top); \
    } else { \
        (who)->car->enginePower = ((who)->car->topSpeed - MPH(50.0f)) / (top - MPH(50.0f)); \
    }

typedef struct {
    s32 number;
    u8 unk_04[0x22];
    u16 pickupFlags;
    s8 seconds;
} PickupDef;

typedef struct {
    ActorDef base;
    s32 unk_24;
    CarActor *target;
} TwisterDef;

typedef struct {
    ActorDef base;
    s32 unk_24;
    CarActor *owner;
    u8 kind;
    s32 held;
} PickupActorDef;

typedef struct {
    ACTOR_FIELDS
    s32 delay;
    u16 pickupFlags;
    s16 savedTravelSound;
    s8 seconds;
    f32 angle;
} StopwatchActor;

typedef struct {
    ACTOR_FIELDS
    Twister *twister;
    CarActor *target;
    AINetwork *network;
    f32 topSpeedMPH;
    s16 node;
    s16 nextNode;
    s32 timeLeft;
} TwisterActor;

#define MAX_EVENTS 16

const u8 gPowerUpProbabilityTable[POWERUP_KINDS][8] = {
    { 10, 10, 10, 10, 10, 5, 10, 10 },
    { 5, 5, 10, 10, 10, 15, 15, 15 },
    { 10, 10, 10, 5, 5, 10, 10, 10 },
    { 10, 10, 10, 10, 10, 10, 10, 10 },
    { 15, 10, 5, 5, 5, 5, 0, 0 },
    { 10, 10, 10, 5, 5, 5, 10, 10 },
    { 5, 5, 5, 10, 10, 10, 15, 15 },
    { 10, 10, 10, 10, 10, 5, 5, 5 },
    { 10, 10, 10, 15, 15, 15, 5, 5 },
    { 5, 10, 10, 10, 10, 10, 15, 15 },
    { 10, 10, 10, 10, 10, 10, 5, 5 },
    { 0, 0, 0, 0, 0, 0, 0, 0 }
};

PowerUpInfo gPowerUpList[POWERUP_KINDS] = {
    { 8400, 36000, 0, 0 },
    { 16800, 36000, 1, 1 },
    { 9600, 36000, 2, 2 },
    { 1200, 36000, 4, 3 },
    { 12000, 12000, 7, 5 },
    { 1200, 36000, 8, 6 },
    { 9600, 36000, 9, 7 },
    { 7200, 36000, 10, 8 },
    { 12000, 36000, 11, 9 },
    { 1200, 36000, 13, 11 },
    { 16800, 36000, 15, 13 },
    { 3600, 36000, 17, 15 }
};

extern s32 gNbTwistersAlive;
extern s32 gNbTwistersThisRace;
extern Variables *gGlobalsBuffer;
extern CarActor *gCarList[8];
extern s32 gNumCarsInRace;
extern CarActor *gLocalPlayers[2];
extern s32 gNumPlayers;
extern RaceStats gRaceStats[2];
extern UserKeys gUserKeysArray[2];
extern AINetwork *gAICarNetwork;
extern s32 gInterestingEvent[2][MAX_EVENTS];
extern s32 gInterestingEventCounter[2];
extern s32 gSimuTick;
extern s32 gRaceResultsSimTimeout;
extern s8 gGamePauser;
extern u8 gGameStatus;

void HU_vPickUpPowerUp(s32 player, s32 kind, f32 amount);
void HU_vChangePickedUpPowerUpType(s32 player, s32 slot, s32 kind);
void *Mem_move(void *dst, void *src, s32 size);
s32 Stream_GetRandomStreamIndex(u8 group, s32 interval);
void Stream_RequestPlayBack(s32 index, void *car, s32 onlyIfIdle);
void UAudio_AddSampleSound(s32 sound, Vec4 *position, f32 a, f32 b);
void UAudio_Twister(Vec4 *position, s32 on);
s32 ActBase_BasicExeCmd(s32 cmd, void *actor, void *arg1, void *arg2);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Vec4 *matrix);
void *SFX_CreateFreeze(void *matrix);
void SFX_InitPowerup(PowerUpActor *self);
void SFX_SimulatePowerup(PowerUpActor *self, f32 dt);
void SFX_RenderPowerup(PowerUpActor *self);
void SFX_CleanupPowerup(PowerUpActor *self);

#ifdef VERSION_RELEASE
Resource *Resources_Find(s32 key1, s32 key2);
void Object_Init(Object *object, Object3D *model, s32 flags);
void VM_vAddObjectToCurrentViewportObjectsList(void *object, s32 arg);
#endif
void PowerUp_ClearEffect(CarActor *car, s32 type);
#ifdef VERSION_RELEASE
s32 PowerUp_AssignPowerUp(CarActor *car, s32 kind, s32 amount, s32 varied);
#define PowerUp_AssignPowerUp(car, kind, amount) (PowerUp_AssignPowerUp)(car, kind, amount, 0)
#else
s32 PowerUp_AssignPowerUp(CarActor *car, s32 kind, s32 amount);
#endif
s32 PowerUp_TwisterExeCmd(s32 cmd, TwisterActor *self, void *arg1, void *arg2);
s32 PowerUp_PickupActorExeCmd(s32 cmd, PickupActor *self, void *arg1, void *arg2);

static inline void Actor_UpdateCenter(Actor *actor)
{
    Mat_Load(actor->axes);
    Vec_TransformLoaded(&actor->center, &actor->model->sphere);
}

static inline CarActor *Race_GetCarAhead(CarActor *car)
{
    return car->place > 0 ? gCarList[car->place - 1] : NULL;
}

static inline CarActor *Race_GetCarBehind(CarActor *car)
{
    return car->place < gNumCarsInRace - 1 ? gCarList[car->place + 1] : NULL;
}

STATIC void PowerUp_CreateTwister(CarActor *car)
{
    ActorInit init;
    TwisterDef def;

    if (gNbTwistersAlive) {
        return;
    }
    init.cmd = (ActorCmdFunc)PowerUp_TwisterExeCmd;
    init.resList = NULL;
    init.res = NULL;
    init.def = &def.base;
    def.base.type = ACTOR_TWISTER;
    def.base.id = car->number | SCRIPT_NUMBER;
    def.base.group = 0;
    def.base.team = 0;
    def.base.unk_1E[0] = 0;
    def.base.unk_21 = 0;
    def.base.unk_1E[1] = 0;
    def.base.unk_20 = 0;
    /*
     * PROBABLE BUG (release and prototype): The code does not set def.base.travelSound, so the twister gets an old
     * value from the stack. If that value is more than 0, the game can start an incorrect sound at the twister.
     */
    def.base.flags = 0;
    def.base.life = 1;
    def.base.damage = 1;
    def.target = car;
    Resources_Get(TAG_O3D, 0x138D);
    def.unk_24 = 0;
    def.base.position[0] = car->position.x;
    def.base.position[1] = car->position.y;
    def.base.position[2] = car->position.z;
    Kernel_NewActorPtr(&init);
}

STATIC void PowerUp_CreatePickupPowerUp(CarActor *car, s32 kind, s32 held)
{
    ActorInit init;
    PickupActorDef def;
    ActorResList models;
    s32 model;

    init.cmd = (ActorCmdFunc)PowerUp_PickupActorExeCmd;
    init.resList = &models;
    switch (kind) {
    case POWERUP_GRENADE:
        model = 0x138D;
        break;
    case POWERUP_SPIN:
        model = 0x138E;
        break;
    case POWERUP_MINE:
        model = 0x1392;
        break;
    case POWERUP_ICE:
        model = 0x1391;
        break;
    default:
        return;
    }
    models.refs[0].value = (s32)Resources_Get(TAG_O3D, model);
    init.res = NULL;
    init.def = &def.base;
    def.base.type = ACTOR_PICKUP;
    def.base.id = car->number | SCRIPT_NUMBER;
    def.base.group = car->group;
    def.base.team = car->team;
    def.base.unk_1E[0] = 0;
    def.base.unk_21 = 0;
    def.base.unk_1E[1] = 0;
    def.base.unk_20 = 0;
    def.base.flags = 0;
    def.base.life = 1;
    def.base.damage = 1;
    def.base.travelSound = 0;
    def.base.position[0] = car->position.x;
    def.base.position[1] = car->position.y;
    def.base.position[2] = car->position.z;
    def.held = held;
    def.kind = kind;
    def.owner = car;
    Kernel_NewActorPtr(&init);
}

STATIC void PowerUp_ClearEffect(CarActor *car, s32 type)
{
    s32 i;

    for (i = 0; i < POWERUP_EFFECT_SLOTS; i++) {
        if (car->effects[i].type == type) {
            car->effects[i].time = 0;
        }
    }
}

void PowerUp_ResetPowerUps(CarActor *car)
{
    s32 i;
    s32 j;

    if (car->type == ACTOR_PLAYER_CAR) {
        HU_vKillAllPickedUpPowerUp(car->driver->number);
    }
    for (i = 0; i < 2; i++) {
        car->powerUpTimes[i] = 0;
        car->powerUpHeld[i] = 0;
        car->powerUps[i] = -1;
    }
    for (j = 0; j < POWERUP_EFFECT_SLOTS; j++) {
        switch (car->effects[j].type) {
        case POWERUP_1:
        case POWERUP_TURBO:
        case POWERUP_INVINCIBLE:
        case POWERUP_TIRES:
            car->effects[j].time = 0;
            break;
        }
    }
}

STATIC s32 getJokerPowerUp(CarActor *car)
{
    s32 place = car->place;
    s32 random = Misc_RandFunc();
    s32 kind = random & 0xF;

    switch (kind) {
    case POWERUP_GRENADE:
        if (place > 0) {
            kind = POWERUP_SHOCKWAVE;
        }
        break;
    case POWERUP_ICE:
        kind = place ? POWERUP_TIRES : POWERUP_GRENADE;
        break;
    case POWERUP_MINE:
    case POWERUP_JOKER:
        if (place == 0) {
            if ((random & 0x300) == 0x300) {
                kind = POWERUP_TURBO;
            } else {
                kind = POWERUP_GRENADE;
            }
        } else {
            kind = POWERUP_TURBO;
        }
        break;
    case POWERUP_SPIN:
        if (place > 0) {
            kind = POWERUP_1;
        }
        break;
    case POWERUP_INVINCIBLE:
        if (place == 0) {
            kind = POWERUP_TIRES;
        }
        break;
    case POWERUP_TWISTER:
        if (place == 0) {
            kind = POWERUP_SPIN;
        } else {
            kind = POWERUP_SHOCKWAVE;
        }
        break;
    case POWERUP_1:
    case POWERUP_JUNK:
    case POWERUP_TURBO:
    case POWERUP_SHOCKWAVE:
    case POWERUP_TIRES:
        break;
    default:
        kind = POWERUP_TURBO;
        break;
    }
    if (car->effectFlags & (1 << POWERUP_INVINCIBLE)) {
        if (kind == POWERUP_SPIN) {
            kind = POWERUP_TIRES;
        } else if (kind == POWERUP_GRENADE) {
            kind = POWERUP_TURBO;
        }
    }
    return kind;
}

STATIC void PowerUp_Activate(CarActor *car, s32 kind, u8 joker, s32 held)
{
    s32 sound = -1;
    f32 volume = 1.0f;
    s32 model;
    f32 speed;

    switch (kind) {
    case POWERUP_GRENADE:
    case POWERUP_ICE:
    case POWERUP_MINE:
    case POWERUP_SPIN:
        volume = 2.0f;
        sound = 0x121;
        if (joker) {
            break;
        }
        if (car->type == ACTOR_PLAYER_CAR) {
            if ((u32)car->driver->buttons & gUserKeysArray[car->driver->number].lookBack) {
                held = 0;
            } else {
                held = 3000;
            }
        }
        if (held < 600) {
            PowerUp_CreatePickupPowerUp(car, kind, held);
        } else {
            speed = (held - 600.0f) / 3000.0f;
            switch (kind) {
            case POWERUP_GRENADE:
                model = 0x138D;
                break;
            case POWERUP_SPIN:
                model = 0x138E;
                break;
            case POWERUP_MINE:
                model = 0x1392;
                break;
            case POWERUP_ICE:
                model = 0x1391;
                break;
            }
            Powerup_ThrowGrenade((Vehicle *)car->vehicle, kind, model, 2.0f * speed);
        }
        goto play;
    case POWERUP_TWISTER:
        PowerUp_CreateTwister(car);
        goto play;
#ifndef VERSION_RELEASE
    case POWERUP_1:
        sound = 0x122;
        break;
#else
    case POWERUP_1:
    case POWERUP_TURBO:
    case POWERUP_INVINCIBLE:
    case POWERUP_TIRES:
        break;
#endif
    case POWERUP_SHOCKWAVE:
        Powerup_Activate(car, POWERUP_SHOCKWAVE);
        sound = 0x124;
        goto play;
    case POWERUP_JUNK:
        if (car->type == ACTOR_PLAYER_CAR) {
            if ((u32)car->driver->buttons & gUserKeysArray[car->driver->number].lookBack) {
                held = 0;
            } else {
                held = 3000;
            }
        }
        Powerup_CreateJunkInTrunk((Vehicle *)car->vehicle, held < 600 ? 0.0f : (held - 600.0f) / 3000.0f);
        volume = 2.0f;
        sound = 0x121;
        goto play;
    }
    if (car->numEffects >= POWERUP_EFFECT_SLOTS) {
        return;
    }
    PowerUp_AssignPowerUp(car, kind, gPowerUpList[kind].amount);
play:
    if (sound > 0) {
        UAudio_AddSampleSound((u16)sound, &car->position, 1.0f, volume);
    }
}

void PowerUp_MaintainPowerUps(CarActor *car, s32 dt, s32 use)
{
    u8 joker;
    s8 *held;
    s32 stream;
    s32 j;
    s32 i;
    s32 kind;
    s32 bit;
    s32 others;
    s32 slot;

    for (i = 0, slot = 0; i < 2; i++, slot++) {
        held = &car->powerUps[i];
        kind = *held;
        if (kind < 0) {
            continue;
        }
        if (!(use & (1 << i)) || car->finishTime) {
            goto countdown;
        }
        if (car->type == ACTOR_AI_CAR) {
#ifdef VERSION_RELEASE
            CarAI *ai = car->ai;

            ai->powerUpDelay[i] -= dt;
            if (car->powerUpTimes[i] - dt >= 0 || kind == POWERUP_JOKER) {
                if (ai->powerUpDelay[i] >= 0) {
                    goto countdown;
                }
                if (!car->car->suspension.wheelsOnGround) {
                    switch (kind) {
                    case POWERUP_GRENADE:
                    case POWERUP_ICE:
                    case POWERUP_MINE:
                    case POWERUP_JUNK:
                    case POWERUP_SPIN:
                        ai->powerUpDelay[i] += 3 * TICKS;
                        goto countdown;
                    }
                }
            }
#else
            car->ai->powerUpDelay[i] -= dt;
            if (car->ai->powerUpDelay[i] >= 0) {
                if (kind == POWERUP_JOKER || car->powerUpTimes[i] - dt >= 0) {
                    goto countdown;
                }
            }
#endif
        } else {
            if (!gGlobalsBuffer->replay) {
                gRaceStats[car->driver->number].powerUpsUsed++;
            }
            if (gGamePauser < 0 && kind != POWERUP_JOKER) {
                stream = Stream_GetRandomStreamIndex(
                    (Misc_Rand2() & 0xF) < 5u ? 8 : gPowerUpList[kind].stream + 9, 5);
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, car, 1);
                }
            }
#ifndef VERSION_RELEASE
            car->driver->powerUpHintTime = -2;
#endif
        }
        *held = -1;
        joker = 0;
        if (kind == POWERUP_JOKER) {
            kind = getJokerPowerUp(car);
            joker = 1;
            switch (kind) {
            case POWERUP_1:
            case POWERUP_JUNK:
            case POWERUP_TURBO:
            case POWERUP_INVINCIBLE:
            case POWERUP_SHOCKWAVE:
            case POWERUP_TIRES:
            case POWERUP_TWISTER:
                if (car->type == ACTOR_PLAYER_CAR) {
                    if (!gGlobalsBuffer->replay) {
                        gRaceStats[car->driver->number].powerUpsUsed--;
                    }
                }
                car->powerUps[i] = kind;
                car->powerUpTimes[i] = gPowerUpList[kind].time;
                car->powerUpHeld[i] = 0;
                if (car->type == ACTOR_PLAYER_CAR) {
                    HU_vChangePickedUpPowerUpType(car->driver->number, slot, (u8)kind);
                }
                return;
            default:
                if (car->type == ACTOR_PLAYER_CAR) {
                    HU_vChangePickedUpPowerUpType(car->driver->number, slot, kind == POWERUP_SPIN ? 0x10 : 0xD);
                }
                break;
            }
        }
        PowerUp_Activate(car, kind, joker, car->powerUpHeld[i]);
        if (car->type == ACTOR_PLAYER_CAR) {
            HU_vUsePowerUp(car->driver->number, slot);
            slot--;
        }
        car->powerUpHeld[i] = 0;
        continue;
countdown:
        if (car->powerUpTimes[i] >= 0 && car->powerUpHeld[i] <= 0) {
            if (car->type == ACTOR_PLAYER_CAR && !car->finishTime && car->powerUpTimes[i] > 12000 &&
                car->powerUpTimes[i] - dt <= 12000) {
                stream = Stream_GetRandomStreamIndex(0x43, 30);
                if (stream >= 0) {
                    /*
                     * BUG (release and prototype): i is the number of the power-up slot, not the number of the
                     * player. The correct argument is car. In a race with two players, the speech can go to the other
                     * player. With one player, slot 2 gives a NULL car, so the speech has no player.
                     */
                    Stream_RequestPlayBack(stream, gLocalPlayers[i], 0);
                }
            }
            car->powerUpTimes[i] -= dt;
            if (car->powerUpTimes[i] < 0) {
                *held = -1;
                if (car->type == ACTOR_PLAYER_CAR) {
                    HU_vKillPickedUpPowerUp(car->driver->number, slot);
                    slot--;
                }
            }
        }
    }
    if (car->powerUps[0] < 0 && car->powerUps[1] >= 0 && car->powerUpHeld[1] <= 0) {
        car->powerUps[0] = car->powerUps[1];
        car->powerUpTimes[0] = car->powerUpTimes[1];
        car->powerUpHeld[0] = car->powerUpHeld[1];
        car->powerUps[1] = -1;
        car->powerUpTimes[1] = -1;
        car->powerUpHeld[1] = 0;
        if (car->type == ACTOR_AI_CAR) {
            car->ai->powerUpDelay[0] = car->ai->powerUpDelay[1];
            car->ai->powerUpDelay[1] = 0;
        }
    }
    for (i = 0; i < car->numEffects; i++) {
        if (car->effects[i].time >= 0) {
            car->effects[i].time -= dt;
            if (car->effects[i].time <= 0) {
                kind = car->effects[i].type;
                if (i < POWERUP_EFFECT_SLOTS - 1) {
                    Mem_move(&car->effects[i], &car->effects[i + 1],
                             (car->numEffects - i - 1) * sizeof(PowerUpEffect));
                }
                car->numEffects--;
                car->effects[car->numEffects].type = -1;
                others = 0;
                bit = 1 << kind;
                for (j = 0; j < car->numEffects; j++) {
                    if (car->effects[j].type >= 0) {
                        others |= 1 << car->effects[j].type;
                    }
                }
                if (!(bit & others)) {
                    if (car->type != ACTOR_PLAYER_CAR && (kind == POWERUP_TWISTER || kind == POWERUP_ICE)) {
                        car->ai->resets = 0;
                        ActCar_Reset(car);
                    }
                    car->effectFlags &= ~bit;
                    Powerup_Deactivate(car, bit);
                }
                if (car->type == ACTOR_PLAYER_CAR) {
                    HU_vKillInUsePowerUp(car->driver->number, i);
                }
                i--;
            }
        }
    }
}

#ifdef VERSION_RELEASE
s32(PowerUp_AssignPowerUp)(CarActor *car, s32 kind, s32 amount, s32 varied)
{
    s32 i;
    s32 j;
    s32 stream;

    if (!car || (car->numEffects >= POWERUP_EFFECT_SLOTS && kind != POWERUP_MINE)) {
        return -1;
    }
    if (gGamePauser < 0 && car->type == ACTOR_PLAYER_CAR) {
        stream = -1;
        switch (kind) {
        case POWERUP_GRENADE:
        case POWERUP_ICE:
        case POWERUP_MINE:
        case POWERUP_SPIN:
        case POWERUP_SHOCKWAVE:
        case POWERUP_TWISTER:
            if ((Misc_Rand2() & 0xF) < 5u) {
                stream = 0x1F;
                break;
            }
        default:
            if (!varied || (Misc_Rand2() & 7) < 2u) {
                stream = gPowerUpList[kind].stream + 0x20;
            }
            break;
        }
        if (stream >= 0) {
            stream = Stream_GetRandomStreamIndex(stream, 5);
            if (stream >= 0) {
                Stream_RequestPlayBack(stream, car, 1);
            }
        }
    }
    if (kind == POWERUP_TURBO) {
        Vehicle_AddSpeedBoost(car->car, 0.5f, MPH(17.0f), MPH(25.0f));
        car->car->turboTimer = 2.0f;
    }
    if (amount > 0 && car->type != ACTOR_PLAYER_CAR) {
        switch (kind) {
        case POWERUP_GRENADE:
        case POWERUP_SPIN:
            if (gGlobalsBuffer->difficulty == 2) {
                amount -= amount >> 2;
            }
            break;
        case POWERUP_INVINCIBLE:
        case POWERUP_TURBO:
        case POWERUP_TIRES:
        case POWERUP_1:
            if (gGlobalsBuffer->difficulty == 2) {
                amount += amount >> 2;
            }
            break;
        }
    }
    switch (kind) {
    case POWERUP_TURBO:
        PowerUp_ClearEffect(car, POWERUP_GRENADE);
        break;
    case POWERUP_GRENADE:
        PowerUp_ClearEffect(car, POWERUP_TURBO);
        break;
    case POWERUP_SPIN:
        PowerUp_ClearEffect(car, POWERUP_TIRES);
        break;
    case POWERUP_TIRES:
        PowerUp_ClearEffect(car, POWERUP_SPIN);
        break;
    case POWERUP_INVINCIBLE:
        PowerUp_ClearEffect(car, POWERUP_GRENADE);
        PowerUp_ClearEffect(car, POWERUP_SPIN);
        PowerUp_ClearEffect(car, POWERUP_ICE);
        break;
    case POWERUP_MINE:
        return gPowerUpList[kind].amount;
    }
    for (i = 0; i < car->numEffects; i++) {
        if (car->effects[i].type == kind) {
            if (amount < 0) {
                car->effects[i].time = -1;
            } else if (car->effects[i].time >= 0) {
                car->effects[i].time += amount;
            }
            goto done;
        }
        if (kind == POWERUP_INVINCIBLE) {
            for (j = 0; j < car->numEffects; j++) {
                switch (car->effects[j].type) {
                case POWERUP_GRENADE:
                case POWERUP_SPIN:
                case POWERUP_TWISTER:
                case POWERUP_ICE:
                case POWERUP_MINE:
                    car->effects[j].time = 1;
                    break;
                }
            }
        }
    }
    car->effectFlags |= 1 << kind;
    i = car->numEffects;
    car->effects[i].type = kind;
    car->effects[i].time = amount;
    car->numEffects++;
    if (kind == POWERUP_ICE) {
        UAudio_AddSampleSound(0x125, &car->position, 1.0f, 1.0f);
    }
    Powerup_Activate(car, kind);
done:
    return car->effects[i].time;
}
#else
s32 PowerUp_AssignPowerUp(CarActor *car, s32 kind, s32 amount)
{
    s32 i;
    s32 j;
    s32 stream;

    if (!car || (car->numEffects >= POWERUP_EFFECT_SLOTS && kind != POWERUP_MINE)) {
        return -1;
    }
    if (gGamePauser < 0 && car->type == ACTOR_PLAYER_CAR) {
        stream = Stream_GetRandomStreamIndex(
            (Misc_Rand2() & 0xF) < 5u ? 0x1F : gPowerUpList[kind].stream + 0x20, 5);
        if (stream >= 0) {
            Stream_RequestPlayBack(stream, car, 1);
        }
    }
    if (kind == POWERUP_TURBO) {
        f32 scale = 1.0f;
        Vehicle *vehicle = car->car;

        Vehicle_AddSpeedBoost(vehicle, 0.5f * scale, MPH(17.0f) * scale, MPH(25.0f));
        car->car->turboTimer = 2.0f;
    }
    if (amount > 0 && car->type != ACTOR_PLAYER_CAR) {
        switch (kind) {
        case POWERUP_GRENADE:
        case POWERUP_SPIN:
            if (gGlobalsBuffer->difficulty == 2) {
                amount -= amount >> 2;
            }
            break;
        case POWERUP_INVINCIBLE:
        case POWERUP_TURBO:
        case POWERUP_TIRES:
        case POWERUP_1:
            amount += amount >> 2;
            break;
        }
    }
    switch (kind) {
    case POWERUP_TURBO:
        PowerUp_ClearEffect(car, POWERUP_GRENADE);
        break;
    case POWERUP_GRENADE:
        PowerUp_ClearEffect(car, POWERUP_TURBO);
        break;
    case POWERUP_SPIN:
        PowerUp_ClearEffect(car, POWERUP_TIRES);
        break;
    case POWERUP_TIRES:
        PowerUp_ClearEffect(car, POWERUP_SPIN);
        break;
    case POWERUP_INVINCIBLE:
        PowerUp_ClearEffect(car, POWERUP_GRENADE);
        PowerUp_ClearEffect(car, POWERUP_SPIN);
        PowerUp_ClearEffect(car, POWERUP_ICE);
        break;
    case POWERUP_MINE:
        return gPowerUpList[kind].amount;
    }
    for (i = 0; i < car->numEffects; i++) {
        if (car->effects[i].type == kind) {
            if (amount < 0) {
                car->effects[i].time = -1;
            } else if (car->effects[i].time >= 0) {
                car->effects[i].time += amount;
            }
            goto done;
        }
        if (kind == POWERUP_INVINCIBLE) {
            for (j = 0; j < car->numEffects; j++) {
                switch (car->effects[j].type) {
                case POWERUP_GRENADE:
                case POWERUP_SPIN:
                case POWERUP_TWISTER:
                case POWERUP_ICE:
                case POWERUP_MINE:
                    car->effects[j].time = 1;
                    break;
                }
            }
        }
    }
    car->effectFlags |= 1 << kind;
    i = car->numEffects;
    car->effects[i].type = kind;
    car->effects[i].time = amount;
    car->numEffects++;
    Powerup_Activate(car, kind);
done:
    return car->effects[i].time;
}
#endif

static inline CarActor *Race_FindLocalPlayer(u16 number)
{
    if (gNumPlayers > 0 && gLocalPlayers[0]->number == number) {
        return gLocalPlayers[0];
    }
    if (gNumPlayers > 1 && gLocalPlayers[1]->number == number) {
        return gLocalPlayers[1];
    }
    return NULL;
}

static inline void PowerUp_Explode(ParticleSystemInit *init, Vec4 *position, s32 kind, f32 speed)
{
    ParticleSystem *system;

    ParticleSystemInit_SetupExplosionBehavior(init, kind, 20, speed, 0.0f);
    CopyQuad(&init->position, position);
    system = ParticleSystem_AddParticleSystem(init);
    if (system) {
        ParticleSystem_AddBurst(system, -1, &init->position, 0, 20);
    }
}

void PowerUp_AreaEffect(Vec4 *position, s32 kind, Tumbler *source)
{
#ifdef VERSION_RELEASE
    Vec4 from;
#endif
    ShockwaveInit wave;
    ParticleSystemInit init;
    s32 i;
    u16 number;
    u8 recorded;
    s32 icon;
    f32 distance;
    f32 strength;
    s32 amount;
    CarActor *player;
    s32 n;

    wave.flags = SHOCKWAVE_FLAG_0 | SHOCKWAVE_ON_GROUND;
    wave.vehicle = NULL;
    wave.number = source->owner ? source->owner->number : (u16)0xFFFF;
#ifdef VERSION_RELEASE
    wave.team = source->owner ? source->owner->team : (u8)0xFF;
#endif
    wave.force = 0.0f;
    CopyQuad(&wave.position, position);
    wave.unk_24 = -1;
    wave.width = 0.75f;
    wave.radius = wave.width / 2.0f;
    wave.speed = 15.018656f;
    wave.height = 0.375f;
    wave.heightSpeed = -0.375f;
    wave.maxRadius = 7.5f;
    switch (kind) {
    case POWERUP_GRENADE:
        wave.red = 0.2f;
        wave.green = 0.9f;
        wave.blue = 0.2f;
        wave.alpha = 0.6f;
        Shockwave_Add(&wave);
        PowerUp_Explode(&init, position, 0x3B, 13.125f);
        UAudio_AddSampleSound(EXPLOSION_SOUND, position, 1.0f, 1.0f);
        break;
    case POWERUP_SPIN:
        wave.flags |= SHOCKWAVE_SUBTRACT;
        wave.red = 0.5f;
        wave.green = 0.5f;
        wave.blue = 0.5f;
        wave.alpha = 0.6f;
        Shockwave_Add(&wave);
        PowerUp_Explode(&init, position, 0x3C, 9.375f);
        UAudio_AddSampleSound(EXPLOSION_SOUND, position, 1.0f, 1.0f);
        break;
    case POWERUP_ICE:
        wave.red = 0.6f;
        wave.green = 0.6f;
        wave.blue = 1.0f;
        wave.alpha = 0.4f;
        wave.flags |= SHOCKWAVE_DUST;
        Shockwave_Add(&wave);
#ifdef VERSION_RELEASE
        UAudio_AddSampleSound(0x125, position, 1.0f, 1.0f);
#else
        {
            f32 volume = 1.0f;

            UAudio_AddSampleSound(0x2B, position, 1.0f, volume);
        }
#endif
        break;
    }
    recorded = 0;
    number = source->owner ? source->owner->number : (u16)0xFFFF;
#ifdef VERSION_RELEASE
    position->y += 0.3125f;
#endif
    for (i = 0; i < gNumCarsInRace; i++) {
        /*
         * FIXED BUG (prototype only): This test does not examine the invincible power-up. An explosion of a grenade,
         * ice or a spin item then has an effect on an invincible car. The release ignores invincible cars here, as a
         * direct hit does in the two versions.
         */
        if (gCarList[i] && number != gCarList[i]->number &&
#ifdef VERSION_RELEASE
            (!source->owner || source->owner->team != gCarList[i]->team) &&
            !(gCarList[i]->effectFlags & (1 << POWERUP_INVINCIBLE))) {
            f32 dx, dz;

            dz = position->z - gCarList[i]->position.z;
            dx = position->x - gCarList[i]->position.x;
            distance = dz * dz + dx * dx;
            if (distance < 7.5f * 7.5f) {
                distance = sqrtf(distance);
                if (distance > 0.3125f) {
                    CopyQuad(&from, &gCarList[i]->position);
                    from.y += 0.3125f;
                    if (TrkInfo_CollideWithFenceFunc(&from, position, NULL, "UPowerUp.c", 0)) {
                        Vec_AddScaledTo(&from, &gCarList[i]->position, &gCarList[i]->axes[2], gCarList[i]->radius);
                        if (TrkInfo_CollideWithFenceFunc(&from, position, NULL, "UPowerUp.c", 0)) {
                            continue;
                        }
                    }
                }
                amount = gPowerUpList[kind].amount;
                strength = (1.0f / 7.5f) * (7.5f - distance);
#else
            (!source->owner || source->owner->team != gCarList[i]->team)) {
            f32 dx, dz;

            dz = position->z - gCarList[i]->position.z;
            dx = position->x - gCarList[i]->position.x;
            distance = sqrtf(dz * dz + dx * dx);
            if (distance < 7.5f && (!(distance > 0.3125f) ||
                                    !TrkInfo_CollideWithFenceFunc(&gCarList[i]->position, position, NULL,
                                                                  "UPowerUp.c", 1584))) {
                amount = gPowerUpList[kind].amount;
                strength = (7.5f - distance) / 7.5f;
#endif
                strength += 0.25f;
                strength = strength < 0.0f ? 0.0f : (strength > 1.0f ? 1.0f : strength);
                if (!recorded && strength > 0.5f && !gGlobalsBuffer->replay) {
                    player = Race_FindLocalPlayer(number);
                    if (player) {
                        n = player->driver->number;
                        if (gInterestingEventCounter[n] < MAX_EVENTS) {
                            gInterestingEvent[n][gInterestingEventCounter[n]] = source->time;
                            gInterestingEventCounter[n]++;
                        }
                        recorded = 1;
                    }
                }
                amount = FloatToInt(amount * strength);
                if (amount > 0) {
                    PowerUp_AssignPowerUp(gCarList[i], kind, amount);
                    if (gCarList[i]->type == ACTOR_PLAYER_CAR) {
                        switch (kind) {
                        case POWERUP_GRENADE:
                            icon = 0xD;
                            break;
                        case POWERUP_SPIN:
                            icon = 0x10;
                            break;
                        case POWERUP_ICE:
                            icon = 0xE;
                            break;
                        }
                        HU_vPickUpPowerUp(gCarList[i]->driver->number, icon, strength);
                    }
                }
            }
        }
    }
}

STATIC s32 powerUp_Init(PowerUpActor *self, ActorInit *init, void *arg2)
{
    PickupDef *def;
#ifdef VERSION_RELEASE
    Resource *icon;
#endif

    init->resList->refs[0].value = (s32)Resources_Get(TAG_O3D, 0x1393);
    def = (PickupDef *)init->def;
    ActBase_BasicExeCmd(ACTOR_CMD_INIT, self, init, arg2);
    self->pickupFlags = def->pickupFlags;
    self->delay = -1;
    self->angle = 0.0f;
    self->savedTravelSound = self->travelSound;
    if (init->def->position[1] == 0.0f) {
        self->position.y += PICKUP_HEIGHT;
        Actor_UpdateCenter((Actor *)self);
    }
#ifdef VERSION_RELEASE
    icon = Resources_Find(TAG_O3D, 0x1394);
    if (icon) {
        Object_Init(&self->icon, icon->data, 0);
        CopyQuad(&self->icon.matrix.row[3], &self->position);
        Mat_Load(&self->icon.matrix);
        Vec_TransformLoaded(&self->icon.center, &self->icon.model->sphere);
        self->iconPitch = 0.0f;
        self->iconYaw = 0.0f;
    } else {
        self->icon.model = NULL;
    }
#endif
    SFX_InitPowerup(self);
    return 0;
}

STATIC s32 PowerUp_AcquirePowerUp(CarActor *car, s32 kind)
{
    s32 i;
    s32 random;

    for (i = 0; i < 2; i++) {
        if (car->powerUps[i] < 0) {
            car->powerUps[i] = kind;
            car->powerUpTimes[i] = gPowerUpList[kind].time;
            break;
        }
    }
    if (i >= 2) {
        return 0;
    }
    if (car->type == ACTOR_PLAYER_CAR) {
        if (!gGlobalsBuffer->replay) {
            gRaceStats[car->driver->number].powerUpsTaken++;
        }
#ifndef VERSION_RELEASE
        if (kind != POWERUP_JOKER) {
            if (car->driver->powerUpHintTime == -1) {
                car->driver->powerUpHintTime = 0;
            }
        }
#endif
        HU_vPickUpPowerUp(car->driver->number, (u8)kind, 1.0f);
    } else if (car->type == ACTOR_AI_CAR && car->powerUps[1] < 0) {
        random = Misc_RandFunc();
        if (kind == POWERUP_JOKER) {
            if (random & 0x10 || car->place == 0) {
                car->ai->powerUpDelay[0] = 30 * TICKS;
            } else {
                car->ai->powerUpDelay[0] = 3 * TICKS;
            }
        } else if (kind == POWERUP_SHOCKWAVE) {
            car->ai->powerUpDelay[0] = (random & 0x3FF) + 14 * TICKS;
        } else {
            car->ai->powerUpDelay[0] = (random & 0x3FFF) + 2 * TICKS;
        }
    }
    return 1;
}

STATIC s32 powerUp_Collision(PowerUpActor *self, void *collider)
{
    CarActor *car = collider;
    s32 kind;
    s32 place;
    s32 i;
    u32 random;
    SFXGlowInit full;
    SFXGlowInit glow;
    CarActor *other;
    f32 behind;
    f32 distance;
    s32 stream;

    if (!car || (car->type != ACTOR_PLAYER_CAR && car->type != ACTOR_AI_CAR)) {
        return 0;
    }
    if (car->powerUps[0] >= 0 && car->powerUps[1] >= 0) {
        CopyQuad(&full.position, &self->position);
        full.flags = 1;
        full.radius = self->radius;
        full.endRadius = 2.0f * self->radius;
        full.innerOffset = -full.radius;
        full.red = 1.0f;
        full.green = 0.66f;
        full.blue = 0.2f;
        full.alpha = 0.5f;
        full.duration = 0.25f;
#ifdef VERSION_RELEASE
        full.matrix = NULL;
#endif
        SFXGlow_Add(&full);
    } else {
        CopyQuad(&glow.position, &self->position);
        glow.flags = 1;
        glow.radius = self->radius;
        glow.endRadius = 2.0f * self->radius;
        glow.innerOffset = -glow.radius;
        glow.red = 0.66f;
        glow.green = 0.66f;
        glow.blue = 1.0f;
        glow.alpha = 0.5f;
        glow.duration = 0.5f;
#ifdef VERSION_RELEASE
        glow.matrix = NULL;
#endif
        SFXGlow_Add(&glow);
        if (car->type == ACTOR_PLAYER_CAR && gGamePauser < 0) {
            stream = Stream_GetRandomStreamIndex(0x42, 4);
            if (stream >= 0) {
                Stream_RequestPlayBack(stream, car, 1);
            }
        }
        place = car->place;
        ActCar_GetDeltaPosition(car, gCarList[place == 0 ? gNumCarsInRace - 1 : place - 1]);
        ActCar_GetDeltaPosition(car, gCarList[place == gNumCarsInRace - 1 ? 0 : place + 1]);
        random = Misc_RandFunc();
        random %= 100;
        if (place > 0 && gNumCarsInRace < 8) {
            /*
             * BUG (release and prototype): This puts the places in the opposite order when the race has 3 to 7 cars.
             * The second car gets the probabilities of the last place in a race with 8 cars. The last car gets the
             * probabilities of a better place. The code must keep the order of the cars.
             */
            place = 8 - place;
        }
        kind = 0;
        for (i = 0; i < POWERUP_KINDS; i++) {
            if (random < kind + gPowerUpProbabilityTable[i][place]) {
                kind = i;
                break;
            }
            kind += gPowerUpProbabilityTable[i][place];
        }
        if (i >= POWERUP_KINDS) {
            kind = POWERUP_TURBO;
        }
        if (car->type == ACTOR_AI_CAR) {
            switch (kind) {
            case POWERUP_TWISTER:
                kind = POWERUP_TURBO;
                break;
            case POWERUP_GRENADE:
            case POWERUP_ICE:
            case POWERUP_MINE:
            case POWERUP_JUNK:
            case POWERUP_SPIN:
            case POWERUP_INVINCIBLE:
                if (gNumPlayers > 0 && gLocalPlayers[0]->place < car->place &&
                    (gNumPlayers < 2 || gLocalPlayers[1]->place < car->place)) {
                    kind = POWERUP_TURBO;
                }
                break;
            case POWERUP_1:
            case POWERUP_SHOCKWAVE:
                if (gNumPlayers > 0 && gLocalPlayers[0]->place != car->place - 1 &&
                    (gNumPlayers < 2 || gLocalPlayers[1]->place != car->place - 1)) {
                    kind = POWERUP_TIRES;
                }
                break;
            }
        } else {
            if (car->place >= 5 && car->lap == gGlobalsBuffer->laps - 2 && gNumCarsInRace > 7) {
                kind = POWERUP_TWISTER;
            }
            switch (kind) {
            case POWERUP_1:
            case POWERUP_SHOCKWAVE:
            case POWERUP_INVINCIBLE:
                distance = 0.0f;
                other = Race_GetCarAhead(car);
                if (other) {
                    ActCar_GetDistanceInfo(car, other, &distance, NULL);
                }
                other = Race_GetCarBehind(car);
                if (other) {
                    ActCar_GetDistanceInfo(car, other, &behind, NULL);
                    if (!distance || behind < distance) {
                        distance = behind;
                    }
                }
                if (distance > 1000.0f) {
                    if (car->place < 2) {
                        kind = POWERUP_GRENADE;
                    } else {
                        kind = POWERUP_TURBO;
                    }
                }
                break;
            case POWERUP_TURBO:
                if (car->place == 0) {
                    distance = 0.0f;
                    other = Race_GetCarBehind(car);
                    if (other) {
                        ActCar_GetDistanceInfo(car, other, &distance, NULL);
                    }
                    if (distance > 500.0f) {
                        kind = POWERUP_TIRES;
                    }
                }
                break;
            }
        }
        if (kind == POWERUP_TWISTER) {
            if (gNbTwistersAlive > 0 || gNbTwistersThisRace > 0) {
                kind = POWERUP_TURBO;
            } else {
                for (i = 0; i < gNumCarsInRace; i++) {
                    if (gCarList[i]->powerUps[0] == POWERUP_TWISTER || gCarList[i]->powerUps[1] == POWERUP_TWISTER) {
                        kind = POWERUP_1;
                        break;
                    }
                }
            }
        }
        PowerUp_AcquirePowerUp(car, kind);
    }
    if (gGlobalsBuffer->powerUps == 3) {
        self->delay = 3 * TICKS / 2;
    } else {
        self->delay = 6 * TICKS;
    }
    UAudio_AddSampleSound(0x121, &car->position, 1.0f, 1.0f);
    if (self->flags & ACTOR_FLAG_SOUND) {
        UAudio_DelTravelSound(self->soundID);
        self->flags &= ~ACTOR_FLAG_SOUND;
        self->soundID = -1;
    }
    return 0;
}

STATIC void powerUp_Simulate(PowerUpActor *self, s32 ticks)
{
#ifdef VERSION_RELEASE
    f32 dt = ticks * (1.0f / 1200.0f);

    self->angle += PI / 2.0f * dt;
    self->iconRoll += 4.66f * PI * dt;
    self->iconPitch += 0.6f * PI * dt;
    self->iconYaw += 0.4f * PI * dt;
    mat44flt_EulerAngles(self->angle, 0.0f, 0.0f, self->axes);
    mat44flt_EulerAngles(self->iconYaw, self->iconPitch, self->iconRoll, self->icon.matrix.row);
    SFX_SimulatePowerup(self, dt);
#else
    f32 dt = ticks / 1200.0f;

    SFX_SimulatePowerup(self, dt);
    self->angle += PI / 2.0f * dt;
    mat44flt_EulerAngles(self->angle, 0.0f, 0.0f, self->axes);
#endif
}

s32 PowerUp_PowerUpExeCmd(s32 cmd, PowerUpActor *self, void *arg1, void *arg2)
{
    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return sizeof(PowerUpActor);
    case ACTOR_CMD_INIT:
        return powerUp_Init(self, arg1, arg2);
    case ACTOR_CMD_SETLIFE:
        return 0;
    case ACTOR_CMD_COLLIDES:
        if (self->delay >= 0) {
            return 0;
        }
        if (((Actor *)arg1)->type != ACTOR_PLAYER_CAR && ((Actor *)arg1)->type != ACTOR_AI_CAR) {
            return 0;
        }
        if (((Actor *)arg1)->type == ACTOR_AI_CAR && self->pickupFlags & PICKUP_PLAYERS) {
            return 0;
        }
        return 1;
    case ACTOR_CMD_COLLISION:
        return self->delay >= 0 ? 0 : powerUp_Collision(self, arg1);
    case ACTOR_CMD_SIMULATE:
        if (self->delay >= 0) {
            self->delay -= (s32)arg1;
            if (self->delay >= 0) {
                return 0;
            }
            self->travelSound = self->savedTravelSound;
        }
        powerUp_Simulate(self, (s32)arg1);
        break;
    case ACTOR_CMD_RENDER:
        if (self->delay >= 0) {
            return 0;
        }
#ifdef VERSION_RELEASE
        if (self->icon.model) {
            VM_vAddObjectToCurrentViewportObjectsList(&self->icon, -1);
        }
#endif
        SFX_RenderPowerup(self);
        break;
    case ACTOR_CMD_DESTROY:
        SFX_CleanupPowerup(self);
        break;
    }
    return ActBase_BasicExeCmd(cmd, self, arg1, arg2);
}

STATIC s32 stopwatch_Init(StopwatchActor *self, ActorInit *init, void *arg2)
{
    PickupDef *def;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, self, init, arg2);
    def = (PickupDef *)init->def;
    self->seconds = def->seconds;
    self->pickupFlags = def->pickupFlags;
    self->delay = 0;
    self->angle = 0.0f;
    self->savedTravelSound = self->travelSound;
    return 0;
}

STATIC s32 stopwatch_Collision(StopwatchActor *self, void *other)
{
    CarActor *car = other;
    CarDriver *driver;

    if (!car || (car->type != ACTOR_PLAYER_CAR && car->type != ACTOR_AI_CAR)) {
        return 0;
    }
#ifdef VERSION_RELEASE
    if (car->type == ACTOR_PLAYER_CAR && !car->finishTime) {
        driver = car->driver;
        driver->timeLeft += self->seconds * TICKS;
        driver->bonusTime = 2 * TICKS;
        driver->bonusSeconds = self->seconds;
        driver->bonusShown = 0;
#else
    if (car->type == ACTOR_PLAYER_CAR) {
        driver = car->driver;
        driver->timeLeft += self->seconds * TICKS;
#endif
        HU_vPlayStopWatchSequence(driver->number, self->seconds);
        if (!gGlobalsBuffer->replay) {
            gRaceStats[driver->number].powerUpsTaken++;
        }
    }
    UAudio_AddSampleSound(0x121, &car->position, 1.0f, 1.0f);
    if (self->travelSound) {
        if (self->flags & ACTOR_FLAG_SOUND) {
            UAudio_DelTravelSound(self->soundID);
            self->flags &= ~ACTOR_FLAG_SOUND;
            self->soundID = -1;
        }
    }
    if (self->pickupFlags & PICKUP_RETURNS) {
        self->delay = (((self->seconds + (self->seconds >> 31)) ^ (self->seconds >> 31)) + 1) * TICKS;
        return 0;
    }
    self->life = -1;
    return 1;
}

STATIC void stopwatch_Simulate(StopwatchActor *self, s32 ticks)
{
    self->angle += 1.5707964f * (ticks / 1200.0f);
    mat44flt_EulerAngles(self->angle, 0.0f, 0.0f, self->axes);
}

s32 PowerUp_StopwatchExeCmd(s32 cmd, StopwatchActor *self, void *arg1, void *arg2)
{
    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return PICKUP_ACTOR_SIZE;
    case ACTOR_CMD_INIT:
        return stopwatch_Init(self, arg1, arg2);
    case ACTOR_CMD_SETLIFE:
        return 0;
    case ACTOR_CMD_COLLIDES:
        if (self->delay > 0) {
            return 0;
        }
        if (((Actor *)arg1)->type != ACTOR_PLAYER_CAR && ((Actor *)arg1)->type != ACTOR_AI_CAR) {
            return 0;
        }
        return 1;
    case ACTOR_CMD_COLLISION:
        if (self->delay > 0) {
            return 0;
        }
        if (!stopwatch_Collision(self, arg1)) {
            return 0;
        }
    case ACTOR_CMD_SIMULATE:
        if (self->delay > 0) {
            self->delay -= (s32)arg1;
            if (self->delay > 0) {
                return 0;
            }
            self->travelSound = self->savedTravelSound;
        }
        stopwatch_Simulate(self, (s32)arg1);
        break;
    case ACTOR_CMD_RENDER:
        if (self->delay > 0) {
            return 0;
        }
        break;
    }
    return ActBase_BasicExeCmd(cmd, self, arg1, arg2);
}

STATIC s32 Twister_FindValidConnectingPoint(void *self, s32 index)
{
    AINetwork *network = self;
    AINode *node;
    s32 best;
    s32 i;

    if (index < 0 || index >= network->count) {
        return -1;
    }
    node = &network->nodes[index];
    best = -1;
    for (i = 0; i < 2; i++) {
        if (node->links[i] >= 0) {
            if (!(node->flags & 4) && !(node->flags & 0x80) && !(node->flags & 1) && !(node->flags & 0x20)) {
                return node->links[i];
            }
            best = i;
        }
    }
    if (best >= 0) {
        return node->links[best];
    }
    return -1;
}

STATIC s32 twister_Init(TwisterActor *self, ActorInit *init, void *arg2)
{
    TwisterDef *def;
    void *model;
    void *model2;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, self, init, arg2);
    def = (TwisterDef *)init->def;
    self->flags |= ACTOR_FLAG_NOT_LISTED;
    self->timeLeft = 30 * TICKS;
    self->network = gAICarNetwork;
    self->target = def->target;
    self->topSpeedMPH = self->target->topSpeedMPH;
    self->node = ActCar_FindNearestPoint(&self->target->position, 1);
    self->node = Twister_FindValidConnectingPoint(self->network, self->node);
    self->nextNode = Twister_FindValidConnectingPoint(self->network, self->node);
    CopyQuad(&self->position, &self->network->nodes[self->node]);
    self->position.w = 1.0f;
    self->flags |= ACTOR_FLAG_OBSTACLE | ACTOR_FLAG_ALWAYS_DRAWN;
    model = Resources_Get(TAG_O3D, 0x1390)->data;
    model2 = Resources_Get(TAG_O3D, 0x1390)->data;
#ifdef VERSION_RELEASE
    self->twister = Twister_Create((Vehicle *)self->target->vehicle, self->target->team, &self->position, model,
                                   model2);
#else
    self->twister = Twister_Create((Vehicle *)self->target->vehicle, &self->position, model,
                                   model2);
#endif
    gNbTwistersAlive++;
    gNbTwistersThisRace++;
    return 0;
}

static inline f32 Vec_GetDistance2D(Vec4 *a, Vec4 *b)
{
    f32 dx = a->x - b->x;
    f32 dz = a->z - b->z;

    return sqrtf(dx * dx + dz * dz);
}

static inline f32 Twister_GetDistance(TwisterActor *self, AINode *node)
{
    f32 dz = self->position.z - node->z;
    f32 dx = self->position.x - node->x;

    return sqrtf(dz * dz + dx * dx);
}

static inline f32 Twister_GetSpeed(TwisterActor *self, AINode *node, AINode *next, f32 from, f32 to)
{
    f32 speed;
    f32 fromSpeed;
    f32 factor;
    f32 average;

    speed = MPH(8.0f + self->target->topSpeedMPH);
    if (self->target->effectFlags & (1 << POWERUP_TURBO)) {
        speed += MPH(18.0f);
    }
    speed *= 1.0f / 1200.0f;
    if (to > 0.0f || from > 0.0f) {
        fromSpeed = speed;
        if (node->slowdown) {
            factor = 1.0f - 0.01f * (f32)(u32)node->slowdown;
            factor += 0.05f;
            if (factor < 1.0f) {
                fromSpeed *= factor;
            }
        }
        if (next->slowdown) {
            factor = 1.0f - 0.01f * (f32)(u32)next->slowdown;
            factor += 0.05f;
            if (factor < 1.0f) {
                speed *= factor;
            }
        }
        /*
         * BUG (release and prototype): The limits in the next line are correct only if speed is more than fromSpeed.
         * If the next node is slower, the result is always fromSpeed. Thus, the twister does not decrease its speed
         * smoothly before a slow node, but in one step when that node becomes the nearest one.
         */
        average = (to * fromSpeed + from * speed) / (to + from);
        speed = average < fromSpeed ? fromSpeed : (average > speed ? speed : average);
    }
    return speed;
}

STATIC void twister_Simulate(TwisterActor *self, s32 ticks)
{
    s32 i;
    f32 top;
    f32 distance;
    f32 bonus;
    f32 step;
    f32 from;
    f32 to;
    f32 speed;
    AINode *node;
    AINode *next;

    if (gRaceResultsSimTimeout > 6000) {
        self->life = -1;
    }
    if (self->timeLeft >= 0) {
        self->timeLeft -= ticks;
    }
    for (i = 0; i < gNumCarsInRace; i++) {
        if (gCarList[i] && gCarList[i] == self->target) {
            distance = Vec_GetDistance2D(&self->position, &gCarList[i]->position);
            bonus = 10.0f * (distance / 0.0625f) / 500.0f;
            bonus = bonus < 0.0f ? 0.0f : (bonus > 10.0f ? 10.0f : bonus);
            SET_TOP_SPEED(self->target, self->topSpeedMPH + bonus);
            if (distance > 312.5f) {
                self->timeLeft = -1;
            }
        }
    }
    node = &self->network->nodes[self->node];
    from = Twister_GetDistance(self, node);
    next = &self->network->nodes[self->nextNode];
    to = Twister_GetDistance(self, next);
    speed = Twister_GetSpeed(self, node, next, from, to);
    if (to < from) {
        self->node = self->nextNode;
        self->nextNode = Twister_FindValidConnectingPoint(self->network, self->nextNode);
        next = &self->network->nodes[self->nextNode];
    }
    Vec_Sub3(&self->direction, &self->position, next);
    Vec_Normalize3(&self->direction, &self->direction);
    step = ticks * speed;
    self->position.x += self->direction.x * step;
    self->position.y += self->direction.y * step;
    self->position.z += self->direction.z * step;
    if (self->twister) {
        CopyQuad(&self->twister->home, &self->position);
    }
    if (self->timeLeft < 0) {
        self->life = -1;
    }
    UAudio_Twister(&self->position, self->timeLeft >= 0);
}

s32 PowerUp_TwisterExeCmd(s32 cmd, TwisterActor *self, void *arg1, void *arg2)
{
    f32 top;

    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return PICKUP_ACTOR_SIZE;
    case ACTOR_CMD_INIT:
        return twister_Init(self, arg1, arg2);
    case ACTOR_CMD_SETLIFE:
        return 0;
    case ACTOR_CMD_SIMULATE:
        twister_Simulate(self, (s32)arg1);
        break;
    case ACTOR_CMD_DESTROY:
        if (gGameStatus == 4 && self->target && self->target->number >= 10000 && self->target->number < 10008) {
            SET_TOP_SPEED(self->target, self->topSpeedMPH);
        }
        gNbTwistersAlive--;
        if (self->twister) {
            self->twister->flags |= TWISTER_DYING;
        }
        break;
    case ACTOR_CMD_RENDER:
        break;
    }
    return ActBase_BasicExeCmd(cmd, self, arg1, arg2);
}

STATIC Vehicle *Powerup_CalcInitialConditions(f32 speed, Vehicle *vehicle, Vec4 *velocity, Vec4 *from, Vec4 *to)
{
    Vehicle *other;
    f32 ahead;
    f32 dx, dz;
    f32 x, z;
    f32 toX, toZ;
    Vec4 direction;
    f32 inverse;
    f32 radius;
    f32 time;
    s32 i;
    f32 forwardX;
    f32 forwardZ;
    f32 reach;
    TrkPoly *poly = NULL;
    Vehicle *target = NULL;

    if (speed < 0.1f) {
        speed = 0.1f;
    }
    reach = speed * 7.8125f;
    radius = 4.6875f * speed;
    time = 1.0f;
    ahead = 3.125f * speed;
    forwardZ = vehicle->body->matrix.row[2].z;
    x = vehicle->body->matrix.row[3].x;
    z = vehicle->body->matrix.row[3].z;
    forwardX = vehicle->body->matrix.row[2].x;
    inverse = 1.0f / time;
    from->x = x;
    from->y = vehicle->body->matrix.row[3].y + 0.3125f;
    from->z = z;
    from->w = time;
    toX = x + (forwardX * reach);
    toZ = z + (forwardZ * reach);
    for (i = 0; i < gNumCarsInRace; i++) {
        other = gCarList[i]->car;
        if (vehicle != other) {
            dz = other->body->matrix.row[3].z - toZ;
            dx = other->body->matrix.row[3].x - toX;
            if (sqrtf(dx * dx + dz * dz) < radius) {
                target = other;
            }
        }
    }
    if (target) {
        CopyQuad(to, &target->body->matrix.row[3]);
        Vec_AddScaledTo(to, &target->body->matrix.row[3], &target->body->velocity, time);
        Vec_Normalize(&direction, &target->body->velocity);
        Vec_AddScaledTo(to, to, &direction, ahead);
        to->y = target->collision->ground;
    } else {
        toX += vehicle->body->velocity.x * (0.25f + time);
        toZ += vehicle->body->velocity.z * (0.25f + time);
        to->x = toX;
        to->z = toZ;
        to->y = 0.0f;
        to->w = 1.0f;
        to->y = TrkInfo_GetTerrainInfoFunc(&poly, to, NULL, "UPowerUp.c", 2756);
        if (!poly) {
            to->y = vehicle->body->matrix.row[3].y;
        }
    }
    dx = to->x - x;
    dz = to->z - z;
    velocity->x = dx * inverse;
    velocity->z = dz * inverse;
    velocity->y = (to->y - from->y + GRAVITY / 2.0f * time * time) / time;
    velocity->w = 0.0f;
    return target;
}

STATIC s32 Physics_MakeBouncable(PickupActor *self, f32 speed)
{
    TumblerInit init;
    Vec4 target;
    PyroTrailInit trail;
    BouncerInfo *info;
    Tumbler *tumbler;

    info = BouncerBehavior_GetInfo(1);
    if (!info) {
        return 0;
    }
    init.object = ACTOR_OBJECT(self);
    init.model = self->model;
    init.poly = &self->terrain;
    CopyQuad(&init.position, &self->position);
    init.shape = info->shape;
    init.unk_30.x = 1.0f;
    init.unk_30.y = 1.0f;
    init.unk_30.z = 1.0f;
    init.unk_30.w = 0.0f;
    init.gravity = info->gravity;
    init.bounce = info->bounce;
    init.friction = info->friction;
    init.lifetime = 0.0f;
    init.mass = POUNDS_TO_MASS(info->weight);
    init.tumblerFlags = 0;
    init.objectFlags = 0;
    tumbler = Tumbler_Create(&init);
    if (!tumbler) {
        return 0;
    }
    self->vehicle = (ActorBody *)tumbler;
    tumbler->actor = (GroundActor *)self;
    tumbler->actor->flags |= ACTOR_FLAG_COLLIDES;
    if (self->owner->type == ACTOR_PLAYER_CAR || self->owner->type == ACTOR_AI_CAR) {
        Powerup_CalcInitialConditions(speed, (Vehicle *)self->owner->vehicle,
                                      &((Physics *)self->vehicle->body)->velocity,
                                      &((Physics *)self->vehicle->body)->matrix.row[3], &target);
    }
    if (self->kind == POWERUP_ICE) {
        self->freeze = SFX_CreateFreeze(self->axes);
        self->trail = NULL;
    } else {
        trail.startSize = 0.0625f;
        trail.endSize = 0.03125f;
        trail.colors[0][0] = 0.5f;
        trail.colors[0][1] = 0.3f;
        trail.colors[0][2] = 0.0f;
        trail.colors[1][0] = 0.0f;
        trail.colors[1][1] = 0.0f;
        trail.colors[1][2] = 0.0f;
        trail.colors[2][0] = 0.0f;
        trail.colors[2][1] = 0.0f;
        trail.colors[2][2] = 0.0f;
        trail.times[0] = 0.1f;
        trail.times[1] = 0.0f;
        trail.times[2] = 0.0f;
        trail.spacing = 0.0625f;
        trail.yaw = 0.0f;
        trail.pitch = 0.0f;
        trail.speed = 0.0f;
        trail.spread = 0.0f;
        trail.gravity = 0.0f;
        trail.drag = 0.0f;
        trail.flags = TRAIL_LOCAL;
        trail.matrix = &tumbler->body->matrix;
        Vec_SetOrigin(&trail.position);
        self->trail = PyroTrail_Add(&trail);
        self->freeze = NULL;
    }
    return 1;
}

STATIC s32 pickupActor_Init(PickupActor *self, ActorInit *init, void *arg2)
{
    PickupActorDef *def;
    s32 i;
    s32 player;
    s32 held;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, self, init, arg2);
    def = (PickupActorDef *)init->def;
    self->flags |= ACTOR_FLAG_ASK_COLLIDE;
    self->kind = def->kind;
    self->fallSpeed = MPH(10.0f) / 1200.0f;
    self->ownerDelay = 2 * TICKS;
    self->owner = def->owner;
    if (!gGlobalsBuffer->replay) {
        self->made = gSimuTick;
    } else if (self->owner && self->owner->type == ACTOR_PLAYER_CAR) {
        player = self->owner->driver->number;
        for (i = 0; i < gInterestingEventCounter[player]; i++) {
            if (gSimuTick == gInterestingEvent[player][i]) {
                CameraDummyTarget_Set(player, self, 2.0f);
            }
        }
    }
    self->trail = NULL;
    self->freeze = NULL;
    self->ground = TrkInfo_GetTerrainInfoFunc(&self->terrain, &self->position, NULL, "UPowerUp.c", 2886);
    self->bounces = def->held > 600;
    if (self->bounces) {
        held = def->held;
        held = held < 600 ? 600 : (held > 3600 ? 3600 : held);
        if (self->kind != POWERUP_GRENADE && self->kind != POWERUP_SPIN && self->kind != POWERUP_INVINCIBLE) {
            goto done;
        }
        if (Physics_MakeBouncable(self, (held - 600.0f) / 3000.0f)) {
            goto done;
        }
        self->bounces = 0;
    }
    self->floor = self->ground + self->model->boxMax.v[1] - self->model->boxMin.v[1];
    self->position.y += 0.3125f;
    Actor_UpdateCenter((Actor *)self);
done:
    return 0;
}

s32 PowerUp_PickupActorExeCmd(s32 cmd, PickupActor *self, void *arg1, void *arg2)
{
    CarActor *car;
    Vec4 position;
    s32 player;
    s32 icon;
    s32 ticks;
    s32 sound;
    ActorBody *body;

    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return PICKUP_ACTOR_SIZE;
    case ACTOR_CMD_INIT:
        return pickupActor_Init(self, arg1, arg2);
    case ACTOR_CMD_SETLIFE:
        return 0;
    case ACTOR_CMD_COLLISION:
        car = arg1;
        if (!car || (car->type != ACTOR_PLAYER_CAR && car->type != ACTOR_AI_CAR)) {
            return 0;
        }
        if (!(car->effectFlags & (1 << POWERUP_INVINCIBLE))) {
            if (!gGlobalsBuffer->replay && gSimuTick - self->made < 4 * TICKS && self->owner &&
                self->owner->type == ACTOR_PLAYER_CAR) {
                player = self->owner->driver->number;
                if (gInterestingEventCounter[player] < MAX_EVENTS) {
                    gInterestingEvent[player][gInterestingEventCounter[player]] = self->made;
                    gInterestingEventCounter[player]++;
                }
            }
            PowerUp_AssignPowerUp(car, self->kind, gPowerUpList[self->kind].amount);
            if (car->type == ACTOR_PLAYER_CAR && self->kind != POWERUP_MINE) {
                switch (self->kind) {
                case POWERUP_GRENADE:
                    icon = 0xD;
                    break;
                case POWERUP_ICE:
                    icon = 0xE;
                    break;
                case POWERUP_SPIN:
                    icon = 0x10;
                    break;
                }
                HU_vPickUpPowerUp(car->driver->number, icon, 1.0f);
            }
        }
        if (self->kind == POWERUP_MINE) {
            CopyQuad(&position, &self->position);
            position.y = self->ground;
            Powerup_Explosion(&position, self->ownerDelay > 0 ? (Actor *)self->owner : NULL, 4.0f, 6.25f);
        }
        self->life = -1;
        sound = 0;
        switch (self->kind) {
        case POWERUP_GRENADE:
        case POWERUP_SPIN:
            sound = 0x1E;
            break;
        case POWERUP_ICE:
            break;
        }
        if ((u16)sound) {
            UAudio_AddSampleSound(sound, &car->position, 1.0f, 1.0f);
        }
        break;
    case ACTOR_CMD_SIMULATE:
        if (self->ownerDelay > 0) {
            self->ownerDelay -= (s32)arg1;
        }
        if (self->bounces) {
            if (self->vehicle && self->vehicle->flags & OBJECT_SETTLED) {
                self->flags &= ~ACTOR_FLAG_COLLIDES;
                self->vehicle->destroy(self->vehicle);
                self->vehicle = NULL;
                if (self->trail) {
                    self->trail->flags |= TRAIL_ENDED;
                }
                if (self->freeze) {
                    self->freeze->flags |= PARTICLE_DESTROY;
                }
            }
        } else if (self->position.y > self->floor) {
            ticks = (s32)arg1;
            self->fallSpeed -= 0.0005f * ticks;
            /*
             * PROBABLE BUG (release and prototype): This line adds fallSpeed one time for each simulation step and
             * does not use ticks. Thus, the object falls more slowly when the frame rate is low. The first upward
             * speed is a value for one tick, so it has almost no effect.
             */
            self->position.y += self->fallSpeed;
            if (self->position.y < self->floor) {
                self->position.y = self->floor;
            }
            Actor_UpdateCenter((Actor *)self);
        }
        break;
    case ACTOR_CMD_COLLIDES:
        car = arg1;
        return (u8)((self->ownerDelay <= 0 || car != self->owner) &&
                    (car->type == ACTOR_PLAYER_CAR || car->type == ACTOR_AI_CAR));
    case ACTOR_CMD_DESTROY:
        if (self->trail) {
            self->trail->flags |= TRAIL_ENDED;
        }
        if (self->freeze) {
            self->freeze->flags |= PARTICLE_DESTROY;
        }
        arg2 = NULL;
        break;
    case ACTOR_CMD_RENDER:
        arg2 = NULL;
        break;
    }
    return ActBase_BasicExeCmd(cmd, self, arg1, arg2);
}

void PowerUp_InitModule(void)
{
    gNbTwistersAlive = 0;
    gNbTwistersThisRace = 0;
}

GLOBAL(s32 gNbTwistersAlive);
GLOBAL(s32 gNbTwistersThisRace);
