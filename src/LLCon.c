/*
 * This file contains the debug console, which shows a command line and a history of text lines
 * on the screen. The console reads the USB keyboard and the control pad. It finds the command
 * that the user types and calls the function of that command. Other modules register commands
 * and buttons with the console, and they send text to it. The console can also show and change
 * registered variables.
 */

#include "llcon.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "llinput.h"
#include "lllist.h"
#include "llprims.h"
#include "ufont.h"
#include "vu0.h"
#include "clib.h"
#include "sce.h"

void CO_vRegisterGenericCommands(void *data);

s32 DL_iGetNumberOfDisplayLists(void);

void FO_vAddStringToDisplayList(const char *string, f32 x, f32 y);

s32 sceUsbKeybdInit(void);
s32 sceUsbKeybdGetInfo(void *info);
s32 sceUsbKeybdRead(s32 index, void *data);
s32 sceUsbKeybdSync(s32 mode);

int sprintf(char *out, const char *fmt, ...);
char *strncpy(char *dst, const char *src, u32 n);
s32 strncasecmp(const char *a, const char *b, u32 n);
s32 atoi(const char *s);
f64 atof(const char *s);

#define KEY_DOWN      3
#define KEY_UP        4
#define KEY_BACKSPACE 8
#define KEY_ESCAPE    0x1B

#define CO_LEFT         ((1.0f - 0.9f) / 2.0f)
#define CO_RIGHT        (CO_LEFT + 0.9f)
#define CO_LINE_HEIGHT  0.0335f
#define CO_LINE_SPACING 0.007f

CO_ConsoleMgr CO_sConsoleMgr;
CO_ConsoleMgr *CO_spCurrentConsoleMgr = &CO_sConsoleMgr;

static char CO_chpScanCodeToCharConverter[2][256] = {
    {
        0,
        0,
        0,
        0,
        'a',
        'b',
        'c',
        'd',
        'e',
        'f',
        'g',
        'h',
        'i',
        'j',
        'k',
        'l',
        'm',
        'n',
        'o',
        'p',
        'q',
        'r',
        's',
        't',
        'u',
        'v',
        'w',
        'x',
        'y',
        'z',
        '1',
        '2',
        '3',
        '4',
        '5',
        '6',
        '7',
        '8',
        '9',
        '0',
        '\r',
        27,
        '\b',
        '\t',
        ' ',
        '-',
        '=',
        '[',
        ']',
        '\\',
        0,
        ';',
        '\'',
        '`',
        ',',
        '.',
        '/',
        0,
        14,
        15,
        16,
        17,
        18,
        19,
        20,
        21,
        22,
        23,
        24,
        25,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        1,
        2,
        3,
        4,
        0,
        '/',
        '*',
        '-',
        '+',
        '\r',
        '1',
        '2',
        '3',
        '4',
        '5',
        '6',
        '7',
        '8',
        '9',
        '0',
        '.',
        0,
        0,
        0,
        '=',
    },
    {
        0,
        0,
        0,
        0,
        'A',
        'B',
        'C',
        'D',
        'E',
        'F',
        'G',
        'H',
        'I',
        'J',
        'K',
        'L',
        'M',
        'N',
        'O',
        'P',
        'Q',
        'R',
        'S',
        'T',
        'U',
        'V',
        'W',
        'X',
        'Y',
        'Z',
        '!',
        '@',
        '#',
        '$',
        '%',
        '^',
        '&',
        '*',
        '(',
        ')',
        '\r',
        27,
        '\b',
        '\t',
        ' ',
        '_',
        '+',
        '{',
        '}',
        '|',
        0,
        ':',
        '"',
        '~',
        '<',
        '>',
        '?',
        0,
        14,
        15,
        16,
        17,
        18,
        19,
        20,
        21,
        22,
        23,
        24,
        25,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        1,
        2,
        3,
        4,
        0,
        '/',
        '*',
        '-',
        '+',
        '\r',
        '1',
        '2',
        '3',
        '4',
        '5',
        '6',
        '7',
        '8',
        '9',
        '0',
        '.',
        0,
        0,
        0,
        '=',
    }
};

STATIC void CO_vManageAutoCompletion(void);

STATIC void CO_vAddBackgroundToDisplayList(f32 x0, f32 y0, f32 x1, f32 y1)
{
    Vec4 color;
    PR_Corners corners;

    DS_SetPrimMode(PRMODE_ABE);
    DS_SetAlpha(ALPHA_SUBTRACT);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    color.x = 1.0f;
    color.y = 1.0f;
    color.z = 1.0f;
    color.w = 0.2f;
    PR_SetColor(&color);
    PR_SetCorners(&corners, x0, y0, x1, y1);
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, NULL, 2);
}

