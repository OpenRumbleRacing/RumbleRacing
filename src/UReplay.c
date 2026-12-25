/*
 * This file records a race and plays it again. During a race, it records the buttons and the
 * sticks of each player, and the duration of each frame. It also keeps the start value of the
 * random numbers. During a replay, it gives the same inputs and frame times back to the game,
 * thus the race occurs again in the same way. It stops the record when the buffer is full.
 */

#include "types.h"
#include "llinput.h"
#include "uactcar.h"
#include "ucirc.h"
#include "urace.h"

typedef struct {
    u8  count;
    u8  leftX;
    u8  leftY;
    u8  rightY;
    u16 buttons;
} ReplayInput;

#define REPLAY_MOVED 0x80

typedef struct {
    u8 count;
    u8 high;
    u8 value;
} ReplayTick;

#define TICK_COUNT(tick) ((u16)((tick)->count | (((tick)->high & 0xF0) << 4)))
#define TICK_VALUE(tick) ((u16)((tick)->value | (((tick)->high & 0xF) << 8)))

#define REPLAY_INPUTS 0xA000
#define REPLAY_TICKS  0x2800

typedef struct {
    s8           numPlayers;
    u8           unk_01;
    s8           done;
    s32          seed;
    u16          inputLeft[2];
    s32          tickLeft;
    ReplayInput *inputStart[2];
    ReplayInput *input[2];
    ReplayTick  *tickStart;
    ReplayTick  *tick;
    u8           data[2 * REPLAY_INPUTS * 6 + REPLAY_TICKS * 3];
} ReplayData;
ASSERT_SIZE(ReplayData, 0x7F828);

extern ReplayData *gReplayDataPtr;
extern Variables  *gGlobalsBuffer;
extern CarActor   *gLocalPlayers[2];
extern UserKeys    gUserKeysArray[2];

void Replay_FinishReplayRecording(void)
{
    ReplayTick *tick;
    s32 i;

    if (gGlobalsBuffer->replay || !gGlobalsBuffer->numPlayers || !gReplayDataPtr) {
        return;
    }
    for (i = 0; i < gReplayDataPtr->numPlayers; i++) {
        gReplayDataPtr->input[i][1].count = 0;
        gReplayDataPtr->input[i]++;
    }
    tick = gReplayDataPtr->tick;
    tick[1].count = 0;
    tick[1].high &= 0xF;
    gReplayDataPtr->tick++;
}

