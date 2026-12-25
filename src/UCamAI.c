/*
 * This file controls the cameras that follow the cars. The types of camera are the follower,
 * cockpit, mounted, flyer, helicopter and zone cameras. Each player has one list of cameras
 * for the race and one list for the replay. The file selects the active camera from the
 * buttons of the player, the camera zones on the track and the replay mode. It keeps the
 * camera above the ground and inside the fences. It also calculates the blur of the picture
 * and, in the prototype only, controls a free camera that the first controller moves.
 */

#include "types.h"
#include "ucirc.h"
#include "vu0cross.h"
#include "ukernel.h"
#include "umath.h"
#include "llinput.h"
#include "uactcar.h"
#include "umisc.h"
#include "uphyobj.h"
#include "fe_utils.h"
#include "urace.h"
#include "ucamera.h"
#include "vu0extra.h"
#include "ucollide.h"
#include "utrkinfo.h"
#include "uaudio.h"

typedef struct {
    CameraAI *cameras[10];
    s32 count;
    s32 current;
} AICameraList;

typedef struct CameraZone {
    struct CameraZone *next;
    u16 id;
    u8 unk_06[0xA];
    Vec4 position;
    f32 halfWidth;
    f32 halfLength;
    u8 unk_28[8];
    Vec4 offset;
    f32 pitch;
    f32 yaw;
    f32 fov;
    f32 blur;
    s16 linkID;
    u8 unk_52[2];
    struct CameraZone *link;
    f32 time;
    u32 cameras;
    s16 priority;
    u8 unk_62[2];
    s32 flags;
    u8 unk_68[8];
} CameraZone;
ASSERT_SIZE(CameraZone, 0x70);

#define CAMERA_ZONE_AIM    0x1
#define CAMERA_ZONE_ZOOM   0x2
#define CAMERA_ZONE_FINISH 0x4
#define CAMERA_ZONE_LINKED 0x80000000

typedef struct {
    CAMERA_AI_FIELDS
    CameraZone *zone;
    CameraZone *link;
#ifdef VERSION_RELEASE
    u8 unk_08C[4];
#else
    u8 unk_088[8];
#endif
    Vec4 center;
    f32 pitch;
    f32 yaw;
    f32 pitchSpeed;
    f32 yawSpeed;
    f32 fovSpeed;
    u8 unk_0B4[0xC];
    Vec4 way;
    f32 speed;
    f32 length;
    f32 moved;
    u8 unk_0DC[4];
    Vec4 position;
    Vec4 start;
    f32 targetDistance;
    s32 zoneFlags;
    u8 unk_108[8];
} ZoneCameraAI;
ASSERT_SIZE(ZoneCameraAI, 0x110);

#define ZONE_CAMERA_PLACE 0x10000

typedef struct {
    CAMERA_AI_FIELDS
    Physics *body;
    VehicleCollision *collision;
    f32 height;
    f32 baseHeight;
    u8 unk_90[4];
    f32 unk_94;
    f32 minDistance;
    f32 maxDistance;
    s32 inFront;
    f32 endTimer;
    f32 heightTimer;
    f32 yaw;
    f32 pitch;
    f32 yawSpeed;
    f32 pitchSpeed;
    f32 push;
    f32 pushTimer;
    s32 pushing;
    f32 distance;
    f32 distanceSpeed;
    f32 distanceTimer;
    s32 flyerFlags;
    f32 farForce;
    f32 farDamping;
    f32 nearForce;
    f32 nearDamping;
    f32 turnForce;
    f32 stillForce;
    f32 heightDamping;
    f32 lift;
#ifdef VERSION_RELEASE
    u8 unk_FC[4];
#else
    u8 unk_F8[8];
#endif
} FlyerCameraAI;
ASSERT_SIZE(FlyerCameraAI, 0x100);

#define FLYER_START  0x01
#define FLYER_JOINED 0x02
#define FLYER_CLOSE  0x04
#define FLYER_STAY   0x08
#define FLYER_LEFT   0x10

typedef struct {
    CAMERA_AI_FIELDS
    Vec4 offsets[2];
    Mat44 matrices[2];
    s32 wheels[2];
    s32 numWatchPoints;
    s32 watchPoint;
    s32 onWheel;
    u8 unk_134[0xC];
} WatchCameraAI;
#ifdef VERSION_RELEASE
ASSERT_SIZE(WatchCameraAI, 0x150);
#else
ASSERT_SIZE(WatchCameraAI, 0x140);
#endif

typedef struct {
    CAMERA_AI_FIELDS
    Vec4 speed;
    f32 distance;
    f32 back;
    f32 up;
    f32 lookUp;
    f32 carBack;
    f32 carUp;
    f32 carLookUp;
    f32 stiffness;
    f32 damping;
    u16 axis;
    u16 followFlags;
    f32 strength;
    u8 unk_BC[4];
} FollowerCameraAI;
#ifdef VERSION_RELEASE
ASSERT_SIZE(FollowerCameraAI, 0xD0);
#else
ASSERT_SIZE(FollowerCameraAI, 0xC0);
#endif

typedef struct {
    CAMERA_AI_FIELDS
    f32 radius;
    f32 angle;
    f32 unk_88;
    f32 speed;
} HelicopterCameraAI;
#ifdef VERSION_RELEASE
ASSERT_SIZE(HelicopterCameraAI, 0xA0);
#else
ASSERT_SIZE(HelicopterCameraAI, 0x90);
#endif

typedef struct {
    f32 fov;
    f32 blurX;
    s32 unk_08;
    f32 blurZ;
    s32 unk_10;
    s32 target;
    s32 flags;
} CameraAIInit;

typedef struct {
    CameraAIInit base;
    s32 zoneFlags;
} ZoneCameraInit;

typedef struct {
    CameraAIInit base;
    f32 minDistance;
    f32 maxDistance;
    s32 flyerFlags;
    f32 height;
    f32 unk_2C;
    f32 farForce;
    f32 farDamping;
    f32 nearForce;
    f32 nearDamping;
    f32 turnForce;
    f32 stillForce;
    f32 heightDamping;
    f32 lift;
} FlyerCameraInit;

typedef struct {
    CameraAIInit base;
    Vec4 offsets[2];
    f32 a[2];
    f32 b[2];
    f32 c[2];
    s32 wheels[2];
    s32 numWatchPoints;
    s32 onWheel;
} WatchCameraInit;

typedef struct {
    CameraAIInit base;
    f32 back;
    f32 up;
    f32 lookUp;
    f32 stiffness;
    f32 damping;
    u16 axis;
    u16 followFlags;
} FollowerCameraInit;

typedef struct {
    CameraAIInit base;
    f32 radius;
    f32 angle;
    f32 unk_24;
    f32 speed;
} HelicopterCameraInit;

typedef struct {
    Vec4 force;
    Vec4 normal;
    s16 hit;
    u8 unk_22;
    u8 kind;
    f32 depth;
    f32 speed;
    s32 flags;
    u8 unk_30[0x20];
} FenceContact;

typedef struct {
    Actor *actor;
    PhysicalObject *object;
    Actor *saved;
    f32 time;
#ifdef VERSION_RELEASE
    f32 resetTime;
#endif
} CameraDummyTarget;

extern s32 gbFinishLineCameraSelected[2];
extern s32 gReplayMode[2];
extern CameraZone *gpCurrentZone[2];
extern s32 giSavedCamera[2];
#ifdef VERSION_RELEASE
extern s32 giSavedReplayCamera[2];
extern CarActor *gCarList[8];
extern s32 gNumCarsInRace;
extern u8 gGameStatus;
extern s32 gNumPlayers;
#define REPLAY_SAVED_CAMERA           giSavedReplayCamera
#define COCKPIT_SOUND_CHANNEL(player) -1
#define IS_REPLAY_OVER()              (gGameStatus == 13)
#else
#define REPLAY_SAVED_CAMERA           giSavedCamera
#define COCKPIT_SOUND_CHANNEL(player) (player)
#define IS_REPLAY_OVER()              0
#endif
extern AICameraList gReplayCameraAIList[2];
extern AICameraList gPlayerCameraAIList[2];
extern CameraZone *gpCameraZoneList;
extern CameraZone *gpFinishLineZone;
extern CameraDummyTarget gDummyCameraTarget[2];
extern CameraTarget gCameraTarget[2];
extern Camera *gpPlayerCamera[2];
extern u8 gSpyCameraOn;
extern f32 gCeilingMax[16];
extern s32 gNumPlayerView;
extern s32 gSimuTick;
extern s32 gFrameIndex;
extern CarActor *gLocalPlayers[2];
extern UserKeys gUserKeysArray[2];
extern Variables *gGlobalsBuffer;
extern AINetwork *gAICarNetwork;
extern u8 *LT_spCurrentLightTrailMgr_g;

#ifdef VERSION_RELEASE
void Collide_CollideBBoxWithFences(FenceContact *contact, TrkFenceHit *fences, s32 count, Vec4 *position, Vec4 *last,
                                   Vec4 *velocity, Vec4 *middle, f32 ground);
s32 TrkInfo_CollideWithMultipleFencesFunc(Vec4 *from, Vec4 *to, TrkFence **fence, Vec4 *normal);
#else
void Collide_CollideBBoxWithFences(FenceContact *contact, TrkFenceHit *fences, s32 count, Vec4 *position, Vec4 *velocity,
                                   Vec4 *middle, f32 ground);
#endif
void Interface_GetNearestValidTerrainInfo(TrkPoly **poly, Vec4 *position, f32 *height, Vec4 *normal);
#ifdef VERSION_RELEASE
void PhysicsInterface_FenceTestFunc(Vec4 *from, Vec4 *to, Vec4 *normal, Vec4 *point, Vec4 *unknown, s32 *hit);
#define PhysicsInterface_FenceTestFunc(from, to, normal, a, b, kind, file, line) \
    (PhysicsInterface_FenceTestFunc)(from, to, normal, a, b, kind)
#else
void PhysicsInterface_FenceTestFunc(Vec4 *from, Vec4 *to, Vec4 *normal, Vec4 *point, Vec4 *unknown, s32 *hit,
                                    const char *file, s32 line);
#endif
void Collider_RegainWorldPosition(s32 unknown, VehicleCollision *collision, Physics *body);
#ifdef VERSION_RELEASE
s32 PhysicsInterface_GetTrackDirection(Vec4 *position, Vec4 *direction);
#endif
VehicleCollision *VectorClusterCollider_Create(VectorClusterColliderInit *init);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
void BL_vAddBluringSpriteToViewport(s32 buffer, s32 unknown, f32 x, f32 z);

STATIC void CameraDummyTarget_InitModule(void);
void CameraDummyTarget_Reset(s32 player);
void CameraAI_SetVehicleTarget(s32 player, Actor *actor);
STATIC void CameraAI_Init(CameraAI *ai, s32 player);
void CameraAI_SetZoneCamera(s32 player, CameraZone *zone);
STATIC s32 CameraAI_GetIdealMatrix(FollowerCameraAI *ai, s32 player, Mat44 *matrix);
void ReplayAICameraList_Set(s32 player, s32 camera);
STATIC void CameraZone_LinkCameras(void);
CameraAI *AICamera_GetAICamera(s32 player);
s32 CameraAI_CheckForZoneChange(s32 player, Vehicle *vehicle);
void CameraAI_Update(CameraAI *ai, s32 player, f32 dt);
void ReplayCamera_SelectRandomCamera(s32 player, u32 cameras);

STATIC void CameraAI_InitZoneCamera(ZoneCameraAI *ai, s32 player);
STATIC void CameraAI_SimulateZoneCamera(ZoneCameraAI *ai, s32 player, f32 dt);
STATIC void CameraAI_SimulateCockpitCamera(CameraAI *ai, s32 player, f32 dt);
STATIC void CameraAI_InitFlyerCamera(FlyerCameraAI *ai, s32 player);
STATIC void CameraAI_SimulateFlyerCamera(FlyerCameraAI *ai, s32 player, f32 dt);
STATIC void CameraAI_SimulateMountedWatchCamera(WatchCameraAI *ai, s32 player, f32 dt);
STATIC void CameraAI_SimulateFollower(FollowerCameraAI *ai, s32 player, f32 dt);
STATIC void CameraAI_SimulateHelicopterCamera(HelicopterCameraAI *ai, s32 player, f32 dt);
STATIC void PlayerAICameraList_Update(s32 player, f32 dt);
STATIC void ReplayAICameraList_Update(s32 player, f32 dt);
#ifndef VERSION_RELEASE
STATIC void AICamera_UpdateSpyCamera(s32 player);
#endif

#ifdef __MWERKS__
static inline void Mat_Copy33(void *d, const void *s)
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
static inline void Mat_Copy33(void *d, const void *s)
{
    CopyQuad(d, s);
    CopyQuad((u8 *)d + 0x10, (const u8 *)s + 0x10);
    CopyQuad((u8 *)d + 0x20, (const u8 *)s + 0x20);
}
#endif

#ifdef __MWERKS__
static inline void Vec_AddScaledInto(const void *a, const void *b, f32 s, void *d)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vaddax.xyzw ACC, vf9, vf0x
        vmaddx.xyzw vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_AddScaledInto(const void *a, const void *b, f32 s, void *d)
{
    Vec_AddScaledTo(d, a, b, s);
}
#endif

#define VEC_NORMALIZE_SAFELY(v, length) \
    length = Vec_Length(&v); \
    if (length > 1e-6f) { \
        Vec_Scale(&v, &v, 1.0f / length); \
    }

#define CAMERA_FIND_TERRAIN(ai, line) \
    (ai)->camera->ground = TrkInfo_GetTerrainInfoFunc(&(ai)->camera->terrain, &(ai)->camera->CAMERA_MATRIX.row[3], \
                                                      &(ai)->camera->normal, "UCamAI.c", line); \
    if (!(ai)->camera->terrain) { \
        Interface_GetNearestValidTerrainInfo(&(ai)->camera->terrain, &(ai)->camera->CAMERA_MATRIX.row[3], \
                                             &(ai)->camera->ground, &(ai)->camera->normal); \
    }

#define ZONE_CAMERA_FIND_OTHER_TERRAIN(ai, line1, line2, line3) \
    if (!(ai)->camera->terrain) { \
        node = ActCar_FindNearestPoint(&(ai)->position, 1); \
        if (node >= 0) { \
            AINode *point = &gAICarNetwork->nodes[node]; \
            position.x = point->x; \
            position.y = point->y; \
            position.z = point->z; \
            position.w = 1.0f; \
            (ai)->camera->ground = TrkInfo_GetTerrainInfoFunc(&(ai)->camera->terrain, &position, \
                                                              &(ai)->camera->normal, "UCamAI.c", line1); \
            if (!(ai)->camera->terrain) { \
                (ai)->camera->ground = TrkInfo_GetTerrainInfoFunc(&(ai)->camera->terrain, &(ai)->center, \
                                                                  &(ai)->camera->normal, "UCamAI.c", line2); \
                if (!(ai)->camera->terrain && gCameraTarget[(ai)->target].matrix) { \
                    (ai)->camera->ground = \
                        TrkInfo_GetTerrainInfoFunc(&(ai)->camera->terrain, &gCameraTarget[(ai)->target].matrix->row[3], \
                                                   &(ai)->camera->normal, "UCamAI.c", line3); \
                } \
            } \
        } \
    }

#define FLYER_CLEAR_FORCES(ai) \
    ClearQuad(&(ai)->body->force); \
    CopyQuadTo(&(ai)->body->torque, &(ai)->body->lastTorque); \
    ClearQuad(&(ai)->body->torque); \
    ClearQuad(&(ai)->body->displacement); \
    if ((ai)->body->flags & PHYSICS_LOCAL_TORQUE) { \
        ClearQuad(&(ai)->body->localTorque); \
        (ai)->body->flags &= ~PHYSICS_LOCAL_TORQUE; \
    }

#define AI_CAMERA_UPDATE(ai, player, dt) \
    if (gCameraTarget[(ai)->target].vehicle && (gCameraTarget[(ai)->target].vehicle->flags & OBJECT_REPLACED) && \
        (ai)->init) { \
        (ai)->init(ai, player); \
    } \
    CameraAI_Update(ai, player, dt); \
    if ((ai)->camera->actor) { \
        CopyQuadTo(&(ai)->camera->CAMERA_MATRIX.row[3], &(ai)->camera->actor->position); \
        CopyQuadTo(&(ai)->camera->CAMERA_MATRIX.row[3], &(ai)->camera->actor->center); \
        (ai)->camera->actor->terrain = (ai)->camera->terrain; \
        (ai)->camera->actor->touching = NULL; \
    }

typedef struct {
    void (*simulate)(s32 unknown, VehicleCollision *collision, Physics *body, f32 dt);
} ColliderSimulate;

#define COLLISION_OFF_TRACK 0x08000000