STATIC void CO_vAddFrameToDisplayList(f32 x0, f32 y0, f32 x1, f32 y1, u8 error)
{
    Vec4 color;
    PR_Corners ends;

    PR_SetCorners(&ends, x0, y0, x1, y1);
    if (error) {
        color.x = 2.0f;
        color.y = 0.0f;
        color.z = 0.0f;
        color.w = 1.0f;
    } else {
        color.x = 1.0f;
        color.y = 1.0f;
        color.z = 1.0f;
        color.w = 1.0f;
    }
    PR_SetColor(&color);
    ends.v[1].y = ends.v[0].y;
    DS_SetPrimMode(0);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(1, ends.v, NULL, NULL, 2);
    ends.v[0].y = y1;
    ends.v[1].y = y1;
    PR_vAddPrimsToDisplayList(1, ends.v, NULL, NULL, 2);
    color.x = 0.5f;
    color.y = 0.5f;
    color.z = 0.5f;
    color.w = 1.0f;
    PR_SetColor(&color);
    PR_SetCorners(&ends, x0, y0, x1, y1);
    ends.v[1].x = ends.v[0].x;
    PR_vAddPrimsToDisplayList(1, ends.v, NULL, NULL, 2);
    ends.v[0].x = x1;
    ends.v[1].x = x1;
    PR_vAddPrimsToDisplayList(1, ends.v, NULL, NULL, 2);
}

