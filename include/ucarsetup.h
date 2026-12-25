/*
 * This file declares the list of cars for the next race. For each car, the list contains the
 * player, the car type, the car level, the team and the difficulty. The front end selects
 * the cars, and the race modules read this list to load them.
 */

#ifndef UCARSETUP_H
#define UCARSETUP_H
#include "types.h"

typedef struct {
    s8 player;
    u8 carType;
    u8 level;
    u8 team;
    u8 difficulty;
    u8 stream;
    u8 flags;
    u8 unk_07;
} CarSelection;
ASSERT_SIZE(CarSelection, 8);

#define CAR_RIVAL            1
#define CAR_SECOND_RIVAL     2
#define CAR_DISCARD_TEXTURES 4

typedef struct {
    u8           count;
    CarSelection cars[8];
} CarSetup;
ASSERT_SIZE(CarSetup, 0x41);

extern CarSetup gCarSetup;

enum {
    CAR_TYPE_BANGER = 0,
    CAR_TYPE_SILVER_STREAK = 1,
    CAR_TYPE_WIDOW_MAKER = 2,
    CAR_TYPE_SERPENT = 3,
    CAR_TYPE_MANTEE = 4,
    CAR_TYPE_MUSCLE_CAR = 5,
    CAR_TYPE_TIBERIUS = 6,
    CAR_TYPE_DEMON = 7,
    CAR_TYPE_VAN_GO = 8,
    CAR_TYPE_HOG_EN_ATOR = 9,
    CAR_TYPE_PURPLE_HAZE = 10,
    CAR_TYPE_DRAGON = 11,
    CAR_TYPE_MANDRAKE = 12,
    CAR_TYPE_MAELSTROM = 13,
    CAR_TYPE_CATACLYSM = 14,
    CAR_TYPE_ESCARGOT = 15,
    CAR_TYPE_EL_DIABLO = 16,
    CAR_TYPE_ROAD_KILL = 17,
    CAR_TYPE_JOLLY_ROGER = 18,
    CAR_TYPE_MALICE = 19,
    CAR_TYPE_DIREWOLF = 20,
    CAR_TYPE_BLUE_DEVIL = 21,
    CAR_TYPE_COBALT = 22,
    CAR_TYPE_PATRIOT = 23,
    CAR_TYPE_HIGH_ROLLER = 24,
    CAR_TYPE_HORNET = 25,
    CAR_TYPE_BUCK_SHOT = 26,
    CAR_TYPE_SPORTICUS = 27,
    CAR_TYPE_GAMECUS = 28,
    CAR_TYPE_VAN_ITTY = 29,
    CAR_TYPE_REDNECK_ROCKET = 30,
    CAR_TYPE_THOR = 31,
    CAR_TYPE_BAGO = 32,
    CAR_TYPE_ROAD_CAPTAIN = 33,
    CAR_TYPE_LAND_SHARK = 34,
    CAR_TYPE_VORTEX = 35,
    CAR_TYPES = 36
};

#endif