static inline void Vec_SetDirection(Vec4 *v, f32 yaw, f32 pitch)
{
    f32 *table;
    f32 cosPitch, sinPitch;
    f32 x;
    s32 angle;

    if (pitch == 0.0f) {
        v->y = 1.0f;
        v->z = 0.0f;
        v->x = 0.0f;
    } else {
        table = MA_fpSinTable_g;
        angle = FloatToInt(ANGLE_UNITS * pitch);
        sinPitch = table[angle & 0x3FFF];
        cosPitch = table[(angle + 0x1000) & 0x3FFF];
        if (yaw == 0.0f) {
            v->x = 0.0f;
            v->y = cosPitch;
            v->z = sinPitch;
        } else {
            angle = FloatToInt(ANGLE_UNITS * yaw);
            x = sinPitch * table[angle & 0x3FFF];
            yaw = table[(angle + 0x1000) & 0x3FFF];
            v->y = cosPitch;
            v->x = x;
            v->z = sinPitch * yaw;
        }
    }
}

#define SPY_STICK_SPEED -0.0005f

static inline s32 Angle_ToInt(f32 angle)
{
    return FloatToInt(ANGLE_UNITS * angle);
}

static inline s32 SpyCamera_Sign(s32 x)
{
    if (x < 0) {
        return -1;
    } else if (x > 0) {
        return 1;
    }
    return 0;
}

#define SPY_GET_STICK(x, stick) \
    x = (stick) - 0x80; \
    sign = x >> 31; \
    if ((sign ^ (sign + x)) < 0x30) { \
        x = 0; \
    } else { \
        x -= SpyCamera_Sign(x) * 0x30; \
    }

#define CAMERA_FULL_BLUR(ai) \
    (ai)->currentBlurX = (ai)->blurX; \
    (ai)->currentBlurZ = (ai)->blurZ

typedef struct {
    s16 id;
    u8 unk_02[6];
    f32 x, y, z;
    s16 pitch;
    s16 yaw;
    s32 flags;
    s32 zoneFlags;
    f32 fov;
    f32 blur;
    u8 unk_28[4];
    f32 width;
    f32 length;
    f32 offsetX;
    f32 offsetZ;
    s16 linkID;
    s16 priority;
    f32 time;
} CameraZoneDef;

STATIC void CameraDummyTarget_InitModule(void)
{
    s32 i;
    SphericalPhysicsInit init;

    for (i = 0; i < 2; i++) {
        gDummyCameraTarget[i].actor = NULL;
        gDummyCameraTarget[i].saved = NULL;
        gDummyCameraTarget[i].time = 0.0f;
#ifdef VERSION_RELEASE
        gDummyCameraTarget[i].resetTime = 0.0f;
#endif
        gDummyCameraTarget[i].object = Circular_MemAllocFunc(sizeof(PhysicalObject), 2, OBJECT_ALIGN);
        ((ActorBody *)gDummyCameraTarget[i].object)->unk_00 = 0;
        ((ActorBody *)gDummyCameraTarget[i].object)->destroy = NULL;
        ((ActorBody *)gDummyCameraTarget[i].object)->simulate = NULL;
        gDummyCameraTarget[i].object->collision = NULL;
        gDummyCameraTarget[i].object->assembly = NULL;
        gDummyCameraTarget[i].object->other = NULL;
        gDummyCameraTarget[i].object->flags = 0;
        gDummyCameraTarget[i].object->removeTimer = 0.0f;
        gDummyCameraTarget[i].object->tipTimer = 0.0f;
        gDummyCameraTarget[i].object->unk_28 = 0.0f;
        gDummyCameraTarget[i].object->ceiling = 0.0f;
        gDummyCameraTarget[i].object->unk_30 = NULL;
        init.base.flags = 0;
        init.base.dampening = 0.0f;
        init.base.mass = 1.0f;
        init.base.maxSpeed = 37.54664f;
        init.base.gravity = 0.0f;
        Vec_SetOrigin(&init.base.centerOffset);
        init.radius = 1.0f;
        init.base.hitMassScale = 1.0f;
        gDummyCameraTarget[i].object->body = SphericalPhysics_Create(&init);
    }
}

STATIC void CameraDummyTarget_CloseModule(void)
{
    s32 i;

    for (i = 0; i < 2; i++) {
        PhysicalObject_Destroy(gDummyCameraTarget[i].object);
    }
}

void CameraDummyTarget_Set(s32 player, void *actor, f32 time)
{
    Actor *last = gCameraTarget[player].actor;
    PhysicalObject *object = gDummyCameraTarget[player].object;

#ifdef VERSION_RELEASE
    if (AICamera_GetAICamera(player)->flags & 1) {
        ReplayAICameraList_Set(player, 2);
    }
#endif
    if (last && !gDummyCameraTarget[player].saved) {
        gDummyCameraTarget[player].saved = last;
    }
    gDummyCameraTarget[player].actor = actor;
    gDummyCameraTarget[player].time = time;
    gCameraTarget[player].matrix = &object->body->matrix;
    gCameraTarget[player].velocity = &object->body->velocity;
    gCameraTarget[player].spin = &object->body->spin;
    gCameraTarget[player].vehicle = (Vehicle *)object;
}

void CameraDummyTarget_Reset(s32 player)
{
    if (gDummyCameraTarget[player].saved) {
        CameraAI_SetVehicleTarget(player, gDummyCameraTarget[player].saved);
    }
    gDummyCameraTarget[player].saved = NULL;
    gDummyCameraTarget[player].actor = NULL;
}

#ifdef VERSION_RELEASE
STATIC Actor *CameraDummyTarget_FindActor(CameraDummyTarget *target, Vec4 *position)
{
    Actor *nearest = NULL;
    f32 best = 7.5f;
    s32 i;
    Vec4 delta;
    f32 distance;

    for (i = 0; i < gNumCarsInRace; i++) {
        Actor *car = (Actor *)gCarList[i];

        if (car != target->saved) {
            Vec_SubTo(&delta, &car->position, position);
            distance = Vec_Length3(&delta);
            if (distance < best) {
                best = distance;
                nearest = car;
            }
        }
    }
    return nearest;
}

STATIC void CameraDummyTarget_Update(s32 player, f32 dt)
{
    Actor *actor;

    if (gDummyCameraTarget[player].actor) {
        if (gDummyCameraTarget[player].actor->id == 0) {
            Actor *actor;

            actor = CameraDummyTarget_FindActor(&gDummyCameraTarget[player], &gDummyCameraTarget[player].actor->position);
            gDummyCameraTarget[player].resetTime = gDummyCameraTarget[player].time;
            if (actor) {
                CameraDummyTarget_Set(player, actor, 0.0f);
                return;
            }
            gDummyCameraTarget[player].actor = NULL;
            return;
        }
        Mat_CopyTo(gDummyCameraTarget[player].actor->axes, &gDummyCameraTarget[player].object->body->matrix);
        if (gDummyCameraTarget[player].actor->vehicle) {
            CopyQuadTo(&((Physics *)gDummyCameraTarget[player].actor->vehicle->body)->velocity,
                       &gDummyCameraTarget[player].object->body->velocity);
            CopyQuadTo(&((Physics *)gDummyCameraTarget[player].actor->vehicle->body)->spin,
                       &gDummyCameraTarget[player].object->body->spin);
            ((PhysicalObject *)gDummyCameraTarget[player].actor->vehicle)->flags |= OBJECT_TUMBLING;
        } else {
            Vec_Scale(&gDummyCameraTarget[player].object->body->velocity, &gDummyCameraTarget[player].actor->direction,
                      gDummyCameraTarget[player].actor->speed);
            ClearQuad(&gDummyCameraTarget[player].object->body->spin);
            gDummyCameraTarget[player].object->flags |= OBJECT_TUMBLING;
        }
    }
    if (gDummyCameraTarget[player].resetTime > 0.0f) {
        gDummyCameraTarget[player].object->flags |= OBJECT_TUMBLING;
        ClearQuad(&gDummyCameraTarget[player].object->body->velocity);
        ClearQuad(&gDummyCameraTarget[player].object->body->spin);
        gDummyCameraTarget[player].resetTime -= dt;
        if (gDummyCameraTarget[player].resetTime <= 0.0f) {
            gDummyCameraTarget[player].resetTime = 0.0f;
            CameraDummyTarget_Reset(player);
        }
    }
}
#else
STATIC void CameraDummyTarget_Update(s32 player, f32 dt)
{
    if (gDummyCameraTarget[player].actor) {
        if (gDummyCameraTarget[player].actor->id == 0) {
            gDummyCameraTarget[player].actor = NULL;
            return;
        }
        Mat_CopyTo(gDummyCameraTarget[player].actor->axes, &gDummyCameraTarget[player].object->body->matrix);
        if (gDummyCameraTarget[player].actor->vehicle) {
            CopyQuadTo(&((Physics *)gDummyCameraTarget[player].actor->vehicle->body)->velocity,
                       &gDummyCameraTarget[player].object->body->velocity);
            CopyQuadTo(&((Physics *)gDummyCameraTarget[player].actor->vehicle->body)->spin,
                       &gDummyCameraTarget[player].object->body->spin);
        } else {
            Vec_Scale(&gDummyCameraTarget[player].object->body->velocity, &gDummyCameraTarget[player].actor->direction,
                      gDummyCameraTarget[player].actor->speed);
            ClearQuad(&gDummyCameraTarget[player].object->body->spin);
        }
    } else if (gDummyCameraTarget[player].time > 0.0f) {
        ClearQuad(&gDummyCameraTarget[player].object->body->velocity);
        ClearQuad(&gDummyCameraTarget[player].object->body->spin);
        gDummyCameraTarget[player].time -= dt;
        if (gDummyCameraTarget[player].time <= 0.0f) {
            gDummyCameraTarget[player].time = 0.0f;
            CameraDummyTarget_Reset(player);
        }
    }
}
#endif

STATIC void CameraAI_InitObject(CameraAI *ai, CameraAIInit *init)
{
    ai->fov = init->fov;
    ai->blurX = init->blurX;
    ai->blurZ = init->blurZ;
    ai->camera = NULL;
    ai->target = init->target;
    ai->flags = init->flags;
    ai->getMatrix = NULL;
    ClearQuad(&ai->velocity);
}

STATIC void CameraAI_UpdateCeiling(CameraAI *ai, Vec4 *position)
{
    TrkPoly *poly = ai->camera->terrain;
    s32 kind;
    f32 ceiling;

    if (poly) {
        kind = (poly->flags >> 7) & 0xF;
    } else {
        kind = 0;
    }
    ceiling = ai->ground + gCeilingMax[kind];
    if (ceiling > ai->ceiling) {
        ai->ceiling = ceiling;
    } else if (ceiling < ai->ceiling) {
        ai->ceiling -= 0.01666f * (kind < 8 ? 2.1875f : 17.5f);
        if (ai->ceiling < ceiling) {
            ai->ceiling = ceiling;
        }
    }
    if (kind > 8 && position->y > ai->ceiling) {
        position->y = ai->ceiling;
    }
}

STATIC s32 CameraAI_CalculateSoftCollisionVector(CameraActor *actor, Actor *other, Vec4 *push, f32 *depth)
{
    f32 size[4];
    Vec4 along;
    Vec4 way;
    s32 a, b, longest;
    f32 radius, reach, dot, limit, length;

    reach = 0.5f * actor->radius;
    size[0] = other->model->boxMax.v[0];
    size[1] = other->model->boxMax.v[1];
    size[2] = other->model->boxMax.v[2];
    if (size[0] > size[1]) {
        if (size[0] > size[2]) {
            a = 1;
            b = 2;
            longest = 0;
        } else {
            longest = 2;
            b = 1;
            a = 0;
        }
    } else if (size[1] > size[2]) {
        longest = 1;
        b = 2;
        a = 0;
    } else {
        longest = 2;
        b = 1;
        a = 0;
    }
    radius = size[a] <= size[b] ? size[b] : size[a];
    Vec_Sub(&way, &other->center, &actor->position);
    dot = Vec_Dot(&way, &other->axes[longest]);
    if (dot > (limit = size[longest] - radius) || dot < (limit = radius - size[longest])) {
        Vec_Scale(&along, &other->axes[longest], limit);
        Vec_Sub(&way, &along, &way);
        VEC_NORMALIZE_SAFELY(way, length);
        *depth = reach + radius - length;
        if (*depth > 0.0f) {
            Vec_Scale(push, &way, *depth);
            return 1;
        }
    } else {
        Vec_Scale(&along, &other->axes[longest], dot);
        Vec_Sub(&way, &along, &way);
        VEC_NORMALIZE_SAFELY(way, length);
        *depth = reach + radius - length;
        if (*depth > 0.0f) {
            Vec_Scale(push, &way, *depth);
            return 1;
        }
    }
    return 0;
}

#ifdef VERSION_RELEASE
#define FENCE_VERTEX(fence) &gpDrivableVertices[(fence)->vertices[0]]

STATIC s32 Camera_KeepOnTrack(CameraAI *ai, Vec4 *target, s32 useCeiling, f32 height)
{
    s32 moved, i, count, kind;
    Vehicle *vehicle;
    FenceContact contact;
    FenceContact *hit;
    Vec4 middle;
    Vec4 halfSize;
    TrkFenceHit fences[MAX_FENCE_HITS];
    Vec4 push;
    Vec4 delta;
    Vec4 normal;
    f32 d, length;
    TrkFence *hitFences[2];
    Vec4 point;

    if (0) {
        Vec_SetOrigin(&point);
    }
    moved = 0;
    vehicle = gCameraTarget[ai->target].vehicle;
    if (vehicle && ai->camera->CAMERA_MATRIX.row[3].y < ai->ground + height) {
        ai->camera->CAMERA_MATRIX.row[3].y = ai->ground + height;
    }
    hit = &contact;
    hit->hit = 0;
    hit->depth = 0.0f;
    hit->unk_22 = 0;
    hit->flags = 0;
    ClearQuad(&hit->force);
    ClearQuad(&hit->normal);
    halfSize.x = 0.1875f;
    halfSize.y = 0.1875f;
    halfSize.z = 0.1875f;
    Vec_SetOrigin(&middle);
    count = TrkInfo_CollideBBoxWithFencesFunc(&ai->camera->CAMERA_MATRIX, &middle, &halfSize, fences, "UCamAI.c", 722);
    if (count) {
        Collide_CollideBBoxWithFences(hit, fences, count, &ai->camera->CAMERA_MATRIX.row[3],
                                      &ai->camera->CAMERA_MATRIX.row[3], &ai->velocity, &middle, ai->ground);
        if (contact.hit > 0) {
            Vec_Scale(&push, &contact.normal, contact.depth);
            Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &push, &ai->camera->CAMERA_MATRIX.row[3]);
            moved = 1;
        }
    }
    if (vehicle && vehicle->collision && vehicle->body) {
        if (target) {
            Vec_SubTo(&delta, target, &ai->camera->CAMERA_MATRIX.row[3]);
            VEC_NORMALIZE_SAFELY(delta, length);
            if (length > 4.6875f) {
                Vec_AddScaledTo(&delta, &ai->camera->CAMERA_MATRIX.row[3], &delta, 4.6875f);
                kind = TrkInfo_CollideWithMultipleFencesFunc(&ai->camera->CAMERA_MATRIX.row[3], &delta, hitFences, &normal);
            } else {
                kind = TrkInfo_CollideWithMultipleFencesFunc(target, &ai->camera->CAMERA_MATRIX.row[3], hitFences, &normal);
            }
            if (kind) {
                if (kind != 1) {
                    d = TrkInfo_GetTerrainInfoFunc(&ai->camera->terrain, &ai->camera->CAMERA_MATRIX.row[3], NULL,
                                                   "UCamAI.c", 0);
                    if (ai->camera->terrain) {
                        if (gCameraTarget[ai->target].vehicle) {
                            VehicleCollision *collision = gCameraTarget[ai->target].vehicle->collision;

                            if (collision) {
                                d -= collision->ground;
                                goto check;
                            }
                            if (gCameraTarget[ai->target].vehicle->body) {
                                d -= gCameraTarget[ai->target].vehicle->body->matrix.row[3].y;
                                goto check;
                            }
                        }
                        if (!gCameraTarget[ai->target].actor) {
                            goto push;
                        }
                        d -= gCameraTarget[ai->target].actor->position.y;
check:
                        if (d <= 0.625f) {
                            if (ai->fenceTimer == 0.0f) {
                                ai->fenceTimer = 0.1f;
                                goto find;
                            }
                            ai->fenceTimer -= 1.0f / 60.0f;
                            if (ai->fenceTimer > 0.0f) {
                                goto find;
                            }
                        }
                    }
                }
push:
                Vec_SubTo(&delta, target, FENCE_VERTEX(hitFences[0]));
                if (Vec_Dot3(&normal, &delta) < 0.0f) {
                    normal.x = -normal.x;
                    normal.y = -normal.y;
                    normal.z = -normal.z;
                    normal.w = normal.w;
                }
                Vec_SubTo(&delta, FENCE_VERTEX(hitFences[0]), &ai->camera->CAMERA_MATRIX.row[3]);
                d = 0.1875f + Vec_Dot(&delta, &normal);
                Vec_Scale(&delta, &normal, d);
                Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &delta, &ai->camera->CAMERA_MATRIX.row[3]);
                moved = 1;
                ai->fenceTimer = 0.0f;
            } else {
                ai->fenceTimer = 0.0f;
            }
find:
            CAMERA_FIND_TERRAIN(ai, 816);
            if (ai->camera->terrain) {
                goto place;
            } else {
                Vec_SubTo(&delta, target, &ai->camera->CAMERA_MATRIX.row[3]);
                Vec_Normalize(&delta, &delta);
                Vec_Scale(&delta, &delta, 0.046875f);
                for (i = 0; i < 16; i++) {
                    Vec_AddTo(&ai->camera->CAMERA_MATRIX.row[3], &delta, &ai->camera->CAMERA_MATRIX.row[3]);
                    CAMERA_FIND_TERRAIN(ai, 825);
                    if (ai->camera->terrain) {
                        moved = 1;
                        goto found;
                    }
                }
            }
        } else {
            CAMERA_FIND_TERRAIN(ai, 836);
        }
        if (!ai->camera->terrain) {
            CopyQuadTo(target, &ai->camera->CAMERA_MATRIX.row[3]);
            CAMERA_FIND_TERRAIN(ai, 841);
            moved = 1;
        }
    }
