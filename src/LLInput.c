/*
 * This file reads the two game controllers. It finds the type of each controller and sets it
 * to the correct mode. For each update, it reads the buttons and the sticks and keeps them
 * for the other modules. The file also starts and stops the two vibration motors of each
 * controller. If a player connects a different controller, the file finds the type again.
 */

#include "llinput.h"
#include "sce.h"

#define VIBRATION_TICKS 0x4B

#define PAD_STATE_FINDCTP1 2
#define PAD_STATE_STABLE   6

#define PAD_ID_DIGITAL   4
#define PAD_ID_DUALSHOCK 7
#define PAD_MODE_CURID   1
#define PAD_MODE_CUREXID 2
#define PAD_MODE_TABLE   4

#define BTN_DPAD_UP    0x1000
#define BTN_DPAD_RIGHT 0x2000
#define BTN_DPAD_DOWN  0x4000
#define BTN_DPAD_LEFT  0x8000

s32 gFunkyTicks;
static u8 gSCEInited;
static u8 gbDPadEmulation;
static u8 gbAlwaysUseAnalog;
static ExtCtrlInfo gExtCtrlInfo[PAD_COUNT];
static u8 gPad_dma_buf[PAD_COUNT][0x100];
static PadReadData gRdata[PAD_COUNT];
static s32 gPAD_LIB_CALL_Limiter;

s32 Input_InitModule(s32 alwaysUseAnalog)
{
    s32 err;
    s32 i;

    gbAlwaysUseAnalog = alwaysUseAnalog;
    gbDPadEmulation = 0;
    if (scePadInit(0) != 1) {
        return -3;
    }
    gSCEInited = 1;

    for (i = 0; i < PAD_COUNT; i++) {
        gExtCtrlInfo[i].opened = 0;
        gExtCtrlInfo[i].vibrationOn = 1;
        gExtCtrlInfo[i].type = PAD_TYPE_NONE;
        gExtCtrlInfo[i].subType = PAD_TYPE_NONE;
        gExtCtrlInfo[i].state = PAD_DETECT;
        gExtCtrlInfo[i].canVibrate = 0;
        gExtCtrlInfo[i].lastId = 0;
        gExtCtrlInfo[i].connected = 0;
        gExtCtrlInfo[i].actDirty = 0;
    }

    err = -4;
    for (i = 0; i < PAD_COUNT; i++, err--) {
        if (scePadPortOpen(i, 0, gPad_dma_buf[i]) != 1) {
            Input_CloseModule();
            return err;
        }
        gExtCtrlInfo[i].opened = 1;
    }
    gPAD_LIB_CALL_Limiter = 0;
    return 0;
}

void Input_CloseModule(void)
{
    s32 i;

    if (gSCEInited) {
        for (i = 0; i < PAD_COUNT; i++) {
            if (gExtCtrlInfo[i].opened) {
                scePadPortClose(i, 0);
            }
        }
        scePadEnd();
        gSCEInited = 0;
    }
}

STATIC void Input_ResetPad(ExtCtrlInfo *info)
{
    info->state = PAD_DETECT;
    info->canVibrate = 0;
    info->connected = 0;
    info->actDirty = 0;
    info->actData[0] = 0;
    info->actData[1] = 0;
    info->stopTick[0] = 0;
    info->stopTick[1] = 0;
}

