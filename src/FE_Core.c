/*
 * This file is the core of the front end, which is the menu system of the game. It starts
 * and stops the front end, shows the intro films and the loading screen, and runs one frame
 * of the menus. It reads the control pads and changes from one screen to the next screen.
 * Before a race, it prepares the racers, their cars and the race options. After a race, it
 * calculates the awards and unlocks new cars, tracks and cups.
 */

#include "types.h"
#include "fe_core.h"
#include "fe_utils.h"
#include "ucirc.h"
#include "umisc.h"
#include "ucolglow.h"
#include "llfileio.h"
#include "lllist.h"
#include "dsregs.h"
#include "lldisst.h"
#include "llprims.h"
#include "uviewprt.h"
#include "lltime.h"
#include "clib.h"
#include "lldisp.h"
#include "llinput.h"
#include "llcon.h"
#include "llvideo.h"
#include "uaudio.h"
#include "ufont.h"
#include "ustream.h"

#ifdef __MWERKS__
#pragma fast_fptosi on
#pragma inline_intrinsics on
#else
#define __abs(x) ((x) < 0 ? -(x) : (x))
#endif

u8 UAudio_GetMusicVolume(void);
#ifdef VERSION_RELEASE
u8 UAudio_SetMusicVolume(s32 volume);
#endif
int sprintf(char *out, const char *fmt, ...);
void *Mem_set(void *dst, s32 value, s32 size);

typedef struct {
    s32 text;
    s32 next;
    s32 prev;
    s32 numInfo;
    s32 help;
    s32 type;
    s32 tagWidth;
    s32 tagX;
} FE_MenuDef;
ASSERT_SIZE(FE_MenuDef, 0x20);

typedef struct {
    s32 numFiles;
    s32 size[18];
} MemCrd_DirSize;

typedef struct {
    s32 cur;
    s32 speed;
} FE_SmoothBar;

typedef struct {
    s32 x, y, group, slot, w, h, drawW, drawH;
    u8 unk_20[0xC];
} FE_FontImage;
ASSERT_SIZE(FE_FontImage, 0x2C);

typedef struct {
    u8 unk_000[0x4FC];
    f32 unk_4FC;
    u8 unk_500[0xC];
    s32 unk_50C;
    s32 displayList;
} SH_ShadowMgr;

static inline void Vec_SetXYZ(Vec4 *v, f32 x, f32 y, f32 z)
{
    v->x = x;
    v->y = y;
    v->z = z;
}

#ifdef VERSION_RELEASE
#define FE_ACTION_UNUSED 21
#else
#define FE_ACTION_UNUSED 22
#endif