s32 Replay_PlayBackReplayInput(void)
{
    ReplayInput *input;
    s32 pressed;
    s32 buttons;
    s32 i;
    ReplayTick *tick;
    u8 done;

    done = gReplayDataPtr->done;
    for (i = 0; i < gReplayDataPtr->numPlayers; i++) {
        if (gLocalPlayers[i]->finishTime) {
            continue;
        }
        if (!done) {
            input = gReplayDataPtr->input[i];
            if (gReplayDataPtr->inputLeft[i] == 0) {
                input++;
                if (input->count == 0) {
                    input--;
                    gReplayDataPtr->done = 1;
                    done = 1;
                } else {
                    gReplayDataPtr->inputLeft[i] = input->count;
                    gReplayDataPtr->input[i] = input;
                }
            }
        }
        if (!done) {
            gReplayDataPtr->inputLeft[i]--;
            pressed = input->buttons;
        } else {
            pressed = 0;
        }
        buttons = gLocalPlayers[i]->driver->buttons;
        buttons &= ~(gUserKeysArray[i].left | gUserKeysArray[i].right | gUserKeysArray[i].reset | PAD_UP | PAD_DOWN | gUserKeysArray[i].accelerate |
                                              gUserKeysArray[i].brake | gUserKeysArray[i].lookBack | gUserKeysArray[i].stunt | gUserKeysArray[i].reverse |
                                              gUserKeysArray[i].powerUps[0] | gUserKeysArray[i].powerUps[1]);
        if (pressed & 1) {
            buttons |= (u16)gUserKeysArray[i].left;
        }
        if (pressed & 2) {
            buttons |= (u16)gUserKeysArray[i].right;
        }
        if (pressed & 4) {
            buttons |= (u16)gUserKeysArray[i].accelerate;
        }
        if (pressed & 8) {
            buttons |= (u16)gUserKeysArray[i].brake;
        }
        if (pressed & 0x10) {
            buttons |= (u16)gUserKeysArray[i].reverse;
        }
        if (pressed & 0x20) {
            buttons |= (u16)gUserKeysArray[i].reset;
        }
        if (pressed & 0x40) {
            buttons |= (u16)gUserKeysArray[i].powerUps[0];
        }
        if (pressed & 0x80) {
            buttons |= (u16)gUserKeysArray[i].powerUps[1];
        }
        if (pressed & 0x100) {
            buttons |= PAD_UP;
        }
        if (pressed & 0x200) {
            buttons |= PAD_DOWN;
        }
        if (pressed & 0x400) {
            buttons |= (u16)gUserKeysArray[i].lookBack;
        }
        if (pressed & 0x800) {
            buttons |= (u16)gUserKeysArray[i].stunt;
        }
        gLocalPlayers[i]->driver->buttons = buttons;
        gLocalPlayers[i]->driver->moved = 0;
        if (!done && (input->leftY & REPLAY_MOVED)) {
            gLocalPlayers[i]->driver->moved |= 1;
            if (done) {
                goto noLeft;
            }
            gLocalPlayers[i]->driver->leftX = input->leftX;
            gLocalPlayers[i]->driver->leftY = input->leftY & 0x7F;
        } else {
noLeft:
            gLocalPlayers[i]->driver->leftX = 0x80;
            gLocalPlayers[i]->driver->leftY = 0x40;
        }
        if (!done && (input->rightY & REPLAY_MOVED)) {
            gLocalPlayers[i]->driver->moved |= 2;
            if (done) {
                goto noRight;
            }
            gLocalPlayers[i]->driver->rightX = 0x80;
            gLocalPlayers[i]->driver->rightY = input->rightY & 0x7F;
        } else {
noRight:
            gLocalPlayers[i]->driver->rightX = 0x80;
            gLocalPlayers[i]->driver->rightY = 0x40;
        }
    }
    if (done) {
        return -2;
    }
    tick = gReplayDataPtr->tick;
    if (!gReplayDataPtr->tickLeft) {
        tick++;
        gReplayDataPtr->tick = tick;
        gReplayDataPtr->tickLeft = TICK_COUNT(tick);
        if (!gReplayDataPtr->tickLeft) {
            gReplayDataPtr->done = 1;
            return -2;
        }
    }
    gReplayDataPtr->tickLeft--;
    return TICK_VALUE(tick);
}

void Replay_RecordReplayInput(u32 value)
{
    u16 pressed;
    ReplayInput *input;
    ReplayTick *tick;
    CarDriver *driver;
    s32 i;
    s32 buttons;

    if (gReplayDataPtr && !gReplayDataPtr->done) {
        for (i = 0; i < gReplayDataPtr->numPlayers; i++) {
            if (gLocalPlayers[i]->finishTime) {
                continue;
            }
            driver = gLocalPlayers[i]->driver;
            buttons = driver->buttons;
            pressed = 0;
            if (buttons & gUserKeysArray[i].left) {
                pressed |= 1;
            }
            if (buttons & gUserKeysArray[i].right) {
                pressed |= 2;
            }
            if (buttons & gUserKeysArray[i].accelerate) {
                pressed |= 4;
            }
            if (buttons & gUserKeysArray[i].brake) {
                pressed |= 8;
            }
            if (buttons & gUserKeysArray[i].reverse) {
                pressed |= 0x10;
            }
            if (buttons & gUserKeysArray[i].reset) {
                pressed |= 0x20;
            }
            if (buttons & gUserKeysArray[i].powerUps[0]) {
                pressed |= 0x40;
            }
            if (buttons & gUserKeysArray[i].powerUps[1]) {
                pressed |= 0x80;
            }
            if (buttons & PAD_UP) {
                pressed |= 0x100;
            }
            if (buttons & PAD_DOWN) {
                pressed |= 0x200;
            }
            if (buttons & gUserKeysArray[i].lookBack) {
                pressed |= 0x400;
            }
            if (buttons & gUserKeysArray[i].stunt) {
                pressed |= 0x800;
            }
            Input_GetStickInfo(i);
            input = gReplayDataPtr->input[i];
            if (pressed != input->buttons || (!(driver->moved & 1) && (input->leftY & REPLAY_MOVED)) ||
                (!(driver->moved & 2) && (input->rightY & REPLAY_MOVED)) ||
                ((driver->moved & 1) && (!(input->leftY & REPLAY_MOVED) || input->leftX != driver->leftX ||
                                         (input->leftY & 0x7F) != driver->leftY)) ||
                ((driver->moved & 2) && (!(input->rightY & REPLAY_MOVED) || (input->rightY & 0x7F) != driver->rightY)) ||
                input->count == 0xFF) {
                if (((u32)input - (u32)gReplayDataPtr->inputStart[i]) / sizeof(ReplayInput) > REPLAY_INPUTS - 3) {
                    gReplayDataPtr->done = 1;
                    Replay_FinishReplayRecording();
                } else {
                    input++;
                    input->count = 1;
                    if (driver->moved & 1) {
                        input->leftX = driver->leftX;
                        input->leftY = driver->leftY & 0x7F;
                        input->leftY |= REPLAY_MOVED;
                    } else {
                        input->leftX = 0x80;
                        input->leftY = 0x40;
                    }
                    if (driver->moved & 2) {
                        input->rightY = driver->rightY & 0x7F;
                        input->rightY |= REPLAY_MOVED;
                    } else {
                        input->rightY = 0x40;
                    }
                    input->buttons = pressed;
                    gReplayDataPtr->input[i] = input;
                }
            } else {
                input->count++;
            }
        }
        tick = gReplayDataPtr->tick;
        if (value != TICK_VALUE(tick) || (tick->count | ((tick->high & 0xF0) << 4)) == 0xFFF) {
            if (((u32)tick - (u32)gReplayDataPtr->tickStart) / sizeof(ReplayTick) > REPLAY_TICKS - 3) {
                gReplayDataPtr->done = 1;
                Replay_FinishReplayRecording();
            } else {
                tick++;
                tick->count = 1;
                tick->high &= 0xF;
                tick->value = value;
                tick->high = (tick->high & 0xF0u) | ((value >> 8) & 0xF);
                gReplayDataPtr->tick = tick;
            }
        } else {
            u32 count = (((tick->high & 0xF0) << 4) | tick->count) + 1;

            tick->count = count;
            tick->high = (tick->high & 0xFu) | ((count >> 4) & 0xF0);
        }
    }
}

