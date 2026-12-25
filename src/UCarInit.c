/*
 * This file makes the physical vehicle of a car. It finds the parts of the car model, for
 * example the body, the tires and the exhaust. It selects the engine data, the physics data
 * and the type of model assembly for the car. Then it calls the vehicle module to make the
 * vehicle. The race uses this file for each car, and the front end uses it for the cars that
 * it shows.
 */

#include "types.h"
#include "uactcar.h"
#include "ucirc.h"
#include "utrkinfo.h"
#include "uvehicle.h"
#include "urace.h"
#include "vu0cross.h"
#include "lltexgrp.h"

typedef struct {
    u8 unk_00[0x74];
} EngineProfile;

typedef struct {
    u8 unk_00[0x38];
} PhysicsProfile;

extern EngineProfile  gEngineProfile[2];
extern PhysicsProfile gPhysicsSetup[13];

enum {
    CAR_PART_BODY    = 1,
    CAR_PART_TIRE_0  = 2,
    CAR_PART_TIRE_2  = 3,
    CAR_PART_TIRE_1  = 4,
    CAR_PART_TIRE_3  = 5,
    CAR_PART_6       = 6,
    CAR_PART_7       = 7,
    CAR_PART_8       = 8,
    CAR_PART_9       = 9,
    CAR_PART_10      = 10,
    CAR_PART_11      = 11,
    CAR_PART_12      = 12,
    CAR_PARTS        = 13
};

typedef struct {
    s32              flags;
    VehicleObject   *body;
    u8               unk_08[8];
    Mat44            mounts;
    Vec4             exhaustOffset;
    Object3D        *unk_60;
    Object3D        *exhaustModel;
    Object3D        *unk_68;
    Object3D        *tireModels[4];
    LightingEnv     *lightEnv;
    VehicleAssembly *extra;
    s32              kind;
} BasicAssemblyInit;
ASSERT_SIZE(BasicAssemblyInit, 0x90);

#define FIRST_CAR 10000

extern DriverID     pDriverID[36];
extern ExhaustSetup gExhaustSetup[12];

void PhysicsInterface_GetHotSpot(void *body, s32 index, Vec4 *out);
void Object_Init(void *object, Object3D *model, s32 flags);

EngineProfile  *CarInit_GetEngineProfile(s32 index);
PhysicsProfile *CarInit_GetPhysicsProfile(s32 index);
Vehicle        *CarInit_CreateVehiclePhysics(CarActor *car, Object3D *models, Vec4 *direction, void *memory);

STATIC void CarInit_SetupBasicAssemblyInit(VehicleObject *body, Object3D **parts, s32 carType,
                                           BasicAssemblyInit *init)
{
    Object3D *model;

    init->body = body;
    init->extra = NULL;
    init->tireModels[0] = parts[CAR_PART_TIRE_0];
    model = parts[CAR_PART_TIRE_1];
    if (!model) {
        model = parts[CAR_PART_TIRE_0];
    }
    init->tireModels[1] = model;
    init->tireModels[2] = parts[CAR_PART_TIRE_2];
    model = parts[CAR_PART_TIRE_3];
    if (!model) {
        model = parts[CAR_PART_TIRE_2];
    }
    init->tireModels[3] = model;
    PhysicsInterface_GetHotSpot(init->body, 0, &init->mounts.row[0]);
    PhysicsInterface_GetHotSpot(init->body, 1, &init->mounts.row[1]);
    PhysicsInterface_GetHotSpot(init->body, 2, &init->mounts.row[2]);
    PhysicsInterface_GetHotSpot(init->body, 3, &init->mounts.row[3]);
    init->exhaustModel = parts[CAR_PART_6];
    init->unk_60 = parts[CAR_PART_12];
    if (init->exhaustModel) {
        PhysicsInterface_GetHotSpot(init->body, 5, &init->exhaustOffset);
        init->unk_68 = parts[CAR_PART_7];
    } else {
        init->unk_68 = NULL;
    }
    if (carType != CAR_TYPE_THOR && carType != CAR_TYPE_LAND_SHARK) {
        init->flags = 1;
        if (carType == CAR_TYPE_HOG_EN_ATOR || carType == CAR_TYPE_SPORTICUS) {
            init->flags |= 2;
        }
    } else {
        init->flags = 0;
    }
}