place:
    CAMERA_FIND_TERRAIN(ai, 846);
found:
    if (useCeiling) {
        CameraAI_UpdateCeiling(ai, &ai->camera->CAMERA_MATRIX.row[3]);
    }
    return moved;
}
#else
STATIC s32 Camera_KeepOnTrack(CameraAI *ai, Vec4 *target, s32 useCeiling, f32 height)
{
    s32 moved, i, count, hit;
    FenceContact contact;
    FenceContact *fence;
    Vec4 middle;
    Vec4 halfSize;
    TrkFenceHit fences[MAX_FENCE_HITS];
    Vec4 push;
    Vec4 delta;
    Vec4 point;
    Vec4 unknown;
    Vec4 normal;
    f32 d;

    moved = 0;
    if (gCameraTarget[ai->target].vehicle && ai->camera->CAMERA_MATRIX.row[3].y < ai->ground + height) {
        ai->camera->CAMERA_MATRIX.row[3].y = ai->ground + height;
    }
    fence = &contact;
    fence->hit = 0;
    fence->depth = 0.0f;
    fence->unk_22 = 0;
    fence->flags = 0;
    ClearQuad(&fence->force);
    ClearQuad(&fence->normal);
    halfSize.x = 0.125f;
    halfSize.y = 0.125f;
    halfSize.z = 0.125f;
    Vec_SetOrigin(&middle);
    count = TrkInfo_CollideBBoxWithFencesFunc(&ai->camera->CAMERA_MATRIX, &middle, &halfSize, fences, "UCamAI.c", 722);
    if (count) {
        Collide_CollideBBoxWithFences(fence, fences, count, &ai->camera->CAMERA_MATRIX.row[3], &ai->velocity, &middle,
                                      ai->ground);
        if (contact.hit > 0) {
            Vec_Scale(&push, &contact.normal, contact.depth);
            Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &push, &ai->camera->CAMERA_MATRIX.row[3]);
            moved = 1;
        }
    }
    if (target) {
        PhysicsInterface_FenceTestFunc(target, &ai->camera->CAMERA_MATRIX.row[3], &normal, &point, &unknown, &hit, "UCamAI.c",
                                       802);
        if (hit >= 0) {
            Vec_Sub(&delta, &point, target);
            if (Vec_Dot3(&normal, &delta) < 0.0f) {
                normal.x = -normal.x;
                normal.y = -normal.y;
                normal.z = -normal.z;
                normal.w = normal.w;
            }
            Vec_Sub(&delta, &ai->camera->CAMERA_MATRIX.row[3], &point);
            d = 0.125f + Vec_Dot(&delta, &normal);
            Vec_Scale(&delta, &normal, d);
            Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &delta, &ai->camera->CAMERA_MATRIX.row[3]);
            /*
             * FIXED BUG (prototype only): This sets "hit", but the function returns "moved". The caller thus does not
             * know that a fence between the car and the camera moved the camera. The mounted and helicopter replay
             * cameras then do not change to the flyer camera. The release sets "moved".
             */
            hit = 1;
        }
        CAMERA_FIND_TERRAIN(ai, 816);
        if (ai->camera->terrain) {
            goto place;
        } else {
            Vec_Sub(&delta, &ai->camera->CAMERA_MATRIX.row[3], target);
            Vec_Normalize(&delta, &delta);
            Vec_Scale(&delta, &delta, 0.03125f);
            for (i = 0; i < 16; i++) {
                Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &ai->camera->CAMERA_MATRIX.row[3], &delta);
                CAMERA_FIND_TERRAIN(ai, 825);
                if (ai->camera->terrain) {
                    hit = 1;
                    goto found;
                }
            }
        }
    } else {
        CAMERA_FIND_TERRAIN(ai, 836);
    }
    if (!ai->camera->terrain) {
        CopyQuadTo(target, &ai->camera->CAMERA_MATRIX.row[3]);
        CAMERA_FIND_TERRAIN(ai, 841);
        moved = 1;
    }
place:
    CAMERA_FIND_TERRAIN(ai, 846);
found:
    if (useCeiling) {
        CameraAI_UpdateCeiling(ai, &ai->camera->CAMERA_MATRIX.row[3]);
    }
    return moved;
}
#endif

STATIC void CameraAI_Init(CameraAI *ai, s32 player)
{
    u8 *trails = *(u8 **)(LT_spCurrentLightTrailMgr_g + 8);

    if (trails) {
        trails[0x57E48] = 1;
    }
    Camera_SetFieldOfView(ai->camera, 1, ai->fov);
    ai->ceiling = 0.0f;
    ai->unk_50 = 0;
#ifdef VERSION_RELEASE
    ai->fenceTimer = 0.0f;
#endif
    if (ai->init) {
        ai->init(ai, player);
    }
    CameraAI_UpdateCeiling(ai, &ai->camera->CAMERA_MATRIX.row[3]);
    ai->camera->unk_650 = 4;
}

void CameraAI_SetCamera(CameraAI *ai, Camera *camera)
{
    ai->camera = camera;
}

STATIC void CameraAI_InitZoneCamera(ZoneCameraAI *ai, s32 player)
{
    s32 node;
    Vec4 position;
    Vec4 way;

    if (ai->zoneFlags & ZONE_CAMERA_PLACE) {
        CopyQuadTo(&ai->position, &ai->camera->CAMERA_MATRIX.row[3]);
        mat44flt_EulerAngles(ai->pitch, ai->yaw, 0.0f, &ai->camera->CAMERA_MATRIX);
        Camera_UpdateTransformInfo(ai->camera);
        CAMERA_FIND_TERRAIN(ai, 899);
        ZONE_CAMERA_FIND_OTHER_TERRAIN(ai, 916, 918, 920);
    }
    if (ai->zone && (ai->zone->flags & CAMERA_ZONE_ZOOM)) {
        Vec_SubTo(&way, &gCameraTarget[ai->target].matrix->row[3], &ai->camera->CAMERA_MATRIX.row[3]);
        ai->targetDistance = Vec_Length(&way);
    }
    if (ai->zone) {
        ai->blurX = ai->zone->blur;
    }
}

static inline void CameraActor_SetTouching(CameraActor *actor, Actor *other)
{
    if (actor) {
        actor->touching = other;
    }
}

STATIC void CameraAI_SimulateZoneCamera(ZoneCameraAI *ai, s32 player, f32 dt)
{
    s32 node;
    Vec4 way;
    Vec4 position;
    Vec4 way2;

    if (ai->link && ai->moved < ai->length) {
        ai->moved += ai->speed * dt;
        if (ai->moved > ai->length) {
            ai->moved = ai->length;
        }
        if (!(ai->zone->flags & CAMERA_ZONE_ZOOM)) {
            ai->fov += ai->fovSpeed * dt;
            Camera_SetFieldOfView(ai->camera, 1, ai->fov);
        } else {
            Vec_SubTo(&way, &gCameraTarget[ai->target].matrix->row[3], &ai->camera->CAMERA_MATRIX.row[3]);
            ai->fov = Camera_ComputeFieldOfViewByObjectReference(ai->zone->fov, ai->targetDistance, Vec_Length(&way));
            Camera_SetFieldOfView(ai->camera, 1, ai->fov);
        }
        Vec_Scale(&ai->position, &ai->way, ai->moved);
        Vec_AddTo(&ai->position, &ai->start, &ai->position);
        CopyQuadTo(&ai->position, &ai->camera->CAMERA_MATRIX.row[3]);
        if (ai->zoneFlags & CAMERA_ZONE_AIM) {
            Camera_LookAtTarget(&ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3],
                                &ai->camera->CAMERA_MATRIX);
        } else {
            ai->pitch += ai->pitchSpeed * dt;
            ai->yaw += ai->yawSpeed * dt;
            mat44flt_EulerAngles(ai->pitch, ai->yaw, 0.0f, &ai->camera->CAMERA_MATRIX);
        }
        CAMERA_FIND_TERRAIN(ai, 976);
        ZONE_CAMERA_FIND_OTHER_TERRAIN(ai, 993, 996, 998);
    } else if (ai->camera && gCameraTarget[ai->target].matrix && (ai->zoneFlags & CAMERA_ZONE_AIM)) {
        if (ai->zone && (ai->zone->flags & CAMERA_ZONE_ZOOM)) {
            Vec_SubTo(&way2, &gCameraTarget[ai->target].matrix->row[3], &ai->camera->CAMERA_MATRIX.row[3]);
            ai->fov = Camera_ComputeFieldOfViewByObjectReference(ai->zone->fov, ai->targetDistance, Vec_Length(&way2));
            Camera_SetFieldOfView(ai->camera, 1, ai->fov);
        }
        Camera_LookAtTarget(&ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3], &ai->camera->CAMERA_MATRIX);
    }
    CAMERA_FULL_BLUR(ai);
    ClearQuad(&ai->velocity);
#ifdef VERSION_RELEASE
    if (ai->camera->actor) {
        ai->camera->actor->touching = NULL;
    }
#else
    if (ai->camera->actor) {
        CameraActor_SetTouching(ai->camera->actor, NULL);
    }
#endif
}

void CameraAI_SetZoneCamera(s32 player, CameraZone *zone)
{
    ZoneCameraAI *ai;
    AICameraList *list;
    Vec4 position;

    list = &gReplayCameraAIList[player];
    list->current = 0;
    ai = (ZoneCameraAI *)list->cameras[list->current];
    ai->zone = zone;
    ai->link = zone->link;
    CopyQuadTo(&ai->zone->position, &ai->center);
    Vec_AddTo(&position, &ai->zone->position, &ai->zone->offset);
    CopyQuadTo(&position, &ai->position);
    CopyQuadTo(&position, &ai->start);
    ai->pitch = ai->zone->pitch;
    ai->yaw = ai->zone->yaw;
    ai->zoneFlags = (ai->zoneFlags & 0xFFFF0000) | (u16)zone->flags;
    ai->fov = zone->fov;
    ai->blurX = zone->blur;
    if (ai->link) {
        Vec_AddTo(&position, &ai->link->position, &ai->link->offset);
        Vec_Sub(&ai->way, &ai->position, &position);
        ai->length = Vec_Length(&ai->way);
        if (ai->length > 1e-6f) {
            Vec_Scale(&ai->way, &ai->way, 1.0f / ai->length);
        }
        ai->speed = ai->length / zone->time;
        ai->moved = 0.0f;
        ai->pitchSpeed = ai->link->pitch - ai->zone->pitch;
        if (ai->pitchSpeed > PI) {
            ai->pitchSpeed -= 2.0f * PI;
        } else if (ai->pitchSpeed < -PI) {
            ai->pitchSpeed = 2.0f * PI + ai->pitchSpeed;
        }
        ai->pitchSpeed /= ai->zone->time;
        ai->yawSpeed = ai->link->yaw - ai->zone->yaw;
        if (ai->yawSpeed > PI) {
            ai->yawSpeed -= 2.0f * PI;
        } else if (ai->pitchSpeed < -PI) {
            /*
             * BUG (release and prototype): This tests pitchSpeed, but it must test yawSpeed. The code thus does not
             * correct a yaw step from almost a full turn to 0, and the camera would turn the long way. The player
             * does not see this: all such zones in the track data aim at the car and do not use the yaw.
             */
            ai->yawSpeed = 2.0f * PI + ai->yawSpeed;
        }
        ai->yawSpeed /= ai->zone->time;
        ai->fovSpeed = (ai->link->fov - ai->zone->fov) / ai->zone->time;
    }
    CameraAI_Init((CameraAI *)ai, player);
}

CameraAI *CameraAI_CreateZoneCamera(ZoneCameraInit *init)
{
    ZoneCameraAI *ai = Circular_MemAllocFunc(sizeof(ZoneCameraAI), 2, OBJECT_ALIGN);

    CameraAI_InitObject((CameraAI *)ai, &init->base);
    ai->blurX = init->base.blurX;
    ai->zoneFlags = init->zoneFlags;
    ai->link = NULL;
    ai->zone = NULL;
    ai->simulate = (CameraAISimulateFunc)CameraAI_SimulateZoneCamera;
    ai->init = (CameraAIInitFunc)CameraAI_InitZoneCamera;
    return (CameraAI *)ai;
}

STATIC void CameraAI_SimulateCockpitCamera(CameraAI *ai, s32 player, f32 dt)
{
    Vec4 position;

    if (ai->camera && gCameraTarget[ai->target].matrix) {
        Mat_Copy33(&ai->camera->CAMERA_MATRIX, gCameraTarget[ai->target].matrix);
        CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &position);
        Vec_AddScaledTo(&position, &position, &gCameraTarget[ai->target].matrix->row[1], 0.03125f);
        Vec_AddScaledTo(&position, &position, &gCameraTarget[ai->target].matrix->row[2], 0.0625f);
        Camera_SetPositionF(ai->camera, &position, 0);
        CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->velocity);
    } else {
        ClearQuad(&ai->velocity);
    }
    CAMERA_FULL_BLUR(ai);
}

#ifdef VERSION_RELEASE
STATIC s32 CameraAI_GetCockpitMatrix(CameraAI *ai, s32 player, Mat44 *matrix)
{
    if (ai->camera && gCameraTarget[ai->target].matrix) {
        Mat_Copy33(matrix, gCameraTarget[ai->target].matrix);
        CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &matrix->row[3]);
        Vec_AddScaledTo(&matrix->row[3], &matrix->row[3], &gCameraTarget[ai->target].matrix->row[1], 0.03125f);
        Vec_AddScaledTo(&matrix->row[3], &matrix->row[3], &gCameraTarget[ai->target].matrix->row[2], 0.0625f);
        return 1;
    }
    return 0;
}
#endif

CameraAI *CameraAI_CreateCockpitCamera(CameraAIInit *init)
{
    CameraAI *ai = Circular_MemAllocFunc(sizeof(CameraAI), 2, OBJECT_ALIGN);

    CameraAI_InitObject(ai, init);
    ai->simulate = CameraAI_SimulateCockpitCamera;
    ai->init = NULL;
#ifdef VERSION_RELEASE
    ai->getMatrix = CameraAI_GetCockpitMatrix;
#endif
    return ai;
}

static inline s32 CeilingPoly_GetKind(TrkPoly *poly, s32 *result)
{
    s32 kind;

    if (poly) {
        kind = (poly->flags >> 7) & 0xF;
    } else {
        kind = 1;
    }
    if (result) {
        *result = kind;
    }
    return kind;
}

