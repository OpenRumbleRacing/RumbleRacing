/*
 * This file runs the control functions of a track. A control function is a script with a
 * condition and an action. The file gets the scripts from the track data and examines each
 * condition at a regular interval. If the condition is true, it runs the action.
 */

#include "types.h"

#include "ukernel.h"
#include "ures.h"
#include "umisc.h"

typedef struct {
    s32 runs;
    s32 period;
    s32 timer;
    s8 *condition;
    s8 *action;
} CtrlFct;

extern struct CtrlFctGlobal {
    CtrlFct *volatile list;
    volatile s32      count;
} gCtrlFctGlobal;

void CtrlFct_InitModule(void)
{
    gCtrlFctGlobal.list = NULL;
    gCtrlFctGlobal.count = 0;
}

void CtrlFct_CloseModule(void)
{
    gCtrlFctGlobal.list = NULL;
    gCtrlFctGlobal.count = 0;
}

void CtrlFct_DownLoad(Resource *res)
{
    ResChunk *chunk;
    s8 *text;
    CtrlFct *fct;
    s32 i;

    Resources_Add(res);
    chunk = Resources_GetChunkInBuffer(res->data, res->size, 'tFUN', res->key2);
    text = Resources_GetDataInBuffer(res->data, res->size, 'tEXT', res->key2);
    gCtrlFctGlobal.count = (chunk->size - sizeof(ResChunk)) / sizeof(CtrlFct);
    gCtrlFctGlobal.list = (CtrlFct *)(chunk + 1);
    i = gCtrlFctGlobal.count;
    fct = gCtrlFctGlobal.list;
    for (; i > 0; i--) {
        fct->period *= 20;
        if (fct->period < 0) {
            fct->period = -fct->period;
            fct->timer = fct->period;
        } else {
            fct->timer = (u32)Misc_RandFunc() % (u32)fct->period;
        }
        fct->condition = text + (s32)fct->condition;
        fct->action = text + (s32)fct->action;
        fct++;
    }
}

void CtrlFct_SendMail(s32 index, s32 msg, s32 value)
{
    CtrlFct *list = gCtrlFctGlobal.list;

    switch (msg) {
    case MSG_CTRLFCT_RUNS:
        list[index].runs = value;
        break;
    }
}

void CtrlFct_Simulate(s32 ticks)
{
    CtrlFct *fct = gCtrlFctGlobal.list;
    s32 i;

    for (i = 0; i < gCtrlFctGlobal.count; i++) {
        if (fct->runs) {
            fct->timer -= ticks;
            if (fct->timer < 0) {
                fct->timer += fct->period;
                if (Variables_Parse(fct->condition, 0, -1, NULL)) {
                    Variables_Parse(fct->action, 0, -1, NULL);
                    if (fct->runs > 0) {
                        fct->runs--;
                    }
                }
            }
        }
        fct++;
    }
}

GLOBAL(struct CtrlFctGlobal gCtrlFctGlobal);