char *pCtrlActions[23] = {
#ifdef VERSION_RELEASE
    "Pause",
    "Cameras",
    "Gauge Toggle",
    "Horn",
    "Power{Up 1",
    "Power{Up 2",
    "Rear{view",
    "Reset Vehicle",
    "Steering",
#else
    "Pause",
    "Cameras",
    "Gauge Toggle",
    "Horn",
    "Power-Up 1",
    "Power-Up 2",
    "Rearview",
    "Reset Vehicle",
    "Steering",
#endif
    "Brake",
    "Accelerate",
    "Brake/Reverse",
    "Shift Up",
    "Shift Down",
    "Horn/Gauges",
    "Mirror/Horn",
    "Hand Brake/Horn",
#ifdef VERSION_RELEASE
    "Accelerate/",
    "Reverse",
    "Stunt|",
    "|Use left analog stick or directional buttons to control stunts",
    "",
    "",
#else
    "Accelerate/",
    "Reverse",
    "Stunt|",
    "|Use left analog stick or directional buttons to control stunts",
    "Not Used",
    "",
#endif
};
#ifdef VERSION_RELEASE
char **pCurrentCtrlActions = pCtrlActions;
#endif
u8 pCtrlLayoutVis_Dual[3][19] = {
    { 0, 5, 4, 7, 3, 22, 8, 22, 8, 22, 19, 6, 1, 9, 10, 11, FE_ACTION_UNUSED, 17, 18 },
    { 0, 19, 6, 7, 3, 22, 8, 22, 8, 22, 5, 4, 1, 9, 10, 11, FE_ACTION_UNUSED, 17, 18 },
    { 0, 4, 6, 7, 3, 22, 8, 22, 8, 22, 5, 19, 1, 9, 10, 11, FE_ACTION_UNUSED, 17, 18 },
};
s32 pCtrlLayoutMap_Dual[3][13] = {
    { 0x1000, 0x8000, 0x2000, 0x40, 0x20, 0x80, 0x100, 0x4, 0x1, 0x8, 0x2, 0x10, 0x800 },
    { 0x1000, 0x8000, 0x2000, 0x40, 0x20, 0x80, 0x100, 0x8, 0x2, 0x4, 0x1, 0x10, 0x800 },
    { 0x1000, 0x8000, 0x2000, 0x40, 0x20, 0x80, 0x100, 0x1, 0x2, 0x4, 0x8, 0x10, 0x800 },
};
f32 gScrnX_ModScale = 1.0f;
f32 gScrnY_ModScale = 1.0f;
char *pTrackLocation[8][3] = {
    { "DA", "DA1.TRK", "DA2.TRK" },
    { "MA", "MA1.TRK", "MA2.TRK" },
    { "MP", "MP1.TRK", "MP2.TRK" },
    { "BB", "BB1.TRK", "BB2.TRK" },
    { "BL", "BL1.TRK", "BL2.TRK" },
    { "SE", "SE1.TRK", "SE2.TRK" },
    { "JT", "JT1.TRK", "JT2.TRK" },
    { "DA", "DA3.TRK", "DA4.TRK" },
};
FE_TrackId pCupLayout[14][4] = {
    { { 5, 1 }, { 0, 1 }, { 2, 2 }, { 0, 0 } },
    { { 4, 1 }, { 2, 2 }, { 5, 1 }, { 0, 0 } },
    { { 1, 1 }, { 4, 1 }, { 0, 1 }, { 1, 0 } },
    { { 3, 1 }, { 2, 2 }, { 5, 1 }, { 0, 0 } },
    { { 1, 2 }, { 0, 1 }, { 4, 1 }, { 0, 0 } },
    { { 0, 2 }, { 3, 1 }, { 1, 1 }, { 0, 0 } },
    { { 2, 1 }, { 1, 2 }, { 0, 2 }, { 1, 1 } },
    { { 3, 2 }, { 2, 1 }, { 1, 1 }, { 0, 0 } },
    { { 4, 2 }, { 0, 2 }, { 3, 2 }, { 0, 0 } },
    { { 7, 1 }, { 2, 2 }, { 4, 2 }, { 0, 0 } },
    { { 5, 2 }, { 3, 2 }, { 1, 2 }, { 0, 0 } },
    { { 6, 2 }, { 5, 2 }, { 7, 1 }, { 1, 2 } },
    { { 0, 1 }, { 0, 2 }, { 7, 1 }, { 0, 0 } },
    { { 6, 1 }, { -1, 0 }, { -1, 0 }, { 0, 0 } },
};
s16 pCupCars[13][3] = {
    { 11, -1, -1 },
    { 12, -1, -1 },
    { 13, -1, -1 },
    { 14, -1, -1 },
    { 15, -1, -1 },
    { 16, -1, -1 },
    { 17, -1, -1 },
    { 18, -1, -1 },
    { 19, -1, -1 },
    { 20, -1, -1 },
    { 21, -1, -1 },
#ifdef VERSION_RELEASE
    { -1, -1, -1 },
    { -1, -1, -1 },
#else
    /*
     * FIXED BUG (prototype only): In the prototype, the last two rows contain 0 and not -1. The value -1 means no
     * car, but 0 is the car The Banger. Thus three opponents have this same car in each of the last two cups. The
     * release has -1 in these rows.
     */
    { 0, 0, 0 },
    { 0, 0, 0 },
#endif
};
#ifdef VERSION_RELEASE
f32 pCupKnob[3][13] = {
    { 0.1f, 0.3f, 0.5f, 0.45f, 0.55f, 0.65f, 0.75f, 0.65f, 0.7f, 0.7f, 0.8f, 0.85f, 0.9f },
    { 0.35f, 0.45f, 0.55f, 0.6f, 0.65f, 0.7f, 0.75f, 0.65f, 0.7f, 0.7f, 0.8f, 0.85f, 0.95f },
    { 0.45f, 0.5f, 0.55f, 0.6f, 0.65f, 0.7f, 0.75f, 0.75f, 0.8f, 0.8f, 0.95f, 1.0f, 1.0f },
};
#else
f32 pCupKnob[13] = {
    0.0f,
    0.3f,
    0.5f,
    0.35f,
    0.45f,
    0.55f,
    0.65f,
    0.6f,
    0.7f,
    0.8f,
    0.9f,
    1.0f,
    1.0f,
};
#endif
u8 pChampPoints[8] = { 10, 8, 6, 4, 3, 2, 1, 0 };
u8 pEasterLockID[14] = { 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35 };
#ifdef VERSION_RELEASE
f32 pCarAbilities[14][3] = {
    { 0.75f, 0.85f, 0.8f },
    { 0.75f, 0.8f, 0.8f },
    { 0.85f, 0.9f, 0.85f },
    { 0.8f, 0.8f, 0.9f },
    { 0.7f, 0.75f, 0.7f },
    { 0.75f, 0.75f, 0.75f },
    { 0.6f, 0.6f, 0.75f },
    { 0.95f, 0.85f, 0.95f },
    { 0.8f, 0.7f, 0.75f },
    { 0.95f, 0.85f, 0.95f },
    { 0.95f, 0.95f, 0.9f },
    { 0.8f, 0.9f, 0.86f },
    { 0.75f, 0.65f, 0.85f },
    { 0.85f, 0.7f, 0.7f },
};
#else
f32 pCarAbilities[13][3] = {
    { 0.75f, 0.78f, 0.7f },
    { 0.69f, 0.82f, 0.7f },
    { 0.68f, 0.86f, 0.81f },
    { 0.64f, 0.82f, 0.88f },
    { 0.72f, 0.76f, 0.72f },
    { 0.7f, 0.75f, 0.68f },
    { 0.65f, 0.7f, 0.6f },
    { 0.74f, 0.84f, 0.91f },
    { 0.73f, 0.75f, 0.74f },
    { 0.85f, 0.72f, 0.76f },
    { 0.8f, 0.9f, 0.86f },
    { 0.8f, 0.9f, 0.86f },
    { 0.0f, 0.0f, 0.0f },
};
#endif
#ifdef VERSION_RELEASE
FE_RaceRecord pDefaultRaceRecords[8][2][3] = {
    {
        { { "Rumble1", 6780, 21318 }, { "Rumble2", 7570, 23011 }, { "Rumble3", 8121, 25131 } },
        { { "Rumble1", 5883, 18410 }, { "Rumble2", 6385, 19633 }, { "Rumble3", 7128, 21821 } },
    },
    {
        { { "Rumble1", 6935, 21653 }, { "Rumble2", 7510, 23273 }, { "Rumble3", 8755, 26905 } },
        { { "Rumble1", 4810, 14991 }, { "Rumble2", 5035, 16160 }, { "Rumble3", 5461, 17115 } },
    },
    {
        { { "Rumble1", 7286, 22838 }, { "Rumble2", 8096, 25026 }, { "Rumble3", 8900, 27305 } },
        { { "Rumble1", 7420, 22925 }, { "Rumble2", 7988, 24980 }, { "Rumble3", 8940, 27855 } },
    },
    {
        { { "Rumble1", 5000, 15835 }, { "Rumble2", 5225, 16155 }, { "Rumble3", 5596, 17288 } },
        { { "Rumble1", 6335, 19975 }, { "Rumble2", 6633, 20251 }, { "Rumble3", 7093, 21715 } },
    },
    {
        { { "Rumble1", 7226, 22251 }, { "Rumble2", 7658, 23888 }, { "Rumble3", 8380, 25740 } },
        { { "Rumble1", 8848, 27361 }, { "Rumble2", 9730, 29466 }, { "Rumble3", 10590, 32113 } },
    },
    {
        { { "Rumble1", 5608, 17711 }, { "Rumble2", 6158, 18888 }, { "Rumble3", 6558, 20225 } },
        { { "Rumble1", 6996, 21680 }, { "Rumble2", 7380, 22710 }, { "Rumble3", 8255, 25155 } },
    },
    {
        { { "Rumble1", 1305, 4640 }, { "Rumble2", 1510, 4908 }, { "Rumble3", 1616, 5315 } },
        { { "Rumble1", 6655, 20813 }, { "Rumble2", 7073, 21893 }, { "Rumble3", 7858, 23970 } },
    },
    {
        { { "Rumble1", 6898, 21161 }, { "Rumble2", 7705, 23596 }, { "Rumble3", 8506, 26021 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
};
FE_StuntRecord pDefaultStuntRecords[8][2][3] = {
    {
        { { "Rumble1", 243990, 0 }, { "Rumble2", 132937, 0 }, { "Rumble3", 114249, 0 } },
        { { "Rumble1", 196493, 0 }, { "Rumble2", 116248, 0 }, { "Rumble3", 106310, 0 } },
    },
    {
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
    {
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
    {
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
    {
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
    {
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
    {
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
    {
        { { "Rumble1", 847528, 0 }, { "Rumble2", 285420, 0 }, { "Rumble3", 260872, 0 } },
        { { "", 0, 0 }, { "", 0, 0 }, { "", 0, 0 } },
    },
};
#endif
FE_Manager *pFEndData;
s32 feCounter;
#ifdef VERSION_RELEASE
u8 gCupCarUsed;
s32 gCarCounter;
#endif
u16 hackRnd;
FE_SmoothBar gSmoothLoadBarParam;
char *pTrackName[8][2];
char gDirPath[0x20];
char gFullPath[0x20];
u8 gFEndMyTeamID[2];
char gMissionName[0x40];
s32 gFETransitionLevel;
s16 gFETransitionActive;
s16 gFECurrentLocale;
FE_Data gFEData;

extern FE_MenuDef pMenuData_MainOptions[7];
extern FE_MenuDef pMenuData_RaceSelect1[5];
extern FE_MenuDef pMenuData_RaceSelect2[5];
extern FE_MenuDef pMenuData_RaceOptions1[3];
extern FE_MenuDef pMenuData_RaceOptions2[4];
extern FE_MenuDef pMenuData_GameOptions[6];
extern FE_MenuDef pMenuData_AudioOptions[6];
extern FE_MenuDef pMenuData_MemoryCard[3];
extern FE_MenuDef pMenuData_AboutEA[3];
extern char *pButtonHelp[31];
extern char *pLevelOfDifficulty[5];
extern char *pPowerUps[2];
extern char *pRaceType1_Single[1];
extern char *pRaceType1_Champ[1];
extern char *pRaceType2_Single[2];
extern char *pRaceType2_Champ[2];
extern char *pSetName[2];
extern char *pLoadSave[2];
extern char *pClear[2];
extern char *pMirror[2];
extern char *pVoiceFrequency[4];
extern char *pSoundMode[3];
extern char *pAwardType[3];

extern Variables *gGlobalsBuffer;
extern u8 gGameStatus;
extern s32 gPrevEndStatus;
extern u8 gInFrontEnd;
extern u8 gSplitScreen;
extern s32 gSimuTick;
extern s32 gSimuTickLastFrameDuration;
extern void *gCurBackgroundPic;
extern u8 gLoadAlternateMusic;
extern u8 gFEndVRAMLoc;
extern RaceStats gRaceStats[2];
extern DriverID pDriverID[36];
extern FE_FontImage gFontImg[10];
extern SH_ShadowMgr *SH_gspCurrentShadowMgr;
extern f32 fUserDefinedProgressiveTranslucency_g;
extern u8 boUseUserDefinedProgressiveTranslucency_g;
extern GlowDefList gGlowDefsThisFrame;

char *FE_FindTrackDirectory(void);
char *FE_FindLoadingScreen(void);
void FE_DrawProgressBar(s32 quotient);
void FE_PrepareRace(u8 demo);
s32 FE_CheckEventStatus(void);
u8 FE_CheckLockingStatus(void);
#ifdef VERSION_RELEASE
void FE_ClearRecords(s32 table, s32 defaults);
#else
void FE_ClearRecords(s32 table);
#endif
void FE_GrabInputs(void);
void FE_ReleaseInputs(void);
void FE_InitImageSlots(void);
void FE_CloseImageSlots(s32 all);
void FE_ClearScreen(f32 r, f32 g, f32 b);
void FE_SwapAllBuffers(void);
u8 FE_SetupBackground(s32 id);
void FE_RenderBackground(s32 arg);
void FE_FillRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 alpha);
void FE_SelectFont(s32 font);
s32 FE_DrawStringBox(s32 r, s32 g, s32 b, const char *str, s32 x0, s32 y0, s32 x1, s32 y1, s32 justify);
void FE_DecorateString(s32 font, const char *str, s32 x, s32 y);
s32 FE_RenderQuestion(s32 a, s32 y, const char *str, s8 *answer, s32 player);
s32 FE_SetupTXFImage(s32 x, s32 y, s32 group, s32 slot, s32 w, s32 h, s32 drawW, s32 drawH);
void FE_SetChampName(char *dst, CarSelection *racer);
s32 FE_FindPlayer(s32 player);
u8 FE_GetCarLock(s32 car, s32 skin);
void FE_ConfigController(s32 player, s32 a, s32 b);
char *FE_FindTextRes(s32 id);
void FE_HandleET_MainOptions(void);
void FE_HandleET_RaceSelect(void);
void FE_HandleET_RaceOptions(void);
void FE_HandleET_GameOptions(void);
void FE_HandleET_AudioOptions(void);
void FE_HandleET_Password(void);
void FE_HandleET_MemoryCard(void);
void FE_HandleET_HallOfChamps(void);
void FE_HandleET_HallScores(void);
void FE_HandleET_Controller(void);
void FE_HandleET_SetName(void);
void FE_HandleET_CarSelect(void);
void FE_HandleET_TrackSelect(void);
void FE_HandleET_PlayerStats(void);
void FE_HandleET_TrackScores(void);
void FE_HandleET_ChampScores(void);
void FE_HandleET_ChampAwards(void);
void FE_HandleET_FeaturesUnlocked(void);
void FE_HandleET_AboutEA(void);
void FE_HandleET_TrackLoading(void);

STATIC void FE_Cycle(void);
STATIC void FE_ConfigMenuItem(FE_MenuItem *item, FE_MenuDef *def, s32 x, s32 y);
STATIC void FE_ConfigMenuDescription(FE_MenuItem *item, s32 index, char *text);
STATIC s32 FE_GetCar(s32 class, s32 exclude);

void *Camera_Create(s32 player);
void Camera_Free(void *camera);
s32 MemCrd_GetNewDirClusterSize(MemCrd_DirSize *used);
void MemCrd_InitModule(void);
s32 LLVU1_ReadAndResetCollectDataCounter(void);
void RB_vGameLoopReadHiResCounters(void);
void RE_vClearCurrentFrameBuffer(s32 a, s32 b);
void RE_vSetFieldMode(void);
void RE_vInitDisplayStatesForFieldMode(void);
void *PI_spDecodePictureAndLoadIntoVRAM(void *file, s32 size);
#ifdef VERSION_RELEASE
void VI_vFadeToBlackAndStreamFullScreenVideoSequence(char *name, void (*callback)(void), void *arg, u8 flags);
#else
void VI_vFadeToBlackAndStreamFullScreenVideoSequence(char *name, void (*callback)(void), void *arg, s32 n);
#endif
void PV_boVideoSequenceCallback(void);

#ifdef VERSION_RELEASE
#define FE_DEFAULT_CAR 1
#else
#define FE_DEFAULT_CAR 0
#endif

#define STRENGTH(i)        pDriverID[gCarSetup.cars[i].carType].strength
#define FLAGS(i)           gCarSetup.cars[i].flags
#define CLAMP(v, min, max) ((v) < (min) ? (min) : ((v) > (max) ? (max) : (v)))

#define NUM_SKINS() ((gFEData.locks.s.cars[0][0] == 1 ? 1 : 0) + (gFEData.locks.s.cars[0][1] == 1 ? 1 : 0) + \
                     (gFEData.locks.s.cars[0][2] == 1 ? 1 : 0))

void FE_InitModule(void)
{
    MemCrd_DirSize used;
    s32 i;

    pFEndData = NULL;
    pFEndData = Circular_MemAllocFunc(sizeof(FE_Manager), 2, 0);
    pFEndData->iconSys = Circular_MemAllocFunc(0x3C4, 2, 0x40);
    Mem_set(pFEndData->iconSys, 0, 0x3C4);
    pFEndData->iconSize[0] = 0x16E18;
    pFEndData->iconSize[1] = 0x16E18;
    pFEndData->iconSize[2] = 0x16E18;
    used.numFiles = 5;
    used.size[0] = 0x3C4;
    used.size[1] = pFEndData->iconSize[0];
    used.size[2] = pFEndData->iconSize[1];
    used.size[3] = pFEndData->iconSize[2];
    used.size[4] = sizeof(FE_SaveData);
    pFEndData->clustersNeeded = MemCrd_GetNewDirClusterSize(&used);
    FE_InitImageSlots();
    pFEndData->numBackgrounds = 0;
    pFEndData->numLocales = 0;
    pFEndData->numTracks = 0;
    pFEndData->numCups = 0;
    pFEndData->numCars = 0;
    pFEndData->numGenerals = 0;
    pFEndData->background = -1;
    for (i = 0; i < 25; i++) {
        pFEndData->motionMasks[i] = NULL;
    }
    gGlobalsBuffer->raceType = 0;
    gGlobalsBuffer->difficulty = 0;
    gGlobalsBuffer->numPlayers = 1;
    gGlobalsBuffer->powerUps = 1;
    gGameStatus = 1;
    pFEndData->screen = FE_SCREEN_MAIN;
    MemCrd_InitModule();
}

void FE_CloseModule(void)
{
    FE_CloseImageSlots(1);
    FE_SetupBackground(-1);
    Input_StopAllVibration();
    Stream_FlushChannel();
    Camera_Free(pFEndData->camera[0]);
    Camera_Free(pFEndData->camera[1]);
    Circular_MemFreeFunc(pFEndData->iconSys);
    Circular_MemFreeFunc(pFEndData);
    pFEndData = NULL;
    gGameStatus = 4;
}

void FE_DrawProgressBar(s32 quotient)
{
    f32 done;
    f32 t;
    s32 r, g, b;

    if (quotient != 1024) {
        s32 cur = gSmoothLoadBarParam.cur;
        s32 target = (quotient - cur) * 16;
        s32 speed = gSmoothLoadBarParam.speed;

        if (speed < target) {
            speed += 7;
            if (speed > target) {
                speed = target;
            }
        } else if (speed > target) {
            speed -= 9;
            if (speed < target) {
                speed = target;
            }
        }
        speed = CLAMP(speed, 0, 210);
        quotient = gSmoothLoadBarParam.cur + (speed >> 4);
        gSmoothLoadBarParam.cur = quotient;
        gSmoothLoadBarParam.speed = speed;
    } else {
        gSmoothLoadBarParam.cur = quotient;
        gSmoothLoadBarParam.speed = 0;
    }
    done = (f32)FloatToInt((f32)quotient) / 1024.0f;
    done = CLAMP(done, 0.0f, 1.0f);
    FE_FillRect(65, 55, 50, 136, 293, 377, 310, 0);
    t = CLAMP(1.2f * done, 0.0f, 1.0f);
    r = 30.0f * (1.0f - t) + 160.0f * t;
    g = 60.0f * (1.0f - t) + 160.0f * t;
    b = 180.0f * (1.0f - t) + 260.0f * t;
    FE_FillRect(r, g, b, 136, 293,
                (s32)(241.0f * done) + 136, 310, -257);
}

void FE_InitLoadingScreen(void)
{
    s32 size;
    void *file;
    PR_Corners corners;
    Vec4 color;
    s32 i;

    gSmoothLoadBarParam.cur = 0;
    gSmoothLoadBarParam.speed = 4;
    FE_SetupBackground(-1);
    file = File_ReadFile(FE_FindLoadingScreen(), &size);
    if (!file) {
        gCurBackgroundPic = NULL;
        RE_vClearCurrentFrameBuffer(1, 0);
        RE_vSetFieldMode();
        return;
    }
    gCurBackgroundPic = PI_spDecodePictureAndLoadIntoVRAM(file, size);
    Circular_MemFreeFunc(file);
    RE_vClearCurrentFrameBuffer(1, 0);
    RE_vSetFieldMode();
    PR_SetCorners(&corners, 0.0f, 0.0f, 1.0f, 1.0f);
    Vec_SetXYZ(&color, 0.0f, 0.0f, 0.0f);
    for (i = 0; i < 30; i++) {
        DL_vClearCurrentBuffer();
        DS_vClearCurrentBuffer();
        PR_vClearCurrentBuffer();
        FE_HandleET_TrackLoading();
        FE_DrawProgressBar(0);
        DS_SetAlpha(ALPHA_ABCD(1, 2, 0, 2));
        DS_SetPrimMode(PRMODE_ABE);
        DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
        DS_vAddChangingStates();
        DS_FlushStates();
        color.x = 0.0f;
        color.y = 0.0f;
        color.z = 0.0f;
        color.w = 1.0f / 30.0f * (0.5f * (f32)FloatToInt((f32)i));
        PR_SetColor(&color);
        PR_vAddPrimsToDisplayList(PRIM_SPRITES, corners.v, NULL, NULL, 2);
        Displ_WaitVBL();
        DL_vDisplayAllDisplayLists();
        DL_vWaitForEndOfDrawing();
    }
    if (!gInFrontEnd) {
        FE_SetupBackground(-1);
    }
}

void FE_PresentIntro(void)
{
    char path[0x100];
    s32 size;
    void *file;
    PR_Corners corners;
    Vec4 color;
    s32 i;

    FE_SetupBackground(-1);
    VI_vInitModule();
    RE_vInitDisplayStatesForFieldMode();
    RE_vClearCurrentFrameBuffer(0, 0);
    strcpy(path, "\\DATA\\");
    strcat(path, "OPENING\\");
    strcat(path, "EAGAMES.FLM");
#ifdef VERSION_RELEASE
    VI_vFadeToBlackAndStreamFullScreenVideoSequence(path, NULL, NULL, 0);
#else
    VI_vFadeToBlackAndStreamFullScreenVideoSequence(path, PV_boVideoSequenceCallback, NULL, 0);
#endif
    VI_vCloseModule();
    strcpy(path, "\\DATA\\");
    strcat(path, "OPENING\\");
    strcat(path, "SPLASH1.LSC");
    file = File_ReadFile(path, &size);
    if (file) {
        gCurBackgroundPic = PI_spDecodePictureAndLoadIntoVRAM(file, size);
        Circular_MemFreeFunc(file);
    } else {
        gCurBackgroundPic = NULL;
    }
    PR_SetCorners(&corners, 0.0f, 0.0f, 1.0f, 1.0f);
    Vec_SetXYZ(&color, 0.0f, 0.0f, 0.0f);
    for (i = 0; i < 310; i++) {
        FE_SwapAllBuffers();
#ifdef VERSION_RELEASE
        {
            f32 green = 0.0f;

            FE_ClearScreen(0.0f, green, 0.0f);
        }
#else
        FE_ClearScreen(0.0f, 0.0f, 0.0f);
#endif
        if (gCurBackgroundPic) {
            FE_RenderBackground(0x800);
        }
        DS_SetAlpha(ALPHA_ABCD(1, 2, 0, 2));
        DS_SetPrimMode(PRMODE_ABE);
        DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_ALWAYS));
        DS_vAddChangingStates();
        DS_FlushStates();
        color.x = 0.0f;
        color.y = 0.0f;
        color.z = 0.0f;
        color.w = i < 20 ? 0.05f * (0.5f * (f32)FloatToInt((f32)i)) : 0.5f;
        PR_SetColor(&color);
        PR_vAddPrimsToDisplayList(PRIM_SPRITES, corners.v, NULL, NULL, 2);
        Displ_SwapScreens();
        DL_vDisplayAllDisplayLists();
    }
    VI_vInitModule();
    strcpy(path, "\\DATA\\");
    strcat(path, "OPENING\\");
    strcat(path, "INTRO.FLM");
#ifdef VERSION_RELEASE
    VI_vFadeToBlackAndStreamFullScreenVideoSequence(path, PV_boVideoSequenceCallback, NULL, 2);
#else
    VI_vFadeToBlackAndStreamFullScreenVideoSequence(path, PV_boVideoSequenceCallback, NULL, 1);
#endif
    VI_vCloseModule();
    FE_SetupBackground(-1);
}

void FE_FrontEndLoop(void)
{
    u32 start;
    u32 now;

#ifndef VERSION_RELEASE
    CO_vClearCommandDataOBJCNT();
#endif
    {
        f32 red = 0.0f;

        FE_ClearScreen(red, 0.0f, 0.0f);
    }
    Input_Update();
    FE_Cycle();
#ifndef VERSION_RELEASE
    CO_vManage();
#endif
    Stream_Progress();
    start = ReadCount();
    DL_vWaitForEndOfDrawing();
#ifndef VERSION_RELEASE
    LLVU1_ReadAndResetCollectDataCounter();
#endif
    Displ_SwapScreens();
#ifndef VERSION_RELEASE
    PR_vSetCurrentViewport(0, 0, 512, 448);
    CO_vAddAllToDisplayList();
#endif
    RB_vGameLoopReadHiResCounters();
    now = ReadCount();
    if (start < now) {
        start = now - start;
    } else {
        start = ~(start - now) + 1;
    }
    gTimingOfDMAtoVIF1.waitTime = start;
    if (now - gTimingOfDMAtoVIF1.lastSwap > 0) {
        gTimingOfDMAtoVIF1.frameTime = now - gTimingOfDMAtoVIF1.lastSwap;
    } else {
        gTimingOfDMAtoVIF1.frameTime = ~(gTimingOfDMAtoVIF1.lastSwap - now) + 1;
    }
    gTimingOfDMAtoVIF1.lastSwap = now;
    DL_vDisplayAllDisplayLists();
}

STATIC void FE_Cycle(void)
{
    char text1[0x80];
    char text2[0x80];
    u8 asking;
    s32 player;
    s32 n;
    s32 x;
    s32 y;
    s32 i;

    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    gCurrentGlowDefsThisFrame = &gGlowDefsThisFrame;
    gCurrentGlowDefsThisFrame->count = 0;
    if (gFETransitionActive) {
        if (gFETransitionLevel < 0x100) {
            gFETransitionLevel += FloatToInt((f32)gSimuTickLastFrameDuration);
            if (gFETransitionLevel >= 0x100) {
                gFETransitionLevel = 0x100;
                if (gFETransitionActive == -1) {
                    pFEndData->leaving = 1;
                }
            }
        } else if (pFEndData->next != -1) {
            if (pFEndData->next == 0) {
                pFEndData->screen = pFEndData->prevScreen;
                pFEndData->prevScreen = -1;
            } else {
                pFEndData->prevScreen = pFEndData->screen;
                pFEndData->screen = pFEndData->next;
            }
            pFEndData->next = -1;
            pFEndData->entering = 1;
            pFEndData->prevSel = 0;
            pFEndData->sel = 0;
            gFETransitionActive = 1;
            gFETransitionLevel = 0;
        } else {
            gFETransitionActive = 0;
        }
    }
    asking = gFEData.askToSave &&
             ((pFEndData->screen == FE_SCREEN_MAIN && !gFEData.saveAccepted) || pFEndData->next == FE_SCREEN_MAIN || pFEndData->next == FE_SCREEN_ABOUT_EA);
    if (asking) {
        if (gFEData.askToSave == 1) {
            gFEData.askToSave = pFEndData->next;
            gFEData.answer = 0;
        }
        pFEndData->next = -1;
        gFETransitionActive = 1;
        gFETransitionLevel = 0x100;
    }
    switch (pFEndData->screen) {
    case FE_SCREEN_MAIN:
        FE_HandleET_MainOptions();
        break;
    case FE_SCREEN_RACE_SELECT:
        FE_HandleET_RaceSelect();
        break;
    case FE_SCREEN_RACE_OPTIONS:
        FE_HandleET_RaceOptions();
        break;
    case FE_SCREEN_GAME_OPTIONS:
        FE_HandleET_GameOptions();
        break;
    case FE_SCREEN_AUDIO_OPTIONS:
        FE_HandleET_AudioOptions();
        break;
    case FE_SCREEN_PASSWORD:
        FE_HandleET_Password();
        break;
    case FE_SCREEN_MEMORY_CARD:
        FE_HandleET_MemoryCard();
        break;
    case FE_SCREEN_HALL_OF_CHAMPS:
        FE_HandleET_HallOfChamps();
        break;
    case FE_SCREEN_HALL_SCORES:
        FE_HandleET_HallScores();
        break;
    case FE_SCREEN_CONTROLLER:
        FE_HandleET_Controller();
        break;
    case FE_SCREEN_SET_NAME:
        FE_HandleET_SetName();
        break;
    case FE_SCREEN_CAR_SELECT:
        FE_HandleET_CarSelect();
        break;
    case FE_SCREEN_TRACK_SELECT:
        FE_HandleET_TrackSelect();
        break;
    case FE_SCREEN_PLAYER_STATS:
        FE_HandleET_PlayerStats();
        break;
    case FE_SCREEN_TRACK_SCORES:
        FE_HandleET_TrackScores();
        break;
    case FE_SCREEN_CHAMP_SCORES:
        FE_HandleET_ChampScores();
        break;
    case FE_SCREEN_CHAMP_AWARDS:
        FE_HandleET_ChampAwards();
        break;
    case FE_SCREEN_FEATURES_UNLOCKED:
        FE_HandleET_FeaturesUnlocked();
        break;
    case FE_SCREEN_ABOUT_EA:
        FE_HandleET_AboutEA();
        break;
    case FE_SCREEN_START_RACE:
        for (i = 0; i < 8; i++) {
            gFEData.standings[i].place = 0;
            gFEData.standings[i].time = 0;
            gFEData.standings[i].bestLap = 0;
        }
        gGameStatus = 11;
#ifdef VERSION_RELEASE
        if (pFEndData->musicFade) {
            UAudio_SetMusicVolume(gFEData.volume[2]);
            pFEndData->musicFade = 0;
        }
#endif
        break;
    case FE_SCREEN_TRACK_LOADING:
        FE_HandleET_TrackLoading();
        break;
    }
    if (pFEndData->demoTimer > 36000) {
        s32 turn = gFEData.demoTurn;
        s32 next = turn + 1;

        gFEData.demoTurn = next < 0 ? next + 4 : (next >= 4 ? turn - 3 : next);
        pFEndData->demoTimer = 0;
        /*
         * PROBABLE BUG (release and prototype): This test is always true, because the calculation above keeps
         * demoTurn between 0 and 3. Thus the code below, which plays the intro film when nobody uses the menu, never
         * operates.
         */
        if (gFEData.demoTurn < 4) {
            FE_PrepareRace(1);
            pFEndData->next = FE_SCREEN_START_RACE;
        } else {
            pFEndData->demoTimer = 0;
            pFEndData->movie = -2;
            pFEndData->next = FE_SCREEN_ABOUT_EA;
        }
        goto leave;
    }
    if (pFEndData->entering) {
        pFEndData->entering = 0;
    }
    if (pFEndData->leaving) {
        FE_CloseImageSlots(0);
        pFEndData->leaving = 0;
        pFEndData->demoTimer = 0;
    }
    if (asking) {
        gFETransitionActive = 0;
        pFEndData->next = gFEData.askToSave;
        FE_GrabInputs();
#ifdef VERSION_RELEASE
        if (pFEndData->screen == FE_SCREEN_CHAMP_AWARDS) {
            player = pFEndData->question == 1 ? 0 : -1;
            i = FE_RenderQuestion(0, 112, FE_FindTextRes(4004), &gFEData.answer, player);
        } else
#endif
        {
            player = gFEData.numPlayers == 1 ? 0 : -1;
            i = FE_RenderQuestion(0, 112, FE_FindTextRes(4004), &gFEData.answer, player);
        }
        FE_ReleaseInputs();
        if (i != -1) {
            if (i) {
                pFEndData->saveNow = 1;
                pFEndData->next = FE_SCREEN_MEMORY_CARD;
                if (pFEndData->screen == FE_SCREEN_MAIN) {
                    gFEData.askToSave = FE_SCREEN_MAIN;
                    gFEData.saveAccepted = 1;
                }
            } else {
                gFEData.askToSave = 0;
                gFEData.saveAccepted = 0;
            }
        }
    } else if (pFEndData->next != -1 && !gFETransitionActive) {
        if (pFEndData->next == 0 && pFEndData->prevScreen == -1) {
            pFEndData->next = -1;
        } else {
            if (!(pFEndData->screen == FE_SCREEN_PASSWORD && pFEndData->next == 0 && pFEndData->question) &&
                !(pFEndData->screen == FE_SCREEN_MAIN && pFEndData->next == FE_SCREEN_MEMORY_CARD)) {
                UAudio_AddCockpitSound(0x48, -1);
            }
leave:
            gFETransitionActive = -1;
            gFETransitionLevel = 0;
            pFEndData->infoTime = -0x1000;
            pFEndData->unk_0CE = 1;
        }
    } else if (pFEndData->sel != pFEndData->prevSel) {
        pFEndData->prevSel = pFEndData->sel;
        UAudio_AddCockpitSound(0x46, -1);
    }
    if (pFEndData->changed) {
        pFEndData->changed = 0;
        UAudio_AddCockpitSound(0x47, -1);
    }
    if (pFEndData->slideX > 0) {
        pFEndData->slideX -= gSimuTickLastFrameDuration * 2;
        if (pFEndData->slideX < 0) {
            pFEndData->slideX = 0;
        }
    }
    if (pFEndData->infoTime < 0x400) {
        pFEndData->infoTime += gSimuTickLastFrameDuration * 5;
        if (pFEndData->infoTime > 0x400) {
            pFEndData->infoTime = 0x400;
        }
    }
    pFEndData->padMissing = 0;
    if (pFEndData->screen != FE_SCREEN_CONTROLLER) {
        if (pFEndData->screen != FE_SCREEN_CHAMP_AWARDS) {
            n = gFEData.numPlayers;
        } else {
            n = pFEndData->question;
        }
        if (pFEndData->screen >= FE_SCREEN_HALL_OF_CHAMPS) {
            x = 254;
            y = 190;
        } else {
            x = 150;
            y = 85;
        }
        if (n > 0 && Input_GetPadType(0) < 2 && pFEndData->screen != FE_SCREEN_TRACK_LOADING &&
            !(n == 2 && pFEndData->savedNumPlayers == 2 && pFEndData->screen == FE_SCREEN_CAR_SELECT)) {
            /*
             * BUG (release and prototype): This test for an unsupported controller is always false, because
             * Input_GetPadType returns an unsigned byte. The type of an unsupported controller is 1, not -1. Thus the
             * game shows "No controller" when an unsupported controller is connected. The same test for controller 2
             * below has the same fault.
             */
            sprintf(text1, "%s1", FE_FindTextRes((Input_GetPadType(0) == -1 ? 1 : 0) + 4002));
            FE_DecorateString(1, text1, x, y);
        }
        if (n == 2 && Input_GetPadType(1) < 2 && pFEndData->screen != FE_SCREEN_MAIN && pFEndData->screen != FE_SCREEN_ABOUT_EA &&
            pFEndData->screen != FE_SCREEN_GAME_OPTIONS && pFEndData->screen != FE_SCREEN_PASSWORD && pFEndData->screen != FE_SCREEN_AUDIO_OPTIONS &&
            pFEndData->screen != FE_SCREEN_MEMORY_CARD && pFEndData->screen != FE_SCREEN_PLAYER_STATS && pFEndData->screen != FE_SCREEN_TRACK_LOADING &&
            pFEndData->screen != FE_SCREEN_HALL_OF_CHAMPS && pFEndData->screen != FE_SCREEN_HALL_SCORES) {
            if (!(pFEndData->savedNumPlayers == 2 && pFEndData->screen == FE_SCREEN_CAR_SELECT)) {
                sprintf(text2, "%s2", FE_FindTextRes((Input_GetPadType(1) == -1 ? 1 : 0) + 4002));
                FE_DecorateString(1, text2, x, y + 36);
            }
            pFEndData->padMissing = 1;
        }
    }
    pFEndData->idleTime += gSimuTickLastFrameDuration;
    if (pFEndData->screen == FE_SCREEN_MAIN) {
        pFEndData->demoTimer += gSimuTickLastFrameDuration;
    }
    FO_vAddAllToMainDisplayList();
#ifdef VERSION_RELEASE
    if (pFEndData->musicFade) {
        s32 volume;

        if (pFEndData->musicFade == 1) {
            pFEndData->musicFadeTime++;
            volume = gFEData.volume[2] * (pFEndData->musicFadeTime / 120.0f);
            if (volume <= 0) {
                volume = 1;
            }
            UAudio_SetMusicVolume(volume);
            if (pFEndData->musicFadeTime == 120) {
                pFEndData->musicFade = 0;
            }
        } else {
            pFEndData->musicFadeTime--;
            UAudio_SetMusicVolume(gFEData.volume[2] * (pFEndData->musicFadeTime / 120.0f));
            if (pFEndData->musicFadeTime == 0) {
                if (Stream_IsMusicActive()) {
                    UAudio_StopStreamingMusic(0);
                }
                pFEndData->musicFade = 0;
            }
        }
    }
#endif
    if (gFETransitionActive) {
        DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
        PR_vSetCurrentViewport(0, 0, 512, 448);
        DS_vAddChangingStates();
        DS_FlushStates();
        FE_FillRect(0, 0, 0, 0, 0, 512, 448,
                    gFETransitionActive < 0 ? -CLAMP(gFETransitionLevel, 1, 256) : CLAMP(gFETransitionLevel, 1, 256) - 257);
    }
    feCounter++;
}

void FE_PrepData(void)
{
    s32 i, j;
    u8 state;

    for (i = 0; i < 31; i++) {
        pButtonHelp[i] = FE_FindTextRes(3000 + i);
    }
    for (i = 0; i < 7; i++) {
        FE_ConfigMenuItem(&pFEndData->mainMenu[i], &pMenuData_MainOptions[i], 72, i * 32 + 144);
    }
    for (i = 0; i < 5; i++) {
        FE_ConfigMenuItem(&pFEndData->raceMenu1[i], &pMenuData_RaceSelect1[i], 72, i * 32 + 171);
    }
    for (i = 0; i < 5; i++) {
        FE_ConfigMenuItem(&pFEndData->raceMenu2[i], &pMenuData_RaceSelect2[i], 72, i * 32 + 186);
    }
    for (i = 0; i < 3; i++) {
        FE_ConfigMenuItem(&pFEndData->raceOptions1[i], &pMenuData_RaceOptions1[i], 72, i * 32 + 195);
    }
    for (i = 0; i < 4; i++) {
        FE_ConfigMenuItem(&pFEndData->raceOptions2[i], &pMenuData_RaceOptions2[i], 72, i * 32 + 185);
    }
    for (i = 0; i < 6; i++) {
        FE_ConfigMenuItem(&pFEndData->gameMenu[i], &pMenuData_GameOptions[i], 72, i * 32 + 158);
    }
    for (i = 0; i < 6; i++) {
        FE_ConfigMenuItem(&pFEndData->audioMenu[i], &pMenuData_AudioOptions[i], 72, i * 32 + 167);
    }
    for (i = 0; i < 3; i++) {
        FE_ConfigMenuItem(&pFEndData->memCardMenu[i], &pMenuData_MemoryCard[i], 85, i * 32 + 140);
    }
    for (i = 0; i < 3; i++) {
        FE_ConfigMenuItem(&pFEndData->aboutMenu[i], &pMenuData_AboutEA[i], 80, i * 32 + 140);
    }
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 2; j++) {
            pTrackName[i][j] = FE_FindTextRes(i * 10 + 5001 + j);
        }
    }
    for (i = 0; i < 5; i++) {
        pLevelOfDifficulty[i] = FE_FindTextRes(122 + i);
    }
    for (i = 0; i < 2; i++) {
        pPowerUps[i] = FE_FindTextRes(132 + i);
    }
    for (i = 0; i < 1; i++) {
        pRaceType1_Single[i] = FE_FindTextRes(203 + i);
    }
    for (i = 0; i < 1; i++) {
        pRaceType1_Champ[i] = FE_FindTextRes(214 + i);
    }
    for (i = 0; i < 2; i++) {
        pRaceType2_Single[i] = FE_FindTextRes(304 + i);
    }
    for (i = 0; i < 2; i++) {
        pRaceType2_Champ[i] = FE_FindTextRes(314 + i);
    }
    for (i = 0; i < 2; i++) {
        pSetName[i] = FE_FindTextRes(612 + i);
    }
    for (i = 0; i < 2; i++) {
        pLoadSave[i] = FE_FindTextRes(622 + i);
    }
    for (i = 0; i < 2; i++) {
        pClear[i] = FE_FindTextRes(632 + i);
    }
    for (i = 0; i < 2; i++) {
        pMirror[i] = FE_FindTextRes(642 + i);
    }
    for (i = 0; i < 4; i++) {
        pVoiceFrequency[i] = FE_FindTextRes(742 + i);
    }
    for (i = 0; i < 3; i++) {
        pSoundMode[i] = FE_FindTextRes(752 + i);
    }
    for (i = 0; i < 3; i++) {
        pAwardType[i] = FE_FindTextRes(2605 + i);
    }
    pFEndData->screen = FE_SCREEN_TRACK_LOADING;
    pFEndData->prevScreen = -1;
    pFEndData->locksChecked = 0;
    state = gFEData.state;
    if (state == 0) {
        gFEData.clear = 0;
        gFEData.loadSave = 0;
        gFEData.setName = 0;
        gFEData.lookBack = 1;
        gFEData.difficulty = 0;
        gFEData.powerUps = 1;
        gFEData.grandChampion = 0;
        gFEData.hudDetail[0] = 2;
        gFEData.camera[0] = 3;
        for (i = 0; i < 2; i++) {
            gFEData.playerCar[i] = FE_DEFAULT_CAR;
            gFEData.playerSkin[i] = 0;
            gFEData.teammateCar[i] = FE_DEFAULT_CAR;
            gFEData.teammateSkin[i] = 0;
            gFEData.champRace[i] = 0;
            gFEData.singleRace[i] = 0;
            gFEData.controllerType[i] = -1;
            gFEData.controllerConfig[i] = 0;
            gFEData.vibration[i] = 1;
            gFEData.names[i].set = 0;
            gFEData.names[i].name[0] = 0;
#ifdef VERSION_RELEASE
            gFEData.hudDetail[i + 1] = 2;
#else
            gFEData.hudDetail[i + 1] = 1;
#endif
            gFEData.camera[i + 1] = 3;
        }
        for (i = 0; i < 7; i++) {
            gFEData.rivalCar[i] = FE_DEFAULT_CAR;
            gFEData.rivalSkin[i] = 0;
        }
        gFEData.locale = 0;
        gFEData.track = 0;
        gFEData.cup = 0;
        gFEData.shownTrack[0] = 0;
        gFEData.shownTrack[1] = 0;
        gFEData.raceLocale = 0;
        gFEData.raceTrack = 0;
        gFEData.stuntLocale = 0;
        gFEData.stuntTrack = 0;
        gFEData.hallCup = 0;
        gFEData.hallTable = 0;
        gFEData.volume[2] = UAudio_GetMusicVolume();
        gFEData.volume[0] = UAudio_GetSfxVolume();
        gFEData.volume[3] = UAudio_GetAnnouncerVolume();
        gFEData.volume[1] = UAudio_GetEngineVolume();
        gFEData.soundMode = UAudio_GetMode();
        gFEData.voiceFrequency = 1;
        gFEData.raceOptions1[FE_OPTION1_VEHICLES] = 8;
        gFEData.raceOptions1[FE_OPTION1_LAPS] = 3;
        gFEData.raceOptions1[FE_OPTION1_SELECT_OPPONENTS] = 0;
        gFEData.raceOptions2[FE_OPTION2_VEHICLES] = 8;
        gFEData.raceOptions2[FE_OPTION2_TEAMS] = 4;
        gFEData.raceOptions2[FE_OPTION2_LAPS] = 3;
        gFEData.raceOptions2[FE_OPTION2_SELECT_OPPONENTS] = 0;
        for (i = 0; i < 36; i++) {
            gFEData.locks.s.cars[i][0] = i < 11 ? 1 : 0;
            gFEData.locks.s.cars[i][1] = 0;
            gFEData.locks.s.cars[i][2] = 0;
        }
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 2; j++) {
                gFEData.locks.s.tracks[i][j] = 0;
            }
        }
        for (i = 0; i < 13; i++) {
            gFEData.locks.s.cups[i].open = 0;
#ifdef VERSION_RELEASE
            for (j = 0; j < 3; j++) {
                gFEData.locks.s.cups[i].group[j] = pCupLayout[i][j].group;
                gFEData.locks.s.cups[i].track[j] = pCupLayout[i][j].track;
            }
#else
            for (; i < 3; i++) {
                gFEData.locks.s.cups[i].group[0] = pCupLayout[i][0].group;
                gFEData.locks.s.cups[i].track[0] = pCupLayout[i][0].track;
            }
#endif
        }
        gFEData.locks.s.cups[0].open = 1;
        gFEData.locks.s.tracks[pCupLayout[0][0].group][pCupLayout[0][0].track - 1] = 1;
        gFEData.locks.s.tracks[pCupLayout[0][1].group][pCupLayout[0][1].track - 1] = 1;
        gFEData.locks.s.tracks[pCupLayout[0][2].group][pCupLayout[0][2].track - 1] = 1;
#ifdef VERSION_RELEASE
        FE_ClearRecords(-1, 1);
#else
        FE_ClearRecords(-1);
#endif
        gGlobalsBuffer->easterEggs = 0;
        pFEndData->next = FE_SCREEN_MAIN;
reset:
        gFEData.demoTurn = 0;
        gFEData.demo = 0;
        gFEData.controlsPending = 1;
        gFEData.askToSave = 0;
        gFEData.state = 1;
    } else if (state == 1) {
        gFEData.volume[2] = UAudio_GetMusicVolume();
        gFEData.volume[0] = UAudio_GetSfxVolume();
        gFEData.volume[3] = UAudio_GetAnnouncerVolume();
        gFEData.volume[1] = UAudio_GetEngineVolume();
        gFEData.soundMode = UAudio_GetMode();
        gFEData.voiceFrequency = gGlobalsBuffer->voiceFrequency + 1;
        if (!gFEData.demo) {
            pFEndData->next = FE_CheckEventStatus();
        } else {
            gFEData.demo = 0;
            pFEndData->next = FE_SCREEN_MAIN;
        }
    } else {
        pFEndData->next = FE_SCREEN_MAIN;
        goto reset;
    }
    pFEndData->buttonDown[1] = 0;
    pFEndData->buttonDown[0] = 0;
    pFEndData->camera[0] = Camera_Create(-1);
    pFEndData->camera[1] = Camera_Create(-1);
    gFEData.slot = -1;
    gFEData.knob = 1.0f;
    gFEData.saveAccepted = 0;
    feCounter = 0;
    pFEndData->unlockText = NULL;
#ifdef VERSION_RELEASE
    pFEndData->musicFade = 0;
#endif
    pFEndData->background = 255;
    i = Misc_Rand2() & 3;
    if (i) {
        pFEndData->mainBackground = i + 19;
    } else {
        pFEndData->mainBackground = 0;
    }
    pFEndData->entering = 1;
    pFEndData->leaving = 0;
    pFEndData->changed = 0;
    pFEndData->prevSel = 0;
    pFEndData->sel = 0;
#ifdef VERSION_RELEASE
    if (gFEData.unk_234) {
        pFEndData->mainMenu[1].selected = 1;
        gFEData.unk_234 = 0;
    }
#endif
    gFETransitionActive = -1;
    gFETransitionLevel = 0x100;
    pFEndData->slideX = 0;
    pFEndData->infoTime = -0x1000;
    pFEndData->unk_0CE = 1;
    pFEndData->unk_974 = 0;
    pFEndData->unk_970 = 0;
    pFEndData->loopSound = -1;
    pFEndData->unk_0D0 = 0;
    pFEndData->angle = 0;
    pFEndData->inputTime[0] = pFEndData->inputTime[1] = gSimuTick;
    pFEndData->demoTimer = 0;
    pFEndData->idleTime = 0;
    pFEndData->questionOpen = 0;
    pFEndData->saveNow = 0;
    pFEndData->movie = 0;
    pFEndData->padMissing = 0;
    gFEndVRAMLoc = 0;
    for (i = 0; i < 3; i++) {
        pFEndData->slots[i].state = 0;
        pFEndData->slots[i].loaded = 0;
        pFEndData->slots[i].time = 0;
        pFEndData->slots[i].res = NULL;
        pFEndData->slots[i].vehicle = NULL;
    }
    for (i = 0; i < 2; i++) {
        pFEndData->vehicles[i] = 0;
        pFEndData->inputTime[i] = gSimuTick;
    }
    pFEndData->model = Circular_MemAllocFunc(0x90, 2, 0);
    pFEndData->splineMap = Circular_MemAllocFunc(0x90, 2, 0);
    for (j = 0; j < 3; j++) {
        for (i = 0; i < 36; i++) {
            pFEndData->carPictures[i][j].unk_00 = pDriverID[i].id * 3 + j;
            pFEndData->carPictures[i][j].file = pDriverID[i].id * 3 + j;
            pFEndData->carPictures[i][j].id = i * 3 + j;
        }
    }
    for (j = 0; j < 8; j++) {
        for (i = 0; i < 2; i++) {
            pFEndData->trackNames[j][i].name = pTrackName[j][i];
            pFEndData->trackNames[j][i].location = pTrackLocation[j][i];
            pFEndData->trackNames[j][i].group = j;
            pFEndData->trackNames[j][i].unk_0A = -1;
            pFEndData->trackNames[j][i].unk_0C = j * 3 + 1000 + (i - 1);
            pFEndData->trackNames[j][i].unk_0E = j * 4 + i;
        }
    }
    FE_SetupTXFImage(0, 0, 1, 10, 32, 32, 32, 32);
    FE_SetupTXFImage(64, 0, 1, 11, 16, 16, 6, 6);
    FE_SetupTXFImage(96, 16, 1, 12, 16, 16, 12, 12);
    FE_SetupTXFImage(64, 32, 1, 13, 64, 32, 44, 32);
    FE_SetupTXFImage(64, 64, 1, 14, 64, 32, 45, 32);
    FE_SetupTXFImage(80, 0, 1, 15, 16, 16, 5, 6);
    FE_SetupTXFImage(64, 16, 1, 16, 16, 16, 6, 5);
    FE_SetupTXFImage(80, 16, 1, 17, 16, 16, 5, 9);
    FE_SetupTXFImage(96, 0, 1, 18, 16, 16, 10, 5);
    FE_SetupTXFImage(112, 0, 1, 19, 16, 16, 5, 5);
    FE_SetupTXFImage(128, 0, 1, 20, 16, 16, 16, 9);
    FE_SetupTXFImage(112, 16, 1, 21, 16, 16, 4, 4);
    FE_SetupTXFImage(128, 16, 1, 22, 16, 16, 4, 4);
    for (i = 0; i < 10; i++) {
        FE_SetupTXFImage(gFontImg[i].x, gFontImg[i].y, gFontImg[i].group, gFontImg[i].slot, gFontImg[i].w, gFontImg[i].h,
                         gFontImg[i].drawW, gFontImg[i].drawH);
    }
    SH_gspCurrentShadowMgr->unk_4FC = 0.4f;
    SH_gspCurrentShadowMgr->unk_50C = 0;
    SH_gspCurrentShadowMgr->displayList = 0;
    fUserDefinedProgressiveTranslucency_g = 0.5f;
    boUseUserDefinedProgressiveTranslucency_g = 1;
    gGameStatus = 4;
}

s32 FE_CheckEventStatus(void)
{
    s32 record[2];
    s32 player;
    s32 k;
    s32 i;
    s32 lap[2];
    s32 n;

    if (pFEndData->screen == FE_SCREEN_CHAMP_SCORES) {
        if (gFEData.race < gFEData.numRaces) {
            FE_PrepareRace(0);
            return FE_SCREEN_START_RACE;
        }
        pFEndData->numAwards = 0;
        if (gFEData.teamRace) {
            for (n = 0; n < gFEData.numPlayers; n++) {
                if (gFEData.numPlayers == 1) {
                    player = FE_FindPlayer(0);
                } else {
                    if (n && pFEndData->teams[FE_FindPlayer(-1)][2] == pFEndData->teams[FE_FindPlayer(-2)][2]) {
                        break;
                    }
                    if (pFEndData->teams[FE_FindPlayer(-1)][2] >= pFEndData->teams[FE_FindPlayer(-2)][2]) {
                        player = n ? FE_FindPlayer(0) : FE_FindPlayer(1);
                    } else {
                        if (n) {
                            player = FE_FindPlayer(1);
                        } else {
                            player = FE_FindPlayer(0);
                        }
                    }
                }
                for (i = 0; i < 8; i++) {
                    if (i != player && gCarSetup.cars[i].team == gCarSetup.cars[player].team) {
                        break;
                    }
                }
                pFEndData->awards[n].twoPlayers = 1;
                FE_SetChampName(pFEndData->awards[n].name1, &gCarSetup.cars[i]);
                pFEndData->awards[n].car1 = gCarSetup.cars[i].carType;
                pFEndData->awards[n].skin1 = gCarSetup.cars[i].level;
                FE_SetChampName(pFEndData->awards[n].name2, &gCarSetup.cars[player]);
                pFEndData->awards[n].car2 = gCarSetup.cars[player].carType;
                pFEndData->awards[n].skin2 = gCarSetup.cars[player].level;
                /*
                 * FIXED BUG (prototype only): The prototype does not have this test. Thus a team in fourth and last
                 * place also gets the award screen, which reads after the end of pAwardType. This team can also go
                 * into the table of champions. The release gives awards only to the first three teams.
                 */
#ifdef VERSION_RELEASE
                if (pFEndData->teams[FE_FindPlayer(-(gCarSetup.cars[player].player + 1))][2] >= 3) {
                    continue;
                }
#endif
                pFEndData->awards[n].award = pFEndData->teams[FE_FindPlayer(-(gCarSetup.cars[player].player + 1))][2];
                pFEndData->awards[n].time = gFEData.standings[player].totalTime + gFEData.standings[i].totalTime;
                pFEndData->awards[n].racer = gCarSetup.cars[i].player != -1 ? -1 : gCarSetup.cars[player].player;
                pFEndData->numAwards++;
            }
        } else {
            for (i = 0; i < gFEData.numPlayers; i++) {
                if (gFEData.numPlayers == 1 ||
                    gFEData.standings[FE_FindPlayer(1)].place > gFEData.standings[FE_FindPlayer(0)].place) {
                    player = i ? FE_FindPlayer(1) : FE_FindPlayer(0);
                } else {
                    player = i ? FE_FindPlayer(0) : FE_FindPlayer(1);
                }
                if (gFEData.standings[player].place >= 3) {
                    break;
                }
                pFEndData->awards[i].twoPlayers = 0;
                FE_SetChampName(pFEndData->awards[i].name1, &gCarSetup.cars[player]);
                pFEndData->awards[i].car1 = gCarSetup.cars[player].carType;
                pFEndData->awards[i].skin1 = gCarSetup.cars[player].level;
                pFEndData->awards[i].award = gFEData.standings[player].place;
                pFEndData->awards[i].time = gFEData.standings[player].totalTime;
                pFEndData->awards[i].racer = gCarSetup.cars[player].player;
                pFEndData->numAwards++;
            }
        }
        if (pFEndData->numAwards) {
            gFEData.askToSave = 1;
            return FE_SCREEN_CHAMP_AWARDS;
        }
        if (FE_CheckLockingStatus()) {
            return FE_SCREEN_FEATURES_UNLOCKED;
        }
        goto menu;
    } else if (pFEndData->screen == FE_SCREEN_TRACK_LOADING) {
        if (gPrevEndStatus != 11) {
            if (FE_CheckLockingStatus()) {
                return FE_SCREEN_FEATURES_UNLOCKED;
            }
        } else {
            return FE_SCREEN_PLAYER_STATS;
        }
        goto menu;
    } else if (pFEndData->screen == FE_SCREEN_PLAYER_STATS) {
        if (gPrevEndStatus != 11) {
            if (FE_CheckLockingStatus()) {
                return FE_SCREEN_FEATURES_UNLOCKED;
            }
        } else {
            if (gFEData.stuntChallenge) {
                gFEData.names[0].record = record[0] = gFEData.names[1].record = record[1] = -1;
                for (n = 0; n < gFEData.numPlayers; n++) {
                    player = FE_FindPlayer(n);
                    if (gFEData.standings[player].place && gRaceStats[n].score > 0) {
                        for (k = 9; k >= 0; k--) {
                            if (gRaceStats[n].score > gFEData.stuntRecords[gFEData.locale][gFEData.track][k].score) {
                                record[n] = k;
                            }
                        }
                        if (record[n] >= 0) {
                            if (n == 1) {
                                if (record[0] == 9) {
                                    record[0] = -1;
                                } else if (record[0] >= record[1]) {
                                    record[0]++;
                                }
                            }
                            for (k = 9; k > record[n]; k--) {
                                gFEData.stuntRecords[gFEData.locale][gFEData.track][k] =
                                    gFEData.stuntRecords[gFEData.locale][gFEData.track][k - 1];
                            }
                            strcpy(gFEData.stuntRecords[gFEData.locale][gFEData.track][record[n]].name, gFEData.names[n].name);
                            gFEData.stuntRecords[gFEData.locale][gFEData.track][record[n]].time = gFEData.standings[player].time;
                            gFEData.stuntRecords[gFEData.locale][gFEData.track][record[n]].score = gRaceStats[n].score;
                        }
                    }
                }
                gFEData.names[0].record = record[0];
                gFEData.names[1].record = record[1];
                if (gFEData.names[0].record >= 0 || gFEData.names[1].record >= 0) {
                    gFEData.askToSave = 1;
                    pFEndData->numNames = (gFEData.names[0].record >= 0) + (gFEData.names[1].record >= 0);
                    if (gFEData.names[0].record == -1) {
                        pFEndData->player[0] = 1;
                        pFEndData->player[1] = 0;
                    } else {
                        pFEndData->player[0] = 0;
                        pFEndData->player[1] = 1;
                    }
                    for (n = 0; n < pFEndData->numNames; n++) {
                        pFEndData->namePrompt[pFEndData->player[n]] = 5;
                    }
                    return FE_SCREEN_SET_NAME;
                }
            } else {
                gFEData.names[0].record = record[0] = gFEData.names[1].record = record[1] = -1;
                lap[0] = lap[1] = 0;
                for (i = 0; i < gFEData.numPlayers; i++) {
                    player = FE_FindPlayer(i);
                    if (gFEData.standings[player].place) {
#ifdef VERSION_RELEASE
                        u32 time;
#endif
                        u32 best;

                        if (gFEData.laps == 3) {
                            for (k = 9; k >= 0; k--) {
                                best = gFEData.raceRecords[gFEData.locale][gFEData.track][k].time;
#ifdef VERSION_RELEASE
                                if (!best || (time = gFEData.standings[player].time) < best) {
                                    record[i] = k;
                                } else if (time == best &&
                                           gFEData.standings[player].bestLap < gFEData.raceRecords[gFEData.locale][gFEData.track][k].lap) {
                                    record[i] = k;
                                }
#else
                                if (!best || gFEData.standings[player].time < best) {
                                    record[i] = k;
                                }
#endif
                            }
                        }
                        best = gFEData.raceRecords[gFEData.locale][gFEData.track][10].lap;
                        if (!best || gFEData.standings[player].bestLap < best) {
                            lap[i] = 1;
                        }
                        if (record[i] >= 0) {
                            if (i == 1) {
                                if (record[0] == 9) {
                                    /*
                                     * BUG (release and prototype): This test is always false, because record[0] is 9
                                     * here. If player 1 has the tenth time and the best lap, record[0] is 109. If
                                     * player 2 then gets a place in the table, record[0] becomes 110 and not 99. Thus
                                     * the game tells player 1 about a track record that is not in the table.
                                     */
                                    if (record[0] > 99) {
                                        record[0] = 99;
                                    } else {
                                        record[0] = -1;
                                    }
                                } else if ((record[0] >= 99 ? record[0] - 100 : record[0]) >= record[1]) {
                                    record[0]++;
                                }
                            }
                            for (k = 9; k > record[i]; k--) {
                                gFEData.raceRecords[gFEData.locale][gFEData.track][k] =
                                    gFEData.raceRecords[gFEData.locale][gFEData.track][k - 1];
                            }
                            strcpy(gFEData.raceRecords[gFEData.locale][gFEData.track][record[i]].name, gFEData.names[i].name);
                            gFEData.raceRecords[gFEData.locale][gFEData.track][record[i]].time = gFEData.standings[player].time;
                            gFEData.raceRecords[gFEData.locale][gFEData.track][record[i]].lap = gFEData.standings[player].bestLap;
                        }
                        if (lap[i]) {
                            if (i == 1 && lap[0]) {
                                lap[0] = 0;
                                record[0] -= 100;
                            }
                            strcpy(gFEData.raceRecords[gFEData.locale][gFEData.track][10].name, gFEData.names[i].name);
                            gFEData.raceRecords[gFEData.locale][gFEData.track][10].time = gFEData.standings[player].time;
                            gFEData.raceRecords[gFEData.locale][gFEData.track][10].lap = gFEData.standings[player].bestLap;
                            record[i] += 100;
                        }
                    }
                }
                gFEData.names[0].record = record[0];
                gFEData.names[1].record = record[1];
                if (gFEData.names[0].record >= 0 || gFEData.names[1].record >= 0) {
                    gFEData.askToSave = 1;
                    pFEndData->numNames = (gFEData.names[0].record >= 0) + (gFEData.names[1].record >= 0);
                    if (gFEData.names[0].record == -1) {
                        pFEndData->player[0] = 1;
                        pFEndData->player[1] = 0;
                    } else {
                        pFEndData->player[0] = 0;
                        pFEndData->player[1] = 1;
                    }
                    if (gFEData.championship) {
                        return FE_SCREEN_TRACK_SCORES;
                    }
                    for (n = 0; n < pFEndData->numNames; n++) {
                        player = pFEndData->player[n];
                        if (record[player] > 99) {
                            pFEndData->namePrompt[player] = 4;
                        } else {
                            pFEndData->namePrompt[player] = record[player] == 99 ? 3 : 2;
                        }
                    }
                    return FE_SCREEN_SET_NAME;
                }
            }
            if (gFEData.championship) {
                return FE_SCREEN_CHAMP_SCORES;
            }
            if (FE_CheckLockingStatus()) {
                return FE_SCREEN_FEATURES_UNLOCKED;
            }
        }
        goto menu;
    } else if (pFEndData->screen == FE_SCREEN_CHAMP_AWARDS) {
        if (FE_CheckLockingStatus()) {
            return FE_SCREEN_FEATURES_UNLOCKED;
        }
        goto menu;
    } else if (pFEndData->screen == FE_SCREEN_TRACK_SCORES) {
        if (gFEData.championship) {
            return FE_SCREEN_CHAMP_SCORES;
        }
        if (FE_CheckLockingStatus()) {
            return FE_SCREEN_FEATURES_UNLOCKED;
        }
menu:
        if (gFEData.numPlayers == 1) {
            pFEndData->raceMenu1[gFEData.raceMenuSel].selected = 1;
        } else if (gFEData.numPlayers == 2) {
            pFEndData->raceMenu2[gFEData.raceMenuSel].selected = 1;
        }
        return pFEndData->movie == -1 ? FE_SCREEN_ABOUT_EA : FE_SCREEN_MAIN;
    } else if (pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
        goto menu;
    }
    return pFEndData->screen;
}

u8 FE_CheckLockingStatus(void)
{
    u8 changed;
    s32 group, track;
    s32 found;
    s32 n;
    s32 i, j;

    changed = 0;
    if (pFEndData->locksChecked) {
        return 0;
    }
    pFEndData->locksChecked = 1;
    pFEndData->newCup = -1;
    pFEndData->newTrack.track = -1;
    pFEndData->newTrack.group = -1;
    pFEndData->unk_AB8 = -1;
    pFEndData->newSkin = -1;
    pFEndData->numNewCars = 0;
    pFEndData->movie = 0;
    if (gFEData.championship) {
        if (!gFEData.champs1[12][0].award || !gFEData.champs2[12][0].award) {
            pFEndData->newCup = 13;
        } else {
            for (i = 0; i < 12; i++) {
                if (!gFEData.locks.s.cups[i + 1].open && (!gFEData.champs1[i][0].award || !gFEData.champs2[i][0].award)) {
                    changed = 1;
                    pFEndData->newCup = i + 1;
                    break;
                }
            }
        }
        if (pFEndData->newCup >= 0 && pFEndData->newCup < 14) {
            group = pCupLayout[pFEndData->newCup][0].group;
            track = pCupLayout[pFEndData->newCup][0].track;
            if (!gFEData.locks.s.tracks[group][track - 1]) {
                pFEndData->newTrack.group = group;
                changed = 1;
                pFEndData->newTrack.track = track;
            }
        }
        if (pFEndData->newCup == 13) {
            pFEndData->newCup = -1;
        }
        if (pFEndData->newCup > 0 && pFEndData->newCup < 13) {
            for (i = 0; i < 3; i++) {
                j = pCupCars[pFEndData->newCup - 1][i];
                if (j != -1 && !gFEData.locks.s.cars[j][0]) {
                    changed = 1;
                    pFEndData->newCars[pFEndData->numNewCars] = j;
                    pFEndData->numNewCars++;
                }
            }
        }
        if (pFEndData->newCup == 12) {
            pFEndData->movie = -1;
            gFEData.grandChampion = 1;
            changed = 1;
        }
        if (pFEndData->newCup > 0 && pFEndData->newCup < 13 && pCupLayout[pFEndData->newCup - 1][3].group &&
            pCupLayout[pFEndData->newCup - 1][3].track < 2) {
            pFEndData->newSkin = pCupLayout[pFEndData->newCup - 1][3].track + 1;
            changed = 1;
        }
    }
    found = gGlobalsBuffer->easterEggs;
    for (i = 22; i < 36; i++) {
        if (found & 1 << (i - 22)) {
            u8 id = pEasterLockID[i - 22];

            if (!gFEData.locks.s.cars[id][0]) {
                changed = 1;
                pFEndData->newCars[pFEndData->numNewCars] = id;
                pFEndData->numNewCars++;
            }
        }
    }
    if (pFEndData->newCup >= 0) {
        gFEData.locks.s.cups[pFEndData->newCup].open = 1;
    }
    if (pFEndData->newTrack.group >= 0 && pFEndData->newTrack.track > 0) {
        gFEData.locks.s.tracks[pFEndData->newTrack.group][pFEndData->newTrack.track - 1] = 1;
    }
    if (pFEndData->newSkin > 0) {
        for (i = 0; i < 36; i++) {
            for (j = 0; j <= pFEndData->newSkin; j++) {
                if (gFEData.locks.s.cars[i][0] == 1) {
                    gFEData.locks.s.cars[i][j] = 1;
                }
            }
        }
    }
    n = NUM_SKINS();
    for (i = 0; i < pFEndData->numNewCars; i++) {
        for (j = 0; j < n; j++) {
            gFEData.locks.s.cars[pFEndData->newCars[i]][j] = 1;
        }
    }
    if (changed) {
        gFEData.askToSave = 1;
    }
    return changed;
}

void FE_UnlockFeatures(void)
{
    s32 i, j;

    for (i = 0; i < 36; i++) {
        gFEData.locks.s.cars[i][0] = 1;
        gFEData.locks.s.cars[i][1] = 1;
        gFEData.locks.s.cars[i][2] = 1;
    }
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 2; j++) {
            gFEData.locks.s.tracks[i][j] = 1;
        }
    }
    for (i = 0; i < 13; i++) {
        gFEData.locks.s.cups[i].open = 1;
    }
    gFEData.grandChampion = 1;
}

