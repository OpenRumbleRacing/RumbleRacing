/*
 * This file declares the debug console of LLCon.c. The console shows lines of text on the
 * screen and accepts commands from a control pad or a USB keyboard. The file gives the
 * structures for the text lines, the buttons, the commands, the variables and the keyboard
 * data. It also declares the functions that other code uses to add a command or to send a
 * message to the console.
 */

#ifndef LLCON_H
#define LLCON_H
#include "types.h"

#pragma enumsalwaysint off
typedef enum { CO_LINE_COMMAND, CO_LINE_MESSAGE, CO_LINE_ERROR } BYTE_ENUM CO_LineType;
typedef enum { CO_DEVICE_PAD, CO_DEVICE_KEYBOARD } BYTE_ENUM CO_Device;
typedef enum { CO_VAR_FLOAT, CO_VAR_INT } BYTE_ENUM CO_VariableType;
typedef enum { CO_SHIFT_OFF, CO_SHIFT_ON } BYTE_ENUM CO_Shift;
#pragma enumsalwaysint reset

#define CO_USE_PAD      1
#define CO_USE_KEYBOARD 2

#define CO_STRING_SIZE    0x81
#define CO_HISTORY_LINES  20
#define CO_MAX_BUTTONS    40
#define CO_MAX_COMMANDS   20
#define CO_MAX_VARIABLES  20
#define CO_MAX_PARAMS     10
#define CO_HIDE_DELAY     600
#define CO_KEY_BUFFER     32

typedef u8   (*CO_CommandCall)(s32 count, char **params, void *data);
typedef void (*CO_CommandManage)(void *data);

typedef struct {
    char        text[CO_STRING_SIZE];
    CO_LineType type;
} CO_HistoryLine;
ASSERT_SIZE(CO_HistoryLine, 0x82);

typedef struct {
    CO_Device device;
    s32       button;
    char      string[0x84];
} CO_Button;
ASSERT_SIZE(CO_Button, 0x8C);

typedef struct {
    char             name[0x84];
    CO_CommandManage manage;
    CO_CommandCall   call;
    void            *data;
} CO_Command;
ASSERT_SIZE(CO_Command, 0x90);

typedef struct {
    CO_VariableType type;
    char            name[0x83];
    void           *value;
} CO_Variable;
ASSERT_SIZE(CO_Variable, 0x88);

typedef struct {
    u8 maxConnect;
    u8 nowConnect;
    u8 status[0xFE];
} CO_KeyboardInfo;
ASSERT_SIZE(CO_KeyboardInfo, 0x100);

typedef struct {
    u8 leds;
    u8 length;
    u8 data[0x7E];
} CO_KeyboardData;
ASSERT_SIZE(CO_KeyboardData, 0x80);

typedef struct {
    CO_KeyboardInfo info;
    CO_KeyboardData data;
    char buffer[CO_KEY_BUFFER];
    u8   keyDown[0x100];
    s32  write;
    s32  read;
    u8   enabled;
    s32  leds;
    s32  modifiers;
    u8   unk_2B4[0xC];
} CO_Keyboard;
ASSERT_SIZE(CO_Keyboard, 0x2C0);

typedef struct {
    u8             commandData[0x58];
    char           prompt;
    char           promptLine[0x83];
    s32            promptLength;
    CO_HistoryLine history[CO_HISTORY_LINES];
    s32            numLines;
    f32            height;
    f32            top;
    f32            bottom;
    u8             showAlways;
    CO_Button      buttons[CO_MAX_BUTTONS];
    s32            numButtons;
    s32            displayCounter;
    CO_Command     commands[CO_MAX_COMMANDS];
    s32            numCommands;
    CO_Variable    variables[CO_MAX_VARIABLES];
    s32            numVariables;
    s32            currentLine;
    s32            numHistoryLines;
    s32            carretCounter;
    s32            errorDisplay;
    u8             padDown;
    CO_Keyboard    keyboard;
    s32            inputDevices;
    u8             unk_39C4[0x3C];
} CO_ConsoleMgr;
ASSERT_SIZE(CO_ConsoleMgr, 0x3A00);

extern CO_ConsoleMgr *CO_spCurrentConsoleMgr;

void CO_vInitModule(void);
void CO_vCloseModule(void);
void CO_vManage(void);
void CO_vAddAllToDisplayList(void);
void CO_vRegisterButton(CO_Device device, s32 button, const char *string);
void CO_vRegisterCommand(const char *name, CO_CommandCall call, CO_CommandManage manage, void *data);
void CO_vSendStringToConsole(const char *string, CO_LineType type);
void CO_vAddStringAndFrameToDisplayList(const char *string, f32 x, f32 y, s32 frame);
void CO_vSelectInputDevices(s32 devices);
void CO_vRegisterGenericButtons(void);
void CO_vClearCommandDataOBJCNT(void);

#endif