STATIC void CameraAI_InitFlyerCamera(FlyerCameraAI *ai, s32 player)
{
    f32 left, right;
    s32 node, kind;
    TrkFence *fence;
    TrkPoly *poly;
    Physics *body;
    VehicleCollision *collision;
    Vec4 side;
    Vec4 normal;
    Vec4 way;

    if (gCameraTarget[ai->target].matrix) {
        Mat_SetIdentity(&ai->body->matrix);
        Mat_CopyTo(&ai->camera->CAMERA_MATRIX, &ai->body->matrix);
        if (ai->flyerFlags & FLYER_START) {
            Vec_AddScaledInto(&gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[2], 9.375f, &ai->body->matrix.row[3]);
            ai->body->matrix.row[3].y += 1.875f;
            if (ai->collision->terrain) {
                ai->collision->terrain(ai->collision, &ai->body->matrix.row[3]);
            }
            if (ai->collision->flags & COLLISION_OFF_TRACK) {
                node = ActCar_FindNearestPoint(&ai->body->matrix.row[3], 0);
                if (node >= 0) {
                    AINode *point = &gAICarNetwork->nodes[node];

                    ai->body->matrix.row[3].x = point->x;
                    ai->body->matrix.row[3].z = point->z;
                }
            }
            Camera_LookAtTarget(&ai->body->matrix.row[3], &gCameraTarget[ai->target].matrix->row[3], &ai->body->matrix);
#ifdef VERSION_RELEASE
            right = left = 1073741824.0f;
            Vec_AddScaledInto(&gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[0], 4.6875f, &side);
            fence = TrkInfo_CollideWithFenceFunc(&gCameraTarget[ai->target].matrix->row[3], &side, &normal, "UCamAI.c", 0);
            if (fence) {
                Vec_SubTo3(&way, &gCameraTarget[ai->target].matrix->row[3], &gpDrivableVertices[fence->vertices[0]]);
                left = AbsFloat(Vec_Dot3(&way, &normal));
            }
            Vec_AddScaledInto(&gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[0], -4.6875f, &side);
            fence = TrkInfo_CollideWithFenceFunc(&gCameraTarget[ai->target].matrix->row[3], &side, &normal, "UCamAI.c", 0);
            if (fence) {
                Vec_SubTo3(&way, &gCameraTarget[ai->target].matrix->row[3], &gpDrivableVertices[fence->vertices[0]]);
                right = AbsFloat(Vec_Dot3(&way, &normal));
            }
            if (left > right) {
                ai->flyerFlags &= ~FLYER_LEFT;
            } else {
                ai->flyerFlags |= FLYER_LEFT;
            }
#else
            right = 0.0f;
            left = 0.0f;
            body = ai->body;
            Vec_AddScaledInto(&body->matrix.row[3], &body->matrix.row[0], 2.5f, &side);
            fence = TrkInfo_CollideWithFenceFunc(&ai->body->matrix.row[3], &side, &normal, "UCamAI.c", 1187);
            if (fence) {
                Vec_Sub3(&way, &side, &gpDrivableVertices[fence->vertices[0]]);
                left = AbsFloat(Vec_Dot3(&way, &normal));
            }
            body = ai->body;
            Vec_AddScaledInto(&body->matrix.row[3], &body->matrix.row[0], -2.5f, &side);
            fence = TrkInfo_CollideWithFenceFunc(&ai->body->matrix.row[3], &side, &normal, "UCamAI.c", 1193);
            if (fence) {
                Vec_Sub3(&way, &side, &gpDrivableVertices[fence->vertices[0]]);
                right = AbsFloat(Vec_Dot3(&way, &normal));
            }
            if (right < left) {
                ai->flyerFlags |= FLYER_LEFT;
            } else {
                ai->flyerFlags &= ~FLYER_LEFT;
            }
#endif
        } else {
            Camera_LookAtTarget(&ai->body->matrix.row[3], &gCameraTarget[ai->target].matrix->row[3], &ai->body->matrix);
        }
        ClearQuad(&ai->body->spin);
        CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->body->velocity);
        FLYER_CLEAR_FORCES(ai);
        if (ai->collision->terrain) {
            ai->collision->terrain(ai->collision, &ai->body->matrix.row[3]);
        }
        collision = ai->collision;
        poly = *collision->poly;
        kind = CeilingPoly_GetKind(poly, NULL);
        ai->ceiling = collision->ground + gCeilingMax[kind];
    }
#ifdef VERSION_RELEASE
    CopyQuadTo(&ai->body->matrix.row[3], &ai->collision->position);
#endif
    ai->inFront = 1;
    ai->endTimer = 0.0f;
    ai->heightTimer = 0.0f;
    ai->yaw = 0.0f;
    ai->pitch = 0.0f;
    ai->yawSpeed = 0.0f;
    ai->pitchSpeed = 0.0f;
    ai->push = 0.0f;
    ai->pushTimer = 0.0f;
    ai->pushing = 0;
    ai->distance = ai->minDistance;
    ai->distanceSpeed = 0.0f;
    ai->distanceTimer = 0.0f;
    ai->flyerFlags &= ~(FLYER_JOINED | FLYER_CLOSE);
}

static inline f32 Vec_GetCosine2(const Vec4 *a, const Vec4 *b)
{
    f32 lengthB = sqrtf(b->x * b->x + b->z * b->z);
    f32 bx = b->x / lengthB;
    f32 bz = b->z / lengthB;
    f32 lengthA = sqrtf(a->x * a->x + a->z * a->z);
    f32 ax = a->x / lengthA;
    f32 az = a->z / lengthA;

    return ax * bx + az * bz;
}

STATIC void CameraAI_SimulateFlyerCamera(FlyerCameraAI *ai, s32 player, f32 dt)
{
    Physics *body;
    VehicleCollision *collision;
#ifdef VERSION_RELEASE
    s32 covered;
    Vehicle *vehicle;
    s32 avoid, hit;
    TrkPoly *otherPoly, *poly;
#else
    s32 covered, avoid, hit;
    TrkPoly *poly, *otherPoly;
#endif
    CameraAI *saved;
    AICameraList *list;
    Vec4 *velocity;
    f32 above, over, room, strength, dirX, dirZ, error, side, along, distance, damping, force1;
    f32 dx, dz, length;
    Vec4 v;
    Vec4 torque;
    Vec4 force;
    Vec4 way;
    Vec4 point;
    Vec4 normal;
    Vec4 push;
    Vec4 slide;
    Mat44 ideal;
    f32 depth;
    Vec4 *total;

    body = ai->body;
    collision = ai->collision;
#ifdef VERSION_RELEASE
    vehicle = gCameraTarget[ai->target].vehicle;
    CopyQuadTo(&body->matrix.row[3], &collision->position);
#endif
    Physics_UpdatePositionAndOrientationAndDisplace(body, dt);
    if (collision->update) {
        collision->update(collision, &body->matrix);
    }
    if (collision->terrain) {
        collision->terrain(collision, &body->matrix.row[3]);
    }
    PhysicalObject_UpdateCeiling(0.0f, dt, ai->body, ai->collision, &ai->ceiling, 0);
    poly = *collision->poly;
#ifdef VERSION_RELEASE
    if (poly && vehicle && vehicle->collision && (otherPoly = *vehicle->collision->poly) != NULL) {
#else
    if (poly && gCameraTarget[ai->target].vehicle->collision &&
        (otherPoly = *gCameraTarget[ai->target].vehicle->collision->poly) != NULL) {
#endif
        if (((poly->flags >> 7) & 0xF) > 8 || ((otherPoly->flags >> 7) & 0xF) > 8) {
            covered = 1;
        } else {
            covered = 0;
        }
    } else {
        covered = 0;
    }
    if (covered) {
        over = body->matrix.row[3].y - (ai->ceiling - collision->radius);
        if (over > 0.0f) {
            length = over * body->weight;
            v.x = 0.0f;
            v.y = -(10.0f * length);
            v.z = 0.0f;
            v.w = 0.0f;
            Physics_AddForce(body, &v);
        }
    }
    if (collision->flags & COLLISION_OFF_TRACK) {
        Collider_RegainWorldPosition(0, collision, body);
    }
    ((ColliderSimulate *)collision)->simulate(0, collision, body, dt);
    if (!(ai->flyerFlags & FLYER_JOINED)) {
#ifdef VERSION_RELEASE
        if (vehicle) {
            above = body->matrix.row[3].y - vehicle->body->matrix.row[3].y;
        } else {
            above = body->matrix.row[3].y - gCameraTarget[ai->target].actor->position.y;
        }
#else
        above = body->matrix.row[3].y - gCameraTarget[ai->target].vehicle->body->matrix.row[3].y;
#endif
        if (!covered && !(ai->flyerFlags & FLYER_START)) {
            ai->endTimer -= dt;
            if (ai->endTimer < 0.0f) {
                ai->inFront = Misc_Rand2() & 1;
                ai->endTimer = 5.0f + 5.0f * Misc_Rand2Float();
            }
            ai->distanceTimer -= dt;
            if (ai->distanceTimer < 0.0f) {
                ai->distanceTimer = 1.0f + 4.0f * Misc_Rand2Float();
                ai->distanceSpeed = 0.25f * (2.0f * Misc_Rand2Float() - 1.0f);
            }
            ai->distance += ai->distanceSpeed * dt;
            if (ai->distance > ai->maxDistance) {
                ai->distance = ai->maxDistance;
            } else if (ai->distance < ai->minDistance) {
                ai->distance = ai->minDistance;
            }
        }
        if (ai->flyerFlags & FLYER_START) {
            ai->height = ai->baseHeight + (gCameraTarget[ai->target].matrix->row[3].y - collision->ground);
        } else {
            ai->heightTimer -= dt;
            if (ai->heightTimer < 0.0f) {
                ai->heightTimer = 2.0f + 3.0f * Misc_Rand2Float();
                ai->height = ai->baseHeight - 0.0625f + 0.125f * Misc_Rand2Float();
            }
        }
        ClearQuad(&force);
        force.y += body->weight;
        room = ai->height - above;
        if (room > 0.9375f) {
            strength = 0.25f;
        } else {
            strength = 0.25f * room / 0.9375f;
        }
        force.y += ai->lift * (body->weight * strength);
        force.y -= ai->heightDamping * body->velocity.y;
        if (!(ai->flyerFlags & FLYER_START)) {
            if (!ai->pushing) {
                ai->pushing = 1;
                ai->pushTimer = 2.0f + 3.0f * Misc_Rand2Float();
                ai->yaw = 2.0f * PI - 2.0f * (2.0f * PI * Misc_Rand2Float());
                ai->pitch = -PI / 4.0f + PI / 2.0f * Misc_Rand2Float();
                ai->yawSpeed = PI / 2.0f * Misc_Rand2Float();
                ai->pitchSpeed = -PI / 8.0f + PI / 4.0f * Misc_Rand2Float();
                ai->push = 912.0572f + 1368.0858f * Misc_Rand2Float();
            } else {
                Vec_SetDirection(&v, ai->yaw, ai->pitch);
                v.w = 0.0f;
                Vec_Scale(&v, &v, ai->push);
                Vec_Add(&force, &force, &v);
                ai->yaw += ai->yawSpeed * dt;
                ai->pitch += ai->pitchSpeed * dt;
                ai->pushTimer -= dt;
                if (ai->pushTimer < 0.0f) {
                    ai->pushing = 0;
                }
            }
        }
        Vec_Sub(&way, &body->matrix.row[3], &gCameraTarget[ai->target].matrix->row[3]);
        distance = sqrtf(way.x * way.x + way.z * way.z);
        dirX = way.x / distance;
        dirZ = way.z / distance;
        side = dirX * gCameraTarget[ai->target].matrix->row[0].x + dirZ * gCameraTarget[ai->target].matrix->row[0].z;
        along = dirX * gCameraTarget[ai->target].matrix->row[2].x + dirZ * gCameraTarget[ai->target].matrix->row[2].z;
        if (covered) {
            if (along > 0.0f) {
                ai->inFront = 1;
            } else {
                ai->inFront = 0;
            }
        }
        Vec_Normalize(&way, &way);
        if (distance > 9.375f && !(ai->flyerFlags & FLYER_START)) {
            Vec_Scale(&v, &way, ai->distance);
            Vec_Sub(&v, &v, &gCameraTarget[ai->target].matrix->row[3]);
            CopyQuadTo(&v, &ai->body->matrix.row[3]);
            CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->body->velocity);
            distance = ai->distance;
        }
        error = distance - ai->distance * (0.5f + 0.5f * AbsFloat(along));
        if ((ai->flyerFlags & FLYER_START) && !(ai->flyerFlags & FLYER_STAY)) {
            if (error < 1.5625f && along > 0.8f) {
                ai->flyerFlags |= FLYER_CLOSE;
            }
            if (error < 0.0625f && along > 0.9f) {
                ai->flyerFlags |= FLYER_JOINED;
            }
        }
        avoid = 0;
#ifdef VERSION_RELEASE
        /*
         * BUG (release only): The code normalized "way" before, thus its length is 1 and this condition is always
         * false. The fence test always goes the full distance to the car, not a maximum of 1.875 units. A fence near
         * the car can thus start the force that moves the camera around it.
         */
        if (Vec_Length3(&way) > 1.875f) {
            Vec_Scale(&v, &way, 1.875f);
            Vec_Add(&v, &v, &body->matrix.row[3]);
        } else {
            CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &v);
        }
#else
        Vec_ScaleBy(&v, 1.875f, &way);
        Vec_Add(&v, &v, &body->matrix.row[3]);
#endif
        PhysicsInterface_FenceTestFunc(&body->matrix.row[3], &v, &normal, &point, &torque, &hit, "UCamAI.c", 1422);
        if (hit >= 0) {
            hit = ActCar_FindNearestPoint(&body->matrix.row[3], 0);
            if (hit >= 0) {
                AINode *point = &gAICarNetwork->nodes[hit];

                f32 dx = point->x - body->matrix.row[3].x;
                f32 dz = point->z - body->matrix.row[3].z;
                force1 = dz * dirX - dx * dirZ > 0.0f ? 8208.515f : -8208.515f;
                avoid = 1;
                force.x -= dirZ * force1;
                force.z += dirX * force1;
            }
        }
        if (error > 0.0f) {
            error *= ai->farForce;
            damping = ai->farDamping;
            if (ai->flyerFlags & FLYER_CLOSE) {
                error *= 2.0f;
            }
        } else {
            error *= ai->nearForce;
            damping = ai->nearDamping;
        }
        if (!avoid) {
#ifdef VERSION_RELEASE
            if (vehicle) {
                force1 = vehicle->body->speed;
            } else {
                force1 = gCameraTarget[ai->target].actor->speed;
            }
#else
            force1 = gCameraTarget[ai->target].vehicle->body->speed;
#endif
            if (!covered && force1 < 1.877332f && !(ai->flyerFlags & FLYER_START)) {
                force1 = ai->stillForce;
            } else {
                force1 = ai->turnForce * side;
                if (ai->inFront) {
                    if (along < -0.9f) {
                        force1 = ai->turnForce;
                    } else if (!(ai->flyerFlags & FLYER_LEFT)) {
                        force1 = -force1;
                    }
                } else if (along > 0.9f) {
                    force1 = ai->turnForce;
                }
            }
            if (ai->flyerFlags & FLYER_CLOSE) {
                force1 *= 3.5f;
            } else if (covered) {
                force1 *= 10.0f;
            }
            if (ai->flyerFlags & FLYER_LEFT) {
                force.x += dirZ * force1;
                force.z -= dirX * force1;
            } else {
                force.x -= dirZ * force1;
                force.z += dirX * force1;
            }
        }
        force.x += dirX * error;
        force.z += dirZ * error;
        force1 = body->velocity.x - gCameraTarget[ai->target].velocity->x;
        dx = damping * force1;
        dz = damping * (body->velocity.z - gCameraTarget[ai->target].velocity->z);
        force.x -= dx;
        force.z -= dz;
        if (ai->camera->actor && gSimuTick >= 3600 && ai->camera->actor->touching &&
            CameraAI_CalculateSoftCollisionVector(ai->camera->actor, ai->camera->actor->touching, &push, &depth)) {
            length = 1.0f / body->speed;
            Vec_Scale(&slide, &body->velocity, length);
            Vec_Project(&slide, &push, &slide);
            Vec_Sub(&slide, &slide, &push);
            length = Vec_Length3(&slide);
            if (length > 1e-6f) {
                Vec_Scale3(&slide, &slide, 1.0f / length);
            }
            if (length > 0.01f) {
                Vec_Scale(&push, &slide, depth);
            }
            Vec_Scale(&push, &push, 50.0f * body->weight);
            Vec_Add(&force, &push, &force);
        }
        Physics_AddForce(body, &force);
        Vec_CrossTo(&torque, &way, &body->matrix.row[2]);
        if (ai->flyerFlags & FLYER_CLOSE) {
            Vec_Scale(&torque, &torque, 25651.61f);
        } else {
            Vec_Scale(&torque, &torque, 17101.072f);
        }
        total = &body->torque;
        Vec_Add(total, &torque, total);
        Vec_Scale(&v, &body->matrix.row[2], 5700.3574f * -body->matrix.row[0].y);
        Vec_Add(total, &v, total);
        Vec_ScaleBy(&torque, -2500.0f, &body->spin);
        Vec_Add(total, &torque, total);
        length = -Vec_GetCosine2(&way, &body->matrix.row[0]);
        torque.z = 8550.536f * length;
        torque.w = 0.0f;
        torque.y = 0.0f;
        torque.x = 0.0f;
        body->flags |= PHYSICS_LOCAL_TORQUE;
        Vec_Add(&body->localTorque, &torque, &body->localTorque);
        body->simulate(body, dt);
    } else if (giSavedCamera[player] >= 0) {
        list = &gPlayerCameraAIList[player];
        saved = list->cameras[giSavedCamera[player]];
        if (saved->getMatrix && saved->getMatrix(saved, player, &ideal)) {
            Vec_Sub(&v, &body->matrix.row[3], &ideal.row[3]);
            Vec_AddScaledTo(&body->matrix.row[3], &body->matrix.row[3], &v, 0.1f);
            Vec_Sub(&v, &body->matrix.row[2], &ideal.row[2]);
            Vec_AddScaledTo(&body->matrix.row[2], &body->matrix.row[2], &v, 0.1f);
            Vec_Normalize(&body->matrix.row[2], &body->matrix.row[2]);
            Vec_Sub(&v, &body->matrix.row[0], &ideal.row[0]);
            Vec_AddScaledTo(&body->matrix.row[0], &body->matrix.row[0], &v, 0.1f);
            Vec_Cross(&body->matrix.row[1], &body->matrix.row[2], &body->matrix.row[0]);
            Vec_Normalize(&body->matrix.row[1], &body->matrix.row[1]);
            Vec_Cross(&body->matrix.row[0], &body->matrix.row[1], &body->matrix.row[2]);
            ClearQuad(&body->velocity);
            ClearQuad(&body->spin);
        }
    }
    if (collision->terrain) {
        collision->terrain(collision, &body->matrix.row[3]);
    }
    if (collision->flags & COLLISION_OFF_TRACK) {
        Collider_RegainWorldPosition(0, collision, body);
        if ((collision->flags & COLLISION_OFF_TRACK) && gCameraTarget[ai->target].matrix) {
            CopyQuad(&body->matrix.row[3], &gCameraTarget[ai->target].matrix->row[3]);
        }
    }
    CAMERA_FULL_BLUR(ai);
    Mat_CopyTo(&ai->body->matrix, &ai->camera->CAMERA_MATRIX);
    FLYER_CLEAR_FORCES(ai);
    CAMERA_FIND_TERRAIN(ai, 1624);
    CopyQuadTo(&ai->body->velocity, &ai->velocity);
}