s32 Replay_InitReplay(s32 seed)
{
    s32 n;
    u8 *data;
    s32 i;

    if (!gReplayDataPtr || !gGlobalsBuffer->numPlayers) {
        gGlobalsBuffer->replay = 0;
        return seed;
    }
    gReplayDataPtr->done = 0;
    n = gGlobalsBuffer->numPlayers;
    if (gGlobalsBuffer->replay) {
        data = gReplayDataPtr->data;
        for (i = 0; i < n; i++, data += REPLAY_INPUTS * sizeof(ReplayInput)) {
            gReplayDataPtr->inputStart[i] = (ReplayInput *)data;
            gReplayDataPtr->input[i] = (ReplayInput *)data;
            gReplayDataPtr->input[i]++;
            gReplayDataPtr->inputLeft[i] = gReplayDataPtr->input[i]->count;
        }
        gReplayDataPtr->tickStart = (ReplayTick *)data;
        gReplayDataPtr->tick = (ReplayTick *)data;
        gReplayDataPtr->tick++;
        gReplayDataPtr->tickLeft = TICK_COUNT(gReplayDataPtr->tick);
        seed = gReplayDataPtr->seed;
    } else {
        gReplayDataPtr->numPlayers = n;
        gReplayDataPtr->seed = seed;
        data = gReplayDataPtr->data;
        for (i = 0; i < n; i++, data += REPLAY_INPUTS * sizeof(ReplayInput)) {
            gReplayDataPtr->inputStart[i] = (ReplayInput *)data;
            gReplayDataPtr->input[i] = (ReplayInput *)data;
            gReplayDataPtr->inputStart[i]->count = 0xFF;
        }
        gReplayDataPtr->tickStart = (ReplayTick *)data;
        gReplayDataPtr->tick = (ReplayTick *)data;
        gReplayDataPtr->tickStart->count = 0xFF;
        gReplayDataPtr->tickStart->high = (gReplayDataPtr->tickStart->high & 0xFu) | 0xF0;
    }
    return seed;
}

void Replay_InitModule(void)
{
    if (!gReplayDataPtr) {
        gReplayDataPtr = Circular_MemAllocFunc(sizeof(ReplayData), 0, 16);
        if (!gReplayDataPtr) {
            gGlobalsBuffer->replay = 0;
        }
    }
}

GLOBAL(ReplayData *gReplayDataPtr);
