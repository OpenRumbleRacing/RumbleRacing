/*
 * This file declares the controller input module. It contains the data types for the state of
 * each controller and for its buttons and sticks. It also declares the functions that read the
 * controllers and control their vibration motors.
 */

#ifndef LLINPUT_H
#define LLINPUT_H
#include "types.h"

#define PAD_COUNT 2
#define PAD_NO_MOTOR 0xFF

typedef struct {
    u8  opened;
    u8  lastId;
    u8  connected;
    u8  actDirty;
    s32 vibrationOn;
    s32 state;
    u8  type;
    u8  subType;
    s32 modeId;
    s32 modeExId;
    u8  actData[2];
    u8  motor[2];
    s32 stopTick[2];
    u8  actAlign[6];
    u8  canVibrate;
    u8  unk_2B;
} ExtCtrlInfo;
ASSERT_SIZE(ExtCtrlInfo, 0x2C);

enum {
    PAD_DETECT       = 0,
    PAD_DIGITAL      = 0x28,
    PAD_DIGITAL_WAIT = 0x29,
    PAD_ANALOG       = 0x46,
    PAD_ANALOG_WAIT  = 0x47,
    PAD_READY        = 0x63
};

#define PAD_L1                          0x0004
#define PAD_R1                          0x0008
#define PAD_TRIANGLE                    0x0010
#define PAD_CIRCLE                      0x0020
#define PAD_CROSS                       0x0040
#define PAD_SQUARE                      0x0080
#define PAD_START                       0x0800
#define PAD_UP                          0x1000
#define PAD_RIGHT                       0x2000
#define PAD_DOWN                        0x4000
#define PAD_LEFT                        0x8000

enum {
    PAD_TYPE_NONE,
    PAD_TYPE_OTHER,
    PAD_TYPE_DIGITAL,
    PAD_TYPE_ANALOG,
    PAD_TYPE_PRESSURE
};

typedef struct {
    u8  fail;
    u8  id;
    u16 buttons;
    u8  stick[4];
    u8  unk_08[0x18];
} PadReadData;
ASSERT_SIZE(PadReadData, 0x20);

s32  Input_InitModule(s32 alwaysUseAnalog);
void Input_CloseModule(void);
void Input_Update(void);
u8  *Input_GetStickInfo(s32 pad);
void Input_VibrateBuzz(s32 pad, s32 on);
void Input_VibrateWave(s32 pad, s32 strength);
void Input_StopAllVibration(void);
void Input_StopVibration(s32 pad);
void Input_SetVibrationStatus(s32 pad, s32 on);
s32 Input_ReadControlPad(s32 pad);
s32 Input_GetPadType(s32 pad);
s32 Input_CanPadVibrate(s32 pad);

#endif
