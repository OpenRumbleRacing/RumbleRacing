/*
 * This file contains the basic behavior of all actors. An actor is an object in the race,
 * for example a car, a trigger or a power-up. The file sets the initial data of an actor,
 * puts it on the ground and draws it. It also calculates the damage from a collision and
 * answers questions from scripts about the actor. The file selects the command function for
 * each actor type. The command functions of the other types use the basic function for their
 * common work.
 */

#include "uactbase.h"

#include "uactcar.h"
#include "umath.h"
#include "ures.h"
#include "uobject.h"
#include "uobject3d.h"
#include "utrkinfo.h"
#include "vu0extra.h"
#include "vu0cross.h"

extern AINetwork *gNetworkList[32];
extern Actor   *gLocalPlayers[2];

s32  Network_FindNearestPoint(AINetwork *network, Vec4 *position);
void Object_Init(void *object, Object3D *model, s32 flags);
void Collider_AddCollisionPair(ActorBody *a, ActorBody *b);
void VM_vAddObjectToCurrentViewportObjectsList(void *object, s32 arg);

void ActBase_PlaceOnTerrain(Actor *actor);

s32 ActCar_PlayerCarExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 ActFixe_SimpleGroundExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 ActCar_AICarExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 Network_NetActorExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 PowerUp_PowerUpExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 PowerUp_StopwatchExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 ActFixe_TriggerExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 PowerUp_PickupActorExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 PowerUp_TwisterExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
s32 ActCamera_CameraExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);

#ifdef __MWERKS__
static inline f32 Vec_Distance(const void *a, const void *b)
{
    register f32 r;

    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyz vf10, vf10, vf9
        vmul.xyz vf10, vf10, vf10
        vaddy.x vf10, vf10, vf10y
        vaddz.x vf10, vf10, vf10z
        qmfc2 $8, vf10
        mtc1 $8, r
        sqrt.s r, r
        .set reorder
    }
    return r;
}
#else
static inline f32 Vec_Distance(const void *a, const void *b)
{
    const f32 *p = a, *q = b;

    return sqrtf((q[0] - p[0]) * (q[0] - p[0]) + (q[1] - p[1]) * (q[1] - p[1]) + (q[2] - p[2]) * (q[2] - p[2]));
}
#endif

void ActBase_InitModule(void)
{
}

void ActBase_CloseModule(void)
{
}

void UActBase_DeleteMail(Actor *actor, s32 slot)
{
    for (slot++; slot < ACTOR_MAIL_COUNT; slot++) {
        actor->mail[slot - 1] = actor->mail[slot];
    }
    actor->mail[slot - 1].type = 0;
}

#pragma fast_fptosi on
void ActBase_GetTerrainInfo(Actor *actor)
{
    Vec4 position;
    s32 i;

    TrkInfo_GetTerrainInfoFunc(&actor->terrain, &actor->position, NULL, "UActBase.c", 178);
    if (!actor->terrain) {
        i = Network_FindNearestPoint(gNetworkList[0], &actor->position);
        position.x = (s32)gNetworkList[0]->nodes[i].x << 8;
        position.y = (s32)gNetworkList[0]->nodes[i].y << 8;
        position.z = (s32)gNetworkList[0]->nodes[i].z << 8;
        TrkInfo_GetTerrainInfoFunc(&actor->terrain, &position, NULL, "UActBase.c", 193);
    }
}
#pragma fast_fptosi reset

