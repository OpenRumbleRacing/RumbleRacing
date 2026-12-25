/*
 * This file contains the animated parts of the head-up display (HUD). A timer is a ring of
 * twelve dots that shows how much time is left. A mover is a string or a picture that moves
 * through a list of positions, sizes and colors. A puff is a string or a picture that
 * changes its size and color, and then disappears. The file updates and draws these parts
 * for each viewport. The main HUD file uses them to show data to the player.
 */

#include "types.h"

#include "dsregs.h"
#include "lldisst.h"
#include "lllist.h"
#include "llprims.h"
#include "lltexgrp.h"
#include "ufont.h"
#include "uhudutil.h"
#include "umath.h"
#include "umisc.h"
#include "uviewprt.h"
#include "vu0.h"
#include "ucamera.h"
#include "clib.h"
#include "ucirc.h"

#define HU_NUM_DOTS 12

typedef struct {
    Vec4        positions[HU_NUM_DOTS];
    Vec4        vertices[2 * HU_NUM_DOTS];
    Vec4        texCoords[2 * HU_NUM_DOTS];
    HU_Color    colors[2 * HU_NUM_DOTS];
    HU_PuffInit puff;
    HU_Color    colorA;
    HU_Color    colorB;
    f32         radius;
    f32         x;
    f32         y;
    f32         halfW;
    f32         halfH;
    TX_Texture *texture;
    u8         *mustRender;
    u8          unk_60C[4];
} HU_TimerDots;
ASSERT_SIZE(HU_TimerDots, 0x610);

struct HU_Timer {
    HU_TimerDots  dots;
    HU_TimerState state;
    HU_TimerMode  mode;
    u8            unk_612[2];
    f32           period;
    f32           fraction;
    f32           start;
    f32           time;
    s32           numDots;
    s32           wrapCounter;
    f32           radius;
    f32           x;
    f32           y;
    u8           *mustRender;
    f32           scale;
};

typedef struct {
    HU_MoveInit init;
    HU_Color    colorSpeed;
    f32         xSpeed;
    f32         ySpeed;
    f32         scaleSpeed;
    f32         time;
    s32         done;
    u8          unk_D4[0xC];
} HU_Move;
ASSERT_SIZE(HU_Move, 0xE0);

#define HU_MAX_MOVES 20

typedef struct {
    HU_Move moves[HU_MAX_MOVES];
    s32 first;
    s32 last;
    s32 count;
    s32 unk_118C;
} HU_MoverMoves;

struct HU_Mover {
    HU_Node       node;
    HU_MoverInit  init;
    u8            unk_58[8];
    HU_MoverMoves moves;
    HU_Timer      timer;
    f32           x;
    f32           y;
    u8            unk_1838[8];
};
ASSERT_SIZE(HU_Mover, 0x1840);

typedef struct {
    HU_Node     node;
    u8          unk_08[8];
    HU_PuffInit init;
    HU_Color    colorSpeed;
    f32         scaleSpeed;
    f32         time;
    u8          unk_B8[8];
} HU_Puff;
ASSERT_SIZE(HU_Puff, 0xC0);

#define HU_POOL_SIZE 40
#ifdef VERSION_RELEASE
#define HU_PUFF_POOL_SIZE 50
#else
#define HU_PUFF_POOL_SIZE HU_POOL_SIZE
#endif

#pragma enumsalwaysint off
typedef enum { HU_MOVE_OVER_REMOVE, HU_MOVE_OVER, HU_MOVE_RUNNING } BYTE_ENUM HU_MoveState;
#pragma enumsalwaysint reset

extern HU_Color HU_xpFontColors_s[6];

STATIC void HU_vComputeTimerDotsRGBAs(HU_Timer *timer);
STATIC void HU_vInitTimer(HU_Timer *timer, f32 scale);
STATIC void HU_vInitPuffMgr(HU_NodeMgr *mgr);
STATIC void HU_vInitMoverMgr(HU_NodeMgr *mgr);

void *Mem_cpy(void *dst, const void *src, s32 size);
void  FO_vAddStringToDisplayList(f32 x, f32 y, const char *string);
void  FO_vSetCurrentViewportFromCamera(Camera *camera);

#define HU_LIST_REMOVE(list, node_)             \
    if ((node_) == (node_)->next) {             \
        list = NULL;                            \
    } else {                                    \
        if ((node_) == list) {                  \
            list = (node_)->next;               \
        }                                       \
        (node_)->prev->next = (node_)->next;    \
        (node_)->next->prev = (node_)->prev;    \
        (node_)->prev = (node_);                \
        (node_)->next = (node_);                \
    }

#define HU_LIST_ADD(list, node_)                \
    if (list) {                                 \
        (node_)->next = list;                   \
        (node_)->prev = list->prev;             \
        if (list->prev) {                       \
            list->prev->next = (node_);         \
        }                                       \
        list->prev = (node_);                   \
    }                                           \
    list = (node_);

#ifdef __MWERKS__
static inline void HU_Lerp(void *d, const void *b, const void *a, f32 t)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, t
        vsub.xyzw vf10, vf10, vf9
        qmtc2 $8, vf11
        vaddax.xyzw ACC, vf9, vf0x
        vmaddx.xyzw vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}
#else
static inline void HU_Lerp(void *d, const void *b, const void *a, f32 t)
{
    Vec4 step;

    Vec_Sub(&step, a, b);
    Vec_AddScaled(d, &step, a, t);
}
#endif

static inline HU_Move *HU_GetCurrentMove(HU_MoverMoves *moves)
{
    return &moves->moves[moves->last];
}