CameraAI *CameraAI_CreateFlyerCamera(FlyerCameraInit *init)
{
    VectorClusterColliderInit clusterInit;
    VectorClusterColliderInit *cluster;
    SphericalPhysicsInit sphere;
    FlyerCameraAI *ai = Circular_MemAllocFunc(sizeof(FlyerCameraAI), 2, OBJECT_ALIGN);

    CameraAI_InitObject((CameraAI *)ai, &init->base);
    cluster = &clusterInit;
    cluster->poly = Circular_MemAllocFunc(4, 2, OBJECT_ALIGN);
    cluster->flags = 0x80000047;
    cluster->box.minX = -0.1875f;
    cluster->box.maxX = 0.1875f;
    cluster->box.minY = -0.1875f;
    cluster->box.maxY = 0.1875f;
    cluster->box.minZ = -0.1875f;
    cluster->box.maxZ = 0.1875f;
    cluster->box.half[0] = 0.1875f;
    cluster->box.half[1] = 0.1875f;
    cluster->box.half[2] = 0.1875f;
    Vec_SetOrigin(&cluster->box.middle);
    cluster->objectBounce = 0.5f;
    cluster->objectFriction = 0.0f;
    cluster->fenceBounce = cluster->objectBounce;
    cluster->fenceLimit = 150.0f;
    cluster->fenceFriction = cluster->objectFriction / 4.0f;
    cluster->fenceTorque = 0.5f;
    cluster->groundBounce = cluster->objectBounce;
    cluster->groundLimit = 150.0f;
    cluster->groundFriction = cluster->objectFriction;
    cluster->groundTorque = 0.5f;
    clusterInit.corners[0].x = cluster->box.maxX;
    clusterInit.corners[0].y = cluster->box.maxY;
    clusterInit.corners[0].z = cluster->box.maxZ;
    clusterInit.corners[0].w = 1.0f;
    clusterInit.corners[1].x = cluster->box.minX;
    clusterInit.corners[1].y = cluster->box.maxY;
    clusterInit.corners[1].z = cluster->box.maxZ;
    clusterInit.corners[1].w = 1.0f;
    clusterInit.corners[2].x = cluster->box.minX;
    clusterInit.corners[2].y = cluster->box.minY;
    clusterInit.corners[2].z = cluster->box.maxZ;
    clusterInit.corners[2].w = 1.0f;
    clusterInit.corners[3].x = cluster->box.maxX;
    clusterInit.corners[3].y = cluster->box.minY;
    clusterInit.corners[3].z = cluster->box.maxZ;
    clusterInit.corners[3].w = 1.0f;
    clusterInit.corners[4].x = cluster->box.minX;
    clusterInit.corners[4].y = cluster->box.minY;
    clusterInit.corners[4].z = cluster->box.minZ;
    clusterInit.corners[4].w = 1.0f;
    clusterInit.corners[5].x = cluster->box.maxX;
    clusterInit.corners[5].y = cluster->box.minY;
    clusterInit.corners[5].z = cluster->box.minZ;
    clusterInit.corners[5].w = 1.0f;
    clusterInit.corners[6].x = cluster->box.maxX;
    clusterInit.corners[6].y = cluster->box.maxY;
    clusterInit.corners[6].z = cluster->box.minZ;
    clusterInit.corners[6].w = 1.0f;
    clusterInit.corners[7].x = cluster->box.minX;
    clusterInit.corners[7].y = cluster->box.maxY;
    clusterInit.corners[7].z = cluster->box.minZ;
    clusterInit.corners[7].w = 1.0f;
    ai->collision = VectorClusterCollider_Create(cluster);
    sphere.base.flags = 0;
    sphere.base.dampening = 0.0f;
    sphere.base.mass = 1813.6593f;
    sphere.base.maxSpeed = 22.527985f;
    sphere.base.gravity = 2.0115292f;
    CopyQuadTo(&cluster->box.middle, &sphere.base.centerOffset);
    sphere.radius = 0.625f;
    sphere.base.hitMassScale = 1.0f;
    ai->body = SphericalPhysics_Create((SphericalPhysicsInit *)&sphere);
    ai->height = ai->baseHeight = init->height;
    ai->unk_94 = init->unk_2C;
    ai->farForce = init->farForce;
    ai->farDamping = init->farDamping;
    ai->nearForce = init->nearForce;
    ai->nearDamping = init->nearDamping;
    ai->turnForce = init->turnForce;
    ai->stillForce = init->stillForce;
    ai->heightDamping = init->heightDamping;
    ai->lift = init->lift;
    ai->simulate = (CameraAISimulateFunc)CameraAI_SimulateFlyerCamera;
    ai->init = (CameraAIInitFunc)CameraAI_InitFlyerCamera;
    ai->minDistance = init->minDistance;
    ai->maxDistance = init->maxDistance;
    ai->flyerFlags = init->flyerFlags;
    return (CameraAI *)ai;
}

#ifdef VERSION_RELEASE
STATIC void CameraAI_SelectFlyerCamera(s32 player)
{
    ReplayAICameraList_Set(player, 2);
}
#else
#define CameraAI_SelectFlyerCamera(player) ReplayAICameraList_Set(player, 2)
#endif

STATIC void CameraAI_SimulateMountedWatchCamera(WatchCameraAI *ai, s32 player, f32 dt)
{
    Vehicle *vehicle;
    VehicleAssembly *assembly;
    f32 blur, offset, height;

    if (ai->camera && gCameraTarget[ai->target].matrix) {
        if (ai->onWheel & 1) {
            vehicle = gCameraTarget[ai->target].vehicle;
            if (vehicle->flags & OBJECT_VEHICLE) {
                assembly = vehicle->assembly;
                if (assembly->mounts.row[ai->wheels[ai->watchPoint]].x < 0.0f) {
                    offset = -(&vehicle->suspension.wheelHalfWidth.x)[ai->wheels[ai->watchPoint]];
                } else {
                    offset = (&vehicle->suspension.wheelHalfWidth.x)[ai->wheels[ai->watchPoint]];
                }
                ai->matrices[ai->watchPoint].row[3].x =
                    offset + (ai->offsets[ai->watchPoint].x + assembly->mounts.row[ai->wheels[ai->watchPoint]].x);
                ai->matrices[ai->watchPoint].row[3].z =
                    ai->offsets[ai->watchPoint].z + assembly->mounts.row[ai->wheels[ai->watchPoint]].z;
                ai->matrices[ai->watchPoint].row[3].y =
                    ai->offsets[ai->watchPoint].y + assembly->mounts.row[ai->wheels[ai->watchPoint]].y;
            }
        }
        Mat_Load(&ai->matrices[ai->watchPoint]);
        Mat_MulLoaded(&ai->camera->CAMERA_MATRIX, gCameraTarget[ai->target].matrix);
        height = 0.09375f;
        if (Camera_KeepOnTrack((CameraAI *)ai, &gCameraTarget[ai->target].matrix->row[3], 1, height)) {
            CameraAI_SelectFlyerCamera(player);
        }
        if ((ai->camera->actor && ai->camera->actor->touching) ||
            (gCameraTarget[ai->target].vehicle->flags & OBJECT_LOOSE)) {
            CameraAI_SelectFlyerCamera(player);
        }
        if (ai->blurX != 0.0f || ai->blurZ != 0.0f) {
            if (gCameraTarget[ai->target].vehicle->flags & OBJECT_ON_GROUND) {
                blur = gCameraTarget[ai->target].vehicle->body->speed / 15.769588f;
                if (blur > 1.0f) {
                    blur = 1.0f;
                }
            } else {
                blur = 0.0f;
            }
            ai->currentBlurX = ai->blurX * blur;
            ai->currentBlurZ = ai->blurZ * blur;
        }
        CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->velocity);
    } else {
        ClearQuad(&ai->velocity);
    }
}

STATIC void CameraAI_InitMountedWatchCamera(WatchCameraAI *ai)
{
    if (ai->numWatchPoints > 1) {
        ai->watchPoint = Misc_Rand2() & 1 ? 0 : 1;
    }
}

CameraAI *CameraAI_CreateMountedWatchCamera(WatchCameraInit *init)
{
    s32 i;
    WatchCameraAI *ai;

    ai = Circular_MemAllocFunc(sizeof(WatchCameraAI), 2, OBJECT_ALIGN);
    CameraAI_InitObject((CameraAI *)ai, &init->base);
    ai->numWatchPoints = init->numWatchPoints;
    ai->watchPoint = 0;
    for (i = 0; i < ai->numWatchPoints; i++) {
        mat44flt_EulerAngles(init->a[i], init->b[i], init->c[i], &ai->matrices[i]);
        CopyQuad(&ai->matrices[i].row[3], &init->offsets[i]);
        CopyQuadTo(&init->offsets[i], &ai->offsets[i]);
        ai->wheels[i] = init->wheels[i];
    }
    ai->onWheel = init->onWheel;
    ai->blurZ = init->base.blurZ;
    ai->simulate = (CameraAISimulateFunc)CameraAI_SimulateMountedWatchCamera;
    ai->init = (CameraAIInitFunc)CameraAI_InitMountedWatchCamera;
    return (CameraAI *)ai;
}

STATIC void CameraAI_GetFollowerInfo(FollowerCameraAI *ai, f32 *back, f32 *up, f32 *lookUp)
{
    Vehicle *vehicle = gCameraTarget[ai->target].vehicle;

    *back = ai->back;
    *up = ai->up;
    *lookUp = ai->lookUp;
    if (vehicle->flags & OBJECT_VEHICLE) {
#ifdef VERSION_RELEASE
        switch (gCarSetup.cars[vehicle->car->selection].carType) {
        case CAR_TYPE_BAGO:
            *back -= 0.3125f;
            *up += 0.40625f;
            *lookUp += 0.09375f;
            break;
        case CAR_TYPE_THOR:
            *back -= 0.3125f;
            *up += 0.15625f;
            *lookUp += 0.03125f;
            break;
        case CAR_TYPE_ROAD_CAPTAIN:
            if (gNumPlayers > 1) {
                *up += 0.046875f;
                *lookUp += 0.03125f;
            } else {
                *lookUp += 0.03125f;
            }
            break;
        case CAR_TYPE_HOG_EN_ATOR:
        case CAR_TYPE_SPORTICUS:
            if (gNumPlayers > 1) {
                *up += 0.109375f;
                *lookUp += 0.0625f;
            } else {
                *up += 0.0625f;
                *lookUp += 0.0625f;
            }
            break;
        case CAR_TYPE_VAN_GO:
        case CAR_TYPE_VAN_ITTY:
            if (gNumPlayers > 1) {
                *up += 0.09375f;
                *lookUp += 0.046875f;
            } else {
                *up += 0.046875f;
                *lookUp += 0.03125f;
            }
            break;
        }
    }
#else
        switch (gCarSetup.cars[vehicle->car->selection].carType) {
        case CAR_TYPE_BAGO:
            *back -= 0.3125f;
            *up += 0.375f;
            *lookUp += 0.0625f;
            break;
        case CAR_TYPE_THOR:
            *back -= 0.25f;
            *up += 0.125f;
            break;
        }
    }
#endif
    ai->distance = sqrtf(*back * *back + *up * *up);
}

