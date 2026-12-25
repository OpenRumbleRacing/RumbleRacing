/*
 * This file keeps the variables of the game scripts and runs the scripts. The variables
 * include global values, local counters, countdown timers and random numbers. A script is a
 * sequence of bytes in reverse Polish notation, and the file calculates its result with a
 * small stack. A script can also start speech and sounds, and it can send messages to
 * actors, teams, groups and networks. Actors, triggers and stream chunks use these scripts
 * for their conditions and actions.
 */

#include "types.h"

typedef struct {
    s32  values[17];
    s32  links[4];
} VariableLinks;

extern VariableLinks *gGlobalsBuffer;
extern s32 gSndToPlayIndex;
extern s32 gTimeBeforeEnd;
extern s32 gTextToDisplayIndex;
extern s32 gSimuTick;

extern s32 *gTimerVars;

#include "ukernel.h"
#include "umisc.h"

#ifdef VERSION_RELEASE
extern Vec4 gSndToPlayPosition;
#endif

#define STACK_SIZE 8

enum {
    VAR_OP_NEGATIVE_BYTE = 0x01,
    VAR_OP_BYTE = 0x02,
    VAR_OP_SHORT = 0x03,
    VAR_OP_LONG = 0x04,
    VAR_OP_KILLED = 0x05,
    VAR_OP_JUMP = 0x08,
    VAR_OP_NOT = 0x09,
    VAR_OP_SCANNED = 0x0A,
    VAR_OP_RANDOM = 0x0B,
    VAR_OP_ANNOUNCE = 0x0C,
    VAR_OP_ANNOUNCE_NOW = 0x0D,
    VAR_OP_PLAY_AMBIENT = 0x0E,
    VAR_OP_LOOP_AMBIENT = 0x0F,
    VAR_OP_GET_GLOBAL = 0x10,
    VAR_OP_GET_LINK = 0x11,
    VAR_OP_GET_TIMER = 0x12,
    VAR_OP_GET_LOCAL = 0x13,
    VAR_OP_JUMP_IF_ZERO = 0x14,
    VAR_OP_INC_GLOBAL = 0x15,
    VAR_OP_INC_LINK = 0x16,
    VAR_OP_INC_TIMER = 0x17,
    VAR_OP_INC_LOCAL = 0x18,
    VAR_OP_DEC_GLOBAL = 0x19,
    VAR_OP_DEC_LINK = 0x1A,
    VAR_OP_DEC_TIMER = 0x1B,
    VAR_OP_DEC_LOCAL = 0x1C,
    VAR_OP_SET_GLOBAL = 0x1D,
    VAR_OP_SET_LINK = 0x1E,
    VAR_OP_SET_TIMER = 0x1F,
    VAR_OP_SET_LOCAL = 0x20,
    VAR_OP_EQUAL = 0x21,
    VAR_OP_NOT_EQUAL = 0x22,
    VAR_OP_GREATER = 0x23,
    VAR_OP_GREATER_EQUAL = 0x24,
    VAR_OP_LESS = 0x25,
    VAR_OP_LESS_EQUAL = 0x26,
    VAR_OP_ADD = 0x27,
    VAR_OP_SUBTRACT = 0x28,
    VAR_OP_MULTIPLY = 0x29,
    VAR_OP_DIVIDE = 0x2A,
    VAR_OP_MODULO = 0x2B,
    VAR_OP_AND = 0x2C,
    VAR_OP_OR = 0x2D,
    VAR_OP_RETURN_IF_ZERO = 0x2E,
    VAR_OP_READ_ACTOR = 0x2F,
    VAR_OP_ADD_GLOBAL = 0x30,
    VAR_OP_ADD_LINK = 0x31,
    VAR_OP_ADD_TIMER = 0x32,
    VAR_OP_ADD_LOCAL = 0x33,
    VAR_OP_SUB_GLOBAL = 0x34,
    VAR_OP_SUB_LINK = 0x35,
    VAR_OP_SUB_TIMER = 0x36,
    VAR_OP_SUB_LOCAL = 0x37,
    VAR_OP_MSG_TO_ACTOR = 0x38,
    VAR_OP_MSG_TO_GROUP = 0x39,
    VAR_OP_MSG_TO_TEAM = 0x3A,
    VAR_OP_MSG_TO_NETWORK = 0x3B,
    VAR_OP_MSG_TO_SUPER_ACTOR = 0x3C,
    VAR_OP_MSG_TO_SUPER_GROUP = 0x3D
};