#define HU_SET_FONT_COLOR(r, g, b, a)                                   \
    {                                                                   \
        FO_Packet *packet_;                                             \
        u8 *rgba_;                                                      \
        FO_sgspCurrentFontMgr->current.colorIndex = FO_COLOR_CUSTOM;    \
        packet_ = &FO_sgspCurrentFontMgr->current;                      \
        rgba_ = (u8 *)&packet_->color;                                  \
        rgba_[0] = 255.0f * (r);                                        \
        rgba_[1] = 255.0f * (g);                                        \
        rgba_[2] = 255.0f * (b);                                        \
        rgba_[3] = 255.0f * (a);                                        \
    }

static inline void HU_SetFontColor(const HU_Color *color)
{
    FO_Packet *packet = &FO_sgspCurrentFontMgr->current;
    u8 *out;

    packet->colorIndex = FO_COLOR_CUSTOM;
    packet = &FO_sgspCurrentFontMgr->current;
    out = (u8 *)&packet->color;
    out[0] = 255.0f * color->x;
    out[1] = 255.0f * color->y;
    out[2] = 255.0f * color->z;
    out[3] = 255.0f * color->w;
}

static inline void HU_AddStringWithShadow(const char *string, u8 color, f32 x, f32 y, f32 scale)
{
    f32 r = 0.0f;
    f32 g = 0.0f;
    f32 b = 0.0f;
    f32 a = 0.3f;

    HU_SET_FONT_COLOR(r, g, b, a);
    FO_vAddStringToDisplayList(x + 0.005f * scale, y + 0.005f * scale, string);
    HU_SET_FONT_COLOR(HU_xpFontColors_s[color].x, HU_xpFontColors_s[color].y, HU_xpFontColors_s[color].z,
                      HU_xpFontColors_s[color].w);
    FO_vAddStringToDisplayList(x, y, string);
}

#ifdef VERSION_RELEASE
static inline s32 HU_IsBlinkOn(f32 time)
{
    if (HU_Fraction(2.0f * time) < 0.5f) {
        return 1;
    }
    return 0;
}
#endif

STATIC s32 HU_iGetNumberOfMovesInMoverMoves(HU_MoverMoves *moves)
{
    return moves->count;
}

STATIC void HU_vManageColorPulsing(HU_Utilities *utils)
{
    f32 t;

    t = HU_Fraction(utils->time / 0.5f);
    if (t < 0.5f) {
        HU_xpFontColors_s[HU_COLOR_GREEN_PULSE].x = HU_xpFontColors_s[HU_COLOR_GREEN_PULSE].z = 0.4f + 0.6f * t;
    } else {
        HU_xpFontColors_s[HU_COLOR_GREEN_PULSE].x = HU_xpFontColors_s[HU_COLOR_GREEN_PULSE].z = 0.4f + 0.6f * (1.0f - t);
    }
    HU_xpFontColors_s[HU_COLOR_GREEN_PULSE].y = 1.0f;

    t = HU_Fraction(utils->time / 0.4f);
    if (t < 0.5f) {
        HU_xpFontColors_s[HU_COLOR_RED_PULSE].y = HU_xpFontColors_s[HU_COLOR_RED_PULSE].z = 0.4f + 0.6f * t;
    } else {
        HU_xpFontColors_s[HU_COLOR_RED_PULSE].y = HU_xpFontColors_s[HU_COLOR_RED_PULSE].z = 0.4f + 0.6f * (1.0f - t);
    }
    HU_xpFontColors_s[HU_COLOR_RED_PULSE].x = 1.0f;
}

STATIC void HU_vAddToWrapCounter(HU_Timer *timer, s32 n)
{
    timer->wrapCounter += n;
}

STATIC void HU_vStartTimerTransition(HU_Timer *timer, f32 fraction, s32 wrap)
{
    timer->fraction = fraction;
    timer->start = 0.0f;
    timer->state = HU_TIMER_TRANSITION;
    timer->time = 0.0f;
    timer->wrapCounter = wrap;
}

STATIC void HU_vRenderWrapCounter(HU_Timer *timer)
{
    char string[4];
    s32 count;
    f32 x;
    f32 y;

    count = timer->wrapCounter;
    if (count > 1) {
        x = timer->x + 1.4f * timer->radius * timer->scale;
        y = timer->y + -0.8f * timer->radius * timer->scale;
        count = HU_CLAMP(count, 0, 99);
        HU_vBuild2DigitsString(string, count, 0);
        string[2] = '\0';
        HU_vAddString(x, y, 0.65f * timer->scale, string, HU_STRING_WRAP_COUNTER, HU_COLOR_WHITE);
    }
}

STATIC void HU_vRenderTimerDotsCarret(HU_Timer *timer, HU_TimerDots *dots, f32 fraction)
{
    Vec4 vertices[2];
    Vec4 texCoords[2];
    HU_Color start;
    HU_Color end;
    HU_Color color;
    TX_TextureGroup *group;
    TX_Texture *texture;
    f32 *table;
    f32 h;
    f32 x0;
    f32 dx;
    f32 y0;
    f32 radius;
    f32 x;
    f32 y;
    f32 w;
    f32 cos;
    f32 x1;
    f32 dy;
    s32 angle;
    f32 y1;
    f32 sin;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    texture = dots->texture;
    group = TG_spGetTextureGroup(0);
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    HU_SetTexture(tex0, miptbp1, clamp);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    DS_vAddChangingStates();
    DS_FlushStates();

    table = MA_fpSinTable_g;
    angle = FloatToInt(ANGLE_UNITS * (6.2831855f * fraction));
    sin = table[angle & 0x3FFF];
    cos = table[(angle + 0x1000) & 0x3FFF];
    radius = dots->radius;
    dx = timer->scale * (sin * radius);
    x = dots->x + dx;
    dy = 1.1f * (timer->scale * (cos * radius));
    y = dots->y - dy;
    h = dots->halfH * timer->scale;
    w = dots->halfW * timer->scale;
    y1 = y + h;
    x1 = x + w;
    y0 = y - h;
    x0 = x - w;
    HU_SetRect(vertices, x0, y0, x1, y1);
    HU_SetTexCoords(texCoords);
    start.x = 0.5f;
    start.y = 0.5f;
    start.z = 0.1f;
    start.w = 0.5f;
    end.x = 0.5f;
    end.y = 0.5f;
    end.z = 0.1f;
    end.w = 0.5f;
    HU_Lerp(&color, &end, &start, fraction);
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(PRIM_SPRITES, vertices, NULL, texCoords, 2);
}