void FE_UnlockFeaturesForTopCup(s32 cup)
{
    s32 skin = 0;
    s32 i, j;

    for (i = 0; i <= cup; i++) {
        if (i < 13) {
            gFEData.locks.s.cups[i].open = 1;
        }
        if (i >= 12) {
            gFEData.grandChampion = 1;
        }
        gFEData.locks.s.tracks[pCupLayout[i][0].group][pCupLayout[i][0].track - 1] = 1;
        if (i) {
            for (j = 0; j < 3; j++) {
                s32 car = pCupCars[i - 1][j];

                if (car != -1 && !gFEData.locks.s.cars[car][0]) {
                    gFEData.locks.s.cars[car][0] = 1;
                }
            }
            if (pCupLayout[i - 1][3].group) {
                skin = pCupLayout[i - 1][3].track + 1;
            }
        }
    }
    skin = CLAMP(skin, 0, 2);
    while (skin) {
        for (i = 0; i < 36; i++) {
            if (gFEData.locks.s.cars[i][0] == 1) {
                gFEData.locks.s.cars[i][skin] = 1;
            }
        }
        skin--;
    }
}

STATIC void FE_ConfigMenuItem(FE_MenuItem *item, FE_MenuDef *def, s32 x, s32 y)
{
    s32 n;

    item->text = FE_FindTextRes(def->text);
    item->help = pButtonHelp[def->help];
    item->info = NULL;
    n = def->numInfo;
    if (n > 0) {
        item->info = Circular_MemAllocFunc(n * sizeof(FE_MenuInfo), 2, 0);
        while (n > 0) {
            n--;
            FE_ConfigMenuDescription(item, n, FE_FindTextRes(def->text + n + 1));
        }
    }
    item->x = x;
    item->y = y;
    item->next = def->next;
    item->prev = def->prev;
    item->type = def->type;
    item->tagWidth = def->tagWidth;
    item->tagX = def->tagX;
    item->selected = 0;
}

