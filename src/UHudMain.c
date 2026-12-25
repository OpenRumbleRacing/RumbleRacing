/*
 * This file controls the head-up display (HUD) of each player during a race. It draws the
 * speed, the engine speed needle, the gear, the position, the laps, the times and the stunt
 * points. It also shows the power-ups that a player has or uses, and it starts their
 * animations. Other modules send the data of the race to this module. The functions of
 * UHudUtils.c draw the text and the pictures.
 */

#include "uhudmain.h"

#include "lldisst.h"
#include "llprims.h"
#include "uactcar.h"
#include "umath.h"
#include "umisc.h"
#include "urace.h"
#include "uvehicle.h"
#include "utrkmap.h"
#include "clib.h"

typedef struct {
    f32 x;
    f32 y;
    f32 colX;
    f32 colY;
    f32 perRow;
    f32 rowX;
    f32 rowY;
} HU_SlotLayout;

typedef struct {
    f32 x;
    f32 y;
    f32 scale;
} HU_TextLayout;

typedef struct {
    HU_SlotLayout pickedUp;
    HU_SlotLayout inUse;
    HU_TextLayout timeLabel;
    HU_TextLayout time;
    HU_TextLayout lapTimeLabel;
    HU_TextLayout lapTime;
    HU_TextLayout laps;
    HU_TextLayout position;
    HU_TextLayout opponents;
    HU_TextLayout opponentTime;
    HU_TextLayout meter;
    f32 mapX;
    f32 mapY;
    f32 mapW;
    f32 mapH;
    f32 offsetX;
    f32 offsetY;
    f32 scale;
    HU_TextLayout teamMate;
    HU_TextLayout teamMateLabel;
    f32 pickUpX;
    f32 pickUpY;
    HU_TextLayout stunt;
    f32 stuntPuffX;
    f32 stuntPuffY;
    f32 stopWatchX;
    f32 stopWatchY;
#ifdef VERSION_RELEASE
    f32 gearScale;
#endif
} HU_Config;
#ifdef VERSION_RELEASE
ASSERT_SIZE(HU_Config, 0x100);
#else
ASSERT_SIZE(HU_Config, 0xFC);
#endif

#define HU_ITEM_POWERUPS    0x0001
#define HU_ITEM_CAR         0x0002
#define HU_ITEM_POSITION    0x0004
#define HU_ITEM_TIMES       0x0008
#define HU_ITEM_LAPS        0x0010
#define HU_ITEM_OPPONENT    0x0020
#define HU_ITEM_MAP         0x0040
#define HU_ITEM_80          0x0080
#define HU_ITEM_100         0x0100
#define HU_ITEM_STUNTS      0x0400
#define HU_ITEM_CLOCK_TIMES 0x0800
#define HU_ITEM_CLOCK_MAP   0x1000

#pragma enumsalwaysint off
typedef enum {
    HU_USE_AT_ONCE,
    HU_USE_DURATION,
    HU_USE_IMMEDIATE,
    HU_USE_STAYS
} BYTE_ENUM HU_PowerUpUse;
#pragma enumsalwaysint reset

typedef struct {
    s32 textureX;
    s32 textureY;
    HU_PowerUpUse use;
    HU_PowerUpUse group;
    u8 unk_0A[2];
    f32 useTime;
    f32 unk_10;
    f32 keepTime;
    f32 fillTime;
    u8 unk_1C[4];
    HU_Color fillColors[2];
    HU_Color useColors[2];
    HU_Color keepColors[2];
} HU_PowerUpInfo;
ASSERT_SIZE(HU_PowerUpInfo, 0x80);

#define TICKS_PER_SECOND 1200

#ifdef VERSION_RELEASE
#define HU_STUNT_DIVISOR 1000000
#else
#define HU_STUNT_DIVISOR 100000
#endif

STATIC void HU_vLaunchStopWatchSequence(HU_Viewport *vp);

static HU_HUDMgr *HU_gspCurrentHUDMgr_s;

extern HU_MoveInit HU_spGearMoverMovesInit_s[15];
extern HU_PowerUpInfo HU_spPowerUpInfos_s[18];
extern u32 HU_uipItemConfigs_s[5];
extern HU_Config HU_fpHudConfigs_s[6];
extern Vec4 HU_xpSpeedNumbersUVs_s[11][2];
extern s8 HU_epGearMoves_s[8][8][4];
#ifdef VERSION_RELEASE
extern HU_MoveInit HU_spRemovePickedUpMoverMoveInit_s[1];
#endif
extern HU_MoveInit HU_spRemovePowerUpMoverMoveInit_s[1];
extern HU_MoveInit HU_spPowerUpImmediateUseMoverMoveInit_s[3];
extern HU_MoveInit HU_spPowerUpEndOfValidityMoverMoveInit_s[1];
extern HU_MoveInit HU_spPowerUpEndOfDurationUseMoverMoveInit_s[1];
extern HU_MoveInit HU_spPowerUpWrapCounterUseMoverMoveInit_s[2];
extern HU_MoveInit HU_spPowerUpUseDurationMoverMoveInit_s[2];
extern HU_MoveInit HU_spPowerUpPickUpMoverMoveInit_s[1];
extern HU_MoveInit HU_spStopWatchMoverMoveInit_s[1];
extern HU_MoveInit HU_spChangedPickedUpPowerUpMoverMoveInit_s[1];
extern HU_MoveInit HU_spInUsePickUpAddEffTimeMoverMoveInit_s[1];
extern HU_MoveInit HU_spInUsePickUpMoverMoveInit_s[1];
extern s32 HU_spStuntSpriteInfos_s[2][2];

extern CameraTarget gCameraTarget[];
extern CarActor *gCarList[8];
extern CarActor *gLocalPlayers[2];
extern Variables *gGlobalsBuffer;
extern s32 gNumCarsInRace;
extern s32 gNumPlayers;
extern s32 gSimuTick;
extern s32 gMemoSimuTick;
extern s8 gGamePauser;

STATIC void HU_vAddAllMoverMovesInMoveArray(HU_Mover *mover, HU_MoveInit *moves, s32 count);
STATIC void HU_vUsePowerUpAndLaunchUseSequence(HU_Viewport *vp, s32 slot);

void *Mem_cpy(void *dst, const void *src, s32 size);
s32 Hud_GetDeltaTime(CarActor *car, char *out);

#define HU_SLOT_X(layout, scale, col, row) \
    ((layout).x + (scale) * ((f32)(col) * (layout).colX + (f32)(row) * (layout).rowX))
#define HU_SLOT_Y(layout, scale, col, row) \
    ((layout).y + (scale) * ((f32)(col) * (layout).colY + (f32)(row) * (layout).rowY))

#define HU_CONFIG(vp) HU_fpHudConfigs_s[(vp)->viewConfig]
#define HU_ITEMS(vp)  HU_uipItemConfigs_s[(vp)->itemConfig]

#ifdef VERSION_RELEASE
static inline f32 HU_GetGearScale(HU_Viewport *vp)
{
    return HU_CONFIG(vp).gearScale;
}
#endif

static inline f32 HU_Clamp(f32 x, f32 min, f32 max)
{
    return x < min ? min : (x > max ? max : x);
}

static inline void HU_SetColor(HU_Color *color, f32 r, f32 g, f32 b, f32 a)
{
    color->x = r;
    color->y = g;
    color->z = b;
    color->w = a;
}

static inline void HU_SinCos(f32 angle, f32 *sin, f32 *cos)
{
    f32 *table;
    s32 a;

    table = MA_fpSinTable_g;
    a = FloatToInt(ANGLE_UNITS * angle);
    *sin = table[a & 0x3FFF];
    *cos = table[(a + 0x1000) & 0x3FFF];
}

#define HU_SET_NEEDLE_POINT(v, x_, y_, w_, h_, angle, length) \
    HU_SinCos(angle, &sin, &cos); \
    (v)->x = (x_) + (length) * -cos * (w_); \
    (v)->y = (y_) + (length) * -sin * (h_); \
    (v)->z = 1.0f; \
    (v)->w = 1.0f

static inline s32 HU_IsBehind(s32 result)
{
    if (result == 2) {
        return 1;
    }
    return 0;
}

static inline s8 HU_GetPowerUpGroup(HU_PowerUpType type)
{
    return HU_spPowerUpInfos_s[type].group;
}

#pragma fast_fptosi on

#ifdef VERSION_RELEASE
extern char *HU_cppTimeLabels_s[4];

STATIC char *HU_cpGetTimeLabel(u8 label)
{
    return HU_cppTimeLabels_s[label];
}
#endif

STATIC HU_ViewConfig HU_eGetViewportViewConfig(HU_Viewport *vp)
{
    return vp->viewConfig;
}

STATIC void HU_vKillPickedUpPowerUpTimer(HU_PickedUp *slot)
{
    HU_vKillTimer(HU_spGetMoverTimer(slot->mover));
}

STATIC void HU_vKillInUsePowerUpTimer(HU_InUse *slot)
{
    HU_vKillTimer(HU_spGetMoverTimer(slot->mover));
}

STATIC s32 HU_boMustDisplayTrackTimeLeft(HU_Viewport *vp)
{
    return HU_eGetViewportViewConfig(vp) >= HU_VIEW_STUNTS;
}

STATIC s32 HU_boMustDisplayBestTrackTime(HU_Viewport *vp)
{
    return 0;
}

