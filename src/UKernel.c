/*
 * This file controls the list of all actors, which are the active objects of a track. It
 * creates the actors from the track data, gets memory for them and removes the dead actors. It
 * sends messages to one actor, to a group or to a team. Each actor has a small mail queue, and
 * this module reads the messages that are common to all actors. Other modules use the actor
 * list to find actors and to send commands to them.
 */

#include "ukernel.h"
#include "ucirc.h"
#include "umempool.h"

#define ACTOR_POOL_COUNT 0x100
#define SMALL_ACTOR_SIZE 0x190
#define BIG_ACTOR_SIZE   0x210

#define RESEND_SLOTS     32
#define RESEND_MASK_FULL 0xFFFF
#define RESEND_TIME      600

#define TAG_ACT 0x74414354
#define TAG_RSL 0x6152534C

typedef struct {
    u8 type;
    u8 arg;
    s16 time;
    Actor *actor;
    s32 actorID;
} MailToResend;
ASSERT_SIZE(MailToResend, 0xC);

static MemPool *gBigActorsPool;
static MemPool *gSmallActorsPool;
static u32 gMailToResendMask;
static MailToResend gMailToResendTable[RESEND_SLOTS];
static s32 gGeneratedID;
static Actor *gLastActorInList;
static Actor *gFirstActorInList;

extern u8 gSplitScreen;
extern void *gRPNstrings;
extern s32 gLocalPlayers[2];

extern s32 gNbActiveColliders;
extern s32 gNb1PlayerOnlyActors;
extern s32 gNbLoadedActors;

STATIC void *Kernel_Allocate(s32 size)
{
    if (size < SMALL_ACTOR_SIZE && gSmallActorsPool->numFree > 0) {
        return AllocPoolMem(gSmallActorsPool);
    }
    if (size < BIG_ACTOR_SIZE && gBigActorsPool->numFree > 0) {
        return AllocPoolMem(gBigActorsPool);
    }
    return Circular_MemAllocFunc(size, 1, 0x10);
}

STATIC void Kernel_DeAllocate(void *ptr)
{
    if ((u8 *)gSmallActorsPool < (u8 *)ptr && (u8 *)ptr < gSmallActorsPool->end) {
        ReturnPoolMem(gSmallActorsPool, ptr);
    } else if ((u8 *)gBigActorsPool < (u8 *)ptr && (u8 *)ptr < gBigActorsPool->end) {
        ReturnPoolMem(gBigActorsPool, ptr);
    } else {
        Circular_MemFreeFunc(ptr);
    }
}

void Kernel_InitModule(void)
{
    gSmallActorsPool = CreateMemPoolFunc(ACTOR_POOL_COUNT, SMALL_ACTOR_SIZE, 2);
    gBigActorsPool = CreateMemPoolFunc(ACTOR_POOL_COUNT, BIG_ACTOR_SIZE, 2);
    gFirstActorInList = NULL;
    gLastActorInList = NULL;
    gGeneratedID = 0;
    gRPNstrings = NULL;
    gMailToResendMask = 0;
}

Actor *Kernel_ReturnActorList(void)
{
    return gFirstActorInList;
}

void Kernel_CloseModule(void)
{
    Actor *actor;

    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->id != 0) {
            actor->flags |= ACTOR_FLAG_KILLED;
            Kernel_Killinstance(actor);
        }
    }
    Kernel_PurgeList();
    Kernel_PurgeList();
    gLocalPlayers[0] = 0;
    gGeneratedID = 0;
    gLocalPlayers[1] = 0;
    DeleteMemPool(gSmallActorsPool);
    DeleteMemPool(gBigActorsPool);
}

void Kernel_AllActorsCallCmd(s32 cmd, void *arg1, void *arg2)
{
    Actor *actor;

    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->id > 0) {
            actor->cmd(cmd, actor, arg1, arg2);
        }
    }
}

void Kernel_ExplodeDeadActors(void)
{
    Actor *actor;

    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->id > 0 && actor->life < 0) {
            actor->cmd(ACTOR_CMD_EXPLODE, actor, NULL, NULL);
        }
    }
}

void Kernel_DeleteMail(Actor *actor, s32 slot)
{
    for (slot++; slot < ACTOR_MAIL_COUNT; slot++) {
        actor->mail[slot - 1] = actor->mail[slot];
    }
    actor->mail[ACTOR_MAIL_COUNT - 1].type = 0;
}

