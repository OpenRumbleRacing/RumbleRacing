/*
 * This file declares the data of a car: the engine, the driver controls, the suspension, the
 * collision data, the exhausts and the models. It also defines the flags for the power-ups and
 * the stunts of a car. The declarations include the functions that make a car and its models,
 * and the functions that start and stop its power-ups. The vehicle module and the other
 * modules that use cars include this file.
 */

#ifndef UVEHICLE_H
#define UVEHICLE_H
#include "types.h"

#include "ukernel.h"
#include "uobject3d.h"
#include "uparticl.h"
#include "uobject.h"
#include "uphysics.h"
#include "usfx.h"
#include "vu0.h"
#include "ulightenv.h"

typedef Object VehicleObject;

typedef struct {
    u8  type;
    u8  unk_01[3];
    f32 maxSpeed;
    f32 idleSpeed;
    f32 shiftUpSpeed;
    f32 shiftDownSpeed;
    f32 inverseInertia;
    f32 friction;
    u8  unk_1C[4];
    f32 gears[5];
    f32 torque[1];
} EngineData;

#define ENGINE_DATA_CONVERTED 0x80
#define ENGINE_GEARS 5

typedef struct {
    f32 a, b, c;
} EngineCurve;

typedef struct {
    s32         type;
    f32         scale;
    EngineData *data;
    EngineCurve curves[16];
    f32         speed;
    f32         smoothSpeed;
    f32         unk_0D4;
    f32         unk_0D8;
    s8          gear;
    u8          unk_0DD[3];
    f32         ratio;
    f32         ratios[ENGINE_GEARS];
    f32         gearTopSpeed;
    f32         throttle;
    f32         angularSpeed;
    f32         torque;
    f32         loadTorque;
    f32         netTorque;
    f32         netTorqueLimit;
    f32         slipSpeed;
    f32         absSlipSpeed;
} VehicleEngine;
ASSERT_SIZE(VehicleEngine, 0x11C);

typedef struct {
    EngineData *data;
    f32         wheelRadius;
    f32         scale;
} VehicleEngineInitInfo;

typedef struct {
    u8            flags;
    u8            unk_001[3];
    f32           steering;
    f32           brake;
    f32           throttle;
    u8            unk_010[4];
    f32           brakeForce;
    f32           maxSteerSlow;
    f32           maxSteerFast;
    f32           steerRateSlow;
    f32           steerRateFast;
    f32           fastSpeed;
    f32           slowSpeed;
    f32           targetSteer;
    f32           maxSteer;
    f32           steer;
    f32           unk_03C;
    VehicleEngine engine;
    f32           driveForce;
    f32           frontBrakeForce;
    f32           rearBrakeForce;
    s32           unk_168;
} VehicleControl;
ASSERT_SIZE(VehicleControl, 0x16C);

#define CONTROL_STEER     0x01
#define CONTROL_HANDBRAKE 0x02
#define CONTROL_BRAKE     0x04
#define CONTROL_THROTTLE  0x08
#define CONTROL_RESET     0x10

#define WHEELS_FRONT 0x3
#define WHEELS_REAR  0xC
#define WHEELS_LEFT  0x5
#define WHEELS_RIGHT 0xA
#define WHEELS_ALL   0xF
#define WHEELS_BODY  0x10

typedef struct {
    f32 maxSteerSlow;
    f32 maxSteerFast;
    f32 steerRateSlow;
    f32 steerRateFast;
    f32 fastSpeed;
    f32 slowSpeed;
    f32 unk_18;
    f32 brakeForce;
} VehicleControlInit;

typedef struct {
    Vec4 side;
    Vec4 normal;
    Vec4 forward;
    Vec4 position;
} SuspensionContact;