STATIC void HU_vSetViewportItemsInfosFromGameData(HU_Viewport *vp, f32 dt)
{
    CarActor *car;
    Vehicle *vehicle;
    s32 gear;
#ifndef VERSION_RELEASE
    s32 teamMate;
    s32 i;
#endif
    s32 time;
    s32 lapTime;
    u8 flashLap;
    u8 flashTime;
    u8 stopWatch;
    s32 config;

    car = (CarActor *)gCameraTarget[vp->player].actor;
#ifdef VERSION_RELEASE
    if (car != NULL && car->type != 1 && car->type != 7) {
        return;
    }
#endif
    vehicle = car->car;
    gear = vehicle->control.engine.gear;
    if (gear < 0 || gSimuTick < 3 * TICKS_PER_SECOND || car->finishTime) {
        gear = 0;
    } else if (gear <= 0) {
        gear = -1;
    }
    HU_vSetViewportCarInfo(vp->player, (s32)(vehicle->shownSpeed / 0.07509328f),
                           (s32)vehicle->control.engine.smoothSpeed, gear, vehicle->draft);
    HU_vSetViewportOpponentInfo(vp->player, HU_IsBehind(Hud_GetDeltaTime(car, vp->opponentTime)));

#ifdef VERSION_RELEASE
    HU_vSetViewportCurrentPositions(vp->player, car->place + 1, 0);
#else
    teamMate = -1;
    for (i = 0; i < gNumCarsInRace; i++) {
        if (gCarList[i] != car && car->team == gCarList[i]->team) {
            teamMate = i;
            break;
        }
    }
    HU_vSetViewportCurrentPositions(vp->player, car->place + 1, teamMate + 1);
#endif
    HU_vSetViewportNumberOfOpponents(vp->player, gNumCarsInRace);

    lapTime = time = gSimuTick;
    if (gGamePauser >= 0) {
        lapTime = time = gMemoSimuTick;
    }
    lapTime -= car->lapStart;
    if (lapTime < 10 * TICKS_PER_SECOND && car->lap) {
        flashLap = 1;
        lapTime = car->lapStart - car->lastLapStart;
    } else {
        flashLap = 0;
    }
    if (lapTime < 0) {
        lapTime = 0;
    }
    time -= 3 * TICKS_PER_SECOND;
    if (time < 0) {
        time = 0;
    }
    flashTime = 0;
    stopWatch = 0;
    if (HU_eGetViewportViewConfig(vp) >= HU_VIEW_STUNTS) {
        time = car->driver->timeLeft;
        if (time < 0) {
            time = 0;
        }
        if (vp->stopWatch > 0.0f) {
            vp->stopWatch -= dt;
            stopWatch = 1;
        } else if (time < 10 * TICKS_PER_SECOND) {
            flashTime = 1;
        }
    }
    HU_vSetViewportTrackTimes(vp->player, time, car->bestLap, lapTime, flashLap, flashTime, stopWatch);
    HU_vSetViewportTotalNumberOfLaps(vp->player, gGlobalsBuffer->laps);
    HU_vSetViewportCurrentLap(vp->player, car->lap + 1);
    if ((car->type != 1 && car->type != 7) || car->finishTime) {
        config = 0;
    } else if (gNumPlayers == 0) {
        config = 4;
    } else if (car->type == 1) {
        config = (u8)(car->driver->hudDetail + 1);
    } else {
        config = (u8)(gLocalPlayers[0]->driver->hudDetail + 1);
    }
    HU_vSetViewportItemConfig(vp->player, config);
}

