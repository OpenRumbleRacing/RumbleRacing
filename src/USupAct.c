/*
 * This file controls the super actors of a track. A super actor makes other actors during the
 * race. It makes a new actor when its timer ends or when it receives a message. A script
 * condition, a maximum number of actors and a total number of actors set the limits. The
 * stream module loads the super actors, and the main loop updates them in each simulation
 * step.
 */

#include "ucirc.h"
#include "ures.h"
#include "ukernel.h"
#include "umisc.h"

typedef struct {
    s32 count;
    struct SupAct *list[128];
} SupActList;

extern SupActList *gSupActGlobal;

typedef struct {
    u8 unk_00[0xC];
    s32 period;
    s32 timer;
    s16 maxActors;
    s16 flags;
    s16 remaining;
    s16 numActors;
    s8 *condition;
    s8 *action;
    ActorInit init;
} SupActInfo;

#define SUPACT_DISABLED 1

typedef struct SupAct {
    s32 unk_00;
    SupActInfo *info;
} SupAct;

extern u8 gSplitScreen;

void SupAct_InitModule(void)
{
    gSupActGlobal = Circular_MemAllocFunc(sizeof(SupActList), 2, 16);
    gSupActGlobal->count = 0;
}

void SupAct_CloseModule(void)
{
    Circular_MemFreeFunc(gSupActGlobal);
}

void SupAct_DownLoad(Resource *res)
{
    SupActInfo *info;
    ActorDef *def;
    ResChunk *chunk;
    ActorResList *list;
    u32 i;

    info = (SupActInfo *)Resources_GetChunkInBuffer(res->data, res->size, 'tSAC',
                                                    res->key2);
    def = (ActorDef *)((u8 *)Resources_GetDataInBuffer(res->data, res->size, 'tACT',
                                                       res->key2) -
                       4);
    info->init.def = def;
    if (gSplitScreen && (def->flags & ACTOR_FLAG_ONE_PLAYER)) {
        Circular_MemFreeFunc(res);
        return;
    }
    Resources_Add(res);
    gSupActGlobal->list[gSupActGlobal->count++] = (SupAct *)res;
    ((SupAct *)res)->info = info;
    res->destroy = 0;
    info->numActors = 0;
    info->period *= 20;
    if (info->period < 0) {
        info->period = -info->period;
        info->timer = info->period;
    } else {
        info->timer = (u32)Misc_RandFunc() % (u32)info->period;
    }
    info->condition = (s8 *)(res + 1) + 8;
    info->action = info->condition + *(s32 *)(res + 1);
    chunk = Resources_GetChunkInBuffer(res->data, res->size, 'aRSL',
                                       res->key2);
    list = (ActorResList *)&chunk->id;
    info->init.resList = list;
    list->count = (chunk->size - sizeof(ResChunk)) / sizeof(ActorResRef);
    for (i = 0; i < list->count; i++) {
        if (list->refs[i].value) {
            list->refs[i].value = (s32)Resources_Get(list->refs[i].key1, list->refs[i].value);
        }
    }
    info->init.cmd = ActBase_WhichCmd(info->init.def->type);
    info->init.res = res;
}

void SupAct_DelActorFromSupActor(Actor *actor)
{
    SupAct **p = gSupActGlobal->list;
    SupActInfo *info;
    s32 id = actor->number;
    s32 n = gSupActGlobal->count;

    for (; n > 0; n--) {
        info = (*p++)->info;
        if (info->init.def->id == id) {
            info->numActors--;
        }
    }
}

STATIC void spawnSuperActor(SupAct *supAct, s32 unused)
{
    SupActInfo *info = supAct->info;

    if (Variables_Parse(info->condition, 0, -1, NULL)) {
        if (info->remaining > 0) {
            info->remaining--;
        }
        info->numActors++;
#ifdef VERSION_RELEASE
        Variables_Parse(info->action, 0, -1, Kernel_NewActorFromSupAct(&info->init));
#else
        Kernel_NewActorFromSupAct(&info->init);
        Variables_Parse(info->action, 0, -1, NULL);
#endif
    }
}

STATIC void sendMessageToSuperActor(SupAct *supAct, s32 type, s32 arg)
{
    SupActInfo *info = supAct->info;
    s32 n;

    switch (type) {
    case MSG_SUPACT_ENABLE:
        if (arg) {
            if (info->flags & SUPACT_DISABLED) {
                info->flags &= ~SUPACT_DISABLED;
                info->timer = 0;
            }
        } else {
            info->flags |= SUPACT_DISABLED;
        }
        break;
    case MSG_SUPACT_SPAWN:
        if (info->numActors < info->maxActors && info->remaining) {
            if (arg) {
                n = (info->flags >> 8) & 0xF;
                info->flags = (s32)info->flags & 0xF0FF;
                info->flags = info->flags | ((n + 1) << 8);
            } else {
                n = (info->flags >> 12) & 0xF;
                info->flags = (s32)info->flags & 0x0FFF;
                info->flags = info->flags | ((n + 1) << 12);
            }
        }
        break;
    }
}

void SupAct_SendMsgToSuperActor(s32 number, s32 type, s32 arg)
{
    SupAct **p = gSupActGlobal->list;
    SupAct *supAct;
    s32 n = gSupActGlobal->count;

    for (; n > 0; n--) {
        supAct = *p++;
        if (supAct->info->init.def->id == number) {
            sendMessageToSuperActor(supAct, type, arg);
            return;
        }
    }
}

void SupAct_SendMsgToGroupOfSuperActors(s32 group, s32 type, s32 arg)
{
    SupAct **p = gSupActGlobal->list;
    SupAct *supAct;
    s32 n = gSupActGlobal->count;

    for (; n > 0; n--) {
        supAct = *p++;
        if (supAct->info->init.def->group == group) {
            sendMessageToSuperActor(supAct, type, arg);
        }
    }
}

void SupAct_Simulate(s32 time)
{
    SupAct **p = gSupActGlobal->list;
    SupAct *supAct;
    SupActInfo *info;
    s32 n = gSupActGlobal->count;
    s32 i;

    for (; n > 0; n--) {
        supAct = *p++;
        info = supAct->info;
        for (i = (info->flags >> 8) & 0xF; i > 0; i--) {
            spawnSuperActor(supAct, 1);
        }
        for (i = (info->flags >> 12) & 0xF; i > 0; i--) {
            spawnSuperActor(supAct, 0);
        }
        info->flags &= 0xFF;
        if (info->numActors < info->maxActors && info->remaining && !(info->flags & SUPACT_DISABLED)) {
            /*
             * BUG (release and prototype): The timer has 32 bits, but this conversion keeps only 16 bits. If the
             * timer is more than 32767 ticks (27 seconds), it becomes negative, and the super actor makes its next
             * actor immediately. On the track Passing Through, the second eagle appears immediately after the first,
             * not 50 seconds later.
             */
            info->timer = (s16)(info->timer - time);
            if (info->timer < 0) {
                info->timer += info->period;
                spawnSuperActor(supAct, 1);
            }
        }
    }
}

GLOBAL(SupActList *gSupActGlobal);