STATIC void HU_vAddTimerDotPuff(HU_Timer *timer, HU_NodeMgr *puffs, s32 dot)
{
    HU_PuffInit *puff = &timer->dots.puff;

    puff->x = timer->dots.x + timer->dots.positions[dot].x - puffs->offsetX;
    puff->y = timer->dots.y + timer->dots.positions[dot].y - puffs->offsetY;
    CopyQuad(&puff->color0, &timer->dots.colors[dot * 2]);
    puff->color0.w = 0.2f;
    CopyQuad(&puff->color1, &puff->color0);
    puff->color1.w = 0.0f;
    puff->mustRender = timer->dots.mustRender;
    HU_vAddPuff(puffs, puff);
}

STATIC void HU_vComputeTimerDotsRGBAs(HU_Timer *timer)
{
    HU_Color step;
    HU_Color color;
    HU_Color *out;
    s32 i;

    Vec_Sub(&step, &timer->dots.colorA, &timer->dots.colorB);
    Vec_Scale(&step, &step, 0.083333336f);
    out = timer->dots.colors;
    Vec_Add(&color, &step, &timer->dots.colorA);
    for (i = 0; i < HU_NUM_DOTS; i++) {
        CopyQuad(out, &color);
        out++;
        CopyQuad(out, &color);
        out++;
        Vec_Add(&color, &step, &color);
    }
}

STATIC void HU_vSetTimerDotsColors(HU_Timer *timer, HU_Color *a, HU_Color *b)
{
    CopyQuad(&timer->dots.colorA, a);
    CopyQuad(&timer->dots.colorB, b);
    HU_vComputeTimerDotsRGBAs(timer);
}

STATIC void HU_vSetTimerDotsTextureAndRadius(HU_TimerDots *dots, s32 x, s32 y, f32 radius)
{
    TextureID id;
    TX_TextureGroup *group;
    s32 textureID;

    dots->radius = radius;
    id.pos.x = x >> 4;
    id.pos.y = y >> 4;
    textureID = id.id;
    group = TG_spGetTextureGroup(0);
    dots->texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
    dots->halfW = 1.25f * (0.7f * (0.5f * (0.001953125f * (s32)dots->texture->width)));
    dots->halfH = 1.25f * (0.75f * (0.5f * (0.002232143f * (s32)dots->texture->height)));
    HU_vBuildGraphicElementSprite(&dots->puff.element, x, y);
}

STATIC void HU_vBuildTimerDotsPuffInit(HU_Timer *timer)
{
    timer->dots.puff.duration = 0.5f;
    timer->dots.puff.scale0 = 0.7f;
    timer->dots.puff.scale1 = 1.4f;
}

static inline f32 HU_PixelsToW(s32 pixels)
{
    return 0.001953125f * pixels;
}

static inline f32 HU_PixelsToH(s32 pixels)
{
    return 0.002232143f * pixels;
}

STATIC void HU_vBuildTimerDots(HU_Timer *timer)
{
    f32 w;
    f32 h;
    Vec4 *position;
    Vec4 *vertex;
    s32 a;
    Vec4 *texCoord;
    HU_Color *color;
    f32 y;
    f32 x;
    s32 i;
    f32 cos;
    f32 angle;
    f32 sin;
    f32 *table;

    w = 0.7f * (0.5f * HU_PixelsToW(timer->dots.texture->width));
    h = 0.75f * (0.5f * HU_PixelsToH(timer->dots.texture->height));
    w *= timer->scale;
    h *= timer->scale;
    position = timer->dots.positions;
    vertex = timer->dots.vertices;
    texCoord = timer->dots.texCoords;
    color = timer->dots.colors;
    angle = 0.0f;
    for (i = 0; i < HU_NUM_DOTS; i++) {
        table = MA_fpSinTable_g;
        a = FloatToInt(ANGLE_UNITS * angle);
        sin = table[a & 0x3FFF];
        cos = table[(a + 0x1000) & 0x3FFF];
        x = timer->scale * (sin * timer->dots.radius);
        y = 1.1f * (timer->scale * (-cos * timer->dots.radius));
        position->x = x;
        position->y = y;
        position->z = 1.0f;
        position->w = 1.0f;
        position++;
        HU_SetRect(vertex, x - w, y - h, x + w, y + h);
        HU_SetTexCoords(texCoord);
        vertex++;
        texCoord++;
        color->x = 0.5f;
        color->y = 0.5f;
        color->z = 0.5f;
        color->w = 0.5f;
        color++;
        angle += 0.5235988f;
        color->x = 0.5f;
        color->y = 0.5f;
        color->z = 0.5f;
        color->w = 0.5f;
        vertex++;
        texCoord++;
        color++;
    }
}

STATIC void HU_vInitTimer(HU_Timer *timer, f32 scale)
{
    timer->scale = scale;
    timer->radius = 0.037f;
    HU_vSetTimerDotsTextureAndRadius(&timer->dots, 0x550, 0x3D0, 0.037f);
    HU_vBuildTimerDots(timer);
    HU_vBuildTimerDotsPuffInit(timer);
    timer->state = HU_TIMER_IDLE;
}