STATIC void HU_vBuild6DigitsString(char *out, s32 number, s32 unused)
{
    s32 divisor = HU_STUNT_DIVISOR;
    s32 leading = 1;
    s32 digit;

    do {
        digit = number / divisor;
#ifdef VERSION_RELEASE
        if (leading && digit == 0 && divisor != 1) {
#else
        /*
         * FIXED BUG (prototype only): This test also removes the last digit when the number is 0. Thus the stunt
         * counter shows nothing until the player gets points. The release always shows the last digit.
         */
        if (leading && digit == 0) {
#endif
            out++;
        } else {
            *out++ = digit + '0';
            leading = 0;
        }
        number -= digit * divisor;
        divisor /= 10;
    } while (divisor > 0);
}

STATIC void HU_vBuildStuntCounterString(char *out, s32 points)
{
#ifdef VERSION_RELEASE
    if (points > 9999999) {
        points = 9999999;
    }
#else
    /*
     * FIXED BUG (prototype only): The limit is 99999, although the string has six digits. When the score is higher,
     * the counter stays at 99999, but the results menu shows the full score. The release has seven digits and a limit
     * of 9999999.
     */
    if (points > 99999) {
        points = 99999;
    }
#endif
#ifdef VERSION_RELEASE
    strcpy(out, "       ");
#else
    strcpy(out, "      ");
#endif
    HU_vBuild6DigitsString(out, points, 0);
}

STATIC void HU_vIdleStuntCounter(HU_Viewport *vp)
{
    vp->stunt.state = HU_STUNT_IDLE;
}

#ifdef VERSION_RELEASE
#define STUNT_FLASH_POINTS 25000

STATIC void HU_vManageStuntCounter(HU_Viewport *vp, f32 dt)
{
    char string[0x80];
    HU_PuffInit puff;
    HU_Color color;
    HU_StuntCounter *stunt = &vp->stunt;

    stunt->time += dt;
    if (stunt->pending) {
        if (stunt->pending < 100) {
            stunt->shown += stunt->pending;
            stunt->pending = 0;
        } else {
            stunt->shown += 100;
            stunt->pending -= 100;
        }
    }
    if (stunt->flash == 0.0f &&
        stunt->shown / STUNT_FLASH_POINTS != (stunt->shown + stunt->pending) / STUNT_FLASH_POINTS) {
        stunt->flash = 0.2f;
    }
    if (stunt->flash > 0.0f) {
        stunt->flash -= dt;
        if (stunt->flash < 0.0f) {
            stunt->flash = 0.0f;
        }
        color.x = 0.95f;
        color.y = 0.45f;
        color.z = 0.95f;
        color.w = 0.5f;
    } else {
        color.x = 0.95f;
        color.y = 0.95f;
        color.z = 0.95f;
        color.w = 0.5f;
    }
    switch (stunt->state) {
    case HU_STUNT_IDLE:
        stunt->scale = 1.0f;
        CopyQuad(&stunt->color, &color);
        break;
    case HU_STUNT_START:
        stunt->scale = 1.0f;
        CopyQuad(&stunt->color, &color);
        stunt->time = 0.0f;
        stunt->state = HU_STUNT_GROW;
        break;
    case HU_STUNT_COUNT:
        stunt->time = HU_CLAMP(stunt->time, 0.0f, 0.4f);
        CopyQuad(&stunt->color, &color);
        stunt->scale = 1.0f;
        if (stunt->time == 0.4f) {
            stunt->time = 0.0f;
            stunt->state = HU_STUNT_GROW;
        }
        break;
    case HU_STUNT_GROW:
        stunt->time = HU_CLAMP(stunt->time, 0.0f, 0.1f);
        CopyQuad(&stunt->color, &color);
        stunt->color.z = 1.0f - 10.0f * stunt->time;
        stunt->scale = 1.0f + 5.0f * stunt->time;
        if (stunt->time == 0.1f) {
            stunt->time = 0.0f;
            stunt->state = HU_STUNT_SHRINK;
            HU_vBuildStuntCounterString(string, stunt->shown + stunt->pending);
            HU_vBuildGraphicElementString(&puff.element, string, 1);
            puff.x = HU_CONFIG(vp).stuntPuffX;
            puff.y = HU_CONFIG(vp).stuntPuffY;
            puff.color0.x = 1.0f;
            puff.color0.y = 1.0f;
            puff.color0.z = 0.0f;
            puff.color0.w = 0.2f;
            puff.color1.x = 0.0f;
            puff.color1.y = 0.0f;
            puff.color1.z = 1.0f;
            puff.color1.w = 0.0f;
            puff.scale0 = 1.5f;
            puff.scale1 = 4.0f;
            puff.duration = 1.0f;
            puff.mustRender = &vp->showStunts;
            HU_vAddPuff(&vp->utils.puffs, &puff);
        }
        break;
    case HU_STUNT_SHRINK:
        stunt->time = HU_CLAMP(stunt->time, 0.0f, 0.25f);
        CopyQuad(&stunt->color, &color);
        stunt->color.z = 4.0f * stunt->time;
        stunt->scale = 1.5f - 2.0f * stunt->time;
        if (stunt->time == 0.25f) {
            stunt->time = 0.0f;
            stunt->state = HU_STUNT_IDLE;
        }
        break;
    }
}
#else
STATIC void HU_vManageStuntCounter(HU_Viewport *vp, f32 dt)
{
    char string[0x80];
    HU_PuffInit puff;
    HU_StuntCounter *stunt = &vp->stunt;

    stunt->time += dt;
    if (stunt->pending) {
        if (stunt->pending < 100) {
            stunt->shown += stunt->pending;
            stunt->pending = 0;
        } else {
            stunt->shown += 100;
            stunt->pending -= 100;
        }
    }
    switch (stunt->state) {
    case HU_STUNT_IDLE:
        stunt->scale = 1.0f;
        stunt->color.x = 0.95f;
        stunt->color.y = 0.95f;
        stunt->color.z = 0.95f;
        stunt->color.w = 0.5f;
        break;
    case HU_STUNT_START:
        stunt->scale = 1.0f;
        stunt->color.x = 0.95f;
        stunt->color.y = 0.95f;
        stunt->color.z = 0.95f;
        stunt->color.w = 0.5f;
        stunt->time = 0.0f;
        stunt->state = HU_STUNT_GROW;
        break;
    case HU_STUNT_COUNT:
        stunt->time = HU_Clamp(stunt->time, 0.0f, 0.4f);
        stunt->color.x = 0.95f;
        stunt->color.y = 0.95f;
        stunt->color.z = 0.95f;
        stunt->color.w = 0.5f;
        stunt->scale = 1.0f;
        if (stunt->time == 0.4f) {
            stunt->time = 0.0f;
            stunt->state = HU_STUNT_GROW;
        }
        break;
    case HU_STUNT_GROW:
        stunt->time = HU_Clamp(stunt->time, 0.0f, 0.1f);
        stunt->color.x = 0.95f;
        stunt->color.y = 0.95f;
        stunt->color.z = 1.0f - 10.0f * stunt->time;
        stunt->color.w = 0.5f;
        stunt->scale = 1.0f + 5.0f * stunt->time;
        if (stunt->time == 0.1f) {
            stunt->time = 0.0f;
            stunt->state = HU_STUNT_SHRINK;
            HU_vBuildStuntCounterString(string, stunt->shown + stunt->pending);
            HU_vBuildGraphicElementString(&puff.element, string, 1);
            puff.x = HU_CONFIG(vp).stuntPuffX;
            puff.y = HU_CONFIG(vp).stuntPuffY;
            puff.color0.x = 1.0f;
            puff.color0.y = 1.0f;
            puff.color0.z = 0.0f;
            puff.color0.w = 0.2f;
            puff.color1.x = 0.0f;
            puff.color1.y = 0.0f;
            puff.color1.z = 1.0f;
            puff.color1.w = 0.0f;
            puff.scale0 = 1.5f;
            puff.scale1 = 4.0f;
            puff.duration = 1.0f;
            puff.mustRender = &vp->showStunts;
            HU_vAddPuff(&vp->utils.puffs, &puff);
        }
        break;
    case HU_STUNT_SHRINK:
        stunt->time = HU_Clamp(stunt->time, 0.0f, 0.25f);
        stunt->color.x = 1.0f;
        stunt->color.y = 1.0f;
        stunt->color.z = 4.0f * stunt->time;
        stunt->color.w = 0.5f;
        stunt->scale = 1.5f - 2.0f * stunt->time;
        if (stunt->time == 0.25f) {
            stunt->time = 0.0f;
            stunt->state = HU_STUNT_IDLE;
        }
        break;
    }
}
#endif

STATIC void HU_vAddStuntCounterString(HU_Viewport *vp, const char *string)
{
    HU_StuntCounter *stunt = &vp->stunt;
    f32 x;
    f32 y;
    f32 scale;

    HU_vSetUserStringColor(&stunt->color);
    x = HU_CONFIG(vp).stunt.x;
    y = HU_CONFIG(vp).stunt.y;
    scale = HU_CONFIG(vp).stunt.scale;
    scale = stunt->scale * scale;
    HU_vAddString(x, y, scale, string, HU_STRING_STUNTS, HU_COLOR_USER);
}

STATIC void HU_vTriggerStuntCounter(HU_Viewport *vp, s32 points)
{
    vp->stunt.state = HU_STUNT_START;
    vp->stunt.pending += points;
}

STATIC void HU_vDisplayCarMeter(HU_Viewport *vp, f32 dx, f32 dy)
{
    HU_Color color;
    f32 x = HU_CONFIG(vp).meter.x;
    f32 y = HU_CONFIG(vp).meter.y;
    f32 scale = HU_CONFIG(vp).meter.scale;

    x += dx;
    y += dy;
    HU_SetColor(&color, 0.0f, 0.0f, 0.0f, 0.4f);
    HU_SetColor(&color, 0.45f, 0.45f, 0.45f, 0.5f);
    HU_vRenderGraphicElement(&vp->meter, x, y, scale, &color);
}

STATIC void HU_vAddGearMoveToMover(HU_Viewport *vp, s8 move)
{
    if (move != -1) {
        HU_vAddMoverMove(vp->gearMover, &vp->gearMoves[move]);
    }
}

STATIC void HU_vDisplayDrafting(HU_Viewport *vp, f32 dx, f32 dy)
{
    HU_Color color;
    f32 x;
    f32 y;
    f32 level = vp->draftingLevel;
    f32 scale = HU_CONFIG(vp).meter.scale;

    x = 0.017f * scale + HU_CONFIG(vp).meter.x;
    x += dx;
    y = 0.017f * scale + HU_CONFIG(vp).meter.y;
    y += dy;
    color.x = level;
    color.y = level;
    color.z = 0.0f;
    color.w = 0.5f;
    HU_vRenderGraphicElement(&vp->drafting, x, y, 1.3f * scale, &color);
}

STATIC void HU_vDisplaySpeed(HU_Viewport *vp, f32 dx, f32 dy)
{
    Vec4 vertices[6];
    Vec4 shadowVertices[6];
    Vec4 texCoords[6];
    Vec4 shadowTexCoords[6];
    HU_Color color;
    Vec4 *vertex;
    Vec4 *texCoord;
    Vec4 *shadowVertex;
    Vec4 *shadowTexCoord;
    s32 speed;
    f32 x;
    f32 y;
    f32 scale;
    s32 i;
    s32 digit;
    f32 meterX;
    f32 meterY;
    TX_Texture *texture;
    TX_TextureGroup *group;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    vertex = vertices;
    texCoord = texCoords;
    shadowVertex = shadowVertices;
    shadowTexCoord = shadowTexCoords;
    speed = vp->speed;
    scale = HU_CONFIG(vp).meter.scale;
    meterX = HU_CONFIG(vp).meter.x;
    x = 0.071f * scale + meterX;
    x += dx;
    meterY = HU_CONFIG(vp).meter.y;
    y = 0.06f * scale + meterY;
    y += dy;
    speed = HU_CLAMP(speed, 0, 999);
    for (i = 0; i < 3; i++) {
        digit = speed % 10;
        vertex->x = x;
        vertex->y = y;
        vertex->z = 1.0f;
        vertex->w = 1.0f;
        CopyQuad(texCoord, &HU_xpSpeedNumbersUVs_s[digit][0]);
        CopyQuad(shadowVertex, vertex);
        shadowVertex->x += 0.005f * scale;
        shadowVertex->y += 0.005f * scale;
        CopyQuad(shadowTexCoord, texCoord);
        vertex++;
        texCoord++;
        shadowVertex++;
        shadowTexCoord++;
        vertex->x = x + 0.035f * scale;
        vertex->y = y + 0.06f * scale;
        vertex->z = 1.0f;
        vertex->w = 1.0f;
        CopyQuad(texCoord, &HU_xpSpeedNumbersUVs_s[digit][1]);
        CopyQuad(shadowVertex, vertex);
        shadowVertex->x += 0.005f * scale;
        shadowVertex->y += 0.005f * scale;
        CopyQuad(shadowTexCoord, texCoord);
        vertex++;
        texCoord++;
        shadowVertex++;
        shadowTexCoord++;
        x -= 0.04f * scale;
        speed /= 10;
    }

    texture = vp->digits.texture;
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
    color.w = 0.2f;
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(PRIM_SPRITES, shadowVertices, NULL, shadowTexCoords, 6);
    color.x = 0.9f;
    color.y = 0.9f;
    color.z = 0.9f;
    color.w = 0.5f;
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(PRIM_SPRITES, vertices, NULL, texCoords, 6);
}

STATIC void HU_vManageGear(HU_Viewport *vp)
{
    s8 *moves;
    s32 i;

    if (vp->gear != vp->lastGear) {
        moves = HU_epGearMoves_s[vp->lastGear][vp->gear];
        for (i = 0; i < 4; i++) {
            HU_vAddGearMoveToMover(vp, *moves);
            moves++;
        }
    }
    vp->lastGear = vp->gear;
}

#ifdef VERSION_RELEASE
STATIC void HU_vDisplayRPMNeedle(HU_Viewport *vp, f32 dx, f32 dy, f32 dt)
#else
STATIC void HU_vDisplayRPMNeedle(HU_Viewport *vp, f32 dx, f32 dy)
#endif
{
    Vec4 vertices[6];
    Vec4 colors[6];
    Vec4 *vertex;
    Vec4 *color;
    f32 cos;
    f32 angle;
    f32 x;
    f32 y;
    f32 w;
    f32 t;
    f32 rest;
    f32 h;
    f32 sin;
    s32 rpm;
    f32 scale;
    f32 meterX;
    f32 meterY;

#ifdef VERSION_RELEASE
    vertex = vertices;
    color = colors;
    if (vp->shownRpm < vp->rpm) {
        vp->shownRpm = (s32)((f32)vp->shownRpm + 6000.0f * dt);
        if (vp->shownRpm > vp->rpm) {
            vp->shownRpm = vp->rpm;
        }
    }
    if (vp->shownRpm > vp->rpm) {
        vp->shownRpm = (s32)((f32)vp->shownRpm - 6000.0f * dt);
        if (vp->shownRpm < vp->rpm) {
            vp->shownRpm = vp->rpm;
        }
    }
    rpm = vp->shownRpm;
#else
    rpm = vp->rpm;
    vertex = vertices;
    color = colors;
#endif
    rpm = HU_CLAMP(rpm, 0, 9000);
    scale = HU_CONFIG(vp).meter.scale;
    w = vp->meter.halfW * scale;
    h = vp->meter.halfH * scale;
    meterX = HU_CONFIG(vp).meter.x;
    x = w + meterX;
    x += dx;
    meterY = HU_CONFIG(vp).meter.y;
    y = h + meterY;
    y += dy;
    t = (f32)rpm / 9000.0f;
    angle = 0.06f + 1.4507965f * t;
    rest = 1.0f - t;

    HU_SET_NEEDLE_POINT(vertex, x, y, w, h, angle - 0.010471975f, 1.8f);
    HU_SetColor(color, t, t, 0.3f * t, 1.0f);
    vertex++;
    color++;
    HU_SET_NEEDLE_POINT(vertex, x, y, w, h, angle - 0.062831853f, 1.4f);
    HU_SetColor(color, t, t, 0.3f * t, 0.0f);
    vertex++;
    color++;
    HU_SET_NEEDLE_POINT(vertex, x, y, w, h, angle, 1.8f);
    HU_SetColor(color, 1.0f, 1.0f, 0.3f, 1.0f);
    vertex++;
    color++;
    HU_SET_NEEDLE_POINT(vertex, x, y, w, h, angle, 1.4f);
    HU_SetColor(color, 1.0f, 1.0f, 0.3f, 1.0f);
    vertex++;
    color++;
    HU_SET_NEEDLE_POINT(vertex, x, y, w, h, 0.010471975f + angle, 1.8f);
    HU_SetColor(color, rest, rest, 0.3f * rest, 1.0f);
    vertex++;
    color++;
    HU_SET_NEEDLE_POINT(vertex, x, y, w, h, 0.062831853f + angle, 1.4f);
    HU_SetColor(color, rest, rest, 0.3f * rest, 0.0f);

    DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(PRIM_TRIANGLE_STRIP, vertices, colors, NULL, 6);
}

#ifdef VERSION_RELEASE
STATIC void HU_vDisplayCarInfos(HU_Viewport *vp, f32 dt)
#else
STATIC void HU_vDisplayCarInfos(HU_Viewport *vp)
#endif
{
    if (HU_ITEMS(vp) & HU_ITEM_CAR) {
#ifdef VERSION_RELEASE
        HU_vDisplayRPMNeedle(vp, 0.0f, 0.0f, dt);
#else
        HU_vDisplayRPMNeedle(vp, 0.0f, 0.0f);
#endif
        HU_vDisplayDrafting(vp, 0.0f, 0.0f);
        HU_vDisplayCarMeter(vp, 0.0f, 0.0f);
        HU_vDisplaySpeed(vp, 0.0f, 0.0f);
    }
}

STATIC void HU_vDisplayTrackMap(HU_Viewport *vp)
{
    if (HU_eGetViewportViewConfig(vp) >= HU_VIEW_STUNTS) {
        if (!(HU_ITEMS(vp) & HU_ITEM_CLOCK_MAP)) {
            return;
        }
    } else if (!(HU_ITEMS(vp) & HU_ITEM_MAP)) {
        return;
    }
    TM_vSetViewport(vp->player, HU_CONFIG(vp).mapX, HU_CONFIG(vp).mapY, HU_CONFIG(vp).mapW,
                    HU_CONFIG(vp).mapH);
    TM_vRenderTrackMap(vp->player);
}

STATIC void HU_vBuildPositionString(char *out, s32 position)
{
    strcpy(out, "0");
    HU_vBuild1DigitsString(out, position);
}

STATIC void HU_vBuildTeamMatePositionString(char *out, s32 position)
{
    strcpy(out, "0");
    HU_vBuild1DigitsString(out, position);
}

STATIC void HU_vBuildNumberOfOpponentsString(char *out, s32 count)
{
    strcpy(out, "/0");
    HU_vBuild1DigitsString(out + 1, count);
}

STATIC void HU_vBuildLapString(char *out, s32 total, s32 current)
{
    strcpy(out, "0/0");
    HU_vBuild1DigitsString(out, current);
    HU_vBuild1DigitsString(out + 2, total);
}

STATIC void HU_vBuildTimeString(char *out, s32 time)
{
    s32 minutes;
    s32 seconds;

    time %= 60 * 60 * TICKS_PER_SECOND;
    minutes = time / (60 * TICKS_PER_SECOND);
    time -= minutes * (60 * TICKS_PER_SECOND);
    seconds = time / TICKS_PER_SECOND;
    time -= seconds * TICKS_PER_SECOND;
    strcpy(out, "00:00.00");
    HU_vBuild2DigitsString(out, minutes, 1);
    HU_vBuild2DigitsString(out + 3, seconds, 1);
    HU_vBuild2DigitsString(out + 6, time * 100 / TICKS_PER_SECOND, 1);
}

STATIC void HU_vDisplayLaps(HU_Viewport *vp)
{
    char string[8];

    if ((HU_ITEMS(vp) & HU_ITEM_LAPS) && HU_eGetViewportViewConfig(vp) < HU_VIEW_STUNTS) {
        HU_vBuildLapString(string, vp->totalLaps, vp->currentLap);
        HU_vAddString(HU_CONFIG(vp).laps.x, HU_CONFIG(vp).laps.y, HU_CONFIG(vp).laps.scale, string,
                      HU_STRING_LAPS, HU_COLOR_WHITE);
    }
}

STATIC void HU_vDisplayOpponent(HU_Viewport *vp)
{
    if ((HU_ITEMS(vp) & HU_ITEM_OPPONENT) && HU_eGetViewportViewConfig(vp) < HU_VIEW_STUNTS) {
        HU_vAddString(HU_CONFIG(vp).opponentTime.x, HU_CONFIG(vp).opponentTime.y,
                      HU_CONFIG(vp).opponentTime.scale, vp->opponentTime, HU_STRING_OPPONENT_TIME, vp->opponent ? HU_COLOR_GREEN : HU_COLOR_WHITE);
    }
}

STATIC void HU_vDisplayStuntCounter(HU_Viewport *vp)
{
    char string[0x80];
    u8 show;

    if (HU_eGetViewportViewConfig(vp) >= HU_VIEW_STUNTS) {
        if (((CarActor *)gCameraTarget[vp->player].actor)->finishTime) {
            show = 1;
        } else if (HU_ITEMS(vp) & HU_ITEM_STUNTS) {
            show = 1;
        } else {
            show = 0;
        }
    } else {
        show = 0;
    }
    if (show) {
        HU_vBuildStuntCounterString(string, vp->stunt.shown);
        HU_vAddStuntCounterString(vp, string);
    }
}

STATIC void HU_vDisplayPosition(HU_Viewport *vp)
{
    char teamMate[0x88];
    char position[4];
    char opponents[4];

    if ((HU_ITEMS(vp) & HU_ITEM_POSITION) && vp->numOpponents != 1 &&
        HU_eGetViewportViewConfig(vp) < HU_VIEW_STUNTS) {
        HU_vBuildPositionString(position, vp->position);
        HU_vBuildNumberOfOpponentsString(opponents, vp->numOpponents);
        HU_vAddString(HU_CONFIG(vp).position.x, HU_CONFIG(vp).position.y, HU_CONFIG(vp).position.scale,
                      position, HU_STRING_POSITION,
                      vp->position == 1 ? HU_COLOR_GREEN_PULSE : (vp->position == vp->numOpponents ? HU_COLOR_RED_PULSE : HU_COLOR_WHITE));
        HU_vAddString(HU_CONFIG(vp).opponents.x, HU_CONFIG(vp).opponents.y, HU_CONFIG(vp).opponents.scale,
                      opponents, HU_STRING_OPPONENTS, HU_COLOR_WHITE);
        if (vp->teamMatePosition) {
            HU_vBuildTeamMatePositionString(teamMate, vp->teamMatePosition);
            HU_vAddString(HU_CONFIG(vp).teamMateLabel.x, HU_CONFIG(vp).teamMateLabel.y,
                          HU_CONFIG(vp).teamMateLabel.scale, "-", HU_STRING_TEAM_MATE_POSITION, HU_COLOR_WHITE);
            HU_vAddString(HU_CONFIG(vp).teamMate.x, HU_CONFIG(vp).teamMate.y, HU_CONFIG(vp).teamMate.scale,
                          teamMate, HU_STRING_TEAM_MATE_POSITION,
                          vp->teamMatePosition == 1 ? HU_COLOR_GREEN_PULSE
                                                    : (vp->teamMatePosition == vp->numOpponents ? HU_COLOR_RED_PULSE
                                                                                                : HU_COLOR_WHITE));
        }
    }
}

STATIC void HU_vDisplayTrackTimes(HU_Viewport *vp, f32 dt)
{
    char time[0x10];
    char lapTime[0x10];
    HU_StringColor color;
    HU_StringColor lapColor;
    u8 showLap = 1;
    u8 showTime = 1;
    f32 x;
    f32 y;
    f32 scale;
#ifdef VERSION_RELEASE
    char *label;
#endif

    if (HU_eGetViewportViewConfig(vp) >= HU_VIEW_STUNTS) {
        if (!(HU_ITEMS(vp) & HU_ITEM_CLOCK_TIMES)) {
            return;
        }
    } else if (!(HU_ITEMS(vp) & HU_ITEM_TIMES)) {
        return;
    }
    if (HU_boMustDisplayTrackTimeLeft(vp)) {
        HU_vBuildTimeString(time, vp->trackTimes[0]);
        scale = HU_CONFIG(vp).timeLabel.scale;
        y = HU_CONFIG(vp).timeLabel.y;
        x = HU_CONFIG(vp).timeLabel.x;
#ifdef VERSION_RELEASE
        label = HU_cpGetTimeLabel(2);
        HU_vAddString(x, y, scale, label, HU_STRING_TIME, HU_COLOR_WHITE);
#else
        HU_vAddString(x, y, scale, "Left:", HU_STRING_TIME, HU_COLOR_WHITE);
#endif
    } else if (HU_boMustDisplayBestTrackTime(vp)) {
        HU_vBuildTimeString(time, vp->trackTimes[1]);
        scale = HU_CONFIG(vp).timeLabel.scale;
        y = HU_CONFIG(vp).timeLabel.y;
        x = HU_CONFIG(vp).timeLabel.x;
#ifdef VERSION_RELEASE
        label = HU_cpGetTimeLabel(1);
        HU_vAddString(x, y, scale, label, HU_STRING_TIME, HU_COLOR_WHITE);
#else
        HU_vAddString(x, y, scale, "Best:", HU_STRING_TIME, HU_COLOR_WHITE);
#endif
    } else {
        HU_vBuildTimeString(time, vp->trackTimes[0]);
        scale = HU_CONFIG(vp).timeLabel.scale;
        y = HU_CONFIG(vp).timeLabel.y;
        x = HU_CONFIG(vp).timeLabel.x;
#ifdef VERSION_RELEASE
        label = HU_cpGetTimeLabel(0);
        HU_vAddString(x, y, scale, label, HU_STRING_TIME, HU_COLOR_WHITE);
#else
        HU_vAddString(x, y, scale, "Total:", HU_STRING_TIME, HU_COLOR_WHITE);
#endif
    }
    if (vp->trackTimeFlags[1]) {
        color = HU_COLOR_RED;
        vp->timeFlash += dt;
        if (HU_Fraction(2.0f * vp->timeFlash) < 0.5f) {
            showTime = 1;
        } else {
            showTime = 0;
        }
    } else if (vp->trackTimeFlags[2]) {
        color = HU_COLOR_GREEN;
        vp->timeFlash += dt;
        if (HU_Fraction(2.0f * vp->timeFlash) < 0.5f) {
            showTime = 1;
        } else {
            showTime = 0;
        }
        showTime = 1;
    } else {
        color = HU_COLOR_WHITE;
    }
    if (showTime) {
        scale = HU_CONFIG(vp).time.scale;
        y = HU_CONFIG(vp).time.y;
        x = HU_CONFIG(vp).time.x;
        HU_vAddString(x, y, scale, time, HU_STRING_TIME, color);
    }
    if (HU_eGetViewportViewConfig(vp) < HU_VIEW_STUNTS) {
        scale = HU_CONFIG(vp).lapTimeLabel.scale;
        y = HU_CONFIG(vp).lapTimeLabel.y;
        x = HU_CONFIG(vp).lapTimeLabel.x;
#ifdef VERSION_RELEASE
        label = HU_cpGetTimeLabel(3);
        HU_vAddString(x, y, scale, label, HU_STRING_TIME, HU_COLOR_WHITE);
#else
        HU_vAddString(x, y, scale, "Lap:", HU_STRING_TIME, HU_COLOR_WHITE);
#endif
        if (vp->trackTimeFlags[0]) {
            lapColor = HU_COLOR_GREEN;
            vp->lapFlash += dt;
            if (HU_Fraction(2.0f * vp->lapFlash) < 0.5f) {
                showLap = 1;
            } else {
                showLap = 0;
            }
        } else {
            lapColor = HU_COLOR_WHITE;
        }
        HU_vBuildTimeString(lapTime, vp->trackTimes[2]);
        if (showLap) {
            scale = HU_CONFIG(vp).lapTime.scale;
            y = HU_CONFIG(vp).lapTime.y;
            x = HU_CONFIG(vp).lapTime.x;
            HU_vAddString(x, y, scale, lapTime, HU_STRING_TIME, lapColor);
        }
    }
}

STATIC void HU_vStartPickedUpPowerUpTimer(HU_Viewport *vp, s32 i, HU_PowerUpStatus status)
{
    HU_PickedUp *slot = &vp->pickedUp[i];
    HU_Timer *timer;
    f32 period;
    f32 count;
    f32 start;

    slot->status = status;
    timer = HU_spGetMoverTimer(slot->mover);
    switch (status) {
    case HU_POWERUP_USED:
        HU_vSetTimerColors(timer, &HU_spPowerUpInfos_s[slot->type].fillColors[0],
                           &HU_spPowerUpInfos_s[slot->type].fillColors[1]);
        HU_vStartTimer(timer, HU_TIMER_FILLS, HU_spPowerUpInfos_s[slot->type].fillTime, 0.0f, 0.0f);
        break;
    case HU_POWERUP_WAITING:
        HU_vSetTimerColors(timer, &HU_spPowerUpInfos_s[slot->type].keepColors[0],
                           &HU_spPowerUpInfos_s[slot->type].keepColors[1]);
        period = HU_spPowerUpInfos_s[slot->type].keepTime;
        count = 1.0f;
        start = 0.5f;
        HU_vStartTimer(timer, HU_TIMER_EMPTIES, period, count, start);
        break;
    }
}

STATIC void HU_vStartInUsePowerUpTimer(HU_Viewport *vp, s32 i, HU_PowerUpStatus status, f32 count)
{
    HU_InUse *slot = &vp->inUse[i];
    HU_Timer *timer;
    f32 start;

    slot->status = status;
    timer = HU_spGetMoverTimer(slot->mover);
    HU_vSetTimerColors(timer, &HU_spPowerUpInfos_s[slot->type].useColors[0],
                       &HU_spPowerUpInfos_s[slot->type].useColors[1]);
    start = 0.5f;
    HU_vStartTimer(timer, HU_TIMER_EMPTIES, HU_spPowerUpInfos_s[slot->type].useTime, count, start);
}

STATIC void HU_vAddEffectiveTimeToInUsePowerUpTimer(HU_Viewport *vp, s32 i, HU_PowerUpType type, f32 time)
{
    HU_InUse *slot = &vp->inUse[i];

    HU_vAddEffectiveTimeToCounter(HU_spGetMoverTimer(slot->mover), time);
}

STATIC void HU_vUpdateCarInfos(HU_Viewport *vp)
{
    if (vp->carGear == -1) {
        vp->gear = 5;
    } else {
        vp->gear = vp->carGear;
    }
}

STATIC void HU_vInitStuntInfos(HU_Viewport *vp)
{
    HU_vIdleStuntCounter(vp);
    /*
     * PROBABLE FIXED BUG (prototype only): This function sets only the shown points to 0. If the player restarts
     * before the counter is done, the remaining points go into the new race. The release also clears the pending
     * points.
     */
    vp->stunt.shown = 0;
#ifdef VERSION_RELEASE
    vp->stunt.pending = 0;
    vp->stunt.flash = 0.0f;
#endif
}

STATIC void HU_vInitCarInfos(HU_Viewport *vp)
{
    HU_MoverInit init;
    HU_MoveInit *move;
    f32 x;
    f32 y;
    f32 scale;
    s32 i;

    HU_vBuildGraphicElementSprite(&vp->meter, 0x580, 0x300);
    HU_vBuildGraphicElementSprite(&vp->unk_048, 0x580, 0x300);
    HU_vBuildGraphicElementSprite(&vp->drafting, 0x70, 0x3F0);
    HU_vBuildGraphicElementSprite(&vp->digits, 0x580, 0x3C0);
    HU_vBuildGraphicElementSprite(&init.element, 0x550, 0x3C0);
    init.mustRender = &vp->showCarInfos;
    init.flags = 1;
    vp->gearMover = HU_spAddMover(&vp->utils.movers, &init);

    move = vp->gearMoves;
    Mem_cpy(move, HU_spGearMoverMovesInit_s, sizeof(vp->gearMoves));
    scale = HU_CONFIG(vp).meter.scale;
    x = HU_CONFIG(vp).meter.x;
    y = HU_CONFIG(vp).meter.y;
    x += 0.073f * scale - HU_CONFIG(vp).offsetX;
    y -= HU_CONFIG(vp).offsetY;
    scale *= 0.024f;
    for (i = 0; i < 15; i++) {
        move->x0 = x + move->x0 * scale;
        move->y0 = y + move->y0 * scale;
        move->x1 = x + move->x1 * scale;
        move->y1 = y + move->y1 * scale;
#ifdef VERSION_RELEASE
        move->scale0 = move->scale0 * scale * HU_GetGearScale(vp);
        move->scale1 = move->scale1 * scale * HU_GetGearScale(vp);
#else
        move->scale0 *= scale;
        move->scale1 *= scale;
#endif
        move++;
    }
    vp->lastGear = 0;
#ifdef VERSION_RELEASE
    vp->shownRpm = 0;
#endif
    HU_vAddGearMoveToMover(vp, 0);
}

STATIC void HU_vInitInUsePowerUps(HU_Viewport *vp)
{
    vp->numInUse = 0;
}

STATIC void HU_vInitPickedUpPowerUps(HU_Viewport *vp)
{
    vp->numPickedUp = 0;
}

STATIC void HU_vInitViewportUseButtonsStatus(HU_Viewport *vp)
{
    vp->useButtons[0] = 0;
    vp->useButtons[1] = 0;
}

STATIC void HU_vInitGenericViewportInfo(HU_Viewport *vp, s32 player)
{
    vp->player = player;
    vp->lapFlash = 0.0f;
    vp->stopWatch = 0.0f;
}

STATIC void HU_vInitViewport(HU_Viewport *vp, s32 player)
{
    HU_vInitGenericViewportInfo(vp, player);
    HU_vSetViewportUtilitiesScalingAndOffset(&vp->utils, HU_CONFIG(vp).offsetX, HU_CONFIG(vp).offsetY,
                                             HU_CONFIG(vp).scale);
    HU_vInitViewportUtilities(&vp->utils);
    HU_vInitViewportUseButtonsStatus(vp);
    HU_vInitPickedUpPowerUps(vp);
    HU_vInitInUsePowerUps(vp);
    HU_vInitCarInfos(vp);
    HU_vInitStuntInfos(vp);
}

#ifdef VERSION_RELEASE
STATIC void HU_vShutViewport(HU_Viewport *vp)
{
    HU_vShutViewportUtilities(&vp->utils);
}
#endif

STATIC void HU_vInitPowerUpMoveInfos(HU_MoverInit *mover, s32 *info)
{
    HU_vBuildGraphicElementSprite(&mover->element, info[0], info[1]);
    mover->flags = 0;
}

STATIC void HU_vInitStuntMoveInfos(HU_MoverInit *mover, s32 *info)
{
    HU_vBuildGraphicElementSprite(&mover->element, info[0], info[1]);
    mover->flags = 0;
}

STATIC void HU_vAddAllMoverMovesInMoveArray(HU_Mover *mover, HU_MoveInit *moves, s32 count)
{
    s32 i;

    for (i = count; i > 0; i--) {
        HU_vAddMoverMove(mover, moves);
        moves++;
    }
}

STATIC s32 HU_iFindInUsePowerUp(HU_Viewport *vp, HU_PowerUpType type)
{
    HU_InUse *slot = vp->inUse;
    HU_PowerUpUse group = HU_spPowerUpInfos_s[type].group;
    HU_PowerUpUse other;
    s32 i;

    for (i = 0; i < vp->numInUse; i++) {
        other = HU_spPowerUpInfos_s[slot->type].group;
        if (group != 0 && other != 0 && group == other) {
            return i;
        }
        slot++;
    }
    return -1;
}

STATIC s32 HU_iStoreInUse(HU_Viewport *vp, HU_Mover *mover, HU_PowerUpType type)
{
    /*
     * BUG (release and prototype): There is no check for a full list. When the car has 4 effects, the game refuses a
     * new one, but the callers still tell the HUD. The code then writes a fifth entry after the end of inUse[]. This
     * damages the pointers of the puff list.
     */
    s32 i = vp->numInUse++;
    HU_InUse *slot = &vp->inUse[i];

    slot->mover = mover;
    slot->type = type;
    slot->status = HU_POWERUP_NO_TIMER;
    return i;
}

STATIC s32 HU_iStorePickedUp(HU_Viewport *vp, HU_Mover *mover, HU_PowerUpType type)
{
    s32 i = vp->numPickedUp++;
    HU_PickedUp *slot = &vp->pickedUp[i];

    slot->mover = mover;
    slot->type = type;
    slot->status = HU_POWERUP_NO_TIMER;
    return i;
}

#ifdef VERSION_RELEASE
STATIC void HU_vLaunchRemovePickedUpSequence(HU_Viewport *vp, HU_Mover *mover, f32 x0, f32 y0, f32 x1, f32 y1)
{
    HU_spRemovePickedUpMoverMoveInit_s[0].x0 = x0;
    HU_spRemovePickedUpMoverMoveInit_s[0].y0 = y0;
    HU_spRemovePickedUpMoverMoveInit_s[0].x1 = x1;
    HU_spRemovePickedUpMoverMoveInit_s[0].y1 = y1;
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spRemovePickedUpMoverMoveInit_s, 1);
}
#else
#define HU_vLaunchRemovePickedUpSequence HU_vLaunchRemoveSequence
#endif