typedef struct {
    f32             wheelBase;
    u8              unk_004[0xC];
    Vec4            wheelRadius;
    Vec4            wheelHalfWidth;
    Vec4            maxTravel;
    Vec4            inverseMaxTravel;
    Vec4            springRate;
    Vec4            compressionDamping;
    Vec4            reboundDamping;
    Vec4            maxSpringForce;
    Vec4            minSpringForce;
    Vec4            springForceRange;
    struct TrkPoly *polys[4][2];
    struct TrkPoly *contactPolys[4];
    u8              notLookedUp[4][2];
    u8              unk_0E8[0x28];
    s32             surfaces[4];
    Vec4            normals[2][4];
    Vec4            ground[2][4];
    Mat44           mounts;
    Vec4            wheelVelocities[4];
    Vec4            localVelocities[4];
    Mat44           wheels[4];
    Mat44           worldWheels[4];
    ParticleSystem *effects[4];
    f32             effectTimers[4];
    f32             launchTimers[2];
    f32             turnRate;
    f32             meanSlip;
    u8              wheelsOnGround;
    u8              unk_511[0xF];
    Vec4            slipAlong;
    f32             slipAcross[4];
    Vec4            slip;
    Vec4            groundRoughness;
    Vec4            groundDrag;
    Vec4            gripScale;
    u8              unk_580[0x10];
    Vec4            slidingGrip;
    Vec4            staticGrip;
    Vec4            wheelSpin;
    Vec4            wheelAngle;
    Vec4            travel;
    Vec4            springForces;
    Vec4            front;
    Vec4            rear;
    Vec4            left;
    Vec4            right;
    SuspensionContact contacts[4];
    Vec4            normalForces;
    f32             grip;
    f32             sideForceScale;
    f32             sideTorqueScale;
    f32             airTime;
} VehicleSuspension;
ASSERT_SIZE(VehicleSuspension, 0x750);

typedef struct {
    Vec4  wheelRadius;
    Vec4  wheelHalfWidth;
    Vec4  maxTravel;
    Vec4  maxSpringForce;
    Vec4  minSpringForce;
    Vec4  compressionDamping;
    Vec4  reboundDamping;
    Mat44 mounts;
    f32   gravity;
    f32   grip;
    f32   sideForceScale;
    f32   sideTorqueScale;
} VehicleSuspensionInit;

typedef struct {
    f32 maxTravel;
    f32 maxSpringForce;
    f32 springDamping;
    f32 grip;
    f32 sideForceScale;
    f32 sideTorqueScale;
    f32 maxSteerFast;
    f32 steerRateFast;
    f32 weight;
    f32 hitMassScale;
    f32 engineScale;
    f32 centerOffsetZ;
    f32 centerOffsetY;
    f32 dampening;
} VehicleParams;

struct Vehicle;
struct VehicleAssembly;
typedef void (*VehicleUpdateFunc)(struct Vehicle *vehicle, f32 dt, struct VehicleAssembly *assembly);
typedef void (*VehicleRenderFunc)(struct VehicleAssembly *assembly, s32 arg);

typedef struct VehicleAssembly {
    VehicleObject          *body;
    VehicleUpdateFunc       update;
    VehicleRenderFunc       render;
    void                  (*destroy)(struct VehicleAssembly *assembly);
    Mat44                   mounts;
    Mat44                   wideMounts;
    Vec4                    exhaustOffset;
    f32                     glowScale[3];
    u8                      unk_0AC[4];
    VehicleObject           unk_0B0;
    VehicleObject           exhaust;
    VehicleObject           unk_1D0;
    VehicleObject           glows[2];
    VehicleObject           tires[4];
    Object3D               *tireModels[4];
    struct VehicleAssembly *extra;
    s32                     kind;
    u8                      unk_5D8[8];
} VehicleAssembly;
ASSERT_SIZE(VehicleAssembly, 0x5E0);

typedef struct {
    VehicleAssembly base;
    VehicleObject   engine;
    VehicleObject   spinner;
    Object3D       *models[2];
    f32             angle;
    u8              unk_70C[4];
    Mat44           spinnerMatrix;
    Mat44           engineMatrix;
} CarLevel2Assembly;
ASSERT_SIZE(CarLevel2Assembly, 0x790);