void Kernel_AllObjectProcessGenericMail(void)
{
    s32 i;
    Actor *cursor;
    ActorLifeMsg *msgp;
    s32 arg;
    Actor *actor;
    ActorLifeMsg msg;
    s32 life;

    actor = gFirstActorInList;
    if (actor) {
        msgp = &msg;
        do {
            if (actor->id > 0) {
                i = 0;
                cursor = actor;
                while (i < ACTOR_MAIL_COUNT) {
                    if (cursor->mail[0].type == 0) {
                        break;
                    }
                    arg = cursor->mail[0].arg;
                    switch (cursor->mail[0].type) {
                    case MSG_SET_TRAVEL_SOUND:
                        if (actor->flags & ACTOR_FLAG_SOUND) {
                            UAudio_DelTravelSound(actor->soundID);
                            actor->flags &= ~ACTOR_FLAG_SOUND;
                        }
                        actor->travelSound = (u8)arg;
                        break;
                    case MSG_SET_DAMAGE:
                        actor->damage = arg;
                        break;
                    case MSG_SET_LIFE:
                        actor->flags &= ~ACTOR_FLAGS_UNBREAKABLE;
                        msg.number = 0;
                        msg.unk_06 = 0;
                        msg.unk_08 = 0;
                        msg.life = arg > 1 ? arg : ((life = actor->life + 1) <= 0 ? 0 : life);
                        if (msg.life > 0) {
                            actor->cmd(ACTOR_CMD_SETLIFE, actor, msgp, NULL);
                        }
                        break;
                    case MSG_KILL:
                        actor->flags |= ACTOR_FLAG_KILLED;
                        if (arg == 1) {
                            actor->flags |= ACTOR_FLAG_SILENTDEATH;
                        }
                        Kernel_Killinstance(actor);
                        break;
                    case MSG_SET_UNBREAKABLE:
                        if (arg) {
                            actor->flags |= ACTOR_FLAGS_UNBREAKABLE;
                        } else {
                            actor->flags &= ~ACTOR_FLAGS_UNBREAKABLE;
                        }
                        break;
                    case 0x40:
                    case 0x38:
                    case 0x41:
                    case 0x42:
                    case 0x43:
                    case 0x64:
                    case 0x65:
                    case 0x3B:
                    case 0x45:
                        break;
                    default:
                        cursor = (Actor *)((u8 *)cursor + sizeof(ActorMail));
                        i++;
                        continue;
                    }
                    Kernel_DeleteMail(actor, i);
                }
            }
            actor = actor->next;
        } while (actor);
    }
}

STATIC void Kernel_AddEndList(Actor *actor)
{
    if (gLastActorInList) {
        gLastActorInList->next = actor;
        gLastActorInList = actor;
    } else {
        gFirstActorInList = actor;
        gLastActorInList = actor;
    }
    actor->next = NULL;
}

Actor *Kernel_NewActorPtr(ActorInit *init)
{
    Actor *actor = (Actor *)Kernel_Allocate(init->cmd(ACTOR_CMD_GETSIZE, NULL, NULL, NULL));

    if (!actor) {
        return NULL;
    }
    actor->cmd = init->cmd;
    actor->id = ++gGeneratedID;
    actor->cmd(ACTOR_CMD_INIT, actor, init, NULL);
    Kernel_AddEndList(actor);
    return actor;
}

s32 Kernel_NewActor(ActorInit *init)
{
    Actor *actor = Kernel_NewActorPtr(init);

    if (actor) {
        return actor->id;
    }
    return -2;
}

#ifdef VERSION_RELEASE
Actor *Kernel_NewActorFromSupAct(ActorInit *init)
#else
s32 Kernel_NewActorFromSupAct(ActorInit *init)
#endif
{
    Actor *actor = (Actor *)Kernel_Allocate(init->cmd(ACTOR_CMD_GETSIZE, NULL, NULL, NULL));

    actor->cmd = init->cmd;
    actor->id = ++gGeneratedID;
    actor->cmd(ACTOR_CMD_INIT, actor, init, NULL);
    Kernel_AddEndList(actor);
    actor->flags |= ACTOR_FLAG_SUPERACTOR;
#ifdef VERSION_RELEASE
    return actor;
#else
    return actor->id;
#endif
}

void Kernel_PurgeList(void)
{
    Actor *prev = NULL;
    Actor *actor;
    Actor *next = gFirstActorInList;

    while (next) {
        actor = next;
        next = next->next;
        if (actor->id <= 0) {
            if (actor->id == -1) {
                Actor *after;

                if (actor->flags & ACTOR_FLAG_SUPERACTOR) {
                    SupAct_DelActorFromSupActor(actor);
                }
                actor->cmd(ACTOR_CMD_DESTROY, actor, NULL, NULL);
                if (prev) {
                    after = prev->next = actor->next;
                } else {
                    after = gFirstActorInList = actor->next;
                }
                if (!after) {
                    gLastActorInList = prev;
                }
                Kernel_DeAllocate(actor);
            } else {
                /*
                 * BUG (release and prototype): This branch does not set prev to this actor. If the next actor in the
                 * list has id -1, the code removes both actors from the list. This actor then never gets
                 * ACTOR_CMD_DESTROY, and its memory stays in use until the race ends.
                 */
                actor->id = -1;
            }
        } else {
            prev = actor;
        }
    }
}