extern u8   gVarProcessStopped;
extern s32  stk[STACK_SIZE];
extern s32 *gRandomVars;
extern s32 *gLocalVars;
extern s8   gScanned[32];

s32  Stream_RequestPlayBack(s32 stream, s32 player, s32 onlyIfIdle);
void Stream_RequestUrgentPlayBack(s32 stream, s32 player);
s32  Stream_RequestAmbientPlayBack(s32 stream, Actor *actor, s32 loop);
void SupAct_SendMsgToSuperActor(s32 number, s32 type, s32 arg);
void SupAct_SendMsgToGroupOfSuperActors(s32 group, s32 type, s32 arg);
void Network_SendMsgToNetwork(s32 network, s32 type, s32 arg);

STATIC void Variables_SetInitialLink(void)
{
    gGlobalsBuffer->links[0] = (s32)&gSimuTick;
    gGlobalsBuffer->links[1] = (s32)&gTextToDisplayIndex;
    gGlobalsBuffer->links[2] = (s32)&gTimeBeforeEnd;
    gGlobalsBuffer->links[3] = (s32)&gSndToPlayIndex;
}

void Variables_InitModule(void)
{
    s32 i;

    gGlobalsBuffer->values[4] = Misc_RandFunc() % 1000;
    gGlobalsBuffer->values[5] = Misc_RandFunc() % 1000;
    gGlobalsBuffer->values[6] = Misc_RandFunc() % 1000;
    gGlobalsBuffer->values[7] = Misc_RandFunc() % 1000;
    for (i = 0; i < 32; i++) {
        gRandomVars[i] = Misc_RandFunc() % 1000;
    }
    for (i = 0; i < 100; i++) {
        gLocalVars[i] = 0;
    }
    for (i = 0; i < 32; i++) {
        gTimerVars[i] = -10;
    }
    Variables_SetInitialLink();
    gVarProcessStopped = 0;
}

void Variables_CloseModule(void)
{
}

void Variables_UpdateTimer(s32 ticks)
{
    s32 *timers = gTimerVars;
    s32 i;

    for (i = 0; i < 32; i++) {
        if (timers[i] > 0) {
            s32 left = timers[i] - ticks;

            if (left < 5) {
                left = 0;
            }
            timers[i] = left;
        }
    }
}

#ifdef VERSION_RELEASE
STATIC void Variables_SetSoundPosition(Actor *actor)
{
    if (gSndToPlayIndex) {
        if (actor) {
            CopyQuad(&gSndToPlayPosition, &actor->position);
            gSndToPlayPosition.w = 1.0f;
        } else {
            ClearQuad(&gSndToPlayPosition);
        }
    }
}
#endif

static inline s32 Abs(s32 x)
{
    s32 sign = x >> 31;

    return sign ^ (sign + x);
}