typedef struct {
    VehicleAssembly base;
    VehicleObject   first;
    VehicleObject   second;
    Object3D       *models[2];
    u8              unk_708[8];
    Vec4            firstOffset;
    Vec4            secondOffset;
    f32             angle;
    u8              unk_734[0xC];
} RocketCarAssembly;
ASSERT_SIZE(RocketCarAssembly, 0x740);

typedef struct {
    VehicleObject    *body;
    VehicleUpdateFunc update;
    VehicleRenderFunc render;
    void             *destroy;
    f32               timer;
    s32               frame;
    u8                unk_18[8];
    Vec4              offset;
    VehicleObject     object;
} RoadCaptainExtraAssembly;
ASSERT_SIZE(RoadCaptainExtraAssembly, 0xC0);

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
    Object3D        *moverModels[3];
    u8               unk_94[0xC];
    Vec4             moverOffsets[2];
} VehicleAssemblyInit;

typedef struct {
    VehicleObject *body;
    Object3D      *model;
    u8             unk_08[8];
    Vec4           offset;
} RoadCaptainExtraAssemblyInit;

typedef struct {
    ParticleSystem *effects[2];
    f32             lastEngineSpeed;
    s32             hotSpot;
    Vec4            position;
    Vec4            direction;
} ExhaustPort;
ASSERT_SIZE(ExhaustPort, 0x30);

typedef struct {
    s32 hotSpot;
    f32 pitch;
    f32 yaw;
} ExhaustPortInit;

typedef struct {
    ExhaustInfo    *info;
    s32             count;
    ExhaustPortInit ports[2];
} ExhaustSetup;
ASSERT_SIZE(ExhaustSetup, 0x20);

#define VEHICLE_MAX_TRICKS 48
#define VEHICLE_EXHAUSTS 2

struct CarActor;
struct VehicleCollision;

typedef struct Vehicle {
    s32                      unk_000;
    void                   (*destroy)(struct Vehicle *vehicle);
    void                   (*update)(struct Vehicle *vehicle, f32 dt);
    BoxPhysics              *body;
    struct VehicleCollision *collision;
    VehicleAssembly         *assembly;
    struct Vehicle          *other;
    s32                      flags;
    u8                       unk_020[4];
    f32                      tipTimer;
    u8                       unk_028[8];
    s32                      renderArg;
    VehicleControl           control;
    VehicleSuspension        suspension;
    u8                       unk_8F0[4];
    struct SkidMark         *skidMarks[4];
    struct SkidMark         *extraSkidMark;
    ParticleSystem          *scrapeEffect;
    ParticleSystem          *hitEffect;
    ParticleSystem          *bottomOutEffect;
    ParticleSystem          *freeze;
    f32                      fenceTimer;
    f32                      groundTimer;
    f32                      objectTimer;
    s32                      unk_924;
    s32                      unk_928;
    s32                      unk_92C;
    f32                      centerHeight;
    u8                       unk_934[0x2C];
    s32                      numExhausts;
    u8                       unk_964[0xC];
    ExhaustPort              exhausts[VEHICLE_EXHAUSTS];
    ExhaustInfo             *exhaustInfo;
    PyroTrail               *trails[2];
    f32                      draft;
    f32                      turbo;
    f32                      topSpeed;
    f32                      enginePower;
    u8                       unk_9EC[4];
    f32                      recovery;
    s32                      powerups;
    f32                      shiftTimer;
    f32                      tireOffset;
    f32                      surfaceScale;
    struct SFXSurface       *surface;
    struct CarActor         *car;
    f32                      altitude;
    f32                      uprightness;
    s8                       stuntRoll;
    s8                       stuntPitch;
    s8                       unk_A16;
    s8                       stuntInput;
    s32                      stuntHoldTime;
    f32                      rollAngle;
    f32                      pitchAngle;
    f32                      tumbleAngle;
    s32                      trickScore;
    u8                       inWater;
    u8                       onReset;
    u8                       held;
    u8                       unk_A2F;
    f32                      waterTimer;
    struct InvincibleSFX    *invincible;
    f32                      turboTimer;
    f32                      trickTimer;
    f32                      rightingTorque;
    f32                      rightingDelay;
    f32                      dampening;
    f32                      shownSpeed;
    f32                      speedSum;
    s32                      speedCount;
    f32                      restingTime;
    f32                      unk_A5C;
    Mat44                    lastMatrix;
    f32                      lowering;
    f32                      unk_AA4;
    f32                      stopTimer;
    u8                       trickEvents[VEHICLE_MAX_TRICKS];
    s8                       numTrickEvents;
    u8                       unk_ADD[3];
    f32                      trickFailTimer;
    u8                       unk_AE4[0xC];
    Vec4                     tumbleAxis;
    f32                      trailFade;
    u8                       unk_B04[0x10];
    f32                      freezeTimer;
} Vehicle;

