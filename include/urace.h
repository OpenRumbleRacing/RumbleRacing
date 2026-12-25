/*
 * This file declares the types that contain the setup and the results of a race. They describe
 * the selectable cars, the global variables of the track scripts, and the statistics of each
 * player. They also contain the button for each player action and the target that a camera
 * follows. The front end and the game use these types.
 */

#ifndef URACE_H
#define URACE_H
#include "types.h"
#include "vu0.h"
#include "ucarsetup.h"

typedef struct {
    char *name;
    u16   class;
    u8    id;
    u8    strength;
    u8    blockRange;
    u8    nameColor;
    u8    engineSound;
    u8    engine;
    u8    physics;
    u8    unk_0D[7];
    u8    exhausts[3];
    u8    unk_17;
    f32   lowering;
} DriverID;
ASSERT_SIZE(DriverID, 0x1C);

typedef struct {
    s32 difficulty;
    s32 unk_04;
    s32 numPlayers;
    s32 laps;
    s32 random[4];
    s32 easterEggs;
    s32 powerUps;
    s32 raceType;
    s32 replay;
    s32 unk_30;
    s32 voiceFrequency;
    s32 numShortcuts;
    s32 shortcutsUsed;
    s32 unk_40;
    s32 links[4];
} Variables;

typedef struct {
    s32 lapTimes[8];
    s32 places[8];
    s32 bestLap;
    s32 time;
    s32 stunts;
    s32 score;
    s32 powerUpsTaken;
    s32 powerUpsUsed;
    s32 resets;
} RaceStats;
ASSERT_SIZE(RaceStats, 0x5C);

typedef struct {
    s32 horn;
    s32 left;
    s32 right;
    s32 accelerate;
    s32 brake;
    s32 reverse;
    s32 reset;
    s32 powerUps[2];
    s32 lookBack;
    s32 stunt;
    s32 camera;
    s32 pause;
} UserKeys;
ASSERT_SIZE(UserKeys, 0x34);

struct Actor;
struct Vehicle;
typedef struct {
    struct Actor    *actor;
    struct Vehicle  *vehicle;
    Mat44           *matrix;
    Vec4            *velocity;
    Vec4            *spin;
} CameraTarget;
ASSERT_SIZE(CameraTarget, 0x14);

#endif