STATIC void CarInit_SetupCarLevel2AssemblyInit(VehicleObject *body, Object3D **parts, s32 carType,
                                               VehicleAssemblyInit *init)
{
    CarInit_SetupBasicAssemblyInit(body, parts, carType, (BasicAssemblyInit *)init);
    init->moverModels[0] = parts[CAR_PART_8];
    init->moverModels[1] = parts[CAR_PART_9];
    if (init->moverModels[0] && init->moverModels[1]) {
        CopyQuad(&init->moverOffsets[1], Object3D_HotSpot(init->moverModels[0], 0));
    }
    PhysicsInterface_GetHotSpot(init->body, 4, &init->moverOffsets[0]);
}

STATIC void CarInit_SetupRocketCarAssemblyInit(VehicleObject *body, Object3D **parts, s32 carType,
                                               VehicleAssemblyInit *init)
{
    CarInit_SetupBasicAssemblyInit(body, parts, carType, (BasicAssemblyInit *)init);
    init->moverModels[0] = parts[CAR_PART_10];
    init->moverModels[1] = parts[CAR_PART_11];
    init->moverModels[2] = parts[CAR_PART_7];
    PhysicsInterface_GetHotSpot(init->body, 4, &init->moverOffsets[0]);
    PhysicsInterface_GetHotSpot(init->body, 5, &init->moverOffsets[1]);
}

STATIC void CarInit_SetupRoadCaptainExtraAssemblyInit(VehicleObject *body, Object3D **parts, s32 unused,
                                                      RoadCaptainExtraAssemblyInit *init)
{
    init->body = body;
    init->model = parts[CAR_PART_10];
    PhysicsInterface_GetHotSpot(body, 6, &init->offset);
}

Vehicle *CarInit_CreateVehiclePhysicsFrontEnd(s32 player, Vec4 *position, s32 number, Object3D *models, void *memory)
{
    CarActor *car;
    Vehicle *vehicle;
    Vec4 direction;

#ifdef VERSION_RELEASE
    car = Circular_MemAllocFunc(sizeof(CarActor), 2, 64);
#else
    car = Circular_MemAllocFunc(sizeof(CarActor), 2, 16);
#endif
    car->driver = Circular_MemAllocFunc(sizeof(CarDriver), 2, 16);
#ifndef VERSION_RELEASE
    car->driver->powerUpHintTime = -1;
#endif
    car->driver->wrongWayTime = -1;
    car->driver->unk_28 = 0;
    car->driver->hudDetail = 0;
    car->driver->number = player;
    car->driver->lastButtons = 0;
    car->driver->buttons = 0;
    car->driver->moved = 0;
    car->terrain = NULL;
    car->number = number;
    car->selection = (s8)car->number - FIRST_CAR;
    CopyQuad(&car->position, position);
    direction.x = 0.0f;
    direction.y = 0.0f;
    direction.z = 1.0f;
    direction.w = 0.0f;
    vehicle = CarInit_CreateVehiclePhysics(car, models, &direction, memory);
    TrkInfo_InitLightingEnv(car->lighting);
    TrkInfo_ComputeLightingEnvironment(ACTOR_OBJECT(car), car->terrain, 0);
    vehicle->powerups |= 0xC0000000;
    vehicle->suspension.gripScale.x = 1.0f;
    vehicle->suspension.gripScale.y = 1.0f;
    vehicle->suspension.gripScale.z = 0.75f;
    vehicle->suspension.gripScale.w = 0.75f;
    return vehicle;
}