STATIC void FE_ConfigMenuDescription(FE_MenuItem *item, s32 index, char *text)
{
    s32 w;
    s32 h;
    s32 extra;

    FE_SelectFont(0);
    extra = 0;
    if (text[0] == '[') {
        if (text[4] == ']') {
            extra = ((u8)text[3] - '0') + ((u8)text[2] - '0') * 10;
            if (text[1] == '-') {
                extra = -extra;
            }
        } else {
            extra = 0;
        }
    }
    text += extra ? 5 : 0;
    item->info[index].text = text;
    item->info[index].w = w = 160;
    item->info[index].h = FE_DrawStringBox(0, 0, 0, text, 0, 0, 151, 1000, 1) * 16 + 20;
    h = item->info[index].h;
    if (!text || strlen(text) < 10) {
        return;
    }
    while (h < item->info[index].w * 2 / 3) {
        item->info[index].w = w;
        item->info[index].h = h;
        w -= 8;
        h = FE_DrawStringBox(0, 0, 0, text, 0, 0, w - 9, 1000, 1) * 16 + 20;
    }
    if (extra) {
        w += extra;
        item->info[index].w = w;
        item->info[index].h = FE_DrawStringBox(0, 0, 0, text, 0, 0, w - 9, 1000, 1) * 16 + 20;
    }
}

