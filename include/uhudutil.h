/*
 * This file declares the draw functions and the types of the HUD utilities in UHudUtils.c. The
 * types describe graphic elements, timers, and two types of animation: movers and puffs. A
 * mover is a picture or a text that follows a list of moves. A puff changes its size and color
 * at one position. The main HUD module uses these declarations.
 */

#ifndef UHUDUTIL_H
#define UHUDUTIL_H
#include "types.h"

#include "lldisst.h"
#include "lllist.h"
#include "llprims.h"
#include "lltexgrp.h"
#include "vu0.h"

typedef Vec4 HU_Color;

typedef struct {
    u8   type;
    u8   unk_01[3];
    union {
        struct {
            char string[0x40];
            s32  font;
        };
        struct {
            TX_Texture *texture;
            f32         halfW;
            f32         halfH;
        };
    };
} HU_GraphicElement;
ASSERT_SIZE(HU_GraphicElement, 0x48);

#define HU_ELEMENT_STRING 0
#define HU_ELEMENT_SPRITE 1

typedef struct {
    HU_GraphicElement element;
    u8       unk_48[8];
    HU_Color color0;
    HU_Color color1;
    f32      scale0;
    f32      scale1;
    f32      x;
    f32      y;
    f32      duration;
    u8      *mustRender;
    u8       unk_88[8];
} HU_PuffInit;
ASSERT_SIZE(HU_PuffInit, 0x90);

typedef struct {
    HU_Color color0;
    HU_Color color1;
    f32      scale0;
    f32      scale1;
    f32      duration;
    u8       unk_2C[4];
} HU_MovePuff;

typedef struct {
    HU_MovePuff startPuff;
    HU_MovePuff endPuff;
    HU_Color    color0;
    HU_Color    color1;
    f32         x0;
    f32         y0;
    f32         x1;
    f32         y1;
    f32         delay;
    f32         scale0;
    f32         scale1;
    f32         duration;
    s32         flags;
    u8          unk_A4[0xC];
} HU_MoveInit;
ASSERT_SIZE(HU_MoveInit, 0xB0);

#define HU_MOVE_REMOVE     1
#define HU_MOVE_START_PUFF 2
#define HU_MOVE_END_PUFF   4
#define HU_MOVE_BLINK      8

typedef struct {
    HU_GraphicElement element;
    u8 *mustRender;
    s32 flags;
} HU_MoverInit;
ASSERT_SIZE(HU_MoverInit, 0x50);

typedef struct HU_Node {
    struct HU_Node *next;
    struct HU_Node *prev;
} HU_Node;

typedef struct {
    HU_Node *pool;
    HU_Node *active;
    HU_Node *free;
    s32      size;
    s32      numActive;
    s32      numFree;
    f32      offsetX;
    f32      offsetY;
    f32      scale;
} HU_NodeMgr;
ASSERT_SIZE(HU_NodeMgr, 0x24);

typedef struct {
    HU_NodeMgr puffs;
    HU_NodeMgr movers;
    f32        time;
} HU_Utilities;
ASSERT_SIZE(HU_Utilities, 0x4C);

typedef struct HU_Timer HU_Timer;
typedef struct HU_Mover HU_Mover;

#pragma enumsalwaysint off
typedef enum {
    HU_TIMER_IDLE,
    HU_TIMER_APPEARING,
    HU_TIMER_RUNNING,
    HU_TIMER_TRANSITION,
    HU_TIMER_KILLED
} BYTE_ENUM HU_TimerState;
typedef enum {
    HU_TIMER_EMPTIES,
    HU_TIMER_FILLS
} BYTE_ENUM HU_TimerMode;
typedef enum {
    HU_STRING_0, HU_STRING_WRAP_COUNTER, HU_STRING_TIME, HU_STRING_LAPS, HU_STRING_POSITION, HU_STRING_OPPONENTS, HU_STRING_OPPONENT_TIME, HU_STRING_TEAM_MATE_POSITION, HU_STRING_STUNTS
} BYTE_ENUM HU_StringMode;
typedef enum {
    HU_COLOR_WHITE, HU_COLOR_GREEN, HU_COLOR_GREEN_PULSE, HU_COLOR_RED, HU_COLOR_RED_PULSE, HU_COLOR_USER
} BYTE_ENUM HU_StringColor;
#pragma enumsalwaysint reset