#ifdef VERSION_RELEASE
STATIC void CameraAI_SimulateFollower(FollowerCameraAI *ai, s32 player, f32 dt)
{
    Vehicle *vehicle;
    s32 rigid;
    f32 back, up, lookUp, stiffness, distance, dot, damping, force, scale, speed;
    Vehicle *object;
    Vec4 way;
    Vec4 goal;
    Vec4 v;
    Vec4 error;
    Vec4 change;
    Vec4 drag;
    Vec4 position;
    Vec4 last;
    Vec4 push;
    Vec4 *pushed;
    Vec4 part;
    f32 depth;

    if (ai->camera && gCameraTarget[ai->target].matrix) {
        vehicle = gCameraTarget[ai->target].vehicle;
        rigid = ai->followFlags & 1 ? 1 : 0;
        back = ai->carBack;
        up = ai->carUp;
        lookUp = ai->carLookUp;
        CopyQuadTo(&ai->camera->CAMERA_MATRIX.row[3], &last);
        if (vehicle->flags & OBJECT_TUMBLING) {
            stiffness = ai->stiffness;
            ai->strength = 0.0f;
        } else if (ai->strength != 1.0f) {
            if (rigid) {
                stiffness = ai->strength * ai->stiffness;
            } else {
                stiffness = ai->stiffness;
            }
            ai->strength += 0.5f * dt;
            if (ai->strength > 1.0f) {
                ai->strength = 1.0f;
            }
        } else {
            stiffness = ai->stiffness;
        }
        if (!rigid && (vehicle->flags & OBJECT_TUMBLING)) {
            object = gCameraTarget[ai->target].vehicle;
            if (!object) {
                goto normalize;
            }
            speed = sqrtf(object->body->velocity.x * object->body->velocity.x +
                          object->body->velocity.z * object->body->velocity.z);
            CopyQuad(&goal, &gCameraTarget[ai->target].matrix->row[3]);
            if (speed > 0.625f) {
normalize:
                Vec_Normalize(&v, gCameraTarget[ai->target].velocity);
            } else if (PhysicsInterface_GetTrackDirection(&object->body->matrix.row[3], &v)) {
                /*
                 * BUG (release only): When a tumbling car is almost stopped, the code gets the direction of the
                 * track, but then replaces it with the direction of the velocity. The condition is inverted, thus the
                 * track direction has no effect. The camera goes behind a direction that is not stable at low speed.
                 */
                goto normalize;
            }
            Vec_AddScaled(&goal, &v, &goal, back);
            goal.y += up;
        } else {
            Vec_AddScaledTo(&goal, &gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[ai->axis], back);
            Vec_AddScaledTo(&goal, &goal, &gCameraTarget[ai->target].matrix->row[1], up);
            goal.w = 1.0f;
            if (!(vehicle->flags & OBJECT_TUMBLING) && Vec_Length3(gCameraTarget[ai->target].velocity) < 1.5018656f) {
                Vec_AddScaledTo(&v, &gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[ai->axis], back);
                if (TrkInfo_CollideWithFenceFunc(&gCameraTarget[ai->target].matrix->row[3], &v, NULL, "UCamAI.c",
                                                 1944)) {
                    stiffness = 0.0f;
                }
            }
        }
        Vec_SubTo(&way, &ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3]);
        VEC_NORMALIZE_SAFELY(way, distance);
        if (rigid) {
            Vec_Scale(&v, &way, ai->distance);
            Vec_AddInto(&gCameraTarget[ai->target].matrix->row[3], &v, &ai->camera->CAMERA_MATRIX.row[3]);
        } else if (distance < 0.9375f) {
            Vec_Scale(&v, &way, 0.9375f);
            Vec_AddInto(&gCameraTarget[ai->target].matrix->row[3], &v, &ai->camera->CAMERA_MATRIX.row[3]);
        }
        Vec_Sub(&error, &ai->camera->CAMERA_MATRIX.row[3], &goal);
        distance = Vec_Length3(&error);
        if (distance > 3.125f) {
            Vec_Scale3(&error, &error, 1.25f / distance);
        }
        Vec_Scale(&change, &error, stiffness);
        damping = ai->damping;
        if (ai->camera->actor && ai->camera->actor->touching &&
            (ai->camera->actor->touching->type == ACTOR_PLAYER_CAR || ai->camera->actor->touching->type == ACTOR_AI_CAR)) {
            s32 carType = gCarSetup.cars[((Vehicle *)ai->camera->actor->touching->vehicle)->car->selection].carType;

            if (carType == CAR_TYPE_THOR) {
                force = 100.0f;
                scale = 1.0f;
            } else if (carType == CAR_TYPE_BAGO) {
                force = 2000.0f;
                scale = 3.5f;
            } else {
                goto pushed;
            }
            if (CameraAI_CalculateSoftCollisionVector(ai->camera->actor, ai->camera->actor->touching, &push, &depth)) {
                pushed = &push;
                Vec_Scale(pushed, pushed, force);
                Vec_Add(&change, &push, &change);
                damping *= scale;
            }
        }
pushed:
        if (!rigid) {
            Vec_Sub(&v, &ai->speed, gCameraTarget[ai->target].velocity);
            Vec_AddScaledInto(&change, &v, 1.0f, &change);
        }
        Vec_Scale(&v, &ai->speed, dt);
        Vec_Add(&position, &v, &ai->camera->CAMERA_MATRIX.row[3]);
        Vec_Scale(&change, &change, dt);
        Vec_Sub(&drag, &position, &ai->camera->CAMERA_MATRIX.row[3]);
        Vec_Scale(&drag, &drag, damping);
        Vec_Add(&change, &drag, &change);
        Vec_Add(&ai->speed, &change, &ai->speed);
        Vec_Scale(&v, &ai->speed, dt);
        if (!(gCameraTarget[ai->target].vehicle->flags & OBJECT_TUMBLING) || !rigid) {
            Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &v, &position);
        }
        Vec_SubTo(&way, &ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3]);
        VEC_NORMALIZE_SAFELY(way, distance);
        if (rigid) {
            if (ai->axis == 2 && gCameraTarget[ai->target].matrix &&
                (!gCameraTarget[ai->target].vehicle ||
                 !(gCameraTarget[ai->target].vehicle->flags & OBJECT_TUMBLING))) {
                dot = Vec_Dot(&way, &gCameraTarget[ai->target].matrix->row[2]);
                if ((ai->followFlags & 2) && dot > -0.8125f) {
                    Vec_Scale(&part, &gCameraTarget[ai->target].matrix->row[2], dot);
                    Vec_Sub(&way, &part, &way);
                    Vec_Scale(&part, &gCameraTarget[ai->target].matrix->row[2], -0.8125f);
                    Vec_Add(&way, &part, &way);
                    Vec_Normalize(&way, &way);
                }
            }
            Vec_Scale(&v, &way, ai->distance);
            Vec_AddInto(&gCameraTarget[ai->target].matrix->row[3], &v, &ai->camera->CAMERA_MATRIX.row[3]);
        } else if (distance < 0.9375f) {
            Vec_Scale(&v, &way, 0.9375f);
            Vec_AddInto(&gCameraTarget[ai->target].matrix->row[3], &v, &ai->camera->CAMERA_MATRIX.row[3]);
        } else if (distance > 3.75f) {
            Vec_AddScaledInto(&gCameraTarget[ai->target].matrix->row[3], &way, 3.75f, &ai->camera->CAMERA_MATRIX.row[3]);
        }
        Camera_KeepOnTrack((CameraAI *)ai, &gCameraTarget[ai->target].matrix->row[3], 1, up);
        CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &v);
        v.y += lookUp;
        Camera_LookAtTarget(&ai->camera->CAMERA_MATRIX.row[3], &v, &ai->camera->CAMERA_MATRIX);
        CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->velocity);
    }
    CAMERA_FULL_BLUR(ai);
}
#else
STATIC void CameraAI_SimulateFollower(FollowerCameraAI *ai, s32 player, f32 dt)
{
    Vehicle *vehicle;
    s32 rigid;
    f32 back, up, lookUp, stiffness, distance, dot;
    Vec4 way;
    Vec4 goal;
    Vec4 v;
    Vec4 error;
    Vec4 change;
    Vec4 drag;
    Vec4 position;
    Vec4 last;
    Vec4 push;
    Vec4 *pushed;
    Vec4 part;
    f32 depth;

    if (ai->camera && gCameraTarget[ai->target].matrix) {
        vehicle = gCameraTarget[ai->target].vehicle;
        rigid = ai->followFlags & 1 ? 1 : 0;
        back = ai->carBack;
        up = ai->carUp;
        lookUp = ai->carLookUp;
        CopyQuadTo(&ai->camera->CAMERA_MATRIX.row[3], &last);
        if (vehicle->flags & OBJECT_TUMBLING) {
            stiffness = ai->stiffness;
            ai->strength = 0.0f;
        } else if (ai->strength != 1.0f) {
            if (rigid) {
                stiffness = ai->strength * ai->stiffness;
            } else {
                stiffness = ai->stiffness;
            }
            ai->strength += 0.5f * dt;
            if (ai->strength > 1.0f) {
                ai->strength = 1.0f;
            }
        } else {
            stiffness = ai->stiffness;
        }
        if (!rigid && (vehicle->flags & OBJECT_TUMBLING)) {
            CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &goal);
            Vec_Normalize(&v, gCameraTarget[ai->target].velocity);
            Vec_AddScaledTo(&goal, &goal, &v, back);
            goal.y += up;
        } else {
            Vec_AddScaledTo(&goal, &gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[ai->axis], back);
            Vec_AddScaledTo(&goal, &goal, &gCameraTarget[ai->target].matrix->row[1], up);
            goal.w = 1.0f;
            if (Vec_Length3(gCameraTarget[ai->target].velocity) < 1.5018656f) {
                Vec_AddScaledTo(&v, &gCameraTarget[ai->target].matrix->row[3], &gCameraTarget[ai->target].matrix->row[ai->axis], back);
                if (TrkInfo_CollideWithFenceFunc(&gCameraTarget[ai->target].matrix->row[3], &v, NULL, "UCamAI.c",
                                                 1944)) {
                    stiffness = 0.0f;
                    rigid = 0;
                }
            }
        }
        Vec_SubTo(&way, &ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3]);
        Vec_Normalize(&way, &way);
        if (rigid) {
            Vec_Scale(&v, &way, ai->distance);
            Vec_AddInto(&gCameraTarget[ai->target].matrix->row[3], &v, &ai->camera->CAMERA_MATRIX.row[3]);
        }
        Vec_Sub(&error, &ai->camera->CAMERA_MATRIX.row[3], &goal);
        distance = Vec_Length3(&error);
        if (distance > 3.125f) {
            Vec_Scale3(&error, &error, 1.25f / distance);
        }
        Vec_Scale(&change, &error, stiffness);
        if (ai->camera->actor && ai->camera->actor->touching &&
            CameraAI_CalculateSoftCollisionVector(ai->camera->actor, ai->camera->actor->touching, &push, &depth)) {
            pushed = &push;
            Vec_Scale(pushed, pushed, 100.0f);
            Vec_Add(&change, &push, &change);
        }
        Vec_Scale(&v, &ai->speed, dt);
        Vec_Add(&position, &v, &ai->camera->CAMERA_MATRIX.row[3]);
        Vec_Scale(&change, &change, dt);
        Vec_Sub(&drag, &position, &ai->camera->CAMERA_MATRIX.row[3]);
        Vec_Scale(&drag, &drag, ai->damping);
        Vec_Add(&change, &drag, &change);
        Vec_Add(&ai->speed, &change, &ai->speed);
        Vec_Scale(&v, &ai->speed, dt);
        if (!(gCameraTarget[ai->target].vehicle->flags & OBJECT_TUMBLING) || !rigid) {
            Vec_Add(&ai->camera->CAMERA_MATRIX.row[3], &v, &position);
        }
        Vec_SubTo(&way, &ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3]);
        VEC_NORMALIZE_SAFELY(way, distance);
        if (rigid) {
            if (ai->axis == 2 && gCameraTarget[ai->target].matrix &&
                (!gCameraTarget[ai->target].vehicle ||
                 !(gCameraTarget[ai->target].vehicle->flags & OBJECT_TUMBLING))) {
                dot = Vec_Dot(&way, &gCameraTarget[ai->target].matrix->row[2]);
                if ((ai->followFlags & 2) && dot > -0.8125f) {
                    Vec_Scale(&part, &gCameraTarget[ai->target].matrix->row[2], dot);
                    Vec_Sub(&way, &part, &way);
                    Vec_Scale(&part, &gCameraTarget[ai->target].matrix->row[2], -0.8125f);
                    Vec_Add(&way, &part, &way);
                    Vec_Normalize(&way, &way);
                }
            }
            Vec_Scale(&v, &way, ai->distance);
            Vec_AddInto(&gCameraTarget[ai->target].matrix->row[3], &v, &ai->camera->CAMERA_MATRIX.row[3]);
        } else if (distance > 3.75f) {
            Vec_AddScaledInto(&gCameraTarget[ai->target].matrix->row[3], &way, 3.75f, &ai->camera->CAMERA_MATRIX.row[3]);
        }
        Camera_KeepOnTrack((CameraAI *)ai, &gCameraTarget[ai->target].matrix->row[3], 1, up);
        CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &v);
        v.y += lookUp;
        Camera_LookAtTarget(&ai->camera->CAMERA_MATRIX.row[3], &v, &ai->camera->CAMERA_MATRIX);
        CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->velocity);
    }
    CAMERA_FULL_BLUR(ai);
}
#endif

STATIC s32 CameraAI_GetIdealMatrix(FollowerCameraAI *ai, s32 player, Mat44 *matrix)
{
    Vec4 v;

    if (ai->camera && gCameraTarget[ai->target].matrix) {
        CameraAI_GetFollowerInfo(ai, &ai->carBack, &ai->carUp, &ai->carLookUp);
        Vec_Scale(&matrix->row[3], &gCameraTarget[ai->target].matrix->row[ai->axis], ai->carBack);
        Vec_Scale(&v, &gCameraTarget[ai->target].matrix->row[1], ai->carUp);
        Vec_Add(&matrix->row[3], &matrix->row[3], &v);
        Vec_AddTo(&matrix->row[3], &matrix->row[3], &gCameraTarget[ai->target].matrix->row[3]);
        matrix->row[3].w = 1.0f;
        CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &v);
        v.y += ai->carLookUp;
        Camera_LookAtTarget(&matrix->row[3], &v, matrix);
        return 1;
    }
    return 0;
}

STATIC void CameraAI_InitFollower(FollowerCameraAI *ai, s32 player)
{
    CameraAI_GetIdealMatrix(ai, player, &ai->camera->CAMERA_MATRIX);
    ClearQuad(&ai->speed);
    ai->strength = 1.0f;
}

CameraAI *CameraAI_CreateFollower(FollowerCameraInit *init)
{
    FollowerCameraAI *ai = Circular_MemAllocFunc(sizeof(FollowerCameraAI), 2, OBJECT_ALIGN);

    CameraAI_InitObject((CameraAI *)ai, &init->base);
    ai->simulate = (CameraAISimulateFunc)CameraAI_SimulateFollower;
    ai->init = (CameraAIInitFunc)CameraAI_InitFollower;
    ai->back = ai->carBack = init->back;
    ai->up = ai->carUp = init->up;
    ai->lookUp = ai->carLookUp = init->lookUp;
    ai->stiffness = init->stiffness;
    ai->damping = init->damping;
    ai->axis = init->axis;
    ai->followFlags = init->followFlags;
    ai->getMatrix = (CameraAIMatrixFunc)CameraAI_GetIdealMatrix;
    ClearQuad(&ai->speed);
    if (ai->followFlags & 1) {
        ai->distance = sqrtf(ai->back * ai->back + ai->up * ai->up);
    }
    return (CameraAI *)ai;
}

STATIC void CameraAI_SimulateHelicopterCamera(HelicopterCameraAI *ai, s32 player, f32 dt)
{
    f32 turn;
    f32 x, z;
    s32 angle;
    f32 *table;
    Vec4 offset;

    if (ai->camera && gCameraTarget[ai->target].matrix) {
        turn = ai->angle;
        table = MA_fpSinTable_g;
        angle = FloatToInt(ANGLE_UNITS * turn);
        x = table[angle & 0x3FFF];
        z = table[(angle + 0x1000) & 0x3FFF];
        offset.x = x * ai->radius;
        offset.z = 0.75f * (z * ai->radius);
        offset.y = 0.3125f;
        offset.w = 1.0f;
        ai->angle += ai->speed * dt;
        Mat_Load(gCameraTarget[ai->target].matrix);
        Vec_TransformLoaded(&ai->camera->CAMERA_MATRIX.row[3], &offset);
        if (Camera_KeepOnTrack((CameraAI *)ai, &gCameraTarget[ai->target].matrix->row[3], 1, 0.09375f)) {
            CameraAI_SelectFlyerCamera(player);
        }
        if ((ai->camera->actor && ai->camera->actor->touching) ||
            (gCameraTarget[ai->target].vehicle->flags & OBJECT_LOOSE)) {
            CameraAI_SelectFlyerCamera(player);
        }
        Camera_LookAtTarget(&ai->camera->CAMERA_MATRIX.row[3], &gCameraTarget[ai->target].matrix->row[3], &ai->camera->CAMERA_MATRIX);
        CopyQuadTo(gCameraTarget[ai->target].velocity, &ai->velocity);
    } else {
        ClearQuad(&ai->velocity);
    }
    CAMERA_FULL_BLUR(ai);
}

CameraAI *CameraAI_CreateHelicopterCamera(HelicopterCameraInit *init)
{
    HelicopterCameraAI *ai = Circular_MemAllocFunc(sizeof(HelicopterCameraAI), 2, OBJECT_ALIGN);

    CameraAI_InitObject((CameraAI *)ai, &init->base);
    ai->simulate = (CameraAISimulateFunc)CameraAI_SimulateHelicopterCamera;
    ai->init = NULL;
    ai->radius = init->radius;
    ai->angle = init->angle;
    ai->unk_88 = init->unk_24;
    ai->speed = init->speed;
    return (CameraAI *)ai;
}

void CameraAI_SetVehicleTarget(s32 player, Actor *actor)
{
    Vehicle *vehicle;

    if (actor) {
        vehicle = (Vehicle *)actor->vehicle;
        gCameraTarget[player].matrix = &vehicle->body->matrix;
        gCameraTarget[player].velocity = &vehicle->body->velocity;
        gCameraTarget[player].spin = &vehicle->body->spin;
        gCameraTarget[player].vehicle = (Vehicle *)actor->vehicle;
        gCameraTarget[player].actor = actor;
    } else {
        gCameraTarget[player].matrix = NULL;
        gCameraTarget[player].velocity = NULL;
        gCameraTarget[player].spin = NULL;
        gCameraTarget[player].vehicle = NULL;
        gCameraTarget[player].actor = NULL;
    }
}

void PlayerAICameraList_Clear(AICameraList *list)
{
    list->current = 0;
    list->count = 0;
}

void PlayerAICameraList_Add(AICameraList *list, CameraAI *camera)
{
    if (list->count < 10) {
        list->cameras[list->count++] = camera;
    }
}

void PlayerAICameraList_Next(s32 player)
{
    AICameraList *list;

    if (giSavedCamera[player] == -1 || gSimuTick <= 3599) {
        list = &gPlayerCameraAIList[player];
        list->current++;
        if (list->current >= list->count) {
            list->current = 3;
        }
        CameraAI_Init(list->cameras[list->current], player);
        giSavedCamera[player] = -1;
    }
}

STATIC void PlayerAICameraList_SelectStartCamera(s32 player)
{
    AICameraList *list = &gPlayerCameraAIList[player];

    giSavedCamera[player] = list->current;
    list->current = 2;
    CameraAI_Init(list->cameras[list->current], player);
}

STATIC void PlayerAICameraList_SelectTwisterCamera(s32 player)
{
    AICameraList *list = &gPlayerCameraAIList[player];

    giSavedCamera[player] = list->current;
    list->current = 1;
    CameraAI_Init(list->cameras[list->current], player);
}

STATIC void PlayerAICameraList_RestoreCamera(s32 player)
{
    AICameraList *list = &gPlayerCameraAIList[player];

    list->current = giSavedCamera[player];
    giSavedCamera[player] = -1;
    CameraAI_Init(list->cameras[list->current], player);
}