STATIC void HU_vLaunchRemoveSequence(HU_Viewport *vp, HU_Mover *mover, f32 x0, f32 y0, f32 x1, f32 y1)
{
    HU_spRemovePowerUpMoverMoveInit_s[0].x0 = x0;
    HU_spRemovePowerUpMoverMoveInit_s[0].y0 = y0;
    HU_spRemovePowerUpMoverMoveInit_s[0].x1 = x1;
    HU_spRemovePowerUpMoverMoveInit_s[0].y1 = y1;
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spRemovePowerUpMoverMoveInit_s, 1);
}

STATIC void HU_vRemovePickedUpPowerUpAndLaunchSequence(HU_Viewport *vp, s32 slot)
{
    s32 i;
    HU_Config *config;
    f32 scale;
    s32 row;
    s32 col;
    s32 toRow;
    s32 toCol;

    for (i = slot; i < vp->numPickedUp - 1; i++) {
        config = &HU_CONFIG(vp);
        scale = config->scale;
        row = (i + 1) / (s32)config->pickedUp.perRow;
        col = (i + 1) % (s32)config->pickedUp.perRow;
        toRow = i / (s32)config->pickedUp.perRow;
        toCol = i % (s32)config->pickedUp.perRow;
        HU_vLaunchRemovePickedUpSequence(vp, vp->pickedUp[i + 1].mover,
                                         HU_SLOT_X(config->pickedUp, scale, col, row),
                                         HU_SLOT_Y(config->pickedUp, scale, col, row),
                                         HU_SLOT_X(config->pickedUp, scale, toCol, toRow),
                                         HU_SLOT_Y(config->pickedUp, scale, toCol, toRow));
        vp->pickedUp[i] = vp->pickedUp[i + 1];
    }
    vp->numPickedUp--;
}