void      HU_vInitViewportUtilities(HU_Utilities *utils);
#ifdef VERSION_RELEASE
void      HU_vShutViewportUtilities(HU_Utilities *utils);
#endif
void      HU_vSetViewportUtilitiesScalingAndOffset(HU_Utilities *utils, f32 x, f32 y, f32 scale);
void      HU_vManageViewportUtilities(HU_Utilities *utils, f32 dt);
void      HU_vBuildGraphicElementString(HU_GraphicElement *element, const char *string, s32 font);
void      HU_vBuildGraphicElementSprite(HU_GraphicElement *element, s32 x, s32 y);
void      HU_vAddPuff(HU_NodeMgr *mgr, HU_PuffInit *init);
HU_Mover *HU_spAddMover(HU_NodeMgr *mgr, HU_MoverInit *init);
void      HU_vAddMoverMove(HU_Mover *mover, HU_MoveInit *init);
void      HU_vStartTimer(HU_Timer *timer, HU_TimerMode mode, f32 period, f32 count, f32 start);
HU_TimerState HU_eGetTimerState(HU_Timer *timer);
HU_Timer *HU_spGetMoverTimer(HU_Mover *mover);
void      HU_vSetTimerColors(HU_Timer *timer, HU_Color *a, HU_Color *b);
void      HU_vAddString(f32 x, f32 y, f32 scale, const char *string, HU_StringMode mode, HU_StringColor color);
void      HU_vBuild2DigitsString(char *out, s32 number, s32 leadingZero);
void      HU_vBuild1DigitsString(char *out, s32 digit);
void      HU_vRenderGraphicElement(HU_GraphicElement *element, f32 x, f32 y, f32 scale, HU_Color *color);
void      HU_vPrepareRendering(void);
void      HU_vAddEffectiveTimeToCounter(HU_Timer *timer, f32 count);
void      HU_vKillTimer(HU_Timer *timer);
void      HU_vResetTimer(HU_Timer *timer);
s32       HU_iGetNumberOfMovesInMover(HU_Mover *mover);
void      HU_vSetUserStringColor(HU_Color *color);

static inline void HU_SetTexture(s64 tex0, s64 miptbp1, s64 clamp)
{
    DS_Context *context = &DS_gspCurrentDisplayState->contexts[1];

    context->tex0 = tex0;
    context->clamp = clamp;
    context->miptbp1 = miptbp1;
    context->textureRegs = 1;
    context->changed |= DS_CTX_TEXTURE;
}

static inline void HU_SetRect(Vec4 *v, f32 x0, f32 y0, f32 x1, f32 y1)
{
    if (v != NULL) {
        v[0].x = x0;
        v[0].y = y0;
        v[0].z = 1.0f;
        v[0].w = 1.0f;
        v[1].x = x1;
        v[1].y = y1;
        v[1].z = 1.0f;
        v[1].w = 1.0f;
    }
}

static inline void HU_SetTexCoords(Vec4 *t)
{
    if (t != NULL) {
        t[0].x = 0.0f;
        t[0].y = 0.0f;
        t[0].z = 0.0f;
        t[0].w = 1.0f;
        t[1].x = 1.0f;
        t[1].y = 1.0f;
        t[1].z = 0.0f;
        t[1].w = 1.0f;
    }
}

#define HU_CLAMP(x, min, max) ((x) < (min) ? (min) : (x) > (max) ? (max) : (x))

static inline f32 HU_Fraction(f32 x)
{
    register f32 fraction;

#ifdef __MWERKS__
    asm volatile {
        cvt.w.s fraction, x
        cvt.s.w fraction, fraction
        sub.s fraction, x, fraction
    }
#else
    fraction = x - (s32)x;
#endif
    return fraction;
}

#endif