STATIC void CO_vSetConsoleContext(void)
{
    FO_vSetCurrentFont(-1);
    DS_SetAlpha(ALPHA_BLEND);
    DS_SetZMask(1);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void CO_vRestoreConsoleContext(void)
{
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void CO_vSetErrorDisplay(void)
{
    CO_spCurrentConsoleMgr->errorDisplay = 5;
}

STATIC void CO_vSetNumberOfLinesToDisplay(s32 lines)
{
    CO_spCurrentConsoleMgr->numLines = lines;
    CO_spCurrentConsoleMgr->height = 0.02f + (CO_LINE_HEIGHT * CO_spCurrentConsoleMgr->numLines +
                                              CO_LINE_SPACING * (CO_spCurrentConsoleMgr->numLines - 1));
    CO_spCurrentConsoleMgr->top = 1.0f - CO_spCurrentConsoleMgr->height - 0.05f;
    CO_spCurrentConsoleMgr->bottom = CO_spCurrentConsoleMgr->top + CO_spCurrentConsoleMgr->height;
}

STATIC u8 CO_boIsConsoleHidden(void)
{
    return CO_spCurrentConsoleMgr->displayCounter == CO_HIDE_DELAY;
}

STATIC void CO_vResetConsoleDisplayCounter(void)
{
    CO_spCurrentConsoleMgr->displayCounter = 0;
}

STATIC void CO_vSetConsoleShowAlways(u8 always)
{
    CO_spCurrentConsoleMgr->showAlways = always;
    CO_vResetConsoleDisplayCounter();
}

STATIC CO_Variable *CO_spFindVariable(const char *name)
{
    s32 i;

    for (i = 0; i < CO_spCurrentConsoleMgr->numVariables; i++) {
        if (!strcasecmp(CO_spCurrentConsoleMgr->variables[i].name, name)) {
            return &CO_spCurrentConsoleMgr->variables[i];
        }
    }
    return NULL;
}

STATIC void CO_vSetVariableValue(CO_Variable *variable, const char *string)
{
    switch (variable->type) {
    case CO_VAR_FLOAT:
        *(f32 *)variable->value = atof(string);
        break;
    case CO_VAR_INT:
        *(s32 *)variable->value = atoi(string);
        break;
    }
}

STATIC void CO_vDisplayVariable(CO_Variable *variable)
{
    char string[0x80];

    switch (variable->type) {
    case CO_VAR_FLOAT:
        sprintf(string, "%s (0x%08x) = %f", variable->name, variable->value, *(f32 *)variable->value);
        break;
    case CO_VAR_INT:
        sprintf(string, "%s (0x%08x) = %d", variable->name, variable->value, *(s32 *)variable->value);
        break;
    }
    CO_vSendStringToConsole(string, CO_LINE_MESSAGE);
}

STATIC void CO_vDisplayAllVariables(void)
{
    s32 i;

    CO_vSendStringToConsole("Registered variables:", CO_LINE_MESSAGE);
    for (i = 0; i < CO_spCurrentConsoleMgr->numVariables; i++) {
        CO_vDisplayVariable(&CO_spCurrentConsoleMgr->variables[i]);
    }
}

STATIC void CO_vDisplayAllCommands(void)
{
    char string[0x80];
    s32 i;

    CO_vSendStringToConsole("Registered commands:", CO_LINE_MESSAGE);
    for (i = 0; i < CO_spCurrentConsoleMgr->numCommands; i++) {
        sprintf(string, "%s", CO_spCurrentConsoleMgr->commands[i].name);
        CO_vSendStringToConsole(string, CO_LINE_MESSAGE);
    }
}

STATIC u8 CO_boSHOWCommandCall(s32 count, char **params, void *data)
{
    if (count == 0) {
        if (CO_spCurrentConsoleMgr->showAlways) {
            CO_vSendStringToConsole("Show status is currently 'ALWAYS'", CO_LINE_MESSAGE);
        } else {
            CO_vSendStringToConsole("Show status is currently 'AUTO'", CO_LINE_MESSAGE);
        }
        return 1;
    }
    if (count != 1) {
        CO_vSendStringToConsole("Bad params", CO_LINE_ERROR);
        return 0;
    }
    if (!strcasecmp(params[0], "ALWAYS")) {
        CO_vSetConsoleShowAlways(1);
        return 1;
    }
    if (!strcasecmp(params[0], "AUTO")) {
        CO_vSetConsoleShowAlways(0);
        return 1;
    }
    CO_vSendStringToConsole("Bad params", CO_LINE_ERROR);
    return 0;
}

STATIC u8 CO_boSETCommandCall(s32 count, char **params, void *data)
{
    CO_Variable *variable;

    if (count == 0) {
        CO_vDisplayAllVariables();
        return 1;
    }
    if (count > 0) {
        variable = CO_spFindVariable(params[0]);
        if (!variable) {
            CO_vSendStringToConsole("Variable not found", CO_LINE_ERROR);
            return 0;
        }
    }
    if (count == 1) {
        CO_vDisplayVariable(variable);
        return 1;
    }
    if (count == 2) {
        CO_vSetVariableValue(variable, params[1]);
        return 1;
    }
    CO_vSendStringToConsole("Bad params", CO_LINE_ERROR);
    return 0;
}

STATIC u8 CO_boLINESCommandCall(s32 count, char **params, void *data)
{
    s32 lines;

    if (count == 0) {
        char string[0x80];

        sprintf(string, "Number of lines is currently %d", CO_spCurrentConsoleMgr->numLines);
        CO_vSendStringToConsole(string, CO_LINE_MESSAGE);
        return 1;
    }
    if (count != 1) {
        CO_vSendStringToConsole("Bad params", CO_LINE_ERROR);
        return 0;
    }
    lines = atoi(params[0]);
    if (lines < 1 || lines > 15) {
        char string[0x80];

        sprintf(string, "Number of lines is invalid (%d-%d)", 1, 15);
        CO_vSendStringToConsole(string, CO_LINE_ERROR);
        return 0;
    }
    CO_vSetNumberOfLinesToDisplay(lines);
    return 1;
}

STATIC u8 CO_boHELPCommandCall(s32 count, char **params, void *data)
{
    CO_vDisplayAllCommands();
    return 1;
}

STATIC void CO_vRegisterSystemButtons(void)
{
    CO_vRegisterButton(CO_DEVICE_PAD, 0x800, "HELP\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0xE, "HELP\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 8, "SHOW ALWAYS\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0xF, "SHOW ALWAYS\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 2, "SHOW AUTO\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x10, "SHOW AUTO\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 4, "LINES 1\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x11, "LINES 1\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 1, "LINES 15\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x12, "LINES 15\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x40, "SET\n");
    CO_vRegisterButton(CO_DEVICE_KEYBOARD, 0x13, "SET\n");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x100, "\x1B");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x1000, "\x04");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x4000, "\x03");
    CO_vRegisterButton(CO_DEVICE_PAD, 0x2000, "\n");
}

STATIC void CO_vRegisterSystemCommands(void)
{
    CO_vRegisterCommand("SHOW", CO_boSHOWCommandCall, NULL, NULL);
    CO_vRegisterCommand("LINES", CO_boLINESCommandCall, NULL, NULL);
    CO_vRegisterCommand("SET", CO_boSETCommandCall, NULL, NULL);
    CO_vRegisterCommand("HELP", CO_boHELPCommandCall, NULL, NULL);
}

STATIC void CO_vForceConsoleToHide(void)
{
    CO_spCurrentConsoleMgr->displayCounter = CO_HIDE_DELAY;
}

STATIC u8 CO_boManageConsoleDisplay(void)
{
    if (CO_spCurrentConsoleMgr->displayCounter < CO_HIDE_DELAY) {
        if (!CO_spCurrentConsoleMgr->showAlways) {
            CO_spCurrentConsoleMgr->displayCounter++;
        }
        return 1;
    }
    return 0;
}