STATIC void HU_vRemoveInUsePowerUpAndLaunchSequence(HU_Viewport *vp, s32 i)
{
    HU_Config *config;
    f32 scale;
    s32 row;
    s32 col;
    s32 toRow;
    s32 toCol;

    HU_vKillInUsePowerUpTimer(&vp->inUse[i]);
    for (; i < vp->numInUse - 1; i++) {
        config = &HU_CONFIG(vp);
        scale = config->scale;
        row = (i + 1) / (s32)config->inUse.perRow;
        col = (i + 1) % (s32)config->inUse.perRow;
        toRow = i / (s32)config->inUse.perRow;
        toCol = i % (s32)config->inUse.perRow;
        HU_vLaunchRemoveSequence(vp, vp->inUse[i + 1].mover, HU_SLOT_X(config->inUse, scale, col, row),
                                 HU_SLOT_Y(config->inUse, scale, col, row),
                                 HU_SLOT_X(config->inUse, scale, toCol, toRow),
                                 HU_SLOT_Y(config->inUse, scale, toCol, toRow));
        vp->inUse[i] = vp->inUse[i + 1];
    }
    vp->numInUse--;
}

STATIC void HU_vLaunchImmediateUseSequence(HU_Viewport *vp, HU_Mover *mover, s32 i)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    f32 scale;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    HU_spPowerUpImmediateUseMoverMoveInit_s[0].x0 =
        HU_spPowerUpImmediateUseMoverMoveInit_s[0].x1 =
            HU_spPowerUpImmediateUseMoverMoveInit_s[1].x0 =
                HU_spPowerUpImmediateUseMoverMoveInit_s[1].x1 =
                    HU_spPowerUpImmediateUseMoverMoveInit_s[2].x0 =
                        HU_spPowerUpImmediateUseMoverMoveInit_s[2].x1 =
                            HU_SLOT_X(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpImmediateUseMoverMoveInit_s[0].y0 =
        HU_spPowerUpImmediateUseMoverMoveInit_s[0].y1 =
            HU_spPowerUpImmediateUseMoverMoveInit_s[1].y0 =
                HU_spPowerUpImmediateUseMoverMoveInit_s[1].y1 =
                    HU_spPowerUpImmediateUseMoverMoveInit_s[2].y0 =
                        HU_spPowerUpImmediateUseMoverMoveInit_s[2].y1 =
                            HU_SLOT_Y(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spPowerUpImmediateUseMoverMoveInit_s, 3);
}