STATIC s32 FE_GetCar(s32 class, s32 exclude)
{
#ifdef VERSION_RELEASE
    s32 i;
#endif
    s32 car;

    class = CLAMP(class, 1, 6);
    do {
        hackRnd++;
#ifdef VERSION_RELEASE
        for (i = gCarCounter - 1; i >= 0; i--) {
            car = pCupCars[gFEData.cup][i];
            if (pDriverID[car].class == class) {
                gCupCarUsed = 1;
                gCarCounter--;
                return car;
            }
        }
#endif
        car = Misc_Rand2();
        car = (hackRnd + car) % 36;
        car = __abs(car);
    } while (pDriverID[car].class != class || car == exclude);
    return car;
}

#ifdef VERSION_RELEASE
s32 FE_CountUnlockedCars(s32 class, s32 skin)
{
    s32 i;
    s32 j;
    s32 n;

    n = 0;
    for (i = 0; i < 36; i++) {
        if (pDriverID[i].class == class && FE_GetCarLock(i, skin) == 1) {
            n++;
        }
    }
    if (gFEData.championship && !gFEData.demo) {
        for (j = 0; j < 3; j++) {
            if (pCupCars[gFEData.cup][j] != -1) {
                s32 car = pCupCars[gFEData.cup][j] & 0xFF;

                if (pDriverID[car].class == class && FE_GetCarLock(car, skin) == 0) {
                    n++;
                }
            }
        }
    }
    return n;
}
#endif