Vehicle *CarInit_CreateVehiclePhysics(CarActor *car, Object3D *models, Vec4 *direction, void *memory)
{
    VehicleInit init;
    Object3D *parts[CAR_PARTS];
    RoadCaptainExtraAssemblyInit extraInit;
    CarSelection *choice;
    DriverID *info;
    VehicleObject *body;
    Vehicle *vehicle;
    s32 level;
    s32 carType;
    s32 exhausts;
#ifdef VERSION_RELEASE
    s32 flags;
#endif
    VehicleAssembly *extra = NULL;
    s32 i;

    TG_vSetTextureGroupIDOffset(2, 0);
    for (i = 0; i < CAR_PARTS; i++) {
        parts[i] = NULL;
    }
    while (models) {
        parts[models->partID] = models;
        models = models->next;
    }
    CopyQuad(&init.position, &car->position);
#ifdef VERSION_RELEASE
    if (car->type == 1) {
        flags = 0x80;
    } else {
        flags = 0x100;
    }
    Object_Init(ACTOR_OBJECT(car), parts[CAR_PART_BODY], flags);
#else
    Object_Init(ACTOR_OBJECT(car), parts[CAR_PART_BODY], 0);
#endif
    choice = &gCarSetup.cars[car->number - FIRST_CAR];
    level = choice->level;
    carType = choice->carType;
    info = &pDriverID[carType];
    body = ACTOR_OBJECT(car);
    init.params = (VehicleParams *)CarInit_GetPhysicsProfile(info->physics);
    init.engine = (EngineData *)CarInit_GetEngineProfile(info->engine);
    exhausts = info->exhausts[choice->level];
    if (carType == CAR_TYPE_ROAD_CAPTAIN) {
        CarInit_SetupRoadCaptainExtraAssemblyInit(body, parts, 0, &extraInit);
        extra = (VehicleAssembly *)Vehicle_CreateRoadCaptainExtraAssembly(&extraInit);
    }
    if (carType == CAR_TYPE_VORTEX) {
        VehicleAssemblyInit rocket;

        rocket.lightEnv = memory;
        CarInit_SetupRocketCarAssemblyInit(body, parts, carType, &rocket);
        rocket.extra = extra;
        rocket.kind = level;
        init.assembly = (VehicleAssembly *)Vehicle_CreateRocketCarAssembly(&rocket);
    } else if (carType == CAR_TYPE_THOR) {
        VehicleAssemblyInit rocket;

        rocket.lightEnv = memory;
        CarInit_SetupRocketCarAssemblyInit(body, parts, carType, &rocket);
        rocket.extra = extra;
        rocket.kind = level;
        init.assembly = (VehicleAssembly *)Vehicle_CreateRocketCarAssembly(&rocket);
    } else {
        switch (level) {
        case 0: {
            BasicAssemblyInit basic;

            basic.lightEnv = memory;
            CarInit_SetupBasicAssemblyInit(body, parts, carType, &basic);
            basic.extra = extra;
            basic.kind = level;
            init.assembly = Vehicle_CreateBasicVehicleAssembly((VehicleAssemblyInit *)&basic);
            break;
        }
        case 1:
        case 2: {
            VehicleAssemblyInit level2;

            level2.lightEnv = memory;
            CarInit_SetupCarLevel2AssemblyInit(body, parts, carType, &level2);
            level2.extra = extra;
            level2.kind = level;
            init.assembly = (VehicleAssembly *)Vehicle_CreateCarLevel2Assembly(&level2);
            break;
        }
        }
    }
    init.poly = &car->terrain;
    init.car = car;
    if (init.assembly->exhaust.model) {
        init.exhausts = &gExhaustSetup[exhausts];
    } else {
        init.exhausts = NULL;
    }
    vehicle = Vehicle_Create(&init);
    car->vehicle = (struct ActorBody *)vehicle;
    CopyQuad(&vehicle->body->matrix.row[2], direction);
    CopyQuadTo(&vehicle->collision->groundNormal, &vehicle->body->matrix.row[1]);
    Vec_CrossInto(&vehicle->body->matrix.row[1], &vehicle->body->matrix.row[2], &vehicle->body->matrix.row[0]);
    return vehicle;
}

EngineProfile *CarInit_GetEngineProfile(s32 index)
{
    return &gEngineProfile[index];
}

PhysicsProfile *CarInit_GetPhysicsProfile(s32 index)
{
    return &gPhysicsSetup[index];
}

GLOBAL(u8 gExhaustStyle[0xB4]);
GLOBAL(u8 gExhaustSetup[0x180]);
GLOBAL(EngineProfile gEngineProfile[2]);
GLOBAL(PhysicsProfile gPhysicsSetup[13]);