typedef struct {
    VehicleAssembly *assembly;
    struct TrkPoly **poly;
    u8               unk_08[8];
    Vec4             position;
    ExhaustSetup    *exhausts;
    u8               unk_24[8];
    struct CarActor *car;
    VehicleParams   *params;
    EngineData      *engine;
    u8               unk_38[8];
} VehicleInit;
ASSERT_SIZE(VehicleInit, 0x40);

#define COLLISION_GROUND      0x1
#define COLLISION_FENCES      0x2
#define COLLISION_UNK_2       0x4
#define COLLISION_FLAT_FENCES 0x8
#define COLLISION_ONE_AXIS    0x10
#define COLLISION_UNK_6       0x40
#define COLLISION_OBJECT      0x800000
#define COLLISION_NO_GROUND   0x8000000

#define VEHICLE_PLAYER         0x1
#define VEHICLE_RIGHTING       0x2
#define VEHICLE_POWERUP_TIRES  0x4
#define VEHICLE_POWERUP_3      0x8
#define VEHICLE_POWERUP_GRIP   0x10
#define VEHICLE_POWERUP_TURBO  0x20
#define VEHICLE_POWERUP_GRENADE 0x40
#define VEHICLE_POWERUP_FREEZE 0x80
#define VEHICLE_POWERUP_SPIN   0x400
#define VEHICLE_STUNT          0x800
#define VEHICLE_STUNT_TRAILS   0x1000
#define VEHICLE_POWERUP_INVINCIBLE 0x2000
#define VEHICLE_SHIFTING_UP    0x4000
#define VEHICLE_TURBO_PUSH     0x8000
#define VEHICLE_OFF_ROAD       0x10000
#define VEHICLE_TUMBLING       0x20000
#define VEHICLE_STUNT_TURNING  0x40000
#define VEHICLE_POWERUP_PUSHED 0x8000000
#define VEHICLE_DRAWN          0x10000000
#define VEHICLE_FRONT_END      0x40000000
#define VEHICLE_OWNS_CAR       0x80000000

#define TRICK_ROLL_BACK     0
#define TRICK_ROLL          1
#define TRICK_PITCH         2
#define TRICK_PITCH_BACK    3
#define TRICK_TUMBLE        4
#define TRICK_TUMBLE_BACK   5
#define TRICK_DOUBLE        6