#ifdef VERSION_RELEASE
void FE_PrepareRace(u8 demo)
{
    FE_Standing standings[8];
    s32 first;
    s32 numPlayers;
    s32 skin;
    s32 difficulty;
    s32 class;
    s32 n;
    s32 bestRacer;
    u32 mask;
    s32 i, j, k;
    FE_Manager *fe;
    u8 open;
    s32 maxSkin;

    fe = pFEndData;
    numPlayers = gFEData.numPlayers;
    hackRnd = Misc_Rand2();
    if (!demo) {
        if (!gFEData.names[0].set) {
            strcpy(gFEData.names[0].name, FE_FindTextRes(4000));
        }
        if (!gFEData.names[1].set) {
            strcpy(gFEData.names[1].name, FE_FindTextRes(4001));
        }
    }
    if (gFEData.championship && !gFEData.race && !gFEData.demo) {
        gFEData.numRaces = 3;
        for (i = 0; i < gFEData.numRaces; i++) {
            gFEData.cupGroups[i] = pCupLayout[gFEData.locale][i].group;
            gFEData.cupTracks[i] = pCupLayout[gFEData.locale][i].track - 1;
        }
    }
    if (!gFEData.championship || !gFEData.race || demo) {
        if (demo) {
            gFEData.demo = 1;
            gFEData.laps = 3;
            gFEData.teamRace = 0;
            gCarSetup.count = 8;
            gFEData.championship = 0;
            gFEData.raceType = FE_RACE_SINGLE;
            gCarSetup.cars[0].team = 100;
            fe->pickRivals = 0;
            gSplitScreen = 0;
            numPlayers = 0;
            first = 0;
            gFECurrentLocale = gFEData.locale = Misc_Rand2() & 7;
            gFEData.track = Misc_Rand2() & 1;
            if (gFEData.locale == 7 && gFEData.track) {
                gFEData.locale = (u32)Misc_Rand2() % 7;
            }
            gGlobalsBuffer->powerUps = gFEData.demoTurn == 3 ? 0 : 1;
        } else {
            switch (gFEData.raceType) {
            case FE_RACE_SINGLE:
                gCarSetup.count = gFEData.raceOptions1[FE_OPTION1_VEHICLES];
                gFEData.laps = gFEData.raceOptions1[FE_OPTION1_LAPS];
                break;
            case FE_RACE_STUNT:
                gCarSetup.count = 1;
                gFEData.laps = 3;
                break;
            case FE_RACE_SHOWDOWN:
                gCarSetup.count = 2;
                gFEData.laps = 1;
                break;
            case FE_RACE_2P_SINGLE:
                gCarSetup.count = gFEData.raceOptions2[FE_OPTION2_VEHICLES];
                gFEData.laps = gFEData.raceOptions2[FE_OPTION2_LAPS];
                break;
            case FE_RACE_2P_COOP:
                gCarSetup.count = gFEData.raceOptions2[FE_OPTION2_TEAMS] * 2;
                gFEData.laps = gFEData.raceOptions2[FE_OPTION2_LAPS];
                break;
            case FE_RACE_2P_STUNT:
                gCarSetup.count = 2;
                gFEData.laps = 3;
                break;
            case FE_RACE_2P_SHOWDOWN:
                gCarSetup.count = 2;
                gFEData.laps = 1;
                break;
            default:
                gCarSetup.count = 8;
                gFEData.laps = 3;
                break;
            }
        }
        for (j = 0; j < gCarSetup.count; j++) {
            FLAGS(j) = 0;
        }
        for (i = 1; i < gCarSetup.count; i++) {
            FLAGS(i) |= 4;
        }
        gCarCounter = 0;
        if (!demo) {
            for (first = numPlayers; first < gCarSetup.count; first++) {
                if (gCarSetup.cars[first].team == 100) {
                    break;
                }
            }
        }
        difficulty = gFEData.difficulty;
        for (i = numPlayers; i < gCarSetup.count; i++) {
            gCarSetup.cars[i].difficulty = difficulty;
        }
        if (gFEData.championship) {
            k = gCarSetup.cars[0].level;
            if (numPlayers == 2 && k < gCarSetup.cars[1].level) {
                k = gCarSetup.cars[1].level;
            }
            maxSkin = gFEData.cup < 3 ? 0 : (gFEData.cup < 7 ? 1 : 2);
            if (maxSkin < k) {
                maxSkin = k;
            }
            for (i = 0; i < 3; i++) {
                if (pCupCars[gFEData.cup][i] != -1) {
                    gCarCounter++;
                }
            }
            for (i = first; i < gCarSetup.count; i++) {
                gCarSetup.cars[i].level = maxSkin;
                class = i - first + 1;
                gCarSetup.cars[i].difficulty = difficulty;
again1:
                do {
                    gCupCarUsed = 0;
                    if (numPlayers == 2 && i == gCarSetup.count - 1) {
                        if ((u32)Misc_Rand2() % 101 < 60) {
                            gCarSetup.cars[i].carType = FE_GetCar(5, -1);
                        } else {
                            gCarSetup.cars[i].carType = FE_GetCar(6, -1);
                        }
                    } else if (class > 6) {
                        gCarSetup.cars[i].carType = FE_GetCar((Misc_Rand2() & 1) + 3, -1);
                    } else {
                        gCarSetup.cars[i].carType = FE_GetCar((u32) class, -1);
                    }
                    k = FE_CountUnlockedCars(pDriverID[gCarSetup.cars[i].carType].class, maxSkin);
                    for (j = 0; j < i; j++) {
                        if (pDriverID[gCarSetup.cars[i].carType].class == pDriverID[gCarSetup.cars[j].carType].class) {
                            k--;
                        }
                    }
                    if (k <= 0 || gCupCarUsed) {
                        break;
                    }
                    open = FE_GetCarLock(gCarSetup.cars[i].carType, gCarSetup.cars[i].level);
                } while (!open);
                for (j = 0; j < i; j++) {
                    if (gCarSetup.cars[i].carType == gCarSetup.cars[j].carType) {
                        goto again1;
                    }
                }
                gCarSetup.cars[i].player = -1;
                gCarSetup.cars[i].team = i;
            }
        } else {
            if (gFEData.demo) {
                n = NUM_SKINS();
                skin = (u32)Misc_Rand2() % n;
            } else {
                skin = gCarSetup.cars[0].level;
                if (numPlayers == 2 && skin < gCarSetup.cars[1].level) {
                    skin = gCarSetup.cars[1].level;
                }
            }
            skin = CLAMP(skin, 0, 2);
            for (i = first; i < gCarSetup.count; i++) {
                gCarSetup.cars[i].level = skin;
                class = i - first + 1;
again2:
                do {
                    if (numPlayers == 2 && i == gCarSetup.count - 1) {
                        if ((u32)Misc_Rand2() % 101 < 60) {
                            gCarSetup.cars[i].carType = FE_GetCar(5, -1);
                        } else {
                            gCarSetup.cars[i].carType = FE_GetCar(6, -1);
                        }
                    } else if (gFEData.demo) {
                        gCarSetup.cars[i].carType = (u32)Misc_Rand2() % 36;
                    } else if (numPlayers == 1) {
                        if (i == first + 1) {
                            if ((u32)Misc_Rand2() % 101 < 70) {
                                gCarSetup.cars[i].carType = FE_GetCar(1, -1);
                            } else {
                                gCarSetup.cars[i].carType = FE_GetCar(2, -1);
                            }
                        } else {
                            gCarSetup.cars[i].carType = FE_GetCar(i - first, -1);
                        }
                    } else {
                        gCarSetup.cars[i].carType = FE_GetCar(class, -1);
                    }
                    n = FE_CountUnlockedCars(pDriverID[gCarSetup.cars[i].carType].class, skin);
                    for (j = 0; j < i; j++) {
                        if (pDriverID[gCarSetup.cars[i].carType].class == pDriverID[gCarSetup.cars[j].carType].class) {
                            n--;
                        }
                    }
                    if (n <= 0) {
                        break;
                    }
                    open = FE_GetCarLock(gCarSetup.cars[i].carType, gCarSetup.cars[i].level);
                } while (!open);
                for (j = 0; j < i; j++) {
                    if (gCarSetup.cars[i].carType == gCarSetup.cars[j].carType) {
                        goto again2;
                    }
                }
                gCarSetup.cars[i].player = -1;
                gCarSetup.cars[i].team = i;
            }
        }

        for (i = 0; i < 8; i++) {
            gFEData.standings[i].points = 0;
            gFEData.standings[i].totalTime = 0;
        }
        if (gFEData.teamRace) {
            for (i = 0; i < gCarSetup.count / 2; i++) {
                gCarSetup.cars[i * 2].team = i;
                gCarSetup.cars[i * 2 + 1].team = i;
            }
        }

        if (gFEData.raceType != FE_RACE_2P_CHAMP && gFEData.raceType != FE_RACE_CHAMP_CYBER) {
            gCarCounter = numPlayers;
        } else {
            gCarCounter = numPlayers * 2;
        }
        j = 0;
        bestRacer = -1;
        for (k = gCarCounter; k < gCarSetup.count; k++) {
            if (j < STRENGTH(k)) {
                j = STRENGTH(k);
                bestRacer = k;
            }
        }
        j = 0;
        for (k = gCarCounter; k < gCarSetup.count; k++) {
            if (k != bestRacer) {
                if (j < STRENGTH(k)) {
                    j = STRENGTH(k);
                }
            }
        }

        if (gFEData.demo) {
            FLAGS(0) |= 1;
            FLAGS(1) |= 2;
        } else if (gFEData.raceType == FE_RACE_SHOWDOWN) {
            FLAGS(1) |= 1;
        } else if (gFEData.championship) {
            if (gFEData.raceType == FE_RACE_2P_CHAMP_COOP) {
                FLAGS(first) |= 1;
                FLAGS(first + 1) |= 1;
                FLAGS(first + 2) |= 2;
                FLAGS(first + 3) |= 2;
            } else {
                FLAGS(first) |= 1;
                FLAGS(first + 1) |= 2;
            }
        } else if (fe->pickRivals) {
            if (gFEData.raceType == FE_RACE_2P_COOP) {
                if (gCarCounter < 8) {
                    FLAGS(gCarCounter) |= 1;
                }
                if (gCarCounter + 1 < 8) {
                    FLAGS(gCarCounter + 1) |= 1;
                }
                if (gCarCounter + 2 < 8) {
                    FLAGS(gCarCounter + 2) |= 2;
                }
                if (gCarCounter + 3 < 8) {
                    FLAGS(gCarCounter + 3) |= 2;
                }
            } else {
                if (gCarCounter < 8) {
                    FLAGS(gCarCounter) |= 1;
                }
                if (gCarCounter + 1 < 8) {
                    FLAGS(gCarCounter + 1) |= 2;
                }
            }
        } else {
            if (gFEData.raceType == FE_RACE_2P_COOP) {
                if (first < 8) {
                    FLAGS(first) |= 1;
                }
                if (first + 1 < 8) {
                    FLAGS(first + 1) |= 1;
                }
                if (first + 2 < 8) {
                    FLAGS(first + 2) |= 2;
                }
                if (first + 3 < 8) {
                    FLAGS(first + 3) |= 2;
                }
            } else {
                if (first < 8) {
                    FLAGS(first) |= 1;
                }
                if (first + 1 < 8) {
                    FLAGS(first + 1) |= 2;
                }
            }
        }

        gFEData.standings[0].place = gCarSetup.count - 1;
        if (gFEData.numPlayers == 2) {
            gFEData.standings[1].place = gCarSetup.count - 2;
        }
        gCarCounter = 0;
        for (i = gFEData.numPlayers; i < gCarSetup.count; i++) {
            gFEData.standings[i].place = 99;
        }
        for (i = gFEData.numPlayers; i < gCarSetup.count; i++) {
            if (FLAGS(i) & 1) {
                gFEData.standings[i].place = gCarCounter;
                gCarCounter++;
            }
        }
        for (i = gFEData.numPlayers; i < gCarSetup.count; i++) {
            if (FLAGS(i) & 2) {
                gFEData.standings[i].place = gCarCounter;
                gCarCounter++;
            }
        }
        for (k = gCarCounter; k < gCarSetup.count - gFEData.numPlayers; k++) {
            for (i = gFEData.numPlayers; i < gCarSetup.count; i++) {
                if (gFEData.standings[i].place == 99) {
                    for (j = gFEData.numPlayers; j < gCarSetup.count; j++) {
                        if (j != i && gFEData.standings[j].place == 99 && STRENGTH(j) > STRENGTH(i)) {
                            break;
                        }
                    }
                    if (j == gCarSetup.count) {
                        gFEData.standings[i].place = k;
                        break;
                    }
                }
            }
        }
        for (i = 0; i < gCarSetup.count; i++) {
            standings[gFEData.standings[i].place] = gFEData.standings[i];
            pFEndData->savedRacers[gFEData.standings[i].place] = gCarSetup.cars[i];
        }
        for (i = 0; i < gCarSetup.count; i++) {
            gFEData.standings[i] = standings[i];
            gCarSetup.cars[i] = pFEndData->savedRacers[i];
        }
        for (i = 0; i < gCarSetup.count; i++) {
            gCarSetup.cars[i].stream = pDriverID[gCarSetup.cars[i].carType].id * 3 + gCarSetup.cars[i].level;
        }
        if (demo) {
            mask = 0;
            for (i = 22; i < 36; i++) {
                mask |= 1 << (i - 22);
            }
            gGlobalsBuffer->easterEggs = mask;
        } else {
            gFEndMyTeamID[0] = gCarSetup.cars[FE_FindPlayer(0)].team;
            if (numPlayers == 2) {
                gFEndMyTeamID[1] = gCarSetup.cars[FE_FindPlayer(1)].team;
            }
            mask = 0;
            for (i = 22; i < 36; i++) {
                if (gFEData.locks.s.cars[pEasterLockID[i - 22]][0] == 1) {
                    mask |= 1 << (i - 22);
                }
            }
            gGlobalsBuffer->easterEggs = mask;
        }
    }
    gGlobalsBuffer->raceType = gFEData.stuntChallenge ? 1 : 0;
    gGlobalsBuffer->difficulty = gFEData.difficulty;
    gGlobalsBuffer->numPlayers = numPlayers;
    gGlobalsBuffer->laps = gFEData.laps;
    gGlobalsBuffer->voiceFrequency = gFEData.voiceFrequency - 1;
    if (!demo) {
        FE_ConfigController(-1, 0, 0);
        for (i = 0; i < numPlayers; i++) {
            FE_ConfigController(i, gFEData.controllerType[i], gFEData.controllerConfig[i]);
        }
        if (gFEData.stuntChallenge) {
            gGlobalsBuffer->powerUps = 0;
        } else {
            gGlobalsBuffer->powerUps = gFEData.powerUps;
        }
        gSplitScreen = numPlayers == 2 ? 1 : 0;
    }
    if (gFEData.championship) {
        gFEData.knob = pCupKnob[gFEData.difficulty][gFEData.cup];
        gFEData.locale = gFEData.cupGroups[gFEData.race];
        gFEData.track = gFEData.cupTracks[gFEData.race];
        gFEData.race++;
        gFECurrentLocale = gFEData.locale;
        strcpy(gMissionName, pTrackLocation[gFECurrentLocale][gFEData.track + 1]);
        strcpy(gFEData.trackName, pTrackName[gFECurrentLocale][gFEData.track]);
    } else {
        if (gFEData.stuntChallenge) {
            gFEData.timeLimit = 180;
        }
        switch (gFEData.difficulty) {
        case 0:
            gFEData.knob = 0.0f;
            break;
        case 1:
            gFEData.knob = 0.3f;
            break;
        case 2:
        default:
            gFEData.knob = 0.7f;
            break;
        }
        gFECurrentLocale = gFEData.locale;
        strcpy(gMissionName, pTrackLocation[gFECurrentLocale][gFEData.track + 1]);
        strcpy(gFEData.trackName, pTrackName[gFECurrentLocale][gFEData.track]);
    }
}
#else
void FE_PrepareRace(u8 demo)
{
    FE_Standing standings[8];
    s32 first;
    s32 numPlayers;
    s32 skin;
    s32 difficulty;
    s32 class;
    s32 n;
    s32 bestRacer;
    u32 mask;
    u8 open;
    s32 i, j, k;
    CarSelection *r;

    numPlayers = gFEData.numPlayers;
    hackRnd = Misc_Rand2();
    if (!demo) {
        if (!gFEData.names[0].set) {
            strcpy(gFEData.names[0].name, FE_FindTextRes(4000));
        }
        if (!gFEData.names[1].set) {
            strcpy(gFEData.names[1].name, FE_FindTextRes(4001));
        }
    }
    if (gFEData.championship && !gFEData.race && !gFEData.demo) {
        gFEData.numRaces = 3;
        for (i = 0; i < gFEData.numRaces; i++) {
            gFEData.cupGroups[i] = pCupLayout[gFEData.locale][i].group;
            gFEData.cupTracks[i] = pCupLayout[gFEData.locale][i].track - 1;
        }
    }
    if (!gFEData.championship || !gFEData.race || demo) {
        if (demo) {
            gFEData.demo = 1;
            gFEData.laps = 3;
            gFEData.teamRace = 0;
            gCarSetup.count = 8;
            gFEData.championship = 0;
            gCarSetup.cars[0].team = 100;
            gSplitScreen = 0;
            gFEData.raceType = FE_RACE_SINGLE;
            numPlayers = 0;
            first = 0;
            gFECurrentLocale = gFEData.locale = Misc_Rand2() & 7;
            gFEData.track = Misc_Rand2() & 1;
            if (gFEData.locale == 7 && gFEData.track) {
                gFEData.locale = (u32)Misc_Rand2() % 7;
            }
            gGlobalsBuffer->powerUps = gFEData.demoTurn == 3 ? 0 : 1;
        } else {
            switch (gFEData.raceType) {
            case FE_RACE_SINGLE:
                gCarSetup.count = gFEData.raceOptions1[FE_OPTION1_VEHICLES];
                gFEData.laps = gFEData.raceOptions1[FE_OPTION1_LAPS];
                break;
            case FE_RACE_STUNT:
                gCarSetup.count = 1;
                gFEData.laps = 3;
                break;
            case FE_RACE_SHOWDOWN:
                gCarSetup.count = 2;
                gFEData.laps = 1;
                break;
            case FE_RACE_2P_SINGLE:
                gCarSetup.count = gFEData.raceOptions2[FE_OPTION2_VEHICLES];
                gFEData.laps = gFEData.raceOptions2[FE_OPTION2_LAPS];
                break;
            case FE_RACE_2P_COOP:
                gCarSetup.count = gFEData.raceOptions2[FE_OPTION2_TEAMS] * 2;
                gFEData.laps = gFEData.raceOptions2[FE_OPTION2_LAPS];
                break;
            case FE_RACE_2P_STUNT:
                gCarSetup.count = 2;
                gFEData.laps = 3;
                break;
            case FE_RACE_2P_SHOWDOWN:
                gCarSetup.count = 2;
                gFEData.laps = 1;
                break;
            default:
                gCarSetup.count = 8;
                gFEData.laps = 3;
                break;
            }
        }
        for (j = 0; j < gCarSetup.count; j++) {
            FLAGS(j) = 0;
        }
        for (i = 1; i < gCarSetup.count; i++) {
            FLAGS(i) |= 4;
        }
        if (!demo) {
            for (first = numPlayers; first < gCarSetup.count; first++) {
                if (gCarSetup.cars[first].team == 100) {
                    break;
                }
            }
        }
        if (gFEData.championship) {
            s32 next;

            difficulty = gFEData.difficulty;
            skin = gFEData.cup < 3 ? 0 : (gFEData.cup < 7 ? 1 : 2);
            next = first;
            for (i = 0; i < 3; i++) {
                if (pCupCars[gFEData.cup][i] != -1) {
                    gCarSetup.cars[next].level = skin;
                    gCarSetup.cars[next].difficulty = difficulty;
                    gCarSetup.cars[next].carType = pCupCars[gFEData.cup][i];
                    gCarSetup.cars[next].player = -1;
                    gCarSetup.cars[next].team = next;
                    next++;
                }
            }
            for (i = next; i < gCarSetup.count; i++) {
                gCarSetup.cars[i].level = skin;
                n = i - next + 1;
                gCarSetup.cars[i].difficulty = difficulty;
again1:
                do {
                    if (numPlayers == 2 && i == gCarSetup.count - 1) {
                        if ((u32)Misc_Rand2() % 101 < 60) {
                            gCarSetup.cars[i].carType = FE_GetCar(5, -1);
                        } else {
                            gCarSetup.cars[i].carType = FE_GetCar(6, -1);
                        }
                    } else {
                        gCarSetup.cars[i].carType = FE_GetCar(n, -1);
                    }
                    open = FE_GetCarLock(gCarSetup.cars[i].carType, gCarSetup.cars[i].level);
                } while (!open);
                /*
                 * PROBABLE FIXED BUG (prototype only): In the prototype, this loop starts at the first car that the
                 * game selects, and not at 0. Thus an opponent can have the same car as a player. The release
                 * compares the car with all cars before it.
                 */
                for (j = first; j < i; j++) {
                    if (gCarSetup.cars[i].carType == gCarSetup.cars[j].carType) {
                        goto again1;
                    }
                }
                gCarSetup.cars[i].player = -1;
                gCarSetup.cars[i].team = i;
            }
        } else {
            difficulty = gFEData.difficulty;
            if (gFEData.demo) {
                n = NUM_SKINS();
                skin = (u32)Misc_Rand2() % n;
            } else {
                skin = gCarSetup.cars[0].level;
                if (numPlayers == 2) {
                    skin = (0.51f + (0.51f + skin + (u32)gCarSetup.cars[1].level)) / 2.0f;
                }
            }
            skin = CLAMP(skin, 0, 2);
            for (i = first; i < gCarSetup.count; i++) {
                gCarSetup.cars[i].level = skin;
                class = i - first + 1;
                gCarSetup.cars[i].difficulty = difficulty;
again2:
                do {
                    if (numPlayers == 2 && i == gCarSetup.count - 1) {
                        if ((u32)Misc_Rand2() % 101 < 60) {
                            gCarSetup.cars[i].carType = FE_GetCar(5, -1);
                        } else {
                            gCarSetup.cars[i].carType = FE_GetCar(6, -1);
                        }
                    } else if (gFEData.demo) {
                        gCarSetup.cars[i].carType = (u32)Misc_Rand2() % 36;
                    } else if (numPlayers == 1) {
                        if (i == first) {
                            if ((u32)Misc_Rand2() % 101 < 70) {
                                gCarSetup.cars[i].carType = FE_GetCar(1, -1);
                            } else {
                                gCarSetup.cars[i].carType = FE_GetCar(2, -1);
                            }
                        } else {
                            gCarSetup.cars[i].carType = FE_GetCar(i - first, -1);
                        }
                    } else {
                        gCarSetup.cars[i].carType = FE_GetCar(class, -1);
                    }
                    open = FE_GetCarLock(gCarSetup.cars[i].carType, gCarSetup.cars[i].level);
                } while (!open);
                for (j = first; j < i; j++) {
                    if (gCarSetup.cars[i].carType == gCarSetup.cars[j].carType) {
                        goto again2;
                    }
                }
                gCarSetup.cars[i].player = -1;
                gCarSetup.cars[i].team = i;
            }
        }

        gFEData.standings[0].place = gCarSetup.count - 1;
        if (gFEData.numPlayers == 2) {
            gFEData.standings[1].place = gCarSetup.count - 2;
        }
        for (i = gFEData.numPlayers; i < gCarSetup.count; i++) {
            gFEData.standings[i].place = 99;
        }
        for (k = 0; k < gCarSetup.count - gFEData.numPlayers; k++) {
            for (i = gFEData.numPlayers; i < gCarSetup.count; i++) {
                if (gFEData.standings[i].place == 99) {
                    for (j = gFEData.numPlayers; j < gCarSetup.count; j++) {
                        if (j != i && gFEData.standings[j].place == 99 && STRENGTH(j) > STRENGTH(i)) {
                            break;
                        }
                    }
                    if (j == gCarSetup.count) {
                        gFEData.standings[i].place = k;
                        break;
                    }
                }
            }
        }
        for (i = 0; i < 8; i++) {
            gFEData.standings[i].points = 0;
            gFEData.standings[i].totalTime = 0;
        }
        if (gFEData.teamRace) {
            for (i = 0; i < gCarSetup.count / 2; i++) {
                gCarSetup.cars[i * 2].team = i;
                gCarSetup.cars[i * 2 + 1].team = i;
            }
        }

        j = 0;
        bestRacer = -1;
        for (k = first, r = &gCarSetup.cars[first]; k < gCarSetup.count; k++, r++) {
            if (j < STRENGTH(k)) {
                j = STRENGTH(k);
                bestRacer = k;
            }
        }
        j = 0;
        for (k = first, r = &gCarSetup.cars[first]; k < gCarSetup.count; k++, r++) {
            if (k != bestRacer) {
                if (j < STRENGTH(k)) {
                    j = STRENGTH(k);
                }
            }
        }

        if (gFEData.demo) {
            FLAGS(0) |= 1;
            FLAGS(1) |= 2;
        } else if (gFEData.raceType == FE_RACE_SHOWDOWN) {
            FLAGS(1) |= 1;
        } else if (gFEData.championship) {
            if (gFEData.raceType == FE_RACE_2P_CHAMP_COOP) {
                FLAGS(first) |= 1;
                FLAGS(first + 1) |= 1;
                FLAGS(first + 2) |= 2;
                FLAGS(first + 3) |= 2;
            } else {
                FLAGS(first) |= 1;
                FLAGS(first + 1) |= 2;
            }
        } else if (gFEData.raceType == FE_RACE_2P_COOP) {
            if (first < 8) {
                FLAGS(first) |= 1;
            }
            if (first + 1 < 8) {
                FLAGS(first + 1) |= 1;
            }
            if (first + 2 < 8) {
                FLAGS(first + 2) |= 2;
            }
            if (first + 3 < 8) {
                FLAGS(first + 3) |= 2;
            }
        } else {
            if (first < 8) {
                FLAGS(first) |= 1;
            }
            if (first + 1 < 8) {
                FLAGS(first + 1) |= 2;
            }
        }

        for (i = 0; i < gCarSetup.count; i++) {
            standings[gFEData.standings[i].place] = gFEData.standings[i];
            pFEndData->savedRacers[gFEData.standings[i].place] = gCarSetup.cars[i];
        }
        for (i = 0; i < gCarSetup.count; i++) {
            gFEData.standings[i] = standings[i];
            gCarSetup.cars[i] = pFEndData->savedRacers[i];
        }
        for (i = 0; i < gCarSetup.count; i++) {
            gCarSetup.cars[i].stream = pDriverID[gCarSetup.cars[i].carType].id * 3 + gCarSetup.cars[i].level;
        }
        if (demo) {
            mask = 0;
            for (i = 22; i < 36; i++) {
                mask |= 1 << (i - 22);
            }
            gGlobalsBuffer->easterEggs = mask;
        } else {
            gFEndMyTeamID[0] = gCarSetup.cars[FE_FindPlayer(0)].team;
            if (numPlayers == 2) {
                gFEndMyTeamID[1] = gCarSetup.cars[FE_FindPlayer(1)].team;
            }
            mask = 0;
            for (i = 22; i < 36; i++) {
                if (gFEData.locks.s.cars[pEasterLockID[i - 22]][0] == 1) {
                    mask |= 1 << (i - 22);
                }
            }
            gGlobalsBuffer->easterEggs = mask;
        }
    }
    gGlobalsBuffer->raceType = gFEData.stuntChallenge ? 1 : 0;
    gGlobalsBuffer->difficulty = gFEData.difficulty;
    gGlobalsBuffer->numPlayers = numPlayers;
    gGlobalsBuffer->laps = gFEData.laps;
    gGlobalsBuffer->voiceFrequency = gFEData.voiceFrequency - 1;
    if (!demo) {
        FE_ConfigController(-1, 0, 0);
        for (i = 0; i < numPlayers; i++) {
            FE_ConfigController(i, gFEData.controllerType[i], gFEData.controllerConfig[i]);
        }
        if (gFEData.stuntChallenge) {
            gGlobalsBuffer->powerUps = 0;
        } else {
            gGlobalsBuffer->powerUps = gFEData.powerUps;
        }
        gSplitScreen = numPlayers == 2 ? 1 : 0;
    }
    if (gFEData.championship) {
        gFEData.knob = pCupKnob[gFEData.cup];
        gFEData.locale = gFEData.cupGroups[gFEData.race];
        gFEData.track = gFEData.cupTracks[gFEData.race];
        gFEData.race++;
        gFECurrentLocale = gFEData.locale;
        strcpy(gMissionName, pTrackLocation[gFECurrentLocale][gFEData.track + 1]);
        strcpy(gFEData.trackName, pTrackName[gFECurrentLocale][gFEData.track]);
    } else {
        if (gFEData.stuntChallenge) {
            gFEData.timeLimit = 180;
        }
        switch (gFEData.difficulty) {
        case 0:
            gFEData.knob = 0.0f;
            break;
        case 1:
            gFEData.knob = 0.1f;
            break;
        case 2:
        default:
            gFEData.knob = 0.5f;
            break;
        }
        gFECurrentLocale = gFEData.locale;
        strcpy(gMissionName, pTrackLocation[gFECurrentLocale][gFEData.track + 1]);
        strcpy(gFEData.trackName, pTrackName[gFECurrentLocale][gFEData.track]);
    }
}
#endif