STATIC void HU_vLaunchEndOfValiditySequence(HU_Viewport *vp, HU_Mover *mover, s32 i)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    f32 scale;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    HU_spPowerUpEndOfValidityMoverMoveInit_s[0].x0 =
        HU_spPowerUpEndOfValidityMoverMoveInit_s[0].x1 =
            HU_SLOT_X(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpEndOfValidityMoverMoveInit_s[0].y0 =
        HU_spPowerUpEndOfValidityMoverMoveInit_s[0].y1 =
            HU_SLOT_Y(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spPowerUpEndOfValidityMoverMoveInit_s, 1);
}

STATIC void HU_vLaunchEndOfDurationUseSequence(HU_Viewport *vp, HU_Mover *mover, s32 i)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    f32 scale;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    HU_spPowerUpEndOfDurationUseMoverMoveInit_s[0].x0 =
        HU_spPowerUpEndOfDurationUseMoverMoveInit_s[0].x1 =
            HU_SLOT_X(HU_fpHudConfigs_s[view].inUse, scale, col, row);
    HU_spPowerUpEndOfDurationUseMoverMoveInit_s[0].y0 =
        HU_spPowerUpEndOfDurationUseMoverMoveInit_s[0].y1 =
            HU_SLOT_Y(HU_fpHudConfigs_s[view].inUse, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spPowerUpEndOfDurationUseMoverMoveInit_s, 1);
}

STATIC void HU_vLaunchInUsePickupSequence(HU_Viewport *vp, HU_Mover *mover, s32 i)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    f32 scale;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    HU_spInUsePickUpMoverMoveInit_s[0].x0 = HU_CONFIG(vp).pickUpX + HU_CONFIG(vp).offsetX;
    HU_spInUsePickUpMoverMoveInit_s[0].y0 = HU_CONFIG(vp).pickUpY + HU_CONFIG(vp).offsetY;
    HU_spInUsePickUpMoverMoveInit_s[0].x1 = HU_SLOT_X(HU_fpHudConfigs_s[view].inUse, scale, col, row);
    HU_spInUsePickUpMoverMoveInit_s[0].y1 = HU_SLOT_Y(HU_fpHudConfigs_s[view].inUse, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spInUsePickUpMoverMoveInit_s, 1);
}