STATIC s32 OL_iFindFirstNonBlankCharInString(const char *string, s32 length)
{
    s32 i;

    for (i = 0; i < length; i++) {
        s32 c = string[i];

        if (c >= '!' && c <= 'z') {
            return i;
        }
    }
    return -1;
}

STATIC s32 OL_iFindLastNonBlankCharInString(const char *string, s32 length)
{
    s32 i;

    for (i = 0; i < length; i++) {
        s32 c = string[i];

        if (c < '!' || c > 'z') {
            return i - 1;
        }
    }
    return i - 1;
}

STATIC void CO_vClearPromptLine(void)
{
    CO_spCurrentConsoleMgr->promptLength = 0;
    CO_spCurrentConsoleMgr->promptLine[0] = 0;
    CO_spCurrentConsoleMgr->carretCounter = 0;
}

STATIC u8 CO_boManageCommandCalls(void)
{
    char string[CO_STRING_SIZE];
    char *params[CO_MAX_PARAMS];
    s32 i;
    s32 end;
    s32 length;
    s32 start;
    s32 count;
    s32 first;
    char *param;

    strcpy(string, CO_spCurrentConsoleMgr->promptLine);
    length = CO_spCurrentConsoleMgr->promptLength;
    start = OL_iFindFirstNonBlankCharInString(string, length);
    if (start == -1) {
        CO_vSendStringToConsole("Bad command string", CO_LINE_ERROR);
        CO_vSetErrorDisplay();
        return 0;
    }
    first = start;
    end = OL_iFindLastNonBlankCharInString(&string[first], length - start);
    string[end + 1] = 0;
    for (i = 0; i < CO_spCurrentConsoleMgr->numCommands; i++) {
        if (!strcasecmp(&string[first], CO_spCurrentConsoleMgr->commands[i].name)) {
            count = 0;
            while (1) {
                start = OL_iFindFirstNonBlankCharInString(string + end + 1, length - (end + 1));
                if (start == -1) {
                    return CO_spCurrentConsoleMgr->commands[i].call(count, params,
                                                                    CO_spCurrentConsoleMgr->commands[i].data);
                }
                start += end + 1;
                param = &string[start];
                end = start + OL_iFindLastNonBlankCharInString(param, length - start);
                if (count == CO_MAX_PARAMS) {
                    CO_vSendStringToConsole("Parameter list is full", CO_LINE_ERROR);
                    CO_vSetErrorDisplay();
                    return 0;
                }
                string[end + 1] = 0;
                params[count] = param;
                count++;
            }
        }
    }
    CO_vSendStringToConsole("Command not found", CO_LINE_ERROR);
    CO_vSetErrorDisplay();
    return 0;
}

STATIC void OL_vSetPromptLineAccordinglyToHistory(void)
{
    s32 line = (CO_HISTORY_LINES - CO_spCurrentConsoleMgr->currentLine) % CO_HISTORY_LINES;
    char *text = CO_spCurrentConsoleMgr->history[line].text;

    strcpy(CO_spCurrentConsoleMgr->promptLine, text);
    CO_spCurrentConsoleMgr->promptLength = strlen(text);
}

STATIC void OL_vMoveUpCurrentLineInHistory(void)
{
    if (CO_spCurrentConsoleMgr->numHistoryLines) {
        CO_spCurrentConsoleMgr->currentLine++;
        if (CO_spCurrentConsoleMgr->currentLine == CO_spCurrentConsoleMgr->numHistoryLines + 1) {
            CO_spCurrentConsoleMgr->currentLine = 1;
        }
        OL_vSetPromptLineAccordinglyToHistory();
    }
}

STATIC void OL_vMoveDownCurrentLineInHistory(void)
{
    if (CO_spCurrentConsoleMgr->numHistoryLines) {
        CO_spCurrentConsoleMgr->currentLine--;
        if (CO_spCurrentConsoleMgr->currentLine <= 0) {
            CO_spCurrentConsoleMgr->currentLine = CO_spCurrentConsoleMgr->numHistoryLines;
        }
        OL_vSetPromptLineAccordinglyToHistory();
    }
}

STATIC void CO_vResetCurrentLineInHistory(void)
{
    CO_spCurrentConsoleMgr->currentLine = 0;
}

STATIC u8 CO_boIsErrorDisplayOn(void)
{
    return CO_spCurrentConsoleMgr->errorDisplay ? 1 : 0;
}

STATIC void CO_vManageErrorDisplay(void)
{
    if (CO_spCurrentConsoleMgr->errorDisplay) {
        CO_spCurrentConsoleMgr->errorDisplay--;
    }
}