STATIC void PlayerAICameraList_Update(s32 player, f32 dt)
{
    AICameraList *list;
    CameraAI *ai;
    Vehicle *vehicle;

    if (gCameraTarget[player].actor &&
        (gCameraTarget[player].actor->type == ACTOR_PLAYER_CAR || gCameraTarget[player].actor->type == ACTOR_AI_CAR)) {
        vehicle = (Vehicle *)gCameraTarget[player].actor->vehicle;
        if ((vehicle->flags & OBJECT_TIPPED) && !vehicle->suspension.wheelsOnGround) {
            if (giSavedCamera[player] == -1) {
                if (vehicle->flags & OBJECT_IN_TWISTER) {
                    PlayerAICameraList_SelectTwisterCamera(player);
                } else {
                    vehicle->flags |= OBJECT_TUMBLING;
                }
            }
        } else if (giSavedCamera[player] != -1 && gSimuTick >= 3600) {
            PlayerAICameraList_RestoreCamera(player);
        }
    }
    if (!gLocalPlayers[player]) {
        vehicle = NULL;
    } else {
        vehicle = (Vehicle *)gLocalPlayers[player]->vehicle;
    }
    list = &gPlayerCameraAIList[player];
    if (list->count > 0) {
        ai = list->cameras[list->current];
        AI_CAMERA_UPDATE(ai, player, dt);
    }
}

void PlayerAICameraList_SetupPlayerLists(void)
{
    s32 i;
    CameraAI *ai;
    FlyerCameraInit start;
    FlyerCameraInit twister;
    FlyerCameraInit flyer;
    FollowerCameraInit follower;
    CameraAIInit cockpit;
    FollowerCameraInit loose;

    for (i = 0; i < gNumPlayerView; i++) {
        PlayerAICameraList_Clear(&gPlayerCameraAIList[i]);
        start.base.flags = 0;
        start.base.target = i;
        start.base.fov = 1.3962635f;
        start.base.blurX = 0.15f;
        start.base.blurZ = 0.01f;
        start.minDistance = 1.5625f;
        start.maxDistance = 2.1875f;
        start.flyerFlags = 0;
        start.height = 0.9375f;
        start.unk_2C = 0.9375f;
        start.farForce = 10000.0f;
        start.farDamping = 10000.0f;
        start.nearForce = 20000.0f;
        start.nearDamping = 20000.0f;
        start.turnForce = 12312.772f;
        start.stillForce = 8208.515f;
        start.heightDamping = 3500.0f;
        start.lift = 10.0f;
        ai = CameraAI_CreateFlyerCamera(&start);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        twister.base.flags = 0;
        twister.base.target = i;
        twister.base.fov = 1.3962635f;
        twister.base.blurX = 0.15f;
        twister.base.blurZ = 0.01f;
        twister.minDistance = 3.125f;
        twister.maxDistance = 4.375f;
        twister.flyerFlags = 0;
        twister.height = 0.9375f;
        twister.unk_2C = 0.9375f;
        twister.farForce = 10000.0f;
        twister.farDamping = 10000.0f;
        twister.nearForce = 20000.0f;
        twister.nearDamping = 20000.0f;
        twister.turnForce = 12312.772f;
        twister.stillForce = 8208.515f;
        twister.heightDamping = 3500.0f;
        twister.lift = 10.0f;
        ai = CameraAI_CreateFlyerCamera(&twister);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        flyer.base.flags = 0;
        flyer.base.target = i;
        flyer.base.fov = 1.3962635f;
        flyer.base.blurX = 0.15f;
        flyer.base.blurZ = 0.01f;
        flyer.minDistance = 1.25f;
        flyer.maxDistance = 1.25f;
        flyer.flyerFlags = FLYER_START;
        flyer.height = 0.5f;
        flyer.unk_2C = 0.9375f;
        flyer.farForce = 12500.0f;
        flyer.farDamping = 6000.0f;
        flyer.nearForce = 10000.0f;
        flyer.nearDamping = 5000.0f;
        flyer.turnForce = 8208.515f;
        flyer.stillForce = 8208.515f;
        flyer.heightDamping = 6250.0f;
        flyer.lift = 15.0f;
        ai = CameraAI_CreateFlyerCamera(&flyer);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        follower.base.flags = 0;
        follower.base.target = i;
        follower.base.blurX = 0.1f;
        follower.base.blurZ = 0.0f;
        follower.stiffness = 60.0f;
        follower.damping = 20.0f;
        follower.axis = 2;
        follower.followFlags = 1;
        follower.base.fov = 1.3962635f;
        follower.back = -1.25f;
        follower.lookUp = gNumPlayerView > 1 ? 0.171875f : 0.234375f;
        follower.up = gNumPlayerView > 1 ? 0.3125f : 0.375f;
        ai = CameraAI_CreateFollower(&follower);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        follower.back = -1.0f;
        follower.lookUp = gNumPlayerView > 1 ? 0.11875f : 0.0625f;
        follower.up = gNumPlayerView > 1 ? 0.3125f : 0.375f;
        ai = CameraAI_CreateFollower(&follower);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        cockpit.flags = 1;
        cockpit.target = i;
        cockpit.fov = 1.3962635f;
        cockpit.blurX = 0.1f;
        cockpit.blurZ = 0.0f;
        ai = CameraAI_CreateCockpitCamera(&cockpit);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        loose.base.flags = 0;
        loose.base.target = i;
        loose.base.fov = 1.3962635f;
        loose.base.blurX = 0.1f;
        loose.base.blurZ = 0.0f;
        loose.stiffness = 120.0f;
        loose.damping = 25.0f;
        loose.axis = 2;
        loose.followFlags = 0;
        loose.back = -1.25f;
        loose.lookUp = gNumPlayerView > 1 ? 0.234375f : 0.234375f;
        loose.up = gNumPlayerView > 1 ? 0.34375f : 0.5f;
        ai = CameraAI_CreateFollower(&loose);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        PlayerAICameraList_Add(&gPlayerCameraAIList[i], ai);
        if (gNumPlayerView > 1) {
            gPlayerCameraAIList[i].current = gFEData.camera[1 + i];
        } else {
            gPlayerCameraAIList[i].current = gFEData.camera[i];
        }
        PlayerAICameraList_SelectStartCamera(i);
    }
}

void ReplayAICameraList_Clear(AICameraList *list)
{
    list->current = 0;
    list->count = 0;
}

void ReplayAICameraList_Add(AICameraList *list, CameraAI *camera)
{
    if (list->count < 10) {
        list->cameras[list->count++] = camera;
    }
}

void ReplayAICameraList_Set(s32 player, s32 camera)
{
    AICameraList *list = &gReplayCameraAIList[player];

    list->current = camera;
    CameraAI_Init(list->cameras[camera], player);
}

STATIC void ReplayAICameraList_SelectTwisterCamera(s32 player)
{
    AICameraList *list = &gReplayCameraAIList[player];

    REPLAY_SAVED_CAMERA[player] = list->current;
    list->current = 8;
    CameraAI_Init(list->cameras[list->current], player);
}

STATIC void ReplayAICameraList_RestoreCamera(s32 player)
{
    AICameraList *list = &gReplayCameraAIList[player];

    list->current = REPLAY_SAVED_CAMERA[player];
    REPLAY_SAVED_CAMERA[player] = -1;
    CameraAI_Init(list->cameras[list->current], player);
}

STATIC void ReplayAICameraList_Update(s32 player, f32 dt)
{
    AICameraList *list;
    CameraAI *ai;
    Vehicle *vehicle;

    if (!gbFinishLineCameraSelected[player]) {
        if (gCameraTarget[player].actor && (gCameraTarget[player].actor->type == ACTOR_PLAYER_CAR ||
                                            gCameraTarget[player].actor->type == ACTOR_AI_CAR)) {
            vehicle = (Vehicle *)gCameraTarget[player].actor->vehicle;
            if (vehicle->flags & OBJECT_TIPPED) {
                if (REPLAY_SAVED_CAMERA[player] == -1) {
                    if (vehicle->flags & OBJECT_IN_TWISTER) {
                        ReplayAICameraList_SelectTwisterCamera(player);
                    } else {
                        vehicle->flags |= OBJECT_TUMBLING;
                    }
                }
            } else if (REPLAY_SAVED_CAMERA[player] != -1) {
                /*
                 * FIXED BUG (prototype only): The race cameras and the replay cameras use the same variable for the
                 * saved camera. At the start of a replay or a demo, it has the number of a race camera. The code uses
                 * this number in the replay list and replaces the camera of the zone. The release has a second
                 * variable for replays.
                 */
                ReplayAICameraList_RestoreCamera(player);
            }
        }
        CameraAI_CheckForZoneChange(player, gCameraTarget[player].vehicle);
    }
    if (!gLocalPlayers[player]) {
        vehicle = NULL;
    } else {
        vehicle = (Vehicle *)gLocalPlayers[player]->vehicle;
    }
    list = &gReplayCameraAIList[player];
    if (list->count > 0) {
        ai = list->cameras[list->current];
        AI_CAMERA_UPDATE(ai, player, dt);
    }
}

void ReplayAICameraList_SetupLists(void)
{
    s32 i;
    CameraAI *ai;
    ZoneCameraInit zone;
    WatchCameraInit front;
    FlyerCameraInit flyer;
    HelicopterCameraInit helicopter;
    FollowerCameraInit follower;
    CameraAIInit cockpit;
    WatchCameraInit wheels;
    WatchCameraInit sides;
    FlyerCameraInit twister;

    for (i = 0; i < gNumPlayerView; i++) {
        ReplayAICameraList_Clear(&gReplayCameraAIList[i]);
        zone.base.flags = 0;
        zone.base.target = i;
        zone.base.fov = 1.3962635f;
        zone.base.blurX = 0.0f;
        zone.base.blurZ = 0.0f;
        zone.zoneFlags = ZONE_CAMERA_PLACE;
        ai = CameraAI_CreateZoneCamera(&zone);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        front.base.flags = 0;
        front.base.target = i;
        front.base.fov = 1.3962635f;
        front.base.blurX = 0.4f;
        front.base.blurZ = 0.03f;
        front.a[0] = PI;
        front.b[0] = 0.0f;
        front.c[0] = 0.0f;
        front.offsets[0].x = 0.3125f;
        front.offsets[0].y = 0.0f;
        front.offsets[0].z = 0.78125f;
        front.offsets[0].w = 1.0f;
#ifdef VERSION_RELEASE
        front.a[1] = 3.6651917f;
        front.b[1] = 0.31415927f;
        front.c[1] = 0.0f;
        front.offsets[1].x = 0.4375f;
        front.offsets[1].y = 0.25f;
        front.offsets[1].z = 0.625f;
        front.offsets[1].w = 1.0f;
        front.numWatchPoints = 2;
#else
        front.numWatchPoints = 1;
#endif
        front.onWheel = 0;
        ai = CameraAI_CreateMountedWatchCamera(&front);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        flyer.base.flags = 0;
        flyer.base.target = i;
        flyer.base.fov = 1.3962635f;
        flyer.base.blurX = 0.15f;
        flyer.base.blurZ = 0.01f;
        flyer.minDistance = 1.5625f;
        flyer.maxDistance = 2.1875f;
        flyer.flyerFlags = 0;
        flyer.height = 0.4375f;
        flyer.unk_2C = 0.9375f;
        flyer.farForce = 10000.0f;
        flyer.farDamping = 10000.0f;
        flyer.nearForce = 20000.0f;
        flyer.nearDamping = 20000.0f;
        flyer.turnForce = 12312.772f;
        flyer.stillForce = 6156.386f;
        flyer.heightDamping = 3500.0f;
        flyer.lift = 10.0f;
        ai = CameraAI_CreateFlyerCamera(&flyer);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        helicopter.base.flags = 0;
        helicopter.base.target = i;
        helicopter.base.fov = 1.3962635f;
        helicopter.base.blurX = 0.0f;
        helicopter.base.blurZ = 0.0f;
        helicopter.radius = 1.5625f;
        helicopter.angle = 0.0f;
        helicopter.unk_24 = 0.0f;
        helicopter.speed = PI / 16.0f;
        ai = CameraAI_CreateHelicopterCamera(&helicopter);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        follower.base.flags = 0;
        follower.base.target = i;
        follower.base.fov = 1.3962635f;
        follower.base.blurX = 0.0f;
        follower.base.blurZ = 0.0f;
        follower.back = -1.171875f;
        follower.up = 0.546875f;
        follower.lookUp = 0.0f;
        follower.stiffness = 90.0f;
        follower.damping = 20.0f;
        follower.axis = 2;
        follower.followFlags = 3;
        ai = CameraAI_CreateFollower(&follower);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        cockpit.flags = 1;
        cockpit.target = i;
        cockpit.fov = 1.3962635f;
        cockpit.blurX = 0.0f;
        cockpit.blurZ = 0.0f;
        ai = CameraAI_CreateCockpitCamera(&cockpit);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        wheels.base.flags = 0;
        wheels.base.target = i;
        wheels.base.fov = 1.3962635f;
        wheels.base.blurX = 0.4f;
        wheels.base.blurZ = 0.03f;
        wheels.a[0] = 0.0f;
        wheels.b[0] = 0.0f;
        wheels.c[0] = 0.0f;
        wheels.offsets[0].x = 0.15625f;
        wheels.offsets[0].y = 0.03125f;
        wheels.offsets[0].z = -0.28125f;
        wheels.offsets[0].w = 1.0f;
        wheels.a[1] = 0.0f;
        wheels.b[1] = 0.0f;
        wheels.c[1] = 0.0f;
        wheels.offsets[1].x = -0.15625f;
        wheels.offsets[1].y = 0.03125f;
        wheels.offsets[1].z = -0.28125f;
        wheels.offsets[1].w = 1.0f;
        wheels.numWatchPoints = 2;
        wheels.wheels[0] = 0;
        wheels.wheels[1] = 1;
        wheels.onWheel = 1;
        ai = CameraAI_CreateMountedWatchCamera(&wheels);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        sides.base.flags = 0;
        sides.base.target = i;
        sides.base.fov = 1.3962635f;
        sides.base.blurX = 0.4f;
        sides.base.blurZ = 0.03f;
        sides.a[0] = PI;
        sides.b[0] = -0.2617994f;
        sides.c[0] = 0.0f;
        sides.offsets[0].x = 0.0f;
        sides.offsets[0].y = -0.05f;
        sides.offsets[0].z = 0.9375f;
        sides.offsets[0].w = 1.0f;
#ifdef VERSION_RELEASE
        sides.numWatchPoints = 1;
#else
        sides.a[1] = 3.6651917f;
        sides.b[1] = 0.31415927f;
        sides.c[1] = 0.0f;
        sides.offsets[1].x = 0.4375f;
        sides.offsets[1].y = 0.25f;
        sides.offsets[1].z = 0.625f;
        sides.offsets[1].w = 1.0f;
        sides.numWatchPoints = 2;
#endif
        sides.onWheel = 0;
        ai = CameraAI_CreateMountedWatchCamera(&sides);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
        twister.base.flags = 0;
        twister.base.target = i;
        twister.base.fov = 1.3962635f;
        twister.base.blurX = 0.15f;
        twister.base.blurZ = 0.01f;
        twister.minDistance = 3.125f;
        twister.maxDistance = 4.375f;
        twister.flyerFlags = 0;
        twister.height = 0.9375f;
        twister.unk_2C = 0.9375f;
        twister.farForce = 10000.0f;
        twister.farDamping = 10000.0f;
        twister.nearForce = 20000.0f;
        twister.nearDamping = 20000.0f;
        twister.turnForce = 12312.772f;
        twister.stillForce = 6156.386f;
        twister.heightDamping = 3500.0f;
        twister.lift = 10.0f;
        ai = CameraAI_CreateFlyerCamera(&twister);
        CameraAI_SetCamera(ai, gpPlayerCamera[i]);
        ReplayAICameraList_Add(&gReplayCameraAIList[i], ai);
    }
}

void AICamera_AddBlur(s32 player)
{
    CameraAI *ai;
    Vehicle *vehicle;
    f32 x, z;

    if (gReplayMode[player]) {
        ai = gReplayCameraAIList[player].cameras[gReplayCameraAIList[player].current];
    } else {
        ai = gPlayerCameraAIList[player].cameras[gPlayerCameraAIList[player].current];
    }
    x = ai->currentBlurX;
    z = ai->currentBlurZ;
    vehicle = gCameraTarget[ai->target].vehicle;
    if (vehicle && (vehicle->flags & OBJECT_VEHICLE)) {
        if (vehicle->turboTimer > 0.0f) {
            x += 0.3f * 0.5625f * vehicle->turboTimer;
            z += 0.3f * 0.03f * vehicle->turboTimer;
        }
        x = x < 0.0f ? 0.0f : (x > 0.4f ? 0.4f : x);
        z = z < 0.0f ? 0.0f : (z > 0.035f ? 0.035f : z);
    }
    if (x != 0.0f || z != 0.0f) {
        BL_vAddBluringSpriteToViewport(gFrameIndex & 1, 1, x, z);
    }
}