STATIC void HU_vLaunchInUseAdddEffectiveTimePickupSequence(HU_Viewport *vp, HU_Mover *mover, s32 i)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    f32 scale;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    HU_spInUsePickUpAddEffTimeMoverMoveInit_s[0].x0 = HU_CONFIG(vp).pickUpX + HU_CONFIG(vp).offsetX;
    HU_spInUsePickUpAddEffTimeMoverMoveInit_s[0].y0 = HU_CONFIG(vp).pickUpY + HU_CONFIG(vp).offsetY;
    HU_spInUsePickUpAddEffTimeMoverMoveInit_s[0].x1 = HU_SLOT_X(HU_fpHudConfigs_s[view].inUse, scale, col, row);
    HU_spInUsePickUpAddEffTimeMoverMoveInit_s[0].y1 = HU_SLOT_Y(HU_fpHudConfigs_s[view].inUse, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spInUsePickUpAddEffTimeMoverMoveInit_s, 1);
}

STATIC void HU_vLaunchDurationUseSequence(HU_Viewport *vp, HU_Mover *mover, s32 i, s32 j)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    s32 toRow;
    s32 toCol;
    f32 scale;
    f32 x;
    f32 y;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    toRow = j / (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    toCol = j % (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    x = HU_SLOT_X(HU_fpHudConfigs_s[view].inUse, scale, toCol, toRow);
    y = HU_SLOT_Y(HU_fpHudConfigs_s[view].inUse, scale, toCol, toRow);
    HU_spPowerUpUseDurationMoverMoveInit_s[0].x0 = HU_SLOT_X(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpUseDurationMoverMoveInit_s[0].y0 = HU_SLOT_Y(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpUseDurationMoverMoveInit_s[0].x1 = x;
    HU_spPowerUpUseDurationMoverMoveInit_s[0].y1 = y;
    HU_spPowerUpUseDurationMoverMoveInit_s[1].x0 = HU_spPowerUpUseDurationMoverMoveInit_s[1].x1 = x;
    HU_spPowerUpUseDurationMoverMoveInit_s[1].y0 = HU_spPowerUpUseDurationMoverMoveInit_s[1].y1 = y;
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spPowerUpUseDurationMoverMoveInit_s, 2);
}

STATIC void HU_vLaunchWrapCounterUseSequence(HU_Viewport *vp, HU_Mover *mover, s32 i, s32 j)
{
    HU_ViewConfig view = vp->viewConfig;
    s32 row;
    s32 col;
    s32 toRow;
    s32 toCol;
    f32 scale;
    f32 x;
    f32 y;

    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    toRow = j / (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    toCol = j % (s32)HU_fpHudConfigs_s[view].inUse.perRow;
    x = HU_SLOT_X(HU_fpHudConfigs_s[view].inUse, scale, toCol, toRow);
    y = HU_SLOT_Y(HU_fpHudConfigs_s[view].inUse, scale, toCol, toRow);
    HU_spPowerUpWrapCounterUseMoverMoveInit_s[0].x0 = HU_SLOT_X(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpWrapCounterUseMoverMoveInit_s[0].y0 = HU_SLOT_Y(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpWrapCounterUseMoverMoveInit_s[0].x1 = x;
    HU_spPowerUpWrapCounterUseMoverMoveInit_s[0].y1 = y;
    HU_spPowerUpWrapCounterUseMoverMoveInit_s[1].x0 = HU_spPowerUpWrapCounterUseMoverMoveInit_s[1].x1 = x;
    HU_spPowerUpWrapCounterUseMoverMoveInit_s[1].y0 = HU_spPowerUpWrapCounterUseMoverMoveInit_s[1].y1 = y;
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spPowerUpWrapCounterUseMoverMoveInit_s, 2);
}

STATIC void HU_vUsePowerUpAndLaunchUseSequence(HU_Viewport *vp, s32 slot)
{
    HU_PickedUp *pickedUp = &vp->pickedUp[slot];
    HU_Mover *mover = pickedUp->mover;
    s32 found;
    s32 i;

    switch (HU_spPowerUpInfos_s[pickedUp->type].use) {
    case HU_USE_STAYS:
        HU_vStartPickedUpPowerUpTimer(vp, slot, HU_POWERUP_USED);
        break;
    case HU_USE_AT_ONCE:
    case HU_USE_DURATION:
        found = HU_iFindInUsePowerUp(vp, pickedUp->type);
        if (found == -1) {
            i = HU_iStoreInUse(vp, mover, pickedUp->type);
            HU_vStartInUsePowerUpTimer(vp, i, HU_POWERUP_IN_USE, 1.0f);
            HU_vLaunchDurationUseSequence(vp, mover, slot, i);
        } else {
            HU_vAddEffectiveTimeToInUsePowerUpTimer(vp, found, pickedUp->type, 1.0f);
            HU_vKillPickedUpPowerUpTimer(pickedUp);
            HU_vLaunchWrapCounterUseSequence(vp, mover, slot, found);
        }
        HU_vRemovePickedUpPowerUpAndLaunchSequence(vp, slot);
        break;
    case HU_USE_IMMEDIATE:
        HU_vKillPickedUpPowerUpTimer(pickedUp);
        HU_vLaunchImmediateUseSequence(vp, mover, slot);
        HU_vRemovePickedUpPowerUpAndLaunchSequence(vp, slot);
        break;
    }
}

STATIC void HU_vStoreInUseAndLaunchPickUpSequence(HU_Viewport *vp, HU_PowerUpType type, f32 amount)
{
    HU_MoverInit *init;
    HU_Mover *mover;
    s32 found;
    s32 i;

    init = &HU_gspCurrentHUDMgr_s->powerUps[type];
    init->mustRender = &vp->showPowerUps;
    mover = HU_spAddMover(&vp->utils.movers, init);
    found = HU_iFindInUsePowerUp(vp, type);
    if (found == -1) {
        i = HU_iStoreInUse(vp, mover, type);
        HU_vStartInUsePowerUpTimer(vp, i, HU_POWERUP_PICKED_UP_IN_USE, amount);
        HU_vLaunchInUsePickupSequence(vp, mover, i);
    } else {
        HU_vAddEffectiveTimeToInUsePowerUpTimer(vp, found, type, amount);
        HU_vLaunchInUseAdddEffectiveTimePickupSequence(vp, mover, found);
    }
}

STATIC void HU_vLaunchStopWatchSequence(HU_Viewport *vp)
{
    HU_MoverInit *init;
    HU_Mover *mover;

    init = &HU_gspCurrentHUDMgr_s->powerUps[HU_POWERUP_STOPWATCH];
    init->mustRender = &vp->showPowerUps;
    mover = HU_spAddMover(&vp->utils.movers, init);
    HU_spStopWatchMoverMoveInit_s[0].x0 = HU_CONFIG(vp).pickUpX + HU_CONFIG(vp).offsetX;
    HU_spStopWatchMoverMoveInit_s[0].y0 = HU_CONFIG(vp).pickUpY + HU_CONFIG(vp).offsetY;
    HU_spStopWatchMoverMoveInit_s[0].x1 = HU_CONFIG(vp).stopWatchX + HU_CONFIG(vp).offsetX;
    HU_spStopWatchMoverMoveInit_s[0].y1 = HU_CONFIG(vp).stopWatchY + HU_CONFIG(vp).offsetY;
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spStopWatchMoverMoveInit_s, 1);
}

STATIC void HU_vStorePowerUpAndLaunchPickUpSequence(HU_Viewport *vp, HU_PowerUpType type)
{
    HU_MoverInit *init;
    HU_Mover *mover;
    HU_ViewConfig view;
    s32 row;
    s32 col;
    f32 scale;
    s32 i;

    init = &HU_gspCurrentHUDMgr_s->powerUps[type];
    init->mustRender = &vp->showPowerUps;
    mover = HU_spAddMover(&vp->utils.movers, init);
    i = HU_iStorePickedUp(vp, mover, type);
    HU_vStartPickedUpPowerUpTimer(vp, i, HU_POWERUP_WAITING);
    view = vp->viewConfig;
    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    HU_spPowerUpPickUpMoverMoveInit_s[0].x0 = HU_CONFIG(vp).pickUpX + HU_CONFIG(vp).offsetX;
    HU_spPowerUpPickUpMoverMoveInit_s[0].y0 = HU_CONFIG(vp).pickUpY + HU_CONFIG(vp).offsetY;
    HU_spPowerUpPickUpMoverMoveInit_s[0].x1 = HU_SLOT_X(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spPowerUpPickUpMoverMoveInit_s[0].y1 = HU_SLOT_Y(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spPowerUpPickUpMoverMoveInit_s, 1);
}

STATIC void HU_vChangePickedUpPowerUpTypeAndAddMover(HU_Viewport *vp, s32 i, HU_PowerUpType type)
{
    HU_PickedUp *slot = &vp->pickedUp[i];
    HU_MoverInit *init;
    HU_Mover *mover;
    HU_ViewConfig view;
    s32 row;
    s32 col;
    f32 scale;

    init = &HU_gspCurrentHUDMgr_s->powerUps[type];
    init->mustRender = &vp->showPowerUps;
    mover = HU_spAddMover(&vp->utils.movers, init);
    slot->mover = mover;
    slot->type = type;
    HU_vStartPickedUpPowerUpTimer(vp, i, HU_POWERUP_WAITING);
    view = vp->viewConfig;
    scale = HU_fpHudConfigs_s[view].scale;
    row = i / (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    col = i % (s32)HU_fpHudConfigs_s[view].pickedUp.perRow;
    HU_spChangedPickedUpPowerUpMoverMoveInit_s[0].x0 =
        HU_spChangedPickedUpPowerUpMoverMoveInit_s[0].x1 =
            HU_SLOT_X(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_spChangedPickedUpPowerUpMoverMoveInit_s[0].y0 =
        HU_spChangedPickedUpPowerUpMoverMoveInit_s[0].y1 =
            HU_SLOT_Y(HU_fpHudConfigs_s[view].pickedUp, scale, col, row);
    HU_vAddAllMoverMovesInMoveArray(mover, HU_spChangedPickedUpPowerUpMoverMoveInit_s, 1);
}

STATIC void HU_vManagePickedUpPowerUps(HU_Viewport *vp, f32 dt)
{
    s32 i;
    HU_PickedUp *slot = vp->pickedUp;

    for (i = 0; i < vp->numPickedUp; i++) {
        if (slot->status) {
            HU_eGetTimerState(HU_spGetMoverTimer(slot->mover));
        }
        slot++;
    }
}

STATIC void HU_vManageInUsePowerUps(HU_Viewport *vp, f32 dt)
{
}

void HU_vPostLoadingInit(void)
{
    s32 player;
    s32 i;

    for (i = 0; i < 2; i++) {
        HU_vInitStuntMoveInfos(&HU_gspCurrentHUDMgr_s->stunts[i], HU_spStuntSpriteInfos_s[i]);
    }
    for (i = 0; i < 18; i++) {
        HU_vInitPowerUpMoveInfos(&HU_gspCurrentHUDMgr_s->powerUps[i], &HU_spPowerUpInfos_s[i].textureX);
    }
    for (player = 0; player < 2; player++) {
        HU_vInitViewport(&HU_gspCurrentHUDMgr_s->viewports[player], player);
    }
}

void HU_vInitModule(void)
{
}

#ifdef VERSION_RELEASE
void HU_vCloseModule(void)
{
    s32 player;

    for (player = 0; player < 2; player++) {
        HU_vShutViewport(&HU_gspCurrentHUDMgr_s->viewports[player]);
    }
}
#endif

void HU_vManageViewport(s32 viewport, s32 ticks)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];
    f32 dt = 0.00083333335f * (f32)ticks;

    HU_vSetViewportItemsInfosFromGameData(vp, dt);
    HU_vPrepareRendering();
    HU_vManageStuntCounter(vp, dt);
    HU_vManageGear(vp);
    HU_vDisplayTrackMap(vp);
#ifdef VERSION_RELEASE
    HU_vDisplayCarInfos(vp, dt);
#else
    HU_vDisplayCarInfos(vp);
#endif
    HU_vManageViewportUtilities(&vp->utils, gGamePauser >= 0 ? 0.0f : dt);
    HU_vManagePickedUpPowerUps(vp, dt);
    HU_vManageInUsePowerUps(vp, dt);
    HU_vDisplayTrackTimes(vp, dt);
    HU_vDisplayLaps(vp);
    HU_vDisplayPosition(vp);
    HU_vDisplayStuntCounter(vp);
    HU_vDisplayOpponent(vp);
}

void HU_vSetViewportTrackTimes(s32 viewport, s32 a, s32 b, s32 c, u8 showA, u8 showB, u8 showC)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->trackTimes[0] = a;
    vp->trackTimes[1] = b;
    vp->trackTimes[2] = c;
    vp->trackTimeFlags[0] = showA;
    vp->trackTimeFlags[1] = showB;
    vp->trackTimeFlags[2] = showC;
}

void HU_vSetViewportTotalNumberOfLaps(s32 viewport, s32 laps)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->totalLaps = laps;
}

void HU_vSetViewportCurrentLap(s32 viewport, s32 lap)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->currentLap = lap;
}

void HU_vSetViewportViewConfig(s32 viewport, s32 config)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->viewConfig = config;
}