STATIC void CO_vAddHistoryScrollBarToHistory(f32 x, f32 top, f32 bottom)
{
    Vec4 color;
    PR_Corners ends;
    f32 offset;
    f32 size;
    f32 y0;
    f32 y1;

    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 1.0f;
    PR_SetColor(&color);
    PR_SetCorners(&ends, x - 0.01f, top, x - 0.01f, bottom);
    PR_vAddPrimsToDisplayList(1, ends.v, NULL, NULL, 2);
    color.x = 0.0f;
    color.y = 2.0f;
    color.z = 0.0f;
    color.w = 1.0f;
    PR_SetColor(&color);
    if (CO_spCurrentConsoleMgr->numHistoryLines <= CO_spCurrentConsoleMgr->numLines - 1) {
        offset = 0.0f;
        size = bottom - top;
    } else {
        size = (f32)(CO_spCurrentConsoleMgr->numLines - 1) / CO_spCurrentConsoleMgr->numHistoryLines *
               (bottom - top);
        offset = CO_spCurrentConsoleMgr->currentLine *
                 ((bottom - top) / CO_spCurrentConsoleMgr->numHistoryLines);
    }
    y1 = bottom - (offset + size);
    y0 = bottom - offset;
    if (y1 < top) {
        y1 = top;
    }
    PR_SetCorners(&ends, x - 0.01f, y0, x - 0.01f, y1);
    PR_vAddPrimsToDisplayList(1, ends.v, NULL, NULL, 2);
}

STATIC void CO_vAddConsoleFrameToDisplayList(void)
{
    CO_vAddBackgroundToDisplayList(CO_LEFT, CO_spCurrentConsoleMgr->top, CO_RIGHT,
                                   CO_spCurrentConsoleMgr->bottom);
    CO_vAddFrameToDisplayList(CO_LEFT, CO_spCurrentConsoleMgr->top, CO_RIGHT, CO_spCurrentConsoleMgr->bottom,
                              CO_boIsErrorDisplayOn());
    CO_vAddHistoryScrollBarToHistory(CO_LEFT, CO_spCurrentConsoleMgr->top, CO_spCurrentConsoleMgr->bottom);
}

STATIC void CO_vSendStringIntoHistory(const char *string, CO_LineType type)
{
    s32 i;

    for (i = 0; i < CO_HISTORY_LINES - 1; i++) {
        strcpy(CO_spCurrentConsoleMgr->history[i].text, CO_spCurrentConsoleMgr->history[i + 1].text);
        CO_spCurrentConsoleMgr->history[i].type = CO_spCurrentConsoleMgr->history[i + 1].type;
    }
    i = strlen(string);
    strncpy(CO_spCurrentConsoleMgr->history[CO_HISTORY_LINES - 1].text, string, i);
    CO_spCurrentConsoleMgr->history[CO_HISTORY_LINES - 1].text[i] = 0;
    CO_spCurrentConsoleMgr->history[CO_HISTORY_LINES - 1].type = type;
    if (CO_spCurrentConsoleMgr->numHistoryLines != CO_HISTORY_LINES) {
        CO_spCurrentConsoleMgr->numHistoryLines++;
    }
}

STATIC void CO_vSendPromptLineIntoHistory(void)
{
    s32 start = OL_iFindFirstNonBlankCharInString(CO_spCurrentConsoleMgr->promptLine,
                                                  CO_spCurrentConsoleMgr->promptLength);

    if (start == -1) {
        CO_vSendStringToConsole("Bad command string", CO_LINE_ERROR);
        CO_vSetErrorDisplay();
    }
    CO_vSendStringIntoHistory(&CO_spCurrentConsoleMgr->promptLine[start], CO_LINE_COMMAND);
}

STATIC void CO_vManagePromptLineChar(char c)
{
    if (c == KEY_ESCAPE) {
        if (CO_boIsConsoleHidden()) {
            CO_vResetConsoleDisplayCounter();
        } else if (!CO_spCurrentConsoleMgr->promptLength) {
            CO_vForceConsoleToHide();
        } else {
            CO_vResetCurrentLineInHistory();
            CO_vClearPromptLine();
        }
        return;
    }
    CO_vResetConsoleDisplayCounter();
    if (c == KEY_BACKSPACE) {
        if (!CO_spCurrentConsoleMgr->promptLength) {
            CO_vSetErrorDisplay();
            return;
        }
        CO_spCurrentConsoleMgr->promptLength--;
        CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength] = 0;
        return;
    }
    if (c == KEY_UP) {
        OL_vMoveUpCurrentLineInHistory();
        return;
    }
    if (c == KEY_DOWN) {
        OL_vMoveDownCurrentLineInHistory();
        return;
    }
    if (c == '\t') {
        CO_vManageAutoCompletion();
        return;
    }
    if (c == '\n' || c == '\r') {
        if (CO_spCurrentConsoleMgr->promptLength) {
            CO_vSendPromptLineIntoHistory();
            CO_vResetCurrentLineInHistory();
            CO_boManageCommandCalls();
            CO_vClearPromptLine();
        }
        return;
    }
    if (CO_spCurrentConsoleMgr->promptLength == 0x7E) {
        CO_vSetErrorDisplay();
        return;
    }
    CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength] = c;
    CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength + 1] = 0;
    CO_spCurrentConsoleMgr->promptLength++;
    if (0.0165f + (0.02f + FO_fGetStringSize(&CO_spCurrentConsoleMgr->prompt)) > 0.9f) {
        CO_spCurrentConsoleMgr->promptLength--;
        CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength] = 0;
        CO_vSetErrorDisplay();
    }
}

