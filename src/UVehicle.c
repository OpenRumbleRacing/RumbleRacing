/*
 * This file controls the vehicles of the game. It creates each vehicle and simulates its
 * engine, steering, suspension, tires and body. It also calculates the results of collisions
 * with cars, fences and the ground. The module finds the tricks that a car does in the air and
 * calculates the points for them. It moves and draws the parts of each car model, and it
 * controls the trails, the exhausts and the particles. It also starts and stops the effects of
 * the power-ups on a vehicle.
 */

#include "uvehicle.h"
#include "ucollide.h"
#include "uskid.h"
#include "ucirc.h"
#include "umisc.h"
#include "ures.h"
#include "uviewprt.h"
#include "usfx.h"
#include "usurface.h"
#include "utumbler.h"
#include "uactcar.h"
#include "uphyobj.h"
#include "vu0extra.h"
#include "urace.h"
#include "fe_utils.h"
#include "vu0cross.h"
#include "umath.h"
#include "utrkinfo.h"
#include "uphysics.h"
#include "uobject3d.h"
#include "llobj.h"
#include "ucamera.h"
#include "uhudmain.h"

extern u32 gCpuLoadMonitoring[20];
#define CPU_LOAD gCpuLoadMonitoring[19]

typedef struct {
    u8 unk_00[0x10];
    f32 timer;
} GrenadeState;

extern Variables *gGlobalsBuffer;
extern s32 gNumCarsInRace;
extern CarActor *gCarList[14];
extern s32 gSimuTick;
extern s32 gInterestingEvent[2][16];
extern s32 gInterestingEventCounter[2];
extern void *gpTireGlow;
extern f32 gTotalTime;
extern VehicleObject gsFakeObjectWithSimpleShadowFlags;
extern f32 gsTotalSimTime;
extern s32 gNumPlayers;

extern AINetwork *gAICarNetwork;
extern DriverID pDriverID[CAR_TYPES];
extern FE_Data gFEData;
extern u8 gSplitScreen;

VehicleCollision *VectorClusterCollider_Create(VectorClusterColliderInit *init);
void Collider_ComputeTerrainInfo(VehicleCollision *collision, Vec4 *position);
s32 Network_FindValidConnectingPoint(AINetwork *network, s32 node);
void *Mem_cpy(void *dst, const void *src, s32 size);
void Object_Init(VehicleObject *object, Object3D *model, s32 flags);
void VM_vAddObjectToCurrentViewportObjectsList(void *object, s32 lod);
#ifdef VERSION_RELEASE
u8 *UAudio_LookupFenceNoiseInfo(u8 kind);
u8 *UAudio_LookupGroundNoiseInfo(u8 kind);
#else
void UAudio_CollisionSound(s32 sound, Vec4 *position, f32 speed);
s8 *UAudio_LookupFenceNoiseInfo(u8 kind);
s8 *UAudio_LookupGroundNoiseInfo(u8 kind);
#endif
s32 Sfx_GetScrapeParticleID(u8 kind);
s32 Stream_GetRandomStreamIndex(s32 kind, s32 interval);
void Stream_RequestPlayBack(s32 index, CarActor *car, s32 onlyIfIdle);
void UAudio_AddSampleSound(s32 sound, Vec4 *position, f32 a, f32 b);
void mat44flt_EulerAngles(Mat44 *matrix, f32 x, f32 y, f32 z);
void PhysicsInterface_GetHotSpot(VehicleObject *object, s32 spot, Vec4 *out);
void PhysicsInterface_GetTrackPosAndOrientation(Vec4 *in, Vec4 *out, Mat44 *matrix, s32 unused);
void PowerUp_ResetPowerUps(CarActor *car);
void *SFX_CreateFreeze(Mat44 *matrix);
GroundActor *Tumbler_CreateActor(VehicleObject *object, Object3D *model, Vec4 *position, Vec4 *velocity, s32 kind,
                                 TumblerInit *init, s32 fixed);
#ifdef VERSION_RELEASE
void Tumbler_CreateFragmentedActors(VehicleObject *object, Object3D *model, Vec4 *position, Vec4 *velocity, s32 kind,
                                    Actor *owner);
#else
void Tumbler_CreateFragmentedActors(VehicleObject *object, Object3D *model, Vec4 *position, Vec4 *velocity, s32 kind);
#endif
void TumblerAssembly_Render(void *tumbler);
void Tumbler_Simulate(void *tumbler, f32 dt);

STATIC void Vehicle_Simulate(Vehicle *vehicle, f32 dt);
STATIC void Vehicle_PreProcess(Vehicle *vehicle);
STATIC void Vehicle_ComputeTerrainInfo(Vehicle *vehicle);
STATIC void BasicVehicleAssembly_Update(Vehicle *vehicle, f32 dt, VehicleAssembly *assembly);
STATIC void CarLevel2Assembly_Update(Vehicle *vehicle, f32 dt, VehicleAssembly *assembly);
STATIC void RocketCarAssembly_Update(Vehicle *vehicle, f32 dt, VehicleAssembly *assembly);

#ifdef VERSION_RELEASE
#define EFFECTS_ON        effects
#define INVINCIBLE_CREATE InvincibleSFX_Create
#define WAVE_SPEED        11.25f
#define WAVE_RADIUS       7.1875f
#define SCRAPE_LOAD       80
#define ALTITUDE          altitude
#else
#define EFFECTS_ON        (CPU_LOAD < 85)
#define INVINCIBLE_CREATE InvincibleSFX_Add
#define WAVE_SPEED        7.5f
#define WAVE_RADIUS       4.6875f
#define SCRAPE_LOAD       85
#define ALTITUDE          vehicle->altitude
#endif

#define TORQUE(x) (0.057003573f * (x))

#define WHEEL_GRIPS(surface) ((surface) == 0 || (surface) == 1 || (surface) == 2)

#define ENGINE_POWERUPS(vehicle, torque, drag) \
    if (vehicle->turbo > 0.0f) { \
        torque += TORQUE(750.0f) * vehicle->turbo; \
        drag *= 1.0f + (1.2f - 1.0f) * vehicle->turbo; \
    } else if (vehicle->powerups & VEHICLE_POWERUP_INVINCIBLE) { \
        torque += TORQUE(375.0f); \
        drag *= 1.1f; \
    } \
    if (vehicle->enginePower > 1.0f) { \
        torque += TORQUE(200.0f) * (vehicle->enginePower - 1.0f); \
        drag *= 1.0f + (1.2f - 1.0f) * (vehicle->enginePower - 1.0f); \
    } else if (vehicle->enginePower < 1.0f) { \
        torque += TORQUE(200.0f) * (vehicle->enginePower - 1.0f); \
        drag *= 1.0f + (0.8f - 1.0f) * (1.0f - vehicle->enginePower); \
    } \
    if (vehicle->powerups & VEHICLE_POWERUP_GRENADE) { \
        torque -= TORQUE(400.0f); \
        drag *= 0.7f; \
    }

#define ENGINE_RATIO(vehicle, engine, top) \
    if (engine->gear < 0) { \
        engine->gearTopSpeed = MPH(210.0f); \
        engine->ratio = 0.0f; \
    } else { \
        engine->ratio = engine->ratios[engine->gear]; \
        top = vehicle->topSpeed; \
        if (vehicle->draft > 0.0f) { \
            top += MPH(10.0f) * vehicle->draft; \
        } \
        if (vehicle->turbo > 0.0f) { \
            top += MPH(17.0f) * vehicle->turbo; \
        } \
        if (vehicle->powerups & VEHICLE_POWERUP_INVINCIBLE) { \
            top += MPH(2.0f); \
        } \
        if (vehicle->powerups & VEHICLE_POWERUP_GRENADE) { \
            top -= MPH(30.0f); \
        } \
        engine->ratio *= vehicle->control.engine.data->gears[ENGINE_GEARS - 1] / top; \
        if (engine->gear == ENGINE_GEARS - 1) { \
            engine->gearTopSpeed = top; \
        } else { \
            engine->gearTopSpeed = engine->data->gears[engine->gear]; \
        } \
    }

#ifdef VERSION_RELEASE
#define ASSEMBLY_FLAGS(init) ((init)->body->flags)
#else
#define ASSEMBLY_FLAGS(init) 0
#endif

static inline void Vec_Invert(Vec4 *d, const Vec4 *a)
{
    d->x = 1.0f / a->x;
    d->y = 1.0f / a->y;
    d->z = 1.0f / a->z;
    d->w = 1.0f / a->w;
}

#ifdef __MWERKS__
static inline void Mat_CopyRotation(void *d, const void *s)
{
    asm {
        .set noreorder
        lq $8, 0(s)
        lq $9, 0x10(s)
        sq $8, 0(d)
        lq $8, 0x20(s)
        sq $9, 0x10(d)
        sq $8, 0x20(d)
        .set reorder
    }
}
#else
static inline void Mat_CopyRotation(void *d, const void *s)
{
    CopyQuad(d, s);
    CopyQuad((Vec4 *)d + 1, (const Vec4 *)s + 1);
    CopyQuad((Vec4 *)d + 2, (const Vec4 *)s + 2);
}
#endif

static inline void Vec_Sqrt(Vec4 *d, const Vec4 *a)
{
    d->x = sqrtf(a->x);
    d->y = sqrtf(a->y);
    d->z = sqrtf(a->z);
    d->w = sqrtf(a->w);
}

static inline void ExhaustPort_SetDirection(ExhaustPort *port, f32 pitch, f32 yaw)
{
    s32 index;
    f32 sinPitch;
    f32 *table;
    f32 cosPitch;
    f32 cosYaw;
    f32 sinYaw;

    if (yaw == 0.0f) {
        port->direction.y = 1.0f;
        port->direction.z = 0.0f;
        port->direction.x = 0.0f;
    } else {
        table = MA_fpSinTable_g;
        index = FloatToInt(ANGLE_UNITS * yaw);
        sinYaw = table[index & 0x3FFF];
        cosYaw = table[(index + 0x1000) & 0x3FFF];
        if (pitch == 0.0f) {
            port->direction.x = 0.0f;
            port->direction.y = cosYaw;
            port->direction.z = sinYaw;
        } else {
            index = FloatToInt(ANGLE_UNITS * pitch);
            sinPitch = table[index & 0x3FFF];
            cosPitch = table[(index + 0x1000) & 0x3FFF];
            port->direction.y = cosYaw;
            port->direction.x = sinYaw * sinPitch;
            port->direction.z = sinYaw * cosPitch;
        }
    }
}

static inline f32 Wheel_GetBump(Mat44 *wheel, f32 roughness)
{
    f32 angle;
    f32 bump;

    if (roughness > 0.0f) {
        angle = 2.0f * PI * wheel->row[3].x / 0.04375f + 2.0f * PI * wheel->row[3].z / 0.04375f;
        bump = (1.0f + MA_fpSinTable_g[FloatToInt(ANGLE_UNITS * angle) & 0x3FFF]) / 2.0f;
        bump *= 0.0125f * roughness;
        return bump;
    }
    return 0.0f;
}