STATIC void HU_vRenderTimerDots(HU_Timer *timer, s32 numDots)
{
    Vec4 vertices[2 * HU_NUM_DOTS];
    Vec4 shadow[2 * HU_NUM_DOTS];
    HU_Color color;
    Vec4 *out;
    Vec4 *outShadow;
    Vec4 *in;
    TX_TextureGroup *group;
    TX_Texture *texture;
    f32 x;
    f32 y;
    s32 i;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    x = timer->dots.x;
    y = timer->dots.y;
    i = numDots * 2;
    in = timer->dots.vertices;
    out = vertices;
    outShadow = shadow;
    for (; i > 0; i--) {
        out->x = in->x + x;
        out->y = in->y + y;
        out->z = 1.0f;
        out->w = 1.0f;
        outShadow->x = 0.003f + out->x;
        outShadow->y = 0.003f + out->y;
        outShadow->z = 1.0f;
        outShadow->w = 1.0f;
        in++;
        out++;
        outShadow++;
    }
    texture = timer->dots.texture;
    group = TG_spGetTextureGroup(0);
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    HU_SetTexture(tex0, miptbp1, clamp);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    DS_vAddChangingStates();
    DS_FlushStates();
    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 0.3f;
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(PRIM_SPRITES, vertices, timer->dots.colors, timer->dots.texCoords, numDots * 2);
}

STATIC u8 HU_boManageTimer(HU_Timer *timer, HU_NodeMgr *puffs, f32 dt)
{
    u8 result = 1;
    s32 numDots;
    s32 i;
    f32 fraction;
    f32 t;
    f32 end;
    f32 time;

    switch (timer->mode) {
    case HU_TIMER_EMPTIES:
        switch (timer->state) {
        case HU_TIMER_KILLED:
            for (i = timer->numDots - 1; i >= 0; i--) {
                HU_vAddTimerDotPuff(timer, puffs, i);
            }
            timer->state = HU_TIMER_IDLE;
            break;
        case HU_TIMER_IDLE:
            break;
        case HU_TIMER_APPEARING:
            timer->time += dt;
            t = timer->time - timer->start;
            end = 0.2f * timer->fraction;
            fraction = t / 0.2f;
            numDots = FloatToInt(0.5f + 12.0f * fraction);
            numDots = HU_CLAMP(numDots, 0, HU_NUM_DOTS);
            timer->numDots = numDots;
            if (t > end) {
                timer->state = HU_TIMER_RUNNING;
            }
            if (timer->mustRender && *timer->mustRender) {
                HU_vRenderTimerDots(timer, numDots);
                HU_vRenderWrapCounter(timer);
            }
            break;
        case HU_TIMER_TRANSITION:
            t = timer->time - timer->start;
            t += timer->period * (1.0f - timer->fraction);
            fraction = t / timer->period;
            numDots = FloatToInt(12.0f - 12.0f * fraction) + 1;
            for (i = HU_NUM_DOTS - 1; i >= 0; i--) {
                HU_vAddTimerDotPuff(timer, puffs, i);
            }
            timer->numDots = numDots;
            if (timer->mustRender && *timer->mustRender) {
                HU_vRenderTimerDots(timer, numDots);
                HU_vRenderWrapCounter(timer);
            }
            timer->state = HU_TIMER_RUNNING;
        case HU_TIMER_RUNNING:
            time = timer->time += dt;
            t = time + timer->period * (1.0f - timer->fraction);
            if (t > timer->period) {
                timer->wrapCounter--;
                if (timer->wrapCounter) {
                    timer->state = HU_TIMER_APPEARING;
                    timer->time = 0.0f;
                    timer->fraction = 1.0f;
                    timer->start = 0.0f;
                } else {
                    timer->state = HU_TIMER_IDLE;
                }
                t = timer->period;
            }
            fraction = t / timer->period;
            numDots = FloatToInt(12.0f - 12.0f * fraction) + 1;
            if (numDots != timer->numDots) {
                HU_vAddTimerDotPuff(timer, puffs, numDots);
            }
            timer->numDots = numDots;
#ifdef VERSION_RELEASE
            if (timer->mustRender && *timer->mustRender) {
                if (timer->period - t < 3.0f) {
                    result = HU_IsBlinkOn(t);
                }
                HU_vRenderTimerDots(timer, numDots);
                HU_vRenderWrapCounter(timer);
            }
#else
            if (timer->mustRender && *timer->mustRender && result) {
                HU_vRenderTimerDots(timer, numDots);
                HU_vRenderWrapCounter(timer);
            }
#endif
            break;
        }
        break;
    case HU_TIMER_FILLS:
        switch (timer->state) {
        case HU_TIMER_IDLE:
            if (timer->mustRender && *timer->mustRender) {
                HU_vRenderTimerDots(timer, HU_NUM_DOTS);
                HU_vRenderTimerDotsCarret(timer, &timer->dots, 1.0f);
            }
            break;
        case HU_TIMER_APPEARING:
            timer->numDots = 0;
            timer->state = HU_TIMER_RUNNING;
        case HU_TIMER_RUNNING:
            t = timer->time += dt;
            if (t > timer->period) {
                timer->state = HU_TIMER_IDLE;
                t = timer->period;
            }
            fraction = t / timer->period;
            numDots = FloatToInt(12.0f * fraction) + 1;
            if (numDots > HU_NUM_DOTS) {
                numDots = HU_NUM_DOTS;
            }
            timer->numDots = numDots;
            if (timer->mustRender && *timer->mustRender) {
                HU_vRenderTimerDots(timer, numDots);
                HU_vRenderTimerDotsCarret(timer, &timer->dots, fraction);
            }
            break;
        }
        break;
    }
    return result;
}