STATIC void CO_vManagePromptLineString(const char *string)
{
    u32 i;
    u32 length = strlen(string);

    for (i = 0; i < length; i++) {
        CO_vManagePromptLineChar(string[i]);
    }
}

STATIC void CO_vManageAutoCompletion(void)
{
    s32 i;
    s32 start;

    start = OL_iFindFirstNonBlankCharInString(CO_spCurrentConsoleMgr->promptLine,
                                              CO_spCurrentConsoleMgr->promptLength);
    if (start == -1) {
        CO_vSetErrorDisplay();
        return;
    }
    for (i = 0; i < CO_spCurrentConsoleMgr->numCommands; i++) {
        if (!strncasecmp(&CO_spCurrentConsoleMgr->promptLine[start], CO_spCurrentConsoleMgr->commands[i].name,
                         CO_spCurrentConsoleMgr->promptLength - (u32)start)) {
            CO_vClearPromptLine();
            CO_vManagePromptLineString(CO_spCurrentConsoleMgr->commands[i].name);
        }
    }
    CO_vSetErrorDisplay();
}

STATIC void CO_vManageCarret(void)
{
    CO_spCurrentConsoleMgr->carretCounter++;
    if (CO_spCurrentConsoleMgr->carretCounter > 30) {
        CO_spCurrentConsoleMgr->carretCounter = 0;
    }
}

STATIC void CO_vAddConsoleStringsToDisplayList(void)
{
    FO_AddMode mode;
    s32 i;
    s32 line;
    f32 y;
    CO_HistoryLine *entry;

    y = CO_spCurrentConsoleMgr->bottom - 0.01f - CO_LINE_HEIGHT;
    if (CO_spCurrentConsoleMgr->carretCounter < 15) {
        CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength] = '_';
        CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength + 1] = 0;
    }
    FO_vSetCurrentFont(-1);
    FO_vEnableDisplayZone(0);
    FO_sgspCurrentFontMgr->current.colorIndex = 11;
    FO_vSetCurrentTextMode(0);
    mode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(FO_ADD_DRAW);
    {
        char *prompt = &CO_spCurrentConsoleMgr->prompt;

        FO_vAddStringToDisplayList(prompt, CO_LEFT + 0.01f, y);
    }
    CO_spCurrentConsoleMgr->promptLine[CO_spCurrentConsoleMgr->promptLength] = 0;
    for (i = 0; i < CO_spCurrentConsoleMgr->numLines - 1; i++) {
        line = CO_HISTORY_LINES - 1 - CO_spCurrentConsoleMgr->currentLine - i;
        if (line < 0) {
            break;
        }
        y -= CO_LINE_HEIGHT + CO_LINE_SPACING;
        entry = &CO_spCurrentConsoleMgr->history[line];
        switch (entry->type) {
        case CO_LINE_COMMAND:
            FO_sgspCurrentFontMgr->current.colorIndex = 10;
            break;
        case CO_LINE_MESSAGE:
            FO_sgspCurrentFontMgr->current.colorIndex = 4;
            break;
        case CO_LINE_ERROR:
            FO_sgspCurrentFontMgr->current.colorIndex = 1;
            break;
        }
        FO_vAddStringToDisplayList(entry->text, CO_LEFT + 0.01f, y);
    }
    FO_vSetCurrentAddMode(mode);
}

STATIC u8 CO_boManageButton(CO_Device device, s32 button)
{
    s32 i;

    for (i = 0; i < CO_spCurrentConsoleMgr->numButtons; i++) {
        if (CO_spCurrentConsoleMgr->buttons[i].device == device &&
            CO_spCurrentConsoleMgr->buttons[i].button == button) {
            CO_vManagePromptLineString(CO_spCurrentConsoleMgr->buttons[i].string);
            return 1;
        }
    }
    return 0;
}