typedef struct VehicleCollision {
    void (*collide)(void *object, struct VehicleCollision *collision, Physics *body, f32 dt);
    void (*terrain)(struct VehicleCollision *collision, Vec4 *position);
    void (*update)(struct VehicleCollision *collision, Mat44 *matrix);
    struct TrkPoly **poly;
    Vec4   middle;
    f32    minX;
    f32    maxX;
    f32    minY;
    f32    maxY;
    f32    minZ;
    f32    maxZ;
    f32    halfSize[3];
#ifdef VERSION_RELEASE
    u8     unk_044[0x2C];
    f32    contactTime;
    f32    airTime;
    f32    ground;
    u8     unk_07C[4];
#else
    u8     unk_044[0x2C];
    f32    airTime;
    f32    ground;
    u8     unk_078[8];
#endif
    Vec4   fencePoint;
    Vec4   fenceNormal;
    s16    fenceHit;
    u8     unk_0A2;
    u8     fenceKind;
    u8     unk_0A4[4];
    f32    fenceSpeed;
    s32    fenceFlags;
    u8     unk_0B0[0x20];
    Vec4   groundPoint;
    u8     unk_0E0[0x10];
    s16    groundHit;
    u8     unk_0F2;
    u8     groundKind;
    f32    groundDepth;
    f32    groundSpeed;
    u8     unk_0FC[0x24];
    Vec4   groundNormal;
    Vec4   position;
    u8     unk_140[0x10];
    Vec4   localPoint;
    Vec4   point;
    u8     unk_170[0x20];
    Vec4   normal;
    s32    flags;
    f32    speed;
    f32    radius;
    u8     unk_1AC[0x14];
    f32    fenceFriction;
    u8     unk_1C4[0xC];
    f32    groundFriction;
    f32    groundTorque;
#ifdef VERSION_RELEASE
    u8     unk_1D8[8];
    f32    slipperyTime;
    u8     shape;
    s32    unk_1E4;
    u8     unk_1EC[0xA4];
#else
    u8     unk_1D8[8];
    u8     shape;
    s32    unk_1E4;
    u8     unk_1E8[0xA8];
#endif
    Vec4   corners[2][4];
} VehicleCollision;

#define COLLISION_BOX      0
#define COLLISION_SPHERE   1
#define COLLISION_CYLINDER 2

void Vehicle_Reset(Vehicle *vehicle);
void Vehicle_StopTravelSounds();
void Vehicle_PauseSfx(Vehicle *vehicle, s32 pause);
VehicleAssembly *Vehicle_CreateBasicVehicleAssembly(VehicleAssemblyInit *init);
CarLevel2Assembly *Vehicle_CreateCarLevel2Assembly(VehicleAssemblyInit *init);
RocketCarAssembly *Vehicle_CreateRocketCarAssembly(VehicleAssemblyInit *init);
RoadCaptainExtraAssembly *Vehicle_CreateRoadCaptainExtraAssembly(RoadCaptainExtraAssemblyInit *init);
void Vehicle_DestroyExhaustPort(ExhaustPort *port);
void Vehicle_InitExhaustPort(Vehicle *vehicle, ExhaustPortInit *info, ExhaustPort *port);
void Vehicle_InitExhaustPortOnBodyL2(Vehicle *vehicle, ExhaustPortInit *info, ExhaustPort *port);
Vehicle *Vehicle_Create(VehicleInit *init);
void Vehicle_InitModule(void);
void Vehicle_CleanupModule(void);
f32  Vehicle_PredictHangTime(Vehicle *vehicle);
void Vehicle_AddSpeedBoost(Vehicle *vehicle, f32 a, f32 excess, f32 boost);
void Powerup_Activate(struct CarActor *car, s32 kind);
void Powerup_Deactivate(struct CarActor *car, s32 which);
void Powerup_CreateJunkInTrunk(Vehicle *vehicle, f32 speed);
void Powerup_ThrowGrenade(Vehicle *vehicle, s32 kind, s32 model, f32 speed);

#define VEHICLE_ENGINE_TOP(vehicle) ((vehicle)->control.engine.data->gears[ENGINE_GEARS - 1])

void Vehicle_Draw(Vehicle *vehicle);
void Powerup_Explosion(Vec4 *position, Actor *actor, f32 force, f32 maxRadius);

#endif
