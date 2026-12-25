/*
 * This file controls two types of fixed actors on the track: triggers and simple ground
 * objects. A trigger is an invisible sphere that runs a script when the correct actor touches
 * it. A simple ground object is scenery, which starts to move when an actor hits it. The actor
 * kernel sends commands to these actors through one command function for each type.
 */

#include "types.h"
#include "uactbase.h"
#include "ucirc.h"
#include "umisc.h"
#include "uobject.h"
#include "uphyobj.h"
#include "ures.h"
#include "utrkinfo.h"
#include "utumbler.h"
#include "vu0.h"
#include "vu0cross.h"

typedef struct {
    s32 number;
    u8  type;
    u8  unk_05[0x1F];
    s32 radius;
    u8  triggerFlags;
    u8  who;
    s16 value;
    f32 period;
} TriggerDef;

typedef struct {
    ACTOR_FIELDS
    u8  triggerFlags;
    u8  who;
    s16 value;
    s32 delay;
    s32 period;
    u8  unk_F8[8];
} TriggerActor;
ASSERT_SIZE(TriggerActor, 0x100);

#define TRIGGER_KILLS_OTHER    0x01
#define TRIGGER_STAYS          0x02
#define TRIGGER_DISABLED       0x10
#define TRIGGER_RUNS_ON_ENABLE 0x20

enum {
    TRIGGER_BY_TYPE   = 1,
    TRIGGER_BY_NUMBER = 2,
    TRIGGER_BY_GROUP  = 3,
    TRIGGER_BY_TEAM   = 4,
    TRIGGER_BY_TEAMS  = 5
};

#define ANGLE_STEP 0.0015339808f

s32  ActBase_BasicExeCmd(s32 cmd, Actor *actor, void *arg1, void *arg2);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
void ActFixe_SimpleGroundWakeUp(s32 number);

#pragma fast_fptosi on
STATIC s32 trigger_Init(TriggerActor *trigger, ActorInit *init, void *arg2)
{
    TriggerDef *def;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, (Actor *)trigger, init, arg2);
    def = (TriggerDef *)init->def;
    trigger->radius = 0.0000152587890625f * def->radius;
    trigger->who = def->who;
    trigger->value = def->value;
    trigger->triggerFlags = def->triggerFlags;
    trigger->delay = 20;
    trigger->period = (s32)(1200.0f * def->period);
    trigger->flags |= ACTOR_FLAG_ASK_COLLIDE;
    return 0;
}
#pragma fast_fptosi reset

STATIC void trigger_CheckMail(TriggerActor *trigger)
{
    s32 i;
    TriggerActor *cursor;
    s32 arg;

    i = 0;
    cursor = trigger;
    while (i < ACTOR_MAIL_COUNT) {
        if (cursor->mail[0].type == 0) {
            return;
        }
        arg = cursor->mail[0].arg;
        switch (cursor->mail[0].type) {
        case MSG_TRIGGER_VALUE:
            trigger->value = arg;
            break;
        case MSG_TRIGGER_WHO:
            trigger->who = arg;
            break;
        case MSG_TRIGGER_ENABLE:
            if (arg) {
                trigger->triggerFlags &= ~TRIGGER_DISABLED;
                if (trigger->triggerFlags & TRIGGER_RUNS_ON_ENABLE) {
                    if (trigger->mailScript && *trigger->mailScript) {
                        Variables_Parse(trigger->mailScript, 0, -1, (Actor *)trigger);
                    }
                }
            } else {
                trigger->triggerFlags |= TRIGGER_DISABLED;
            }
            break;
        default:
            cursor = (TriggerActor *)((u8 *)cursor + sizeof(ActorMail));
            i++;
            continue;
        }
        UActBase_DeleteMail((Actor *)trigger, i);
    }
}

STATIC s32 trigger_Collision(TriggerActor *trigger, Actor *other)
{
    trigger->delay = trigger->period;
    if (trigger->triggerFlags & TRIGGER_KILLS_OTHER) {
        other->flags |= ACTOR_FLAG_KILLED;
        Kernel_Killinstance(other);
    }
    if (trigger->triggerFlags & TRIGGER_STAYS) {
        if (trigger->hitScript) {
            Variables_Parse(trigger->hitScript, 0, other->number & 0x7FFF, (Actor *)trigger);
        }
    } else {
        Kernel_Killinstance((Actor *)trigger);
    }
    return 0;
}