STATIC void Input_UpdatePad(s32 port, s32 slot, PadReadData *data, ExtCtrlInfo *info)
{
    s32 padState;
    s32 i;
    s32 r;
    s32 id;

    info->connected = 0;
    padState = scePadGetState(port, slot);
    if (padState == 0) {
        info->type = PAD_TYPE_NONE;
        info->subType = PAD_TYPE_NONE;
        Input_ResetPad(info);
        return;
    }

    switch (info->state) {
    case PAD_DETECT:
        if (padState != PAD_STATE_STABLE && padState != PAD_STATE_FINDCTP1) {
            break;
        }
        info->modeId = scePadInfoMode(port, slot, PAD_MODE_CURID, 0);
        if (info->modeId == 0) {
            break;
        }
        info->modeExId = scePadInfoMode(port, slot, PAD_MODE_CUREXID, 0);
        if (info->modeExId > 0) {
            info->modeId = info->modeExId;
        }

        switch (info->modeExId) {
        case 0:
            if (info->modeId == PAD_ID_DIGITAL) {
                info->type = PAD_TYPE_DIGITAL;
                info->subType = PAD_TYPE_DIGITAL;
            } else {
                info->type = PAD_TYPE_OTHER;
                info->subType = PAD_TYPE_OTHER;
            }
            info->state = PAD_READY;
            break;
        case PAD_ID_DIGITAL:
            info->state = PAD_DIGITAL;
            if (gbAlwaysUseAnalog) {
                s32 count;

                count = scePadInfoMode(port, slot, PAD_MODE_TABLE, -1);
                for (i = 0; i < count; i++) {
                    if (scePadInfoMode(port, slot, PAD_MODE_TABLE, i) == PAD_ID_DUALSHOCK) {
                        break;
                    }
                }
                if (i < count) {
                    if (scePadSetMainMode(port, slot, i, 3) == 1) {
                        info->state = PAD_DETECT;
                    }
                }
            }
            break;
        case PAD_ID_DUALSHOCK:
            info->state = PAD_ANALOG;
            break;
        default:
            info->type = PAD_TYPE_OTHER;
            info->subType = PAD_TYPE_OTHER;
            info->state = PAD_READY;
            break;
        }

        if (info->state != PAD_READY) {
            s32 count;
            u8 next = 0;

            for (i = 0; i < 6; i++) {
                info->actAlign[i] = 0xFF;
            }
            info->motor[0] = PAD_NO_MOTOR;
            info->motor[1] = PAD_NO_MOTOR;

            count = scePadInfoAct(port, slot, -1, 0);
            if (count > 2) {
                count = 2;
            }
            for (i = 0; i < count; i++) {
                r = scePadInfoAct(port, slot, i, 3);
                if (r == 0) {
                    if (info->motor[0] == PAD_NO_MOTOR) {
                        info->actAlign[i] = next;
                        info->motor[0] = next;
                        next++;
                    }
                } else if (r == 1) {
                    if (info->motor[1] == PAD_NO_MOTOR) {
                        info->actAlign[i] = next;
                        info->motor[1] = next;
                        info->canVibrate = 1;
                        next++;
                    }
                }
            }
        }
        if (info->state != PAD_DIGITAL && info->state != PAD_ANALOG) {
            break;
        }
    case PAD_DIGITAL:
        if (scePadSetActAlign(port, slot, info->actAlign)) {
            info->state++;
        }
        break;

    case PAD_DIGITAL_WAIT:
        r = scePadGetReqState(port, slot);
        if (r == 1) {
            info->state--;
        } else if (r == 0) {
            info->type = PAD_TYPE_DIGITAL;
            if (scePadInfoPressMode(port, slot)) {
                info->subType = PAD_TYPE_PRESSURE;
            } else {
                info->subType = PAD_TYPE_ANALOG;
            }
            info->state = PAD_READY;
        }
        break;

    case PAD_ANALOG:
        if (scePadSetActAlign(port, slot, info->actAlign)) {
            info->state++;
        }
        break;

    case PAD_ANALOG_WAIT:
        r = scePadGetReqState(port, slot);
        if (r == 1) {
            info->state--;
        } else if (r == 0) {
            if (scePadInfoPressMode(port, slot) == 1) {
                info->type = PAD_TYPE_PRESSURE;
                info->subType = PAD_TYPE_PRESSURE;
                info->state = PAD_READY;
            } else {
                info->type = PAD_TYPE_ANALOG;
                info->subType = PAD_TYPE_ANALOG;
                info->state = PAD_READY;
            }
        }
        break;
    }

    if (info->state == PAD_READY && (padState == PAD_STATE_STABLE || padState == PAD_STATE_FINDCTP1)) {
        if (scePadRead(port, slot, data) && data->fail == 0) {
            u16 *buttons = &data->buttons;
            u32 raw;

            raw = (u16)(((u8 *)buttons)[0] << 8 | ((u8 *)buttons)[1]);
            *buttons = raw ^ 0xFFFF;
            info->connected = 1;

            if (gbDPadEmulation && (info->type == PAD_TYPE_ANALOG || info->type == PAD_TYPE_PRESSURE)) {
                u8 *stick = data->stick;

                if (stick[2] > 0xAA) {
                    *buttons |= BTN_DPAD_RIGHT;
                    *buttons &= ~BTN_DPAD_LEFT;
                } else if (stick[2] < 0x56) {
                    *buttons |= BTN_DPAD_LEFT;
                    *buttons &= ~BTN_DPAD_RIGHT;
                }
                if (stick[3] > 0xAA) {
                    *buttons |= BTN_DPAD_DOWN;
                    *buttons &= ~BTN_DPAD_UP;
                } else if (stick[3] < 0x56) {
                    *buttons |= BTN_DPAD_UP;
                    *buttons &= ~BTN_DPAD_DOWN;
                }
            }
        }

        id = data->id;
        if (id) {
            s32 lastId = info->lastId;

            if (lastId && id != lastId) {
                Input_ResetPad(info);
            }
            info->lastId = data->id;
        }
    }

    for (i = 0; i < 2; i++) {
        if (info->stopTick[i] && info->stopTick[i] < gFunkyTicks) {
            s32 motor = info->motor[i];

            if (motor != PAD_NO_MOTOR) {
                info->actData[motor] = 0;
            }
            info->stopTick[i] = 0;
            info->actDirty = 1;
        }
    }

    if (info->actDirty && (gPAD_LIB_CALL_Limiter & 1) == port) {
        scePadSetActDirect(port, 0, info->actData);
        info->actDirty = 0;
    }
}