STATIC void CO_vManagePaddle(void)
{
    s32 buttons;

    if (CO_spCurrentConsoleMgr->inputDevices & CO_USE_PAD) {
        buttons = Input_ReadControlPad(1);
        if (!buttons) {
            CO_spCurrentConsoleMgr->padDown = 0;
        } else if (!CO_spCurrentConsoleMgr->padDown) {
            CO_boManageButton(CO_DEVICE_PAD, buttons);
            CO_spCurrentConsoleMgr->padDown = 1;
        }
    }
}

STATIC void CO_vAddKeyToKeyboardBuffer(CO_Keyboard *keyboard, u8 key)
{
    CO_Shift shift;
    char c;

    if ((keyboard->write + 1) % CO_KEY_BUFFER == keyboard->read) {
        return;
    }
    shift = CO_SHIFT_OFF;
    if (keyboard->leds & 2) {
        shift = CO_SHIFT_ON;
    }
    if (keyboard->modifiers & 0x22) {
        shift = shift == CO_SHIFT_OFF ? CO_SHIFT_ON : CO_SHIFT_OFF;
    }
    c = CO_chpScanCodeToCharConverter[shift][key];
    if (c) {
        keyboard->buffer[keyboard->write] = c;
        keyboard->write++;
        keyboard->write %= CO_KEY_BUFFER;
    }
}

STATIC char CO_chReadKeyFromKeyboardBuffer(CO_Keyboard *keyboard)
{
    char c;

    if (keyboard->write == keyboard->read) {
        return 0;
    }
    c = keyboard->buffer[keyboard->read];
    keyboard->read++;
    keyboard->read %= CO_KEY_BUFFER;
    return c;
}

STATIC void CO_vClearKeysStatus(CO_Keyboard *keyboard)
{
    s32 i;

    for (i = 0; i < 256; i++) {
        keyboard->keyDown[i] = 0;
    }
}

STATIC void CO_vUpdateKeyboardBuffer(void)
{
    u32 i;
    CO_Keyboard *keyboard = &CO_spCurrentConsoleMgr->keyboard;
    s32 j;
    s32 k;

    if (!CO_spCurrentConsoleMgr->keyboard.enabled) {
        return;
    }
    if (sceUsbKeybdGetInfo(&keyboard->info)) {
        return;
    }
    sceUsbKeybdSync(0);
    for (i = 0; i < keyboard->info.maxConnect; i++) {
        if (keyboard->info.status[i]) {
            if (!sceUsbKeybdRead(i, &keyboard->data)) {
                sceUsbKeybdSync(0);
                if (keyboard->data.length) {
                    keyboard->leds = keyboard->data.leds;
                    keyboard->modifiers = keyboard->data.data[0];
                    for (j = 2; j < keyboard->data.length; j++) {
                        if (keyboard->data.data[j] != 1) {
                            break;
                        }
                    }
                    if (j == keyboard->data.length) {
                        return;
                    }
                    for (k = 2; k < keyboard->data.length; k++) {
                        if (keyboard->data.data[k] && !keyboard->keyDown[keyboard->data.data[k]]) {
                            CO_vAddKeyToKeyboardBuffer(keyboard, keyboard->data.data[k]);
                        }
                    }
                    CO_vClearKeysStatus(keyboard);
                    for (j = 2; j < keyboard->data.length; j++) {
                        if (keyboard->data.data[j]) {
                            keyboard->keyDown[keyboard->data.data[j]] = 1;
                        }
                    }
                }
            }
        }
    }
}

STATIC void CO_vManageKeyboardBuffer(void)
{
    char c;

    while (1) {
        c = CO_chReadKeyFromKeyboardBuffer(&CO_spCurrentConsoleMgr->keyboard);
        if (!c) {
            break;
        }
        if (!CO_boManageButton(CO_DEVICE_KEYBOARD, c)) {
            CO_vManagePromptLineChar(c);
        }
    }
}

STATIC void CO_vManageKeyboard(void)
{
    if (CO_spCurrentConsoleMgr->inputDevices & CO_USE_KEYBOARD) {
        CO_vUpdateKeyboardBuffer();
        CO_vManageKeyboardBuffer();
    }
}

STATIC void CO_vManageInput(void)
{
    CO_vManagePaddle();
    CO_vManageKeyboard();
}

STATIC void CO_vManageCommands(void)
{
    s32 i;

    for (i = 0; i < CO_spCurrentConsoleMgr->numCommands; i++) {
        if (CO_spCurrentConsoleMgr->commands[i].manage) {
            CO_spCurrentConsoleMgr->commands[i].manage(CO_spCurrentConsoleMgr->commands[i].data);
        }
    }
}

STATIC void CO_vClearKeyboardBuffer(CO_Keyboard *keyboard)
{
    keyboard->write = 0;
    keyboard->read = 0;
}