STATIC void ActBase_BasicInit(Actor *actor, ActorInit *init)
{
    s32 objectFlags;
    s32 i;
    Resource *res;
    ActorDef *def;

    actor->unk_E8 = 0;
    objectFlags = 0;
    for (i = 0; i < ACTOR_MAIL_COUNT; i++) {
        actor->mail[i].type = 0;
    }
    def = init->def;
    res = init->res;
    if (res) {
        actor->hitScript = (s8 *)res->scripts[0];
        actor->rpn = (void *)res->scripts[1];
        actor->mailScript = (s8 *)res->scripts[2];
    } else {
        actor->rpn = NULL;
        actor->hitScript = NULL;
        actor->mailScript = NULL;
    }
#ifdef VERSION_RELEASE
    if (def->type != ACTOR_PLAYER_CAR && def->type != ACTOR_AI_CAR && def->team == 0) {
        def->team = 0xFF;
    }
#endif
    actor->team = def->team;
    actor->number = def->id;
    actor->group = def->group;
    actor->type = def->type;
    actor->unk_D0 = def->unk_20;
    actor->travelSound = def->travelSound < 0 ? 0 : def->travelSound;
    actor->soundID = -1;
    actor->life = def->life;
    actor->damage = def->damage;
    actor->flags = def->flags;
    actor->flags &= ~ACTOR_FLAG_SOUND;
    if (actor->flags & ACTOR_FLAG_INDESTRUCTIBLE) {
        actor->flags |= ACTOR_FLAG_EXPLODED;
    }
#ifdef VERSION_RELEASE
    if (actor->flags & ACTOR_FLAG_HITS_PLAYERS) {
        actor->flags |= ACTOR_FLAG_ASK_COLLIDE;
    }
#endif
    if (init->resList) {
        res = (Resource *)init->resList->refs[0].value;
    } else {
        res = NULL;
    }
    if (actor->flags & ACTOR_FLAG_SHADOW) {
        objectFlags |= 0x11;
    }
    if (actor->flags & 0x200) {
        objectFlags |= 0x40;
    }
    Object_Init(ACTOR_OBJECT(actor), res ? res->data : NULL, objectFlags);
    actor->position.x = def->position[0];
    actor->position.y = def->position[1];
    actor->position.z = def->position[2];
    actor->terrain = NULL;
    if (actor->position.y == 0.0f) {
        ActBase_PlaceOnTerrain(actor);
    } else {
        TrkInfo_GetTerrainInfoFunc(&actor->terrain, &actor->position, NULL, "UActBase.c", 316);
    }
    if (!(actor->flags & ACTOR_FLAG_NOT_TOLD)) {
        ActBase_GetTerrainInfo(actor);
    }
    actor->direction.x = 0.0f;
    actor->direction.y = 0.0f;
    actor->direction.z = 0.0f;
    actor->direction.w = 1.0f;
    actor->speed = 0.0f;
    if (res) {
        Mat_Load(ACTOR_OBJECT(actor));
        Vec_TransformLoaded(&actor->center, &actor->model->sphere);
    } else {
        CopyQuad(&actor->center, &actor->position);
    }
    actor->vehicle = NULL;
}

s32 ActBase_Explode(Actor *actor, s32 kill, s32 unused)
{
    if (actor->flags & ACTOR_FLAG_EXPLODED) {
        return 0;
    }
    actor->flags |= ACTOR_FLAG_EXPLODED;
    if (kill) {
        Kernel_Killinstance(actor);
    }
    return 1;
}

STATIC s32 ActBase_Collide(s32 cmd, Actor *actor, void *arg1, void *arg2)
{
    s32 damage;
    s32 number;

    if (arg1 && (s32)arg2 == 1) {
        Collider_AddCollisionPair(actor->vehicle, ((Actor *)arg1)->vehicle);
    }
    if (!(actor->flags & ACTOR_FLAG_INDESTRUCTIBLE)) {
        if ((u8)cmd == ACTOR_CMD_SETLIFE) {
            damage = ((ActorLifeMsg *)arg1)->life;
            number = ((ActorLifeMsg *)arg1)->number;
        } else if (arg1) {
            damage = ((Actor *)arg1)->damage;
            number = ((Actor *)arg1)->number;
        } else {
            damage = 0;
            number = 0;
        }
        if (damage > 0) {
            actor->flags |= ACTOR_FLAG_DAMAGED;
            actor->life -= damage;
            if (actor->hitScript) {
                Variables_Parse(actor->hitScript, actor->life < 0, number & 0x7FFF, actor);
            }
        }
    }
    return 0;
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

STATIC s32 ActBase_GetData(Actor *actor, u32 which)
{
    s32 i;
    f32 nearest;
    f32 distance;
    Actor *car;
    f32 radius;

    switch (which) {
    case 0:
        return actor->life;
    case 1:
        return FloatToInt(actor->position.x);
    case 2:
        return FloatToInt(actor->position.y);
    case 3:
        return FloatToInt(actor->position.z);
    case 4:
        return FloatToInt(actor->speed);
    case 5:
        nearest = 65536.0f;
        for (i = 0; i < 2; i++) {
            car = gLocalPlayers[i];
            distance = Vec_Distance(&actor->position, &car->position);
            radius = car->model->radius;
            distance -= actor->model->radius + radius;
            if (distance < nearest) {
                nearest = distance;
            }
        }
        return MAX(0, FloatToInt(nearest));
    case 6:
        return actor->type;
    case 7:
        return actor->group;
    case 8:
        return actor->team;
    case 9:
        if (actor->type == ACTOR_PLAYER_CAR || actor->type == ACTOR_AI_CAR) {
            return ((CarActor *)actor)->lap + 1;
        }
        break;
    case 10:
        if ((actor->type == ACTOR_PLAYER_CAR || actor->type == ACTOR_AI_CAR) && ((CarActor *)actor)->finishTime) {
            return ((CarActor *)actor)->place + 1;
        }
        break;
    }
    return 0;
}

s32 ActBase_BasicExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2)
{
    f32 yaw;

    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return 0xF0;
    case ACTOR_CMD_INIT:
        ActBase_BasicInit(actor, arg1);
        return 0;
    case ACTOR_CMD_RENDER:
        if (actor->model) {
            VM_vAddObjectToCurrentViewportObjectsList(ACTOR_OBJECT(actor), -1);
        }
        return 0;
    case ACTOR_CMD_EXPLODE:
        return ActBase_Explode(actor, 1, 1);
    case ACTOR_CMD_DESTROY:
        Object_Close(ACTOR_OBJECT(actor));
        if (actor->vehicle) {
            actor->vehicle->destroy(actor->vehicle);
            actor->vehicle = NULL;
        }
        return 0;
    case ACTOR_CMD_SIMULATE:
        if (actor->vehicle) {
            if (actor->vehicle->simulate(actor->vehicle, (f32)(s32)arg1 / 1200.0f)) {
                actor->vehicle->destroy(actor->vehicle);
                actor->vehicle = NULL;
            }
        }
        return 0;
    case ACTOR_CMD_COLLIDES:
#ifdef VERSION_RELEASE
        if (actor->flags & ACTOR_FLAG_HITS_PLAYERS && ((Actor *)arg1)->type != ACTOR_PLAYER_CAR) {
            return 0;
        }
#endif
        return 1;
    case ACTOR_CMD_COLLISION:
    case ACTOR_CMD_SETLIFE:
        return ActBase_Collide(cmd, actor, arg1, arg2);
    case ACTOR_CMD_READDATA:
        return ActBase_GetData(actor, (u32)arg1);
    case ACTOR_CMD_GETYAW:
        yaw = Atan2(actor->direction.z, actor->direction.x);
        return FloatToInt(yaw);
    default:
        return -1;
    }
}

