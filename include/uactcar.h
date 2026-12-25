/*
 * This file declares the data types for the cars in a race. The types contain the race
 * position, the lap times, the power-ups and the data of the player or computer driver. It
 * also contains the types for the network of nodes that the computer's cars follow.
 */

#ifndef UACTCAR_H
#define UACTCAR_H
#include "types.h"

#include "ukernel.h"
#include "upowerup.h"
#include "utrkpoly.h"

typedef struct {
    f32 x;
    f32 y;
    f32 z;
    f32 width;
    s16 links[2];
    u16 flags;
    u8  slowdown;
    u8  unk_17;
    u16 byX;
    u8  unk_1A[6];
} AINode;
ASSERT_SIZE(AINode, 0x20);

#define AI_NODE_CLOSED      0x01
#define AI_NODE_NARROW      0x02
#define AI_NODE_SHORTCUT    0x04
#define AI_NODE_SHORTCUT_POWERUPS 0x08
#define AI_NODE_SKIP        0x10
#define AI_NODE_BY_VEHICLE  0x20
#define AI_NODE_FOR_SLOWER  0x40
#define AI_NODE_FOR_FASTER  0x80
#define AI_NODE_NO_STUNTS   0x200
#define AI_NODE_NEEDS_SPEED 0x400

typedef struct {
    s16    type;
    s16    count;
    AINode nodes[1];
} AINetwork;

typedef struct {
    u8  number;
    u8  hudDetail;
    u8  unk_02;
    u8  moved;
    u8  leftX;
    u8  leftY;
    u8  rightX;
    u8  rightY;
    s32 timeLeft;
    s32 buttons;
    s32 lastButtons;
    s32 savedButtons;
    s32 wrongWayTime;
#ifndef VERSION_RELEASE
    s32 powerUpHintTime;
#endif
    s32 stuntTime;
    s32 stuntScore;
#ifdef VERSION_RELEASE
    s16 stuntLevel;
    s16 stuntPhrase;
    s32 bonusTime;
    s16 bonusSeconds;
    s16 bonusShown;
#endif
    s32 unk_28;
    u8  unk_2C[4];
    s32 rumble;
    s32 rumbleTime;
#ifndef VERSION_RELEASE
    u8  unk_38[4];
#endif
} CarDriver;
#ifdef VERSION_RELEASE
ASSERT_SIZE(CarDriver, 0x40);
#else
ASSERT_SIZE(CarDriver, 0x3C);
#endif

enum {
    AI_PEDAL_THROTTLE  = 0,
    AI_PEDAL_BRAKE     = 1,
    AI_PEDAL_HANDBRAKE = 2
};

#define AI_STUNT_ROLL_NEGATIVE 0x1
#define AI_STUNT_ROLL_POSITIVE 0x2
#define AI_STUNT_FLIP_POSITIVE 0x4
#define AI_STUNT_FLIP_NEGATIVE 0x8
#define AI_STUNT_ROLL          (AI_STUNT_ROLL_NEGATIVE | AI_STUNT_ROLL_POSITIVE)
#define AI_STUNT_FLIP          (AI_STUNT_FLIP_POSITIVE | AI_STUNT_FLIP_NEGATIVE)

#define AI_STOPPED    0x20
#define AI_BLOCKING   0x400
#define AI_DRAFTING   0x1000
#define AI_PASSING    0x2000
#define AI_AVOIDING   0x4000
#define AI_TO_POWERUP 0x8000

typedef struct {
    f32        goal[3];
    u8         unk_0C[4];
    AINetwork *network;
    s32        flags;
    f32        remaining;
    f32        distance;
    f32        distances[3];
    f32        steering;
    f32        goalYaw;
    f32        pedal;
    u8         pedalType;
    s8         resets;
    u8         strength;
    u8         skill;
    u8         blockRange;
    u8         rank;
    u8         difficulty;
    u8         level;
    u8         rival;
    u8         secondRival;
    u8         unk_42[2];
    f32        topSpeed;
    f32        topSpeedMPH;
    s16        last;
    s16        node;
    s16        next;
    s16        ahead[3];
    s32        nodeTime;
    s32        reverseTime;
    s32        fenceCheckDelay;
    s32        slowTime;
    s32        hitTime;
    s32        honkDelay;
    s32        honkTime;
    s32        powerUpDelay[2];
    s32        targetPowerUp;
    s32        stuntFlags;
    s32        stuntDelay;
    s32        rollTime;
    s32        flipTime;
    void      *hitCar;
    s32        unk_94;
    u8         unk_98[8];
} CarAI;
ASSERT_SIZE(CarAI, 0xA0);

typedef struct CarActor {
    ACTOR_FIELDS
    struct Vehicle *car;
    s8   place;
    s8   lastPlace;
    s16  lap;
    s32  placeTime;
    s32  lastPlaceTime;
    s32  progress;
    s32  segment;
    s32  lastLapStart;
    s32  lapStart;
    s32  finishTime;
    s32  bestLap;
    f32  topSpeedMPH;
    f32  topSpeed;
    f32  heading;
    s32  effectFlags;
    s32  powerUpTimes[2];
    s32  powerUpHeld[2];
    s8   powerUps[2];
    u8   numEffects;
    u8   selection;
    PowerUpEffect effects[POWERUP_EFFECT_SLOTS];
    union {
        CarDriver *driver;
        CarAI     *ai;
    };
    struct CarActor *nextAI;
} CarActor;
ASSERT_SIZE(CarActor, 0x160);

#define CAR_SEGMENT(car) ((car)->terrain->segment)

static inline AINode *AINetwork_Node(AINetwork *network, s32 i)
{
    return &network->nodes[i];
}

void ActCar_GetPlayerInput(void);
s32 ActCar_FindNearestPoint(Vec4 *position, s32 skip);
void ActCar_UpdateCarList(s32 dt);
s32 ActCar_GetDeltaPosition(CarActor *car, CarActor *other);
void ActCar_HandleStuntCompletion(CarActor *car, s32 score);
void ActCar_Reset(CarActor *car);
void ActCar_SimulateAllCars(s32 dt);
void ActCar_GetDistanceInfo(CarActor *car, CarActor *lead, f32 *distance, f32 *time);
void ActCar_InitModule(void);
void ActCar_PlaceCars(void);
void StartLine_InitModule(void);
void ActCar_FinishRace(void);
#ifdef VERSION_RELEASE
void ActCar_SaveHudDetail(void);
void ActCar_RestoreFinishTimes(void);
#endif

#endif