STATIC void HU_vSetTimerDotsPosition(HU_Timer *timer, f32 x, f32 y)
{
    timer->dots.x = x;
#ifdef VERSION_RELEASE
    timer->dots.y = 0.002f + y;
#else
    timer->dots.y = 0.001f + y;
#endif
}

STATIC void HU_vSetTimerPosition(HU_Timer *timer, f32 x, f32 y)
{
    timer->x = x;
    timer->y = y;
    HU_vSetTimerDotsPosition(timer, x, y);
}

STATIC u8 HU_boManagePuff(HU_NodeMgr *mgr, HU_Puff *puff, f32 dt)
{
    HU_Color color;
    HU_PuffInit *init;
    f32 scale;

    init = &puff->init;
    puff->time += dt;
    if (puff->time > puff->init.duration) {
        return 1;
    }
    scale = init->scale0 + puff->time * puff->scaleSpeed;
    scale *= mgr->scale;
    Vec_AddScaled(&color, &puff->colorSpeed, &init->color0, puff->time);
    if (init->mustRender && *init->mustRender) {
        HU_vRenderGraphicElement(&init->element, init->x + mgr->offsetX, init->y + mgr->offsetY, scale, &color);
    }
    return 0;
}

STATIC void HU_vManageAllPuffs(HU_NodeMgr *mgr, f32 dt)
{
    HU_Node *node;
    HU_Node *puff;
    s32 i;
    u8 over;

    i = mgr->numActive;
    node = mgr->active;
    for (; i > 0; i--) {
        over = HU_boManagePuff(mgr, (HU_Puff *)node, dt);
        puff = node;
        node = node->next;
        if (over) {
            HU_LIST_REMOVE(mgr->active, puff);
            mgr->numActive--;
            HU_LIST_ADD(mgr->free, puff);
            mgr->numFree++;
        }
    }
}

STATIC void HU_vInitPuffMgr(HU_NodeMgr *mgr)
{
    HU_Puff *puff;
    s32 i;

    mgr->size = HU_PUFF_POOL_SIZE;
    mgr->pool = Circular_MemAllocFunc(HU_PUFF_POOL_SIZE * sizeof(HU_Puff), 2, 16);
    mgr->active = NULL;
    mgr->free = NULL;
    puff = (HU_Puff *)mgr->pool;
    for (i = 0; i < HU_PUFF_POOL_SIZE; i++) {
        puff->node.next = &puff->node;
        puff->node.prev = &puff->node;
        HU_LIST_ADD(mgr->free, &puff->node);
        puff++;
    }
    mgr->numFree = HU_PUFF_POOL_SIZE;
    mgr->numActive = 0;
}

#ifdef VERSION_RELEASE
STATIC void HU_vShutPuffMgr(HU_NodeMgr *mgr)
{
    Circular_MemFreeFunc(mgr->pool);
    mgr->pool = NULL;
}
#endif

STATIC void HU_vSetPuffMgrScalingAndOffset(HU_NodeMgr *mgr, f32 x, f32 y, f32 scale)
{
    mgr->offsetX = x;
    mgr->offsetY = y;
    mgr->scale = scale;
}

STATIC void HU_vFreeLastMoverMoveFromRingBuffer(HU_MoverMoves *moves)
{
    moves->last = moves->last == HU_MAX_MOVES - 1 ? 0 : moves->last + 1;
    moves->count--;
}

STATIC HU_Move *HU_spGetMoverMoveFromRingBuffer(HU_MoverMoves *moves)
{
    HU_Move *move = &moves->moves[moves->first];

    moves->first = moves->first == HU_MAX_MOVES - 1 ? 0 : moves->first + 1;
    moves->count++;
    return move;
}

STATIC void HU_vInitMoverMoves(HU_MoverMoves *moves)
{
    moves->last = 0;
    moves->first = 0;
    moves->count = 0;
}