ActorCmdFunc ActBase_WhichCmd(s32 type)
{
    switch ((u8)type) {
    case ACTOR_BASIC:
        return ActBase_BasicExeCmd;
    case ACTOR_PLAYER_CAR:
        return ActCar_PlayerCarExeCmd;
    case ACTOR_SIMPLE_GROUND:
        return ActFixe_SimpleGroundExeCmd;
    case ACTOR_AI_CAR:
        return ActCar_AICarExeCmd;
    case ACTOR_NETWORK:
        return Network_NetActorExeCmd;
    case ACTOR_POWERUP:
        return PowerUp_PowerUpExeCmd;
    case ACTOR_STOPWATCH:
        return PowerUp_StopwatchExeCmd;
    case ACTOR_TRIGGER:
        return ActFixe_TriggerExeCmd;
    case ACTOR_PICKUP:
        return PowerUp_PickupActorExeCmd;
    case ACTOR_TWISTER:
        return PowerUp_TwisterExeCmd;
    case ACTOR_CAMERA:
        return ActCamera_CameraExeCmd;
    default:
        return NULL;
    }
}

void ActBase_PlaceOnTerrain(Actor *actor)
{
    Vec4 normal;
    f32 ground;
    f32 dotX, dotY, dotZ;
    f32 absX, absY;
    f32 dot;
    f32 center, extent;
    f32 height;
    s32 up, second, third;

    ground = TrkInfo_GetTerrainInfoFunc(&actor->terrain, &actor->position, &normal, "UActBase.c", 598);
    if (ground == NO_GROUND) {
        return;
    }
    if (!actor->model) {
        actor->position.y = ground;
        return;
    }
    dotX = Vec_Dot(&normal, &actor->axes[0]);
    dotY = Vec_Dot(&normal, &actor->axes[1]);
    dotZ = Vec_Dot(&normal, &actor->axes[2]);
    absX = AbsFloat(dotX);
    absY = AbsFloat(dotY);
    if (absX > absY) {
        if (absX > AbsFloat(dotZ)) {
            up = 0;
            second = 1;
            third = 2;
        } else {
            up = 2;
            second = 0;
            third = 1;
        }
    } else {
        if (absY > AbsFloat(dotZ)) {
            up = 1;
            second = 2;
            third = 0;
        } else {
            up = 2;
            second = 0;
            third = 1;
        }
    }
    switch (up) {
    case 0:
        dot = dotX;
        center = actor->model->boxMin.v[0];
        extent = actor->model->boxMax.v[0];
        break;
    case 1:
        dot = dotY;
        center = actor->model->boxMin.v[1];
        extent = actor->model->boxMax.v[1];
        break;
    case 2:
        dot = dotZ;
        center = actor->model->boxMin.v[2];
        extent = actor->model->boxMax.v[2];
        break;
    }
    if (dot > 0.0f) {
        CopyQuad(&actor->axes[up], &normal);
        height = extent - center;
    } else {
        height = center + extent;
        actor->axes[up].x = -normal.x;
        actor->axes[up].y = -normal.y;
        actor->axes[up].z = -normal.z;
    }
    Vec_CrossTo(&actor->axes[third], &actor->axes[second], &actor->axes[up]);
    Vec_CrossTo(&actor->axes[second], &actor->axes[up], &actor->axes[third]);
    actor->position.y = height + ground;
}