#ifndef VERSION_RELEASE
STATIC void AICamera_UpdateSpyCamera(s32 player)
{
    static f32 cameraYaw;
    static f32 cameraPitch;
    static f32 cameraRoll;
    static f32 cameraDist = 1.0f;
    static Vec4 currentSpyTarget;
    Camera *camera;
    s32 x, sign;
    u8 *stick;
    s32 buttons, yaw, pitch;
    AICameraList *list;
    f32 speed, y, sinYaw, cosYaw, sinPitch, cosPitch;
    f32 *table;
    Vec4 direction;
    Vec4 position;
    Vec4 target;
    TrkPoly *poly;

    stick = Input_GetStickInfo(0);
    buttons = Input_ReadControlPad(0);
    list = &gPlayerCameraAIList[player];
    if (list->count > 0) {
        CameraAI *ai = list->cameras[list->current];

        if (ai && (camera = ai->camera) != NULL) {
            if (gSpyCameraOn & 1) {
                CopyQuadTo(&gCameraTarget[ai->target].matrix->row[3], &currentSpyTarget);
                mat44flt_ExtractEulerAngles(&camera->CAMERA_MATRIX, &cameraYaw, &cameraPitch, &cameraRoll);
            }
            if (buttons & 4) {
                SPY_GET_STICK(x, stick[2]);
                cameraYaw -= SPY_STICK_SPEED * x;
                SPY_GET_STICK(x, stick[3]);
                cameraPitch += SPY_STICK_SPEED * x;
                SPY_GET_STICK(x, stick[0]);
                cameraRoll -= SPY_STICK_SPEED * x;
                SPY_GET_STICK(x, stick[1]);
                cameraDist -= SPY_STICK_SPEED * x;
                if (cameraDist < 0.5f) {
                    cameraDist = 0.5f;
                } else if (cameraDist > 10.0f) {
                    cameraDist = 10.0f;
                }
                if (buttons & 0x100) {
                    cameraYaw = 0.0f;
                    cameraPitch = 0.0f;
                    cameraRoll = 0.0f;
                    cameraDist = 1.0f;
                }
            }
            if (buttons & 1) {
                speed = buttons & 2 ? 16.0f : 2.0f;
                SPY_GET_STICK(x, stick[2]);
                Vec_AddScaled(&currentSpyTarget, &camera->CAMERA_MATRIX.row[0], &currentSpyTarget, SPY_STICK_SPEED * (speed * x));
                SPY_GET_STICK(x, stick[3]);
                Vec_AddScaled(&currentSpyTarget, &camera->CAMERA_MATRIX.row[1], &currentSpyTarget, SPY_STICK_SPEED * (speed * x));
                SPY_GET_STICK(x, stick[1]);
                Vec_AddScaled(&currentSpyTarget, &camera->CAMERA_MATRIX.row[2], &currentSpyTarget, SPY_STICK_SPEED * (speed * x));
            }
            if (buttons & 8) {
                SPY_GET_STICK(x, stick[2]);
                cameraYaw += SPY_STICK_SPEED * x;
                SPY_GET_STICK(x, stick[3]);
                cameraPitch += SPY_STICK_SPEED * x;
                speed = buttons & 2 ? 16.0f : 2.0f;
                SPY_GET_STICK(x, stick[0]);
                Vec_AddScaled(&target, &camera->CAMERA_MATRIX.row[0], &currentSpyTarget, SPY_STICK_SPEED * (speed * x));
                SPY_GET_STICK(x, stick[1]);
                Vec_AddScaled(&target, &camera->CAMERA_MATRIX.row[2], &target, SPY_STICK_SPEED * (speed * x));
                poly = NULL;
                TrkInfo_GetTerrainInfoFunc(&poly, &currentSpyTarget, NULL, "UCamAI.c", 3166);
                if (poly) {
                    poly = NULL;
                    y = TrkInfo_GetTerrainInfoFunc(&poly, &target, NULL, "UCamAI.c", 3169);
                    if (!poly) {
                        CopyQuad(&target, &currentSpyTarget);
                    } else {
                        target.y = 0.05f + y;
                    }
                }
                CopyQuad(&currentSpyTarget, &target);
            }
            poly = NULL;
            TrkInfo_GetTerrainInfoFunc(&poly, &currentSpyTarget, NULL, "UCamAI.c", 3180);
            if (poly) {
                camera->terrain = poly;
            }
            table = MA_fpSinTable_g;
            yaw = Angle_ToInt(cameraYaw);
            sinYaw = table[yaw & 0x3FFF];
            cosYaw = table[(yaw + 0x1000) & 0x3FFF];
            pitch = Angle_ToInt(cameraPitch);
            sinPitch = table[pitch & 0x3FFF];
            cosPitch = table[(pitch + 0x1000) & 0x3FFF];
            direction.x = cosPitch * sinYaw;
            direction.y = -sinPitch;
            direction.z = cosPitch * cosYaw;
            direction.w = 1.0f;
            Vec_AddScaled3(&position, &direction, &currentSpyTarget, -cameraDist);
            Camera_SetYawPitchRollF(camera, 1, cameraYaw, cameraPitch, cameraRoll);
            CopyQuad(&camera->CAMERA_MATRIX.row[3], &position);
            Mat_Copy(&camera->world, &camera->CAMERA_MATRIX);
            Camera_UpdateTransformInfo(camera);
        }
    }
}
#endif

void AICamera_Update(f32 dt)
{
    s32 i, buttons, last;

#ifndef VERSION_RELEASE
    if (gSpyCameraOn & 2) {
        AICamera_UpdateSpyCamera(0);
        return;
    }
#endif
    for (i = 0; i < gNumPlayerView; i++) {
        CameraDummyTarget_Update(i, dt);
        if (!gLocalPlayers[i]) {
            last = 0;
            buttons = 0;
        } else {
            buttons = gLocalPlayers[i]->driver->buttons;
            last = gLocalPlayers[i]->driver->lastButtons;
        }
        if (buttons && (buttons & gUserKeysArray[i].camera) && !(last & gUserKeysArray[i].camera) &&
            !gGlobalsBuffer->replay && !IS_REPLAY_OVER()) {
            PlayerAICameraList_Next(i);
            UAudio_AddCockpitSound(0x22, COCKPIT_SOUND_CHANNEL(i));
        }
        if (gReplayMode[i]) {
            ReplayAICameraList_Update(i, dt);
        } else {
            PlayerAICameraList_Update(i, dt);
        }
    }
}

void AICamera_InitModule(void)
{
    s32 i;

    gpCameraZoneList = NULL;
    gpFinishLineZone = NULL;
    for (i = 0; i < 2; i++) {
        gpCurrentZone[i] = NULL;
        giSavedCamera[i] = -1;
#ifdef VERSION_RELEASE
        giSavedReplayCamera[i] = -1;
#endif
    }
    gReplayMode[1] = 0;
    gReplayMode[0] = 0;
    CameraDummyTarget_InitModule();
}

void AICamera_CloseModule(void)
{
    CameraZone *zone, *next;
    s32 i;

    zone = gpCameraZoneList;
    CameraDummyTarget_CloseModule();
    while (zone) {
        next = zone->next;
        Circular_MemFreeFunc(zone);
        zone = next;
    }
    gpCameraZoneList = NULL;
    for (i = 0; i < gNumPlayerView; i++) {
#ifndef VERSION_RELEASE
        /*
         * FIXED BUG (prototype only): The camera at the finish line sets the replay mode, and nothing clears it
         * before this function. If the player completes the race, the game thus does not keep the camera that the
         * player selected. The next race starts with the old camera. The release always keeps the selection.
         */
        if (!gReplayMode[i])
#endif
        {
            if (gNumPlayerView > 1) {
                gFEData.camera[1 + i] = giSavedCamera[i] != -1 ? (u8)giSavedCamera[i] : (u8)gPlayerCameraAIList[i].current;
            } else {
                gFEData.camera[i] = giSavedCamera[i] != -1 ? (u8)giSavedCamera[i] : (u8)gPlayerCameraAIList[i].current;
            }
#ifdef VERSION_RELEASE
            if (gFEData.camera[i] < 3 || gFEData.camera[i] > 6) {
                gFEData.camera[i] = 3;
            }
#endif
        }
    }
}

CameraZone *CameraAI_AddZone(void)
{
    CameraZone *zone = Circular_MemAllocFunc(sizeof(CameraZone), 2, OBJECT_ALIGN);

    if (!gpCameraZoneList) {
        zone->next = NULL;
    } else {
        zone->next = gpCameraZoneList;
    }
    gpCameraZoneList = zone;
    return zone;
}

STATIC void CameraZone_LinkCameras(void)
{
    CameraZone *scan, *next, *last, *found, *zone;

    last = NULL;
    for (;;) {
        scan = zone = gpCameraZoneList;
        found = NULL;
        for (; scan; scan = scan->next) {
            if (scan->linkID >= 0) {
                found = scan;
                break;
            }
        }
        if (!found) {
            break;
        }
        for (; zone; zone = next) {
            next = zone->next;
            if (found->linkID == zone->id && !found->link) {
                found->link = zone;
                zone->flags |= CAMERA_ZONE_LINKED;
                break;
            }
        }
        found->linkID = -1;
    }
    for (; zone; zone = next) {
        next = zone->next;
        if (zone->flags & (CAMERA_ZONE_LINKED | CAMERA_ZONE_FINISH)) {
            if (zone->flags & CAMERA_ZONE_FINISH) {
                gpFinishLineZone = zone;
            }
            if (zone == gpCameraZoneList) {
                gpCameraZoneList = next;
            } else {
                last->next = next;
            }
            zone->next = NULL;
        } else {
            last = zone;
        }
    }
}

void CameraZone_DownloadInstance(Resource *res)
{
    CameraZoneDef *def;
    CameraZone *zone;
    u32 kinds, type;

    def = (CameraZoneDef *)((u8 *)Resources_GetDataInBuffer(res->data, res->size, 'tACT', res->key2) - 4);
    zone = CameraAI_AddZone();
    zone->priority = def->priority;
    zone->position.x = def->x;
    zone->position.y = def->y;
    zone->position.z = def->z;
    zone->position.w = 1.0f;
    zone->halfWidth = def->width / 2.0f;
    zone->halfLength = def->length / 2.0f;
    zone->offset.x = def->offsetX;
    zone->offset.y = 0.0f;
    zone->offset.z = def->offsetZ;
    zone->pitch = 3.1415927f * def->pitch / 2048.0f;
    zone->yaw = 3.1415927f * def->yaw / 2048.0f;
    zone->fov = 6.2831855f * def->fov / 360.0f;
    type = def->flags & 0x1FF;
    zone->flags = def->zoneFlags;
    zone->blur = def->blur < 0.0f ? 0.0f : (def->blur > 0.4f ? 0.4f : def->blur);
    zone->time = def->time;
    zone->linkID = def->linkID;
    zone->link = NULL;
    zone->id = def->id;
    kinds = type >> 1;
    if (type & 2) {
        kinds = ~kinds;
    }
    zone->cameras = (type & 1) | (kinds & ~1);
    Circular_MemFreeFunc(res);
}

void ReplayCamera_SelectRandomCamera(s32 player, u32 cameras)
{
    s32 i;
    u32 camera;
    AICameraList *list;

    camera = (u32)Misc_Rand2() % 7 + 1;
    if (cameras & 0xFF) {
        list = &gReplayCameraAIList[player];
        for (i = 0; i < 7; i++) {
            if (camera != list->current && ((1 << camera) & cameras)) {
                break;
            }
            camera++;
            if (camera >= 8) {
                camera = 1;
            }
        }
        /*
         * BUG (release and prototype): If the zone permits only the camera that is active now, the loop finds no
         * camera and the variable has its first random value again. The game then usually selects a camera that the
         * zone does not permit. Track MP1 has two zones that permit only one camera.
         */
        ReplayAICameraList_Set(player, camera);
    }
}

CameraAI *AICamera_GetAICamera(s32 player)
{
    AICameraList *list;

    if (gReplayMode[player]) {
        list = &gReplayCameraAIList[player];
        return list->cameras[list->current];
    } else {
        list = &gPlayerCameraAIList[player];
        return list->cameras[list->current];
    }
}

u8 AICamera_DrawCar(s32 camera, void *vehicle)
{
    CameraAI *ai = AICamera_GetAICamera(camera);

    if ((ai->flags & 1) && gCameraTarget[ai->target].vehicle == vehicle) {
        return 0;
    }
    return 1;
}

u8 AICamera_CockpitCamera(s32 camera, void *vehicle)
{
    CameraAI *ai = AICamera_GetAICamera(camera);

    if ((ai->flags & 1) && gCameraTarget[ai->target].vehicle == vehicle) {
        return 0;
    }
    return 1;
}

void ReplayCamera_SelectCamera(s32 player, s32 camera)
{
    gReplayMode[player] = 1;
    ReplayAICameraList_Set(player, camera);
}

void Replay_SetReplayMode(s32 player, s32 on)
{
    AICameraList *list;
    s32 i;

    gReplayMode[player] = on;
    if (on) {
        for (i = 0; i < gNumPlayerView; i++) {
            list = &gReplayCameraAIList[i];
            if (CameraAI_CheckForZoneChange(i, gCameraTarget[i].vehicle)) {
                if (gpCurrentZone[i]) {
                    CameraAI_SetZoneCamera(i, gpCurrentZone[i]);
                } else {
                    CameraAI_Init(list->cameras[list->current], i);
                }
            } else if (!gpCurrentZone[i]) {
                ReplayAICameraList_Set(i, 2);
            }
        }
    } else {
        for (i = 0; i < gNumPlayerView; i++) {
            CameraAI_Init(gPlayerCameraAIList[i].cameras[gPlayerCameraAIList[i].current], i);
        }
    }
}

STATIC s32 CameraAI_InsideZone(Vec4 *position, CameraZone *zone)
{
    f32 halfWidth = zone->halfWidth;
    f32 halfLength = zone->halfLength;

    if (position->x > zone->position.x - halfWidth && position->x < zone->position.x + halfWidth &&
        position->z > zone->position.z - halfLength && position->z < zone->position.z + halfLength) {
        return 1;
    }
    return 0;
}

#ifdef VERSION_RELEASE
#define CAMERA_USE_ZONE() ((u8)Misc_Rand2() >= 0x55u)
#else
#define CAMERA_USE_ZONE() !(Misc_Rand2() & 1)
#endif

STATIC void CameraAI_SelectNewCameraFromZone(s32 player, CameraZone *zone)
{
    if ((zone->cameras & 1) && (!(zone->cameras & ~1) || CAMERA_USE_ZONE())) {
        CameraAI_SetZoneCamera(player, zone);
    } else {
        ReplayCamera_SelectRandomCamera(player, zone->cameras);
    }
}

s32 CameraAI_CheckForZoneChange(s32 player, Vehicle *vehicle)
{
    CameraZone *zone, *best;
    s32 priority = -1;

    if (!vehicle) {
        return 0;
    }
    best = NULL;
    for (zone = gpCameraZoneList; zone; zone = zone->next) {
        if (CameraAI_InsideZone(&vehicle->body->matrix.row[3], zone) && zone->priority > priority) {
            priority = zone->priority;
            best = zone;
        }
    }
    if (best && gpCurrentZone[player] != best) {
        CameraAI_SelectNewCameraFromZone(player, best);
    }
    gpCurrentZone[player] = best;
    return 0;
}

void CameraAI_SelectFinishLineCamera(s32 camera)
{
    if (gpFinishLineZone) {
        gReplayMode[camera] = 1;
        CameraAI_SelectNewCameraFromZone(camera, gpFinishLineZone);
        gbFinishLineCameraSelected[camera] = 1;
    } else {
        ReplayCamera_SelectCamera(camera, 3);
    }
}

void AICamera_PostLoad(void)
{
    CameraZone_LinkCameras();
    gbFinishLineCameraSelected[1] = 0;
    gbFinishLineCameraSelected[0] = 0;
}

void CameraAI_Update(CameraAI *ai, s32 player, f32 dt)
{
    if (ai->camera->ground != -16384.0f) {
        ai->ground = ai->camera->ground;
    }
    ai->simulate(ai, player, dt);
#ifndef VERSION_RELEASE
    Camera_UpdateFilter(ai->camera, dt);
#endif
    Camera_UpdateTransformInfo(ai->camera);
}

GLOBAL(u8 gSimCars[0x4]);
GLOBAL(u8 gSpyCameraOn);
GLOBAL(CameraZone *gpCameraZoneList);
GLOBAL(CameraZone *gpFinishLineZone);
GLOBAL(CameraZone *gpCurrentZone[2]);
GLOBAL(s32 gbFinishLineCameraSelected[2]);
GLOBAL(Camera *gpPlayerCamera[2]);
GLOBAL(CameraDummyTarget gDummyCameraTarget[2]);
GLOBAL(s32 gReplayMode[2]);
GLOBAL(s32 giSavedCamera[2]);
GLOBAL(AICameraList gReplayCameraAIList[2]);
GLOBAL(AICameraList gPlayerCameraAIList[2]);
GLOBAL(CameraTarget gCameraTarget[2]);