#ifdef __MWERKS__
static inline void Vec_Add3(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vadd.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_Sub3NoW(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_Scale3By(void *d, f32 s, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        mfc1 $8, s
        qmtc2 $8, vf11
        vmove.w vf12, vf9
        vmulx.xyz vf12, vf9, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_Clamp(void *d, const void *high, const void *low, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(low)
        lqc2 vf11, 0(v)
        lqc2 vf10, 0(high)
        vmax.xyzw vf12, vf9, vf11
        vmini.xyzw vf12, vf10, vf12
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_DotLoaded(void *d, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vcallms 0x100
        vnop
        sqc2 vf10, 0(d)
        .set reorder
    }
}

#define QUAD_IS_SET(out, q) \
    do { \
        register const void *quadPtr = (q); \
        register s32 quad; \
        asm {                                               \
            .set noreorder;                                 \
            lq quad, 0(quadPtr);                            \
            pcpyud out, quad, quad;                         \
            or out, out, quad;                              \
            .set reorder \
        } \
    } while (0)
#else
#define Vec_Scale3By(d, s, a) Vec_Scale3(d, a, s)
static inline void Vec_Add3(void *d, const void *a, const void *b)
{
    Vec_Add(d, b, a);
}

static inline void Vec_Sub3NoW(void *d, const void *a, const void *b)
{
    Vec_Sub(d, b, a);
}

static inline void Vec_Clamp(void *d, const void *high, const void *low, const void *v)
{
    f32 *o = d;
    const f32 *l = low, *h = high, *p = v;
    s32 i;

    for (i = 0; i < 4; i++) {
        o[i] = p[i] < l[i] ? l[i] : (p[i] > h[i] ? h[i] : p[i]);
    }
}

static inline void Vec_DotLoaded(void *d, const void *v)
{
    const f32 *p = v, *m = &sLoadedMatrix.row[0].x;
    f32 r[4];
    s32 i;

    for (i = 0; i < 4; i++) {
        r[i] = p[0] * m[4 * i] + p[1] * m[4 * i + 1] + p[2] * m[4 * i + 2];
    }
    *(Vec4 *)d = *(Vec4 *)r;
}

#define QUAD_IS_SET(out, q) ((out) = ((const u64 *)(q))[0] != 0 || ((const u64 *)(q))[1] != 0)
#endif

static inline Vec4 *Vehicle_Position(Vehicle *vehicle)
{
    return &vehicle->body->matrix.row[3];
}

static inline void Vehicle_Rumble(Vehicle *vehicle, f32 speed)
{
    CarDriver *player;
    s32 amount;
    s32 time;
    f32 scale;

    speed = AbsFloat(speed);
    if (speed < 0.125f) {
        return;
    }
    if (vehicle->powerups & VEHICLE_PLAYER) {
        player = vehicle->car->driver;
        speed = speed <= 4.0f ? speed : 4.0f;
        amount = FloatToInt(128.0f * speed);
        if (amount <= player->rumble) {
            amount = player->rumble;
        }
        player->rumble = amount;
    }
    if (speed > 0.625f) {
        if (speed > 3.125f) {
            scale = 1.0f;
        } else {
            scale = (speed - 0.625f) / 2.5f;
        }
        time = (s32)(185.0f * scale) + 70;
        if (vehicle->powerups & VEHICLE_PLAYER) {
            vehicle->car->driver->rumbleTime = time;
        }
    }
}

#define VEHICLE_ADD_HIT_PARTICLE(vehicle, point, kind) \
    { \
        Vec4 local; \
        Vec4 world; \
\
        Vec_Sub(&world, &(vehicle)->body->matrix.row[3], point); \
        world.w = 1.0f; \
        Mat_Load(&(vehicle)->body->matrix); \
        Vec_InverseRotateLoaded(&world, &local); \
        ParticleSystem_AddParticle((vehicle)->hitEffect, kind, &local, 0); \
    }

extern s32 gSimCars;

extern RaceStats gRaceStats[2];
extern s8 gTrailColors[6][2][3];
extern Vec4 gFrontEndCarPosition[2];

void Collider_RegainWorldPosition(Vehicle *vehicle, VehicleCollision *collision, BoxPhysics *body);
#ifdef VERSION_RELEASE
STATIC void VehicleEffects_Update(Vehicle *vehicle, f32 dt, s32 effects);
#else
STATIC void VehicleEffects_Update(Vehicle *vehicle, f32 dt);
#endif
STATIC void VehicleSuspension_Simulate(Vehicle *vehicle, f32 dt);

extern TerrainEffect gTerrainData[];

typedef struct {
    f32 drag;
    f32 grip;
    f32 roughness;
} TerrainProperties;
ASSERT_SIZE(TerrainProperties, 0xC);

typedef struct {
    Vec4 point;
    Vec4 normal;
    s16 count;
    u8 unk_22;
    u8 kind;
    f32 depth;
    f32 speed;
    s32 flags;
    u8 unk_30[0x20];
} VehicleHit;
ASSERT_SIZE(VehicleHit, 0x50);

extern TerrainProperties gsTerrainProperties[20];
extern f32 gsSideSlipTurningCoef;
extern Vec4 gvec4flt_zero;
extern Vec4 gvec4flt_one;

void Vehicle_Reset(Vehicle *vehicle)
{
    Vec4 center;
    s32 i;

    PhysicsInterface_GetTrackPosAndOrientation(&vehicle->body->matrix.row[3], &vehicle->body->matrix.row[3],
                                               &vehicle->body->matrix, 0);
    vehicle->body->matrix.row[3].y += 0.625f;
    ClearQuad(&vehicle->body->force);
    CopyQuadTo(&vehicle->body->torque, &vehicle->body->lastTorque);
    ClearQuad(&vehicle->body->torque);
    ClearQuad(&vehicle->body->displacement);
    if (vehicle->body->flags & PHYSICS_LOCAL_TORQUE) {
        ClearQuad(&vehicle->body->localTorque);
        vehicle->body->flags &= ~PHYSICS_LOCAL_TORQUE;
    }
    ClearQuad(&vehicle->body->spin);
    ClearQuad(&vehicle->body->velocity);
    vehicle->trickScore = 0;
    vehicle->flags &= ~OBJECT_FLOATS;
    vehicle->body->flags &= ~PHYSICS_ASLEEP;
    vehicle->flags |= OBJECT_REPLACED;
    gTotalTime = 0.0f;
#ifdef VERSION_RELEASE
    Mat_Copy(&vehicle->lastMatrix, &vehicle->body->matrix);
#endif
    vehicle->assembly->update(vehicle, 0.0f, vehicle->assembly);
    Vec_AddTo(&center, &vehicle->body->centerOffset, &vehicle->body->centerShift);
    center.w = 1.0f;
    Mat_Load(&vehicle->body->matrix);
    Vec_TransformLoaded(&vehicle->body->center, &center);
    Vehicle_PreProcess(vehicle);
    Vehicle_ComputeTerrainInfo(vehicle);
    PowerUp_ResetPowerUps(vehicle->car);
    for (i = 0; i < 4; i++) {
        if (vehicle->skidMarks[i]) {
            SkidMark_Reset(vehicle->skidMarks[i]);
        }
    }
    /*
     * FIXED BUG (prototype only): A reset does not clear the stunt data. The player can complete a trick in the air
     * and then push the reset button, or touch a reset surface. The game puts the car on the track, and the player
     * gets the points when it lands. The release clears the data.
     */
#ifdef VERSION_RELEASE
    vehicle->trickFailTimer = 0.0f;
    vehicle->numTrickEvents = 0;
    vehicle->powerups &= ~VEHICLE_STUNT;
    vehicle->trailFade = 0.0f;
    vehicle->rollAngle = 0.0f;
    vehicle->pitchAngle = 0.0f;
    vehicle->tumbleAngle = 0.0f;
    CopyQuadTo(&vehicle->body->matrix.row[3], &vehicle->collision->position);
#endif
}

STATIC void VehicleEngineInit(Vehicle *vehicle, VehicleEngine *engine, VehicleEngineInitInfo *info)
{
    s32 i;
    s32 count;
    f32 t1;
    f32 den;
    f32 x1;
    f32 y0;
    f32 y1;
    f32 y2;
    f32 dy2;
    f32 x0;
    f32 num;
    f32 x2;
    f32 dy1;
    f32 dx;
    f32 square;

    engine->data = info->data;
    engine->type = engine->data->type & ~ENGINE_DATA_CONVERTED;
    engine->scale = info->scale;
    engine->unk_0D4 = 1.0f;
    if (!(engine->data->type & ENGINE_DATA_CONVERTED)) {
        engine->data->friction = 0.057003573f * engine->data->friction / 100.0f;
        engine->data->inverseInertia = 100.0f / (0.057003573f * engine->data->inverseInertia);
        for (i = 0; i < ENGINE_GEARS; i++) {
            engine->data->gears[i] = 0.0008f * (93.8666f * engine->data->gears[i]);
        }
        engine->data->type |= ENGINE_DATA_CONVERTED;
    }
    count = FloatToInt(4096.0f * (engine->data->maxSpeed / 1000.0f));
    if (count & 1) {
        count = (count >> 12) + 1;
    } else {
        count >>= 12;
    }
    for (i = 0; i < count - 1; i++) {
        y0 = 0.057003573f * engine->data->torque[i];
        y1 = 0.057003573f * engine->data->torque[i + 1];
        y2 = 0.057003573f * engine->data->torque[i + 2];
        x0 = 1000.0f * i;
        x1 = 1000.0f * (i + 1);
        x2 = 1000.0f * (i + 2);
        square = x1 * x1 - x0 * x0;
        dy1 = y1 - y0;
        y1 = (x2 * x2 - x0 * x0) / square;
        t1 = y1 * dy1;
        dy2 = y2 - y0;
        dx = x1 - x0;
        den = x2 - x0 - y1 * dx;
        num = dy2 - t1;
        engine->curves[i].b = num / den;
        engine->curves[i].a = (dy1 - engine->curves[i].b * dx) / square;
        engine->curves[i].c = y0 - engine->curves[i].a * x0 * x0 - engine->curves[i].b * x0;
    }
    engine->curves[i].a = engine->curves[i - 1].a;
    engine->curves[i].b = engine->curves[i - 1].b;
    engine->curves[i].c = engine->curves[i - 1].c;
    engine->curves[i + 1].a = engine->curves[i].a;
    engine->curves[i + 1].b = engine->curves[i].b;
    engine->curves[i + 1].c = engine->curves[i].c;
    engine->throttle = 0.0f;
    engine->gear = -1;
    engine->loadTorque = 0.0f;
    engine->unk_0D8 = 0.0f;
    engine->smoothSpeed = 0.0f;
    engine->speed = 0.0f;
    engine->angularSpeed = 0.0f;
    engine->torque = 0.0f;
    engine->netTorque = 0.0f;
    engine->netTorqueLimit = 2.0f * engine->curves[0].c;
    engine->slipSpeed = 0.0f;
    engine->absSlipSpeed = 0.0f;
    for (i = 0; i < ENGINE_GEARS; i++) {
        engine->ratios[i] = 0.1046666f * engine->data->maxSpeed * (0.935f * info->wheelRadius) / engine->data->gears[i];
        if (i == 0) {
            engine->ratios[i] = -engine->ratios[i];
        }
    }
    engine->gearTopSpeed = MPH(210.0f);
}

STATIC f32 Engine_UpdateStandard(Vehicle *vehicle, VehicleEngine *engine, f32 dt)
{
    f32 speed;
    s32 index;
    f32 a;
    f32 b;
    f32 c;
    f32 drag;
    f32 torque;
    f32 inverseInertia;
    f32 change;
    f32 limit;
    f32 shift;
    f32 top;
    f32 upTop;
    f32 downTop;
    f32 friction;

    speed = engine->speed;
    index = FloatToInt(speed / 1000.0f);
    a = engine->curves[index].a;
    b = engine->curves[index].b;
    c = engine->curves[index].c;
    torque = a * speed * speed + b * speed + c;
    drag = engine->data->friction;
    if (engine->scale != 1.0f) {
        inverseInertia = engine->data->inverseInertia / engine->scale;
        torque *= engine->scale;
        drag *= engine->scale;
    } else {
        inverseInertia = engine->data->inverseInertia;
    }
    ENGINE_POWERUPS(vehicle, torque, drag);
    if (engine->throttle == 0.0f && vehicle->control.flags & (CONTROL_HANDBRAKE | CONTROL_BRAKE)) {
        drag *= 2.0f;
    }
    friction = -(drag * speed);
    engine->torque = torque * engine->throttle;
    engine->netTorque = engine->loadTorque + (engine->torque + friction);
    change = inverseInertia * (engine->netTorque * dt);
    engine->speed += change;
    if (engine->speed <= engine->data->idleSpeed) {
        engine->speed = engine->data->idleSpeed;
        if (vehicle->body->speed < 0.625f) {
            engine->gear = -1;
        }
    } else if (engine->speed > engine->data->maxSpeed) {
        engine->speed = engine->data->maxSpeed;
    }
    if (vehicle->shiftTimer > 0.0f) {
        vehicle->shiftTimer -= dt;
    }
    vehicle->powerups &= ~VEHICLE_SHIFTING_UP;
    if (vehicle->powerups & VEHICLE_POWERUP_TURBO) {
        shift = 1.0f;
    } else {
        shift = 2.0f;
    }
    if (change < 0.0f && engine->throttle == 0.0f) {
        vehicle->shiftTimer = 0.0f;
    }
    if (engine->gear > 0 && vehicle->shiftTimer <= 0.0f) {
        if (change > -0.001f) {
            if (engine->gear < ENGINE_GEARS - 1) {
                upTop = 0.9f * (engine->gearTopSpeed + (vehicle->topSpeed - engine->data->gears[ENGINE_GEARS - 1])) - MPH(7.0f);
                if (engine->speed > engine->data->shiftUpSpeed && vehicle->body->localVelocity.z > 0.9f * upTop) {
                    if (WHEEL_GRIPS(vehicle->suspension.surfaces[2]) || WHEEL_GRIPS(vehicle->suspension.surfaces[3])) {
                        limit = 20.0f;
                    } else {
                        limit = 200.0f;
                    }
                    if (engine->absSlipSpeed < limit) {
                        vehicle->shiftTimer = shift;
                        engine->gear++;
                        engine->speed = engine->ratios[engine->gear] *
                                        (60.0f * (vehicle->body->localVelocity.z / vehicle->suspension.wheelRadius.z) / (2.0f * PI));
                    }
                }
            }
        } else if (engine->gear > 1) {
            downTop = 0.9f * (engine->data->gears[engine->gear - 1] +
                              (vehicle->topSpeed - engine->data->gears[ENGINE_GEARS - 1])) -
                      MPH(10.0f);
            if (vehicle->suspension.wheelsOnGround && (engine->speed < engine->data->shiftDownSpeed ||
                                                       vehicle->body->localVelocity.z < 0.9f * downTop)) {
                vehicle->shiftTimer = 0.2f;
                engine->gear--;
                engine->speed = engine->ratios[engine->gear] *
                                (60.0f * (vehicle->body->localVelocity.z / vehicle->suspension.wheelRadius.z) / (2.0f * PI));
            }
        }
    }
    if (engine->throttle > 0.0f && vehicle->shiftTimer > 0.95f * shift) {
        vehicle->powerups |= VEHICLE_SHIFTING_UP;
    }
    engine->angularSpeed = 2.0f * PI * engine->speed / 60.0f;
    ENGINE_RATIO(vehicle, engine, top);
    engine->smoothSpeed += 0.5f * (engine->speed - engine->smoothSpeed);
    engine->unk_0D8 += 0.5f * (engine->smoothSpeed * engine->unk_0D4 - engine->unk_0D8);
    return engine->torque;
}

STATIC f32 Engine_UpdateRocket(Vehicle *vehicle, VehicleEngine *engine, f32 dt)
{
    f32 speed;
    s32 index;
    f32 a;
    f32 b;
    f32 c;
    f32 drag;
    f32 torque;
    f32 inverseInertia;
    f32 top;

    speed = engine->speed;
    index = FloatToInt(speed / 1000.0f);
    a = engine->curves[index].a;
    b = engine->curves[index].b;
    c = engine->curves[index].c;
    torque = a * speed * speed + b * speed + c;
    drag = engine->data->friction;
    if (engine->scale != 1.0f) {
        inverseInertia = engine->data->inverseInertia / engine->scale;
        torque *= engine->scale;
        drag *= engine->scale;
    } else {
        inverseInertia = engine->data->inverseInertia;
    }
    ENGINE_POWERUPS(vehicle, torque, drag);
    if (engine->throttle == 0.0f && vehicle->control.flags & (CONTROL_HANDBRAKE | CONTROL_BRAKE)) {
        drag *= 2.0f;
    }
    drag = -(drag * speed);
    engine->torque = torque * engine->throttle;
    engine->netTorque = engine->torque + drag;
    engine->speed += inverseInertia * (engine->netTorque * dt);
    if (engine->speed <= engine->data->idleSpeed) {
        engine->speed = engine->data->idleSpeed;
        if (vehicle->body->speed < 0.625f) {
            engine->gear = -1;
        }
    } else if (engine->speed > engine->data->maxSpeed) {
        engine->speed = engine->data->maxSpeed;
    }
    engine->angularSpeed = 2.0f * PI * engine->speed / 60.0f;
    ENGINE_RATIO(vehicle, engine, top);
    engine->smoothSpeed += 0.5f * (engine->speed - engine->smoothSpeed);
    engine->unk_0D8 += 0.5f * (engine->smoothSpeed * engine->unk_0D4 - engine->unk_0D8);
    if (engine->gear >= 0) {
        if (engine->ratio > 0.0f) {
            return 93.75f * engine->torque;
        }
        return 93.75f * -engine->torque;
    }
    return 0.0f;
}

STATIC void VehicleControl_Init(VehicleControl *control, VehicleControlInit *init)
{
    control->brakeForce = init->brakeForce;
    control->maxSteerSlow = init->maxSteerSlow;
    control->maxSteerFast = init->maxSteerFast;
    control->steerRateSlow = init->steerRateSlow;
    control->steerRateFast = init->steerRateFast;
    control->fastSpeed = init->fastSpeed;
    control->slowSpeed = init->slowSpeed;
    control->targetSteer = 0.0f;
    control->maxSteer = 0.0f;
    control->steer = 0.0f;
    control->unk_03C = 0.0f;
    control->driveForce = 0.0f;
    control->frontBrakeForce = 0.0f;
    control->rearBrakeForce = 0.0f;
}

STATIC void Vehicle_AddTrickEvent(Vehicle *vehicle, s32 event)
{
    if (vehicle->numTrickEvents < VEHICLE_MAX_TRICKS) {
        vehicle->trickEvents[vehicle->numTrickEvents++] = event;
    }
}

STATIC void Vehicle_ParseTricksPass1(Vehicle *vehicle)
{
    u8 events[VEHICLE_MAX_TRICKS];
    s8 n = 0;
    s32 i = 1;

    while (i < vehicle->numTrickEvents) {
        u8 event = vehicle->trickEvents[i];
        u8 last = vehicle->trickEvents[i - 1];

        if (event == last) {
            u8 pair;

            switch (last) {
            case TRICK_PITCH:
                pair = TRICK_DOUBLE + TRICK_PITCH;
                break;
            case TRICK_PITCH_BACK:
                pair = TRICK_DOUBLE + TRICK_PITCH_BACK;
                break;
            case TRICK_TUMBLE:
                pair = TRICK_DOUBLE + TRICK_TUMBLE;
                break;
            case TRICK_TUMBLE_BACK:
                pair = TRICK_DOUBLE + TRICK_TUMBLE_BACK;
                break;
            case TRICK_ROLL_BACK:
                pair = TRICK_DOUBLE + TRICK_ROLL_BACK;
                break;
            case TRICK_ROLL:
            default:
                pair = TRICK_DOUBLE + TRICK_ROLL;
                break;
            }
            events[n++] = pair;
            i += 2;
            if (i == vehicle->numTrickEvents) {
                events[n++] = vehicle->trickEvents[i - 1];
            }
        } else {
            events[n++] = last;
            i++;
            if (i == vehicle->numTrickEvents) {
                events[n++] = event;
            }
        }
    }
    Mem_cpy(vehicle->trickEvents, events, n);
    vehicle->numTrickEvents = n;
}

#ifdef VERSION_RELEASE
STATIC s32 Vehicle_CalculateTrickReward(Vehicle *vehicle)
{
    u8 event;
    s32 total;
    s32 changed;
    s32 i;
    s32 value;
    s32 factor;
    s32 count;

    total = 0;
    i = 0;
    factor = 0;
    if (vehicle->numTrickEvents == 0) {
        return 0;
    }
    Vehicle_ParseTricksPass1(vehicle);
    event = vehicle->trickEvents[0];
    count = vehicle->numTrickEvents;
    changed = 0;
    do {
        i++;
        switch (event) {
        case TRICK_ROLL_BACK:
        case TRICK_ROLL:
            factor += 3;
            value = 250;
            break;
        case TRICK_PITCH:
            factor += 3;
            value = 1000;
            break;
        case TRICK_PITCH_BACK:
            factor += 3;
            value = 1250;
            break;
        case TRICK_TUMBLE:
            factor += 3;
            value = 2000;
            break;
        case TRICK_TUMBLE_BACK:
            factor += 3;
            value = 2500;
            break;
        case TRICK_DOUBLE + TRICK_ROLL_BACK:
        case TRICK_DOUBLE + TRICK_ROLL:
            factor += 4;
            value = 500;
            break;
        case TRICK_DOUBLE + TRICK_PITCH:
            factor += 4;
            value = 2000;
            break;
        case TRICK_DOUBLE + TRICK_PITCH_BACK:
            factor += 4;
            value = 2500;
            break;
        case TRICK_DOUBLE + TRICK_TUMBLE:
            factor += 4;
            value = 4000;
            break;
        case TRICK_DOUBLE + TRICK_TUMBLE_BACK:
            factor += 4;
            value = 5000;
            break;
        default:
            value = 0;
            break;
        }
        if (changed) {
            value *= 2;
        }
        value = value * factor / 4;
        total += value;
        if (i < count) {
            event = vehicle->trickEvents[i];
            if (event != vehicle->trickEvents[i - 1]) {
                changed = 1;
            } else {
                changed = 0;
            }
        }
    } while (i < count);
    return total;
}
#else
STATIC s32 Vehicle_CalculateTrickReward(Vehicle *vehicle)
{
    u8 event;
    s32 total;
    s32 changed;
    s32 i;
    s32 value;
    s32 count;

    total = 0;
    i = 0;
    if (vehicle->numTrickEvents == 0) {
        return 0;
    }
    Vehicle_ParseTricksPass1(vehicle);
    event = vehicle->trickEvents[0];
    count = vehicle->numTrickEvents;
    changed = 0;
    do {
        i++;
        switch (event) {
        case TRICK_ROLL_BACK:
        case TRICK_ROLL:
            value = 250;
            break;
        case TRICK_PITCH:
        case TRICK_PITCH_BACK:
            value = 500;
            break;
        case TRICK_TUMBLE:
        case TRICK_TUMBLE_BACK:
            value = 1000;
            break;
        case TRICK_DOUBLE + TRICK_ROLL_BACK:
        case TRICK_DOUBLE + TRICK_ROLL:
            value = 500;
            break;
        case TRICK_DOUBLE + TRICK_PITCH:
        case TRICK_DOUBLE + TRICK_PITCH_BACK:
            value = 1000;
            break;
        case TRICK_DOUBLE + TRICK_TUMBLE:
        case TRICK_DOUBLE + TRICK_TUMBLE_BACK:
            value = 2000;
            break;
        default:
            value = 0;
            break;
        }
        if (changed) {
            value += 250;
        }
        value *= i;
        total += value;
        if (i < count) {
            event = vehicle->trickEvents[i];
            if (event != vehicle->trickEvents[i - 1]) {
                changed = 1;
            } else {
                changed = 0;
            }
        }
    } while (i < count);
    return total;
}
#endif

STATIC void Vehicle_TestForTrickEvent(Vehicle *vehicle, f32 turns)
{
    f32 x;
    f32 y;
    f32 angle;
    f32 least;
    f32 z;

    angle = PI * turns;
    y = vehicle->tumbleAngle;
    if (y > angle) {
        vehicle->tumbleAngle = y - PI;
        Vehicle_AddTrickEvent(vehicle, TRICK_TUMBLE);
        vehicle->rollAngle = 0.0f;
        vehicle->pitchAngle = 0.0f;
        return;
    }
    least = -angle;
    if (y < least) {
        vehicle->tumbleAngle = PI + y;
        Vehicle_AddTrickEvent(vehicle, TRICK_TUMBLE_BACK);
        vehicle->rollAngle = 0.0f;
        vehicle->pitchAngle = 0.0f;
        return;
    }
    x = vehicle->rollAngle;
    if (x > angle) {
        vehicle->rollAngle = x - PI;
        Vehicle_AddTrickEvent(vehicle, TRICK_ROLL);
        vehicle->tumbleAngle = 0.0f;
#ifdef VERSION_RELEASE
        vehicle->pitchAngle = 0.0f;
#endif
    } else if (x < least) {
        vehicle->rollAngle = PI + x;
        Vehicle_AddTrickEvent(vehicle, TRICK_ROLL_BACK);
        vehicle->tumbleAngle = 0.0f;
#ifdef VERSION_RELEASE
        vehicle->pitchAngle = 0.0f;
#endif
    }
    z = vehicle->pitchAngle;
    if (z > angle) {
        vehicle->pitchAngle = z - PI;
        Vehicle_AddTrickEvent(vehicle, TRICK_PITCH);
        vehicle->tumbleAngle = 0.0f;
#ifdef VERSION_RELEASE
        vehicle->rollAngle = 0.0f;
#endif
    } else if (z < least) {
        vehicle->pitchAngle = PI + z;
        Vehicle_AddTrickEvent(vehicle, TRICK_PITCH_BACK);
        vehicle->tumbleAngle = 0.0f;
#ifdef VERSION_RELEASE
        vehicle->rollAngle = 0.0f;
#endif
    }
}

#ifdef __MWERKS__
static inline void Vec_Add3To(void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vadd.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}
#else
#define Vec_Add3To(d, b, a) Vec_Add3(d, a, b)
#endif

static inline void Body_AddTorque(BoxPhysics *body, Vec4 *torque)
{
    Vec_Add(&body->torque, torque, &body->torque);
}

void VehicleControl_Simulate(Vehicle *vehicle, f32 speed, f32 dt)
{
    static s32 resetPressed;
    static const Vec4 scvec4flt_IMO = { 0.02953048050403595f, 0.023839090019464493f, 0.07282768934965134f, 0.0f };
    VehicleControl *control = &vehicle->control;
    f32 blend;
    f32 target;
    f32 absForward;
    f32 absSpeed;
    f32 rate;
    f32 t;
    f32 ratio;

    if (speed > vehicle->control.fastSpeed) {
        control->maxSteer = control->maxSteerFast;
    } else if (speed < control->slowSpeed) {
        control->maxSteer = control->maxSteerSlow;
    } else {
        control->maxSteer = control->maxSteerFast + (control->maxSteerSlow - control->maxSteerFast) *
                                                        (1.0f - (speed - control->slowSpeed) / (control->fastSpeed - control->slowSpeed));
    }
    if (control->flags & (CONTROL_HANDBRAKE | CONTROL_BRAKE)) {
        control->maxSteer *= 2.0f;
    }
    if (control->flags & CONTROL_STEER) {
        control->targetSteer = control->steering * control->maxSteer;
    } else {
        control->targetSteer = 0.0f;
    }
    if (control->unk_168 & 1) {
        if (control->flags & CONTROL_THROTTLE) {
            if (vehicle->suspension.wheelsOnGround) {
                if (vehicle->body->localVelocity.z < -0.3125f) {
                    control->engine.throttle = 0.0f;
                    control->frontBrakeForce = 0.0f;
                    control->rearBrakeForce = control->throttle * control->brakeForce;
                } else {
                    if (control->engine.gear <= 0 && gSimuTick > 3600) {
                        if (control->engine.type == 0) {
                            control->engine.gear = 1;
                        } else {
                            control->engine.gear = 4;
                        }
                    }
                    control->engine.throttle = control->throttle;
                    control->rearBrakeForce = 0.0f;
                    control->frontBrakeForce = control->flags & (CONTROL_HANDBRAKE | CONTROL_BRAKE) ? control->throttle * control->brakeForce : 0.0f;
                }
            } else {
                control->engine.throttle = control->throttle;
                control->rearBrakeForce = 0.0f;
                control->frontBrakeForce = 0.0f;
            }
        } else {
            control->engine.throttle = 0.0f;
            if (control->flags & CONTROL_HANDBRAKE) {
                control->frontBrakeForce = 0.0f;
                control->rearBrakeForce = control->brake * control->brakeForce;
            } else if (control->flags & CONTROL_BRAKE) {
                if (vehicle->suspension.wheelsOnGround) {
                    if (vehicle->body->localVelocity.z > 0.3125f) {
                        control->frontBrakeForce = control->brake * control->brakeForce;
                        control->rearBrakeForce = control->brake * control->brakeForce;
                    } else {
                        control->engine.gear = 0;
                        control->engine.throttle = control->brake;
                        control->rearBrakeForce = 0.0f;
                        control->frontBrakeForce = control->flags & CONTROL_THROTTLE ? control->brake * control->brakeForce : 0.0f;
                    }
                }
            } else {
                control->frontBrakeForce = 0.0f;
                control->rearBrakeForce = 0.0f;
            }
        }
    } else {
        if (control->flags & CONTROL_THROTTLE) {
            if (vehicle->suspension.wheelsOnGround & WHEELS_FRONT) {
                control->engine.throttle = control->throttle;
            } else {
                control->engine.throttle = control->throttle / 2.0f;
            }
        } else {
            control->engine.throttle = 0.0f;
        }
        if (control->flags & CONTROL_HANDBRAKE) {
            control->frontBrakeForce = control->brake * control->brakeForce;
            control->rearBrakeForce = control->brake * control->brakeForce;
        } else if (control->flags & CONTROL_BRAKE) {
            control->frontBrakeForce = 0.0f;
            control->rearBrakeForce = control->brake * control->brakeForce;
        } else {
            control->rearBrakeForce = 0.0f;
            control->frontBrakeForce = 0.0f;
        }
    }
    if (!resetPressed && control->flags & CONTROL_RESET) {
        Vehicle_Reset(vehicle);
        resetPressed = 1;
    } else {
        resetPressed = 0;
    }

    if (control->engine.type == 0) {
        Vec4 torque;

        torque.z = 4.0f * Engine_UpdateStandard(vehicle, &control->engine, dt);
        if (vehicle->suspension.wheelsOnGround == WHEELS_ALL) {
            torque.y = 0.0f;
            torque.x = 0.0f;
            torque.w = 0.0f;
            if (control->engine.gear == -1) {
                BoxPhysics *body = vehicle->body;

                body->flags |= PHYSICS_LOCAL_TORQUE;
                Vec_Add(&body->localTorque, &torque, &body->localTorque);
            }
        }
        if (control->engine.ratio != 0.0f) {
            control->driveForce = control->engine.torque * control->engine.ratio / vehicle->suspension.wheelRadius.w;
        } else {
            control->driveForce = 0.0f;
        }
    } else {
        control->driveForce = Engine_UpdateRocket(vehicle, &control->engine, dt);
    }

    target = control->targetSteer;
    absSpeed = AbsFloat(speed);
    if (absSpeed < MPH(60.0f)) {
        rate = 1.2566371f - (1.2566371f - control->steerRateSlow) * (absSpeed / MPH(60.0f));
        blend = 1.0f;
    } else if (absSpeed > MPH(120.0f)) {
        blend = 0.0f;
        rate = control->steerRateFast;
        rate *= AbsFloat(control->steer / target);
        if (rate < control->steerRateFast) {
            rate = control->steerRateFast;
        } else if (rate > 2.0f * control->steerRateSlow) {
            rate = control->steerRateSlow * 2.0f;
        }
    } else {
        t = (speed - MPH(60.0f)) / MPH(60.0f);
        blend = 1.0f - t;
        rate = control->steerRateFast + blend * (control->steerRateSlow - control->steerRateFast);
        ratio = control->steer / target;
        rate *= AbsFloat(ratio);
        if (rate < control->steerRateFast) {
            rate = control->steerRateFast;
        } else if (rate > 2.0f * control->steerRateSlow) {
            rate = 2.0f * control->steerRateSlow;
        }
    }
    if (vehicle->powerups & VEHICLE_POWERUP_FREEZE) {
        if (vehicle->freezeTimer > 0.0f) {
            vehicle->freezeTimer -= dt;
            if (vehicle->freezeTimer < 0.0f) {
                vehicle->freezeTimer = 0.0f;
            }
            if (vehicle->freezeTimer > 1.0f) {
                rate = 0.0f;
            } else {
                rate *= 0.15f * (1.0f - vehicle->freezeTimer);
            }
        } else {
            rate *= 0.15f;
        }
    } else if (vehicle->control.rearBrakeForce != 0.0f) {
        rate *= 2.0f;
    }
    if (target < 0.0f) {
        if (control->steer > 0.0f) {
            control->steer -= 4.0f * (rate * dt);
        } else {
            control->steer -= rate * dt;
        }
        if (control->steer < target) {
            control->steer = target;
        }
    } else if (target > 0.0f) {
        if (control->steer < 0.0f) {
            control->steer += 4.0f * (rate * dt);
        } else {
            control->steer += rate * dt;
        }
        if (control->steer > target) {
            control->steer = target;
        }
    } else if (control->steer > 0.0f) {
        control->steer -= (1.0f + 3.0f * blend) * (rate * dt);
        if (control->steer < 0.0f) {
            control->steer = 0.0f;
        }
    } else if (control->steer < 0.0f) {
        control->steer += (1.0f + 3.0f * blend) * (rate * dt);
        if (control->steer > 0.0f) {
            control->steer = 0.0f;
        }
    }
    vehicle->body->flags &= ~PHYSICS_ASLEEP;

    if (vehicle->flags & OBJECT_SETTLED) {
        vehicle->rightingTorque = 1.0f;
        vehicle->powerups |= VEHICLE_RIGHTING;
#ifdef VERSION_RELEASE
        vehicle->flags &= ~(OBJECT_TIPPED | OBJECT_RAMMED);
        vehicle->tipTimer = 1.0f;
#else
        vehicle->flags &= ~OBJECT_TIPPED;
        vehicle->tipTimer = 1.0f;
#endif
    } else if (vehicle->flags & OBJECT_RESTING && vehicle->rightingDelay == 0.0f) {
        vehicle->restingTime += dt;
        if (vehicle->restingTime >= 1.0f) {
            vehicle->restingTime = 1.0f;
            vehicle->rightingTorque = 1.0f;
            vehicle->powerups |= VEHICLE_RIGHTING;
        } else if (vehicle->restingTime >= 0.5f && AbsFloat(vehicle->body->matrix.row[2].y) < 0.707f && gAICarNetwork) {
            Vec4 way;
            Vec4 side;
            AINode *node;
            AINode *to;
            s32 i;
            f32 up;

            i = ActCar_FindNearestPoint(&vehicle->body->matrix.row[3], 1);
            node = &gAICarNetwork->nodes[i];
            i = Network_FindValidConnectingPoint(gAICarNetwork, i);
            to = &gAICarNetwork->nodes[i];
            way.x = to->x - node->x;
            way.y = to->y - node->y;
            way.z = to->z - node->z;
            way.w = 0.0f;
            Vec_Normalize3(&way, &way);
            Vec_Cross(&side, &vehicle->body->matrix.row[2], &way);
            up = Vec_Dot(&side, &vehicle->collision->groundNormal);
            if (Vec_Dot3(&vehicle->body->matrix.row[2], &way) < 0.0f) {
                if (up < 0.0f) {
                    up = -1.0f;
                } else {
                    up = 1.0f;
                }
            }
            Vec_ScaleBy(&way, 0.5f * (4259.64844f * up), &vehicle->collision->groundNormal);
            Body_AddTorque(vehicle->body, &way);
        }
    }
    if (!(vehicle->flags & OBJECT_RESTING)) {
        vehicle->restingTime = 0.0f;
    }
    if (vehicle->powerups & VEHICLE_RIGHTING) {
        if (!(vehicle->powerups & VEHICLE_STUNT) && vehicle->uprightness < 0.9f) {
            Vec4 way;
            f32 forward;
            Vec4 tmp;

            forward = Vec_Dot3(&vehicle->body->matrix.row[2], &vehicle->collision->groundNormal);
            absForward = AbsFloat(forward);
            if (absForward > 0.9f) {
                if (vehicle->body->speed > 0.3125f) {
                    way.x = vehicle->body->velocity.z;
                    way.y = 0.0f;
                    way.z = -vehicle->body->velocity.x;
                    way.w = 0.0f;
                    Vec_Normalize3(&way, &way);
                } else if (forward < 0.0f) {
                    CopyQuad(&way, &vehicle->body->matrix.row[0]);
                } else {
                    way.x = -vehicle->body->matrix.row[0].x;
                    way.y = -vehicle->body->matrix.row[0].y;
                    way.z = -vehicle->body->matrix.row[0].z;
                    way.w = -vehicle->body->matrix.row[0].w;
                }
            } else {
#ifdef VERSION_RELEASE
                Vec_Cross(&tmp, &vehicle->body->velocity, &vehicle->body->matrix.row[2]);
                if (sqrtf(tmp.x * tmp.x + tmp.y * tmp.y + tmp.z * tmp.z) > 1.25f) {
#else
                if (vehicle->body->speed > 0.3125f) {
                    Vec_Cross(&tmp, &vehicle->body->velocity, &vehicle->body->matrix.row[2]);
#endif
                    if (tmp.y > 0.0f) {
                        CopyQuad(&way, &vehicle->body->matrix.row[2]);
                    } else {
                        way.x = -vehicle->body->matrix.row[2].x;
                        way.y = -vehicle->body->matrix.row[2].y;
                        way.z = -vehicle->body->matrix.row[2].z;
                        way.w = -vehicle->body->matrix.row[2].w;
                    }
                } else {
                    Vec_Cross(&tmp, &vehicle->body->matrix.row[1], &vehicle->collision->groundNormal);
                    if (Vec_Dot3(&tmp, &vehicle->body->matrix.row[2]) > 0.0f) {
                        CopyQuad(&way, &vehicle->body->matrix.row[2]);
                    } else {
                        way.x = -vehicle->body->matrix.row[2].x;
                        way.y = -vehicle->body->matrix.row[2].y;
                        way.z = -vehicle->body->matrix.row[2].z;
                        way.w = -vehicle->body->matrix.row[2].w;
                    }
                }
                if (absForward > 0.2f) {
                    Vec_Scale(&tmp, &vehicle->collision->groundNormal, forward);
                    Vec_Sub(&tmp, &tmp, &vehicle->body->matrix.row[2]);
                    Vec_Normalize(&tmp, &tmp);
                    Vec_Cross(&tmp, &vehicle->body->matrix.row[2], &tmp);
                    Vec_Add(&way, &tmp, &way);
                }
            }
#ifdef VERSION_RELEASE
            Vec_Scale(&way, &way, 4259.64844f * vehicle->rightingTorque * (vehicle->body->weight / 2513.49121f));
#else
            Vec_Scale(&way, &way, 4259.64844f * vehicle->rightingTorque);
#endif
            Vec_ScaleBy(&tmp, 709.941406f, &vehicle->body->spin);
            Vec_Sub(&way, &tmp, &way);
            Vec_Add(&vehicle->body->torque, &way, &vehicle->body->torque);
        } else {
            vehicle->powerups &= ~VEHICLE_RIGHTING;
        }
    }
    vehicle->powerups &= ~(VEHICLE_TUMBLING | VEHICLE_STUNT_TURNING);

    if (!vehicle->suspension.wheelsOnGround) {
        Vec4 local;
        Vec4 world;
        Vec4 axis;
        Vec4 drag;
        register s32 asked;
        f32 steady;
        s32 trick;
        f32 scale;
        s32 turned;
        f32 strength;
        f32 up;
        f32 forward;
        f32 damping;
        s32 flying;
        Vec4 v;
        s32 rolls;
        f32 length;

        asked = 0;
        trick = 0;
        flying = 0;
        if (vehicle->altitude > 0.25f && vehicle->body->speed > MPH(5.0f)) {
            flying = 1;
        }
        if (flying && vehicle->stuntInput) {
            trick = 1;
        }
        trick = trick ? 1 : 0;
        turned = 0;
        rolls = 0;
        if (vehicle->car->type == ACTOR_PLAYER_CAR && trick) {
            rolls = 0;
        }
        ClearQuad(&local);
        ClearQuad(&world);
        if (trick && vehicle->suspension.airTime < 0.1f) {
            trick = 0;
        } else {
            if (!trick) {
                if (control->flags & CONTROL_STEER &&
                    (vehicle->suspension.airTime < 0.1f || vehicle->groundTimer == 0.0f) &&
                    !(vehicle->flags & OBJECT_TIPPED)) {
                    local.y = 20.0f * (-41.9479103f * control->steering);
                }
            } else {
                f32 roll = 0.0f;
                f32 pitch = 0.0f;

                if (vehicle->stuntPitch == 1) {
                    pitch = 88.0f;
                } else if (vehicle->stuntPitch == -1) {
                    pitch = -88.0f;
                }
                if (vehicle->stuntRoll == -1) {
                    roll = -448.800018f;
                } else if (vehicle->stuntRoll == 1) {
                    roll = 448.800018f;
                }
                if (pitch != 0.0f) {
                    local.x = 33.8633156f * pitch;
                    vehicle->powerups |= VEHICLE_STUNT_TURNING;
                }
                if (roll != 0.0f) {
                    local.z = 13.731041f * roll;
                    vehicle->powerups |= VEHICLE_STUNT_TURNING;
                }
                vehicle->powerups |= VEHICLE_STUNT;
            }
            QUAD_IS_SET(asked, &local);
            if (asked && local.x && local.z) {
                axis.x = vehicle->body->velocity.z;
                axis.y = 0.0f;
                axis.z = -vehicle->body->velocity.x;
                axis.w = 0.0f;
                length = sqrtf(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
                if (length > 1e-6f) {
                    Vec_Scale3(&axis, &axis, 1.0f / length);
                }
                if (length > 1.25f) {
                    rolls = 1;
                    if (local.z) {
                        Vec_Scale3(&v, &axis, 2.0f * local.x);
                        strength = 100.0f;
                    } else {
                        Vec_Scale3(&v, &axis, local.x);
                        strength = 10.0f;
                    }
                    Vec_Add3To(&world, &v, &world);
                    forward = Vec_Dot3(&vehicle->body->matrix.row[2], &axis);
                    if (AbsFloat(forward) < 0.8f) {
                        Vec_CrossTo(&v, &axis, &vehicle->body->matrix.row[2]);
                        Vec_Normalize3(&v, &v);
                        if (forward > 0.0f) {
                            Vec_Scale3(&v, &v, -8.80000019f * strength);
                        } else {
                            Vec_Scale3(&v, &v, 8.80000019f * strength);
                        }
                    } else {
                        v.x = -vehicle->body->matrix.row[2].z;
                        v.y = 0.0f;
                        v.z = vehicle->body->matrix.row[2].x;
                        v.w = 0.0f;
                        Vec_Scale3(&v, &v, 880.0f);
                    }
                    Vec_Add3To(&world, &v, &world);
                    turned = 1;
                }
                local.x = 0.0f;
            }
        }
        steady = 0.0f;
        if (!trick && vehicle->body->speed > MPH(60.0f) && !(vehicle->flags & (OBJECT_TIPPED | OBJECT_IN_TWISTER))) {
            up = vehicle->body->matrix.row[1].y;
            if (vehicle->powerups & VEHICLE_STUNT || !(up < 0.85f) || vehicle->suspension.airTime <= 1.0f) {
                Vec4 right;
                Vec4 slow;

                if (up < -0.9f) {
                    CopyQuad(&right, &vehicle->body->matrix.row[2]);
                } else {
                    Vec_Cross(&right, &vehicle->body->matrix.row[1], &vehicle->collision->groundNormal);
                }
                if (vehicle->powerups & VEHICLE_STUNT) {
                    scale = 60.75f;
                    damping = 12.96f;
                } else {
                    scale = 40.5f;
                    damping = 12.96f;
                }
                if (up < 0.9f) {
                    Vec_Scale3(&right, &right, 55.6317596f * scale);
                    Vec_Scale3To(&vehicle->body->spin, &slow, 55.6317596f * damping);
                    Vec_Sub3NoW(&right, &right, &slow);
                    Vec_Add3To(&world, &right, &world);
                    turned = 1;
                    steady = 1.0f;
                } else if (!vehicle->suspension.wheelsOnGround) {
                    Vec_Scale3By(&right, -55.6317596f * damping, &vehicle->body->spin);
                    Vec_Add3To(&world, &right, &world);
                    turned = 1;
                    steady = 1.0f;
                }
            }
        } else if (trick == 1) {
            if (vehicle->powerups |= vehicle->stuntHoldTime != 0) {
                if (vehicle->stuntHoldTime > 1200) {
                    scale = 24.0f;
                } else {
                    scale = 12.0f + 12.0f * (vehicle->stuntHoldTime / 1200.0f);
                }
            } else {
                scale = 12.0f;
            }
            Vec_Scale3By(&drag, -55.6317596f * scale, &vehicle->body->spin);
            Vec_Add3To(&world, &drag, &world);
            turned = 1;
            steady = 1.0f;
        }
        if (local.y != 0.0f && !steady) {
            Vec_Scale3By(&drag, -720.98761f, &vehicle->body->spin);
            Vec_Add3To(&world, &drag, &world);
            turned = 1;
        }
        if (asked || turned) {
            Vec4 turn;
            Vec4 step;
            Vec4 spin;

            turn.x = Vec_Dot3(&world, &vehicle->body->matrix.row[0]);
            turn.y = Vec_Dot3(&world, &vehicle->body->matrix.row[1]);
            turn.z = Vec_Dot3(&world, &vehicle->body->matrix.row[2]);
            turn.w = 0.0f;
            if (asked) {
                Vec_Add(&turn, &turn, &local);
            }
            Vec_Scale3(&step, &turn, dt);
            Vec_Mul(&step, &step, &scvec4flt_IMO);
            Mat_Load(&vehicle->body->matrix);
            Vec_RotateLoaded(&spin, &step);
#ifdef VERSION_RELEASE
            Vec_Add(&vehicle->body->spin, &spin, &vehicle->body->spin);
#else
            Vec_Add3(&vehicle->body->spin, &vehicle->body->spin, &spin);
#endif
        }
        if (vehicle->powerups & VEHICLE_STUNT && rolls) {
            vehicle->powerups |= VEHICLE_TUMBLING;
            CopyQuad(&vehicle->tumbleAxis, &axis);
        }
    }
}

STATIC void VehicleSuspension_InitSprings(VehicleSuspension *suspension, Vec4 *wheelHalfWidth, Vec4 *maxTravel,
                                          Vec4 *maxForce, Vec4 *minForce, Vec4 *compressionDamping,
                                          Vec4 *reboundDamping, f32 gravity)
{
    Vec4 mass;
    Vec4 critical;
    Vec4 inverse;

    CopyQuad(&suspension->wheelHalfWidth, wheelHalfWidth);
    CopyQuad(&suspension->maxTravel, maxTravel);
    Vec_Invert(&suspension->inverseMaxTravel, maxTravel);
    CopyQuad(&suspension->maxSpringForce, maxForce);
    CopyQuad(&suspension->minSpringForce, minForce);
    Vec_Sub(&suspension->springForceRange, minForce, maxForce);
    Vec_Invert(&inverse, maxTravel);
    Vec_Mul(&suspension->springRate, &inverse, &suspension->springForceRange);
    gravity = 1.0f / gravity;
    Vec_Scale(&mass, maxForce, gravity);
    Vec_Mul(&critical, &mass, &suspension->springRate);
    Vec_Sqrt(&critical, &critical);
    Vec_Mul(&suspension->reboundDamping, reboundDamping, &critical);
    Vec_Mul(&suspension->compressionDamping, compressionDamping, &critical);
}

STATIC void VehicleSuspension_Init(VehicleSuspension *suspension, VehicleSuspensionInit *init)
{
    s32 i;

    VehicleSuspension_InitSprings(suspension, &init->wheelHalfWidth, &init->maxTravel, &init->maxSpringForce, &init->minSpringForce,
                                  &init->compressionDamping, &init->reboundDamping, init->gravity);
    suspension->sideTorqueScale = init->sideTorqueScale;
    suspension->grip = init->grip;
    suspension->sideForceScale = init->sideForceScale;
    suspension->airTime = 0.0f;
    ClearQuad(&suspension->wheelSpin);
    ClearQuad(&suspension->wheelAngle);
    CopyQuad(&suspension->wheelRadius, &init->wheelRadius);
    CopyQuad(&suspension->travel, &init->maxTravel);
    suspension->wheelsOnGround = 0;
    suspension->gripScale.x = 1.0f;
    suspension->gripScale.y = 1.0f;
    suspension->gripScale.z = 1.0f;
    suspension->gripScale.w = 1.0f;
    suspension->wheelBase = init->mounts.row[0].z - init->mounts.row[2].z;
    for (i = 0; i < 4; i++) {
        Mat_SetIdentity(&suspension->wheels[i]);
        suspension->wheels[i].row[3].x = init->mounts.row[i].x;
        suspension->wheels[i].row[3].y = init->mounts.row[i].y - (&suspension->travel.x)[i];
        suspension->wheels[i].row[3].z = init->mounts.row[i].z;
        suspension->wheels[i].row[3].w = 1.0f;
    }
    suspension->launchTimers[1] = 2.0f;
    suspension->launchTimers[0] = 2.0f;
}

void Vehicle_StopTravelSounds(void)
{
}

STATIC void Vehicle_Destroy(Vehicle *vehicle)
{
    s32 i;

    Vehicle_StopTravelSounds();
    for (i = 0; i < 4; i++) {
        if (vehicle->skidMarks[i]) {
            SkidMark_Destroy(vehicle->skidMarks[i]);
        }
    }
    if (vehicle->surface) {
        SFXSurface_Destroy(vehicle->surface);
    }
    if (vehicle->extraSkidMark) {
        SkidMark_Destroy(vehicle->extraSkidMark);
    }
    if (vehicle->scrapeEffect) {
        vehicle->scrapeEffect->flags |= PARTICLE_DESTROY;
    }
    if (vehicle->hitEffect) {
        vehicle->hitEffect->flags |= PARTICLE_DESTROY;
    }
    if (vehicle->bottomOutEffect) {
        vehicle->bottomOutEffect->flags |= PARTICLE_DESTROY;
    }
    for (i = 0; i < 2; i++) {
        if (vehicle->trails[i]) {
            vehicle->trails[i]->flags |= TRAIL_ENDED;
        }
    }
    if (vehicle->powerups & VEHICLE_OWNS_CAR) {
        Circular_MemFreeFunc(vehicle->car->driver);
        Circular_MemFreeFunc(vehicle->car);
    }
    for (i = 0; i < vehicle->numExhausts; i++) {
        Vehicle_DestroyExhaustPort(&vehicle->exhausts[i]);
    }
    for (i = 0; i < 4; i++) {
        if (vehicle->suspension.effects[i]) {
            vehicle->suspension.effects[i]->flags |= PARTICLE_DESTROY;
        }
    }
    ParticleSystem_KillDeadSystems();
    PhysicalObject_Destroy((PhysicalObject *)vehicle);
}

void Vehicle_PauseSfx(Vehicle *vehicle, s32 pause)
{
    s32 i;

    if (pause) {
        if (vehicle->hitEffect) {
            vehicle->hitEffect->flags |= PARTICLE_PAUSED;
        }
        if (vehicle->scrapeEffect) {
            vehicle->scrapeEffect->flags |= PARTICLE_PAUSED;
        }
        if (vehicle->bottomOutEffect) {
            vehicle->bottomOutEffect->flags |= PARTICLE_PAUSED;
        }
        for (i = 0; i < vehicle->numExhausts; i++) {
            if (vehicle->exhausts[i].effects[0]) {
                vehicle->exhausts[i].effects[0]->flags |= PARTICLE_PAUSED;
            }
            if (vehicle->exhausts[i].effects[1]) {
                vehicle->exhausts[i].effects[1]->flags |= PARTICLE_PAUSED;
            }
        }
    } else {
        if (vehicle->hitEffect) {
            vehicle->hitEffect->flags &= ~PARTICLE_PAUSED;
        }
        if (vehicle->scrapeEffect) {
            vehicle->scrapeEffect->flags &= ~PARTICLE_PAUSED;
        }
        if (vehicle->bottomOutEffect) {
            vehicle->bottomOutEffect->flags &= ~PARTICLE_PAUSED;
        }
        for (i = 0; i < vehicle->numExhausts; i++) {
            if (vehicle->exhausts[i].effects[0]) {
                vehicle->exhausts[i].effects[0]->flags &= ~PARTICLE_PAUSED;
            }
            if (vehicle->exhausts[i].effects[1]) {
                vehicle->exhausts[i].effects[1]->flags &= ~PARTICLE_PAUSED;
            }
        }
    }
}

void Vehicle_Draw(Vehicle *vehicle)
{
    vehicle->assembly->render(vehicle->assembly, vehicle->renderArg);
#ifdef VERSION_RELEASE
    vehicle->powerups |= VEHICLE_DRAWN;
#endif
}

STATIC void Vehicle_PreProcess(Vehicle *vehicle)
{
    VehicleAssembly *assembly = vehicle->assembly;

    Mat_Load(&assembly->wideMounts);
    Mat_MulLoaded(&vehicle->suspension.mounts, &vehicle->body->matrix);
    Vec_Scale(&vehicle->suspension.front, &vehicle->body->matrix.row[2], assembly->wideMounts.row[0].z);
    Vec_Scale(&vehicle->suspension.rear, &vehicle->body->matrix.row[2], assembly->wideMounts.row[2].z);
    Vec_Scale(&vehicle->suspension.left, &vehicle->body->matrix.row[0], assembly->wideMounts.row[0].x);
    Vec_Scale(&vehicle->suspension.right, &vehicle->body->matrix.row[0], assembly->wideMounts.row[1].x);
    if (vehicle->collision->update) {
        vehicle->collision->update(vehicle->collision, &vehicle->body->matrix);
    }
}

STATIC void Vehicle_ComputeTerrainInfo(Vehicle *vehicle)
{
    Vec4 drop;
    Vec4 wide;
    Vec4 forward;
    Vec4 offset;
    Vec4 position[2];
    Vec4 normal;
    s32 valid[4];
    s8 hit[2];
    s32 i;
    s32 count;
    f32 reach;
    s32 j;
    f32 bump;
    VehicleSuspension *suspension = &vehicle->suspension;
    s32 last;
    f32 height;

    last = 0;
    if (vehicle->collision->terrain) {
        vehicle->collision->terrain(vehicle->collision, &vehicle->body->matrix.row[3]);
    }
    forward.x = vehicle->body->matrix.row[2].x;
    forward.y = 0.0f;
    forward.z = vehicle->body->matrix.row[2].z;
    forward.w = 0.0f;
    if (AbsFloat(forward.x) < 0.01f && AbsFloat(forward.z) < 0.01f) {
        count = 1;
    } else {
        Vec_Normalize(&forward, &forward);
        count = 2;
    }
    for (i = 0; i < 4; i++) {
        Vec_Scale(&drop, &vehicle->body->matrix.row[1], -(&suspension->travel.x)[i]);
        Vec_Add(&suspension->worldWheels[i].row[3], &drop, &suspension->mounts.row[i]);
        Vec_Scale(&drop, &vehicle->body->matrix.row[1], -(&suspension->wheelRadius.x)[i]);
        Vec_Scale(&wide, &vehicle->suspension.worldWheels[i].row[0], (&suspension->wheelHalfWidth.x)[i]);
        Vec_Sub(&drop, &drop, &wide);
        if (count > 1) {
            reach = 0.046875f * (&suspension->wheelRadius.x)[i];
            Vec_Add(&drop, &drop, &suspension->worldWheels[i].row[3]);
            Vec_Scale(&offset, &forward, reach);
            Vec_AddTo(&position[0], &drop, &offset);
            Vec_Sub(&position[1], &offset, &drop);
        } else {
            Vec_Add(&drop, &drop, &suspension->worldWheels[i].row[3]);
            suspension->notLookedUp[i][1] = 1;
        }
        bump = Wheel_GetBump(&suspension->worldWheels[i], (&suspension->groundRoughness.x)[i]);
        for (j = 0; j < count; j++) {
            height = TrkInfo_GetTerrainInfoFunc(&suspension->polys[i][j], &position[j], &normal, "UVehicle.c", 4293);
            height += bump;
            normal.w = 0.0f;
            if (suspension->polys[i][j] && height - position[j].y < 0.125f) {
                suspension->ground[j][i].y = height;
                suspension->ground[j][i].x = position[j].x;
                suspension->ground[j][i].z = position[j].z;
                suspension->ground[j][i].w = 1.0f;
                CopyQuad(&suspension->normals[j][i], &normal);
                hit[j] = 1;
                last = i;
            } else {
                hit[j] = 0;
            }
            suspension->notLookedUp[i][j] = 0;
        }
        if (count > 1) {
            if (hit[1] == 1 && hit[0] == 1) {
                valid[i] = 1;
            } else if (hit[0] == 0 && hit[1] == 1) {
                suspension->polys[i][0] = suspension->polys[i][1];
                suspension->ground[0][i].y = suspension->ground[1][i].y;
                suspension->ground[0][i].x = suspension->ground[1][i].x;
                suspension->ground[0][i].z = suspension->ground[1][i].z;
                suspension->ground[0][i].w = 1.0f;
                CopyQuad(&suspension->normals[0][i], &suspension->normals[1][i]);
                valid[i] = 1;
            } else if (hit[1] == 0 && hit[0] == 1) {
                suspension->polys[i][1] = suspension->polys[i][0];
                suspension->ground[1][i].y = suspension->ground[0][i].y;
                suspension->ground[1][i].x = suspension->ground[0][i].x;
                suspension->ground[1][i].z = suspension->ground[0][i].z;
                suspension->ground[1][i].w = 1.0f;
                CopyQuad(&suspension->normals[1][i], &suspension->normals[0][i]);
                valid[i] = 1;
            } else {
                valid[i] = 0;
            }
        } else if (hit[0] == 1) {
            valid[i] = 1;
        } else {
            valid[i] = 0;
        }
    }
    for (i = 0; i < 4; i++) {
        if (!valid[i]) {
            suspension->polys[i][0] = suspension->polys[last][0];
            CopyQuad(&suspension->ground[0][i], &suspension->ground[0][last]);
            CopyQuad(&suspension->normals[0][i], &suspension->normals[0][last]);
            if (!suspension->notLookedUp[i][1]) {
                suspension->polys[i][1] = suspension->polys[i][0];
                CopyQuad(&suspension->ground[1][i], &suspension->ground[0][i]);
                CopyQuad(&suspension->normals[1][i], &suspension->normals[0][i]);
            }
        }
    }
}

STATIC void VehicleSuspension_GetFrictionForces(Vehicle *vehicle, s32 turningIn, s32 wheel, u8 bit, Vec4 *unused,
                                                f32 *gripAlong, f32 *slideAlong, f32 *gripAcross, f32 *slideAcross, f32 load)
{
    VehicleSuspension *suspension = &vehicle->suspension;
    f32 grip;
    f32 limit;
    f32 tilt;

    if (load > 3100.9944f) {
        load = 3100.9944f;
    }
    if (vehicle->flags & OBJECT_TIPPED) {
        *gripAlong = 0.0f;
        *slideAlong = 0.0f;
        *gripAcross = 0.0f;
        *slideAcross = 0.0f;
        /*
         * BUG (release and prototype): The index is negative for the front wheels (0 and 1), because there are only
         * two launch timers, for the rear wheels. The write goes into effectTimers[2] and effectTimers[3]. After a
         * car tumbles and lands on its front wheels, the rear wheels make no particles for 2 seconds on the ground.
         */
        vehicle->suspension.launchTimers[wheel - 2] = 2.0f;
        return;
    }
    if (bit & 3) {
        if (vehicle->control.rearBrakeForce > 0.0f) {
            *gripAlong = 0.323759f * (&suspension->staticGrip.x)[wheel] * load;
            *slideAlong = 0.323759f * (&suspension->slidingGrip.x)[wheel] * load;
            *gripAcross = (&suspension->staticGrip.x)[wheel] * load;
            *slideAcross = (&suspension->slidingGrip.x)[wheel] * load;
        } else {
            *gripAlong = (&suspension->staticGrip.x)[wheel] * load;
            *slideAlong = (&suspension->slidingGrip.x)[wheel] * load;
            if (turningIn) {
                *gripAcross = 0.5f * (&suspension->staticGrip.x)[wheel] * load;
                *slideAcross = 0.5f * (&suspension->slidingGrip.x)[wheel] * load;
            } else {
                *gripAcross = (&suspension->staticGrip.x)[wheel] * load;
                *slideAcross = (&suspension->slidingGrip.x)[wheel] * load;
            }
        }
    } else if (vehicle->control.rearBrakeForce > 0.0f) {
        *gripAlong = 0.368192f * (&suspension->staticGrip.x)[wheel] * load;
        *slideAlong = 0.368192f * (&suspension->staticGrip.x)[wheel] * load;
        *gripAcross = 0.5f * (&suspension->staticGrip.x)[wheel] * load;
        *slideAcross = 0.5f * (&suspension->slidingGrip.x)[wheel] * load;
        vehicle->suspension.launchTimers[wheel - 2] = 2.0f;
    } else if (AbsFloat(vehicle->suspension.turnRate) < 1.0f && vehicle->control.engine.gear >= 0 &&
               vehicle->control.engine.gear < 2 && vehicle->control.driveForce != 0.0f &&
               WHEEL_GRIPS(vehicle->suspension.surfaces[wheel])) {
        grip = AbsFloat(vehicle->body->localVelocity.z);
        if (grip < MPH(20.0f)) {
            if (vehicle->suspension.launchTimers[wheel - 2] > 0.0f) {
                grip = 0.1f + 0.9f * (grip / MPH(20.0f));
                vehicle->suspension.launchTimers[wheel - 2] -= 0.01666f;
                if (vehicle->suspension.launchTimers[wheel - 2] < 0.0f) {
                    vehicle->suspension.launchTimers[wheel - 2] = 0.0f;
                }
                grip += (1.0f - grip) * (1.0f - vehicle->suspension.launchTimers[wheel - 2] / 2.0f);
            } else {
                grip = 1.0f;
            }
        } else {
            vehicle->suspension.launchTimers[wheel - 2] = 2.0f;
            grip = 1.0f;
        }
        *gripAlong = load * (grip * (&suspension->staticGrip.x)[wheel]);
        *slideAlong = load * (grip * (&suspension->staticGrip.x)[wheel]);
        *gripAcross = 0.5f * (&suspension->staticGrip.x)[wheel] * load;
        *slideAcross = 0.5f * (&suspension->slidingGrip.x)[wheel] * load;
    } else {
        vehicle->suspension.launchTimers[wheel - 2] = 2.0f;
        *gripAlong = (&suspension->staticGrip.x)[wheel] * load;
        *slideAlong = (&suspension->staticGrip.x)[wheel] * load;
        *gripAcross = 0.75f * (&suspension->staticGrip.x)[wheel] * load;
        *slideAcross = 0.75f * (&suspension->slidingGrip.x)[wheel] * load;
    }
    if (vehicle->recovery < 1.0f) {
        if (vehicle->recovery > 0.0f) {
            *gripAcross *= 0.45f + 0.55f * vehicle->recovery;
            *slideAcross *= 0.45f + 0.55f * vehicle->recovery;
        } else {
            *gripAcross *= 0.45f;
            *slideAcross *= 0.45f;
        }
    } else if (vehicle->fenceTimer) {
        *gripAcross *= 0.75f;
        *slideAcross *= 0.75f;
    }
    tilt = AbsFloat(vehicle->body->matrix.row[0].y);
    if (vehicle->powerups & VEHICLE_OFF_ROAD) {
        limit = 0.85f;
    } else {
        limit = 0.7f;
    }
    if (tilt > limit) {
        tilt = 1.0f - tilt;
        *slideAcross *= tilt;
        *gripAcross *= tilt;
    }
    tilt = AbsFloat(vehicle->body->matrix.row[2].y);
    if (tilt > limit) {
        tilt = 1.0f - tilt;
        *slideAlong *= tilt;
        *gripAlong *= tilt;
    } else if (vehicle->body->speed < MPH(40.0f) && tilt > 0.0f) {
        tilt = 1.0f + tilt / 0.7f;
        *slideAlong *= tilt;
        *gripAlong *= tilt;
    }
}

#define WHEELS_SLIP_ANGLE(angle, a, b) \
    { \
        f32 x; \
        f32 z; \
\
        x = ((a).x + (b).x) / 2.0f; \
        z = ((a).z + (b).z) / 2.0f; \
        if (AbsFloat(x) < 0.125f && AbsFloat(z) < 0.125f) { \
            angle = 0.0f; \
        } else { \
            angle = AbsFloat(Atan2(x, z)); \
            if (angle > PI / 2.0f) { \
                angle = AbsFloat(PI - angle); \
            } \
        } \
    }

#pragma fast_fptosi on
static inline void SuspensionSinCos(f32 angle, f32 *sin, f32 *cos)
{
    f32 *table = MA_fpSinTable_g;
    s32 index = FloatToInt(ANGLE_UNITS * angle);

    *sin = table[index & 0x3FFF];
    *cos = table[(index + 0x1000) & 0x3FFF];
}

STATIC void VehicleSuspension_Simulate(Vehicle *vehicle, f32 dt)
{
    f32 turn;
    Vec4 temp;
    Vec4 high;
    Vec4 low;
    Vec4 travel;
    Vec4 travelSpeed;
    Vec4 damping;
    Vec4 damperForce;
    Vec4 arms[4];
    Vec4 loads;
    Vec4 loadForces[4];
    Vec4 unused;
    Vec4 total;
    VehicleHit hit;
    Vec4 dots[2];
    Vec4 axles[2];
    Vec4 staticGrip;
    Vec4 slidingGrip;
    Vec4 hitArms[4];
    s32 i;
    VehicleSuspension *suspension = &vehicle->suspension;
    BoxPhysics *body = vehicle->body;
    s32 j;
    s32 pushes;
    VehicleControl *control = &vehicle->control;
    VehicleAssembly *assembly = vehicle->assembly;
    f32 slipping;
    f32 speed;
    f32 most;
    f32 lateral;
    s32 turningIn;
    f32 slide;
    f32 sum;
    f32 sideScale;
    s32 hitMask;
    u8 touched[4];
    f32 value;
    f32 frontLoad;
    f32 rearLoad;

    speed = body->speed;
    gTotalTime += dt;
    turningIn = 0;
    hitMask = 0;
    vehicle->powerups &= ~VEHICLE_TURBO_PUSH;
    vehicle->held = 0;
    if (vehicle->control.engine.type == 1) {
        if (!(vehicle->powerups & VEHICLE_STUNT)) {
            Vec4 push;

            vehicle->body->maxSpeed = vehicle->control.engine.gearTopSpeed;
            Vec_Scale(&push, &vehicle->body->matrix.row[2], control->driveForce);
            if (!suspension->wheelsOnGround) {
#ifdef VERSION_RELEASE
                if (control->driveForce < 0.0f) {
                    ClearQuad(&push);
                } else {
                    push.y = 0.0f;
                }
            }
            Physics_AddForce(body, &push);
#else
                push.y = 0.0f;
            }
            Physics_AddForce(body, &push);
#endif
            control->driveForce = 0.0f;
        }
    } else if (vehicle->powerups & VEHICLE_POWERUP_TURBO && vehicle->body->localVelocity.z < MPH(50.0f) && control->driveForce > 0.0f && suspension->wheelsOnGround) {
        Vec4 push;

        Vec_Scale(&push, &vehicle->body->matrix.row[2], control->driveForce);
        Physics_AddForce(body, &push);
        vehicle->powerups |= VEHICLE_TURBO_PUSH;
    }
    if (gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_VORTEX && vehicle->altitude < 0.503987312f && vehicle->altitude > 0.062998414f && vehicle->uprightness > 0.9f && body->speed > MPH(50.0f)) {
        f32 height;
        f32 scale;
        f32 upright;
        Vec4 push;

        upright = 9.99999809f * (vehicle->uprightness - 0.9f);
        if (vehicle->altitude < 0.125996828f) {
            height = 15.873415f * (vehicle->altitude - 0.062998414f);
        } else {
            height = 2.64556932f * (0.503987312f - vehicle->altitude);
        }
        if (body->speed > MPH(140.0f)) {
            scale = 1.0f;
        } else {
            scale = -0.147964135f * (MPH(50.0f) - body->speed);
        }
        Vec_Scale(&push, &vehicle->collision->groundNormal, scale * (height * (-2.0f * body->weight * upright)));
        Physics_AddForce(body, &push);
    }
    hit.count = 0;
    hit.depth = 0.0f;
    hit.unk_22 = 0;
    hit.flags = 0;
    ClearQuad(&hit.point);
    ClearQuad(&hit.normal);
    suspension->wheelsOnGround = 0;
    ClearQuad(&suspension->normalForces);
    Vec_Scale(&temp, &suspension->wheelSpin, dt);
    high.x = 0.805536568f;
    high.y = 0.805536568f;
    high.z = 0.805536568f;
    high.w = 0.805536568f;
    low.x = -0.805536568f;
    low.y = -0.805536568f;
    low.z = -0.805536568f;
    low.w = -0.805536568f;
    Vec_Clamp(&temp, &high, &low, &temp);
    Vec_Add(&suspension->wheelAngle, &suspension->wheelAngle, &temp);
    turn = 0.0f;
    if (speed > 0.0f) {
        if (speed < MPH(10.0f)) {
            turn = 0.0f;
        } else if (speed > MPH(120.0f)) {
            turn = 1.0f;
        } else {
            turn = (speed - MPH(10.0f)) / MPH(110.0f);
        }
        if (speed < MPH(10.0f)) {
            slide = 0.0f;
        } else if (speed > MPH(200.0f)) {
            slide = 1.0f;
        } else {
            /*
             * BUG (release and prototype): The range is 10 to 200 mph, but the divisor is for a range of 10 to 120
             * mph. Between 120 and 200 mph, the result is more than 1. Then gsSideSlipTurningCoef is negative, and a
             * side slip changes the turn rate in the opposite direction.
             */
            slide = (speed - MPH(10.0f)) / MPH(110.0f);
        }
    } else {
        slide = turn;
    }
    if (vehicle->body->speed < MPH(60.0f) && vehicle->control.driveForce != 0.0f && ((vehicle->body->localSpin.y > 0.0f && vehicle->suspension.turnRate > 0.0f) || (vehicle->body->localSpin.y < 0.0f && vehicle->suspension.turnRate < 0.0f))) {
        turningIn = 1;
    }
    gsSideSlipTurningCoef = 0.5f * (1.0f - slide);
    *(f32 *)&suspension->meanSlip =
        (suspension->slip.x + suspension->slip.y + suspension->slip.z + suspension->slip.w) / 4.0f;
    value = control->maxSteerSlow * (control->steer / control->maxSteer);
    mat44flt_EulerAngles(&suspension->wheels[1], -value, suspension->wheelAngle.y, PI);
    mat44flt_EulerAngles(&suspension->wheels[0], -value, suspension->wheelAngle.x, 0.0f);
    mat44flt_EulerAngles(&suspension->wheels[3], 0.0f, suspension->wheelAngle.w, PI);
#ifdef VERSION_RELEASE
    {
        f32 y = suspension->wheelAngle.z;

        mat44flt_EulerAngles(&suspension->wheels[2], 0.0f, y, 0.0f);
    }
#else
    mat44flt_EulerAngles(&suspension->wheels[2], 0.0f, suspension->wheelAngle.z, 0.0f);
#endif
    for (i = 0; i < 4; i++) {
        Mat_Load(&vehicle->body->matrix);
        Vec_RotateLoadedArray(3, &vehicle->suspension.worldWheels[i], &vehicle->suspension.wheels[i]);
    }
    ClearQuad(&suspension->slipAlong);
    ClearQuad(&suspension->slipAcross);
    Vec_CrossTo(&axles[0], &body->matrix.row[1], &vehicle->suspension.worldWheels[0].row[0]);
    Vec_CrossTo(&axles[1], &body->matrix.row[1], &vehicle->suspension.worldWheels[2].row[0]);
    *(s32 *)touched = 0;
    Mat_Load(&suspension->normals[0]);
    Vec_DotLoaded(&dots[0], &body->matrix.row[1]);
    Mat_Load(&suspension->normals[1]);
    Vec_DotLoaded(&dots[1], &body->matrix.row[1]);
    for (i = 0; i < 4; i++) {
        Vec4 points[2];
        Vec4 push;
        f32 along;
        f32 angle;
        f32 forward;
        f32 upward;
        f32 depth;
        f32 rise;
        f32 length;
        s32 index;
        s32 best;
        s32 count;
        f32 *table;

        if (*(u16 *)suspension->notLookedUp[i]) {
            continue;
        }
        count = 0;
        best = -1;
        sum = 0.0f;
        most = -6.25f;
        pushes = 0;
        for (j = 0; j < 2; j++) {
            along = Vec_Dot3(&suspension->normals[j][i], &axles[i >> 1]);
            value = (&dots[j].x)[i];
            if (value < 0.307f) {
                continue;
            }
            if (AbsFloat(along) > 0.01f) {
                angle = PI + Atan2(value, along);
                SuspensionSinCos(angle, &upward, &forward);
            } else if (AbsFloat(value) > 0.01f) {
                angle = PI + Atan2(along, value);
                SuspensionSinCos(angle, &forward, &upward);
            } else {
                continue;
            }
            touched[i] = 1;
            forward *= (&suspension->wheelRadius.x)[i];
            upward *= (&suspension->wheelRadius.x)[i];
            Vec_AddScaled(&points[j], &axles[i >> 1], &suspension->worldWheels[i].row[3], forward);
            Vec_AddScaled(&points[j], &body->matrix.row[1], &points[j], upward);
            Vec_Sub(&temp, &points[j], &suspension->ground[j][i]);
            Vec_AddScaled(&temp, &vehicle->suspension.worldWheels[i].row[0], &temp, -(&suspension->wheelHalfWidth.x)[i]);
            depth = Vec_Dot3(&temp, &suspension->normals[j][i]);
            rise = depth / value;
            if (rise > (&suspension->travel.x)[i]) {
                depth -= (&suspension->travel.x)[i] * value;
                rise = (&suspension->travel.x)[i];
                Vec_Scale(&temp, &suspension->normals[j][i], depth);
                if (pushes == 0) {
                    CopyQuadTo(&temp, &push);
                } else {
                    Vec_Add(&push, &push, &temp);
                }
                pushes++;
                Vec_Add(&points[j], &points[j], &temp);
            } else {
                if ((&suspension->travel.x)[i] - rise > (&suspension->maxTravel.x)[i]) {
                    rise = (&suspension->travel.x)[i] - (&suspension->maxTravel.x)[i];
                }
                Vec_AddScaled(&points[j], &body->matrix.row[1], &points[j], rise);
            }
            if (rise > most) {
                most = rise;
                best = j;
            }
            sum += rise;
            count++;
        }
        if (best >= 0) {
            if (pushes > 0) {
                if (pushes == 2) {
                    Vec_ScaleBy(&push, 0.5f, &push);
                }
                length = sqrtf(Vec_Dot(&push, &push));
                if (length > 0.000001f) {
                    Vec_Scale(&push, &push, 1.0f / length);
                }
                Vec_Sub(&hitArms[i], &body->matrix.row[3], &points[best]);
                if (length > hit.depth) {
                    hit.depth = length;
                }
                Vec_Add(&hit.point, &hitArms[i], &hit.point);
                Vec_Add(&hit.normal, &push, &hit.normal);
                hit.count++;
                hitMask |= 1 << i;
            }
            if (count > 0) {
                sum /= (f32)count;
            }
            (&travel.x)[i] = (&suspension->travel.x)[i] - sum;
            suspension->surfaces[i] = Poly_GetSurface(suspension->polys[i][best]);
            suspension->contactPolys[i] = suspension->polys[i][best];
            CopyQuad(&suspension->contacts[i].position, &points[best]);
            CopyQuad(&suspension->contacts[i].normal, &suspension->normals[best][i]);
            Vec_Project(&temp, &axles[i >> 1], &suspension->contacts[i].normal);
            Vec_Sub(&temp, &temp, &axles[i >> 1]);
            Vec_Normalize(&suspension->contacts[i].forward, &temp);
            Vec_Cross(&suspension->contacts[i].side, &suspension->contacts[i].normal, &suspension->contacts[i].forward);
        } else {
            (&travel.x)[i] = (&suspension->maxTravel.x)[i];
        }
    }
#ifdef VERSION_RELEASE
    if (*(s32 *)touched == 0 || vehicle->flags & OBJECT_FLOATS) {
#else
    if (*(s32 *)touched == 0) {
#endif
        ClearQuad(&suspension->springForces);
        CopyQuad(&suspension->travel, &suspension->maxTravel);
    } else {
        Vec4 around;
        f32 slow;
        f32 rolling;
        f32 grip;
        f32 front;
        f32 rear;
        f32 left;
        f32 right;
        f32 half;
        f32 tilt;
        f32 turning;
        f32 length;
        f32 width;
        s32 grounded;
        u8 bit;
        TerrainProperties *terrain;

        if (vehicle->body->speed < MPH(50.0f)) {
            slow = (MPH(50.0f) - vehicle->body->speed) / MPH(100.0f);
            rolling = 1.0f;
        } else {
            slow = 0.0f;
            rolling = 0.266335428f * vehicle->body->speed;
        }
        if (vehicle->powerups & VEHICLE_OFF_ROAD) {
            rolling *= 0.5f;
        }
        for (i = 0; i < 4; i++) {
            terrain = &gsTerrainProperties[suspension->surfaces[i]];
            if ((suspension->surfaces[i] == 0 || suspension->surfaces[i] == 12 || suspension->surfaces[i] == 1 || suspension->surfaces[i] == 9 || suspension->surfaces[i] == 13 || suspension->surfaces[i] == 16 || suspension->surfaces[i] == 2) && control->driveForce > 0.0f) {
                (&suspension->groundDrag.x)[i] = 0.0f;
            } else {
                (&suspension->groundDrag.x)[i] = terrain->drag * rolling;
            }
            (&suspension->groundRoughness.x)[i] = terrain->roughness;
            grip = terrain->grip;
            if (slow > 0.0f) {
                grip += (1.0f - grip) * slow;
            }
            if (vehicle->powerups & VEHICLE_OFF_ROAD) {
                grip += 0.5f * (1.0f - grip);
            }
            (&staticGrip.x)[i] = 1.1f * (grip * suspension->grip);
            (&slidingGrip.x)[i] = grip * suspension->grip;
        }
        if (vehicle->powerups & VEHICLE_POWERUP_TIRES) {
            Vec_Scale(&temp, &suspension->gripScale, 1.5f);
            Vec_Mul(&suspension->slidingGrip, &temp, &slidingGrip);
            Vec_Mul(&suspension->staticGrip, &temp, &staticGrip);
        } else if (vehicle->powerups & VEHICLE_POWERUP_GRIP) {
            Vec_Scale(&temp, &suspension->gripScale, 0.4f);
            Vec_Mul(&suspension->slidingGrip, &temp, &slidingGrip);
            Vec_Mul(&suspension->staticGrip, &temp, &staticGrip);
        } else if (vehicle->powerups & VEHICLE_POWERUP_INVINCIBLE) {
            Vec_Scale(&temp, &suspension->gripScale, 1.2f);
            Vec_Mul(&suspension->slidingGrip, &temp, &slidingGrip);
            Vec_Mul(&suspension->staticGrip, &temp, &staticGrip);
        } else {
            Vec_Mul(&suspension->slidingGrip, &suspension->gripScale, &slidingGrip);
            Vec_Mul(&suspension->staticGrip, &suspension->gripScale, &staticGrip);
        }
        Vec_Sub(&suspension->springForces, &travel, &suspension->maxTravel);
        Vec_Mul(&suspension->springForces, &suspension->springForces, &suspension->springForceRange);
        Vec_Mul(&suspension->springForces, &suspension->inverseMaxTravel, &suspension->springForces);
        Vec_Sub(&travelSpeed, &travel, &suspension->travel);
        value = 1.0f / dt;
        Vec_ScaleBy(&travelSpeed, value, &travelSpeed);
        for (i = 0; i < 4; i++) {
            if ((&travelSpeed.x)[i] > 0.0f) {
                (&damping.x)[i] = (&suspension->compressionDamping.x)[i];
            } else {
                (&damping.x)[i] = (&suspension->reboundDamping.x)[i];
            }
        }
        Vec_Mul(&damperForce, &travelSpeed, &damping);
        temp.x = -suspension->springForces.x;
        temp.y = -suspension->springForces.y;
        temp.z = -suspension->springForces.z;
        temp.w = -suspension->springForces.w;
        Vec_Clamp(&damperForce, &suspension->springForces, &temp, &damperForce);
        if (!(vehicle->flags & OBJECT_TIPPED)) {
            Vec_Add(&suspension->springForces, &damperForce, &suspension->springForces);
        }
        CopyQuad(&suspension->travel, &travel);
        grounded = 0;
        for (i = 0; i < 4; i++) {
            if ((&suspension->travel.x)[i] < (&suspension->maxTravel.x)[i]) {
                bit = 1 << i;
                grounded++;
                suspension->wheelsOnGround |= bit;
            }
        }
        for (i = 0; i < 4; i++) {
            Vec_Sub(&arms[i], &vehicle->body->center, &suspension->contacts[i].position);
        }
        front = sqrtf(suspension->front.x * suspension->front.x + suspension->front.z * suspension->front.z);
        rear = sqrtf(suspension->rear.x * suspension->rear.x + suspension->rear.z * suspension->rear.z);
        left = sqrtf(suspension->left.x * suspension->left.x + suspension->left.z * suspension->left.z);
        right = sqrtf(suspension->right.x * suspension->right.x + suspension->right.z * suspension->right.z);
        if (suspension->wheelsOnGround & WHEELS_FRONT && suspension->wheelsOnGround & WHEELS_REAR) {
            length = front + rear;
            frontLoad = rear * body->weight / length;
            rearLoad = front * body->weight / length;
        } else if (suspension->wheelsOnGround & WHEELS_FRONT) {
            frontLoad = body->weight;
            rearLoad = 0.0f;
        } else if (suspension->wheelsOnGround & WHEELS_REAR) {
            frontLoad = 0.0f;
            rearLoad = body->weight;
        } else {
            rearLoad = 0.0f;
            frontLoad = rearLoad;
        }
        if (suspension->wheelsOnGround & WHEELS_LEFT && suspension->wheelsOnGround & WHEELS_RIGHT) {
            width = left + right;
            if (width > 0.03125f) {
                loads.x = -(right * frontLoad) / width;
                loads.y = -(left * frontLoad) / width;
                loads.z = -(right * rearLoad) / width;
                loads.w = -(left * rearLoad) / width;
            } else {
                loads.x = frontLoad / 2.0f;
                loads.y = frontLoad / 2.0f;
                loads.z = rearLoad / 2.0f;
                loads.w = rearLoad / 2.0f;
            }
        } else if (suspension->wheelsOnGround & WHEELS_LEFT) {
            loads.x = -frontLoad;
            loads.z = -rearLoad;
            loads.y = 0.0f;
            loads.w = 0.0f;
        } else if (suspension->wheelsOnGround & WHEELS_RIGHT) {
            loads.x = 0.0f;
            loads.z = 0.0f;
            loads.y = -frontLoad;
            loads.w = -rearLoad;
        } else {
            loads.x = 0.0f;
            loads.z = 0.0f;
            loads.y = 0.0f;
            loads.w = 0.0f;
        }
        for (i = 0; i < 4; i++) {
            tilt = body->matrix.row[1].y * (&loads.x)[i];
            loadForces[i].x = -(body->matrix.row[1].x * tilt);
            loadForces[i].y = (&loads.x)[i] - body->matrix.row[1].y * tilt;
            loadForces[i].z = -(body->matrix.row[1].z * tilt);
            loadForces[i].w = 0.0f;
        }
        for (i = 0; i < 4; i++) {
            Vec_Cross(&around, &body->spin, &arms[i]);
            Vec_Add(&suspension->wheelVelocities[i], &around, &body->velocity);
            suspension->localVelocities[i].x = Vec_Dot3(&suspension->wheelVelocities[i], &suspension->contacts[i].side);
            suspension->localVelocities[i].y = Vec_Dot3(&suspension->wheelVelocities[i], &suspension->contacts[i].normal);
            suspension->localVelocities[i].z = Vec_Dot3(&suspension->wheelVelocities[i], &suspension->contacts[i].forward);
            suspension->localVelocities[i].w = 0.0f;
        }
        ClearQuad(&unused);
        ClearQuad(&total);
        if (suspension->wheelsOnGround) {
            f32 frontAngle;
            f32 speedAcross;
            f32 rearAngle;

            WHEELS_SLIP_ANGLE(frontAngle, suspension->localVelocities[0], suspension->localVelocities[1]);
            WHEELS_SLIP_ANGLE(rearAngle, suspension->localVelocities[2], suspension->localVelocities[3]);
            suspension->slipAcross[2] = suspension->slipAcross[3] = rearAngle >= PI / 2.0f ? 1.0f : rearAngle / (PI / 2.0f);
            suspension->slipAcross[0] = suspension->slipAcross[1] = frontAngle >= PI / 2.0f ? 1.0f : frontAngle / (PI / 2.0f);
            for (i = 0; i < 4; i++) {
                speedAcross = AbsFloat(suspension->localVelocities[i].x);
                if (speedAcross < 0.125f) {
                    suspension->slipAcross[i] = 0.0f;
                } else if (speedAcross < 3.125f) {
                    suspension->slipAcross[i] *= (speedAcross - 0.125f) / 3.0f;
                }
            }
        }
        if (control->engine.ratio != 0.0f && control->engine.type != 1) {
            f32 shaft;
            f32 leftWheel;
            f32 rightWheel;

            shaft = control->engine.speed / control->engine.ratio;
            leftWheel = 60.0f * (suspension->localVelocities[2].z / suspension->wheelRadius.z) / (2.0f * PI);
            rightWheel = 60.0f * (suspension->localVelocities[3].z / suspension->wheelRadius.w) / (PI * 2.0f);
            value = AbsFloat(shaft - leftWheel);
            if (value > 360.0f) {
                suspension->slipAlong.z = 1.0f;
            } else if (value > 15.0f) {
                suspension->slipAlong.z = (value - 15.0f) / 345.0f;
            }
            value = AbsFloat(shaft - rightWheel);
            if (value > 360.0f) {
                suspension->slipAlong.w = 1.0f;
            } else if (value > 15.0f) {
                suspension->slipAlong.w = (value - 15.0f) / 345.0f;
            }
            control->engine.slipSpeed = (leftWheel + rightWheel) / 2.0f - shaft;
            control->engine.absSlipSpeed = AbsFloat(control->engine.slipSpeed);
        } else {
            control->engine.slipSpeed = 0.0f;
            control->engine.absSlipSpeed = 0.0f;
        }
        control->engine.loadTorque = 0.0f;
        {
            f32 cornering = body->mass * body->localVelocity.z;

            cornering *= body->localVelocity.z * control->steer;
            lateral = -cornering / suspension->wheelBase;
        }
        if (vehicle->suspension.meanSlip > 0.25f) {
            lateral = 0.0f;
        } else {
            lateral *= 1.0f - 4.0f * vehicle->suspension.meanSlip;
        }
        if (vehicle->powerups & VEHICLE_POWERUP_TIRES) {
            sideScale = 2.0f * suspension->sideForceScale;
        } else if (vehicle->powerups & VEHICLE_POWERUP_INVINCIBLE) {
            sideScale = 1.25f * suspension->sideForceScale;
        } else {
            sideScale = suspension->sideForceScale;
        }
        if (vehicle->recovery < 0.0f) {
            sideScale = 0.0f;
        } else if (vehicle->recovery < 1.0f) {
            sideScale *= vehicle->recovery;
        }
        for (i = 0; i < 4; i++) {
            Vec4 load;
            Vec4 local;
            Vec4 force;
            f32 across;
            f32 brake;
            f32 gripAlong;
            Vec4 push;
            f32 slideAlong;
            f32 gripAcross;
            f32 slip;
            f32 limit;
            f32 drive;
            u8 bit;
            f32 spin;
            f32 slideAcross;

            if (!((&suspension->travel.x)[i] < (&suspension->maxTravel.x)[i])) {
                continue;
            }
            bit = 1 << i;
            if (suspension->surfaces[i] == TRK_SURFACE_WATER) {
                vehicle->inWater |= bit;
            }
            if (suspension->surfaces[i] == TRK_SURFACE_RESET) {
                vehicle->onReset |= bit;
            }
            load.x = -(body->matrix.row[1].x * (&suspension->springForces.x)[i]);
            load.y = -(body->matrix.row[1].y * (&suspension->springForces.x)[i]);
            load.z = -(body->matrix.row[1].z * (&suspension->springForces.x)[i]);
            load.w = 0.0f;
            local.x = Vec_Dot3(&load, &suspension->contacts[i].side);
            local.y = Vec_Dot3(&load, &suspension->contacts[i].normal);
            local.z = Vec_Dot3(&load, &suspension->contacts[i].forward);
            local.w = 0.0f;
            {
                f32 half = 0.5f * Vec_Dot3(&suspension->contacts[i].side, &loadForces[i]);

                local.x += half;
            }
            local.y += Vec_Dot3(&suspension->contacts[i].normal, &loadForces[i]);
            {
                f32 half = 0.5f * Vec_Dot3(&suspension->contacts[i].forward, &loadForces[i]);

                local.z += half;
            }
            local.x += lateral;
            VehicleSuspension_GetFrictionForces(vehicle, turningIn, i, bit, &suspension->localVelocities[i], &gripAlong, &slideAlong,
                                                &gripAcross, &slideAcross, AbsFloat(local.y));
            limit = gripAcross + (gripAcross - slideAcross);
            if (bit & WHEELS_FRONT) {
                drive = 0.0f;
                brake = control->frontBrakeForce;
            } else {
                brake = control->rearBrakeForce;
                if (brake == 0.0f) {
                    drive = control->driveForce;
                } else {
                    drive = 0.0f;
                }
                if (control->engine.ratio != 0.0f && control->engine.type != 1) {
                    spin = control->engine.slipSpeed * control->engine.data->inverseInertia / dt;
                    drive -= spin / (&suspension->wheelRadius.x)[i];
                }
            }
            if (brake != 0.0f) {
                if (suspension->localVelocities[i].z > 0.3125f) {
                    if (suspension->localVelocities[i].z > 6.25f) {
                        (&suspension->slipAlong.x)[i] = 1.0f;
                        value = slideAlong;
                    } else {
                        (&suspension->slipAlong.x)[i] = (suspension->localVelocities[i].z - 0.3125f) / 5.9375f;
                        if (i == 2 || i == 3) {
                            value = 4.0f * gripAlong - (&suspension->slipAlong.x)[i] * (gripAlong - slideAlong);
                        } else {
                            value = gripAlong - (&suspension->slipAlong.x)[i] * (gripAlong - slideAlong);
                        }
                    }
                    value = value <= brake ? value : brake;
                    local.z = -value;
                } else if (suspension->localVelocities[i].z < -0.3125f) {
                    if (suspension->localVelocities[i].z < -6.25f) {
                        (&suspension->slipAlong.x)[i] = 1.0f;
                        value = slideAlong;
                    } else {
                        (&suspension->slipAlong.x)[i] = (-suspension->localVelocities[i].z - 0.3125f) / 5.9375f;
                        if (i == 2 || i == 3) {
                            value = 4.0f * gripAlong - (&suspension->slipAlong.x)[i] * (gripAlong - slideAlong);
                        } else {
                            value = gripAlong - (&suspension->slipAlong.x)[i] * (gripAlong - slideAlong);
                        }
                    }
                    value = value <= brake ? value : brake;
                    local.z = value;
                } else {
                    (&suspension->slipAlong.x)[i] = 0.0f;
                    value = local.z;
                    if (value > 0.0f) {
                        value = value <= brake ? value : brake;
                        if (value > gripAlong) {
                            (&suspension->slipAlong.x)[i] = 0.1f;
                            value = gripAlong;
                        } else {
                            vehicle->held |= (u8)(1 << i);
                        }
                        local.z = value;
                    } else {
                        value = -value;
                        value = value <= brake ? value : brake;
                        if (value > gripAlong) {
                            (&suspension->slipAlong.x)[i] = 0.1f;
                            value = gripAlong;
                        } else {
                            vehicle->held |= (u8)(1 << i);
                        }
                        local.z = -value;
                    }
                }
            } else if (drive != 0.0f) {
                if ((&suspension->slipAlong.x)[i] > 0.0f) {
                    if (drive > 0.0f) {
                        local.z = gripAlong + (&suspension->slipAlong.x)[i] * (slideAlong - gripAlong);
                    } else {
                        local.z = -(gripAlong + (&suspension->slipAlong.x)[i] * (slideAlong - gripAlong));
                    }
                } else if (drive > gripAlong) {
                    (&suspension->slipAlong.x)[i] = 0.1f;
                    local.z = gripAlong;
                } else if (drive < -gripAlong) {
                    (&suspension->slipAlong.x)[i] = 0.1f;
                    local.z = -gripAlong;
                } else {
                    local.z = drive;
                }
            }
            if (suspension->localVelocities[i].z > 0.0f) {
                local.z -= (&suspension->groundDrag.x)[i];
            } else {
                local.z += (&suspension->groundDrag.x)[i];
            }
            if (bit & WHEELS_REAR && control->engine.gear > 1) {
                if ((&suspension->slipAlong.x)[i] > 0.0f) {
                    if (control->engine.slipSpeed < -0.0f) {
                        spin = -gripAlong * (&suspension->wheelRadius.x)[i];
                    } else if (control->engine.slipSpeed > 0.0f) {
                        spin = gripAlong * (&suspension->wheelRadius.x)[i];
                    } else {
                        spin = 0.0f;
                    }
                }
                control->engine.loadTorque += spin / control->engine.ratio;
            }
            if (brake > 0.8f * control->brakeForce) {
                (&suspension->wheelSpin.x)[i] = 0.0f;
            } else if (control->engine.ratio == 0.0f || bit & WHEELS_FRONT || gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_THOR) {
                (&suspension->wheelSpin.x)[i] = suspension->localVelocities[i].z / (&suspension->wheelRadius.x)[i];
            } else {
                (&suspension->wheelSpin.x)[i] = control->engine.angularSpeed / control->engine.ratio;
            }
            across = suspension->localVelocities[i].x;
            if (across > 0.3125f) {
                if (across > 6.25f) {
                    local.x = -slideAcross;
                    slip = 1.0f;
                } else {
                    slip = (across - 0.3125f) / 5.9375f;
                    local.x = -(gripAcross - slip * (gripAcross - slideAcross));
                }
                Vec_Scale(&push, &suspension->contacts[i].side, slip * (local.x * sideScale));
                Physics_AddForce(body, &push);
            } else if (across < -0.3125f) {
                if (across < -6.25f) {
                    local.x = slideAcross;
                    slip = 1.0f;
                } else {
                    slip = (-across - 0.3125f) / 5.9375f;
                    local.x = gripAcross - slip * (gripAcross - slideAcross);
                }
                Vec_Scale(&push, &suspension->contacts[i].side, slip * (local.x * sideScale));
                Physics_AddForce(body, &push);
            } else if (local.x > limit) {
                local.x = -slideAcross;
            } else if (local.x < -limit) {
                local.x = slideAcross;
            } else if (local.x > gripAcross) {
                local.x = -((local.x - gripAcross) * (slideAcross - gripAcross) / (limit - gripAcross));
            } else if (local.x < -gripAcross) {
                local.x = (-local.x - gripAcross) * (slideAcross - gripAcross) / (limit - gripAcross);
            } else {
                if (brake != 0.0f) {
                    vehicle->held |= (u8)(0x10 << i);
                }
                local.x = -local.x;
                {
                    f32 resistance = -(across * gripAcross) / 0.3125f;

                    Vec_Scale(&push, &suspension->contacts[i].side, resistance * sideScale);
                }
                Physics_AddForce(body, &push);
                local.x -= across * gripAcross / 0.3125f;
            }
            local.y = -local.y;
            (&suspension->normalForces.x)[i] = local.y;
            force.x = suspension->contacts[i].side.x * local.x;
            force.y = suspension->contacts[i].side.y * local.x;
            force.z = suspension->contacts[i].side.z * local.x;
            force.w = 0.0f;
            if (vehicle->uprightness < 0.95f) {
                value = 0.0f;
            } else {
                value = 1.0f - (1.0f - vehicle->uprightness) / (1.0f - 0.95f);
            }
            Physics_AddScaledTorquingForce(value * suspension->sideTorqueScale, body, &force, &arms[i]);
            force.x = suspension->contacts[i].forward.x * local.z;
            force.y = suspension->contacts[i].forward.y * local.z;
            force.z = suspension->contacts[i].forward.z * local.z;
            Physics_AddScaledTorquingForce(value, body, &force, &arms[i]);
            Vec_Add(&total, &total, &force);
            push.x = suspension->contacts[i].normal.x * local.y;
            push.y = suspension->contacts[i].normal.y * local.y;
            push.z = suspension->contacts[i].normal.z * local.y;
            push.w = 0.0f;
            Physics_AddTorquingForce(body, &push, &arms[i]);
        }
        if (vehicle->suspension.wheelsOnGround) {
            f32 fastest;
            s32 j;
            f32 strength;

            fastest = 0.0f;
            for (j = 0; j < 4; j++) {
                if ((&travelSpeed.x)[j] > fastest) {
                    fastest = (&travelSpeed.x)[j];
                }
            }
            if (fastest > 0.125f) {
                if (fastest > 0.9375f) {
                    strength = 1.0f;
                } else {
                    strength = (fastest - 0.125f) / 0.8125f;
                }
                if (vehicle->powerups & VEHICLE_PLAYER) {
                    CarDriver *player = vehicle->car->driver;

                    player->rumbleTime = (s32)(185.0f * strength) + 70;
                }
            }
        }
        if (speed > 0.0f) {
            suspension->turnRate = vehicle->body->localVelocity.z * -control->steer / suspension->wheelBase;
            turning = AbsFloat(control->steer);
            suspension->turnRate -=
                gsSideSlipTurningCoef * (vehicle->body->localVelocity.x * turning) / suspension->wheelBase;
            if (suspension->wheelsOnGround) {
                f32 dot;
                f32 facing;

                dot = Vec_Dot3(&body->spin, &body->matrix.row[1]);
                value = vehicle->suspension.turnRate - dot;
                if (vehicle->recovery < 1.0f) {
                    if (vehicle->recovery <= 0.0f) {
                        goto turned;
                    }
                    if (vehicle->powerups & VEHICLE_POWERUP_SPIN || AbsFloat(vehicle->body->localVelocity.z) < MPH(40.0f)) {
                        value *= vehicle->recovery;
#ifdef VERSION_RELEASE
                    } else if (vehicle->powerups & VEHICLE_POWERUP_PUSHED && vehicle->recovery < 0.2f) {
                        value *= 5.0f * vehicle->recovery;
#endif
                    }
                }
                value = body->inertia.y * (value * turn) / dt;
                if (vehicle->collision->fenceHit > 0 && body->speed > 0.625f) {
                    dot = Vec_Dot3(&vehicle->collision->fenceNormal, &vehicle->body->matrix.row[2]);
                    facing = AbsFloat(dot);
                    if (facing < 0.85f && dot < 0.0f) {
                        Vec_SubTo(&temp, &vehicle->collision->fencePoint, &vehicle->body->matrix.row[3]);
                        dot = Vec_Dot3(&temp, &vehicle->body->matrix.row[0]);
                        if (dot > 0.0f) {
                            facing = -facing;
                        }
                        if (body->speed < 3.125f) {
                            facing *= 0.4f * (body->speed - 0.625f);
                        }
                        value += 147.058807f * vehicle->body->inertia.y * facing;
                    }
                }
                Vec_Scale(&temp, &body->matrix.row[1], value);
                Vec_Add(&body->torque, &temp, &body->torque);
            }
        }
turned:
        if (hit.count && !vehicle->collision->groundHit) {
            Vec4 impulse;
            Vec4 displacement;
            Vec4 normal;
            f32 limit;
            Vec4 point;
            f32 scale;
            s32 particle;
            TrkPoly *poly;

            if (hit.count > 1) {
                scale = 1.0f / (f32)hit.count;
                Vec_Scale(&hit.normal, &hit.normal, scale);
                Vec_Scale(&hit.point, &hit.point, scale);
            }
            Vec_Scale(&displacement, &hit.normal, hit.depth);
            displacement.w = 0.0f;
            Vec_Add(&body->displacement, &body->displacement, &displacement);
#ifdef VERSION_RELEASE
            body->flags |= PHYSICS_DISPLACED;
#endif
            turn = 10.0f;
            limit = 2.0f * vehicle->body->weight;
            for (i = 0; i < 4; i++) {
                if (hitMask & (1 << i)) {
                    if (suspension->notLookedUp[i][1] == 1) {
                        CopyQuad(&normal, &suspension->normals[0][i]);
                    } else if (suspension->normals[0][i].y > suspension->normals[1][i].y) {
                        CopyQuad(&normal, &suspension->normals[0][i]);
                    } else {
                        CopyQuad(&normal, &suspension->normals[1][i]);
                    }
                    value = Vec_Dot3(&suspension->wheelVelocities[i], &normal);
                    if (value < 0.0f) {
                        scale = value * (&loads.x)[i] / (0.5f * GRAVITY * turn * dt);
                        if (scale > limit) {
                            scale = limit;
                        }
                        Vec_Scale(&impulse, &normal, scale);
#ifdef VERSION_RELEASE
                        {
                            Vec4 *arm = &hitArms[i];

                            Physics_AddScaledTorquingForce(1.0f, body, &impulse, arm);
                        }
#else
                        Physics_AddScaledTorquingForce(1.0f, body, &impulse, &hitArms[i]);
#endif
                    }
                }
            }
            if (hit.count > 1 && CPU_LOAD < SCRAPE_LOAD) {
                Vec_Add(&point, &hit.point, &vehicle->body->matrix.row[3]);
                TrkInfo_GetTerrainInfoFunc(vehicle->collision->poly, &point, 0, "UVehicle.c", 5889);
                poly = *vehicle->collision->poly;
                if (poly) {
                    particle = Sfx_GetScrapeParticleID(poly->surface);
                    if (particle != -2 && vehicle->bottomOutEffect) {
#ifdef VERSION_RELEASE
                        Vec_AddScaled(&point, &vehicle->body->velocity, &point, -dt);
#endif
                        ParticleSystem_AddBurst(vehicle->bottomOutEffect, particle, &point, 0, 10);
                    }
                }
            }
        }
    }
    Vec_Add(&suspension->slip, &suspension->slipAcross, &suspension->slipAlong);
    Vec_Clamp(&suspension->slip, &gvec4flt_one, &gvec4flt_zero, &suspension->slip);
    for (i = 0; i < 4; i++) {
        slipping = (&suspension->slip.x)[i];
        if (slipping < 0.15f) {
            (&suspension->slip.x)[i] = 0.0f;
        } else {
            (&suspension->slip.x)[i] = (slipping - 0.15f) / 0.85f;
        }
    }
    for (i = 0; i < 4; i++) {
        if (i == 2 || i == 0) {
            suspension->wheels[i].row[3].x = assembly->wideMounts.row[i].x;
        } else {
            suspension->wheels[i].row[3].x = assembly->wideMounts.row[i].x;
        }
        suspension->wheels[i].row[3].y = assembly->wideMounts.row[i].y - (&suspension->travel.x)[i];
        suspension->wheels[i].row[3].z = assembly->wideMounts.row[i].z;
        suspension->wheels[i].row[3].w = 1.0f;
    }
    if (!suspension->wheelsOnGround) {
        suspension->airTime += dt;
    } else {
        suspension->airTime = 0.0f;
    }
}

#pragma fast_fptosi reset

STATIC void BasicVehicleAssembly_Render(VehicleAssembly *assembly, s32 arg)
{
    VM_vAddObjectToCurrentViewportObjectsList(assembly->body, -1);
    if (assembly->body->lod < 2) {
        VM_vAddObjectToCurrentViewportObjectsList(&assembly->tires[0], assembly->body->lod);
        VM_vAddObjectToCurrentViewportObjectsList(&assembly->tires[1], assembly->body->lod);
        VM_vAddObjectToCurrentViewportObjectsList(&assembly->tires[2], assembly->body->lod);
        VM_vAddObjectToCurrentViewportObjectsList(&assembly->tires[3], assembly->body->lod);
        if (assembly->body->lod == 0) {
            if (assembly->exhaust.model) {
                VM_vAddObjectToCurrentViewportObjectsList(&assembly->exhaust, 0);
            }
#ifdef VERSION_RELEASE
            if (assembly->unk_0B0.model && gNumPlayers < 2) {
#else
            if (assembly->unk_0B0.model) {
#endif
                VM_vAddObjectToCurrentViewportObjectsList(&assembly->unk_0B0, 0);
            }
            if (assembly->glows[0].model) {
                VM_vAddObjectToCurrentViewportObjectsList(&assembly->glows[0], 0);
            }
            if (assembly->glows[1].model) {
                VM_vAddObjectToCurrentViewportObjectsList(&assembly->glows[1], 0);
            }
        }
    }
    if (assembly->extra) {
        assembly->extra->render(assembly->extra, arg);
    }
}

STATIC void BasicVehicleAssembly_Update(Vehicle *vehicle, f32 dt, VehicleAssembly *assembly)
{
    Vec4 rearAxle;
    Vec4 frontAxle;
    Mat44 exhaust;
    Mat44 rotation;
    s32 i;
    f32 spin;
    f32 *table;
    f32 cos;
    f32 sin;
    f32 shake;
    f32 ratio;
    f32 phase;

    Mat_CopyTo(&vehicle->body->matrix, &vehicle->assembly->body->matrix);
    for (i = 0; i < 4; i++) {
        spin = AbsFloat((&vehicle->suspension.wheelSpin.x)[i]);
        if (spin > 8.0f * PI) {
            assembly->tires[i].model = assembly->tireModels[(i >> 1) + 2];
        } else {
            assembly->tires[i].model = assembly->tireModels[i >> 1];
        }
    }
    for (i = 0; i < 4; i++) {
        Mat_Load(&vehicle->suspension.wheels[i]);
        Mat_MulLoaded(&vehicle->suspension.worldWheels[i], &vehicle->lastMatrix);
        Mat_Copy(&assembly->tires[i].matrix, &vehicle->suspension.worldWheels[i]);
    }
    if (assembly->glows[0].model) {
        Vec_Sub(&rearAxle, &vehicle->suspension.worldWheels[2].row[3], &vehicle->suspension.worldWheels[3].row[3]);
        Vec_AddScaled(&assembly->glows[0].matrix.row[3], &rearAxle, &vehicle->suspension.worldWheels[2].row[3], 0.5f);
        Vec_Normalize(&assembly->glows[0].matrix.row[0], &rearAxle);
        CopyQuad(&assembly->glows[0].matrix.row[2], &vehicle->body->matrix.row[2]);
        Vec_Cross(&assembly->glows[0].matrix.row[1], &assembly->glows[0].matrix.row[2],
                  &assembly->glows[0].matrix.row[0]);
        Vec_Scale(&assembly->glows[0].matrix.row[0], &assembly->glows[0].matrix.row[0], assembly->glowScale[0]);
        Vec_Scale(&assembly->glows[0].matrix.row[1], &assembly->glows[0].matrix.row[1], assembly->glowScale[1]);
        Vec_Scale(&assembly->glows[0].matrix.row[2], &assembly->glows[0].matrix.row[2], assembly->glowScale[2]);
    }
    if (assembly->glows[1].model) {
        Vec_Sub(&frontAxle, &vehicle->suspension.worldWheels[0].row[3], &vehicle->suspension.worldWheels[1].row[3]);
        Vec_AddScaled(&assembly->glows[1].matrix.row[3], &frontAxle, &vehicle->suspension.worldWheels[0].row[3], 0.5f);
        Vec_Normalize(&assembly->glows[1].matrix.row[0], &frontAxle);
        CopyQuad(&assembly->glows[1].matrix.row[2], &vehicle->body->matrix.row[2]);
        Vec_Cross(&assembly->glows[1].matrix.row[1], &assembly->glows[1].matrix.row[2],
                  &assembly->glows[1].matrix.row[0]);
        Vec_Scale(&assembly->glows[1].matrix.row[0], &assembly->glows[1].matrix.row[0], assembly->glowScale[0]);
        Vec_Scale(&assembly->glows[1].matrix.row[1], &assembly->glows[1].matrix.row[1], assembly->glowScale[1]);
        Vec_Scale(&assembly->glows[1].matrix.row[2], &assembly->glows[1].matrix.row[2], assembly->glowScale[2]);
    }
    if (assembly->exhaust.model) {
        Mat_Copy(&assembly->unk_0B0.matrix, &vehicle->body->matrix);
    }
    if (assembly->exhaust.model) {
        if (vehicle->exhaustInfo) {
            ratio = vehicle->control.engine.speed / vehicle->control.engine.data->maxSpeed;
            phase = gsTotalSimTime * (24.190264f + 17.59292f * ratio);
            table = MA_fpSinTable_g;
            sin = table[FloatToInt(ANGLE_UNITS * phase) & 0x3FFF];
            cos = table[(FloatToInt(ANGLE_UNITS * (2.66f * phase)) + 0x1000) & 0x3FFF];
            if (vehicle->exhaustInfo->shake == 1) {
                shake = PI / 700.0f * (sin * cos);
                mat44flt_EulerAngles(&rotation, 0.0f, shake, shake);
            } else if (vehicle->exhaustInfo->shake == 2) {
                shake = PI / 55.0f * (sin * cos);
                mat44flt_EulerAngles(&rotation, shake, shake, shake);
            } else {
                goto still;
            }
        } else {
still:
#ifdef VERSION_RELEASE
            {
                f32 zero = 0.0f;

                mat44flt_EulerAngles(&rotation, zero, zero, zero);
            }
#else
            mat44flt_EulerAngles(&rotation, 0.0f, 0.0f, 0.0f);
#endif
        }
        CopyQuad(&rotation.row[3], &assembly->exhaustOffset);
        Mat_Load(&rotation);
        Mat_MulLoaded(&exhaust, &vehicle->body->matrix);
        Mat_Copy(&assembly->exhaust.matrix, &exhaust);
    }
    Mat_Load(&assembly->body->matrix);
    Vec_TransformLoaded(&assembly->body->center, &assembly->body->model->sphere);
    CopyQuadTo(&vehicle->collision->groundNormal, &assembly->body->groundNormal);
    assembly->body->ground = vehicle->collision->ground;
    for (i = 0; i < 4; i++) {
        Mat_Load(&assembly->tires[i].matrix);
        Vec_TransformLoaded(&assembly->tires[i].center, &assembly->tires[i].model->sphere);
        CopyQuad(&assembly->tires[i].groundNormal, &vehicle->suspension.contacts[i].normal);
        assembly->tires[i].ground = vehicle->suspension.contacts[i].position.y;
    }
    if (assembly->extra) {
        assembly->extra->update(vehicle, dt, assembly->extra);
    }
}

STATIC void VehicleAssembly_SetTireMounts(VehicleAssembly *assembly, f32 offset)
{
    Mat_Copy(&assembly->wideMounts, &assembly->mounts);
    assembly->wideMounts.row[0].x += offset;
    assembly->wideMounts.row[2].x += offset;
    assembly->wideMounts.row[1].x -= offset;
    assembly->wideMounts.row[3].x -= offset;
}

STATIC void Vehicle_InitBasicVehicleAssembly(VehicleAssemblyInit *init, VehicleAssembly *assembly)
{
    Object3D **glow;
    f32 size;

    assembly->kind = init->kind;
    assembly->body = init->body;
    init->body->lightEnv = init->lightEnv;
    assembly->tireModels[0] = init->tireModels[0];
    assembly->tireModels[1] = init->tireModels[1];
    assembly->tireModels[2] = init->tireModels[2];
    assembly->tireModels[3] = init->tireModels[3];
    Mat_Copy(&assembly->mounts, &init->mounts);
    VehicleAssembly_SetTireMounts(assembly, 0.0f);
    Object_Init(&assembly->tires[1], assembly->tireModels[0], ASSEMBLY_FLAGS(init));
    Object_Init(&assembly->tires[0], assembly->tireModels[0], ASSEMBLY_FLAGS(init));
    Object_Init(&assembly->tires[2], assembly->tireModels[1], ASSEMBLY_FLAGS(init));
    Object_Init(&assembly->tires[3], assembly->tireModels[1], ASSEMBLY_FLAGS(init));
    assembly->tires[1].lightEnv = init->lightEnv;
    assembly->tires[0].lightEnv = init->lightEnv;
    assembly->tires[2].lightEnv = init->lightEnv;
    assembly->tires[3].lightEnv = init->lightEnv;
    Object_Init(&assembly->exhaust, init->exhaustModel, ASSEMBLY_FLAGS(init));
    Object_Init(&assembly->unk_0B0, init->unk_60, ASSEMBLY_FLAGS(init));
    Object_Init(&assembly->unk_1D0, init->unk_68, ASSEMBLY_FLAGS(init));
    assembly->exhaust.lightEnv = init->lightEnv;
    assembly->unk_0B0.lightEnv = init->lightEnv;
    assembly->unk_1D0.lightEnv = init->lightEnv;
    if (init->flags & 3) {
        glow = (Object3D **)Resources_Get(TAG_O3D, 0x1772);
        if (glow) {
            Object_Init(&assembly->glows[0], *glow, ASSEMBLY_FLAGS(init));
            if (init->flags & 2) {
                Object_Init(&assembly->glows[1], *glow, ASSEMBLY_FLAGS(init));
            } else {
                Object_Init(&assembly->glows[1], NULL, ASSEMBLY_FLAGS(init));
            }
            size = 2.0f * assembly->glows[0].model->boxMax.v[0];
            assembly->glowScale[1] = assembly->glowScale[0] =
                AbsFloat(init->mounts.row[2].x - init->mounts.row[3].x) / size;
            assembly->glowScale[2] = assembly->glowScale[0];
        } else {
            Object_Init(&assembly->glows[0], NULL, ASSEMBLY_FLAGS(init));
            Object_Init(&assembly->glows[1], NULL, ASSEMBLY_FLAGS(init));
        }
        assembly->glows[0].lightEnv = init->lightEnv;
        assembly->glows[1].lightEnv = init->lightEnv;
    } else {
        Object_Init(&assembly->glows[0], NULL, ASSEMBLY_FLAGS(init));
        Object_Init(&assembly->glows[1], NULL, ASSEMBLY_FLAGS(init));
    }
    CopyQuad(&assembly->exhaustOffset, &init->exhaustOffset);
    assembly->update = BasicVehicleAssembly_Update;
    assembly->render = BasicVehicleAssembly_Render;
    assembly->destroy = NULL;
    assembly->extra = init->extra;
}

VehicleAssembly *Vehicle_CreateBasicVehicleAssembly(VehicleAssemblyInit *init)
{
    VehicleAssembly *assembly = Circular_MemAllocFunc(sizeof(VehicleAssembly), 2, OBJECT_ALIGN);

    Vehicle_InitBasicVehicleAssembly(init, assembly);
    return assembly;
}

STATIC void CarLevel2Assembly_Render(VehicleAssembly *base, s32 arg)
{
    CarLevel2Assembly *assembly = (CarLevel2Assembly *)base;

    BasicVehicleAssembly_Render(base, arg);
    if (assembly->base.body->lod == 0) {
        if (assembly->engine.model) {
            VM_vAddObjectToCurrentViewportObjectsList(&assembly->engine, 0);
        }
        if (assembly->spinner.model) {
            VM_vAddObjectToCurrentViewportObjectsList(&assembly->spinner, 0);
        }
    }
}

STATIC void CarLevel2Assembly_Update(Vehicle *vehicle, f32 dt, VehicleAssembly *base)
{
    CarLevel2Assembly *assembly = (CarLevel2Assembly *)base;
    Mat44 engine;
    Mat44 spinner;
    s32 type;
    f32 shake;
    f32 ratio;
    f32 speed;
    f32 phase2;
    f32 *table;
    f32 torque;
    f32 roll;
    s32 index;
    f32 cos;
    f32 sin2;
    s32 index2;
    f32 cos2;
    f32 sin;
    f32 phase;
    f32 shake2;
    f32 zero;

    BasicVehicleAssembly_Update(vehicle, dt, base);
    if (vehicle->control.engine.netTorque > vehicle->control.engine.netTorqueLimit) {
        torque = 1.0f;
    } else if (vehicle->control.engine.netTorque < -vehicle->control.engine.netTorqueLimit) {
        torque = -1.0f;
    } else {
        torque = vehicle->control.engine.netTorque / vehicle->control.engine.netTorqueLimit;
    }
    if (vehicle->control.engine.speed > vehicle->control.engine.data->maxSpeed) {
        speed = 1.0f;
    } else {
        speed = vehicle->control.engine.speed / vehicle->control.engine.data->maxSpeed;
    }
    roll = 0.0f;
    if (assembly->engine.model) {
        type = gCarSetup.cars[vehicle->car->selection].carType;
        if (type == CAR_TYPE_REDNECK_ROCKET) {
            ratio = vehicle->control.engine.speed / vehicle->control.engine.data->maxSpeed;
            phase = gsTotalSimTime * (24.190264f + 17.59292f * ratio);
            table = MA_fpSinTable_g;
            index = FloatToInt(ANGLE_UNITS * phase);
            sin = table[index & 0x3FFF];
            index2 = FloatToInt(ANGLE_UNITS * (2.66f * phase));
            cos = table[(index2 + 0x1000) & 0x3FFF];
            if (vehicle->exhaustInfo->shake == 1) {
                shake = PI / 700.0f * (sin * cos);
                mat44flt_EulerAngles(&assembly->engineMatrix, roll, shake, shake);
            } else if (vehicle->exhaustInfo->shake == 2) {
                shake = PI / 55.0f * (sin * cos);
                mat44flt_EulerAngles(&assembly->engineMatrix, shake, shake, shake);
            } else {
                mat44flt_EulerAngles(&assembly->engineMatrix, roll, roll, roll);
            }
        } else {
            phase2 = gsTotalSimTime * (24.190264f + 17.59292f * speed);
            sin2 = MA_fpSinTable_g[FloatToInt(ANGLE_UNITS * phase2) & 0x3FFF];
            cos2 = MA_fpSinTable_g[FloatToInt(4096.0f + ANGLE_UNITS * (2.66f * phase2)) & 0x3FFF];
            shake2 = sin2 * cos2 * (PI / 64.0f * (1.0f - AbsFloat(speed)));
            if (type == CAR_TYPE_LAND_SHARK) {
                shake2 *= 0.5f;
            }
            roll = shake2 + PI / 24.0f * roll;
            zero = 0.0f;
            mat44flt_EulerAngles(&assembly->engineMatrix, zero, zero, roll);
        }
        Mat_Load(&assembly->engineMatrix);
        Mat_MulLoaded(&engine, &vehicle->body->matrix);
        Mat_Copy(&assembly->engine.matrix, &engine);
        if (assembly->spinner.model) {
            assembly->angle += PI * dt * (7.63f + 14.63f * AbsFloat(speed));
            mat44flt_EulerAngles(&assembly->spinnerMatrix, 0.0f, 0.0f, assembly->angle);
            Mat_Load(&assembly->spinnerMatrix);
            Mat_MulLoaded(&spinner, &engine);
            Mat_Copy(&assembly->spinner.matrix, &spinner);
        }
    }
}

STATIC void Vehicle_InitCarLevel2Assembly(VehicleAssemblyInit *init, CarLevel2Assembly *assembly)
{
    Vehicle_InitBasicVehicleAssembly(init, &assembly->base);
    Object_Init(&assembly->engine, init->moverModels[0], 0);
    assembly->engine.lightEnv = init->lightEnv;
    Mat_SetIdentity(&assembly->engineMatrix);
    CopyQuad(&assembly->engineMatrix.row[3], &init->moverOffsets[0]);
    assembly->models[0] = init->moverModels[1];
    assembly->models[1] = init->moverModels[2];
    Object_Init(&assembly->spinner, init->moverModels[1], 0);
    assembly->spinner.lightEnv = init->lightEnv;
    Mat_SetIdentity(&assembly->spinnerMatrix);
    CopyQuad(&assembly->spinnerMatrix.row[3], &init->moverOffsets[1]);
    /*
     * PROBABLE BUG (release and prototype): This function does not set assembly->angle, and the allocator does not
     * clear the memory. Thus the first angle of the spinner is an unknown value. If that value is very large, the
     * spinner does not turn correctly. Vehicle_InitRocketCarAssembly sets its angle to 0.
     */
    assembly->base.update = CarLevel2Assembly_Update;
    assembly->base.render = CarLevel2Assembly_Render;
    assembly->base.destroy = NULL;
}

CarLevel2Assembly *Vehicle_CreateCarLevel2Assembly(VehicleAssemblyInit *init)
{
    CarLevel2Assembly *assembly = Circular_MemAllocFunc(sizeof(CarLevel2Assembly), 2, OBJECT_ALIGN);

    Vehicle_InitCarLevel2Assembly(init, assembly);
    return assembly;
}

STATIC void RocketCarAssembly_Render(VehicleAssembly *base, s32 arg)
{
    RocketCarAssembly *assembly = (RocketCarAssembly *)base;

    BasicVehicleAssembly_Render(base, arg);
    if (assembly->base.body->lod < 2) {
        if (assembly->first.model && (assembly->base.kind > 0 || !assembly->second.model)) {
            VM_vAddObjectToCurrentViewportObjectsList(&assembly->first, assembly->base.body->lod);
        }
        if (assembly->second.model) {
            VM_vAddObjectToCurrentViewportObjectsList(&assembly->second, assembly->base.body->lod);
        }
    }
}

STATIC void RocketCarAssembly_Update(Vehicle *vehicle, f32 dt, VehicleAssembly *base)
{
    RocketCarAssembly *assembly = (RocketCarAssembly *)base;
    Mat44 rotation;
    Vec4 offset;
    Vec4 offset2;
    f32 speed;
    f32 slide;

    BasicVehicleAssembly_Update(vehicle, dt, base);
    speed = vehicle->control.engine.speed / vehicle->control.engine.data->maxSpeed;
    if (!assembly->second.model) {
        if (assembly->first.model) {
            assembly->angle -= dt * (PI / 4.0f + 6.0f * PI * AbsFloat(speed));
            mat44flt_EulerAngles(&rotation, assembly->angle, 0.0f, 0.0f);
            CopyQuad(&rotation.row[3], &assembly->firstOffset);
            Mat_Load(&rotation);
            Mat_MulLoaded(&assembly->first.matrix, &vehicle->body->matrix);
        }
    } else if (assembly->first.model && assembly->base.kind > 0) {
        if (assembly->base.kind == 2) {
            assembly->angle += PI * dt * (7.63f + 24.63f * AbsFloat(speed));
            mat44flt_EulerAngles(&rotation, 0.0f, 0.0f, assembly->angle);
            CopyQuad(&rotation.row[3], &assembly->firstOffset);
            Mat_Load(&rotation);
            Mat_MulLoaded(&assembly->first.matrix, &vehicle->body->matrix);
        } else {
            slide = 2.0f * speed;
            if (slide > 1.0f) {
                slide = 1.0f;
            }
            offset.x = assembly->firstOffset.x;
            offset.y = assembly->firstOffset.y;
            offset.z = assembly->firstOffset.z - 0.125f * slide;
            offset.w = 1.0f;
            Mat_Load(&vehicle->body->matrix);
            Vec_TransformLoaded(&assembly->first.matrix.row[3], &offset);
            Mat_CopyRotation(&assembly->first.matrix, &vehicle->body->matrix);
        }
    }
    if (assembly->second.model) {
        offset2.x = assembly->secondOffset.x;
        offset2.y = assembly->secondOffset.y;
        offset2.z = assembly->secondOffset.z + 0.125f * speed;
        offset2.w = 1.0f;
        Mat_Load(&vehicle->body->matrix);
        Vec_TransformLoaded(&assembly->second.matrix.row[3], &offset2);
        Mat_CopyRotation(&assembly->second.matrix, &vehicle->body->matrix);
    }
}

STATIC void Vehicle_InitRocketCarAssembly(VehicleAssemblyInit *init, RocketCarAssembly *assembly)
{
    Vehicle_InitBasicVehicleAssembly(init, &assembly->base);
    Object_Init(&assembly->first, init->moverModels[0], ASSEMBLY_FLAGS(init));
    Object_Init(&assembly->second, init->moverModels[2], ASSEMBLY_FLAGS(init));
    /*
     * PROBABLE BUG (release and prototype): The code sets the light data for the first part, but not for the second
     * part. Thus the game draws the second part with the default light, and not with the light at the position of the
     * car.
     */
    assembly->first.lightEnv = init->lightEnv;
    assembly->models[0] = init->moverModels[0];
    assembly->models[1] = init->moverModels[1];
    assembly->angle = 0.0f;
    CopyQuad(&assembly->firstOffset, &init->moverOffsets[0]);
    CopyQuad(&assembly->secondOffset, &init->moverOffsets[1]);
    assembly->base.update = RocketCarAssembly_Update;
    assembly->base.render = RocketCarAssembly_Render;
    assembly->base.destroy = NULL;
}

RocketCarAssembly *Vehicle_CreateRocketCarAssembly(VehicleAssemblyInit *init)
{
    RocketCarAssembly *assembly = Circular_MemAllocFunc(sizeof(RocketCarAssembly), 2, OBJECT_ALIGN);

    Vehicle_InitRocketCarAssembly(init, assembly);
    return assembly;
}

STATIC void RoadCaptainExtraAssembly_Render(RoadCaptainExtraAssembly *assembly)
{
    if (assembly->body->lod < 2) {
        VM_vAddObjectToCurrentViewportObjectsList(&assembly->object, assembly->body->lod);
    }
}

STATIC void RoadCaptainExtraAssembly_Update(Vehicle *vehicle, f32 dt, RoadCaptainExtraAssembly *assembly)
{
    assembly->timer -= dt;
    if (assembly->timer < 0.0f) {
        assembly->timer = 0.125f;
        if (++assembly->frame > 3) {
            assembly->frame = 0;
        }
    }
    CopyQuad(&assembly->object.matrix.row[0], &vehicle->body->matrix.row[0]);
    switch (assembly->frame) {
    case 0:
        CopyQuad(&assembly->object.matrix.row[1], &vehicle->body->matrix.row[1]);
        CopyQuad(&assembly->object.matrix.row[2], &vehicle->body->matrix.row[2]);
        break;
    case 1:
        CopyQuad(&assembly->object.matrix.row[1], &vehicle->body->matrix.row[2]);
        assembly->object.matrix.row[2].x = -vehicle->body->matrix.row[1].x;
        assembly->object.matrix.row[2].y = -vehicle->body->matrix.row[1].y;
        assembly->object.matrix.row[2].z = -vehicle->body->matrix.row[1].z;
        assembly->object.matrix.row[2].w = -vehicle->body->matrix.row[1].w;
        break;
    case 2:
        assembly->object.matrix.row[1].x = -vehicle->body->matrix.row[1].x;
        assembly->object.matrix.row[1].y = -vehicle->body->matrix.row[1].y;
        assembly->object.matrix.row[1].z = -vehicle->body->matrix.row[1].z;
        assembly->object.matrix.row[1].w = -vehicle->body->matrix.row[1].w;
        assembly->object.matrix.row[2].x = -vehicle->body->matrix.row[2].x;
        assembly->object.matrix.row[2].y = -vehicle->body->matrix.row[2].y;
        assembly->object.matrix.row[2].z = -vehicle->body->matrix.row[2].z;
        assembly->object.matrix.row[2].w = -vehicle->body->matrix.row[2].w;
        break;
    case 3:
    default:
        assembly->object.matrix.row[1].x = -vehicle->body->matrix.row[2].x;
        assembly->object.matrix.row[1].y = -vehicle->body->matrix.row[2].y;
        assembly->object.matrix.row[1].z = -vehicle->body->matrix.row[2].z;
        assembly->object.matrix.row[1].w = -vehicle->body->matrix.row[2].w;
        CopyQuad(&assembly->object.matrix.row[2], &vehicle->body->matrix.row[1]);
        break;
    }
    Mat_Load(&vehicle->body->matrix);
    Vec_TransformLoaded(&assembly->object.matrix.row[3], &assembly->offset);
}

STATIC void Vehicle_InitRoadCaptainExtraAssembly(RoadCaptainExtraAssemblyInit *init, RoadCaptainExtraAssembly *assembly)
{
    assembly->body = init->body;
    Object_Init(&assembly->object, init->model, ASSEMBLY_FLAGS(init));
    assembly->object.lightEnv = NULL;
    CopyQuad(&assembly->offset, &init->offset);
    assembly->frame = 0;
    assembly->timer = 0.0f;
    assembly->update = (VehicleUpdateFunc)RoadCaptainExtraAssembly_Update;
    assembly->render = (VehicleRenderFunc)RoadCaptainExtraAssembly_Render;
    assembly->destroy = NULL;
}

RoadCaptainExtraAssembly *Vehicle_CreateRoadCaptainExtraAssembly(RoadCaptainExtraAssemblyInit *init)
{
    RoadCaptainExtraAssembly *assembly = Circular_MemAllocFunc(sizeof(RoadCaptainExtraAssembly), 2, OBJECT_ALIGN);

    Vehicle_InitRoadCaptainExtraAssembly(init, assembly);
    return assembly;
}

static inline s32 ParticleInfo_IsBad(s32 kind)
{
    return kind < 0 || kind >= gNumParticleTypes;
}

#ifdef VERSION_RELEASE
STATIC void VehicleEffects_Update(Vehicle *vehicle, f32 dt, s32 effects)
#else
STATIC void VehicleEffects_Update(Vehicle *vehicle, f32 dt)
#endif
{
    f32 slips[4];
    Vec4 velocity;
    Vec4 position;
    Vec4 part;
    Vec4 spray;
    Vec4 point;
    Vec4 spread;
    Vec4 spark;
    Vec4 nose;
    Vec4 left;
    Vec4 right;
    Vec4 leftVelocity;
    Vec4 rightVelocity;
    f32 throttle;
    f32 brightness;
    f32 bounce;
    f32 cosAngle;
    f32 sinAngle;
    f32 angle;
    f32 step;
    f32 radius;
    f32 side;
    f32 along;
    f32 height;
    f32 up;
    s32 stream;
    s32 i;
    s32 j;
    s32 index;
    u8 mask;
    s32 kind;
    TerrainEffect *effect;
    s32 carType;
    Vec4 *across;
    BoxPhysics *body;
    f32 scale;
    ParticleInfo *info;
    ParticleInfo *smoke;
    f32 *table;
#ifdef VERSION_RELEASE
    f32 altitude = vehicle->altitude;
#endif

#ifdef VERSION_RELEASE
    if (vehicle->powerups & VEHICLE_DRAWN && vehicle->invincible) {
        InvincibleSFX_Simulate(vehicle->invincible, dt);
    }
    if (effects && altitude > 0.3125f && vehicle->body->speed > 1.875f) {
#else
    if (vehicle->altitude > 0.3125f && vehicle->body->speed > 1.875f) {
#endif
        if (ALTITUDE > 0.9375f) {
            brightness = 0.5f;
            if (ALTITUDE > 1.875f && vehicle->car->type == ACTOR_PLAYER_CAR) {
                stream = Stream_GetRandomStreamIndex(2, 5);
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, vehicle->car, 1);
                }
            }
        } else {
            brightness = 0.5f * ((ALTITUDE - 0.3125f) / 0.625f);
        }
        vehicle->trails[0]->flags &= ~TRAIL_STOPPED;
        vehicle->trails[0]->alpha = brightness;
        vehicle->trails[1]->flags &= ~TRAIL_STOPPED;
        vehicle->trails[1]->alpha = brightness;
    } else {
        if (vehicle->trails[0]) {
            vehicle->trails[0]->flags |= TRAIL_STOPPED;
        }
        if (vehicle->trails[1]) {
            vehicle->trails[1]->flags |= TRAIL_STOPPED;
        }
    }
    for (i = 0; i < vehicle->numExhausts; i++) {
        throttle = vehicle->control.engine.speed / vehicle->control.engine.data->maxSpeed;
        if (vehicle->exhausts[i].effects[1]) {
            if (vehicle->control.engine.type == 1 || gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_REDNECK_ROCKET) {
                vehicle->exhausts[i].effects[1]->burst = 2;
                if (vehicle->powerups & VEHICLE_POWERUP_TURBO) {
                    if (vehicle->powerups & VEHICLE_TURBO_PUSH) {
                        vehicle->exhausts[i].effects[1]->speedMin =
                            0.5f * (1.5f * vehicle->exhaustInfo->speed + 0.75f * vehicle->exhaustInfo->speed * throttle);
                        vehicle->exhausts[i].effects[1]->speedMax =
                            1.5f * vehicle->exhaustInfo->speed + 0.75f * vehicle->exhaustInfo->speed * throttle;
                        vehicle->exhausts[i].effects[1]->radiusMin = 0.0f;
                        vehicle->exhausts[i].effects[1]->radiusMax =
                            vehicle->exhausts[i].effects[1]->speedMin * vehicle->exhausts[i].effects[1]->period;
                        vehicle->exhausts[i].effects[1]->info.color.w = 164.0f;
                    } else {
                        vehicle->exhausts[i].effects[1]->speedMin =
                            0.5f * (vehicle->exhaustInfo->speed + 0.5f * vehicle->exhaustInfo->speed * throttle);
                        vehicle->exhausts[i].effects[1]->speedMax =
                            vehicle->exhaustInfo->speed + 0.5f * vehicle->exhaustInfo->speed * throttle;
                        vehicle->exhausts[i].effects[1]->radiusMin = 0.0f;
                        vehicle->exhausts[i].effects[1]->radiusMax =
                            vehicle->exhausts[i].effects[1]->speedMin * vehicle->exhausts[i].effects[1]->period;
                        vehicle->exhausts[i].effects[1]->info.color.w = 128.0f;
                    }
                    vehicle->exhausts[i].effects[1]->info.size =
                        vehicle->exhaustInfo->size + 0.5f * vehicle->exhaustInfo->size * throttle;
                    vehicle->exhausts[i].effects[1]->timer = 0.0166f;
                    vehicle->exhausts[i].effects[1]->period = 0.0166f;
                } else {
                    vehicle->exhausts[i].effects[1]->speedMin =
                        0.5f * (vehicle->exhaustInfo->speed + 0.9f * vehicle->exhaustInfo->speed * throttle);
                    vehicle->exhausts[i].effects[1]->speedMax =
                        vehicle->exhaustInfo->speed + 0.9f * vehicle->exhaustInfo->speed * throttle;
                    vehicle->exhausts[i].effects[1]->radiusMin = 0.0f;
                    vehicle->exhausts[i].effects[1]->radiusMax =
                        vehicle->exhausts[i].effects[1]->speedMin * vehicle->exhausts[i].effects[1]->period;
                    vehicle->exhausts[i].effects[1]->info.size =
                        vehicle->exhaustInfo->size + 0.5f * vehicle->exhaustInfo->size * throttle;
                    vehicle->exhausts[i].effects[1]->info.color.w = 255.0f;
                }
            } else if (vehicle->powerups & VEHICLE_POWERUP_TURBO) {
                vehicle->exhausts[i].effects[1]->burst = 2;
                if (vehicle->powerups & VEHICLE_TURBO_PUSH) {
                    vehicle->exhausts[i].effects[1]->speedMin =
                        0.5f * (0.75f * vehicle->exhaustInfo->speed + 0.75f * vehicle->exhaustInfo->speed * throttle);
                    vehicle->exhausts[i].effects[1]->speedMax =
                        0.75f * vehicle->exhaustInfo->speed + 0.75f * vehicle->exhaustInfo->speed * throttle;
                    vehicle->exhausts[i].effects[1]->radiusMin = 0.0f;
                    vehicle->exhausts[i].effects[1]->radiusMax =
                        vehicle->exhausts[i].effects[1]->speedMin * vehicle->exhausts[i].effects[1]->period;
                    vehicle->exhausts[i].effects[1]->info.color.w = 164.0f;
                } else {
                    vehicle->exhausts[i].effects[1]->speedMin =
                        0.5f * (0.5f * vehicle->exhaustInfo->speed + 0.5f * vehicle->exhaustInfo->speed * throttle);
                    vehicle->exhausts[i].effects[1]->speedMax =
                        0.5f * vehicle->exhaustInfo->speed + 0.5f * vehicle->exhaustInfo->speed * throttle;
                    vehicle->exhausts[i].effects[1]->radiusMin = 0.0f;
                    vehicle->exhausts[i].effects[1]->radiusMax =
                        vehicle->exhausts[i].effects[1]->speedMin * vehicle->exhausts[i].effects[1]->period;
                    vehicle->exhausts[i].effects[1]->info.color.w = 128.0f;
                }
                vehicle->exhausts[i].effects[1]->info.size =
                    0.5f * vehicle->exhaustInfo->size + 0.5f * vehicle->exhaustInfo->size * throttle;
                vehicle->exhausts[i].effects[1]->timer = 0.0166f;
                vehicle->exhausts[i].effects[1]->period = 0.0166f;
            } else if (vehicle->body->speed < MPH(30.0f) && throttle - vehicle->exhausts[i].lastEngineSpeed > 0.0105f) {
                vehicle->exhausts[i].effects[1]->burst = 1;
                vehicle->exhausts[i].effects[1]->speedMin =
                    0.5f * (0.25f * vehicle->exhaustInfo->speed + 0.25f * vehicle->exhaustInfo->speed * throttle);
                vehicle->exhausts[i].effects[1]->speedMax =
                    0.25f * vehicle->exhaustInfo->speed + 0.25f * vehicle->exhaustInfo->speed * throttle;
                vehicle->exhausts[i].effects[1]->radiusMin = 0.0f;
                vehicle->exhausts[i].effects[1]->radiusMax =
                    vehicle->exhausts[i].effects[1]->speedMin * vehicle->exhausts[i].effects[1]->period;
                vehicle->exhausts[i].effects[1]->info.size =
                    0.8f * vehicle->exhaustInfo->size + 0.8f * vehicle->exhaustInfo->size * throttle;
                vehicle->exhausts[i].effects[1]->info.color.w = 96.0f;
                vehicle->exhausts[i].effects[1]->timer = 0.0166f;
                vehicle->exhausts[i].effects[1]->period = 0.0166f;
            } else {
                vehicle->exhausts[i].effects[1]->period = 0.0f;
            }
        }
        if (vehicle->exhausts[i].effects[0] && vehicle->body->speed < MPH(30.0f) && throttle - vehicle->exhausts[i].lastEngineSpeed > 0.0105f) {
            ParticleSystem_AddBurst(vehicle->exhausts[i].effects[0], -1, 0, 0, 1);
        }
        vehicle->exhausts[i].lastEngineSpeed = throttle;
    }
    for (i = 0; i < 4; i++) {
        mask = 1 << i;
        CopyQuadTo(&vehicle->suspension.worldWheels[i].row[3], &vehicle->suspension.effects[i]->matrix.row[3]);
        if (!(vehicle->suspension.wheelsOnGround & mask)) {
            continue;
        }
        vehicle->suspension.effectTimers[i] -= dt;
        if (!(vehicle->suspension.effectTimers[i] < 0.0f)) {
            continue;
        }
        effect = vehicle->suspension.surfaces[i] >= TERRAIN_EFFECTS ? NULL : &gTerrainData[vehicle->suspension.surfaces[i]];
        vehicle->suspension.effectTimers[i] = effect->particlePeriod;
#ifdef VERSION_RELEASE
        if (vehicle->powerups & VEHICLE_POWERUP_TIRES && mask & WHEELS_REAR) {
            smoke = 0x30 >= gNumParticleTypes ? NULL : &gParticleInfo[0x30];
            smoke->size = 2.0f * (&vehicle->suspension.wheelRadius.x)[i];
            ParticleSystem_AddParticle(vehicle->suspension.effects[i], 0x30,
                                       &vehicle->suspension.worldWheels[i].row[3], &vehicle->suspension.wheelVelocities[i]);
        }
        if (!effects || !effect || effect->particleKind < 0) {
#else
        if (!effect || effect->particleKind < 0) {
#endif
            continue;
        }
        bounce = ParticleInfo_IsBad(effect->particleKind) ? 0.0f : gParticleInfo[effect->particleKind].bounce;
        if (bounce == 0.0f) {
            if (mask & WHEELS_REAR) {
                info = ParticleInfo_IsBad(effect->particleKind) ? NULL : &gParticleInfo[effect->particleKind];
#ifndef VERSION_RELEASE
                if (vehicle->powerups & VEHICLE_POWERUP_TIRES) {
                    smoke = 0x30 >= gNumParticleTypes ? NULL : &gParticleInfo[0x30];
                    smoke->size = 2.0f * (&vehicle->suspension.wheelRadius.x)[i];
                    ParticleSystem_AddParticle(vehicle->suspension.effects[i], 0x30,
                                               &vehicle->suspension.worldWheels[i].row[3], &vehicle->suspension.wheelVelocities[i]);
                }
#endif
                if (effect->particleKind == 0x23) {
                    if (!((&vehicle->suspension.slip.x)[i] > 0.0f) || vehicle->powerups & VEHICLE_SHIFTING_UP) {
                        goto pick;
                    }
                    info->color.w = 64.0f * (&vehicle->suspension.slip.x)[i];
                    if (info->color.w > 64.0f) {
                        info->color.w = 64.0f;
                    }
                    Vec_AddScaled(&spray, &vehicle->suspension.contacts[i].forward, &vehicle->suspension.wheelVelocities[i],
                                  0.25f * (-(&vehicle->suspension.wheelRadius.x)[i] * (&vehicle->suspension.wheelSpin.x)[i]) * Misc_Rand2Float());
                } else if (effect->particleKind == 0x2A || effect->particleKind == 0x2B) {
                    if (!(vehicle->body->speed > 0.3125f)) {
                        goto pick;
                    }
                    CopyQuad(&spray, &vehicle->suspension.wheelVelocities[i]);
                } else {
                    CopyQuad(&spray, &vehicle->suspension.wheelVelocities[i]);
                }
                info->size = 2.0f * (&vehicle->suspension.wheelRadius.x)[i];
                Vec_AddScaled(&point, &vehicle->suspension.contacts[i].side, &vehicle->suspension.worldWheels[i].row[3],
                              (&vehicle->suspension.wheelHalfWidth.x)[i] * (1.0f - 2.0f * Misc_Rand2Float()));
                ParticleSystem_AddParticle(vehicle->suspension.effects[i], effect->particleKind, &point, &spray);
            }
pick:
            if (vehicle->suspension.surfaces[i] == 4) {
                bounce = 0.15f;
                kind = 0x1C;
            } else {
                kind = -1;
            }
        } else {
            kind = effect->particleKind;
        }
        if (kind < 0) {
            continue;
        }
        if (!(vehicle->powerups & VEHICLE_PLAYER) && !(gFEData.demo && gCarSetup.cars[vehicle->car->selection].flags & CAR_RIVAL)) {
            continue;
        }
        if (mask & WHEELS_REAR && kind != 0x34 && kind != 0x39) {
            slips[i] = (&vehicle->suspension.wheelRadius.x)[i] * (&vehicle->suspension.wheelSpin.x)[i];
            if (slips[i] > 0.625f) {
                radius = (&vehicle->suspension.wheelRadius.x)[i];
                slips[i] *= 0.5f;
                angle = 0.04f * PI + (PI / 16.0f - 0.04f * PI) * bounce;
                step = 0.05f * PI + (PI / 12.0f - 0.05f * PI) * bounce;
                if (slips[i] < 3.75f) {
                    angle = PI / 32.0f + (angle - PI / 32.0f) * (slips[i] - 0.625f) / 3.125f;
                } else {
                    slips[i] = 3.75f;
                }
                for (j = 0; j < 3; j++) {
                    angle += step * Misc_Rand2Float();
                    table = MA_fpSinTable_g;
                    index = FloatToInt(ANGLE_UNITS * angle);
                    sinAngle = table[index & 0x3FFF];
                    cosAngle = table[(index + 0x1000) & 0x3FFF];
                    scale = -radius * cosAngle;
                    Vec_Scale(&position, &vehicle->body->matrix.row[1], scale);
                    scale = -radius * sinAngle;
                    Vec_Scale(&part, &vehicle->body->matrix.row[2], scale);
                    Vec_Add(&position, &position, &part);
                    scale = -(&vehicle->suspension.wheelHalfWidth.x)[i] + (&vehicle->suspension.wheelHalfWidth.x)[i] * (2.0f * Misc_Rand2Float());
                    Vec_Scale(&part, &vehicle->body->matrix.row[0], scale);
                    Vec_Add(&position, &position, &part);
                    scale = sinAngle * slips[i];
                    Vec_Scale(&velocity, &vehicle->body->matrix.row[1], scale);
                    scale = cosAngle * -slips[i];
                    Vec_Scale(&part, &vehicle->body->matrix.row[2], scale);
                    Vec_Add(&velocity, &velocity, &part);
                    Vec_Add(&velocity, &velocity, &vehicle->suspension.wheelVelocities[i]);
                    Vec_Add(&position, &position, &vehicle->suspension.worldWheels[i].row[3]);
                    ParticleSystem_AddParticle(vehicle->suspension.effects[i], kind, &position, &velocity);
                }
            }
        }
        side = 1.25f * vehicle->suspension.localVelocities[i].x;
        if (effect->particleKind == 0x34 || effect->particleKind == 0x39) {
            along = 0.1f * AbsFloat(vehicle->suspension.localVelocities[i].z);
            if (along > 0.625f) {
                along = 0.625f;
            }
            height = 5.0f - 3.0f * ((&vehicle->suspension.travel.x)[i] / (&vehicle->suspension.maxTravel.x)[i]);
            if (mask & WHEELS_LEFT) {
                if (side > 0.625f) {
                    side += along;
                } else if (vehicle->suspension.localVelocities[i].x > -0.3125f) {
                    side = along;
                } else {
                    side = 0.0f;
                }
                if (!(side > 0.15625f)) {
                    continue;
                }
                up = side * height;
            } else if (mask & WHEELS_RIGHT) {
                if (side < -0.625f) {
                    side -= along;
                } else if (vehicle->suspension.localVelocities[i].x < 0.3125f) {
                    side = -along;
                } else {
                    side = 0.0f;
                }
                if (!(side < -0.15625f)) {
                    continue;
                }
                up = -side * height;
            } else {
                continue;
            }
            Vec_Scale(&velocity, &vehicle->suspension.contacts[i].side, side);
            if (up > 1.25f) {
                up = 1.25f;
            }
            Vec_AddScaled(&velocity, &vehicle->suspension.contacts[i].normal, &velocity, up);
            Vec_AddScaled(&velocity, &vehicle->suspension.contacts[i].forward, &velocity,
                          0.9f * vehicle->suspension.localVelocities[i].z);
            for (j = 0; j < 3; j++) {
                Vec_AddScaled(&spread, &vehicle->suspension.contacts[i].forward, &velocity,
                              0.3125f - 0.625f * Misc_Rand2Float());
                Vec_Scale(&part, &vehicle->suspension.contacts[i].forward,
                          (&vehicle->suspension.wheelRadius.x)[i] * (1.0f - 2.0f * Misc_Rand2Float()));
                Vec_Add(&position, &part, &vehicle->suspension.contacts[i].position);
                ParticleSystem_AddParticle(vehicle->suspension.effects[i], kind, &position, &spread);
            }
        } else {
            if (mask & WHEELS_LEFT && side > 0.625f) {
                up = 0.5f * side;
            } else if (mask & WHEELS_RIGHT && side < -0.625f) {
                up = 0.5f * -side;
            } else {
                continue;
            }
            across = &vehicle->suspension.contacts[i].side;
            Vec_Scale(&velocity, across, 0.75f * side);
            if (up > 0.625f) {
                up = 0.625f;
            }
            Vec_AddScaled(&velocity, &vehicle->suspension.contacts[i].normal, &velocity, up);
            Vec_AddScaled(&velocity, &vehicle->suspension.contacts[i].forward, &velocity,
                          vehicle->suspension.localVelocities[i].z);
            for (j = 0; j < 3; j++) {
                Vec_AddScaled(&spread, &vehicle->suspension.contacts[i].forward, &velocity,
                              0.625f - 1.25f * Misc_Rand2Float());
                Vec_Scale(&part, &vehicle->suspension.contacts[i].forward,
                          (&vehicle->suspension.wheelRadius.x)[i] * (0.75f - 1.5f * Misc_Rand2Float()));
                Vec_Add(&position, &part, &vehicle->suspension.contacts[i].position);
                ParticleSystem_AddParticle(vehicle->suspension.effects[i], kind, &position, &spread);
            }
        }
    }
    if (EFFECTS_ON && vehicle->fenceTimer != 0.0f && vehicle->collision->fenceFlags & 2 && vehicle->body->speed >= 1.25f && vehicle->scrapeEffect) {
        Vec_SubTo(&spark, &vehicle->collision->fencePoint, &vehicle->body->matrix.row[3]);
        Vec_Scale(&spark, &spark, 0.9f);
        Vec_Add(&spark, &vehicle->body->matrix.row[3], &spark);
        if (vehicle->body->matrix.row[1].y > 0.8f) {
            spark.y = vehicle->body->matrix.row[3].y;
        }
        ParticleSystem_AddBurst(vehicle->scrapeEffect, 0x25, &spark, 0, 5);
    }
#ifdef VERSION_RELEASE
    if (effects && vehicle->body->localVelocity.z > MPH(170.0f) && Misc_Rand2() & 1) {
#else
    if (vehicle->body->localVelocity.z > MPH(170.0f) && Misc_Rand2() & 1) {
#endif
        carType = gCarSetup.cars[vehicle->car->selection].carType;
        Vec_AddScaledTo(&nose, &vehicle->body->matrix.row[3], &vehicle->body->matrix.row[2],
                        0.97f * vehicle->collision->minZ);
        if (carType == CAR_TYPE_THOR) {
            Vec_AddScaled(&nose, &vehicle->body->matrix.row[1], &nose, 0.25f * vehicle->collision->maxY);
        } else {
            Vec_AddScaled(&nose, &vehicle->body->matrix.row[1], &nose, 0.5f * vehicle->collision->maxY);
        }
        Vec_AddScaled(&left, &vehicle->body->matrix.row[0], &nose, 0.6f * vehicle->collision->minX);
        left.w = 1.0f;
        Vec_AddScaled(&right, &vehicle->body->matrix.row[0], &nose, 0.6f * vehicle->collision->maxX);
        right.w = 1.0f;
        body = vehicle->body;
        Vec_AddScaledTo(&leftVelocity, &body->velocity, &body->matrix.row[0], 1.5625f);
        body = vehicle->body;
        Vec_AddScaledTo(&rightVelocity, &body->velocity, &body->matrix.row[0], -1.5625f);
        ParticleSystem_AddParticle(vehicle->suspension.effects[3], 0x38, &left, &leftVelocity);
        ParticleSystem_AddParticle(vehicle->suspension.effects[2], 0x38, &right, &rightVelocity);
    }
}

#ifdef VERSION_RELEASE
STATIC void SideTumbleCar(Vehicle *vehicle, Vehicle *other, s32 side, s32 kind, f32 speed, s32 glow)
{
    Vec4 v;
    SFXGlowInit init;
    f32 scale;
    f32 amount;
    f32 x;

    if (vehicle->car->team != other->car->team && !(vehicle->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
        if (speed > 7.5f) {
            scale = 1.0f;
        } else {
            scale = speed / 7.5f;
        }
        if (kind & 0xC) {
            x = 0.75f * scale;
            if (x > 0.75f) {
                x = 0.75f;
            }
            amount = scale;
            vehicle->body->velocity.y += x;
        } else {
            amount = 0.5f * scale;
        }
        x = 0.5f * scale;
        if (x > 0.45f) {
            x = 0.45f;
        }
        Vec_Scale(&v, &other->body->velocity, x);
        Vec_Add(&vehicle->body->velocity, &vehicle->body->velocity, &v);
        x = 8.0f * PI * amount;
        if (x > 22.0f) {
            x = 22.0f;
        }
        if (side & 1) {
            Vec_Scale(&v, &vehicle->body->matrix.row[2], x);
        } else {
            Vec_Scale(&v, &vehicle->body->matrix.row[2], -x);
        }
        Vec_Add(&vehicle->body->spin, &vehicle->body->spin, &v);
        vehicle->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
        if (glow) {
            CopyQuad(&init.position, &vehicle->body->matrix.row[3]);
            init.flags = 2;
            init.radius = 0.5f * vehicle->car->radius;
            init.endRadius = 2.0f * vehicle->car->radius;
            init.innerOffset = -0.03125f;
            init.red = 0.5f;
            init.green = 0.5f;
            init.blue = 0.7f;
            init.alpha = 0.4f * scale;
            init.duration = 0.3f;
            init.matrix = &vehicle->body->matrix;
            SFXGlow_Add(&init);
        }
    }
}
#else
STATIC void SideTumbleCar(Vehicle *vehicle, Vehicle *other, s32 side, f32 speed)
{
    Vec4 v;
    ShockwaveInit wave;
    f32 scale;

    if (!(vehicle->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
        if (speed > 7.5f) {
            scale = 1.0f;
        } else {
            scale = speed / 7.5f;
        }
        vehicle->body->velocity.y += 0.75f * scale;
        Vec_Scale(&v, &other->body->velocity, 0.5f * scale);
        Vec_Add(&vehicle->body->velocity, &vehicle->body->velocity, &v);
        if (side & 1) {
            Vec_ScaleBy(&v, 8.0f * PI * scale, &vehicle->body->matrix.row[2]);
        } else {
            Vec_ScaleBy(&v, -(8.0f * PI * scale), &vehicle->body->matrix.row[2]);
        }
        Vec_Add(&vehicle->body->spin, &vehicle->body->spin, &v);
        vehicle->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
        if (CPU_LOAD < 85) {
            wave.flags = SHOCKWAVE_FLAG_0 | SHOCKWAVE_ON_GROUND;
            wave.vehicle = NULL;
            wave.number = 0;
            CopyQuad(&wave.position, &vehicle->body->matrix.row[3]);
            wave.force = 0.0f;
            wave.unk_24 = -1;
            wave.width = 0.1875f;
            wave.radius = 0.1875f;
            wave.speed = 12.5f;
            wave.height = 0.125f * (1.0f + scale);
            wave.heightSpeed = -0.625f * (1.0f + scale);
            wave.maxRadius = 2.5f;
            wave.red = 0.5f;
            wave.green = 0.5f;
            wave.blue = 0.5f * (1.0f - scale);
            wave.alpha = 0.5f * scale;
            Shockwave_Add(&wave);
        }
    }
}
#endif

#ifdef VERSION_RELEASE
STATIC void ForwardTumbleCar(Vehicle *vehicle, Vehicle *other, s32 side, s32 kind, f32 speed, s32 glow)
{
    Vec4 v;
    SFXGlowInit init;
    f32 scale;
    f32 amount;
    f32 x;

    if (vehicle->car->team != other->car->team && !(vehicle->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
        if (speed > 7.5f) {
            scale = 1.0f;
        } else {
            scale = speed / 7.5f;
        }
        if (kind & 0xC) {
            x = 1.125f * scale;
            if (x > 0.75f) {
                x = 0.75f;
            }
            amount = scale;
            vehicle->body->velocity.y += x;
        } else {
            amount = 0.5f * scale;
        }
        x = 0.5f * scale;
        if (x > 0.45f) {
            x = 0.45f;
        }
        Vec_Scale(&v, &other->body->velocity, x);
        Vec_Add(&vehicle->body->velocity, &vehicle->body->velocity, &v);
        x = 8.0f * PI * amount;
        if (x > 22.0f) {
            x = 22.0f;
        }
        if (side & 4) {
            Vec_Scale(&v, &vehicle->body->matrix.row[0], -x);
        } else {
            Vec_Scale(&v, &vehicle->body->matrix.row[0], x);
        }
        Vec_Add(&vehicle->body->spin, &vehicle->body->spin, &v);
        vehicle->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
        if (glow) {
            CopyQuad(&init.position, &vehicle->body->matrix.row[3]);
            init.flags = 2;
            init.radius = 0.5f * vehicle->car->radius;
            init.endRadius = 2.0f * vehicle->car->radius;
            init.innerOffset = -0.03125f;
            init.red = 0.5f;
            init.green = 0.5f;
            init.blue = 0.7f;
            init.alpha = 0.4f * scale;
            init.duration = 0.3f;
            init.matrix = &vehicle->body->matrix;
            SFXGlow_Add(&init);
        }
    }
}
#else
STATIC void ForwardTumbleCar(Vehicle *vehicle, Vehicle *other, s32 side, f32 speed)
{
    Vec4 v;
    ShockwaveInit wave;
    f32 scale;

    if (!(vehicle->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
        if (speed > 7.5f) {
            scale = 1.0f;
        } else {
            scale = speed / 7.5f;
        }
        vehicle->body->velocity.y += 1.125f * scale;
        Vec_Scale(&v, &other->body->velocity, 0.5f * scale);
        Vec_Add(&vehicle->body->velocity, &vehicle->body->velocity, &v);
        if (side & 4) {
            Vec_ScaleBy(&v, -(8.0f * PI * scale), &vehicle->body->matrix.row[0]);
        } else {
            Vec_ScaleBy(&v, 8.0f * PI * scale, &vehicle->body->matrix.row[0]);
        }
        Vec_Add(&vehicle->body->spin, &vehicle->body->spin, &v);
        vehicle->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
        if (CPU_LOAD < 85) {
            wave.flags = SHOCKWAVE_FLAG_0 | SHOCKWAVE_ON_GROUND;
            wave.vehicle = NULL;
            wave.number = 0;
            CopyQuad(&wave.position, &vehicle->body->matrix.row[3]);
            wave.force = 0.0f;
            wave.unk_24 = -1;
            wave.width = 0.1875f;
            wave.radius = 0.1875f;
            wave.speed = 12.5f;
            wave.height = 0.125f * (1.0f + scale);
            wave.heightSpeed = -0.625f * (1.0f + scale);
            wave.maxRadius = 2.5f;
            wave.red = 0.5f;
            wave.green = 0.5f;
            wave.blue = 0.5f * (1.0f - scale);
            wave.alpha = 0.5f * scale;
            Shockwave_Add(&wave);
        }
    }
}
#endif

#ifdef VERSION_RELEASE
STATIC void SpinCar(Vehicle *vehicle, Vehicle *other, s32 side, f32 speed)
{
    Vec4 v;
    BoxPhysics *body;
    f32 amount = vehicle->collision->localPoint.x / vehicle->collision->maxX;

    if (vehicle->car->team != other->car->team && !(vehicle->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_TIRES | VEHICLE_POWERUP_INVINCIBLE))) {
        if (amount >= 0.0f && amount < 0.25f) {
            amount = 0.25f;
        } else if (amount < 0.0f && amount > -0.25f) {
            amount = -0.25f;
        }
        amount *= speed;
        if (side & 4) {
            body = vehicle->body;
            Vec_Scale(&v, &body->matrix.row[1], PI / 16.0f * amount);
        } else {
            body = vehicle->body;
            Vec_Scale(&v, &body->matrix.row[1], -PI / 16.0f * amount);
        }
        Vec_Add(&vehicle->body->spin, &vehicle->body->spin, &v);
        vehicle->recovery = -2.0f;
        vehicle->powerups |= VEHICLE_POWERUP_SPIN;
        vehicle->flags |= OBJECT_LOOSE;
    }
}
#else
STATIC void SpinCar(Vehicle *vehicle, Vehicle *other, s32 side, f32 speed)
{
    Vec4 v;
    BoxPhysics *body;
    f32 amount = vehicle->collision->localPoint.x / vehicle->collision->maxX;

    if (!(vehicle->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
        if (amount >= 0.0f && amount < 0.25f) {
            amount = 0.25f;
        } else if (amount < 0.0f && amount > -0.25f) {
            amount = -0.25f;
        }
        amount *= speed;
        if (side & 4) {
            body = vehicle->body;
            Vec_Scale(&v, &body->matrix.row[1], PI / 16.0f * amount);
        } else {
            body = vehicle->body;
            Vec_Scale(&v, &body->matrix.row[1], -PI / 16.0f * amount);
        }
        Vec_Add(&vehicle->body->spin, &vehicle->body->spin, &v);
        vehicle->recovery = -2.0f;
        vehicle->powerups |= VEHICLE_POWERUP_SPIN;
        vehicle->flags |= OBJECT_LOOSE;
    }
}
#endif

#pragma fast_fptosi on
#ifdef VERSION_RELEASE
STATIC void Vehicle_ManageObjectCollisions(Vehicle *vehicle, f32 dt, s32 effects)
{
    Vec4 force;
    Vec4 arm;
    Vec4 slowPoint;
    Vec4 fastPoint;
    Vec4 push;
    Vec4 lift;
    Vehicle *fast;
    f32 dot;
    Vehicle *slow;
    s32 slowSide;
    f32 hit;
    s32 fastSide;
    f32 speed;
    f32 ratio;
    f32 along;
    s32 sound;
    Vehicle *other;
    s32 sides;
    s32 stream;
    void UAudio_CollisionSound(s32 sound, Vec4 * position, f32 speed);

    if (vehicle->collision->flags & COLLISION_OBJECT) {
        if (vehicle->suspension.wheelsOnGround) {
            other = vehicle->other;
            if (other->flags & OBJECT_VEHICLE && other->other == vehicle &&
                !(other->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_TIRES | VEHICLE_POWERUP_INVINCIBLE))) {
                if (AbsFloat(Vec_Dot(&other->collision->normal, &other->body->matrix.row[0])) > 0.9f) {
                    dot = Vec_Dot(&other->collision->normal, &vehicle->suspension.contacts[0].forward);
                    if (dot < 0.0f) {
                        if (dot < -0.5f) {
                            dot = -0.5f;
                        }
                        Vec_Scale(&force, &vehicle->other->collision->normal, 15.0f * (vehicle->body->weight * dot));
                        Vec_SubTo(&arm, &vehicle->other->collision->point, &vehicle->other->body->center);
                        Physics_AddTorquingForceOneAxis(1.0f, vehicle->other->body, &force, &arm, 1);
                        other->powerups |= VEHICLE_POWERUP_PUSHED;
                    }
                }
            }
        }
        if (vehicle->other && !(vehicle->powerups & (VEHICLE_POWERUP_SPIN | VEHICLE_POWERUP_INVINCIBLE)) &&
            vehicle->other->flags & OBJECT_SPINS_CARS &&
            (!((Tumbler *)vehicle->other)->owner || vehicle->car->team != ((Tumbler *)vehicle->other)->owner->team) &&
            !(vehicle->flags & OBJECT_TIPPED)) {
            vehicle->body->velocity.y += 2.1875f;
            vehicle->body->spin.z += 1.5f * PI;
            vehicle->body->spin.x += 1.75f * PI;
            vehicle->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
            UAudio_AddSampleSound(0x123, &vehicle->body->matrix.row[3], 1.0f, 1.0f);
            vehicle->other->flags &= ~OBJECT_SPINS_CARS;
            if (vehicle->car->type == ACTOR_PLAYER_CAR) {
                stream = Stream_GetRandomStreamIndex(40, 5);
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, vehicle->car, 1);
                }
            }
        }
        if (effects) {
            ParticleSystem_AddBurst(vehicle->scrapeEffect, 0x25, &vehicle->collision->point, 0, 5);
            ParticleSystem_AddParticle(vehicle->hitEffect, 0x32, &vehicle->collision->localPoint, 0);
        }
        vehicle->recovery = 0.0f;
        if (vehicle->objectTimer == 0.0f) {
            hit = vehicle->collision->speed;
            if (hit >= 0.125f) {
                Vehicle_Rumble(vehicle, 4.0f * hit);
            }
            other = vehicle->other;
            if (other->flags & OBJECT_VEHICLE && !(other->flags & OBJECT_RAMMED)) {
                if (vehicle->powerups & VEHICLE_POWERUP_3 && !(other->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE)) &&
                    other->car->team != vehicle->car->team) {
                    other->body->velocity.y += 2.1875f;
                    other->body->spin.z += 1.9f * PI;
                    other->body->spin.x += 1.5f * PI;
                    other->flags |= OBJECT_TIPPED | OBJECT_LOOSE | OBJECT_RAMMED;
                    UAudio_AddSampleSound(0x123, &other->body->matrix.row[3], 1.0f, 1.0f);
                    if (other->car->type == ACTOR_PLAYER_CAR) {
                        stream = Stream_GetRandomStreamIndex(33, 5);
                        if (stream >= 0) {
                            Stream_RequestPlayBack(stream, other->car, 1);
                        }
                    }
                }
                if (!(vehicle->other->flags & OBJECT_LOOSE)) {
                    vehicle->recovery = 0.0f;
                    if (vehicle->body->speed > vehicle->other->body->speed) {
                        slow = vehicle->other;
                        fast = vehicle;
                    } else {
                        slow = vehicle;
                        fast = vehicle->other;
                    }
                    if (slow->car->type == ACTOR_PLAYER_CAR) {
                        stream = Stream_GetRandomStreamIndex(3, 5);
                        if (stream >= 0) {
                            Stream_RequestPlayBack(stream, slow->car, 1);
                        }
                    } else if (fast->car->type == ACTOR_PLAYER_CAR) {
                        stream = Stream_GetRandomStreamIndex(3, 5);
                        if (stream >= 0) {
                            Stream_RequestPlayBack(stream, fast->car, 1);
                        }
                    }
                    speed = slow->collision->speed <= fast->collision->speed ? fast->collision->speed
                                                                             : slow->collision->speed;
                    if (effects) {
                        if (speed > 0.25f) {
                            ParticleSystem_AddParticle(slow->hitEffect, 0x2D, &slow->collision->localPoint, 0);
                        } else if (speed > 0.125f) {
                            ParticleSystem_AddParticle(slow->hitEffect, 0x2D, &slow->collision->localPoint, 0);
                        }
                    }
                    Vec_Normalize(&slowPoint, &slow->collision->localPoint);
                    Vec_Normalize(&fastPoint, &fast->collision->localPoint);
                    if (slow->collision->localPoint.x > 0.95f * slow->collision->maxX) {
                        slowSide = 1;
                    } else if (slow->collision->localPoint.x < 0.95f * slow->collision->minX) {
                        slowSide = 2;
                    } else {
                        slowSide = 0;
                    }
                    if (slow->collision->localPoint.z > slow->collision->maxZ * 0.95f) {
                        slowSide |= 4;
                    } else if (slow->collision->localPoint.z < 0.95f * slow->collision->minZ) {
                        slowSide |= 8;
                    }
                    if (fast->collision->localPoint.x > 0.95f * fast->collision->maxX) {
                        fastSide = 1;
                        sound = 13;
                    } else if (fast->collision->localPoint.x < 0.95f * fast->collision->minX) {
                        fastSide = 2;
                        sound = 13;
                    } else {
                        fastSide = 0;
                        sound = 0;
                    }
                    if (fast->collision->localPoint.z > 0.95f * fast->collision->maxZ) {
                        fastSide |= 4;
                        sound = 15;
                    } else if (fast->collision->localPoint.z < 0.95f * fast->collision->minZ) {
                        fastSide |= 8;
                        sound = 15;
                    }
                    sides = slowSide | fastSide;
                    if (sound & 0xFFFF) {
                        UAudio_CollisionSound(sound, &slow->body->matrix.row[3], slow->collision->speed);
                    }
                    if (speed > 1.0f) {
                        if (sides == 0xC) {
                            if (speed > 6.0f) {
                                ForwardTumbleCar(slow, fast, slowSide, fastSide, speed, effects);
                            } else if (speed > 4.0f) {
                                SpinCar(slow, fast, slowSide, 2.0f);
                            } else {
                                SpinCar(slow, fast, slowSide, 1.0f);
                            }
                        } else if (speed > 4.0f) {
                            if (sides & 0xC && sides & 3) {
                                if (slowSide & 3 && fast->body->speed > 3.0f) {
                                    SideTumbleCar(slow, fast, slowSide, fastSide, speed, effects);
                                }
                            } else if (sides == 4) {
                                if (speed > 6.0f) {
                                    if (fast->body->speed > 6.0f) {
                                        ForwardTumbleCar(slow, fast, slowSide, fastSide, speed, effects);
                                    }
                                    if (slow->body->speed > 6.0f) {
                                        ForwardTumbleCar(fast, slow, fastSide, slowSide, speed, effects);
                                    }
                                } else {
                                    if (fast->body->speed > 4.0f) {
                                        SpinCar(slow, fast, slowSide, 1.0f);
                                    }
                                    if (slow->body->speed > 4.0f) {
                                        SpinCar(fast, slow, fastSide, 1.0f);
                                    }
                                }
                            }
                        }
                        /*
                         * PROBABLE BUG (release and prototype): This test is inside the test for a speed of more than
                         * 1.0. Thus the limit of 0.1875 has no effect, and the code below for a speed of 1.0 or less
                         * never runs. A slow hit on the side gives the slower car no extra push.
                         */
                        if (speed > 0.1875f && !(slow->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
                            ratio = fast->body->mass * fast->body->hitMassScale /
                                    (slow->body->mass * slow->body->hitMassScale);
                            if (ratio > 2.0f) {
                                ratio = 2.0f;
                            } else if (ratio < 0.5f) {
                                ratio = 0.5f;
                            }
                            if (speed > 1.0f) {
                                along = 3.6027599f;
                                speed = 31.25f;
                            } else {
                                along = 3.6027599f * speed;
                                speed = 31.25f * speed;
                            }
                            if (slowSide & 3) {
                                along *= slow->body->inertia.z;
                                speed *= ratio * slow->body->mass;
                                if (slowSide & 1) {
                                    Vec_Scale(&push, &slow->body->matrix.row[2], along);
                                    Vec_Scale(&lift, &slow->body->matrix.row[0], -speed);
                                } else {
                                    Vec_Scale(&push, &slow->body->matrix.row[2], -along);
                                    Vec_Scale(&lift, &slow->body->matrix.row[0], speed);
                                }
                                Vec_Add(&slow->body->torque, &push, &slow->body->torque);
                                Physics_AddForce(slow->body, &lift);
                            }
                        }
                    }
                }
            }
        }
        vehicle->objectTimer = 0.25f;
    } else if (vehicle->objectTimer != 0.0f) {
        vehicle->objectTimer -= dt;
        if (vehicle->objectTimer < 0.0f) {
            vehicle->objectTimer = 0.0f;
        }
    }
    if (vehicle->recovery < 1.0f) {
        vehicle->recovery += 2.0f * dt;
        if (vehicle->recovery > 1.0f) {
            vehicle->powerups &= ~VEHICLE_POWERUP_SPIN;
            vehicle->recovery = 1.0f;
        } else if (vehicle->recovery > 0.2f) {
            vehicle->powerups &= ~VEHICLE_POWERUP_PUSHED;
        }
    }
}
#else
STATIC void Vehicle_ManageObjectCollisions(Vehicle *vehicle, f32 dt)
{
    Vec4 slowPoint;
    Vec4 fastPoint;
    Vec4 push;
    Vec4 lift;
    Vec4 force;
    Vec4 arm;
    Vehicle *fast;
    f32 dot;
    Vehicle *slow;
    s32 slowSide;
    f32 hit;
    s32 fastSide;
    f32 speed;
    f32 ratio;
    f32 along;
    s32 sound;
    Vehicle *other;
    s32 sides;
    s32 stream;

    if (vehicle->collision->flags & COLLISION_OBJECT) {
        if (vehicle->other && !(vehicle->powerups & (VEHICLE_POWERUP_SPIN | VEHICLE_POWERUP_INVINCIBLE)) && vehicle->other->flags & OBJECT_SPINS_CARS &&
            vehicle->suspension.wheelsOnGround) {
            vehicle->body->spin.y = Misc_RandFunc() & 1 ? PI : -PI;
            vehicle->recovery = -1.0f;
            vehicle->powerups |= VEHICLE_POWERUP_SPIN;
            vehicle->flags |= OBJECT_LOOSE;
        }
        if (CPU_LOAD < 85) {
            ParticleSystem_AddBurst(vehicle->scrapeEffect, 0x25, &vehicle->collision->point, 0, 5);
            ParticleSystem_AddParticle(vehicle->hitEffect, 0x32, &vehicle->collision->localPoint, 0);
        }
        vehicle->recovery = 0.0f;
        if (vehicle->objectTimer == 0.0f) {
            hit = vehicle->collision->speed;
            if (hit >= 0.125f) {
                Vehicle_Rumble(vehicle, 4.0f * hit);
            }
            other = vehicle->other;
            if (other->flags & OBJECT_VEHICLE && !(other->flags & OBJECT_TIPPED)) {
                if (vehicle->powerups & VEHICLE_POWERUP_3 && !(other->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
                    other->body->velocity.y += 2.1875f;
                    other->body->spin.z += PI;
                    other->body->spin.x += PI;
                    other->flags |= OBJECT_TIPPED | OBJECT_LOOSE;
                    UAudio_AddSampleSound(0x123, &other->body->matrix.row[3], 1.0f, 1.0f);
                }
                if (!(vehicle->other->flags & OBJECT_LOOSE)) {
                    vehicle->recovery = 0.0f;
                    if (vehicle->body->speed > vehicle->other->body->speed) {
                        slow = vehicle->other;
                        fast = vehicle;
                    } else {
                        slow = vehicle;
                        fast = vehicle->other;
                    }
                    if (slow->car->type == ACTOR_PLAYER_CAR) {
                        stream = Stream_GetRandomStreamIndex(3, 5);
                        if (stream >= 0) {
                            Stream_RequestPlayBack(stream, slow->car, 1);
                        }
                    } else if (fast->car->type == ACTOR_PLAYER_CAR) {
                        stream = Stream_GetRandomStreamIndex(3, 5);
                        if (stream >= 0) {
                            Stream_RequestPlayBack(stream, fast->car, 1);
                        }
                    }
                    speed = slow->collision->speed <= fast->collision->speed ? fast->collision->speed
                                                                             : slow->collision->speed;
                    if (speed > 0.25f) {
                        ParticleSystem_AddParticle(slow->hitEffect, 0x2D, &slow->collision->localPoint, 0);
                    } else if (speed > 0.125f) {
                        ParticleSystem_AddParticle(slow->hitEffect, 0x2D, &slow->collision->localPoint, 0);
                    }
                    Vec_Normalize(&slowPoint, &slow->collision->localPoint);
                    Vec_Normalize(&fastPoint, &fast->collision->localPoint);
                    if (slow->collision->localPoint.x > 0.95f * slow->collision->maxX) {
                        slowSide = 1;
                    } else if (slow->collision->localPoint.x < 0.95f * slow->collision->minX) {
                        slowSide = 2;
                    } else {
                        slowSide = 0;
                    }
                    if (slow->collision->localPoint.z > slow->collision->maxZ * 0.95f) {
                        slowSide |= 4;
                    } else if (slow->collision->localPoint.z < 0.95f * slow->collision->minZ) {
                        slowSide |= 8;
                    }
                    if (fast->collision->localPoint.x > 0.95f * fast->collision->maxX) {
                        fastSide = 1;
                        sound = 13;
                    } else if (fast->collision->localPoint.x < 0.95f * fast->collision->minX) {
                        fastSide = 2;
                        sound = 13;
                    } else {
                        fastSide = 0;
                        sound = 0;
                    }
                    if (fast->collision->localPoint.z > 0.95f * fast->collision->maxZ) {
                        fastSide |= 4;
                        sound = 15;
                    } else if (fast->collision->localPoint.z < 0.95f * fast->collision->minZ) {
                        fastSide |= 8;
                        sound = 15;
                    }
                    sides = slowSide | fastSide;
                    if (sound & 0xFFFF) {
                        UAudio_CollisionSound(sound, &slow->body->matrix.row[3], slow->collision->speed);
                    }
                    if (speed > 1.0f) {
                        if (sides == 0xC) {
                            if (speed > 6.0f) {
                                ForwardTumbleCar(slow, fast, slowSide, speed);
                            } else if (speed > 4.0f) {
                                SpinCar(slow, fast, slowSide, 2.0f);
                            } else {
                                SpinCar(slow, fast, slowSide, 1.0f);
                            }
                        } else if (speed > 4.0f) {
                            if (sides & 0xC && sides & 3) {
                                if (slowSide & 3 && fast->body->speed > 3.0f) {
                                    SideTumbleCar(slow, fast, slowSide, speed);
                                }
                            } else if (sides == 4) {
                                if (speed > 6.0f) {
                                    if (fast->body->speed > 6.0f) {
                                        ForwardTumbleCar(slow, fast, slowSide, speed);
                                    }
                                    if (slow->body->speed > 6.0f) {
                                        ForwardTumbleCar(fast, slow, fastSide, speed);
                                    }
                                } else {
                                    if (fast->body->speed > 4.0f) {
                                        SpinCar(slow, fast, slowSide, 1.0f);
                                    }
                                    if (slow->body->speed > 4.0f) {
                                        SpinCar(fast, slow, fastSide, 1.0f);
                                    }
                                }
                            }
                        }
                        if (speed > 0.1875f && !(slow->powerups & (VEHICLE_POWERUP_3 | VEHICLE_POWERUP_INVINCIBLE))) {
                            ratio = fast->body->mass * fast->body->hitMassScale /
                                    (slow->body->mass * slow->body->hitMassScale);
                            if (ratio > 2.0f) {
                                ratio = 2.0f;
                            } else if (ratio < 0.5f) {
                                ratio = 0.5f;
                            }
                            if (speed > 1.0f) {
                                along = 2.4018399f;
                                speed = 46.875f;
                            } else {
                                along = 2.4018399f * speed;
                                speed = 46.875f * speed;
                            }
                            if (slowSide & 3) {
                                along *= slow->body->inertia.z;
                                speed *= ratio * slow->body->mass;
                                if (slowSide & 1) {
                                    Vec_Scale(&push, &slow->body->matrix.row[2], along);
                                    Vec_Scale(&lift, &slow->body->matrix.row[0], -speed);
                                } else {
                                    Vec_Scale(&push, &slow->body->matrix.row[2], -along);
                                    Vec_Scale(&lift, &slow->body->matrix.row[0], speed);
                                }
                                Vec_Add(&slow->body->torque, &push, &slow->body->torque);
                                Physics_AddForce(slow->body, &lift);
                            }
                        }
                    }
                }
            }
        } else if (vehicle->suspension.wheelsOnGround) {
            Vehicle *other = vehicle->other;
            if (other->flags & OBJECT_VEHICLE && other->other == vehicle) {
                if (AbsFloat(other->collision->normal.x) > 0.9f) {
                    dot = Vec_Dot(&other->collision->normal, &vehicle->suspension.contacts[0].forward);
                    if (dot < 0.0f) {
                        Vec_ScaleBy(&force, vehicle->body->weight * dot, &other->collision->normal);
                        Vec_SubTo(&arm, &vehicle->other->collision->point, &vehicle->other->body->center);
                        /*
                         * FIXED BUG (prototype only): The arm is relative to the other car, but the force acts on
                         * this car. The test above also uses the world X axis, not the side axis of the other car.
                         * Thus a push on the side moves the wrong car, and only in some directions of the track. The
                         * release corrects the two errors.
                         */
                        Physics_AddTorquingForceOneAxis(1.0f, vehicle->body, &force, &arm, 1);
                    }
                }
            }
        }
        vehicle->objectTimer = 0.25f;
    } else if (vehicle->objectTimer != 0.0f) {
        vehicle->objectTimer -= dt;
        if (vehicle->objectTimer < 0.0f) {
            vehicle->objectTimer = 0.0f;
        }
    }
    if (vehicle->recovery < 1.0f) {
        vehicle->recovery += 2.0f * dt;
        if (vehicle->recovery > 1.0f) {
            vehicle->powerups &= ~VEHICLE_POWERUP_SPIN;
            vehicle->recovery = 1.0f;
        }
    }
}
#endif

STATIC void Vehicle_ManagePowerups(Vehicle *vehicle, f32 dt)
{
    if (vehicle->powerups & VEHICLE_POWERUP_TIRES) {
        if (vehicle->tireOffset < 0.03125f) {
            vehicle->tireOffset += 0.0625f * dt;
            if (vehicle->tireOffset > 0.03125f) {
                vehicle->tireOffset = 0.03125f;
            }
            if (gCarSetup.cars[vehicle->car->selection].carType != CAR_TYPE_THOR) {
                VehicleAssembly_SetTireMounts(vehicle->assembly, vehicle->tireOffset);
            }
        }
    } else if (vehicle->tireOffset > 0.0f) {
        vehicle->tireOffset -= 0.0625f * dt;
        if (vehicle->tireOffset < 0.0f) {
            vehicle->tireOffset = 0.0f;
        }
        if (gCarSetup.cars[vehicle->car->selection].carType != CAR_TYPE_THOR) {
            VehicleAssembly_SetTireMounts(vehicle->assembly, vehicle->tireOffset);
        }
    }
    if (vehicle->powerups & VEHICLE_POWERUP_3) {
        if (vehicle->surfaceScale < 1.0f) {
            vehicle->surfaceScale += dt;
            if (vehicle->surfaceScale > 1.0f) {
                vehicle->surfaceScale = 1.0f;
            }
        }
    } else if (vehicle->surfaceScale > 0.0f) {
        vehicle->surfaceScale -= dt;
        if (vehicle->surfaceScale < 0.0f) {
            vehicle->surfaceScale = 0.0f;
        }
    }
}

#ifdef VERSION_RELEASE
STATIC void Vehicle_ManageCollisions(Vehicle *vehicle, f32 dt, s32 effects)
#else
STATIC void Vehicle_ManageCollisions(Vehicle *vehicle, f32 dt)
#endif
{
    Vec4 local;
    Vec4 world;
#ifdef VERSION_RELEASE
    u16 sound;
    u16 kindSound;
    void UAudio_CollisionSound(u16 sound, Vec4 * position, f32 speed);
#else
    s32 sound;
    s32 kindSound;
#endif
    s32 stuck;
    s32 particle;
    f32 speed;
    f32 force;
    TrkPoly *poly;

    stuck = 0;
#ifndef VERSION_RELEASE
    sound = 0;
    kindSound = 0;
#endif
    if (vehicle->rightingDelay > 0.0f) {
        vehicle->rightingDelay -= dt;
        if (vehicle->rightingDelay < 0.0f) {
            vehicle->rightingDelay = 0.0f;
        }
    }
    if (vehicle->flags & OBJECT_TIPPED && !(vehicle->flags & OBJECT_RESTING)) {
        vehicle->rightingDelay = 1.0f;
    }
    if (vehicle->collision->fenceHit) {
        if (vehicle->collision->fenceFlags & 1) {
            vehicle->rightingDelay = 0.5f;
        }
        if (EFFECTS_ON && vehicle->collision->fenceFlags & 2) {
            Vec_Sub(&world, Vehicle_Position(vehicle), &vehicle->collision->fencePoint);
            world.w = 1.0f;
            Mat_Load(&vehicle->body->matrix);
            Vec_InverseRotateLoaded(&world, &local);
            if (vehicle->body->matrix.row[1].y > 0.8f) {
                local.y = 0.0f;
            }
            ParticleSystem_AddParticle(vehicle->hitEffect, 0x32, &local, 0);
        }
        if (vehicle->fenceTimer == 0.0f) {
#ifdef VERSION_RELEASE
            sound = 0;
            kindSound = 0;
#endif
            if (vehicle->collision->fenceSpeed >= 0.125f) {
                Vehicle_Rumble(vehicle, vehicle->collision->fenceSpeed);
            }
            if (vehicle->collision->fenceSpeed > 3.125f) {
                if (EFFECTS_ON && vehicle->collision->fenceFlags & 2) {
                    VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->fencePoint, 0x2D);
                }
                kindSound = *UAudio_LookupFenceNoiseInfo(vehicle->collision->fenceKind);
                sound = 15;
            } else if (vehicle->collision->fenceSpeed > 1.5625f) {
                if (EFFECTS_ON && vehicle->collision->fenceFlags & 2) {
                    VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->fencePoint, 0x2E);
                }
                sound = 14;
            } else if (vehicle->collision->fenceSpeed > 0.625f) {
                if (EFFECTS_ON && vehicle->collision->fenceFlags & 2) {
                    VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->fencePoint, 0x2F);
                }
                sound = 13;
            }
            if (sound & 0xFFFF) {
                UAudio_CollisionSound(sound, &vehicle->body->matrix.row[3], vehicle->collision->fenceSpeed);
#ifndef VERSION_RELEASE
                sound = 0;
#endif
            }
            if (kindSound & 0xFFFF) {
                UAudio_CollisionSound(kindSound, &vehicle->body->matrix.row[3], vehicle->collision->fenceSpeed);
#ifndef VERSION_RELEASE
                kindSound = 0;
#endif
            }
        }
        vehicle->fenceTimer = 0.25f;
    } else if (vehicle->fenceTimer != 0.0f) {
        vehicle->fenceTimer -= dt;
        if (vehicle->fenceTimer < 0.0f) {
            vehicle->fenceTimer = 0.0f;
        }
    }
    if (vehicle->collision->groundHit) {
#ifdef VERSION_RELEASE
        sound = 0;
        kindSound = 0;
        if (effects) {
#else
        u32 load = CPU_LOAD;

        if (load < 85) {
#endif
            Vec4 point;

            particle = Sfx_GetScrapeParticleID(vehicle->collision->groundKind);
            if (particle != -2 && vehicle->body->speed >= 1.25f && vehicle->scrapeEffect) {
                Vec_Sub(&point, &vehicle->body->matrix.row[3], &vehicle->collision->groundPoint);
                Vec_Scale(&point, &point, 0.75f);
                Vec_Add(&point, &vehicle->body->matrix.row[3], &point);
                ParticleSystem_AddBurst(vehicle->scrapeEffect, particle, &point, 0, 5);
            }
        }
        if (vehicle->groundTimer == 0.0f) {
            if (vehicle->collision->groundSpeed >= 0.125f) {
                Vehicle_Rumble(vehicle, vehicle->collision->groundSpeed);
            }
            if (vehicle->collision->groundDepth > 0.001f) {
                poly = *vehicle->collision->poly;
                kindSound = *UAudio_LookupGroundNoiseInfo(poly ? poly->surface : 0);
            }
            if (vehicle->collision->groundSpeed > 3.125f) {
#ifdef VERSION_RELEASE
                if (effects) {
                    VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->groundPoint, 0x2D);
                }
#else
                VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->groundPoint, 0x2D);
#endif
                sound = 0x2A;
            } else if (vehicle->collision->groundSpeed > 1.5625f) {
#ifdef VERSION_RELEASE
                if (effects) {
                    VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->groundPoint, 0x2E);
                }
#else
                VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->groundPoint, 0x2E);
#endif
                sound = 0x29;
            } else if (vehicle->collision->groundSpeed > 0.625f) {
#ifdef VERSION_RELEASE
                if (effects) {
                    VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->groundPoint, 0x2F);
                }
#else
                VEHICLE_ADD_HIT_PARTICLE(vehicle, &vehicle->collision->groundPoint, 0x2F);
#endif
                sound = 0x28;
            }
        }
        vehicle->groundTimer = 0.125f;
        if (sound & 0xFFFF) {
            UAudio_CollisionSound(sound, &vehicle->body->matrix.row[3], vehicle->collision->groundSpeed);
        }
        if (kindSound & 0xFFFF) {
            UAudio_CollisionSound(kindSound, &vehicle->body->matrix.row[3], vehicle->collision->groundSpeed);
        }
    } else if (vehicle->groundTimer != 0.0f) {
        vehicle->groundTimer -= dt;
        if (vehicle->groundTimer < 0.0f) {
            vehicle->groundTimer = 0.0f;
        }
    }
    if (vehicle->groundTimer > 0.0f) {
        if (vehicle->body->speed < 0.9375f && vehicle->body->matrix.row[1].y > 0.2f) {
            Vec4 push;

            if (vehicle->control.flags & CONTROL_THROTTLE) {
                force = 2.0f * (vehicle->body->weight * vehicle->control.throttle);
                goto push;
            }
            if (vehicle->control.flags & CONTROL_BRAKE) {
                /*
                 * BUG (release and prototype): This is the reverse case, but it uses the throttle value and not the
                 * brake value. The throttle value is the last one that the driver used, because the game does not
                 * reset it. If that value was near 0, a car that is stuck on its body gets almost no push backward.
                 */
                force = 2.0f * (-vehicle->body->weight * vehicle->control.throttle);
push:
                Vec_Scale(&push, &vehicle->body->matrix.row[2], force);
                Physics_AddForce(vehicle->body, &push);
                stuck = 1;
            }
        }
        vehicle->flags |= OBJECT_ON_GROUND;
    }
    if (vehicle->uprightness > 0.707f || vehicle->suspension.wheelsOnGround || vehicle->powerups & VEHICLE_RIGHTING || stuck) {
        vehicle->collision->groundTorque = 0.1f;
        vehicle->collision->groundFriction = 0.0f;
    } else {
        vehicle->collision->groundTorque = 1.0f;
        vehicle->collision->groundFriction = 1.05860102f;
    }
    if (vehicle->body->speed > MPH(20.0f) && !(vehicle->powerups & VEHICLE_POWERUP_INVINCIBLE)) {
        vehicle->collision->fenceFriction = 0.5f;
    } else {
        vehicle->collision->fenceFriction = 0.0f;
    }
    if (vehicle->suspension.wheelsOnGround) {
        vehicle->flags |= OBJECT_ON_GROUND;
#ifdef VERSION_RELEASE
        if (!(vehicle->flags & OBJECT_RESTING) || vehicle->uprightness > 0.3f) {
            vehicle->flags &= ~OBJECT_LOOSE;
        }
        vehicle->body->flags &= ~PHYSICS_ASLEEP;
#else
        vehicle->flags &= ~OBJECT_LOOSE;
        vehicle->body->flags &= ~PHYSICS_ASLEEP;
#endif
    } else {
        vehicle->flags |= OBJECT_LOOSE;
    }
}

static inline void Vehicle_CheckWorldPosition(Vehicle *vehicle)
{
    if (vehicle->collision->flags & COLLISION_NO_GROUND) {
        Collider_RegainWorldPosition(vehicle, vehicle->collision, vehicle->body);
        Vehicle_PreProcess(vehicle);
        Vehicle_ComputeTerrainInfo(vehicle);
        ClearQuad(&vehicle->body->displacement);
#ifdef VERSION_RELEASE
        vehicle->body->flags &= ~PHYSICS_DISPLACED;
#endif
        if (vehicle->collision->flags & COLLISION_NO_GROUND) {
            Vehicle_Reset(vehicle);
        }
    }
}

#define VEHICLE_RESET_TRAILS(vehicle) \
    { \
        f32 shift[3]; \
\
        shift[0] = 0.1f; \
        shift[1] = 0.0f; \
        shift[2] = 0.0f; \
        (vehicle)->trails[0]->startSize = 0.015625f; \
        (vehicle)->trails[0]->r[0] = 0.1f; \
        (vehicle)->trails[0]->g[0] = 0.1f; \
        (vehicle)->trails[0]->b[0] = 0.1f; \
        (vehicle)->trails[0]->r[1] = 0.0f; \
        (vehicle)->trails[0]->g[1] = 0.0f; \
        (vehicle)->trails[0]->b[1] = 0.0f; \
        PyroTrail_InitColorShifting((vehicle)->trails[0], shift); \
        (vehicle)->trails[1]->startSize = 0.015625f; \
        (vehicle)->trails[1]->r[0] = 0.1f; \
        (vehicle)->trails[1]->g[0] = 0.1f; \
        (vehicle)->trails[1]->b[0] = 0.1f; \
        (vehicle)->trails[1]->r[1] = 0.0f; \
        (vehicle)->trails[1]->g[1] = 0.0f; \
        (vehicle)->trails[1]->b[1] = 0.0f; \
        PyroTrail_InitColorShifting((vehicle)->trails[1], shift); \
    }

static inline void Vehicle_EndTricks(Vehicle *vehicle)
{
    vehicle->powerups &= ~VEHICLE_STUNT;
    vehicle->trailFade = 0.0f;
    vehicle->rollAngle = 0.0f;
    vehicle->pitchAngle = 0.0f;
    vehicle->tumbleAngle = 0.0f;
}

STATIC void Vehicle_Simulate(Vehicle *vehicle, f32 dt)
{
    static s32 sPrevNumEvents;
    Vec4 torque;
    Vec4 offset;
    Vec4 down;
    Vec4 along;
    Vec4 across;
    f32 step;
    f32 force;
    f32 bright;
    f32 dark;
    f32 width;
    f32 red;
    f32 green;
    f32 blue;
    s32 tricks;
    s8(*colors)[3];
    f32 shake;
    f32 mean;
    f32 drop;
    f32 rest;
    f32 turn;
    s32 lastFlags;
    s32 stream;
    s32 number;
    s32 i;
    s32 j;
    u8 lastGrounded;
    u8 mask;
    s32 front;
#ifdef VERSION_RELEASE
    s32 reward;
    f32 roll;
    f32 pitch;
    s32 effects;
#endif

#ifdef VERSION_RELEASE
    if (vehicle->powerups & VEHICLE_DRAWN) {
        if (CPU_LOAD < 81) {
            effects = 1;
        } else {
            effects = 0;
        }
    } else {
        effects = 0;
    }
    vehicle->flags &= ~OBJECT_REPLACED;
#else
    vehicle->flags &= ~OBJECT_REPLACED;
    if (!gSimCars) {
        return;
    }
#endif
    lastFlags = vehicle->flags;
    step = dt > 1.0f / 60.0f ? 1.0f / 60.0f : dt;
    gsTotalSimTime += dt;
    if (vehicle->turboTimer > 0.0f) {
        vehicle->turboTimer -= dt;
        if (vehicle->turboTimer < 0.0f) {
            vehicle->turboTimer = 0.0f;
        }
    }
#ifdef VERSION_RELEASE
    VehicleEffects_Update(vehicle, dt, effects);
#else
    if (CPU_LOAD < 90) {
        VehicleEffects_Update(vehicle, dt);
    }
#endif
    if (vehicle->fenceTimer != 0.0f && vehicle->body->speed < 1.25f && vehicle->suspension.wheelsOnGround) {
        if (vehicle->control.steer > vehicle->control.maxSteerFast) {
            force = -(13.6771622f * vehicle->body->inertia.y);
        } else if (vehicle->control.steer < -vehicle->control.maxSteerFast) {
            force = 13.6771622f * vehicle->body->inertia.y;
        } else {
            goto turned;
        }
        if (vehicle->control.engine.gear == 0) {
            force = -force;
        }
        Vec_Scale(&torque, &vehicle->body->matrix.row[1], force);
        Vec_Add(&vehicle->body->torque, &torque, &vehicle->body->torque);
    }
turned:
    Vehicle_ManagePowerups(vehicle, dt);
#ifdef VERSION_RELEASE
    Vehicle_ManageObjectCollisions(vehicle, dt, effects);
    CopyQuadTo(&vehicle->body->matrix.row[3], &vehicle->collision->position);
#else
    Vehicle_ManageObjectCollisions(vehicle, dt);
#endif
    Physics_UpdatePositionAndOrientationAndDisplace(vehicle->body, dt);
    Vehicle_PreProcess(vehicle);
    Vehicle_ComputeTerrainInfo(vehicle);
    Vehicle_CheckWorldPosition(vehicle);
    if (vehicle->body->speed > MPH(50.0f)) {
        force = vehicle->centerHeight - 0.009375f;
    } else {
        force = vehicle->centerHeight - 0.009375f * (vehicle->body->speed / MPH(50.0f));
    }
    vehicle->body->centerShift.x = 0.0f;
    vehicle->body->centerShift.y = force;
    vehicle->body->centerShift.z = 0.0f;
    vehicle->body->centerShift.w = 1.0f;
    vehicle->flags &= ~(OBJECT_TUMBLING | OBJECT_ON_GROUND);
    VehicleControl_Simulate(vehicle, vehicle->body->speed, dt);
    vehicle->uprightness = Vec_Dot3(&vehicle->collision->groundNormal, &vehicle->body->matrix.row[1]);
    vehicle->altitude = vehicle->body->matrix.row[3].y - vehicle->collision->ground;
    if (vehicle->altitude > 0.3125f) {
        vehicle->collision->flags &= ~COLLISION_FLAT_FENCES;
    } else {
        vehicle->collision->flags |= COLLISION_FLAT_FENCES;
    }
    if (vehicle->suspension.wheelsOnGround || vehicle->body->matrix.row[1].y > 0.707f) {
        vehicle->collision->unk_1E4 = 1;
    } else {
        vehicle->collision->unk_1E4 = 0;
    }
    vehicle->inWater = 0;
    vehicle->onReset = 0;
    vehicle->collision->collide(vehicle, vehicle->collision, vehicle->body, dt);
    if (vehicle->collision->groundHit) {
        if (vehicle->collision->groundKind == TRK_SURFACE_WATER) {
            vehicle->inWater |= WHEELS_BODY;
        }
        if (vehicle->collision->groundKind == TRK_SURFACE_RESET) {
            vehicle->onReset |= WHEELS_BODY;
        }
    }
    lastGrounded = vehicle->suspension.wheelsOnGround;
#ifdef VERSION_RELEASE
    VehicleSuspension_Simulate(vehicle, dt);
    Vehicle_ManageCollisions(vehicle, dt, effects);
    if (vehicle->inWater & WHEELS_ALL || vehicle->inWater & ~WHEELS_ALL) {
        vehicle->flags |= OBJECT_FLOATS;
    } else if (vehicle->waterTimer < 0.7f) {
        vehicle->flags &= ~OBJECT_FLOATS;
    }
#else
    if (!(vehicle->flags & OBJECT_FLOATS)) {
        VehicleSuspension_Simulate(vehicle, dt);
    }
    Vehicle_ManageCollisions(vehicle, dt);
#endif
    if (vehicle->powerups & VEHICLE_RIGHTING) {
        vehicle->body->flags &= ~PHYSICS_ASLEEP;
    }
    if (vehicle->powerups & VEHICLE_STUNT) {
        vehicle->body->dampening = 0.0f;
        vehicle->flags |= OBJECT_TUMBLING;
        vehicle->powerups |= VEHICLE_STUNT_TRAILS;
    } else {
        if (!vehicle->suspension.wheelsOnGround && vehicle->control.engine.type != 1) {
            vehicle->body->dampening = 0.0f;
        } else {
            vehicle->body->dampening = vehicle->dampening;
        }
        if (vehicle->powerups & VEHICLE_STUNT_TRAILS) {
            VEHICLE_RESET_TRAILS(vehicle);
        }
        vehicle->powerups &= ~VEHICLE_STUNT_TRAILS;
    }
    if (vehicle->powerups & VEHICLE_STUNT_TRAILS) {
        f32 shift[3];

        shift[2] = 0.0f;
        if (vehicle->powerups & VEHICLE_STUNT_TURNING) {
            if (vehicle->trailFade < 1.0f) {
                vehicle->trailFade += 2.0f * dt;
                if (vehicle->trailFade > 1.0f) {
light:
                    bright = 0.25f;
                    dark = 0.0f;
                    width = 0.03125f;
                    vehicle->trailFade = 1.0f;
                    goto set;
                }
                /*
             * BUG (release and prototype): This static variable is one value for all the cars, but each car compares
             * it with its own number of tricks. If two cars do stunts at the same time, one can write the new number
             * of the other. Then the trail keeps the color of the previous trick.
             */
            } else if (sPrevNumEvents != vehicle->numTrickEvents) {
                goto light;
            }
        } else if (vehicle->trailFade > 0.0f) {
            vehicle->trailFade -= 2.0f * dt;
            if (vehicle->trailFade <= 0.0f) {
                VEHICLE_RESET_TRAILS(vehicle);
                vehicle->trailFade = 0.0f;
            }
        }
        if (vehicle->trailFade < 1.0f && vehicle->trailFade > 0.0f) {
            dark = 0.1f - 0.1f * vehicle->trailFade;
            bright = 0.1f + 0.15f * vehicle->trailFade;
            width = 0.015625f + 0.015625f * vehicle->trailFade;
set:
            tricks = vehicle->numTrickEvents;
            tricks = tricks >= 6 ? 5 : tricks;
            colors = gTrailColors[tricks];
            shift[0] = 0.075f;
            shift[1] = 0.075f;
            shift[2] = 0.0f;
            red = colors[0][0] ? bright : dark;
            green = colors[0][1] ? bright : dark;
            blue = colors[0][2] ? bright : dark;
            vehicle->trails[0]->r[0] = red;
            vehicle->trails[0]->g[0] = green;
            vehicle->trails[0]->b[0] = blue;
            vehicle->trails[1]->r[0] = red;
            vehicle->trails[1]->g[0] = green;
            vehicle->trails[1]->b[0] = blue;
            red = colors[1][0] ? bright : dark;
            green = colors[1][1] ? bright : dark;
            blue = colors[1][2] ? bright : dark;
            vehicle->trails[0]->r[1] = red;
            vehicle->trails[0]->g[1] = green;
            vehicle->trails[0]->b[1] = blue;
            vehicle->trails[1]->r[1] = red;
            vehicle->trails[1]->g[1] = green;
            vehicle->trails[1]->b[1] = blue;
            vehicle->trails[0]->startSize = width;
            vehicle->trails[1]->startSize = width;
            PyroTrail_InitColorShifting(vehicle->trails[0], shift);
            PyroTrail_InitColorShifting(vehicle->trails[1], shift);
        }
        sPrevNumEvents = vehicle->numTrickEvents;
    }
    if (vehicle->altitude > 1.875f || vehicle->flags & OBJECT_TIPPED) {
        vehicle->body->gravity = 0.75f * GRAVITY;
    } else if (vehicle->altitude < 1.25f) {
        vehicle->body->gravity = GRAVITY;
    } else {
        vehicle->body->gravity = GRAVITY + (0.75f * GRAVITY - GRAVITY) * (1.0f - (1.875f - vehicle->altitude) / 0.625f);
    }
    vehicle->body->weight = vehicle->body->mass * vehicle->body->gravity;
    vehicle->body->weightForce.y = -vehicle->body->weight;
    vehicle->body->simulate(vehicle->body, step);
    if (vehicle->powerups & VEHICLE_STUNT) {
#ifdef VERSION_RELEASE
        if (vehicle->flags & OBJECT_FLOATS || (vehicle->collision->airTime < 0.1f && vehicle->uprightness < -0.707f)) {
            goto fail;
        }
#endif
        if (vehicle->powerups & VEHICLE_TUMBLING) {
            turn = Vec_Dot(&vehicle->body->spin, &vehicle->tumbleAxis);
            vehicle->tumbleAngle += turn * dt;
        } else {
#ifdef VERSION_RELEASE
            roll = Vec_Dot(&vehicle->body->spin, &vehicle->body->matrix.row[2]);
            pitch = Vec_Dot(&vehicle->body->spin, &vehicle->body->matrix.row[0]);
            vehicle->rollAngle += roll * dt;
            vehicle->pitchAngle += pitch * dt;
#else
            vehicle->rollAngle += vehicle->body->localSpin.z * dt;
            vehicle->pitchAngle += vehicle->body->localSpin.x * dt;
#endif
        }
        Vehicle_TestForTrickEvent(vehicle, 0.95f);
        if (vehicle->suspension.wheelsOnGround) {
            if (vehicle->suspension.wheelsOnGround == WHEELS_ALL && lastGrounded != WHEELS_ALL) {
                Vehicle_TestForTrickEvent(vehicle, 0.85f);
                vehicle->trickScore = Vehicle_CalculateTrickReward(vehicle);
                if (vehicle->trickScore) {
                    if (vehicle->car->type == ACTOR_PLAYER_CAR) {
                        number = vehicle->car->driver->number;
                        if (!gGlobalsBuffer->replay) {
                            gRaceStats[number].stunts++;
                            gRaceStats[number].score += vehicle->trickScore;
                        }
                        HU_vPlayStuntCounterSequence(number, vehicle->trickScore);
                    }
                    vehicle->trickTimer = 0.2f;
                }
                Vehicle_EndTricks(vehicle);
                vehicle->numTrickEvents = 0;
            }
            vehicle->trickFailTimer = 0.0f;
        } else if (vehicle->collision->groundHit && vehicle->trickFailTimer == 0.0f) {
            vehicle->trickFailTimer = 0.5f;
        }
        if (vehicle->trickFailTimer > 0.0f) {
            vehicle->trickFailTimer -= dt;
            if (vehicle->trickFailTimer <= 0.0f) {
#ifdef VERSION_RELEASE
fail:
                reward = Vehicle_CalculateTrickReward(vehicle);
                if (reward > 0) {
                    ActCar_HandleStuntCompletion(vehicle->car, -reward);
                }
#else
                Vehicle_CalculateTrickReward(vehicle);
#endif
                vehicle->trickFailTimer = 0.0f;
                vehicle->numTrickEvents = 0;
                Vehicle_EndTricks(vehicle);
            }
        }
    }
    if (gSimuTick < 3600) {
        vehicle->body->velocity.z = 0.0f;
        vehicle->body->velocity.x = 0.0f;
    }
    Collider_ComputeTerrainInfo(vehicle->collision, &vehicle->body->matrix.row[3]);
    Vehicle_CheckWorldPosition(vehicle);
    if (vehicle->powerups & VEHICLE_FRONT_END) {
        front = vehicle->car->driver->number;
        Vec_Scale(&offset, &vehicle->body->matrix.row[2], -vehicle->collision->middle.z);
        vehicle->body->matrix.row[3].x = offset.x + gFrontEndCarPosition[front].x;
        vehicle->body->matrix.row[3].z = offset.z + gFrontEndCarPosition[front].z;
        vehicle->body->velocity.x = 0.0f;
        vehicle->body->velocity.z = 0.0f;
        vehicle->body->speed = AbsFloat(vehicle->body->velocity.y);
    }
    Mat_Copy(&vehicle->lastMatrix, &vehicle->body->matrix);
    if (vehicle->suspension.wheelsOnGround == WHEELS_ALL) {
        if (vehicle->fenceTimer != 0.0f && vehicle->body->speed > MPH(50.0f)) {
            if (vehicle->body->speed > MPH(100.0f)) {
                shake = 0.00375f;
            } else {
                shake = 0.001875f + 0.001875f * (vehicle->body->speed - MPH(50.0f)) / MPH(50.0f);
            }
        } else {
            shake = 0.001875f * vehicle->control.engine.speed / vehicle->control.engine.data->maxSpeed;
        }
        vehicle->body->matrix.row[3].x += shake * (1.0f - 2.0f * Misc_RandFloat());
        vehicle->body->matrix.row[3].y += shake * (1.0f - 2.0f * Misc_RandFloat());
        vehicle->body->matrix.row[3].z += shake * (1.0f - 2.0f * Misc_RandFloat());
    }
    if (vehicle->lowering != 0.0f) {
        mean = 0.25f * (vehicle->suspension.travel.x + vehicle->suspension.travel.y + vehicle->suspension.travel.z + vehicle->suspension.travel.w);
        drop = vehicle->lowering * mean;
        for (j = 0; j < 4; j++) {
            rest = (&vehicle->suspension.travel.x)[j] - drop;
            if (rest < 0.0f) {
                vehicle->suspension.wheels[j].row[3].y += rest;
            }
        }
        Vec_Scale(&down, &vehicle->body->matrix.row[1], -drop);
        Vec_Add(&vehicle->body->matrix.row[3], &vehicle->body->matrix.row[3], &down);
    }
    vehicle->assembly->update(vehicle, dt, vehicle->assembly);
    Mat_Copy(&vehicle->body->matrix, &vehicle->lastMatrix);
    if ((vehicle->held & WHEELS_REAR) == WHEELS_REAR) {
        Vec_Project(&along, &vehicle->body->velocity, &vehicle->body->matrix.row[2]);
        Vec_Sub(&vehicle->body->velocity, &along, &vehicle->body->velocity);
    } else if ((vehicle->held & WHEELS_REAR << 4) == WHEELS_REAR << 4) {
        Vec_Project(&across, &vehicle->body->velocity, &vehicle->body->matrix.row[0]);
        Vec_Sub(&vehicle->body->velocity, &across, &vehicle->body->velocity);
    }
    if (vehicle->suspension.wheelsOnGround == WHEELS_ALL && vehicle->body->speed < 0.1875f && vehicle->body->spinSpeed < PI / 8.0f && AbsFloat(vehicle->suspension.wheelSpin.z) < PI / 8.0f && AbsFloat(vehicle->suspension.wheelSpin.w) < PI / 8.0f && vehicle->body->forceLength < 1824.11438f) {
        if (vehicle->stopTimer > 0.0f) {
            vehicle->stopTimer -= dt;
            if (vehicle->stopTimer < 0.0f) {
                vehicle->stopTimer = 0.0f;
            }
        } else {
            ClearQuad(&vehicle->body->velocity);
            ClearQuad(&vehicle->body->spin);
            vehicle->control.engine.gear = -1;
        }
    } else {
        vehicle->stopTimer = 1.0f;
    }
    ClearQuad(&vehicle->body->force);
    CopyQuadTo(&vehicle->body->torque, &vehicle->body->lastTorque);
    ClearQuad(&vehicle->body->torque);
    ClearQuad(&vehicle->body->displacement);
    if (vehicle->body->flags & PHYSICS_LOCAL_TORQUE) {
        ClearQuad(&vehicle->body->localTorque);
        vehicle->body->flags &= ~PHYSICS_LOCAL_TORQUE;
    }
    PhysicalObject_Simulate((PhysicalObject *)vehicle, dt);
    for (i = 0; i < 4; i++) {
        mask = 1 << i;
        if (vehicle->skidMarks[i]) {
            CopyQuad(&vehicle->skidMarks[i]->position, &vehicle->suspension.contacts[i].position);
            CopyQuad(&vehicle->skidMarks[i]->normal, &vehicle->suspension.contacts[i].normal);
            vehicle->skidMarks[i]->slip = (&vehicle->suspension.slip.x)[i];
            vehicle->skidMarks[i]->section = vehicle->suspension.contactPolys[i] ? vehicle->suspension.contactPolys[i]->section : 0;
            vehicle->skidMarks[i]->surface = vehicle->suspension.surfaces[i];
            vehicle->skidMarks[i]->contact = mask & vehicle->suspension.wheelsOnGround ? 2 : 0;
            vehicle->skidMarks[i]->load = (&vehicle->suspension.normalForces.x)[i];
        }
    }
#ifdef VERSION_RELEASE
    if (vehicle->body->matrix.row[3].y < vehicle->collision->ground && !(vehicle->flags & OBJECT_FLOATS)) {
#else
    if (vehicle->body->matrix.row[3].y < vehicle->collision->ground) {
#endif
        vehicle->body->matrix.row[3].y = vehicle->collision->ground;
    }
    if (vehicle->collision->flags & COLLISION_NO_GROUND) {
        Vehicle_Reset(vehicle);
    }
#ifndef VERSION_RELEASE
    if ((vehicle->inWater & WHEELS_ALL) == WHEELS_ALL || vehicle->inWater & ~WHEELS_ALL) {
        vehicle->flags |= OBJECT_FLOATS;
    }
#endif
    if (vehicle->flags & OBJECT_FLOATS) {
        /*
         * BUG (release and prototype): Only the reset below sets this timer to 1.0 again. If the car leaves the water
         * before that, or a different reset occurs, the timer keeps its lower value. Thus the game can put the car
         * back on the track too early at a subsequent contact with water.
         */
        vehicle->waterTimer -= dt;
        if (vehicle->waterTimer < 0.0f) {
            vehicle->flags &= ~OBJECT_FLOATS;
            vehicle->waterTimer = 1.0f;
            Vehicle_Reset(vehicle);
        }
    }
    if (vehicle->onReset) {
        Vehicle_Reset(vehicle);
    }
    if (vehicle->trickTimer > 0.0f) {
        vehicle->trickTimer -= dt;
        if (vehicle->trickTimer <= 0.0f) {
            ActCar_HandleStuntCompletion(vehicle->car, vehicle->trickScore);
            vehicle->trickTimer = 0.0f;
            vehicle->trickScore = 0;
        }
    }
    vehicle->stuntRoll = 0;
    vehicle->stuntPitch = 0;
    if (!(lastFlags & OBJECT_TIPPED) && vehicle->flags & OBJECT_TIPPED && vehicle->car->type == ACTOR_PLAYER_CAR) {
        stream = Stream_GetRandomStreamIndex(0x4B, 15);
        if (stream >= 0) {
            Stream_RequestPlayBack(stream, vehicle->car, 1);
        }
    }
    vehicle->speedCount++;
    vehicle->speedSum += vehicle->body->speed;
    if (vehicle->speedCount == 4) {
        vehicle->speedCount = 0;
        vehicle->shownSpeed = 0.25f * vehicle->speedSum;
        if (vehicle->shownSpeed > vehicle->control.engine.gearTopSpeed - MPH(5.0f)) {
            vehicle->shownSpeed += MPH(0.5f);
        }
        if (vehicle->shownSpeed > vehicle->control.engine.gearTopSpeed) {
            vehicle->shownSpeed = vehicle->control.engine.gearTopSpeed;
        }
        vehicle->speedSum = 0.0f;
    }
#ifdef VERSION_RELEASE
    vehicle->powerups &= ~VEHICLE_DRAWN;
#endif
}

#pragma fast_fptosi reset

void Vehicle_DestroyExhaustPort(ExhaustPort *port)
{
    if (port->effects[0]) {
        port->effects[0]->flags |= PARTICLE_DESTROY;
    }
    if (port->effects[1]) {
        port->effects[1]->flags |= PARTICLE_DESTROY;
    }
}

void Vehicle_InitExhaustPort(Vehicle *vehicle, ExhaustPortInit *info, ExhaustPort *port)
{
    ParticleSystemInit init;

    ParticleSystemInit_SetupTurboBehavior(&init, vehicle->exhaustInfo, &vehicle->assembly->exhaust,
                                          &vehicle->body->velocity, &vehicle->body->spin, info->pitch, info->yaw);
    init.poly = vehicle->collision->poly;
    PhysicsInterface_GetHotSpot(&vehicle->assembly->exhaust, info->hotSpot, &init.position);
    if (gCarSetup.cars[vehicle->car->selection].carType == CAR_TYPE_THOR) {
        init.info.size = 2.0f * vehicle->exhaustInfo->size;
    } else {
        init.info.size = 4.0f * vehicle->exhaustInfo->size;
    }
    port->effects[0] = ParticleSystem_AddParticleSystem(&init);
    ParticleSystemInit_SetupExhaustFireBehavior(&init, vehicle->exhaustInfo, &vehicle->assembly->exhaust, NULL, NULL,
                                                info->pitch, info->yaw);
    init.poly = vehicle->collision->poly;
    port->effects[1] = ParticleSystem_AddParticleSystem(&init);
    port->lastEngineSpeed = 0.0f;
    ExhaustPort_SetDirection(port, info->pitch, info->yaw);
    port->direction.w = 0.0f;
    CopyQuad(&port->position, &init.position);
    port->hotSpot = info->hotSpot;
}

void Vehicle_InitExhaustPortOnBodyL2(Vehicle *vehicle, ExhaustPortInit *info, ExhaustPort *port)
{
    ParticleSystemInit init;

    ParticleSystemInit_SetupTurboBehavior(&init, vehicle->exhaustInfo, vehicle->assembly->body,
                                          &vehicle->body->velocity, &vehicle->body->spin, info->pitch, info->yaw);
    init.poly = vehicle->collision->poly;
    PhysicsInterface_GetHotSpot(vehicle->assembly->body, info->hotSpot, &init.position);
    init.info.size = 4.0f * vehicle->exhaustInfo->size;
    port->effects[0] = ParticleSystem_AddParticleSystem(&init);
    ParticleSystemInit_SetupExhaustFireBehavior(&init, vehicle->exhaustInfo, vehicle->assembly->body, NULL, NULL,
                                                info->pitch, info->yaw);
    init.poly = vehicle->collision->poly;
    port->effects[1] = ParticleSystem_AddParticleSystem(&init);
    port->lastEngineSpeed = 0.0f;
    ExhaustPort_SetDirection(port, info->pitch, info->yaw);
    port->direction.w = 0.0f;
    CopyQuad(&port->position, &init.position);
#ifdef VERSION_RELEASE
    port->hotSpot = info->hotSpot;
#endif
}

STATIC void Vehicle_InitEngine(Vehicle *vehicle, EngineData *data, VehicleParams *params)
{
    VehicleEngineInitInfo info;
    VehicleAssembly *assembly = vehicle->assembly;

    info.data = data;
    info.wheelRadius = assembly->tires[2].model->boxMin.v[1] + assembly->tires[2].model->boxMax.v[1];
    info.scale = params->engineScale;
    VehicleEngineInit(vehicle, &vehicle->control.engine, &info);
}

STATIC void Vehicle_InitPhysicsControl(Vehicle *vehicle, VehicleParams *params)
{
    VehicleSuspensionInit suspension;
    VehicleControlInit control;
    VehicleAssembly *assembly = vehicle->assembly;

    switch (assembly->kind) {
    case 0:
        vehicle->dampening = 1.2857143f * params->dampening;
        break;
    case 1:
        vehicle->dampening = 1.125f * params->dampening;
        break;
    case 2:
        vehicle->dampening = params->dampening;
        break;
    }
    control.maxSteerSlow = 0.3614435f;
    control.steerRateSlow = 0.3614435f;
    control.maxSteerFast = params->maxSteerFast;
    control.steerRateFast = params->steerRateFast;
    control.fastSpeed = MPH(120.0f);
    control.slowSpeed = MPH(88.0f);
    control.brakeForce = 12403.978f;
    VehicleControl_Init(&vehicle->control, &control);
    suspension.maxTravel.x = suspension.maxTravel.y = params->maxTravel;
    suspension.maxTravel.z = suspension.maxTravel.w = params->maxTravel;
    suspension.maxSpringForce.x = suspension.maxSpringForce.y = params->maxSpringForce;
    suspension.maxSpringForce.z = suspension.maxSpringForce.w = params->maxSpringForce;
    suspension.minSpringForce.x = suspension.minSpringForce.z = suspension.minSpringForce.y = suspension.minSpringForce.w = 0.0f;
    suspension.compressionDamping.x = suspension.compressionDamping.y = params->springDamping;
    suspension.compressionDamping.z = suspension.compressionDamping.w = params->springDamping;
    suspension.reboundDamping.x = suspension.reboundDamping.y = params->springDamping;
    suspension.reboundDamping.z = suspension.reboundDamping.w = params->springDamping;
    Mat_Copy(&suspension.mounts, &assembly->wideMounts);
    suspension.wheelRadius.x = assembly->tires[0].model->boxMin.v[1] + assembly->tires[0].model->boxMax.v[1];
    suspension.wheelRadius.y = assembly->tires[1].model->boxMin.v[1] + assembly->tires[1].model->boxMax.v[1];
    suspension.wheelRadius.z = assembly->tires[2].model->boxMin.v[1] + assembly->tires[2].model->boxMax.v[1];
    suspension.wheelRadius.w = assembly->tires[3].model->boxMin.v[1] + assembly->tires[3].model->boxMax.v[1];
    suspension.wheelHalfWidth.x = assembly->tires[0].model->boxMin.v[0] + assembly->tires[0].model->boxMax.v[0];
    suspension.wheelHalfWidth.y = assembly->tires[1].model->boxMin.v[0] + assembly->tires[1].model->boxMax.v[0];
    suspension.wheelHalfWidth.z = assembly->tires[2].model->boxMin.v[0] + assembly->tires[2].model->boxMax.v[0];
    suspension.wheelHalfWidth.w = assembly->tires[3].model->boxMin.v[0] + assembly->tires[3].model->boxMax.v[0];
    suspension.gravity = 2.0115292f;
    suspension.grip = params->grip;
    suspension.sideForceScale = params->sideForceScale;
    suspension.sideTorqueScale = params->sideTorqueScale;
    VehicleSuspension_Init(&vehicle->suspension, &suspension);
}

STATIC void Vehicle_CreatePhysicsModelBox(Vehicle *vehicle, VehicleParams *params, PhysicsBox *box)
{
    BoxPhysicsInit init;

    init.base.flags = 0;
    init.base.dampening = vehicle->control.engine.type == 1 ? 1040.0f : 10.0f;
    init.base.mass = params->weight / 2.0115292f;
    init.base.maxSpeed = MPH(210.0f);
    init.base.gravity = 2.0115292f;
    init.base.centerOffset.x = 0.0f;
    init.base.centerOffset.y = params->centerOffsetY;
    init.base.centerOffset.z = params->centerOffsetZ;
    init.base.centerOffset.w = 1.0f;
    init.base.hitMassScale = params->hitMassScale;
    init.box = box;
    vehicle->body = BoxPhysics_Create(&init);
}

Vehicle *Vehicle_Create(VehicleInit *init)
{
    VectorClusterColliderInit collider;
    SkidMarkInit skid;
    ParticleSystemInit scrape;
    ParticleSystemInit sparks;
    ParticleSystemInit dust;
    ParticleSystemInit wheel;
    PyroTrailInit trail;
    SFXSurfaceInit surface;
    Vec4 center;
    VehicleAssembly *assembly = init->assembly;
    VehicleAssembly *tires;
    Vehicle *vehicle;
    DriverID *info;
    s32 carType;
    Vec4 *across;
    BoxPhysics *body;
    s32 i;
    s32 j;
    f32 top;
    f32 height;

    vehicle = Circular_MemAllocFunc(sizeof(Vehicle), 2, OBJECT_ALIGN);
    vehicle->car = init->car;
    vehicle->powerups = 0;
    vehicle->shiftTimer = 0.0f;
    if (init->car->type == ACTOR_PLAYER_CAR) {
        vehicle->powerups |= VEHICLE_PLAYER;
    }
    vehicle->assembly = init->assembly;
    Vehicle_InitPhysicsControl(vehicle, init->params);
    Vehicle_InitEngine(vehicle, init->engine, init->params);

    collider.poly = init->poly;
    collider.flags = COLLISION_GROUND | COLLISION_FENCES | COLLISION_UNK_2 | COLLISION_FLAT_FENCES | COLLISION_ONE_AXIS;
    collider.box.half[0] = assembly->body->model->boxMax.v[0];
    collider.box.half[1] = assembly->body->model->boxMax.v[1];
    collider.box.half[2] = assembly->body->model->boxMax.v[2];
    CopyQuad(&collider.box.middle, &assembly->body->model->boxMin);
    collider.box.minX = assembly->body->model->boxMin.v[0] - assembly->body->model->boxMax.v[0];
    collider.box.maxX = assembly->body->model->boxMin.v[0] + assembly->body->model->boxMax.v[0];
    collider.box.minY = collider.box.middle.y - 0.8f * collider.box.half[1];
    collider.box.maxY = collider.box.middle.y + 0.8f * collider.box.half[1];
    collider.box.minZ = assembly->body->model->boxMin.v[2] - assembly->body->model->boxMax.v[2];
    collider.box.maxZ = assembly->body->model->boxMin.v[2] + assembly->body->model->boxMax.v[2];
    collider.objectFriction = 0.001f;
    collider.objectBounce = 0.5f;
#ifdef VERSION_RELEASE
    collider.fenceBounce = 1.21f;
    collider.fenceLimit = 15000.0f;
#else
    collider.fenceBounce = 0.605f;
    collider.fenceLimit = 150.0f;
#endif
    collider.fenceFriction = 0.5f;
    collider.fenceTorque = 0.5f;
    collider.groundBounce = 0.450565994f;
    collider.groundLimit = 29.4521065f;
    collider.groundFriction = 1.05860102f;
    collider.groundTorque = 1.0f;
    collider.corners[0].x = collider.box.maxX;
    collider.corners[0].y = collider.box.maxY;
    collider.corners[0].z = collider.box.maxZ;
    collider.corners[0].w = 1.0f;
    collider.corners[1].x = collider.box.minX;
    collider.corners[1].y = collider.box.maxY;
    collider.corners[1].z = collider.box.maxZ;
    collider.corners[1].w = 1.0f;
    collider.corners[2].x = collider.box.minX;
    collider.corners[2].y = collider.box.maxY;
    collider.corners[2].z = collider.box.minZ;
    collider.corners[2].w = 1.0f;
    collider.corners[3].x = collider.box.maxX;
    collider.corners[3].y = collider.box.maxY;
    collider.corners[3].z = collider.box.minZ;
    collider.corners[3].w = 1.0f;
    collider.corners[4].x = collider.box.minX;
    collider.corners[4].y = collider.box.minY;
    collider.corners[4].z = collider.box.minZ;
    collider.corners[4].w = 1.0f;
    collider.corners[5].x = collider.box.maxX;
    collider.corners[5].y = collider.box.minY;
    collider.corners[5].z = collider.box.minZ;
    collider.corners[5].w = 1.0f;
    collider.corners[6].x = collider.box.maxX;
    collider.corners[6].y = collider.box.minY;
    collider.corners[6].z = collider.box.maxZ;
    collider.corners[6].w = 1.0f;
    collider.corners[7].x = collider.box.minX;
    collider.corners[7].y = collider.box.minY;
    collider.corners[7].z = collider.box.maxZ;
    collider.corners[7].w = 1.0f;
    vehicle->collision = VectorClusterCollider_Create(&collider);
    Vehicle_CreatePhysicsModelBox(vehicle, init->params, (PhysicsBox *)&vehicle->collision->middle);

    vehicle->control.unk_168 |= 1;
    vehicle->draft = 0.0f;
    vehicle->turbo = 0.0f;
    top = vehicle->control.engine.data->gears[ENGINE_GEARS - 1];
    if (top > MPH(210.0f)) {
        top = MPH(210.0f);
    } else if (top < MPH(50.0f)) {
        top = MPH(50.0f);
    }
    vehicle->topSpeed = MPH(180.75f);
    if (MPH(180.75f) > top) {
        vehicle->enginePower = 1.0f + (vehicle->topSpeed - top) / (MPH(210.0f) - top);
    } else {
        vehicle->enginePower = (vehicle->topSpeed - MPH(50.0f)) / (top - MPH(50.0f));
    }
    tires = vehicle->assembly;
    height = 0.0f;
    for (i = 0; i < 4; i++) {
        height += tires->wideMounts.row[i].y;
    }
    vehicle->centerHeight = 0.00989437476f + height / 4.0f;
    vehicle->body->centerShift.x = 0.0f;
    vehicle->body->centerShift.y = vehicle->centerHeight;
    vehicle->body->centerShift.z = 0.0f;
    vehicle->body->centerShift.w = 1.0f;
    Collider_ComputeTerrainInfo(vehicle->collision, &init->position);
    init->position.y = vehicle->collision->ground + 2.0f * vehicle->suspension.wheelRadius.x;
    CopyQuad(&vehicle->body->matrix.row[3], &init->position);
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 2; j++) {
            vehicle->suspension.polys[i][j] = NULL;
        }
        vehicle->suspension.contactPolys[i] = 0;
        (&vehicle->suspension.groundRoughness.x)[i] = 0.0f;
        vehicle->suspension.surfaces[i] = 0;
    }
    vehicle->objectTimer = 0.0f;
    vehicle->unk_928 = -1;
    vehicle->unk_924 = -1;
    vehicle->unk_92C = -1;
    vehicle->groundTimer = 0.0f;
    vehicle->recovery = 1.0f;
    vehicle->suspension.meanSlip = 0.0f;
    vehicle->tireOffset = 0.0f;
    vehicle->surfaceScale = 0.0f;
    vehicle->altitude = 0.0f;
    vehicle->tumbleAngle = 0.0f;
    vehicle->rollAngle = 0.0f;
    vehicle->pitchAngle = 0.0f;
    vehicle->trickScore = 0;
    vehicle->waterTimer = 1.0f;
    vehicle->invincible = NULL;
    vehicle->turboTimer = 0.0f;
    vehicle->trickTimer = 0.0f;
    vehicle->shownSpeed = 0.0f;
    vehicle->speedSum = 0.0f;
    vehicle->speedCount = 0;
    vehicle->suspension.airTime = 0.0f;
    vehicle->unk_A5C = 0.0f;
    vehicle->stopTimer = 1.0f;
    vehicle->restingTime = 0.0f;
    vehicle->unk_AA4 = 0.0f;
    vehicle->numTrickEvents = 0;
    vehicle->trickFailTimer = 0.0f;
    vehicle->stuntInput = 0;
    vehicle->trailFade = 0.0f;
    vehicle->stuntHoldTime = 0;
    vehicle->freeze = NULL;
    info = &pDriverID[gCarSetup.cars[vehicle->car->selection].carType];
    vehicle->lowering = info->lowering;
    vehicle->stuntRoll = 0;
    vehicle->stuntPitch = 0;
    carType = gCarSetup.cars[vehicle->car->selection].carType;
    if (carType == CAR_TYPE_HOG_EN_ATOR || carType == CAR_TYPE_SPORTICUS || carType == CAR_TYPE_ROAD_CAPTAIN) {
        vehicle->powerups |= VEHICLE_OFF_ROAD;
    }
    vehicle->destroy = Vehicle_Destroy;
    vehicle->update = Vehicle_Simulate;
    vehicle->unk_000 = 0;

    if (init->car->type == ACTOR_PLAYER_CAR || (gFEData.demo && gCarSetup.cars[vehicle->car->selection].flags & CAR_RIVAL)) {
        skid.maxEdges = gSplitScreen ? 100 : 200;
        skid.maxStrips = 8;
        skid.spacing = 0.125f;
        for (i = 0; i < 4; i++) {
            skid.halfWidth = (&vehicle->suspension.wheelHalfWidth.x)[i];
            vehicle->skidMarks[i] = SkidMark_Create(&skid);
        }
    } else {
        skid.maxEdges = 24;
        skid.maxStrips = 4;
        skid.spacing = 0.125f;
        for (i = 0; i < 4; i++) {
            skid.halfWidth = (&vehicle->suspension.wheelHalfWidth.x)[i];
            vehicle->skidMarks[i] = NULL;
        }
    }
    if (init->car->type == ACTOR_PLAYER_CAR || (gFEData.demo && gCarSetup.cars[vehicle->car->selection].flags & CAR_RIVAL)) {
        skid.maxEdges = 100;
        skid.maxStrips = 16;
        skid.spacing = 0.0625f;
        skid.halfWidth = 0.015625f;
        vehicle->extraSkidMark = NULL;
    } else {
        skid.maxEdges = 20;
        skid.maxStrips = 4;
        skid.spacing = 0.0625f;
        skid.halfWidth = 0.015625f;
        vehicle->extraSkidMark = NULL;
    }

    scrape.coneMin = 1.37444687f;
    scrape.coneMax = PI / 2.0f;
    scrape.speedMin = 0.0625f;
    scrape.speedMax = 1.25f;
    scrape.radiusMin = 0.0f;
    scrape.radiusMax = 0.15625f;
    scrape.angleX = 0.0f;
    scrape.angleY = 0.0f;
    scrape.angleZ = 0.0f;
    scrape.turnSpeed = 0.0f;
    scrape.spinX = 0.0f;
    scrape.spinY = 0.0f;
    scrape.spinZ = 0.0f;
    scrape.parent = &vehicle->body->matrix;
    scrape.velocity = &vehicle->body->velocity;
    scrape.angularVelocity = &vehicle->body->spin;
    scrape.poly = vehicle->collision->poly;
    scrape.maxParticles = 100;
    scrape.flags = PARTICLE_OVERWRITE;
    scrape.period = 0.0f;
    scrape.kind = 0;
    scrape.burst = 0;
    scrape.models = NULL;
    scrape.type = 0;
    scrape.dampSpin = 0;
    scrape.unk_50 = 0.625f;
    Vec_SetOrigin(&scrape.position);
    ParticleSystemInit_SetDefaultParticleInfo(&scrape, 0x24);
    vehicle->bottomOutEffect = ParticleSystem_AddParticleSystem(&scrape);

    sparks.coneMin = 0.0f;
    sparks.coneMax = PI;
    sparks.speedMin = 0.0f;
    sparks.speedMax = 0.625f;
    sparks.radiusMin = 0.0f;
    sparks.radiusMax = 0.0625f;
    sparks.angleX = 0.0f;
    sparks.angleY = 0.0f;
    sparks.angleZ = 0.0f;
    sparks.turnSpeed = 0.0f;
    sparks.spinX = 0.0f;
    sparks.spinY = 0.0f;
    sparks.spinZ = 0.0f;
    sparks.parent = &vehicle->body->matrix;
    sparks.velocity = NULL;
    sparks.angularVelocity = NULL;
    sparks.poly = vehicle->collision->poly;
    sparks.maxParticles = 50;
    sparks.flags = PARTICLE_OVERWRITE | PARTICLE_LOCAL_MATRIX;
    sparks.period = 0.0f;
    sparks.kind = 0;
    sparks.burst = 0;
    sparks.models = NULL;
    sparks.type = 0;
    sparks.dampSpin = 0;
    sparks.unk_50 = 0.625f;
    Vec_SetOrigin(&sparks.position);
    ParticleSystemInit_SetDefaultParticleInfo(&sparks, 0x25);
    vehicle->hitEffect = ParticleSystem_AddParticleSystem(&sparks);

    dust.coneMin = 0.0f;
    dust.coneMax = PI;
    dust.speedMin = 0.0f;
    dust.speedMax = 0.625f;
    dust.radiusMin = 0.0f;
    dust.radiusMax = 0.03125f;
    dust.angleX = 0.0f;
    dust.angleY = 0.0f;
    dust.angleZ = 0.0f;
    dust.turnSpeed = 0.0f;
    dust.spinX = 0.0f;
    dust.spinY = 0.0f;
    dust.spinZ = 0.0f;
    dust.parent = &vehicle->body->matrix;
    dust.velocity = &vehicle->body->velocity;
    dust.angularVelocity = &vehicle->body->spin;
    dust.poly = vehicle->collision->poly;
    dust.maxParticles = 200;
    dust.flags = PARTICLE_OVERWRITE;
    dust.period = 0.0f;
    dust.kind = 0;
    dust.burst = 0;
    dust.models = NULL;
    dust.type = 0;
    dust.dampSpin = 0;
    dust.unk_50 = 0.625f;
    Vec_SetOrigin(&dust.position);
    ParticleSystemInit_SetDefaultParticleInfo(&dust, 0x25);
    vehicle->scrapeEffect = ParticleSystem_AddParticleSystem(&dust);

    vehicle->fenceTimer = 0.0f;
    ClearQuad(vehicle->suspension.effectTimers);
    for (i = 0; i < 4; i++) {
        wheel.coneMin = 0.0f;
        wheel.coneMax = PI / 8.0f;
        wheel.parent = &vehicle->suspension.worldWheels[i];
        wheel.velocity = NULL;
        wheel.angularVelocity = NULL;
        wheel.poly = &vehicle->suspension.contactPolys[i];
        wheel.maxParticles = gSplitScreen ? 32 : 100;
        if (i == 2) {
            wheel.flags = PARTICLE_OVERWRITE;
        } else {
            wheel.flags = PARTICLE_OVERWRITE;
        }
        wheel.coneMin = 0.0f;
        wheel.coneMax = PI;
        wheel.speedMin = 0.0f;
        wheel.speedMax = 0.0f;
        wheel.radiusMin = 0.0f;
        wheel.radiusMax = 0.015625f;
        wheel.angleX = 0.0f;
        wheel.angleY = 0.0f;
        wheel.angleZ = 0.0f;
        wheel.turnSpeed = 0.0f;
        wheel.spinX = 0.0f;
        wheel.spinY = 0.0f;
        wheel.spinZ = 0.0f;
        wheel.period = 0.0f;
        wheel.kind = 0;
        wheel.burst = 0;
        wheel.models = NULL;
        wheel.type = 0;
        wheel.dampSpin = 0;
        wheel.unk_50 = 1.875f;
        Vec_SetOrigin(&wheel.position);
        ParticleSystemInit_SetDefaultParticleInfo(&wheel, 0);
        vehicle->suspension.effects[i] = ParticleSystem_AddParticleSystem(&wheel);
    }

    if (init->exhausts) {
        vehicle->numExhausts = init->exhausts->count;
        vehicle->exhaustInfo = init->exhausts->info;
        for (i = 0; i < vehicle->numExhausts; i++) {
            if (init->exhausts->ports[i].hotSpot < 2) {
                Vehicle_InitExhaustPort(vehicle, &init->exhausts->ports[i], &vehicle->exhausts[i]);
            } else {
                Vehicle_InitExhaustPortOnBodyL2(vehicle, &init->exhausts->ports[i], &vehicle->exhausts[i]);
            }
        }
    } else {
        vehicle->numExhausts = 0;
        vehicle->exhaustInfo = NULL;
    }

    trail.startSize = 0.015625f;
    trail.endSize = 0.00937500037f;
    trail.colors[0][0] = 0.1f;
    trail.colors[0][1] = 0.1f;
    trail.colors[0][2] = 0.1f;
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
    trail.matrix = &vehicle->body->matrix;
    CopyQuad(&trail.position, &vehicle->assembly->wideMounts.row[2]);
    vehicle->trails[0] = PyroTrail_Add(&trail);
    vehicle->trails[0]->flags |= TRAIL_STOPPED;
    CopyQuad(&trail.position, &vehicle->assembly->wideMounts.row[3]);
    vehicle->trails[1] = PyroTrail_Add(&trail);
    vehicle->trails[1]->flags |= TRAIL_STOPPED;

    if (!(vehicle->powerups & VEHICLE_FRONT_END)) {
        surface.radiusFunc = SFXSurface_ConstantRadiusFunction;
        surface.radius = 1.5f * vehicle->collision->maxX;
        surface.yawMin = PI / 3.0f;
        surface.yawMax = 2.0f * PI / 3.0f;
        surface.pitchMin = -PI / 2.0f;
        surface.pitchMax = PI / 2.0f;
        surface.columns = 5;
        surface.rows = 19;
        surface.color.x = 0.735f;
        surface.color.y = 0.3675f;
        surface.color.z = 0.0f;
        surface.color.w = 0.5f;
        surface.sideScale = 0.0f;
        surface.endScale = 0.0f;
        surface.unk_54 = 2;
        surface.unk_58 = -1;
        surface.flags = SURFACE_COLORED;
        vehicle->surface = SFXSurface_Create(&surface);
    } else {
        vehicle->surface = NULL;
    }

    vehicle->assembly->update(vehicle, 0.0f, vehicle->assembly);
    Vec_AddTo(&center, &vehicle->body->centerOffset, &vehicle->body->centerShift);
    center.w = 1.0f;
    Mat_Load(&vehicle->body->matrix);
    Vec_TransformLoaded(&vehicle->body->center, &center);
    PhysicalObject_Init((PhysicalObject *)vehicle, 1);
    vehicle->flags |= OBJECT_VEHICLE;
    return vehicle;
}

#ifdef VERSION_RELEASE
f32 Vehicle_PredictHangTime(Vehicle *vehicle)
{
    struct TrkPoly *poly = NULL;
    Vec4 position;
    f32 time;
    f32 total = 0.0f;
    f32 ground;
    f32 speed;
    f32 root;
    f32 first;
    f32 fall;
    s32 i;

    time = 2.0f * vehicle->body->velocity.y / GRAVITY;
    if (time > 0.0f) {
        position.x = vehicle->body->matrix.row[3].x + vehicle->body->velocity.x * time;
        position.z = vehicle->body->matrix.row[3].z + vehicle->body->velocity.z * time;
        position.y = vehicle->body->matrix.row[3].y;
        position.w = 1.0f;
        ground = TrkInfo_GetTerrainInfoFunc(&poly, &position, NULL, "UVehicle.c", 13092);
        if (!poly) {
            goto end;
        }
    } else {
        time = 0.0f;
        position.x = vehicle->body->matrix.row[3].x;
        position.z = vehicle->body->matrix.row[3].z;
        position.y = vehicle->body->matrix.row[3].y;
        position.w = 1.0f;
        ground = TrkInfo_GetTerrainInfoFunc(&poly, &position, NULL, "UVehicle.c", 13092);
    }
    speed = vehicle->body->velocity.y;
    if (speed > 0.0f) {
        speed = -speed;
    }
    for (i = 0; i < 10; i++) {
        root = sqrtf(speed * speed + 2.0f * GRAVITY * (position.y - ground));
        first = (speed + root) / GRAVITY;
        fall = (speed - root) / GRAVITY;
        fall = first <= fall ? fall : first;
        if (fall < 0.0f) {
            break;
        }
        position.x += vehicle->body->velocity.x * fall;
        position.z += vehicle->body->velocity.z * fall;
        /*
         * BUG (release only): The change of height does not include the effect of gravity (GRAVITY * fall * fall /
         * 2). Thus the calculated height is too large, the loop adds more time, and the predicted jump time is too
         * long. A computer car can start a stunt that it has no time to complete.
         */
        position.y += speed * fall;
        position.w = 1.0f;
        speed -= GRAVITY * fall;
        ground = TrkInfo_GetTerrainInfoFunc(&poly, &position, NULL, "UVehicle.c", 13092);
        if (!poly) {
            break;
        }
        if (position.y < ground) {
            break;
        }
        total += fall;
    }
end:
    return 1.12f * time + 0.95f * total;
}
#else
f32 Vehicle_PredictHangTime(Vehicle *vehicle)
{
    TrkPoly *poly = NULL;
    Vec4 position;
    f32 time;
    f32 ground;
    f32 speed;
    f32 root;
    f32 first;
    f32 second;

    time = 2.0f * vehicle->body->velocity.y / GRAVITY;
    /*
     * FIXED BUG (prototype only): The time is negative if the car already goes down. Then the code examines the
     * ground behind the car. After the car goes over an edge, this can be the ground above the edge, and the
     * predicted time is too short. The release uses this calculation only if the time is positive.
     */
    position.x = vehicle->body->matrix.row[3].x + vehicle->body->velocity.x * time;
    position.z = vehicle->body->matrix.row[3].z + vehicle->body->velocity.z * time;
    position.y = vehicle->body->matrix.row[3].y;
    position.w = 1.0f;
    ground = TrkInfo_GetTerrainInfoFunc(&poly, &position, NULL, "UVehicle.c", 9684);
    if (!poly) {
        return time;
    }
    speed = vehicle->body->velocity.y;
    root = sqrtf(speed * speed + 2.0f * GRAVITY * (position.y - ground));
    first = (speed + root) / -GRAVITY;
    second = (speed - root) / -GRAVITY;
    if (position.y < ground) {
        if (first < 0.0f) {
            return time + first;
        }
        return time + second;
    }
    if (first > 0.0f) {
        return time + first;
    }
    return time + second;
}
#endif

#ifdef VERSION_RELEASE
#define FAKE_OBJECT_FLAGS 0x51
#else
#define FAKE_OBJECT_FLAGS 0x11
#endif

void Vehicle_InitModule(void)
{
    SFXSurfaceInit init;

    init.radiusFunc = SFXSurface_ConstantRadiusFunction;
    init.radius = 0.1875f;
    init.yawMin = PI / 3.0f;
    init.yawMax = 2.0f * PI / 3.0f;
    init.pitchMin = 0.0f;
    init.pitchMax = 2.0f * PI;
    init.columns = 5;
    init.rows = 19;
    init.color.x = 0.992f;
    init.color.y = 0.671f;
    init.color.z = 0.21f;
    init.color.w = 0.5f;
    init.sideScale = 0.0f;
    init.endScale = 1.0f;
    init.unk_54 = 2;
    init.unk_58 = -1;
    init.flags = SURFACE_COLORED;
    gpTireGlow = SFXSurface_Create(&init);
    Object_Init(&gsFakeObjectWithSimpleShadowFlags, NULL, FAKE_OBJECT_FLAGS);
}

void Vehicle_CleanupModule(void)
{
    SFXSurface_Destroy(gpTireGlow);
    gpTireGlow = NULL;
}

#ifdef VERSION_RELEASE
void Vehicle_AddSpeedBoost(Vehicle *vehicle, f32 a, f32 excess, f32 boost)
{
    BoxPhysics *body = vehicle->body;
    s32 i;
    f32 room;
    Vec4 push;
    f32 speed;
    f32 limit;
    EngineData *data = vehicle->control.engine.data;

    room = data->gears[ENGINE_GEARS - 1];
    speed = body->localVelocity.z;
    limit = room + excess;
    room = limit - speed;
    boost = boost + room / 2.0f;
    if (boost + speed > limit) {
        /*
         * BUG (release and prototype): The value of room is negative if the car is faster than the limit, for example
         * with turbo at more than 180 mph. Then the boost is negative. A power-up that must make the car faster
         * suddenly slows it down to the limit.
         */
        boost = room;
    }
    Vec_Scale(&push, &vehicle->body->matrix.row[2], boost);
    Vec_Add(&vehicle->body->velocity, &push, &vehicle->body->velocity);
    body = vehicle->body;
    Mat_Load(&body->matrix);
    Vec_InverseRotateLoaded(&body->velocity, &body->localVelocity);
    vehicle->body->speed = sqrtf(vehicle->body->velocity.x * vehicle->body->velocity.x +
                                 vehicle->body->velocity.y * vehicle->body->velocity.y +
                                 vehicle->body->velocity.z * vehicle->body->velocity.z);
    for (i = 3; i > 0; i--) {
        if (!(vehicle->body->speed <= vehicle->control.engine.data->gears[i])) {
            break;
        }
    }
    i++;
    if (vehicle->control.engine.gear < i) {
        vehicle->control.engine.gear = i;
    }
    vehicle->control.engine.ratio = vehicle->control.engine.ratios[vehicle->control.engine.gear];
    vehicle->control.engine.speed = vehicle->control.engine.ratio *
                                    (60.0f * (vehicle->body->speed / vehicle->suspension.wheelRadius.z) / (2.0f * PI));
    if (vehicle->control.engine.speed > vehicle->control.engine.data->maxSpeed) {
        vehicle->control.engine.speed = vehicle->control.engine.data->maxSpeed;
    }
    vehicle->control.engine.smoothSpeed = vehicle->control.engine.speed;
    vehicle->control.engine.unk_0D8 = vehicle->control.engine.speed * vehicle->control.engine.unk_0D4;
}
#else
void Vehicle_AddSpeedBoost(Vehicle *vehicle, f32 a, f32 excess, f32 boost)
{
    BoxPhysics *body = vehicle->body;
    f32 room;
    Vec4 push;
    f32 speed;
    f32 amount;
    f32 limit;
    EngineData *data = vehicle->control.engine.data;

    room = data->gears[ENGINE_GEARS - 1];
    speed = body->localVelocity.z;
    limit = room + excess;
    room = limit - speed;
    amount = boost + room / 2.0f;
    if (amount + speed > limit) {
        amount = room;
    }
    Vec_Scale(&push, &vehicle->body->matrix.row[2], amount);
    Vec_Add(&vehicle->body->velocity, &push, &vehicle->body->velocity);
}
#endif

void Powerup_Activate(CarActor *car, s32 kind)
{
    s32 i;
    InvincibleSFXInit invincible;
    s32 son;
    s32 index;
    ShockwaveInit wave;
    s32 m;
    Object3D *model;
    s32 k;
    OL_Element *element;
    s32 j;

    switch (kind) {
    case POWERUP_INVINCIBLE:
        if (!car->car->invincible) {
            invincible.flags = 0;
            invincible.matrix = &car->car->body->matrix;
            invincible.box = &car->car->collision->middle;
            invincible.count = 3;
            invincible.red = 0.5f;
            invincible.green = 0.3f;
            invincible.blue = 0.0f;
            invincible.width = 0.021875f;
            car->car->invincible = INVINCIBLE_CREATE(&invincible);
        }
        car->car->powerups |= VEHICLE_POWERUP_INVINCIBLE;
        car->car->flags |= OBJECT_HEAVY;
        break;
    case POWERUP_TIRES:
        car->car->powerups |= VEHICLE_POWERUP_TIRES;
        break;
    case POWERUP_ICE:
        car->car->freeze = SFX_CreateFreeze(&car->car->body->matrix);
        car->car->freezeTimer = 3.0f;
        car->car->powerups |= VEHICLE_POWERUP_FREEZE;
        model = car->car->assembly->body->model;
        for (i = 0; i < OBJECT3D_LODS; i++) {
            element = model->lods[i];
            if (element) {
                for (son = element->header->numSons; son > 0; son--) {
                    index = son - 1;
                    OL_vForceElementAndSonsTexturing(element->sons[index], 0);
                }
            }
        }
        car->car->assembly->body->flags |= 8;
        break;
    case POWERUP_SPIN:
        for (j = 0; j < 4; j++) {
            if (car->car->skidMarks[j]) {
                car->car->skidMarks[j]->flags |= 1;
                car->car->skidMarks[j]->opacity = 1.0f;
            }
        }
        car->car->powerups |= VEHICLE_POWERUP_GRIP;
        if (car->car->suspension.wheelsOnGround) {
            car->car->body->spin.y = Misc_RandFunc() & 1 ? PI / 2.0f : -PI / 2.0f;
            car->car->recovery = -1.0f;
            car->car->powerups |= VEHICLE_POWERUP_SPIN;
            car->car->flags |= OBJECT_LOOSE;
        }
        break;
    case POWERUP_TURBO:
        car->car->powerups |= VEHICLE_POWERUP_TURBO;
        car->car->turbo = 1.0f;
        if (gCarSetup.cars[car->car->car->selection].carType == CAR_TYPE_REDNECK_ROCKET ||
            car->car->control.engine.type == 1) {
            for (k = 0; k < car->car->numExhausts; k++) {
                if (car->car->exhausts[k].effects[1]) {
                    Mem_cpy(&car->car->exhausts[k].effects[1]->info, &gParticleInfo[0x1D], sizeof(ParticleInfo));
                }
            }
        }
        break;
    case POWERUP_GRENADE:
        car->car->powerups |= VEHICLE_POWERUP_GRENADE;
        for (m = 0; m < car->car->numExhausts; m++) {
            if (car->car->exhausts[m].effects[0]) {
                car->car->exhausts[m].effects[0]->timer = 0.036f;
                car->car->exhausts[m].effects[0]->period = 0.036f;
                car->car->exhausts[m].effects[0]->kind = 0x3D;
                car->car->exhausts[m].effects[0]->burst = 2;
            }
        }
        break;
    case POWERUP_SHOCKWAVE:
        wave.flags = 3;
        wave.vehicle = car->vehicle;
        wave.number = car->number;
#ifdef VERSION_RELEASE
        wave.team = car->team;
#endif
        Vec_SetOrigin(&wave.position);
        wave.force = 2.0f;
        wave.unk_24 = -1;
        wave.width = 0.375f;
        wave.radius = 0.375f;
        wave.speed = WAVE_SPEED;
        wave.height = 0.1875f;
        wave.heightSpeed = 0.0f;
        wave.maxRadius = WAVE_RADIUS;
        wave.red = 0.5f;
        wave.green = 0.5f;
        wave.blue = 0.7f;
        wave.alpha = 0.5f;
        Shockwave_Add(&wave);
#ifdef VERSION_RELEASE
        {
            f32 a = 0.5f;
            f32 boost = 1.877332f;

            Vehicle_AddSpeedBoost(car->car, a, 0.0f, boost);
        }
#else
        Vehicle_AddSpeedBoost(car->car, 0.5f, 0.0f, 1.877332f);
#endif
        break;
    case POWERUP_1:
        car->car->powerups |= VEHICLE_POWERUP_3;
        car->car->flags |= OBJECT_HEAVY;
        Vehicle_AddSpeedBoost(car->car, 0.5f, 0.0f, 1.877332f);
        break;
    }
}

void Powerup_Deactivate(CarActor *car, s32 which)
{
    s32 son;
    s32 m;
    s32 i;
    Object3D *model;
    s32 k;
    s32 index;
    OL_Element *element;
    s32 j;

    if (which & (1 << POWERUP_TIRES)) {
        car->car->powerups &= ~VEHICLE_POWERUP_TIRES;
    }
    if (which & (1 << POWERUP_1)) {
        car->car->powerups &= ~VEHICLE_POWERUP_3;
        /*
         * BUG (release and prototype): POWERUP_1 and POWERUP_INVINCIBLE use the same OBJECT_HEAVY flag. If the two
         * are active, the end of one clears the flag for the other. The other power-up continues, but collisions no
         * longer use the heavy mass of the car.
         */
        car->car->flags &= ~OBJECT_HEAVY;
    }
    if (which & (1 << POWERUP_ICE)) {
        if (car->car->freeze) {
            car->car->freeze->flags |= PARTICLE_DESTROY;
        }
        car->car->freeze = NULL;
        car->car->powerups &= ~VEHICLE_POWERUP_FREEZE;
        model = car->car->assembly->body->model;
        for (i = 0; i < OBJECT3D_LODS; i++, model = (Object3D *)((u8 *)model + 4)) {
            element = model->lods[0];
            if (element) {
                for (son = element->header->numSons; son > 0; son--) {
                    index = son - 1;
                    OL_vForceElementAndSonsTexturing(element->sons[index], 1);
                }
            }
        }
        car->car->assembly->body->flags &= ~8;
    }
    if (which & (1 << POWERUP_SPIN)) {
        for (j = 0; j < 4; j++) {
            if (car->car->skidMarks[j]) {
                car->car->skidMarks[j]->flags &= ~1;
                car->car->skidMarks[j]->opacity = 0.5f;
            }
        }
        car->car->powerups &= ~VEHICLE_POWERUP_GRIP;
    }
    if (which & (1 << POWERUP_TURBO)) {
        car->car->powerups &= ~VEHICLE_POWERUP_TURBO;
        car->car->turbo = 0.0f;
        if (gCarSetup.cars[car->car->car->selection].carType == CAR_TYPE_REDNECK_ROCKET ||
            car->car->control.engine.type == 1) {
            for (k = 0; k < car->car->numExhausts; k++) {
                if (car->car->exhausts[k].effects[1]) {
                    Mem_cpy(&car->car->exhausts[k].effects[1]->info, &gParticleInfo[0x37], sizeof(ParticleInfo));
                }
            }
        }
    }
    if (which & (1 << POWERUP_GRENADE)) {
        car->car->powerups &= ~VEHICLE_POWERUP_GRENADE;
        for (m = 0; m < car->car->numExhausts; m++) {
            car->car->exhausts[m].effects[0]->period = 0.0f;
        }
    }
    if (which & (1 << POWERUP_INVINCIBLE)) {
        car->car->powerups &= ~VEHICLE_POWERUP_INVINCIBLE;
        car->car->flags &= ~OBJECT_HEAVY;
        if (car->car->invincible) {
#ifdef VERSION_RELEASE
            InvincibleSFX_Destroy(car->car->invincible);
#else
            car->car->invincible->flags |= INVINCIBLE_DEAD;
#endif
            car->car->invincible = NULL;
        }
    }
}

#ifdef VERSION_RELEASE
STATIC Vehicle *Powerup_Grenade_CalcInitialConditions(Vehicle *vehicle, Vec4 *velocity, Vec4 *from, Vec4 *to,
                                                      f32 speed, f32 time, f32 lead)
{
    TrkPoly *poly = NULL;
    f32 otherX;
    f32 dy;
    f32 x;
    f32 z;
    f32 dx;
    f32 forwardX;
    f32 forwardZ;
    f32 dz;
    f32 otherY;
    f32 otherZ;
    f32 square;
    f32 toX;
    f32 toZ;
    f32 toY;
    f32 inverse;
    f32 distance;
    f32 dot;
    Vehicle *target = NULL;
    Vehicle *other;
    BoxPhysics *body;
    s32 i;

    inverse = 1.0f / time;
    x = vehicle->body->matrix.row[3].x;
    z = vehicle->body->matrix.row[3].z;
    forwardX = vehicle->body->matrix.row[2].x;
    forwardZ = vehicle->body->matrix.row[2].z;
    from->x = x;
    from->y = 0.3125f + vehicle->body->matrix.row[3].y;
    speed = 25.0f;
    from->z = z;
    from->w = 1.0f;
    toX = x;
    toY = vehicle->body->matrix.row[3].y;
    toZ = z;
    for (i = 0; i < gNumCarsInRace; i++) {
        other = gCarList[i]->car;
        if (vehicle != other && vehicle->car->team != other->car->team) {
            otherX = other->body->matrix.row[3].x;
            otherY = other->body->matrix.row[3].y;
            otherZ = other->body->matrix.row[3].z;
            dx = otherX - toX;
            dy = otherY - toY;
            dz = otherZ - toZ;
            square = dx * dx + dz * dz;
            distance = sqrtf(square);
            if (!(distance < 0.01f)) {
                dx = dx / distance;
                dz = dz / distance;
                dot = forwardX * dx + forwardZ * dz;
                if (dot <= 0.0f) {
                    continue;
                }
            }
            dy = dy * dy;
            distance = sqrtf(square + 2.0f * dy);
            if (distance < speed) {
                speed = distance;
                target = other;
            }
        }
    }
    if (target) {
        body = target->body;
        /*
         * PROBABLE BUG (release and prototype): The code always predicts the target position 1 second later, and not
         * after the flight time. This is correct for a grenade, but the junk flies for only 0.5 seconds. Thus the
         * junk lands too far in front of a target that moves.
         */
        Vec_AddScaledTo(to, &body->matrix.row[3], &body->velocity, 1.0f);
        Vec_AddScaled(to, &target->car->direction, to, lead);
        to->y = target->collision->ground;
    } else {
        body = vehicle->body;
        toX = x + 0.5f * (25.0f * forwardX);
        toZ = z + 0.5f * (25.0f * forwardZ);
        toX += vehicle->body->velocity.x * time;
        toZ += vehicle->body->velocity.z * time;
        to->x = toX;
        to->z = toZ;
        to->y = 0.0f;
        to->w = 1.0f;
        to->y = TrkInfo_GetTerrainInfoFunc(&poly, to, NULL, "UVehicle.c", 10040);
        if (!poly) {
            to->y = vehicle->body->matrix.row[3].y;
        }
    }
    dx = to->x - x;
    dz = to->z - z;
    velocity->x = dx * inverse;
    velocity->z = dz * inverse;
    velocity->y = inverse * (to->y - from->y + GRAVITY / 2.0f * time * time);
    velocity->w = 0.0f;
    return target;
}
#else
STATIC Vehicle *Powerup_Grenade_CalcInitialConditions(Vehicle *vehicle, Vec4 *velocity, Vec4 *from, Vec4 *to,
                                                      f32 speed, f32 time)
{
    Vehicle *other;
    f32 forwardX;
    BoxPhysics *body;
    f32 x;
    f32 forwardZ;
    f32 dx;
    f32 reach;
    f32 dz;
    s32 i;
    f32 toX;
    f32 toZ;
    f32 radius;
    f32 otherX;
    f32 z;
    f32 inverse;
    f32 otherZ;
    TrkPoly *poly = NULL;
    Vehicle *target = NULL;

    if (speed < 0.0f) {
        speed = 0.0f;
    }
    reach = 8.875f * speed + 3.625f;
    radius = 2.9375f + 7.6875f * speed;
    inverse = 1.0f / time;
    forwardX = vehicle->body->matrix.row[2].x;
    forwardZ = vehicle->body->matrix.row[2].z;
    x = vehicle->body->matrix.row[3].x;
    z = vehicle->body->matrix.row[3].z;
    from->x = x;
    from->y = 0.3125f + vehicle->body->matrix.row[3].y;
    toX = x + forwardX * reach;
    from->z = z;
    from->w = 1.0f;
    toZ = z + forwardZ * reach;
    for (i = 0; i < gNumCarsInRace; i++) {
        other = gCarList[i]->car;
        if (vehicle != other) {
            otherZ = other->body->matrix.row[3].z;
            otherX = other->body->matrix.row[3].x;
            dx = otherX - toX;
            dz = otherZ - toZ;
            if (sqrtf(dx * dx + dz * dz) < radius) {
                target = other;
            }
        }
    }
    if (target) {
        body = target->body;
        Vec_AddScaledTo(to, &body->matrix.row[3], &body->velocity, 1.0f);
        to->y = target->collision->ground;
    } else {
        toX += vehicle->body->velocity.x * time;
        toZ += vehicle->body->velocity.z * time;
        to->x = toX;
        to->z = toZ;
        to->y = 0.0f;
        to->w = 1.0f;
        to->y = TrkInfo_GetTerrainInfoFunc(&poly, to, NULL, "UVehicle.c", 10040);
        if (!poly) {
            to->y = vehicle->body->matrix.row[3].y;
        }
    }
    dx = to->x - x;
    dz = to->z - z;
    velocity->x = dx * inverse;
    velocity->z = dz * inverse;
    velocity->y = inverse * (to->y - from->y + GRAVITY / 2.0f * time * time);
    velocity->w = 0.0f;
    return target;
}
#endif

void Powerup_CreateJunkInTrunk(Vehicle *vehicle, f32 speed)
{
    Vec4 position;
    Vec4 velocity;
    TumblerInit info;
    Vec4 target;
    BoxPhysics *body;
    Object3D *model = *(Object3D **)Resources_Get(TAG_O3D, 0x1390);

    if (speed > 0.0f) {
#ifdef VERSION_RELEASE
        Powerup_Grenade_CalcInitialConditions(vehicle, &velocity, &position, &target, speed, 0.5f, 0.0f);
#else
        Powerup_Grenade_CalcInitialConditions(vehicle, &velocity, &position, &target, speed, 0.5f);
#endif
    } else {
        Vec_Scale(&position, &vehicle->body->matrix.row[2], vehicle->collision->minZ - 0.125f);
        Vec_Scale(&velocity, &vehicle->body->matrix.row[1], vehicle->collision->maxY);
        Vec_Add(&position, &position, &vehicle->body->matrix.row[3]);
        Vec_Add(&position, &position, &velocity);
        body = vehicle->body;
        Vec_Scale3(&velocity, &body->velocity, 0.5f);
    }
    info.shape = TUMBLER_BOX;
    info.unk_30.x = 1.0f;
    info.unk_30.y = 1.0f;
    info.unk_30.z = 1.0f;
    info.unk_30.w = 0.0f;
    info.gravity = GRAVITY / 2.0f;
    info.bounce = 0.25f;
    info.friction = 0.75f;
    info.lifetime = 60.0f;
    info.mass = 453.41483f;
    info.tumblerFlags = 0;
#ifdef VERSION_RELEASE
    Tumbler_CreateFragmentedActors(&gsFakeObjectWithSimpleShadowFlags, model, &position, &velocity, 11, (Actor *)vehicle->car);
#else
    Tumbler_CreateFragmentedActors(&gsFakeObjectWithSimpleShadowFlags, model, &position, &velocity, 3);
#endif
}

STATIC void Grenade_Simulate(Tumbler *grenade, f32 dt)
{
    GrenadeState *state = grenade->state;

    if (state && state->timer > 0.0f) {
        state->timer -= dt;
        if (state->timer < 0.0f) {
            state->timer = 0.0f;
        }
    }
    Tumbler_Simulate(grenade, dt);
}

STATIC void Grenade_Render(void *grenade)
{
    TumblerAssembly_Render(grenade);
}

void Powerup_ThrowGrenade(Vehicle *vehicle, s32 kind, s32 model, f32 speed)
{
    Vec4 position;
    Vec4 velocity;
    Vec4 target;
    PyroTrailInit trail;
    Object3D *object;
    TrkPoly *poly = NULL;
    GroundActor *grenade;
    CarActor *car;
    s32 i;
    s32 player;

    object = *(Object3D **)Resources_Get(TAG_O3D, model);
#ifdef VERSION_RELEASE
    Powerup_Grenade_CalcInitialConditions(vehicle, &velocity, &position, &target, speed, 1.0f, 3.125f);
#else
    Powerup_Grenade_CalcInitialConditions(vehicle, &velocity, &position, &target, speed, 1.0f);
#endif
    TrkInfo_GetTerrainInfoFunc(&poly, &position, NULL, "UVehicle.c", 10266);
    if (poly) {
        grenade = Tumbler_CreateActor(&gsFakeObjectWithSimpleShadowFlags, object, &position, &velocity, 4, 0, 0);
        if (grenade) {
            if (kind == POWERUP_GRENADE) {
                TUMBLER(grenade)->tumblerFlags |= TUMBLER_BOMB;
            } else if (kind == POWERUP_SPIN) {
                TUMBLER(grenade)->tumblerFlags |= TUMBLER_SPIN;
            } else if (kind == POWERUP_ICE) {
                TUMBLER(grenade)->tumblerFlags |= TUMBLER_ICE;
            }
            TUMBLER(grenade)->time = gSimuTick;
            TUMBLER(grenade)->owner = (Actor *)vehicle->car;
            grenade->groundFlags |= 6;
            TUMBLER(grenade)->simulate = (u8 (*)(Tumbler *, f32))Grenade_Simulate;
            TUMBLER(grenade)->assembly->render = (void (*)(TumblerAssembly *))Grenade_Render;
#ifdef VERSION_RELEASE
            TUMBLER(grenade)->body->maxSpeed = 45.05597f;
#endif
            TUMBLER(grenade)->state = NULL;
            if (kind == POWERUP_ICE) {
                grenade->freeze = SFX_CreateFreeze(ACTOR_OBJECT(grenade));
                grenade->trail = NULL;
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
                trail.matrix = ACTOR_OBJECT(grenade);
                Vec_SetOrigin(&trail.position);
                grenade->trail = PyroTrail_Add(&trail);
                grenade->freeze = NULL;
            }
            if (gGlobalsBuffer->replay) {
                car = vehicle->car;
                if (car && car->type == ACTOR_PLAYER_CAR) {
                    player = car->driver->number;
                    for (i = 0; i < gInterestingEventCounter[player]; i++) {
                        if (gSimuTick == gInterestingEvent[player][i]) {
                            CameraDummyTarget_Set(player, grenade, 2.0f);
                        }
                    }
                }
            }
        }
    }
}

void Powerup_Explosion(Vec4 *position, Actor *actor, f32 force, f32 maxRadius)
{
    ShockwaveInit wave;
    ParticleSystemInit init;
    ParticleSystem *system;

    wave.flags = SHOCKWAVE_FLAG_0 | SHOCKWAVE_ON_GROUND;
    wave.vehicle = NULL;
    wave.number = actor ? actor->number : (u16)0xFFFF;
#ifdef VERSION_RELEASE
    wave.team = actor ? actor->team : (u8)0xFF;
#endif
    wave.force = force;
    CopyQuad(&wave.position, position);
    wave.unk_24 = -1;
    wave.width = 0.75f;
    wave.radius = wave.width / 2.0f;
    wave.speed = MPH(200.0f);
    wave.height = 0.375f;
    wave.heightSpeed = -0.375f;
    wave.maxRadius = maxRadius;
    wave.red = 0.5f;
    wave.green = 0.3f;
    wave.blue = 0.0f;
    wave.alpha = 0.6f;
    Shockwave_Add(&wave);
    ParticleSystemInit_SetupExplosionBehavior(&init, 0x31, 20, 13.125f, 0.0f);
    CopyQuad(&init.position, position);
    system = ParticleSystem_AddParticleSystem(&init);
    if (system) {
        ParticleSystem_AddBurst(system, -1, &init.position, 0, 20);
    }
#ifdef VERSION_RELEASE
    maxRadius = 1.0f;
    UAudio_AddSampleSound(0x2B, position, 1.5f, maxRadius);
#else
    {
        f32 volume = 1.0f;

        UAudio_AddSampleSound(0x2B, position, volume, 1.0f);
    }
#endif
}

GLOBAL(u8 gsTerrainProperties[0xF0]);
GLOBAL(u8 gTrailColors[0x24]);
GLOBAL(void *gpTireGlow);
GLOBAL(u8 gsSideSlipTurningCoef[0x4]);
GLOBAL(u8 gFrontEndCarPosition[0x20]);
GLOBAL(f32 gTotalTime);
GLOBAL(VehicleObject gsFakeObjectWithSimpleShadowFlags);
GLOBAL(f32 gsTotalSimTime);
