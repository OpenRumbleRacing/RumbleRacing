/*
 * This file declares the types and the functions of the main HUD module, UHudMain.c. The types
 * contain the data that the HUD shows for each viewport, such as the speed, laps, times, stunt
 * points and power-ups. Other modules use the functions to send the data of the race to the
 * HUD.
 */

#ifndef UHUDMAIN_H
#define UHUDMAIN_H
#include "types.h"

#include "uhudutil.h"

#pragma enumsalwaysint off
typedef enum {
    HU_VIEW_RACE, HU_VIEW_RACE_PLAYER_1, HU_VIEW_RACE_PLAYER_2, HU_VIEW_STUNTS, HU_VIEW_STUNTS_PLAYER_1, HU_VIEW_STUNTS_PLAYER_2
} BYTE_ENUM HU_ViewConfig;
typedef enum { HU_POWERUP_0, HU_POWERUP_STOPWATCH = 17 } BYTE_ENUM HU_PowerUpType;
typedef enum {
    HU_POWERUP_NO_TIMER,
    HU_POWERUP_IN_USE,
    HU_POWERUP_PICKED_UP_IN_USE,
    HU_POWERUP_WAITING,
    HU_POWERUP_USED
} BYTE_ENUM HU_PowerUpStatus;
typedef enum { HU_GEAR_0, HU_GEAR_REVERSE = 5 } BYTE_ENUM HU_Gear;
typedef enum {
    HU_STUNT_IDLE,
    HU_STUNT_START,
    HU_STUNT_COUNT,
    HU_STUNT_GROW,
    HU_STUNT_SHRINK
} BYTE_ENUM HU_StuntState;
#pragma enumsalwaysint reset

typedef struct {
    HU_PowerUpType   type;
    HU_PowerUpStatus status;
    u8 unk_02[2];
    HU_Mover *mover;
} HU_PickedUp;

typedef struct {
    HU_PowerUpType   type;
    HU_PowerUpStatus status;
    u8 unk_02[2];
    HU_Mover *mover;
    s32 unk_08;
} HU_InUse;

typedef struct {
    HU_StuntState state;
    u8       unk_01[3];
    f32      scale;
    f32      time;
    u8       unk_0C[4];
    HU_Color color;
    s32      shown;
    s32      pending;
    f32      flash;
    u8       unk_2C[4];
} HU_StuntCounter;
ASSERT_SIZE(HU_StuntCounter, 0x30);

typedef struct {
    HU_GraphicElement meter;
    HU_GraphicElement unk_048;
    HU_GraphicElement drafting;
    HU_Mover   *gearMover;
    u8          unk_0DC[4];
    HU_MoveInit gearMoves[15];
    HU_Gear     gear;
    HU_Gear     lastGear;
    u8          unk_B32[2];
    HU_GraphicElement digits;
    s32         shownRpm;
    HU_StuntCounter stunt;
    HU_PickedUp pickedUp[2];
    HU_InUse    inUse[4];
    HU_Utilities utils;
    s32 numPickedUp;
    s32 numInUse;
    s8  useButtons[2];
    HU_ViewConfig viewConfig;
    u8  itemConfig;
    s32 trackTimes[3];
    u8  trackTimeFlags[3];
    u8  unk_C57;
    f32 stopWatch;
    f32 lapFlash;
    f32 timeFlash;
    s32 totalLaps;
    s32 currentLap;
    s32 position;
    s32 teamMatePosition;
    s32 numOpponents;
    s32 speed;
    f32 draftingLevel;
    s32 rpm;
    s32 carGear;
    u8  opponent;
    u8  showPowerUps;
    u8  showCarInfos;
    u8  showStunts;
    u8  unk_C8C;
    u8  unk_C8D;
    u8  unk_C8E[2];
    s32 player;
    char opponentTime[0x8C];
} HU_Viewport;
ASSERT_SIZE(HU_Viewport, 0xD20);

typedef struct {
    HU_MoverInit powerUps[18];
    HU_MoverInit stunts[2];
    HU_Viewport  viewports[2];
} HU_HUDMgr;
ASSERT_SIZE(HU_HUDMgr, 0x2080);

void HU_vSetViewportTrackTimes(s32 viewport, s32 a, s32 b, s32 c, u8 showA, u8 showB, u8 showC);
void HU_vSetViewportTotalNumberOfLaps(s32 viewport, s32 laps);
void HU_vSetViewportCurrentLap(s32 viewport, s32 lap);
void HU_vSetViewportViewConfig(s32 viewport, s32 config);
void HU_vSetViewportItemConfig(s32 viewport, s32 config);
void HU_vSetViewportCurrentPositions(s32 viewport, s32 position, s32 teamMate);
void HU_vSetViewportNumberOfOpponents(s32 viewport, s32 count);
void HU_vSetViewportCarInfo(s32 viewport, s32 speed, s32 rpm, s32 gear, f32 drafting);
void HU_vSetViewportOpponentInfo(s32 viewport, u8 opponent);
void HU_vPostLoadingInit(void);
void HU_vInitModule(void);
#ifdef VERSION_RELEASE
void HU_vCloseModule(void);
#endif
void HU_vManageViewport(s32 viewport, s32 ticks);
void HU_vKillInUsePowerUp(s32 viewport, s32 slot);
void HU_vKillAllPickedUpPowerUp(s32 viewport);
void HU_vKillPickedUpPowerUp(s32 viewport, s32 slot);
void HU_vUsePowerUp(s32 viewport, s32 slot);
void HU_vPlayStuntCounterSequence(s32 viewport, s32 points);
void HU_vPlayStopWatchSequence(s32 viewport, f32 time);

#endif