void FE_GrabInputs(void)
{
    s32 i;

    for (i = 0; i < 2; i++) {
        pFEndData->inputs[i] = 0;
        if (!gFETransitionActive && !pFEndData->padMissing && Input_GetPadType(0) > 1) {
            pFEndData->inputs[i] = Input_ReadControlPad(i);
#ifdef VERSION_RELEASE
            if (pFEndData->inputs[i] & PAD_CROSS || pFEndData->inputs[i] & PAD_TRIANGLE || pFEndData->inputs[i] & PAD_SQUARE ||
                pFEndData->inputs[i] & PAD_CIRCLE) {
#else
            if (pFEndData->inputs[i] & PAD_CROSS || pFEndData->inputs[i] & PAD_TRIANGLE || pFEndData->inputs[i] & PAD_SQUARE) {
#endif
                if (!pFEndData->buttonDown[i]) {
                    pFEndData->inputs[i] = 0;
                    pFEndData->inputs[i] = Input_ReadControlPad(i);
                    pFEndData->buttonDown[i] = 1;
                } else {
                    if (pFEndData->inputs[i] & PAD_CROSS) {
                        pFEndData->inputs[i] ^= PAD_CROSS;
                    }
                    if (pFEndData->inputs[i] & PAD_TRIANGLE) {
                        pFEndData->inputs[i] ^= PAD_TRIANGLE;
                    }
                    if (pFEndData->inputs[i] & PAD_SQUARE) {
                        pFEndData->inputs[i] ^= PAD_SQUARE;
                    }
#ifdef VERSION_RELEASE
                    if (pFEndData->inputs[i] & PAD_CIRCLE) {
                        pFEndData->inputs[i] ^= PAD_CIRCLE;
                    }
#endif
                }
            } else if (pFEndData->buttonDown[i]) {
                pFEndData->buttonDown[i] = 0;
            }
        }
        pFEndData->inputHeld[i] = 0;
    }
}

u8 FE_CheckInput(s32 buttons, s32 player, s32 repeat)
{
    u8 hit[2];
    s32 i;

    hit[1] = 0;
    hit[0] = 0;
    if (player == -1) {
        player = 1;
        i = 0;
    } else {
        i = player;
    }
    for (; i <= player; i++) {
        if (pFEndData->inputs[i] & buttons) {
            pFEndData->inputHeld[i] = 1;
            if (gSimuTick - pFEndData->inputTime[i] >= 250 || !repeat) {
                pFEndData->inputTime[i] = gSimuTick;
                hit[i] = 1;
                if (buttons == PAD_CROSS) {
                    pFEndData->lastPlayer = i;
                }
            }
            pFEndData->demoTimer = 0;
            pFEndData->idleTime = 0;
        }
    }
    return hit[0] || hit[1];
}

void FE_ReleaseInputs(void)
{
    s32 i;

    for (i = 0; i < 2; i++) {
        if (!pFEndData->inputHeld[i]) {
            pFEndData->inputTime[i] = gSimuTick - 250;
        }
    }
}

#ifdef VERSION_RELEASE
void FE_ClearRecords(s32 table, s32 defaults)
{
    s32 i, j, k;

    if (table == -1 || table == 0) {
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 2; j++) {
                for (k = 0; k < 10; k++) {
                    if (defaults && k < 3 && pDefaultRaceRecords[i][j][k].name[0]) {
                        strcpy(gFEData.raceRecords[i][j][k].name, pDefaultRaceRecords[i][j][k].name);
                        gFEData.raceRecords[i][j][k].time = pDefaultRaceRecords[i][j][k].time;
                        gFEData.raceRecords[i][j][k].lap = pDefaultRaceRecords[i][j][k].lap;
                    } else {
                        gFEData.raceRecords[i][j][k].name[0] = 0;
                        gFEData.raceRecords[i][j][k].time = 0;
                        gFEData.raceRecords[i][j][k].lap = 0;
                    }
                    if (defaults && k < 3 && pDefaultStuntRecords[i][j][k].name[0]) {
                        strcpy(gFEData.stuntRecords[i][j][k].name, pDefaultStuntRecords[i][j][k].name);
                        gFEData.stuntRecords[i][j][k].score = pDefaultStuntRecords[i][j][k].score;
                        gFEData.stuntRecords[i][j][k].time = 0;
                    } else {
                        gFEData.stuntRecords[i][j][k].name[0] = 0;
                        gFEData.stuntRecords[i][j][k].time = 0;
                        gFEData.stuntRecords[i][j][k].score = -1;
                    }
                }
                if (defaults && pDefaultRaceRecords[i][j][0].name[0]) {
                    strcpy(gFEData.raceRecords[i][j][10].name, pDefaultRaceRecords[i][j][0].name);
                    gFEData.raceRecords[i][j][10].time = pDefaultRaceRecords[i][j][0].time;
                    gFEData.raceRecords[i][j][10].lap = pDefaultRaceRecords[i][j][0].lap;
                } else {
                    gFEData.raceRecords[i][j][10].name[0] = 0;
                    gFEData.raceRecords[i][j][10].time = 0;
                    gFEData.raceRecords[i][j][10].lap = 0;
                }
            }
        }
    }
    if (table == 1 || table == -1) {
        for (i = 0; i < 13; i++) {
            for (j = 0; j < 5; j++) {
                gFEData.champs2[i][j].time = 0;
                gFEData.champs1[i][j].time = 0;
                gFEData.champs2[i][j].award = -1;
                gFEData.champs1[i][j].award = -1;
                if (j == 0) {
                    strcpy(gFEData.champs1[i][0].name, FE_FindTextRes(2604));
                    strcpy(gFEData.champs2[i][0].name1, FE_FindTextRes(2604));
                    strcpy(gFEData.champs2[i][0].name2, FE_FindTextRes(2604));
                } else {
                    strcpy(gFEData.champs1[i][j].name, "");
                    strcpy(gFEData.champs2[i][j].name1, "");
                    strcpy(gFEData.champs2[i][j].name2, "");
                }
            }
        }
    }
}
#else
void FE_ClearRecords(s32 table)
{
    s32 i, j, k;

    if (table == -1 || table == 0) {
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 2; j++) {
                for (k = 0; k < 10; k++) {
                    gFEData.raceRecords[i][j][k].name[0] = 0;
                    gFEData.raceRecords[i][j][k].time = 0;
                    gFEData.raceRecords[i][j][k].lap = 0;
                    gFEData.stuntRecords[i][j][k].name[0] = 0;
                    gFEData.stuntRecords[i][j][k].time = 0;
                    gFEData.stuntRecords[i][j][k].score = -1;
                }
                gFEData.raceRecords[i][j][10].name[0] = 0;
                gFEData.raceRecords[i][j][10].time = 0;
                gFEData.raceRecords[i][j][10].lap = 0;
            }
        }
    }
    if (table == 1 || table == -1) {
        for (i = 0; i < 13; i++) {
            for (j = 0; j < 5; j++) {
                gFEData.champs2[i][j].time = 0;
                gFEData.champs1[i][j].time = 0;
                gFEData.champs2[i][j].award = -1;
                gFEData.champs1[i][j].award = -1;
                if (j == 0) {
                    strcpy(gFEData.champs1[i][0].name, FE_FindTextRes(2604));
                    strcpy(gFEData.champs2[i][0].name1, FE_FindTextRes(2604));
                    strcpy(gFEData.champs2[i][0].name2, FE_FindTextRes(2604));
                } else {
                    strcpy(gFEData.champs1[i][j].name, "");
                    strcpy(gFEData.champs2[i][j].name1, "");
                    strcpy(gFEData.champs2[i][j].name2, "");
                }
            }
        }
    }
}
#endif