STATIC HU_MoveState HU_eManageMoverMove(HU_NodeMgr *mgr, HU_Mover *mover, HU_Move *move, HU_NodeMgr *puffs, u8 render,
                              f32 *outX, f32 *outY, f32 dt)
{
    HU_PuffInit puff;
    HU_Color color;
    HU_Color shadow;
    HU_MoverInit *init;
    f32 t;
    f32 x;
    f32 y;
    f32 scale;
    HU_MoveState state;

    init = &mover->init;
    move->time += dt;
    if ((move->init.flags & HU_MOVE_START_PUFF) && !(move->done & HU_MOVE_START_PUFF)) {
        puff.duration = move->init.startPuff.duration;
        puff.x = move->init.x0;
        puff.y = move->init.y0;
        puff.scale0 = move->init.startPuff.scale0;
        puff.scale1 = move->init.startPuff.scale1;
        Mem_cpy(&puff.element, &init->element, sizeof(HU_GraphicElement));
        CopyQuad(&puff.color0, &move->init.startPuff.color0);
        CopyQuad(&puff.color1, &move->init.startPuff.color1);
        puff.mustRender = init->mustRender;
        HU_vAddPuff(puffs, &puff);
        move->done |= HU_MOVE_START_PUFF;
    }
    t = move->time - move->init.delay;
    if (t <= 0.0f) {
        CopyQuad(&color, &move->init.color0);
        x = move->init.x0;
        y = move->init.y0;
        scale = move->init.scale0;
        state = HU_MOVE_RUNNING;
    } else if (t > move->init.duration) {
        if ((move->init.flags & HU_MOVE_END_PUFF) && !(move->done & HU_MOVE_END_PUFF)) {
            puff.duration = move->init.endPuff.duration;
            puff.x = move->init.x1;
            puff.y = move->init.y1;
            puff.scale0 = move->init.endPuff.scale0;
            puff.scale1 = move->init.endPuff.scale1;
            Mem_cpy(&puff.element, &init->element, sizeof(HU_GraphicElement));
            CopyQuad(&puff.color0, &move->init.endPuff.color0);
            CopyQuad(&puff.color1, &move->init.endPuff.color1);
            puff.mustRender = init->mustRender;
            HU_vAddPuff(puffs, &puff);
            move->done |= HU_MOVE_END_PUFF;
        }
        if (move->init.flags & HU_MOVE_REMOVE) {
            return HU_MOVE_OVER_REMOVE;
        }
        CopyQuad(&color, &move->init.color1);
        x = move->init.x1;
        y = move->init.y1;
        scale = move->init.scale1;
        state = HU_MOVE_OVER;
    } else {
        Vec_AddScaled(&color, &move->colorSpeed, &move->init.color0, t);
        x = move->init.x0 + t * move->xSpeed;
        y = move->init.y0 + t * move->ySpeed;
        scale = move->init.scale0 + t * move->scaleSpeed;
        state = HU_MOVE_RUNNING;
    }
    scale *= mgr->scale;
    x += mgr->offsetX;
    y += mgr->offsetY;
    *outX = x;
    *outY = y;
    if (init->mustRender) {
#ifdef VERSION_RELEASE
        if (*init->mustRender && (render || !(move->init.flags & HU_MOVE_BLINK))) {
#else
        if (*init->mustRender && render) {
#endif
            if (init->flags & 1) {
                shadow.x = 0.0f;
                shadow.y = 0.0f;
                shadow.z = 0.0f;
                shadow.w = 0.4f;
                HU_vRenderGraphicElement(&init->element, 0.003f + x, 0.003f + y, scale, &shadow);
            }
            HU_vRenderGraphicElement(&init->element, x, y, scale, &color);
        }
    }
    return state;
}

STATIC u8 HU_boManageMover(HU_NodeMgr *mgr, HU_Mover *mover, HU_NodeMgr *puffs, f32 dt)
{
    HU_Move *move;
    HU_MoveState state;
    u8 render;
    u8 over;

    move = HU_GetCurrentMove(&mover->moves);
    render = HU_boManageTimer(&mover->timer, puffs, dt);
    state = HU_eManageMoverMove(mgr, mover, move, puffs, render, &mover->x, &mover->y, dt);
    HU_vSetTimerPosition(&mover->timer, mover->x, mover->y);
    switch (state) {
    case HU_MOVE_OVER_REMOVE:
        over = 1;
        break;
    case HU_MOVE_OVER:
        if (HU_iGetNumberOfMovesInMoverMoves(&mover->moves) > 1) {
            HU_vFreeLastMoverMoveFromRingBuffer(&mover->moves);
        }
        over = 0;
        break;
    case HU_MOVE_RUNNING:
        over = 0;
        break;
    }
    return over;
}

STATIC void HU_vManageAllMovers(HU_NodeMgr *mgr, HU_NodeMgr *puffs, f32 dt)
{
    HU_Node *node;
    HU_Node *mover;
    s32 i;
    u8 over;

    i = mgr->numActive;
    node = mgr->active;
    for (; i > 0; i--) {
        over = HU_boManageMover(mgr, (HU_Mover *)node, puffs, dt);
        mover = node;
        node = node->next;
        if (over) {
            HU_LIST_REMOVE(mgr->active, mover);
            mgr->numActive--;
            HU_LIST_ADD(mgr->free, mover);
            mgr->numFree++;
        }
    }
}

STATIC void HU_vInitMover(HU_NodeMgr *mgr, HU_Mover *mover)
{
    HU_vInitTimer(&mover->timer, mgr->scale);
}

STATIC void HU_vInitMoverMgr(HU_NodeMgr *mgr)
{
    HU_Mover *mover;
    HU_Node *node;
    s32 i;

    mgr->size = HU_POOL_SIZE;
    mgr->pool = Circular_MemAllocFunc(HU_POOL_SIZE * sizeof(HU_Mover), 2, 16);
    mgr->active = NULL;
    mgr->free = NULL;
    mover = (HU_Mover *)mgr->pool;
    for (i = 0; i < HU_POOL_SIZE; i++) {
        mover->node.next = &mover->node;
        mover->node.prev = &mover->node;
        HU_LIST_ADD(mgr->free, &mover->node);
        mover++;
    }
    mgr->numFree = HU_POOL_SIZE;
    mgr->numActive = 0;
    i = mgr->numFree;
    node = mgr->free;
    for (; i > 0; i--) {
        HU_vInitMover(mgr, (HU_Mover *)node);
        node = node->next;
    }
}

#ifdef VERSION_RELEASE
STATIC void HU_vShutMoverMgr(HU_NodeMgr *mgr)
{
    Circular_MemFreeFunc(mgr->pool);
    mgr->pool = NULL;
}
#endif

STATIC void HU_vSetMoverMgrScalingAndOffset(HU_NodeMgr *mgr, f32 x, f32 y, f32 scale)
{
    mgr->offsetX = x;
    mgr->offsetY = y;
    mgr->scale = scale;
}

STATIC void HU_vSetTimerPtrToMustRender(HU_Timer *timer, u8 *mustRender)
{
    timer->mustRender = mustRender;
    timer->dots.mustRender = mustRender;
}

void HU_vInitViewportUtilities(HU_Utilities *utils)
{
    utils->time = 0.0f;
    HU_vInitPuffMgr(&utils->puffs);
    HU_vInitMoverMgr(&utils->movers);
}

#ifdef VERSION_RELEASE
void HU_vShutViewportUtilities(HU_Utilities *utils)
{
    HU_vShutPuffMgr(&utils->puffs);
    HU_vShutMoverMgr(&utils->movers);
}
#endif

void HU_vSetViewportUtilitiesScalingAndOffset(HU_Utilities *utils, f32 x, f32 y, f32 scale)
{
    HU_vSetPuffMgrScalingAndOffset(&utils->puffs, x, y, scale);
    HU_vSetMoverMgrScalingAndOffset(&utils->movers, x, y, scale);
}

void HU_vManageViewportUtilities(HU_Utilities *utils, f32 dt)
{
    utils->time += dt;
    HU_vManageColorPulsing(utils);
    HU_vManageAllMovers(&utils->movers, &utils->puffs, dt);
    HU_vManageAllPuffs(&utils->puffs, dt);
}

void HU_vBuildGraphicElementString(HU_GraphicElement *element, const char *string, s32 font)
{
    element->type = HU_ELEMENT_STRING;
    strcpy(element->string, string);
    element->font = font;
}

void HU_vBuildGraphicElementSprite(HU_GraphicElement *element, s32 x, s32 y)
{
    TextureID id;
    TX_TextureGroup *group;
    TX_Texture *texture;
    s32 textureID;

    element->type = HU_ELEMENT_SPRITE;
    id.pos.x = x >> 4;
    id.pos.y = y >> 4;
    textureID = id.id;
    group = TG_spGetTextureGroup(0);
    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
    element->texture = texture;
    element->halfW = 0.5f * (0.001953125f * (s32)texture->width);
    element->halfH = 0.5f * (0.002232143f * (s32)texture->height);
}

void HU_vAddPuff(HU_NodeMgr *mgr, HU_PuffInit *init)
{
    HU_Node *node;
    HU_Puff *puff;
    f32 speed;

    node = mgr->free;
#ifdef VERSION_RELEASE
    if (node == NULL) {
        return;
    }
#endif
    HU_LIST_REMOVE(mgr->free, node);
    mgr->numFree--;
    HU_LIST_ADD(mgr->active, node);
    mgr->numActive++;
    puff = (HU_Puff *)node;
    Mem_cpy(&puff->init, init, sizeof(HU_PuffInit));
    puff->time = 0.0f;
    speed = 1.0f / init->duration;
    puff->scaleSpeed = speed * (init->scale1 - init->scale0);
    Vec_Sub(&puff->colorSpeed, &init->color0, &init->color1);
    Vec_Scale(&puff->colorSpeed, &puff->colorSpeed, speed);
}

HU_Mover *HU_spAddMover(HU_NodeMgr *mgr, HU_MoverInit *init)
{
    HU_Node *node;
    HU_Mover *mover;

    node = mgr->free;
    HU_LIST_REMOVE(mgr->free, node);
    mgr->numFree--;
    HU_LIST_ADD(mgr->active, node);
    mgr->numActive++;
    mover = (HU_Mover *)node;
    Mem_cpy(&mover->init, init, sizeof(HU_MoverInit));
    HU_vSetTimerPtrToMustRender(&mover->timer, init->mustRender);
    HU_vResetTimer(&mover->timer);
    HU_vInitMoverMoves(&mover->moves);
    return mover;
}

void HU_vAddMoverMove(HU_Mover *mover, HU_MoveInit *init)
{
    HU_Move *move;
    f32 speed;

    if (HU_iGetNumberOfMovesInMover(mover) == HU_MAX_MOVES) {
        HU_vFreeLastMoverMoveFromRingBuffer(&mover->moves);
    }
    move = HU_spGetMoverMoveFromRingBuffer(&mover->moves);
    Mem_cpy(&move->init, init, sizeof(HU_MoveInit));
    move->done = 0;
    move->time = 0.0f;
    speed = 1.0f / init->duration;
    move->scaleSpeed = speed * (init->scale1 - init->scale0);
    move->xSpeed = speed * (init->x1 - init->x0);
    move->ySpeed = speed * (init->y1 - init->y0);
    Vec_Sub(&move->colorSpeed, &init->color0, &init->color1);
    Vec_Scale(&move->colorSpeed, &move->colorSpeed, speed);
}

void HU_vStartTimer(HU_Timer *timer, HU_TimerMode mode, f32 period, f32 count, f32 start)
{
    timer->period = period;
    timer->start = start;
    timer->mode = mode;
    timer->time = 0.0f;
    timer->state = HU_TIMER_APPEARING;
    if (count == (f32)FloatToInt(count)) {
        timer->fraction = 1.0f;
        timer->wrapCounter = FloatToInt(count);
    } else {
        timer->fraction = HU_Fraction(count);
        timer->wrapCounter = FloatToInt(count) + 1;
    }
}

HU_TimerState HU_eGetTimerState(HU_Timer *timer)
{
    return timer->state;
}

HU_Timer *HU_spGetMoverTimer(HU_Mover *mover)
{
    return &mover->timer;
}

void HU_vResetTimer(HU_Timer *timer)
{
    timer->state = HU_TIMER_IDLE;
    timer->mode = HU_TIMER_EMPTIES;
}

void HU_vSetTimerColors(HU_Timer *timer, HU_Color *a, HU_Color *b)
{
    HU_vSetTimerDotsColors(timer, a, b);
}

void HU_vAddString(f32 x, f32 y, f32 scale, const char *string, HU_StringMode mode, HU_StringColor color)
{
    switch (mode) {
    case HU_STRING_0:
        FO_vSetCurrentFont(0);
        FO_vSetCurrentTextMode(FO_TEXT_MIDDLE);
        FO_sgspCurrentFontMgr->current.advanceMode = FO_ADVANCE_GLYPH;
        FO_vSetCurrentScaleFactor(scale, scale);
        HU_AddStringWithShadow(string, color, x, y, scale);
        break;
#ifdef VERSION_RELEASE
    case HU_STRING_STUNTS:
        FO_vSetCurrentFont(0);
        FO_vSetCurrentTextMode(FO_TEXT_MIDDLE | FO_TEXT_RIGHT);
        FO_sgspCurrentFontMgr->current.advanceMode = FO_ADVANCE_GLYPH;
        FO_vSetCurrentScaleFactor(scale, scale);
        HU_AddStringWithShadow(string, color, x, y, scale);
        break;
    case HU_STRING_OPPONENT_TIME:
#else
    case HU_STRING_OPPONENT_TIME:
    case HU_STRING_STUNTS:
#endif
        FO_vSetCurrentFont(0);
        FO_vSetCurrentTextMode(FO_TEXT_MIDDLE | FO_TEXT_CENTER);
        FO_sgspCurrentFontMgr->current.advanceMode = FO_ADVANCE_GLYPH;
        FO_vSetCurrentScaleFactor(scale, scale);
        HU_AddStringWithShadow(string, color, x, y, scale);
        break;
    case HU_STRING_TIME:
    case HU_STRING_LAPS:
    case HU_STRING_POSITION:
    case HU_STRING_OPPONENTS:
    case HU_STRING_TEAM_MATE_POSITION:
        FO_vSetCurrentFont(0);
        FO_vSetCurrentTextMode(FO_TEXT_MIDDLE);
        FO_sgspCurrentFontMgr->current.advanceMode = FO_ADVANCE_GLYPH;
        FO_sgspCurrentFontMgr->current.fixedAdvance = 0.02f;
        FO_vSetCurrentScaleFactor(scale, scale);
        HU_AddStringWithShadow(string, color, x, y, scale);
        break;
    case HU_STRING_WRAP_COUNTER:
        FO_vSetCurrentFont(0);
        FO_vSetCurrentTextMode(FO_TEXT_MIDDLE | FO_TEXT_CENTER);
        FO_sgspCurrentFontMgr->current.advanceMode = FO_ADVANCE_GLYPH;
        FO_vSetCurrentScaleFactor(scale, scale);
        HU_AddStringWithShadow(string, color, x, y, scale);
        break;
    }
    FO_sgspCurrentFontMgr->current.advanceMode = FO_ADVANCE_GLYPH;
}

void HU_vBuild2DigitsString(char *out, s32 number, s32 leadingZero)
{
    s32 tens;

    if (!leadingZero && number < 10) {
        out[0] = number + '0';
        out[1] = ' ';
    } else {
        tens = number / 10;
        if (tens || leadingZero) {
            out[0] = tens + '0';
        } else {
            out[0] = ' ';
        }
        out[1] = number - tens * 10 + '0';
    }
}

void HU_vBuild1DigitsString(char *out, s32 digit)
{
    out[0] = digit + '0';
}

void HU_vRenderGraphicElement(HU_GraphicElement *element, f32 x, f32 y, f32 scale, HU_Color *color)
{
    Vec4 vertices[2];
    Vec4 texCoords[2];
    TX_TextureGroup *group;
    TX_Texture *texture;
    f32 w;
    f32 h;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    switch (element->type) {
    case HU_ELEMENT_STRING:
        FO_vSetCurrentTextMode(FO_TEXT_MIDDLE | FO_TEXT_CENTER);
        HU_SetFontColor(color);
        FO_vSetCurrentFont(element->font);
        FO_vSetCurrentScaleFactor(scale, scale);
        FO_vAddStringToDisplayList(x, y, element->string);
        break;
    case HU_ELEMENT_SPRITE:
        w = element->halfW * scale;
        h = element->halfH * scale;
        texture = element->texture;
        group = TG_spGetTextureGroup(0);
        tex0 = TX_GetTex0(texture, group);
        clamp = TX_GetClamp(texture);
        miptbp1 = TX_GetMiptbp1(texture);
        HU_SetTexture(tex0, miptbp1, clamp);
        DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
        DS_vAddChangingStates();
        DS_FlushStates();
        HU_SetRect(vertices, x - w, y - h, x + w, y + h);
        HU_SetTexCoords(texCoords);
        PR_SetColor(color);
        PR_vAddPrimsToDisplayList(PRIM_SPRITES, vertices, NULL, texCoords, 2);
        break;
    }
}

void HU_vPrepareRendering(void)
{
    Camera *camera;

    camera = VM_GetCurrentCamera();
    FO_vSetCurrentViewportFromCamera(camera);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetScissor(camera->viewX, camera->viewX + camera->viewW - 1.0f, camera->viewY / 2.0f,
                  camera->viewY / 2.0f + camera->halfViewH - 1.0f);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_vSetCurrentViewport(0, 0, 512, 448);
    FO_vSetCurrentViewport(0, 0, 512, 448);
    DS_SetTex1(camera->mipL, camera->mipK);
    DS_SetAlpha(ALPHA_BLEND);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void HU_vAddEffectiveTimeToCounter(HU_Timer *timer, f32 count)
{
    s32 wraps;
    f32 t;

    if (count == (f32)FloatToInt(count)) {
        HU_vAddToWrapCounter(timer, FloatToInt(count));
    } else {
        t = timer->time - timer->start;
        t += timer->period * (1.0f - timer->fraction);
        t -= count * timer->period;
        wraps = 0;
        if (t < 0.0f) {
            wraps = FloatToInt(-t / timer->period);
            t = timer->period - (-t - (f32)wraps * timer->period);
            wraps++;
        }
        HU_vStartTimerTransition(timer, 1.0f - t / timer->period, timer->wrapCounter + wraps);
    }
}

void HU_vKillTimer(HU_Timer *timer)
{
    timer->state = HU_TIMER_KILLED;
    timer->mode = HU_TIMER_EMPTIES;
}

void HU_vSetUserStringColor(HU_Color *color)
{
    CopyQuad(&HU_xpFontColors_s[5], color);
}

s32 HU_iGetNumberOfMovesInMover(HU_Mover *mover)
{
    return HU_iGetNumberOfMovesInMoverMoves(&mover->moves);
}