STATIC u8 trigger_AgreeToCollide(u32 who, s16 value, Actor *other)
{
    s32 have;

    switch ((u8)who) {
    case TRIGGER_BY_TYPE:
    case 8:
        have = other->type;
        break;
    case TRIGGER_BY_NUMBER:
        have = other->number;
        break;
    case TRIGGER_BY_GROUP:
        have = other->group;
        break;
    case TRIGGER_BY_TEAM:
        have = other->team;
        break;
    case TRIGGER_BY_TEAMS:
        have = other->team;
        value &= 1 << have;
        break;
    }
    return have == value;
}

s32 ActFixe_TriggerExeCmd(s32 cmd, TriggerActor *trigger, void *arg1, void *arg2)
{
    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return sizeof(TriggerActor);
    case ACTOR_CMD_INIT:
        return trigger_Init(trigger, arg1, arg2);
    case ACTOR_CMD_COLLIDES:
        if (trigger->delay > 0) {
            return 0;
        }
        if (trigger->triggerFlags & TRIGGER_DISABLED) {
            return 0;
        }
        return trigger_AgreeToCollide(trigger->who, trigger->value, arg1);
    case ACTOR_CMD_COLLISION:
        return trigger_Collision(trigger, arg1);
    case ACTOR_CMD_SIMULATE:
        if (trigger->mail[0].type) {
            trigger_CheckMail(trigger);
        }
        if (trigger->delay > 0) {
            trigger->delay -= (s32)arg1;
            if (trigger->delay < 0) {
                trigger->delay = 0;
            }
        }
        return 0;
    case ACTOR_CMD_RENDER:
    case ACTOR_CMD_EXPLODE:
    case ACTOR_CMD_DESTROY:
    case ACTOR_CMD_READDATA:
        return 0;
    default:
        return ActBase_BasicExeCmd(cmd, (Actor *)trigger, arg1, arg2);
    }
}

STATIC s32 simpleGround_Init(GroundActor *ground, ActorInit *init, void *arg2)
{
    GroundDef *def;
    f32 yaw;
    f32 pitch;
    f32 roll;
    f32 height;
    BouncerInfo *info;
    Vec4 bottom;
    Vec4 offset;

    ActBase_BasicExeCmd(ACTOR_CMD_INIT, (Actor *)ground, init, arg2);
    def = (GroundDef *)init->def;
    if (init->resList) {
        if (init->resList->refs[1].value) {
            ground->fragments = ((Resource *)init->resList->refs[1].value)->data;
        } else {
            ground->fragments = NULL;
        }
    } else {
        ground->fragments = NULL;
    }
    if (def->yaw < 0) {
        yaw = ANGLE_STEP * (f32)(u32)(Misc_RandFunc() & 0xFFF);
    } else {
        yaw = ANGLE_STEP * def->yaw;
    }
    ground->groundFlags = def->groundFlags;
    ground->touching = NULL;
    ground->bouncerKind = def->bouncerKind;
    ground->shape = def->shape;
    ground->hitSound = def->hitSound < 0 ? 0 : def->hitSound;
    ground->explodeSound = def->explodeSound < 0 ? 0 : def->explodeSound;
    ground->unk_108 = def->unk_2E < 0 ? 0 : def->unk_2E;
    info = BouncerBehavior_GetInfoFromActor(ground);
    if (info && info->flags & 0x10) {
        ground->groundFlags |= GROUND_EXPLODES;
    }
    pitch = 0.0f;
    roll = pitch;
    mat44flt_EulerAngles(yaw, pitch, roll, ACTOR_OBJECT(ground));
    if (def->groundFlags & 1 && ground->model) {
        height = TrkInfo_GetTerrainInfoFunc(&ground->terrain, &ground->position, &ground->axes[1], "UActFixe.c", 375);
        if (ground->terrain) {
            Vec_CrossTo(&ground->axes[2], &ground->axes[1], &ground->axes[0]);
            Vec_Normalize(&ground->axes[2], &ground->axes[2]);
            Vec_CrossTo(&ground->axes[0], &ground->axes[2], &ground->axes[1]);
            ground->position.y = height;
            Vec_Scale3(&offset, &ground->axes[1], ground->model->boxMax.v[1]);
            Vec_Add(&ground->position, &ground->position, &offset);
            bottom.x = -ground->model->boxMin.v[0];
            bottom.y = -ground->model->boxMin.v[1];
            bottom.z = -ground->model->boxMin.v[2];
            bottom.w = ground->model->boxMin.v[3];
            Mat_Load(ACTOR_OBJECT(ground));
            Vec_TransformLoaded(&ground->position, &bottom);
        }
    } else {
        mat44flt_EulerAngles(yaw, 0.0f, 0.0f, ACTOR_OBJECT(ground));
    }
    ground->wakeTimer = 0.0f;
    ground->trail = NULL;
    ground->freeze = NULL;
    return 0;
}