char *FE_FindTrack(s32 track)
{
    sprintf(gFullPath, "%s%s", FE_FindTrackDirectory(), gMissionName);
    return gFullPath;
}

char *FE_FindTrackDirectory(void)
{
    strcpy(gDirPath, "\\DATA\\");
    if (!gInFrontEnd) {
        sprintf(gDirPath, "%sLOC%s\\", "\\DATA\\", pTrackLocation[gFECurrentLocale][0]);
    } else {
        sprintf(gDirPath, "%s%s", "\\DATA\\", "FEND\\");
    }
    return gDirPath;
}

#ifdef VERSION_RELEASE
char *FE_FindLoadingScreen(void)
{
    static char *pHelp = "HELP";
    static char *pHelpX = "HELPX";
    s32 n;

    if (!gInFrontEnd) {
        if (gFEData.controlsPending && gFEData.numPlayers == 1 && gFEData.controllerConfig[0] < 3 && !gFEData.demo) {
            gFEData.controlsPending = 0;
            sprintf(gFullPath, "%s%s%s%ld.LSC", "\\DATA\\", "FEND\\", pHelp, gFEData.controllerConfig[0] + 1);
        } else if ((u32)Misc_Rand2() % 101 < 30) {
            if (gFEData.demo || !gFEData.stuntChallenge) {
                sprintf(gFullPath, "%s%s%s%ld.LSC", "\\DATA\\", "FEND\\", pHelpX, (u32)Misc_Rand2() % 5 + 1);
            } else {
                if (gFEData.numPlayers == 1 && (n = (Misc_Rand2() & 1) + 5) == 5) {
                    char letters[] = "ABC";

                    sprintf(gFullPath, "%s%s%s6%c.LSC", "\\DATA\\", "FEND\\", pHelpX, letters[gFEData.controllerConfig[0]]);
                } else {
                    sprintf(gFullPath, "%s%s%s%i.LSC", "\\DATA\\", "FEND\\", pHelpX, 7);
                }
            }
        } else if (gFECurrentLocale == 7) {
            sprintf(gFullPath, "%s%s%i.LSC", FE_FindTrackDirectory(), pTrackLocation[gFECurrentLocale][0], gFEData.track + 3);
        } else {
            sprintf(gFullPath, "%s%s%i.LSC", FE_FindTrackDirectory(), pTrackLocation[gFECurrentLocale][0], gFEData.track + 1);
        }
        gLoadAlternateMusic = 0;
        if (gFEData.stuntChallenge || (gFECurrentLocale == 6 && gFEData.track)) {
            gLoadAlternateMusic = 1;
        }
    } else {
        sprintf(gFullPath, "%sFE.LSC", FE_FindTrackDirectory());
    }
    return gFullPath;
}
#else
char *FE_FindLoadingScreen(void)
{
    if (!gInFrontEnd) {
        if (gFEData.controlsPending && gFEData.numPlayers == 1 && gFEData.controllerConfig[0] < 3 && !gFEData.demo) {
            gFEData.controlsPending = 0;
            sprintf(gFullPath, "%s%sHELP%ld.LSC", "\\DATA\\", "FEND\\", gFEData.controllerConfig[0] + 1);
        } else if ((u32)Misc_Rand2() % 101 < 30) {
            sprintf(gFullPath, "%s%sHELPX%ld.LSC", "\\DATA\\", "FEND\\", (u32)Misc_Rand2() % 5 + 1);
        } else if (gFECurrentLocale == 7) {
            sprintf(gFullPath, "%s%s%i.LSC", FE_FindTrackDirectory(), pTrackLocation[gFECurrentLocale][0], gFEData.track + 3);
        } else {
            sprintf(gFullPath, "%s%s%i.LSC", FE_FindTrackDirectory(), pTrackLocation[gFECurrentLocale][0], gFEData.track + 1);
        }
        gLoadAlternateMusic = 0;
        if (gFEData.stuntChallenge || (gFECurrentLocale == 6 && gFEData.track)) {
            gLoadAlternateMusic = 1;
        }
    } else {
        sprintf(gFullPath, "%sFE.LSC", FE_FindTrackDirectory());
    }
    return gFullPath;
}
#endif