void Input_Update(void)
{
    s32 i;

    gFunkyTicks += 5;
    gPAD_LIB_CALL_Limiter++;
    for (i = 0; i < PAD_COUNT; i++) {
        Input_UpdatePad(i, 0, &gRdata[i], &gExtCtrlInfo[i]);
    }
}

s32 Input_ReadControlPad(s32 pad)
{
    if (gExtCtrlInfo[pad].connected) {
        PadReadData *data = &gRdata[pad];

        return data->buttons;
    }
    return 0;
}

s32 Input_GetPadType(s32 pad)
{
    return gExtCtrlInfo[pad].type;
}

u8 *Input_GetStickInfo(s32 pad)
{
    ExtCtrlInfo *info = &gExtCtrlInfo[pad];

    if ((info->type == PAD_TYPE_ANALOG || info->type == PAD_TYPE_PRESSURE) && info->connected) {
        return gRdata[pad].stick;
    }
    return NULL;
}

void Input_VibrateBuzz(s32 pad, s32 on)
{
    ExtCtrlInfo *info = &gExtCtrlInfo[pad];

    if (info->vibrationOn && info->canVibrate) {
        s32 motor = info->motor[0];

        if (motor != PAD_NO_MOTOR) {
            if (on) {
                info->actData[motor] = 1;
                info->stopTick[0] = gFunkyTicks + VIBRATION_TICKS;
            } else {
                info->actData[motor] = 0;
                info->stopTick[0] = 0;
            }
            info->actDirty = 1;
        }
    }
}

void Input_VibrateWave(s32 pad, s32 strength)
{
    ExtCtrlInfo *info = &gExtCtrlInfo[pad];

    if (info->vibrationOn && info->canVibrate) {
        s32 motor = info->motor[1];

        if (motor != PAD_NO_MOTOR) {
            strength = strength < 0 ? 0 : strength > 0xFF ? 0xFF
                                                          : strength;
            if (strength) {
                info->actData[motor] = strength;
                info->stopTick[1] = gFunkyTicks + VIBRATION_TICKS;
            } else {
                info->actData[motor] = 0;
                info->stopTick[1] = 0;
            }
            info->actDirty = 1;
        }
    }
}

s32 Input_CanPadVibrate(s32 pad)
{
    return gExtCtrlInfo[pad].canVibrate;
}

void Input_StopAllVibration(void)
{
    s32 i;

    for (i = 0; i < PAD_COUNT; i++) {
        Input_StopVibration(i);
    }
}

void Input_StopVibration(s32 pad)
{
    ExtCtrlInfo *info;

    Input_VibrateBuzz(pad, 0);
    Input_VibrateWave(pad, 0);
    info = &gExtCtrlInfo[pad];
    if (info->actDirty) {
        scePadSetActDirect(pad, 0, info->actData);
        info->actDirty = 0;
    }
}

void Input_SetVibrationStatus(s32 pad, s32 on)
{
    if (on) {
        gExtCtrlInfo[pad].vibrationOn = 1;
    } else {
        Input_StopVibration(pad);
        gExtCtrlInfo[pad].vibrationOn = 0;
    }
}