STATIC void ActFixe_SimpleGroundWakeUp(s32 number)
{
    Actor *actor;

    for (actor = Kernel_ReturnActorList(); actor; actor = actor->next) {
        if (actor->number == number) {
            if (actor->id != 0 && actor->type == ACTOR_SIMPLE_GROUND) {
                Tumbler_WakeUp((GroundActor *)actor);
            }
            return;
        }
    }
}

void ActFixe_SimpleGroundSendMail(s32 number, s32 type, s32 arg)
{
    switch (type) {
    case MSG_GROUND_WAKE_UP:
        ActFixe_SimpleGroundWakeUp(number);
        break;
    }
}

s32 ActFixe_SimpleGroundExeCmd(s32 cmd, GroundActor *ground, void *arg1, void *arg2)
{
    f32 dt;

    switch ((u8)cmd) {
    case ACTOR_CMD_GETSIZE:
        return sizeof(GroundActor);
    case ACTOR_CMD_INIT:
        return simpleGround_Init(ground, arg1, arg2);
    case ACTOR_CMD_COLLISION:
        ground->touching = arg1;
        if (ground->bouncerKind >= 0) {
            if (!ground->touching || !ground->touching->vehicle || !(ground->touching->vehicle->flags & OBJECT_SETTLED)) {
                if (!ground->vehicle) {
                    if (ground->life >= 0 || ground->flags & ACTOR_FLAG_INDESTRUCTIBLE) {
                        Tumbler_WakeUp(ground);
                    }
                }
                ground->wakeTimer = 0.5f;
            }
        }
        break;
    case ACTOR_CMD_RENDER:
        if (ground->vehicle) {
            ground->vehicle->assembly->render(ground->vehicle->assembly, ground->vehicle->renderArg);
            return 0;
        }
        break;
    case ACTOR_CMD_SIMULATE:
        if (ground->vehicle) {
            dt = (f32)(s32)arg1 / 1200.0f;
            ground->wakeTimer -= dt;
            if (ground->wakeTimer < 0.0f) {
                ground->wakeTimer = 0.0f;
            }
            if (!ground->vehicle->simulate(ground->vehicle, dt)) {
                if (ground->vehicle->flags & OBJECT_SETTLED && ground->wakeTimer <= 0.0f) {
                    ground->wakeTimer = ground->vehicle->lifetime;
                } else {
                    goto simulated;
                }
            }
            if (!(ground->vehicle->tumblerFlags & 0x80000000)) {
                ground->flags &= ~ACTOR_FLAG_COLLIDES;
            }
            ground->vehicle->destroy(ground->vehicle);
            ground->vehicle = NULL;
            ground->objectFlags &= ~OBJECT_MOVES;
            if (ground->trail) {
                ground->trail->flags |= TRAIL_ENDED;
                ground->trail = NULL;
            }
            if (ground->freeze) {
                ground->freeze->flags |= PARTICLE_DESTROY;
                ground->freeze = NULL;
            }
        } else if (ground->wakeTimer != 0.0f) {
            dt = (f32)(s32)arg1 / 1200.0f;
            ground->wakeTimer -= dt;
            if (ground->wakeTimer <= 0.0f) {
                ground->life = -1;
                ground->flags &= ~ACTOR_FLAGS_UNBREAKABLE;
                ground->wakeTimer = 0.0f;
            }
        }
simulated:
        if (ground->id <= 0 || ground->life >= 0) {
            ground->touching = NULL;
        }
        return 0;
    case ACTOR_CMD_EXPLODE:
        Tumbler_Explode(ground);
        ground->touching = NULL;
        break;
    case ACTOR_CMD_DESTROY:
        if (ground->trail) {
            ground->trail->flags |= TRAIL_ENDED;
            ground->trail = NULL;
        }
        if (ground->freeze) {
            ground->freeze->flags |= PARTICLE_DESTROY;
            ground->freeze = NULL;
        }
        if (ground->groundFlags & 0x80000000) {
            Circular_MemFreeFunc(ground->model);
        }
        break;
    }
    return ActBase_BasicExeCmd(cmd, (Actor *)ground, arg1, arg2);
}