void Kernel_DownloadInstance(Resource *res)
{
    ActorInit init;
    ResChunk *chunk;
    u32 i;

    init.def = (ActorDef *)((u8 *)Resources_GetDataInBuffer(res->data, res->size,
                                                            TAG_ACT, res->key2) -
                            4);
    switch (init.def->type) {
    case 0x54:
        CameraZone_DownloadInstance(res);
        return;
    case 0x55:
        StartLine_DownloadInstance(res);
        return;
    case 0x60:
        ActStat_DownloadInstance(res);
        return;
    case 0x66:
        ParticleInfo_DownloadInstance(res);
        return;
    case 0x67:
        ParticleFountain_DownloadInstance(res);
        return;
    }

#ifndef VERSION_RELEASE
    if (init.def->flags & ACTOR_FLAG_COLLIDES) {
        gNbActiveColliders++;
    }
    if (init.def->flags & ACTOR_FLAG_ONE_PLAYER) {
        gNb1PlayerOnlyActors++;
    }
    gNbLoadedActors++;
#endif
    if (!gSplitScreen || !(init.def->flags & ACTOR_FLAG_ONE_PLAYER)) {
        chunk = Resources_GetChunkInBuffer(res->data, res->size, TAG_RSL, res->key2);
        init.resList = (ActorResList *)&chunk->id;
        init.resList->count = (chunk->size - sizeof(ResChunk)) / sizeof(ActorResRef);
        for (i = 0; i < init.resList->count; i++) {
            if (init.resList->refs[i].value) {
                init.resList->refs[i].value =
                    (s32)Resources_Get(init.resList->refs[i].key1, init.resList->refs[i].value);
            }
        }
        init.cmd = ActBase_WhichCmd(init.def->type);
        init.res = res;
        res->data = init.resList;
        res->destroy = NULL;
        res->actorID = Kernel_NewActor(&init);
    }
    Circular_MemFreeFunc(res);
}

void Kernel_DownloadRPNstrings(Resource *res)
{
    if (Resources_IsAlreadyThere(res)) {
        Resources_Del(Resources_Get(res->key1, res->key2));
    }
    Resources_Add(res);
    gRPNstrings = res->data;
}

void Kernel_Killinstance(Actor *actor)
{
    if (actor->id != 0) {
        if (!(actor->flags & ACTOR_FLAG_SILENTDEATH) && actor->rpn) {
            Variables_Parse(actor->rpn, !(actor->flags & ACTOR_FLAG_KILLED), -1, actor);
        }
        if (actor->flags & ACTOR_FLAG_SOUND) {
            UAudio_DelTravelSound(actor->soundID);
        }
        actor->id = 0;
    }
}

s32 Kernel_GetActorNumber(void)
{
    return (gSmallActorsPool->count - gSmallActorsPool->numFree) + (gBigActorsPool->count - gBigActorsPool->numFree);
}

STATIC s32 Kernel_AddMailToRedeliveryList(Actor *actor, s32 type, s32 arg)
{
    MailToResend *slot;
    u32 bit;

    if (gMailToResendMask == RESEND_MASK_FULL) {
        return 0;
    }
    slot = gMailToResendTable;
    bit = 1;
    while (gMailToResendMask & bit) {
        slot++;
        bit <<= 1;
    }
    gMailToResendMask |= bit;
    slot->actor = actor;
    slot->type = type;
    slot->arg = arg;
    slot->actorID = actor->id;
    slot->time = RESEND_TIME;
    return 1;
}

s32 Kernel_SendMessageToActor(Actor *actor, s32 type, s32 arg, s32 retry)
{
    s32 i;

    for (i = 0; i < ACTOR_MAIL_COUNT; i++) {
        if (actor->mail[i].type == 0) {
            actor->mail[i].type = type;
            /*
             * BUG (release and prototype): The mail argument has only 8 bits, but track scripts send node numbers
             * above 255. MSG_NODE_OPEN then clears the closed flag of node (number & 255). The correct node stays
             * closed, thus computer cars that obey the flag do not use the open shortcut.
             */
            actor->mail[i].arg = arg;
            return 1;
        }
    }
    if (retry) {
        return Kernel_AddMailToRedeliveryList(actor, type, arg);
    }
    return 0;
}

void Kernel_SendMsgToActor(s32 number, s32 type, s32 arg)
{
    Actor *actor;

    switch (type) {
    case MSG_CTRLFCT_RUNS:
        CtrlFct_SendMail(number, type, arg);
        return;
    case MSG_FOUNTAIN_UNPAUSE:
        ParticleFountain_SendMail(number, type, arg);
        return;
    case MSG_GROUND_WAKE_UP:
        ActFixe_SimpleGroundSendMail(number, type, arg);
        break;
    }
    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->number == number && actor->id != 0) {
            Kernel_SendMessageToActor(actor, type, arg, 1);
        }
    }
}

void Kernel_SendMsgToGroup(s32 group, s32 type, s32 arg)
{
    Actor *actor;

    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->group == group && actor->id != 0) {
            Kernel_SendMessageToActor(actor, type, arg, 1);
        }
    }
}

void Kernel_SendMsgToTeam(s32 team, s32 type, s32 arg)
{
    Actor *actor;

    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->team == team && actor->id != 0) {
            Kernel_SendMessageToActor(actor, type, arg, 1);
        }
    }
}

s32 Kernel_ReadDataFromActor(s32 number, void *out)
{
    Actor *actor;

    for (actor = gFirstActorInList; actor; actor = actor->next) {
        if (actor->number == number) {
            return actor->cmd(ACTOR_CMD_READDATA, actor, out, NULL);
        }
    }
    return 0;
}