void HU_vSetViewportItemConfig(s32 viewport, s32 config)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];
    u32 items;

    vp->itemConfig = config;
    items = HU_ITEMS(vp);
    vp->showPowerUps = items & HU_ITEM_POWERUPS ? 1 : 0;
    vp->showCarInfos = items & HU_ITEM_CAR ? 1 : 0;
    vp->unk_C8C = items & HU_ITEM_80 ? 1 : 0;
    vp->unk_C8D = items & HU_ITEM_100 ? 1 : 0;
    vp->showStunts = (items & HU_ITEM_STUNTS) && HU_eGetViewportViewConfig(vp) >= HU_VIEW_STUNTS ? 1 : 0;
}

void HU_vSetViewportCurrentPositions(s32 viewport, s32 position, s32 teamMate)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->position = position;
    vp->teamMatePosition = teamMate;
}

void HU_vSetViewportNumberOfOpponents(s32 viewport, s32 count)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->numOpponents = count;
}

void HU_vSetViewportCarInfo(s32 viewport, s32 speed, s32 rpm, s32 gear, f32 drafting)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->speed = speed;
    vp->rpm = rpm;
    vp->carGear = gear;
    vp->draftingLevel = drafting;
    HU_vUpdateCarInfos(vp);
}

void HU_vSetViewportOpponentInfo(s32 viewport, u8 opponent)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->opponent = opponent;
}

void HU_vKillInUsePowerUp(s32 viewport, s32 slot)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];
    HU_InUse *inUse = &vp->inUse[slot];

    HU_vLaunchEndOfDurationUseSequence(vp, inUse->mover, slot);
    HU_vRemoveInUsePowerUpAndLaunchSequence(vp, slot);
}

void HU_vKillAllPickedUpPowerUp(s32 viewport)
{
    s32 i;
    HU_PickedUp *slot;
    HU_Viewport *vp;

    vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];
    slot = vp->pickedUp;
    for (i = 0; i < vp->numPickedUp; i++) {
        HU_vKillPickedUpPowerUpTimer(slot);
        HU_vLaunchEndOfValiditySequence(vp, slot->mover, i);
        slot++;
    }
    vp->numPickedUp = 0;
}

void HU_vKillPickedUpPowerUp(s32 viewport, s32 slot)
{
    HU_PickedUp *pickedUp;
    HU_Viewport *vp;

    vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];
    pickedUp = &vp->pickedUp[slot];
    HU_vLaunchEndOfValiditySequence(vp, pickedUp->mover, slot);
    HU_vKillPickedUpPowerUpTimer(pickedUp);
    HU_vRemovePickedUpPowerUpAndLaunchSequence(vp, slot);
}

void HU_vUsePowerUp(s32 viewport, s32 slot)
{
    HU_vUsePowerUpAndLaunchUseSequence(&HU_gspCurrentHUDMgr_s->viewports[viewport], slot);
}

void HU_vPickUpPowerUp(s32 viewport, HU_PowerUpType type, f32 amount)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    switch (HU_spPowerUpInfos_s[type].use) {
    case HU_USE_AT_ONCE:
        HU_vStoreInUseAndLaunchPickUpSequence(vp, type, amount);
        break;
    case HU_USE_DURATION:
    case HU_USE_IMMEDIATE:
    case HU_USE_STAYS:
        HU_vStorePowerUpAndLaunchPickUpSequence(vp, type);
        break;
    }
}

void HU_vChangePickedUpPowerUpType(s32 viewport, s32 slot, HU_PowerUpType type)
{
    HU_PickedUp *pickedUp;
    HU_Viewport *vp;

    vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];
    pickedUp = &vp->pickedUp[slot];
    HU_vKillPickedUpPowerUpTimer(pickedUp);
    HU_vLaunchEndOfValiditySequence(vp, pickedUp->mover, slot);
    HU_vChangePickedUpPowerUpTypeAndAddMover(vp, slot, type);
}

void HU_vPlayStuntCounterSequence(s32 viewport, s32 points)
{
    HU_vTriggerStuntCounter(&HU_gspCurrentHUDMgr_s->viewports[viewport], points);
}

void HU_vPlayStopWatchSequence(s32 viewport, f32 time)
{
    HU_Viewport *vp = &HU_gspCurrentHUDMgr_s->viewports[viewport];

    vp->stopWatch = time;
    HU_vLaunchStopWatchSequence(vp);
}

GLOBAL(HU_MoveInit HU_spGearMoverMovesInit_s[15]);
GLOBAL(HU_PowerUpInfo HU_spPowerUpInfos_s[18]);
GLOBAL(u32 HU_uipItemConfigs_s[5]);
GLOBAL(HU_Config HU_fpHudConfigs_s[6]);
GLOBAL(Vec4 HU_xpSpeedNumbersUVs_s[11][2]);
GLOBAL(s8 HU_epGearMoves_s[8][8][4]);
GLOBAL(HU_MoveInit HU_spRemovePowerUpMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spPowerUpImmediateUseMoverMoveInit_s[3]);
GLOBAL(HU_MoveInit HU_spPowerUpEndOfValidityMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spPowerUpEndOfDurationUseMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spPowerUpWrapCounterUseMoverMoveInit_s[2]);
GLOBAL(HU_MoveInit HU_spPowerUpUseDurationMoverMoveInit_s[2]);
GLOBAL(HU_MoveInit HU_spPowerUpPickUpMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spStopWatchMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spChangedPickedUpPowerUpMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spInUsePickUpAddEffTimeMoverMoveInit_s[1]);
GLOBAL(HU_MoveInit HU_spInUsePickUpMoverMoveInit_s[1]);
GLOBAL(s32 HU_spStuntSpriteInfos_s[2][2]);
GLOBAL(u8 HU_gsMainHUDMgr_s[0x2080]);