s32 Variables_Parse(s8 *p, s32 killed, s32 value, Actor *actor)
{
    s32 n;
    s32 c;
    s32 a;
    s32 b;

    a = 0;
    b = 0;
    c = 0;
    if (*p == 0) {
        return 1;
    }
    if (gVarProcessStopped) {
        return 0;
    }
    n = 1;
    stk[0] = 1;
    if (value >= 0) {
        stk[1] = value;
        n++;
    }
    do {
        s32 op = *p++;

        if (op & 0x80) {
            a = op & 0x7F;
        } else {
            if (op >= VAR_OP_NOT) {
                a = stk[--n];
                if (op >= VAR_OP_SET_GLOBAL) {
                    b = stk[--n];
                    if (op >= VAR_OP_MSG_TO_ACTOR) {
                        c = stk[--n];
                    }
                }
            }
            switch (op) {
            case VAR_OP_NEGATIVE_BYTE:
                a = -(*(u8 *)p++ + 1);
                break;
            case VAR_OP_BYTE:
                a = *(u8 *)p++ + 0x80;
                break;
            case VAR_OP_SHORT:
                a = p[0] << 8 | (u8)p[1];
                p += 2;
                break;
            case VAR_OP_LONG:
                op = p[0];
                op = op << 8 | (u8)p[1];
                op = op << 8 | (u8)p[2];
                a = op << 8 | (u8)p[3];
                p += 4;
                break;
            case VAR_OP_KILLED:
                a = killed;
                break;
            case VAR_OP_JUMP:
                p += *(u8 *)p;
                continue;
            case VAR_OP_GET_GLOBAL:
                a = gGlobalsBuffer->values[a];
                break;
            case VAR_OP_GET_LINK:
                a = *(s32 *)gGlobalsBuffer->links[a];
                break;
            case VAR_OP_GET_TIMER:
                a = gTimerVars[a] / 5;
                break;
            case VAR_OP_GET_LOCAL:
                a = gLocalVars[a];
                break;
            case VAR_OP_SET_GLOBAL:
                gGlobalsBuffer->values[a] = b;
                continue;
            case VAR_OP_SET_LINK:
                *(s32 *)gGlobalsBuffer->links[a] = b;
                continue;
            case VAR_OP_SET_TIMER:
                gTimerVars[a] = b * 5;
                continue;
            case VAR_OP_SET_LOCAL:
                gLocalVars[a] = b;
                continue;
            case VAR_OP_INC_GLOBAL:
                gGlobalsBuffer->values[a]++;
                break;
            case VAR_OP_INC_LINK:
                gGlobalsBuffer->links[a]++;
                break;
            case VAR_OP_INC_TIMER:
                gTimerVars[a] += 5;
                break;
            case VAR_OP_INC_LOCAL:
                gLocalVars[a]++;
                break;
            case VAR_OP_DEC_GLOBAL:
                gGlobalsBuffer->values[a]--;
                break;
            case VAR_OP_DEC_LINK:
                gGlobalsBuffer->links[a]--;
                break;
            case VAR_OP_DEC_TIMER:
                gTimerVars[a] -= 5;
                break;
            case VAR_OP_DEC_LOCAL:
                gLocalVars[a]--;
                break;
            case VAR_OP_ADD_GLOBAL:
                gGlobalsBuffer->values[a] += b;
                break;
            case VAR_OP_ADD_LINK:
                gGlobalsBuffer->links[a] += b;
                break;
            case VAR_OP_ADD_TIMER:
                gTimerVars[a] += b * 5;
                break;
            case VAR_OP_ADD_LOCAL:
                gLocalVars[a] += b;
                break;
            case VAR_OP_SUB_GLOBAL:
                gGlobalsBuffer->values[a] -= b;
                break;
            case VAR_OP_SUB_LINK:
                gGlobalsBuffer->links[a] -= b;
                break;
            case VAR_OP_SUB_TIMER:
                gTimerVars[a] -= b * 5;
                break;
            case VAR_OP_SUB_LOCAL:
                gLocalVars[a] -= b;
                break;
            case VAR_OP_NOT:
                a = !a;
                break;
            case VAR_OP_SCANNED:
                a = gScanned[a];
                break;
            case VAR_OP_RANDOM:
                if (a >= 0) {
                    a = gRandomVars[a % 32];
                } else {
                    b = Abs(Misc_RandFunc());
                    a = b % -a;
                }
                break;
            case VAR_OP_LOOP_AMBIENT:
                a = Stream_RequestAmbientPlayBack(a, actor, 1);
                break;
            case VAR_OP_PLAY_AMBIENT:
                a = Stream_RequestAmbientPlayBack(a, actor, 0);
                break;
            case VAR_OP_ANNOUNCE_NOW:
                Stream_RequestUrgentPlayBack(a, 0);
                continue;
            case VAR_OP_ANNOUNCE: {
                s32 chance = Misc_Rand2() & 0xFF;

                switch (gGlobalsBuffer->values[13]) {
                case 0:
                    chance -= 0xCC;
                    break;
                case 1:
                    chance -= 0x80;
                    break;
                case 2:
                    chance -= 0x34;
                    break;
                default:
                    chance = 0;
                    break;
                }
                if (chance > 0) {
                    Stream_RequestPlayBack(a, 0, 0);
                }
                continue;
            }
            case VAR_OP_JUMP_IF_ZERO:
                if (!a) {
                    p += *(u8 *)p;
                } else {
                    p++;
                }
                continue;
            case VAR_OP_EQUAL:
                a = b == a;
                break;
            case VAR_OP_NOT_EQUAL:
                a = b != a;
                break;
            case VAR_OP_GREATER:
                a = b > a;
                break;
            case VAR_OP_GREATER_EQUAL:
                a = b >= a;
                break;
            case VAR_OP_LESS:
                a = b < a;
                break;
            case VAR_OP_LESS_EQUAL:
                a = b <= a;
                break;
            case VAR_OP_ADD:
                a = a + b;
                break;
            case VAR_OP_SUBTRACT:
                a = b - a;
                break;
            case VAR_OP_MULTIPLY:
                a = a * b;
                break;
            case VAR_OP_DIVIDE:
                a = b / a;
                break;
            case VAR_OP_MODULO:
                if (a <= 0) {
                    a = b & -a;
                } else {
                    a = b % a;
                }
                break;
            case VAR_OP_AND:
                a = b && a;
                break;
            case VAR_OP_OR:
                a = b || a;
                break;
            case VAR_OP_RETURN_IF_ZERO:
                if (b) {
                    continue;
                }
#ifdef VERSION_RELEASE
                Variables_SetSoundPosition(actor);
#endif
                return a;
            case VAR_OP_READ_ACTOR:
                if (b == 0) {
                    a = actor->cmd(ACTOR_CMD_READDATA, actor, (void *)a, NULL);
                } else if (b >= 0) {
                    a = Kernel_ReadDataFromActor(b, (void *)a);
                }
#ifndef VERSION_RELEASE
                else {
                    continue;
                }
#endif
                break;
            case VAR_OP_MSG_TO_ACTOR:
                if (c == 0) {
                    Kernel_SendMsgToActor(actor->number, b, a);
                } else {
                    Kernel_SendMsgToActor(c, b, a);
                }
                continue;
            case VAR_OP_MSG_TO_TEAM:
                Kernel_SendMsgToTeam(c, b, a);
                continue;
            case VAR_OP_MSG_TO_GROUP:
                Kernel_SendMsgToGroup(c, b, a);
                continue;
            case VAR_OP_MSG_TO_NETWORK:
                Network_SendMsgToNetwork(c, b, a);
                continue;
            case VAR_OP_MSG_TO_SUPER_ACTOR:
                SupAct_SendMsgToSuperActor(c, b, a);
                continue;
            case VAR_OP_MSG_TO_SUPER_GROUP:
                SupAct_SendMsgToGroupOfSuperActors(c, b, a);
                continue;
            default:
                continue;
            }
        }
        stk[n++] = a;
    } while (*p);
#ifdef VERSION_RELEASE
    Variables_SetSoundPosition(actor);
#endif
    return stk[--n];
}

GLOBAL(u8 gVarProcessStopped);
GLOBAL(s32 stk[STACK_SIZE]);