STATIC void CO_vInitKeyboard(void)
{
    CO_Keyboard *keyboard = &CO_spCurrentConsoleMgr->keyboard;

    CO_spCurrentConsoleMgr->keyboard.enabled = 1;
    sceSifInitRpc(0);
    if (keyboard->enabled) {
        if (sceUsbKeybdInit()) {
            keyboard->enabled = 0;
        } else {
            CO_vClearKeyboardBuffer(keyboard);
            CO_vClearKeysStatus(keyboard);
        }
    }
}

void CO_vInitModule(void)
{
    s32 i;

    CO_vInitKeyboard();
    CO_spCurrentConsoleMgr->prompt = '>';
    CO_vClearPromptLine();
    CO_spCurrentConsoleMgr->errorDisplay = 0;
    CO_vResetCurrentLineInHistory();
    CO_spCurrentConsoleMgr->numHistoryLines = 0;
    for (i = 0; i < CO_HISTORY_LINES; i++) {
        CO_spCurrentConsoleMgr->history[i].text[0] = 0;
    }
    CO_spCurrentConsoleMgr->numButtons = 0;
    CO_spCurrentConsoleMgr->numVariables = 0;
    CO_spCurrentConsoleMgr->padDown = 0;
    CO_vSetConsoleShowAlways(0);
    CO_vForceConsoleToHide();
    CO_vSetNumberOfLinesToDisplay(7);
    CO_vSelectInputDevices(CO_USE_KEYBOARD);
    CO_vRegisterGenericCommands(CO_spCurrentConsoleMgr->commandData);
    CO_vRegisterGenericButtons();
    CO_vRegisterSystemCommands();
    CO_vRegisterSystemButtons();
}

void CO_vCloseModule(void)
{
}

void CO_vManage(void)
{
    CO_vManageCarret();
    CO_vManageInput();
}

void CO_vAddAllToDisplayList(void)
{
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(DL_iGetNumberOfDisplayLists() - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    CO_vSetConsoleContext();
    if (CO_boManageConsoleDisplay()) {
        CO_vAddConsoleFrameToDisplayList();
        CO_vAddConsoleStringsToDisplayList();
    }
    CO_vManageCommands();
    CO_vManageErrorDisplay();
    CO_vRestoreConsoleContext();
}

void CO_vRegisterButton(CO_Device device, s32 button, const char *string)
{
    s32 i;
    CO_Button *entry;

    for (i = 0; i < CO_spCurrentConsoleMgr->numButtons; i++) {
        if (CO_spCurrentConsoleMgr->buttons[i].button == button) {
        }
    }
    entry = &CO_spCurrentConsoleMgr->buttons[CO_spCurrentConsoleMgr->numButtons];
    entry->device = device;
    entry->button = button;
    strcpy(entry->string, string);
    CO_spCurrentConsoleMgr->numButtons++;
}

void CO_vRegisterCommand(const char *name, CO_CommandCall call, CO_CommandManage manage, void *data)
{
    s32 i;
    CO_Command *command;

    for (i = 0; i < CO_spCurrentConsoleMgr->numCommands; i++) {
        strcasecmp(name, CO_spCurrentConsoleMgr->commands[i].name);
    }
    command = &CO_spCurrentConsoleMgr->commands[CO_spCurrentConsoleMgr->numCommands];
    command->manage = manage;
    command->call = call;
    command->data = data;
    strcpy(command->name, name);
    CO_spCurrentConsoleMgr->numCommands++;
}

void CO_vSendStringToConsole(const char *string, CO_LineType type)
{
    CO_vResetConsoleDisplayCounter();
    CO_vSendStringIntoHistory(string, type);
    CO_vResetCurrentLineInHistory();
}

void CO_vAddStringAndFrameToDisplayList(const char *string, f32 x, f32 y, s32 frame)
{
    f32 y1;
    f32 x1;
    f32 width;
    FO_AddMode mode;

    width = 0.02f + FO_fGetStringSize(string);
    CO_vSetConsoleContext();
    x1 = x + width;
    y1 = 0.02f + (CO_LINE_HEIGHT + y);
    CO_vAddBackgroundToDisplayList(x, y, x1, y1);
    if (frame) {
        CO_vAddFrameToDisplayList(x, y, x1, y1, 0);
    }
    FO_sgspCurrentFontMgr->current.colorIndex = 11;
    FO_vSetCurrentTextMode(0);
    mode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(FO_ADD_DRAW);
    FO_vAddStringToDisplayList(string, 0.01f + x, 0.01f + y);
    FO_vSetCurrentAddMode(mode);
    CO_vRestoreConsoleContext();
}

void CO_vSelectInputDevices(s32 devices)
{
    CO_spCurrentConsoleMgr->inputDevices = devices;
}
