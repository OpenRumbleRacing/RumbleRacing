/*
 * This file controls and draws the screens of the front end. Each screen has one function, and
 * the front end calls that function one time for each frame. The screens include the option
 * menus, the car selection, the track selection, the records and the championship results.
 * Each screen function draws the menu, reads the controller, and sets the selected options in
 * the front end data. This file also saves the game data to the memory card and loads the data
 * from the card.
 */

#include "types.h"
#include "ucolglow.h"
#include "fe_core.h"
#include "fe_utils.h"
#include "dsregs.h"
#include "lldisst.h"
#include "uviewprt.h"
#include "umisc.h"

#ifdef __MWERKS__
#pragma fast_fptosi on
#else
#define __abs(x) ((x) < 0 ? -(x) : (x))
#endif

int sprintf(char *out, const char *fmt, ...);
char *strcpy(char *dst, const char *src);
char *strcat(char *dst, const char *src);
s32 strcmp(const char *a, const char *b);
s32 strcasecmp(const char *a, const char *b);
u32 strlen(const char *s);
char *FE_FindTextRes(s32 id);
void FE_DrawString(s32 r, s32 g, s32 b, const char *str, s32 x, s32 y, s32 justify);
void FE_DrawInt32(s32 r, s32 g, s32 b, s32 value, s32 x, s32 y, s32 justify);
void FE_DrawTime(s32 r, s32 g, s32 b, s32 x, s32 y, s32 time);
void FE_FillRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 alpha);
void FE_FrameRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 width, s32 alpha);
void FE_DrawLine(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 width, s32 alpha);
void FE_DecorateFrame(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 style);
s32 FE_DrawStringBox(s32 r, s32 g, s32 b, const char *str, s32 x0, s32 y0, s32 x1, s32 y1, s32 justify);
void FE_SelectFont(s32 font);
void FE_SetFontDropShadow(f32 distance, f32 opacity);
void FE_SetFontGlow(f32 glow);
void FE_SetFontOpacity(f32 opacity);
void FE_SetImageOpacity(f32 opacity);
u8 FE_CheckInput(s32 buttons, s32 player, s32 repeat);
#ifdef VERSION_RELEASE
void UAudio_AddCockpitSound(s16 sound, s8 channel);
void UAudio_StopCockpitSound(s32 sound);
#else
void UAudio_AddCockpitSound(s32 sound, s32 channel);
#endif
void UAudio_DelTravelSound(s32 sound);
void FE_RenderHelp(s32 a, const char *str, s32 x0, s32 y0, s32 x1, s32 y1, s32 b);
void FE_GrabInputs(void);
void FE_ReleaseInputs(void);
u8 FE_SetupBackground(s32 id);
void FE_RenderBackground(s32 arg);
void FE_FindPulse(s32 *r, s32 *g, s32 *b, s8 on);
s32 FE_RenderQuestion(s32 a, s32 y, const char *str, s8 *answer, s32 player);
void FE_RenderImage(s32 slot, f32 x0, f32 y0, f32 x1, f32 y1, f32 z);
s32 FE_SetupTXFImage(s32 x, s32 y, s32 group, s32 slot, s32 w, s32 h, s32 drawW, s32 drawH);
char *FE_GetChampName(const char *name);
#ifdef VERSION_RELEASE
void FE_ClearRecords(s32 table, s32 arg);
#else
void FE_ClearRecords(s32 table);
#endif
s32 Input_GetPadType(s32 port);
void FO_vSetCurrentSpacingScaleFactor(f32 scale);
void FO_vSetCurrentScaleFactor(f32 x, f32 y);
void FE_PollCarLoading(s32 arg);
s32 Stream_IsMusicActive(void);
void Stream_StartMusic(s32 arg);
void UAudio_StopStreamingMusic(s32 arg);
void UAudio_SetMusicVolume(u8 v);
void UAudio_SetSfxVolume(u8 v);
void UAudio_SetAnnouncerVolume(u8 v);
void UAudio_SetEngineVolume(u8 v);
void UAudio_SetMode(u8 v);
u8 UAudio_GetMusicVolume(void);
void UAudio_SwitchAudio(s32 on);
void VI_vInitModule(void);
void VI_vCloseModule(void);
void VI_vFadeToBlackAndStreamFullScreenVideoSequence(char *name, void (*callback)(void), void *arg, s32 n);

extern s32 feCounter;
extern s32 gSimuTickLastFrameDuration;
extern s32 gGameTick;
extern f32 gScrnX_ModScale;
extern s32 gFETransitionLevel;
extern s16 gFETransitionActive;
extern char *pAwardType[3];
extern char *pSoundMode[3];
extern char *pVoiceFrequency[4];
extern char *pMirror[2];
extern char *pClear[2];
extern char *pLoadSave[2];
extern char *pSetName[2];
extern char *pRaceType2_Champ[2];
extern char *pRaceType2_Single[2];
extern char *pPowerUps[2];
extern char *pLevelOfDifficulty[6];
extern char *pButtonHelp[31];
extern f32 gScrnY_ModScale;

#define WRAP_RANGE(v, min, max) \
    ((v) < (min) ? (max) + 1 - ((min) - (v)) : ((v) >= (max) + 1 ? (min) + ((v) - ((max) + 1)) : (v)))
#define WRAP(v, n) ((v) < 0 ? (n) + (v) : ((v) >= (n) ? (v) - (n) : (v)))
#define FE_SUM_SAVE(save, sum, checksum) \
    { \
        u8 *p = (u8 *)(save); \
\
        for (i = 0; i < 0x2544; i++) { \
            checksum += (u16)(i * p[i]); \
            sum += p[i]; \
        } \
    }

#define CLAMP(v, max) ((v) < 0 ? 0 : ((v) > (max) ? (max) : (v)))
#ifdef VERSION_RELEASE
#define FE_STEP_OPTION(option, dir, n) \
    v = (option) + (dir); \
    v = WRAP(v, n); \
    (option) = v
#else
#define FE_STEP_OPTION(option, dir, n) \
    v = (option) + (dir); \
    (option) = CLAMP(v, (n) - 1)
#endif
#ifdef VERSION_RELEASE
#define FE_CARD_WARNING_BOX 166, 284, 346, 388
#else
#define FE_CARD_WARNING_BOX 166, 260, 346, 370
#endif
#ifdef VERSION_RELEASE
#define FE_NAME_SOUND(sound) UAudio_AddCockpitSound(sound, -1)
#else
#define FE_NAME_SOUND(sound) UAudio_AddCockpitSound(sound, pan)
#endif
#define CUP(v) ((v) < 0 ? num + (v) : ((v) >= num ? (v) - num : (v)))

void PV_boVideoSequenceCallback(void);

void FE_RenderMenuHilite(f32 x, f32 y);
STATIC void FE_RenderMenuItem(s32 r, s32 g, s32 b, FE_MenuItem *menu, s32 i, s32 n);
STATIC void FE_RenderMenuTag(s32 r, s32 g, s32 b, FE_MenuItem *item, char *tag, s32 n);
STATIC void FE_RenderMenuInfo(s32 w, s32 h, const char *text);
STATIC void FE_RenderStatBox(s32 x, s32 y, s32 w, s32 h, const char *title, const char *name1,
                             const char *name2, s32 value, f32 opacity);
STATIC s8 FE_Handle_BasicMenuControls(FE_MenuItem *menu, s32 n);
STATIC void FE_FindMenuSelection(FE_MenuItem *menu, s32 n);
typedef struct {
    u8 min;
    u8 max;
} FE_OptionRange;
s32 MemCrd_MakeDir(s32 slot, s32 arg, const char *path);
s32 MemCrd_ChangeDir(s32 slot, s32 arg, const char *path, s32 arg3);
s32 MemCrd_DeleteFile(s32 slot, s32 arg, const char *path);
s32 MemCrd_OpenFile(s32 slot, s32 arg, const char *path, s32 mode, s32 *file);
u16 MemCrd_AsciiToSjis(u8 c);
void *Mem_set(void *dst, s32 value, s32 size);
void *Mem_cpy(void *dst, const void *src, s32 size);
void *Circular_MemAllocFunc(s32 size, s32 flags, s32 align);
void Circular_MemFreeFunc(void *ptr);

STATIC void FE_MemCardStoreData(void);
typedef struct {
    s32 numFiles;
    s32 size[18];
} MemCrd_DirSize;
extern s32 gSimuTick;
extern s16 gFECurrentLocale;
s32 FE_SetupCupImage(s32 cup, s32 slot);
void FE_RenderTrackImage(s32 slot, s32 x, s32 y, s32 a, s32 b);
void FE_RenderInterfaceModel(s32 a, f32 x, f32 y, f32 scale, f32 yaw, f32 pitch, f32 roll, s32 model);
void FE_ConfigController(s32 player, s32 a, s32 b);
void Input_SetVibrationStatus(s32 port, s32 on);
void Input_VibrateBuzz(s32 port, s32 on);

extern u8 pCtrlLayoutVis_Dual[3][19];
extern char *pCtrlActions[24];
#ifdef VERSION_RELEASE
extern char **pCurrentCtrlActions;
#define FE_CTRL_ACTIONS pCurrentCtrlActions
#else
#define FE_CTRL_ACTIONS pCtrlActions
#endif
extern char letterGrid[5][9];
void MemCrd_Update(void);
s32 MemCrd_SlotsLeftToScan(void);
MemCrd_SlotInfo *MemCrd_GetSlotInfo(s32 port, s32 slot);
s32 MemCrd_GetDir(s32 slot, s32 arg, const char *path, s32 arg3, s32 max, MemCrd_DirEntry *dir, s32 *count);
s32 MemCrd_ReadFile(s32 file, void *dst, s32 size, s32 *result);
s32 MemCrd_WriteFile(s32 file, void *src, s32 size, s32 *result, s32 arg);
s32 MemCrd_CloseFile(s32 file);
s32 MemCrd_Format(s32 slot, s32 arg);
s32 MemCrd_GetNewDirClusterSize(MemCrd_DirSize *used);
void FE_SetupGenImage(s32 a, s32 slot, s32 w, s32 h, s32 drawW, s32 drawH);
void FE_GetPassword(s32 arg);
u8 FE_VerifyPassword(char *password);
void FE_SetPassword(char *password);
extern u8 pChampPoints[8];
extern RaceStats gRaceStats[2];
extern DriverID pDriverID[36];
extern s32 playerStatY[9];
extern s32 statNameX, player1StatX, player2StatX;
s32 FE_FindPlayer(s32 player);
u8 FE_CheckLockingStatus(void);
void FE_RenderSplineMap(s32 group, s32 track, f32 x, f32 scale);
void FE_PrepareTrack(s32 a, s32 numPlayers, s32 c, f32 yaw, f32 pitch);
void FE_PrepareRace(s32 a);
s16 FE_CheckEventStatus(void);
void FE_SimulateTrack(s32 a);
void FE_RenderTrack(s32 a, s32 b, s32 c);
void FE_RenderCarModel(s32 slot, s32 a, s32 b);
void FE_LoadCarResource(s32 slot, s32 car, s32 skin);
void PR_vSetCurrentViewportFromCamera(struct Camera *camera);
void DL_vClearAllDisplayLists(void);
void ColGlow_RenderAllGlowInCurrentList(s32 arg);
s32 FE_GetStringWidth(const char *str);
f32 fabsf(f32 x);
f32 sinf(f32 x);
f32 cosf(f32 x);
void FE_RoamGrid(s32 a, s32 player);
void FE_DecorateString(s32 font, const char *str, s32 x, s32 y);
extern Variables *gGlobalsBuffer;
u8 UAudio_GetSfxVolume(void);
u8 UAudio_GetAnnouncerVolume(void);
u8 UAudio_GetEngineVolume(void);
u8 UAudio_GetMode(void);
void UAudEE_SendCommandsNow(void);

extern FE_TrackId pCupLayout[14][4];
typedef struct {
    f32 bars[3];
} FE_ClassStats;
#ifdef VERSION_RELEASE
extern FE_ClassStats pCarAbilities[14];
#else
extern FE_ClassStats pCarAbilities[13];
#endif
extern s32 *pTrkOrder;
extern s32 pTrkOrder_Normal[15], pTrkOrder_Stunt[3];
u8 FE_GetCarLock(s32 car, s32 player);
u8 FE_GetTrackLock(s32 group, s32 track);
void FE_GotoCar(s32 player, s32 car, s32 skin);
void FE_SetupCarImage(s32 picture, s32 slot);
s32 FE_SetupTrackImage(s32 track, s32 slot);
void FE_RenderCarSlots(s32 player, s32 first, s32 last, s32 moving);
void DL_vSetCurrentDisplayList(s32 list);
void DL_vSetDisplayListPosition(s32 a, f32 b);
void DL_vCopyAndAddDataToDisplayList(void *data, s32 n);

void FE_HandleET_MainOptions(void)
{
    FE_Manager *fe = pFEndData;
    s32 r, g, b;
    s32 i;

    if (fe->entering) {
        FE_SetupBackground(fe->mainBackground);
        FE_FindMenuSelection(fe->mainMenu, 7);
        fe->question = 0;
        fe->slideX = 300;
        gFEData.numPlayers = 2;
        gFEData.stuntChallenge = 0;
    }
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, fe->mainMenu[fe->sel].help, 33, 400, 36, 474, 0);
    if (fe->infoTime > 30) {
        FE_MenuInfo *info = fe->mainMenu[fe->sel].info;

        if (info) {
            FE_RenderMenuInfo(info->w * fe->infoTime / 1024, info->h * fe->infoTime / 1024, info->text);
        }
    }
    FE_SelectFont(1);
    for (i = 0; i < 7; i++) {
        char *tag;

        FE_FindPulse(&r, &g, &b, i == fe->sel);
        FE_RenderMenuItem(r, g, b, fe->mainMenu, i, 7);
        tag = NULL;
        switch (i) {
        case 2:
            tag = pLevelOfDifficulty[gFEData.difficulty];
            break;
        case 3:
            tag = pPowerUps[gFEData.powerUps];
            break;
        case 4:
            tag = NULL;
            break;
        }
        if (tag) {
            FE_RenderMenuTag(r, g, b, &fe->mainMenu[i], tag, 1);
        }
    }
    FE_SelectFont(1);
    FE_GrabInputs();
    if (fe->question == 1) {
        if (FE_RenderQuestion(0, 100, FE_FindTextRes(2800), NULL, -1) != -1) {
            fe->question = 0;
        }
    }
    /*
     * BUG (release and prototype): An "else" is missing before this test. While the message of question 1 is open,
     * the menu controls continue to operate. The player can move the selection and change options behind the message.
     */
    if (fe->question == 2) {
        if (FE_RenderQuestion(0, 100, FE_FindTextRes(2801), NULL, -1) != -1) {
            fe->question = 0;
        }
    } else if (!FE_Handle_BasicMenuControls(fe->mainMenu, 7)) {
        s32 dir = 0;
        s32 v;

        if (FE_CheckInput(PAD_LEFT, -1, 1)) {
            dir = -1;
        } else if (FE_CheckInput(PAD_RIGHT, -1, 1)) {
            dir = 1;
        }
        if (dir) {
            switch (fe->sel) {
            case 2:
                FE_STEP_OPTION(gFEData.difficulty, dir, 3);
                break;
            case 3:
                FE_STEP_OPTION(gFEData.powerUps, dir, 2);
                break;
            default:
                dir = 0;
                break;
            }
            fe->changed = dir;
        }
    } else if (fe->next == FE_SCREEN_RACE_SELECT) {
        if (fe->sel == 0) {
            if (fe->lastPlayer) {
                UAudio_AddCockpitSound(0x4C, -1);
                fe->question = 1;
                fe->next = -1;
            } else {
                gFEData.numPlayers = 1;
#ifdef VERSION_RELEASE
                gFEData.unk_234 = 0;
#endif
            }
        } else if (fe->sel == 1) {
            if (Input_GetPadType(0) > 1 && Input_GetPadType(1) > 1) {
                gFEData.numPlayers = 2;
#ifdef VERSION_RELEASE
                gFEData.unk_234 = 1;
#endif
            } else {
                UAudio_AddCockpitSound(0x4C, -1);
                fe->question = 2;
                fe->next = -1;
            }
        }
    }
    FE_ReleaseInputs();
}

void FE_HandleET_RaceSelect(void)
{
    s32 player;
    s32 r, g, b;
    s32 i;
    s32 n;
    char *tag;
    s32 v;
    FE_Manager *fe;
    FE_MenuItem *menu;
    u8 numPlayers;

    fe = pFEndData;
    numPlayers = gFEData.numPlayers;
    player = numPlayers == 1 ? 0 : -1;

    if (numPlayers == 1) {
        menu = fe->raceMenu1;
        n = 5;
    } else {
        menu = fe->raceMenu2;
        n = 5;
    }
    if (fe->entering) {
        FE_SetupBackground(14);
        FE_FindMenuSelection(menu, n);
        fe->question = 0;
    }
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, menu[fe->sel].help, 33, 400, 36, 474, 0);
    if (fe->infoTime > 30) {
        FE_MenuInfo *info = menu[fe->sel].info;

        if (info) {
            s32 k;

            if (fe->sel < 2) {
                k = (u8)(fe->sel ? gFEData.champRace[numPlayers - 1] : gFEData.singleRace[numPlayers - 1]);
            } else {
                k = 0;
            }
            FE_RenderMenuInfo(info[k].w * fe->infoTime / 1024, info[k].h * fe->infoTime / 1024, info[k].text);
        }
    }
    for (i = 0; i < n; i++) {
        FE_FindPulse(&r, &g, &b, i == fe->sel);
        v = (u8)(i ? gFEData.champRace[numPlayers - 1] : gFEData.singleRace[numPlayers - 1]);
        if (numPlayers == 2 && i < 2) {
            tag = i ? pRaceType2_Champ[v] : pRaceType2_Single[v];
        } else {
            tag = NULL;
        }
        FE_RenderMenuItem(r, g, b, menu, i, n);
        if (tag) {
            FE_RenderMenuTag(r, g, b, &menu[i], tag, 1);
        }
    }
    FE_GrabInputs();
    if (fe->question == 1) {
        if (FE_RenderQuestion(0, 0, FE_FindTextRes(2200), NULL, player) != -1) {
            fe->question = 0;
        }
    } else if (!FE_Handle_BasicMenuControls(numPlayers == 1 ? fe->raceMenu1 : fe->raceMenu2, n)) {
        i = 0;

        if (numPlayers == 1) {
            i = 0;
        } else if (FE_CheckInput(PAD_LEFT, player, 1)) {
            i = -1;
        } else if (FE_CheckInput(PAD_RIGHT, player, 1)) {
            i = 1;
        }
        if (i) {
            switch (fe->sel) {
            case 0:
                v = gFEData.singleRace[numPlayers - 1] + i;
                v = WRAP(v, 2);
                gFEData.singleRace[numPlayers - 1] = v;
                break;
            case 1:
                v = gFEData.champRace[numPlayers - 1] + i;
                v = WRAP(v, 2);
                gFEData.champRace[numPlayers - 1] = v;
                break;
            default:
                i = 0;
                break;
            }
            fe->changed = i;
            if (i) {
                pFEndData->infoTime = -0x1000;
                pFEndData->unk_0CE = 1;
            }
        }
    } else if (fe->next == FE_SCREEN_CAR_SELECT) {
        fe->pickTeammate = 0;
        fe->pickRivals = 0;
        if (numPlayers == 1) {
            switch (fe->sel) {
            case 0:
                gFEData.raceType = gFEData.singleRace[0];
                if (gFEData.raceType == FE_RACE_SINGLE) {
                    fe->numRivals = gFEData.raceOptions1[FE_OPTION1_VEHICLES] - 1;
                }
                fe->pickRivals = gFEData.raceOptions1[FE_OPTION1_SELECT_OPPONENTS];
                break;
            case 1:
                gFEData.raceType = gFEData.champRace[0] + FE_RACE_CHAMP;
                if (gFEData.raceType == FE_RACE_CHAMP_CYBER) {
                    fe->pickTeammate = 1;
                }
                break;
            case 2:
                gFEData.raceType = FE_RACE_STUNT;
                break;
            case 3:
                gFEData.raceType = FE_RACE_SHOWDOWN;
                fe->numRivals = 1;
                fe->pickRivals = 1;
                break;
            }
        } else {
            switch (fe->sel) {
            case 0:
                gFEData.raceType = gFEData.singleRace[1] + FE_RACE_2P_SINGLE;
                if (gFEData.raceType == FE_RACE_2P_SINGLE) {
                    fe->numRivals = gFEData.raceOptions2[FE_OPTION2_VEHICLES] - 2;
                } else if (gFEData.raceType == FE_RACE_2P_COOP) {
                    fe->numRivals = gFEData.raceOptions2[FE_OPTION2_TEAMS] * 2 - 2;
                }
                fe->pickRivals = gFEData.raceOptions2[FE_OPTION2_SELECT_OPPONENTS];
                break;
            case 1:
                gFEData.raceType = gFEData.champRace[1] + FE_RACE_2P_CHAMP;
                break;
            case 2:
                gFEData.raceType = FE_RACE_2P_STUNT;
                break;
            case 3:
                gFEData.raceType = FE_RACE_2P_SHOWDOWN;
                fe->numRivals = 0;
                break;
            }
        }
        gFEData.raceMenuSel = fe->sel;
    }
    FE_ReleaseInputs();
}

void FE_HandleET_RaceOptions(void)
{
    static u8 gRaceOptionMenuLookUp[2][2] = { { 1, 2 }, { 2, 3 } };
    s32 r, g, b;
    s16 i;
    s32 player;
    s32 numPlayers;
    char tag[20];
    FE_Manager *fe;
    FE_MenuItem *menu;
    s32 dir;
    s16 n;
    s8 *options;
    s32 sel;

    numPlayers = gFEData.numPlayers;
    fe = pFEndData;
    if (numPlayers == 1) {
        player = 0;
    } else {
        player = -1;
    }
    sel = fe->sel;
    if (numPlayers == 1) {
        menu = fe->raceOptions1;
        n = 3;
    } else {
        menu = fe->raceOptions2;
        n = 4;
    }
    if (fe->entering) {
        FE_SetupBackground(11);
        FE_FindMenuSelection(menu, n);
    }
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, menu[sel].help, 33, 400, 36, 474, 0);
    if (fe->infoTime > 30) {
        FE_MenuInfo *info = menu[sel].info;

        if (info) {
            FE_RenderMenuInfo(fe->infoTime * info->w / 1024, fe->infoTime * info->h / 1024, info->text);
        }
    }
    if (numPlayers == 1) {
        options = gFEData.raceOptions1;
    } else {
        options = gFEData.raceOptions2;
    }
    {
        static FE_OptionRange gRaceOptionsLookUp[2][5] = {
            { { 1, 8 }, { 1, 8 }, { 0, 1 } },
            { { 2, 8 }, { 1, 4 }, { 1, 8 }, { 0, 1 } },
        };

        for (i = 0; i < n; i++) {
            u8 *lookup = gRaceOptionMenuLookUp[numPlayers - 1];

            FE_FindPulse(&r, &g, &b, i == sel);
            FE_RenderMenuItem(r, g, b, menu, i, n);
            if (i <= lookup[0]) {
                sprintf(tag, "%i", options[i]);
            } else if (i == lookup[1]) {
                sprintf(tag, options[i] ? FE_FindTextRes(4005) : FE_FindTextRes(4006));
            }
            FE_RenderMenuTag(r, g, b, &menu[i], tag, 1);
        }
        FE_GrabInputs();
        dir = FE_Handle_BasicMenuControls(menu, n);
        if (dir == 0) {
            if (FE_CheckInput(PAD_LEFT, player, 1)) {
                dir = -1;
            } else if (FE_CheckInput(PAD_RIGHT, player, 1)) {
                dir = 1;
            }
            if (dir) {
                FE_OptionRange *range;
                s32 v;

                options += sel;
                range = &gRaceOptionsLookUp[numPlayers - 1][sel];
                v = (s16)(*options + (s16)dir);
                *options = v < range->min ? range->max + 1 - (range->min - v) : (v >= range->max + 1 ? range->min + (v - (range->max + 1)) : v);
                fe->changed = 1;
            }
        }
    }
    FE_ReleaseInputs();
}

void FE_HandleET_GameOptions(void)
{
    FE_Manager *fe = pFEndData;
    s32 r, g, b;
    s32 i, v;
    s32 dir;

    if (fe->entering) {
        FE_SetupBackground(15);
        FE_FindMenuSelection(fe->gameMenu, 6);
        gFEData.numPlayers = 2;
        fe->question = -1;
        fe->numNames = 0;
    }
    FE_RenderBackground(20000);
    if (fe->infoTime > 30) {
        FE_MenuInfo *info = fe->gameMenu[fe->sel].info;

        if (info) {
            FE_RenderMenuInfo(info->w * fe->infoTime / 1024, info->h * fe->infoTime / 1024, info->text);
        }
    }
    FE_RenderHelp(0, fe->gameMenu[fe->sel].help, 33, 400, 36, 474, 0);
    for (i = 0; i < 6; i++) {
        char *tag;

        FE_FindPulse(&r, &g, &b, i == fe->sel);
        FE_RenderMenuItem(r, g, b, fe->gameMenu, i, 6);
        tag = NULL;
        switch (i) {
        case 1:
            tag = pSetName[gFEData.setName];
            break;
        case 2:
            tag = pLoadSave[gFEData.loadSave];
            break;
        case 3:
            tag = pClear[gFEData.clear];
            break;
        case 4:
            tag = pMirror[gFEData.lookBack];
            break;
        }
        if (tag) {
            FE_RenderMenuTag(r, g, b, &fe->gameMenu[i], tag, 1);
        }
    }
    FE_GrabInputs();
    if (fe->numNames == 1) {
        if (FE_RenderQuestion(0, 100, FE_FindTextRes(2800), NULL, -1) != -1) {
            fe->numNames = 0;
        }
    } else if (fe->numNames == 2) {
        if (FE_RenderQuestion(0, 100, FE_FindTextRes(2801), NULL, -1) != -1) {
            fe->numNames = 0;
        }
    } else if (fe->question != -1) {
        if (fe->question < 2) {
            if (fe->question == 0) {
                v = FE_RenderQuestion(0, 100, FE_FindTextRes(2300), &gFEData.answer, -1);
            } else {
                v = FE_RenderQuestion(0, 100, FE_FindTextRes(2301), &gFEData.answer, -1);
            }
            if (v != -1) {
                if (v) {
#ifdef VERSION_RELEASE
                    FE_ClearRecords(fe->question, 0);
#else
                    FE_ClearRecords(fe->question);
#endif
                    fe->questionOpen = 1;
                    fe->question += 10;
                } else {
                    fe->question = -1;
                }
            }
        } else {
            if (fe->question == 10) {
                v = FE_RenderQuestion(0, 100, FE_FindTextRes(2302), NULL, -1);
            } else {
                v = FE_RenderQuestion(0, 100, FE_FindTextRes(2303), NULL, -1);
            }
            if (v != -1) {
                fe->question = -1;
            }
        }
    } else {
        dir = FE_Handle_BasicMenuControls(fe->gameMenu, 6);
        if (dir == 0) {
            if (FE_CheckInput(PAD_LEFT, -1, 1)) {
                dir = -1;
            } else if (FE_CheckInput(PAD_RIGHT, -1, 1)) {
                dir = 1;
            }
            if (dir) {
                switch (fe->sel) {
                case 1:
                    FE_STEP_OPTION(gFEData.setName, dir, 2);
                    break;
                case 2:
                    FE_STEP_OPTION(gFEData.loadSave, dir, 2);
                    break;
                case 3:
                    FE_STEP_OPTION(gFEData.clear, dir, 2);
                    break;
                case 4:
                    FE_STEP_OPTION(gFEData.lookBack, dir, 2);
                    break;
                default:
                    dir = 0;
                    break;
                }
                fe->changed = dir;
            }
        } else if (dir == -1) {
            if (fe->sel == 3) {
                gFEData.answer = 0;
                fe->question = gFEData.clear;
                UAudio_AddCockpitSound(0x48, -1);
            } else if (fe->sel == 2) {
                if (gFEData.loadSave == 0) {
                    fe->next = FE_SCREEN_MEMORY_CARD;
                } else if (gFEData.loadSave == 1) {
                    fe->next = FE_SCREEN_PASSWORD;
                }
            }
        } else if (fe->next == FE_SCREEN_SET_NAME) {
            if (gFEData.setName == 0 && fe->lastPlayer) {
                fe->numNames = 1;
                fe->next = -1;
                UAudio_AddCockpitSound(0x4C, -1);
            } else if (gFEData.setName + 1 == 2 && !(Input_GetPadType(0) > 1 && Input_GetPadType(1) > 1)) {
                fe->numNames = 2;
                fe->next = -1;
                UAudio_AddCockpitSound(0x4C, -1);
            } else {
                gFEData.numPlayers = gFEData.setName + 1;
                for (i = 0; i < gFEData.numPlayers; i++) {
                    fe->namePrompt[i] = 0;
                }
            }
        }
    }
    FE_ReleaseInputs();
}

void FE_HandleET_AudioOptions(void)
{
    s32 v;
    s32 r;
    s32 i;
#ifdef VERSION_RELEASE
    s32 sound;
#endif
    s32 g;
    s32 dir;
    s32 b;
#ifdef VERSION_RELEASE
    s32 channel;
#endif
    FE_Manager *fe;
    u8 stop;
#ifdef VERSION_RELEASE
    u8 repeat;
#endif

    fe = pFEndData;
    stop = 0;

    if (fe->entering) {
        FE_SetupBackground(18);
        FE_FindMenuSelection(fe->audioMenu, 6);
        FE_SetupTXFImage(144, 16, 1, 0, 16, 16, 16, 16);
        if (!(u8)Stream_IsMusicActive()) {
            Stream_StartMusic(0);
        }
    }
    FE_RenderBackground(20000);
    if (fe->infoTime > 30) {
        FE_MenuInfo *info = fe->audioMenu[fe->sel].info;

        if (info) {
            FE_RenderMenuInfo(info->w * fe->infoTime / 1024, info->h * fe->infoTime / 1024, info->text);
        }
    }
    FE_RenderHelp(0, fe->audioMenu[fe->sel].help, 33, 400, 36, 474, 0);
    for (i = 0; i < 6; i++) {
        FE_FindPulse(&r, &g, &b, i == fe->sel);
        FE_RenderMenuItem(r, g, b, fe->audioMenu, i, 6);
        if (i < 4) {
            FE_FillRect(50, 50, 50, fe->audioMenu[i].x + 220, fe->audioMenu[i].y + 3,
                        fe->audioMenu[i].x + 305, fe->audioMenu[i].y + 23, -211);
            FE_FrameRect(150, 140, 90, fe->audioMenu[i].x + 220, fe->audioMenu[i].y + 3,
                         fe->audioMenu[i].x + 305, fe->audioMenu[i].y + 23, 1, -256);
            FE_RenderImage(0, fe->audioMenu[i].x + 222 + gFEData.volume[i] * 65 / 127, fe->audioMenu[i].y + 5,
                           fe->audioMenu[i].x + 238 + gFEData.volume[i] * 65 / 127, fe->audioMenu[i].y + 21, 0.0f);
        } else {
            char *tag = NULL;

            switch (i) {
            case 4:
                tag = pVoiceFrequency[gFEData.voiceFrequency];
                break;
            case 5:
                tag = pSoundMode[gFEData.soundMode];
                break;
            }
            if (tag) {
                FE_RenderMenuTag(r, g, b, &fe->audioMenu[i], tag, 1);
            }
        }
    }
    FE_GrabInputs();
    if (!FE_Handle_BasicMenuControls(fe->audioMenu, 6)) {
#ifdef VERSION_RELEASE
        repeat = fe->sel >= 4;
#else
        u8 repeat = fe->sel >= 4;

#endif
        dir = 0;
        if (FE_CheckInput(PAD_LEFT, -1, repeat)) {
            dir = -1;
        } else if (FE_CheckInput(PAD_RIGHT, -1, repeat)) {
            dir = 1;
        }
        if (dir) {
            if (fe->sel == 4) {
                FE_STEP_OPTION(gFEData.voiceFrequency, dir, 4);
                fe->changed = 1;
            } else if (fe->sel == 5) {
                FE_STEP_OPTION(gFEData.soundMode, dir, 3);
                UAudio_SetMode(gFEData.soundMode);
                fe->changed = 1;
            } else {
                v = gFEData.volume[fe->sel] + dir;
                gFEData.volume[fe->sel] = v < 0 ? 0 : (v > 127 ? 127 : v);
                if (fe->sel == 2) {
                    UAudio_SetMusicVolume(gFEData.volume[fe->sel]);
                } else {
                    if (fe->sel == 0) {
                        UAudio_SetSfxVolume(gFEData.volume[fe->sel]);
#ifdef VERSION_RELEASE
                        sound = 0x4A;
                        channel = 1;
#endif
                    } else if (fe->sel == 3) {
                        UAudio_SetAnnouncerVolume(gFEData.volume[fe->sel]);
#ifdef VERSION_RELEASE
                        sound = 0x5B;
                        channel = 4;
#endif
                    } else if (fe->sel == 1) {
                        UAudio_SetEngineVolume(gFEData.volume[fe->sel]);
#ifdef VERSION_RELEASE
                        sound = 0x5A;
                        channel = 5;
#endif
                    }
#ifdef VERSION_RELEASE
                    if (fe->loopSound == -1) {
                        UAudio_AddCockpitSound(sound, channel);
                        fe->loopSound = 1;
                    }
#endif
                }
            }
        }
    } else if (fe->sel != fe->prevSel) {
        stop = 1;
    }
    FE_ReleaseInputs();
    if (fe->leaving) {
        if (!UAudio_GetMusicVolume() && (u8)Stream_IsMusicActive() == 1) {
            UAudio_StopStreamingMusic(0);
        }
        stop = 1;
    }
    if (stop && fe->loopSound != -1) {
#ifdef VERSION_RELEASE
        UAudio_StopCockpitSound(fe->loopSound);
#else
        UAudio_DelTravelSound(fe->loopSound);
#endif
        fe->loopSound = -1;
    }
}

void FE_HandleET_Password(void)
{
    char letter[2];
    s32 r, g, b;
    char text[40];
    FE_Manager *fe;
    s32 i;
    s32 len;

    fe = pFEndData;
    if (fe->entering) {
        FE_SetupBackground(13);
        FE_SetupGenImage(0, 0, 192, 128, 190, 115);
        FE_GetPassword(-1);
        fe->message = NULL;
        fe->question = 0;
        fe->unk_9EE = 0;
        fe->column[0] = 0;
        fe->row[0] = 0;
        fe->names[0][0] = 0;
    }
    FE_FindPulse(&r, &g, &b, 1);
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, pButtonHelp[4], 33, 400, 36, 474, 0);
    len = strlen(fe->names[0]);
    if (strcmp(fe->currentPassword, FE_FindTextRes(2120))) {
        strcpy(text, FE_FindTextRes(2103));
        strcat(text, fe->currentPassword);
        FE_DecorateString(2, text, 255, 335);
    }
    FE_RenderImage(0, 161.0f, 110.0f, 351.0f, 225.0f, 0.0f);
    FE_DecorateFrame(0, 0, 0, 161, 110, 351, 226, 1);
    if (!fe->message) {
        s32 x0;
        s32 y0;
        s32 x1;
        s32 y1;

        if (fe->row[0] < 4) {
            i = 1;
        } else {
            i = 3;
        }
        x0 = (s16)(fe->column[0] * 21 + 161);
        y0 = (s16)(fe->row[0] * 23 + 110);
        x1 = (s16)(fe->column[0] * 21 + 161 + i * 21);
        y1 = (s16)(fe->row[0] * 23 + 133);
        FE_FillRect(128, 128, 128, x0, y0, x1 - 1, y1 - 1, -(r * 4 + 1));
        FE_FrameRect(r * 3, g * 3, b * 8, x0, y0, x1, y1, 2, 0);
    }
    FE_FillRect(5, 5, 5, 160, 266, 350, 298, -161);
    FE_DecorateFrame(200, 200, 276, 160, 265, 350, 298, 0);
    FE_SelectFont(0);
    FE_SetFontDropShadow(2.0f, 0.8f);
    FE_SetFontGlow(0.2f);
    FO_vSetCurrentScaleFactor(1.1f, 1.22f);
    letter[1] = 0;
    for (i = 0; i < 9; i++) {
        FE_FillRect(192, 226, 192, i * 20 + 166, 270, i * 20 + 185, 295, 0);
        FE_FrameRect(0, 0, 0, i * 20 + 165, 270, i * 20 + 185, 294, 1, 0);
        if (i < len) {
            letter[0] = fe->names[0][i];
            FE_DrawString(210, 210, 210, letter, i * 20 + 173, 273, 1);
        }
    }
    FE_SetFontGlow(0.0f);
    FE_SelectFont(0);
    FE_SetFontDropShadow(0.0f, 0.0f);
    if (len < 9 && !fe->message) {
        FE_FillRect(r * 2 + 20, g * 2 + 20, b * 2 + 120, len * 20 + 167, 273, len * 20 + 184, 292, 0);
    }
    FE_GrabInputs();
    if (fe->message) {
        if (fe->question) {
            s32 answer = FE_RenderQuestion(154, 171, fe->message, &gFEData.answer, -1);

            if (answer != -1) {
                if (answer) {
                    FE_SetPassword(fe->names[0]);
                    fe->next = 0;
                } else {
                    fe->question = 0;
                }
                fe->message = NULL;
            }
        } else if (FE_RenderQuestion(154, 171, fe->message, NULL, -1) != -1) {
            fe->message = NULL;
        }
    } else if (FE_CheckInput(PAD_CROSS, -1, 1)) {
        if (fe->row[0] == 4) {
            if (fe->column[0] == 0) {
                if (strlen(fe->names[0]) < 9) {
                    fe->names[0][strlen(fe->names[0]) + 1] = 0;
                    fe->names[0][strlen(fe->names[0])] = ' ';
                    UAudio_AddCockpitSound(0x57, -1);
                } else {
                    UAudio_AddCockpitSound(0x4C, -1);
                }
            } else if (fe->column[0] == 3) {
                if (strlen(fe->names[0])) {
                    fe->names[0][strlen(fe->names[0]) - 1] = 0;
                    UAudio_AddCockpitSound(0x5C, -1);
                }
            } else if (fe->column[0] == 6) {
                if (len < 9) {
                    fe->message = FE_FindTextRes(2102);
                    UAudio_AddCockpitSound(0x4C, -1);
                } else if (FE_VerifyPassword(fe->names[0])) {
                    gFEData.answer = 0;
                    fe->question = 1;
                    fe->message = FE_FindTextRes(2101);
                    UAudio_AddCockpitSound(0x4D, -1);
                } else {
                    fe->message = FE_FindTextRes(2100);
                    UAudio_AddCockpitSound(0x4C, -1);
                }
            }
        } else if (fe->column[0] != 255) {
            if (len < 9) {
                fe->names[0][len + 1] = 0;
                fe->names[0][len] = letterGrid[fe->row[0]][fe->column[0]];
                if (fe->names[0][strlen(fe->names[0]) - 1] < '0' || fe->names[0][strlen(fe->names[0]) - 1] > '9') {
                    fe->names[0][strlen(fe->names[0]) - 1] -= 0x20;
                }
                UAudio_AddCockpitSound(0x48, -1);
            } else {
                UAudio_AddCockpitSound(0x4C, -1);
            }
        }
    } else if (FE_CheckInput(PAD_TRIANGLE, -1, 1)) {
        fe->next = 0;
    } else {
        FE_RoamGrid(0, -1);
    }
    FE_ReleaseInputs();
}

STATIC void FE_MemCardStoreData(void)
{
    FE_SaveData *save = &gFEData.save;
    s32 i, j, k;
    u16 checksum, sum;

    Mem_set(save, 0, sizeof(FE_SaveData));
    save->version = 8;
    for (i = 0; i < 2; i++) {
        save->names[i] = gFEData.names[i];
    }
    save->grandChampion = gFEData.grandChampion;
    save->locks = gFEData.locks;
    save->difficulty = gFEData.difficulty;
    save->powerUps = gFEData.powerUps;
    save->setName = gFEData.setName;
    save->loadSave = gFEData.loadSave;
    save->clear = gFEData.clear;
    save->lookBack = gFEData.lookBack;
    for (i = 0; i < 3; i++) {
        save->hudDetail[i] = gFEData.hudDetail[i];
        save->camera[i] = gFEData.camera[i];
    }
    for (i = 0; i < 2; i++) {
        save->singleRace[i] = gFEData.singleRace[i];
        save->champRace[i] = gFEData.champRace[i];
    }
    for (i = 0; i < 3; i++) {
        save->raceOptions1[i] = gFEData.raceOptions1[i];
    }
    for (i = 0; i < 4; i++) {
        save->raceOptions2[i] = gFEData.raceOptions2[i];
    }
    for (i = 0; i < 2; i++) {
        save->playerCar[i] = gFEData.playerCar[i];
        save->playerSkin[i] = gFEData.playerSkin[i];
        save->teammateCar[i] = gFEData.teammateCar[i];
        save->teammateSkin[i] = gFEData.teammateSkin[i];
    }
    for (i = 0; i < 7; i++) {
        save->rivalCar[i] = gFEData.rivalCar[i];
        save->rivalSkin[i] = gFEData.rivalSkin[i];
    }
    save->locale = gFEData.locale;
    save->track = gFEData.track;
    save->cup = gFEData.cup;
    save->raceLocale = gFEData.raceLocale;
    save->raceTrack = gFEData.raceTrack;
    save->stuntLocale = gFEData.stuntLocale;
    save->stuntTrack = gFEData.stuntTrack;
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 11; k++) {
                save->raceRecords[i][j][k] = gFEData.raceRecords[i][j][k];
            }
        }
    }
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 10; k++) {
                save->stuntRecords[i][j][k] = gFEData.stuntRecords[i][j][k];
            }
        }
    }
    for (i = 0; i < 7; i++) {
        save->volume[i] = gFEData.volume[i];
    }
    save->soundMode = gFEData.soundMode;
    save->voiceFrequency = gFEData.voiceFrequency;
    for (i = 0; i < 2; i++) {
        save->controllerType[i] = gFEData.controllerType[i];
        save->controllerConfig[i] = gFEData.controllerConfig[i];
        save->vibration[i] = gFEData.vibration[i];
    }
    save->hallCup = gFEData.hallCup;
    save->hallTable = gFEData.hallTable;
    for (i = 0; i < 13; i++) {
        for (j = 0; j < 5; j++) {
            save->champs1[i][j] = gFEData.champs1[i][j];
            save->champs2[i][j] = gFEData.champs2[i][j];
        }
    }
    save->sum = 0;
    save->checksum = 0;
    checksum = sum = 0;
    FE_SUM_SAVE(save, sum, checksum);
    save->checksum = checksum;
    save->sum = sum;
}

STATIC void FE_MemCardSetTitle(void)
{
    u16 *dst;
    u8 *src = (u8 *)"Rumble Racing";
    s32 n, i;

    gFEData.title = NULL;
    gFEData.title = Circular_MemAllocFunc((strlen((char *)src) + 1) * 2, 2, 0);
    Mem_set(gFEData.title, 0, (strlen((char *)src) + 1) * 2);
    n = strlen((char *)src);
    dst = gFEData.title;
    for (i = 0; i < n; i++) {
        *dst = MemCrd_AsciiToSjis(*src);
        src++;
        dst++;
    }
}

STATIC s32 FE_MemCardStartSave(void)
{
    static s32 bgcolor[4][4] = { { 0x80, 0, 0, 0 }, { 0, 0x80, 0, 0 }, { 0, 0, 0x80, 0 }, { 0x80, 0x80, 0x80, 0 } };
    static f32 lightdir[3][4] = { { 0.5f, 0.5f, 0.5f, 0.0f }, { 0.0f, -0.4f, -0.1f, 0.0f }, { -0.5f, -0.5f, 0.5f, 0.0f } };
    static f32 lightcol[3][4] = { { 0.48f, 0.48f, 0.03f, 0.0f }, { 0.5f, 0.33f, 0.2f, 0.0f }, { 0.14f, 0.14f, 0.38f, 0.0f } };
    static f32 ambient[4] = { 0.5f, 0.5f, 0.5f, 0.0f };
    FE_Manager *fe = pFEndData;

    strcpy((char *)fe->iconSys, "PS2D");
    *(u16 *)&fe->iconSys[6] = strlen("Rumble Racing") * 2;
    *(s32 *)&fe->iconSys[0xC] = 0x60;
    Mem_cpy(&fe->iconSys[0x10], bgcolor, 0x40);
    Mem_cpy(&fe->iconSys[0x50], lightdir, 0x30);
    Mem_cpy(&fe->iconSys[0x80], lightcol, 0x30);
    Mem_cpy(&fe->iconSys[0xB0], ambient, 0x10);
    FE_MemCardSetTitle();
    strcpy((char *)&fe->iconSys[0xC0], (char *)gFEData.title);
    strcpy((char *)&fe->iconSys[0x104], "icon1.ico");
    strcpy((char *)&fe->iconSys[0x144], "icon2.ico");
    strcpy((char *)&fe->iconSys[0x184], "icon3.ico");
    Circular_MemFreeFunc(gFEData.title);
    FE_MemCardStoreData();
    if (gFEData.cardFiles >= -1) {
        if (gFEData.cardFiles == FE_SAVE_FILE_NONE) {
            if ((u8)MemCrd_MakeDir(gFEData.slot, 0, "/BASLUS-20174RUMRAC")) {
                return 0;
            }
        } else {
            if ((u8)MemCrd_ChangeDir(gFEData.slot, 0, "/", 0)) {
                return 0;
            }
        }
        gFEData.step = 16;
#ifdef VERSION_RELEASE
    } else if (gFEData.numDirEntries > 2) {
#else
        /*
     * PROBABLE FIXED BUG (prototype only): The directory list includes the entries "." and "..". For an empty save
     * directory, the prototype tries to delete ".." and never deletes the directory. The release deletes the
     * directory when the list has 2 entries or fewer.
     */
    } else if (gFEData.numDirEntries) {
#endif
        sprintf(fe->fileName, "%s/%s", "/BASLUS-20174RUMRAC",
                gFEData.dir[gFEData.numDirEntries - 1].name);
        MemCrd_DeleteFile(gFEData.slot, 0, fe->fileName);
        gFEData.step = gFEData.numDirEntries + 15;
    } else {
        MemCrd_DeleteFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC");
        gFEData.step = 17;
    }
#ifdef VERSION_RELEASE
    fe->numSteps = gFEData.step;
#endif
    return 1;
}

STATIC void FE_MemCardRestoreData(void)
{
    FE_SaveData *save = &gFEData.save;
    s32 i, j, k;
    u16 checksum, sum, savedChecksum, savedSum;

    savedChecksum = save->checksum;
    savedSum = save->sum;
    checksum = sum = save->checksum = save->sum = 0;
    FE_SUM_SAVE(save, sum, checksum);
    if (save->version != 8 || savedChecksum != checksum || savedSum != sum) {
        gFEData.operation = FE_CARD_OP_LOAD_FAILED;
        return;
    }
    for (i = 0; i < 2; i++) {
        gFEData.names[i] = save->names[i];
    }
    gFEData.grandChampion = save->grandChampion;
    gFEData.locks = save->locks;
    gGlobalsBuffer->easterEggs = 0;
    gFEData.difficulty = save->difficulty;
    gFEData.powerUps = save->powerUps;
    gFEData.setName = save->setName;
    gFEData.loadSave = save->loadSave;
    gFEData.clear = save->clear;
    gFEData.lookBack = save->lookBack;
    for (i = 0; i < 3; i++) {
        gFEData.hudDetail[i] = save->hudDetail[i];
        gFEData.camera[i] = save->camera[i];
    }
    for (i = 0; i < 2; i++) {
        gFEData.singleRace[i] = save->singleRace[i];
        gFEData.champRace[i] = save->champRace[i];
    }
    for (i = 0; i < 3; i++) {
        gFEData.raceOptions1[i] = save->raceOptions1[i];
    }
    for (i = 0; i < 4; i++) {
        gFEData.raceOptions2[i] = save->raceOptions2[i];
    }
    for (i = 0; i < 2; i++) {
        gFEData.playerCar[i] = save->playerCar[i];
        gFEData.playerSkin[i] = save->playerSkin[i];
        gFEData.teammateCar[i] = save->teammateCar[i];
        gFEData.teammateSkin[i] = save->teammateSkin[i];
    }
    for (i = 0; i < 7; i++) {
        gFEData.rivalCar[i] = save->rivalCar[i];
        gFEData.rivalSkin[i] = save->rivalSkin[i];
    }
    gFEData.locale = save->locale;
    gFEData.track = save->track;
    gFEData.cup = save->cup;
    gFEData.raceLocale = save->raceLocale;
    gFEData.raceTrack = save->raceTrack;
    gFEData.stuntLocale = save->stuntLocale;
    gFEData.stuntTrack = save->stuntTrack;
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 11; k++) {
                gFEData.raceRecords[i][j][k] = save->raceRecords[i][j][k];
            }
        }
    }
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 10; k++) {
                gFEData.stuntRecords[i][j][k] = save->stuntRecords[i][j][k];
            }
        }
    }
    UAudio_SetMusicVolume(save->volume[2]);
    UAudio_SetSfxVolume(save->volume[0]);
    UAudio_SetAnnouncerVolume(save->volume[3]);
    UAudio_SetEngineVolume(save->volume[1]);
    UAudio_SetMode(save->soundMode);
    gFEData.volume[2] = UAudio_GetMusicVolume();
    gFEData.volume[0] = UAudio_GetSfxVolume();
    gFEData.volume[3] = UAudio_GetAnnouncerVolume();
    gFEData.volume[1] = UAudio_GetEngineVolume();
    gFEData.soundMode = UAudio_GetMode();
    gFEData.voiceFrequency = save->voiceFrequency;
    /*
     * FIXED BUG (prototype only): The prototype sets the loaded music volume, but it does not start the music. If the
     * music was off before the load, the menu stays silent until another action starts the music. The release starts
     * or stops the music to agree with the loaded volume.
     */
#ifdef VERSION_RELEASE
    if (UAudio_GetMusicVolume()) {
        if (!(u8)Stream_IsMusicActive()) {
            Stream_StartMusic(0);
        }
    } else if (Stream_IsMusicActive()) {
        UAudio_StopStreamingMusic(0);
    }
#endif
    for (i = 0; i < 2; i++) {
        gFEData.controllerType[i] = save->controllerType[i];
        gFEData.controllerConfig[i] = save->controllerConfig[i];
        gFEData.vibration[i] = save->vibration[i];
    }
    gFEData.hallCup = save->hallCup;
    gFEData.hallTable = save->hallTable;
    for (i = 0; i < 13; i++) {
        for (j = 0; j < 5; j++) {
            gFEData.champs1[i][j] = save->champs1[i][j];
            gFEData.champs2[i][j] = save->champs2[i][j];
        }
    }
#ifdef VERSION_RELEASE
    UAudEE_SendCommandsNow();
#endif
}

STATIC s32 FE_MemCardStartLoad(void)
{
    if ((u8)MemCrd_OpenFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC/BASLUS-20174RUMRAC", 1, &gFEData.file)) {
        return 0;
    }
    gFEData.step = 3;
    return 1;
}

s32 FE_MemCardUpdateStatus(void)
{
    s32 state;
    FE_Manager *fe = pFEndData;
    s32 i;

    MemCrd_Update();
    if (gFEData.slot < 0) {
        if (gFEData.slot == -1) {
            if (gFEData.scansToWait) {
                gFEData.scansToWait--;
            }
            MemCrd_ScanAllSlots();
            gFEData.slot = -3;
        } else if (gFEData.slot < -1) {
            gFEData.slot = -1 - MemCrd_SlotsLeftToScan();
#ifdef VERSION_RELEASE
            if (gFEData.slot == -1) {
                fe->slotInfo = MemCrd_GetSlotInfo(0, 0);
                if (fe->slotInfo->type == MEMCRD_TYPE_PS2) {
                    gFEData.slot = 0;
                }
            }
#else
            fe->slotInfo = MemCrd_GetSlotInfo(0, 0);
            if (fe->slotInfo->type == MEMCRD_TYPE_PS2) {
                gFEData.slot = 0;
            }
#endif
        }
        gFEData.cardState = FE_CARD_NONE;
        gFEData.dirState = FE_DIR_NOT_READ;
        gFEData.operation = FE_CARD_OP_IDLE;
    } else if (gFEData.slot >= 0) {
        if (gFEData.scansToWait) {
            gFEData.scansToWait--;
        }
        fe->slotInfo = MemCrd_GetSlotInfo(gFEData.slot, 0);
        state = FE_CARD_CHECKING;
        if (fe->slotInfo->type == MEMCRD_TYPE_PS2) {
            if (fe->slotInfo->formatted == 0) {
                state = FE_CARD_UNFORMATTED;
            } else if (gFEData.cardState == FE_CARD_NONE) {
                state = FE_CARD_CHECKING;
            } else if (gFEData.operation == FE_CARD_OP_SAVING) {
                state = FE_CARD_SAVING;
            } else if (gFEData.operation == FE_CARD_OP_LOADING) {
                state = FE_CARD_LOADING;
            } else {
                state = FE_CARD_READY;
            }
        } else {
            state = FE_CARD_NONE;
            gFEData.slot = -1;
        }
        if (state != gFEData.cardState) {
            gFEData.prevCardState = gFEData.cardState;
            gFEData.cardState = state;
            switch (state) {
            case FE_CARD_NONE:
            default:
                if (gFEData.dirState == FE_DIR_FORMATTING) {
                    gFEData.operation = FE_CARD_OP_LOAD_ABORTED;
                } else if (gFEData.operation == FE_CARD_OP_SAVING) {
                    gFEData.operation = FE_CARD_OP_SAVE_FAILED;
                } else if (gFEData.operation == FE_CARD_OP_LOADING) {
                    gFEData.operation = FE_CARD_OP_LOAD_FAILED;
                }
                gFEData.dirState = FE_DIR_NOT_READ;
                break;
            case FE_CARD_UNFORMATTED:
                gFEData.dirState = FE_DIR_ASK_FORMAT;
                gFEData.answer = 0;
                break;
            case FE_CARD_CHECKING:
                gFEData.operation = FE_CARD_OP_IDLE;
                gFEData.dirState = FE_DIR_NOT_READ;
                break;
            case FE_CARD_READY:
                if (gFEData.dirState == FE_DIR_FORMATTING) {
                    gFEData.dirState = FE_DIR_READ;
                    gFEData.cardFiles = FE_SAVE_FILE_NONE;
                    if (FE_MemCardStartSave()) {
                        gFEData.operation = FE_CARD_OP_SAVING;
                    } else {
                        gFEData.operation = FE_CARD_OP_SAVE_FAILED;
                    }
                } else {
                    if (gFEData.dirState == FE_DIR_NOT_READ) {
                        gFEData.numDirEntries = 0;
                        for (i = 0; i < 20; i++) {
                            gFEData.dir[i].size = 0;
                        }
                        gFEData.dirState = FE_DIR_READ;
                        gFEData.operation = FE_CARD_OP_CHECKING;
                        MemCrd_GetDir(gFEData.slot, 0, "/BASLUS-20174RUMRAC/*", 0, 20, gFEData.dir, &gFEData.numDirEntries);
                        MemCrd_ScanAllSlots();
                    } else if (gFEData.prevCardState == FE_CARD_CHECKING) {
                        gFEData.dirState = FE_DIR_NOT_READ;
                        break;
                    }
                    if (gFEData.prevCardState == FE_CARD_SAVING && gFEData.operation != FE_CARD_OP_SAVE_FAILED) {
                        if (gFEData.operation == FE_CARD_OP_SAVING) {
                            gFEData.cardFiles = FE_SAVE_FILE_GOOD;
                        }
                        gFEData.operation = FE_CARD_OP_SAVED;
                    } else if (gFEData.prevCardState == FE_CARD_LOADING && gFEData.operation != FE_CARD_OP_LOAD_FAILED) {
                        gFEData.operation = FE_CARD_OP_LOADED;
                        FE_MemCardRestoreData();
                    }
                }
                break;
            case FE_CARD_LOADING:
            case FE_CARD_SAVING:
            case 5:
                break;
            }
        }
    }
    if (gFEData.operation != gFEData.lastOperation) {
        gFEData.prevOperation = gFEData.lastOperation;
        gFEData.lastOperation = gFEData.operation;
    }
    return state;
}

STATIC s32 FE_ValidMemCardFileName(const char *name)
{
    if (!strcmp(name, "BASLUS-20174RUMRAC") || !strcmp(name, "icon3.ico") || !strcmp(name, "icon2.ico") ||
        !strcmp(name, "icon1.ico") || !strcmp(name, "icon.sys")) {
        return 1;
    }
    return 0;
}

void FE_MemCardHandleOperations(s32 active)
{
    MemCrd_DirSize used;
    FE_Manager *fe;
    s32 player;
    s32 answer;
    s32 status;
    s32 size;
    s32 i;

    fe = pFEndData;
    player = gFEData.numPlayers == 1 ? 0 : -1;

    switch (gFEData.operation) {
    case FE_CARD_OP_LOADED:
    case FE_CARD_OP_SAVED:
    case FE_CARD_OP_LOAD_FAILED:
    case FE_CARD_OP_SAVE_FAILED:
        gFEData.operation = FE_CARD_OP_IDLE;
#ifdef VERSION_RELEASE
        fe->question = 30;
#else
        fe->question = 60;
#endif
        break;
    case FE_CARD_OP_SAVE_NOT_FOUND:
    case FE_CARD_OP_SAVE_FOUND:
        gFEData.operation = FE_CARD_OP_IDLE;
        break;
    case FE_CARD_OP_NO_SPACE:
        gFEData.dirState = FE_DIR_NOT_READ;
        break;
    case FE_CARD_OP_ASK_LOAD:
        answer = active ? FE_RenderQuestion(0, 150, FE_FindTextRes(2402), &gFEData.answer, player) : 1;
        if (answer != -1) {
            if (answer == 0) {
                gFEData.operation = FE_CARD_OP_IDLE;
                gFEData.lastOperation = FE_CARD_OP_IDLE;
                gFEData.prevOperation = FE_CARD_OP_LOAD_ABORTED;
            } else if (FE_MemCardStartLoad()) {
                gFEData.operation = FE_CARD_OP_LOADING;
            } else {
                gFEData.cardFiles = FE_SAVE_FILE_NONE;
                gFEData.operation = FE_CARD_OP_LOAD_FAILED;
            }
        } else {
            fe->asking = 1;
        }
        break;
    case FE_CARD_OP_LOADING:
        status = (u8)MemCrd_GetLastCommandStatus();
        if (status == MEMCRD_STATUS_DONE) {
            gFEData.step--;
            if (gFEData.step) {
                switch (gFEData.step) {
                case 2:
                    if ((u8)MemCrd_ReadFile(gFEData.file, &gFEData.save, sizeof(FE_SaveData), &gFEData.fileSize)) {
                        goto loadError;
                    }
                    break;
                case 1:
                    if ((u8)MemCrd_CloseFile(gFEData.file)) {
                        goto loadError;
                    }
                    break;
                }
            } else {
                gFEData.operation = FE_CARD_OP_LOADED;
            }
        } else if (status == MEMCRD_STATUS_FAILED) {
loadError:
            gFEData.cardFiles = FE_SAVE_FILE_NONE;
            gFEData.operation = FE_CARD_OP_LOAD_FAILED;
        }
        break;
    case FE_CARD_OP_ASK_SAVE:
        answer = active ? FE_RenderQuestion(0, 150, FE_FindTextRes(2401), &gFEData.answer, player) : 1;
        if (answer != -1) {
            if (answer == 0) {
                gFEData.operation = FE_CARD_OP_IDLE;
                gFEData.lastOperation = FE_CARD_OP_IDLE;
                gFEData.prevOperation = FE_CARD_OP_SAVE_ABORTED;
            } else {
                if (FE_MemCardStartSave()) {
                    gFEData.operation = FE_CARD_OP_SAVING;
                } else {
                    gFEData.operation = FE_CARD_OP_SAVE_FAILED;
                }
            }
        } else {
            fe->asking = 1;
        }
        break;
    case FE_CARD_OP_SAVING:
        status = (u8)MemCrd_GetLastCommandStatus();
        if (status == MEMCRD_STATUS_DONE) {
            gFEData.step--;
            if (gFEData.step) {
                switch (gFEData.step) {
                case 15:
                    if ((u8)MemCrd_OpenFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC/icon.sys", gFEData.cardFiles == FE_SAVE_FILE_GOOD ? 2 : 0x202, &gFEData.file)) {
                        goto error;
                    }
                    break;
                case 14:
                    if ((u8)MemCrd_WriteFile(gFEData.file, fe->iconSys, 0x3C4, &gFEData.fileSize, 0)) {
                        goto error;
                    }
                    break;
                case 13:
                    if ((u8)MemCrd_CloseFile(gFEData.file)) {
                        goto error;
                    }
                    break;
                case 12:
                    if ((u8)MemCrd_OpenFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC/icon1.ico", gFEData.cardFiles == FE_SAVE_FILE_GOOD ? 2 : 0x202, &gFEData.file)) {
                        goto error;
                    }
                    break;
                case 11:
                    if ((u8)MemCrd_WriteFile(gFEData.file, fe->iconData[0], fe->iconSize[0], &gFEData.fileSize, 0)) {
                        goto error;
                    }
                    break;
                case 10:
                    if ((u8)MemCrd_CloseFile(gFEData.file)) {
                        goto error;
                    }
                    break;
                case 9:
                    if ((u8)MemCrd_OpenFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC/icon2.ico", gFEData.cardFiles == FE_SAVE_FILE_GOOD ? 2 : 0x202, &gFEData.file)) {
                        goto error;
                    }
                    break;
                case 8:
                    if ((u8)MemCrd_WriteFile(gFEData.file, fe->iconData[1], fe->iconSize[1], &gFEData.fileSize, 0)) {
                        goto error;
                    }
                    break;
                case 7:
                    if ((u8)MemCrd_CloseFile(gFEData.file)) {
                        goto error;
                    }
                    break;
                case 6:
                    if ((u8)MemCrd_OpenFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC/icon3.ico", gFEData.cardFiles == FE_SAVE_FILE_GOOD ? 2 : 0x202, &gFEData.file)) {
                        goto error;
                    }
                    break;
                case 5:
                    if ((u8)MemCrd_WriteFile(gFEData.file, fe->iconData[2], fe->iconSize[2], &gFEData.fileSize, 0)) {
                        goto error;
                    }
                    break;
                case 4:
                    if ((u8)MemCrd_CloseFile(gFEData.file)) {
                        goto error;
                    }
                    break;
                case 3:
                    if ((u8)MemCrd_OpenFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC/BASLUS-20174RUMRAC", gFEData.cardFiles == FE_SAVE_FILE_GOOD ? 2 : 0x202, &gFEData.file)) {
                        goto error;
                    }
                    break;
                case 2:
                    if ((u8)MemCrd_WriteFile(gFEData.file, &gFEData.save, sizeof(FE_SaveData), &gFEData.fileSize, 0)) {
                        goto error;
                    }
                    break;
                case 1:
                    if ((u8)MemCrd_CloseFile(gFEData.file)) {
                        goto error;
                    }
                    break;
                case 0:
                default:
                    i = gFEData.step - 16;
                    if (i > 1) {
                        sprintf(fe->fileName, "%s/%s", "/BASLUS-20174RUMRAC", gFEData.dir[i].name);
                        if ((u8)MemCrd_DeleteFile(gFEData.slot, 0, fe->fileName)) {
                            goto error;
                        }
                    } else if (i == 1) {
                        if ((u8)MemCrd_DeleteFile(gFEData.slot, 0, "/BASLUS-20174RUMRAC")) {
                            goto error;
                        }
                    } else {
                        if ((u8)MemCrd_MakeDir(gFEData.slot, 0, "/BASLUS-20174RUMRAC")) {
                            goto error;
                        }
                    }
                    break;
                }
            } else {
                gFEData.operation = FE_CARD_OP_SAVED;
                gFEData.cardFiles = FE_SAVE_FILE_GOOD;
            }
        } else if (status == MEMCRD_STATUS_FAILED) {
error:
            gFEData.cardFiles = FE_SAVE_FILE_CORRUPT;
            gFEData.operation = FE_CARD_OP_SAVE_FAILED;
        }
        break;
    case FE_CARD_OP_CHECKING:
        if (MemCrd_SlotsLeftToScan()) {
            return;
        }
        status = (u8)MemCrd_GetLastCommandStatus();
        if (status == MEMCRD_STATUS_DONE) {
            gFEData.cardFiles = FE_SAVE_FILE_GOOD;
            if (gFEData.numDirEntries != 7) {
                gFEData.cardFiles = FE_SAVE_FILE_CORRUPT;
            } else {
                size = fe->iconSize[0] + (0x3C4 + (s32)sizeof(FE_SaveData)) + fe->iconSize[1] + fe->iconSize[2];
                if (!FE_ValidMemCardFileName(gFEData.dir[2].name) || !FE_ValidMemCardFileName(gFEData.dir[3].name) ||
                    !FE_ValidMemCardFileName(gFEData.dir[4].name) || !FE_ValidMemCardFileName(gFEData.dir[5].name) ||
                    !FE_ValidMemCardFileName(gFEData.dir[6].name) ||
                    size != gFEData.dir[2].size + gFEData.dir[3].size + gFEData.dir[4].size + gFEData.dir[5].size +
                                gFEData.dir[6].size) {
                    gFEData.cardFiles = FE_SAVE_FILE_CORRUPT;
                }
            }
            used.numFiles = gFEData.numDirEntries - 2;
            if (used.numFiles >= 0) {
                for (i = 0; i < used.numFiles; i++) {
                    used.size[i] = gFEData.dir[i + 2].size;
                }
            }
            fe->clusters = used.numFiles >= 0 ? MemCrd_GetNewDirClusterSize(&used) : 0;
            if (active && fe->saveNow) {
                goto save;
            }
            gFEData.operation = gFEData.cardFiles == FE_SAVE_FILE_GOOD ? FE_CARD_OP_SAVE_FOUND : FE_CARD_OP_SAVE_NOT_FOUND;
        } else if (status == MEMCRD_STATUS_FAILED) {
            gFEData.cardFiles = FE_SAVE_FILE_NONE;
            used.numFiles = gFEData.numDirEntries - 2;
            if (used.numFiles >= 0) {
                gFEData.cardFiles = FE_SAVE_FILE_CORRUPT;
                for (i = 0; i < used.numFiles; i++) {
                    used.size[i] = gFEData.dir[i + 2].size;
                }
            }
            fe->clusters = used.numFiles >= 0 ? MemCrd_GetNewDirClusterSize(&used) : 0;
#ifdef VERSION_RELEASE
            if (pFEndData->clustersNeeded - fe->clusters > fe->slotInfo->freeClusters - 2) {
#else
            if (pFEndData->clustersNeeded - fe->clusters > fe->slotInfo->freeClusters) {
#endif
                gFEData.operation = FE_CARD_OP_NO_SPACE;
            } else {
                if (active && fe->saveNow) {
                    goto save;
                }
                gFEData.operation = FE_CARD_OP_SAVE_NOT_FOUND;
            }
        }
        break;
    case FE_CARD_OP_IDLE:
        if (active) {
            if (!fe->saveNow) {
                if (FE_Handle_BasicMenuControls(fe->memCardMenu, 3) != -1) {
                    return;
                }
                UAudio_AddCockpitSound(0x48, -1);
                if (fe->sel == 0 && gFEData.cardFiles == FE_SAVE_FILE_GOOD) {
                    gFEData.operation = FE_CARD_OP_ASK_LOAD;
                    gFEData.answer = 0;
                    return;
                }
                if (fe->sel != 1) {
                    return;
                }
            }
save:
            fe->saveNow = 0;
            if (gFEData.cardFiles == FE_SAVE_FILE_GOOD) {
                gFEData.operation = FE_CARD_OP_ASK_SAVE;
                gFEData.answer = 0;
            } else {
                if (FE_MemCardStartSave()) {
                    gFEData.operation = FE_CARD_OP_SAVING;
                } else {
                    gFEData.operation = FE_CARD_OP_SAVE_FAILED;
                }
            }
        }
        break;
    }
}

void FE_HandleET_MemoryCard(void)
{
    s32 r, g, b;
    char text[36];
    s32 i;
    FE_Manager *fe;
    s32 state;
    s32 first;
    s32 player;
    u8 enabled;

    fe = pFEndData;
    if (fe->entering) {
        FE_SetupBackground(12);
        fe->question = 0;
        fe->asking = 0;
        fe->prevSel = fe->sel = 2;
        gFEData.slot = -1;
        gFEData.scansToWait = 2;
        gFEData.operation = gFEData.lastOperation = gFEData.prevOperation = FE_CARD_OP_IDLE;
        gFEData.cardState = gFEData.prevCardState = FE_CARD_READY;
        gFEData.dirState = FE_DIR_NOT_READ;
#ifdef VERSION_RELEASE
        MemCrd_ScanAllSlots();
#endif
    }
    player = gFEData.numPlayers == 1 ? 0 : -1;
    state = FE_MemCardUpdateStatus();
    first = 2;
    if (state == FE_CARD_READY && gFEData.operation == FE_CARD_OP_IDLE && gFEData.dirState == FE_DIR_READ) {
        first--;
        if (gFEData.cardFiles == FE_SAVE_FILE_GOOD) {
            first--;
        }
    }
    enabled = (u8)((((gFEData.operation == FE_CARD_OP_IDLE || gFEData.operation == FE_CARD_OP_ASK_SAVE || gFEData.operation == FE_CARD_OP_ASK_LOAD) && gFEData.dirState != FE_DIR_FORMATTING) ||
                    !gFEData.dirState) &&
                   gFEData.cardState != FE_CARD_CHECKING);
    FE_RenderBackground(20000);
    FE_RenderHelp(0, &fe->memCardMenu[fe->sel].help[gFEData.askToSave && !gFEData.saveAccepted ? 19 : 0], 33, 400, 36, 474, 0);
    for (i = 0; i < 3; i++) {
        if (i >= first) {
            FE_FindPulse(&r, &g, &b, enabled && i == fe->sel);
        } else {
            r = g = b = -1;
            if (i == fe->sel) {
                fe->prevSel = fe->sel = fe->sel + 1;
            }
        }
        FE_RenderMenuItem(r, g, b, fe->memCardMenu, i, 3);
    }
    FE_FillRect(100, 100, 100, 201, 131, 400, 227, -181);
    FE_FillRect(0, 0, 0, 201, 131, 400, 150, 0);
    FE_SelectFont(0);
    FO_vSetCurrentSpacingScaleFactor(1.05f);
    FE_DrawString(224, 224, 10, FE_FindTextRes(2404), 299, 132, 1);
    FE_DrawLine(110, 110, 120, 201, 149, 400, 149, 1, 0);
    FE_SelectFont(0);
    FE_DecorateFrame(0, 0, 0, 200, 130, 400, 227, 1);
    if (gFETransitionActive == 0 && fe->asking == 0) {
        if (gFEData.dirState == FE_DIR_ASK_FORMAT || (gFEData.dirState == FE_DIR_NOT_READ && gFEData.cardState == FE_CARD_UNFORMATTED)) {
            strcpy(text, FE_FindTextRes(2406));
        } else if (gFEData.dirState == FE_DIR_FORMATTING) {
            strcpy(text, FE_FindTextRes(2408));
        } else if (gFEData.dirState == FE_DIR_READ) {
            if (gFEData.operation == FE_CARD_OP_IDLE && gFEData.prevOperation < -1) {
                i = gFEData.prevOperation;
            } else {
                i = gFEData.operation;
            }
show:
            switch (i) {
            case FE_CARD_OP_LOADING:
                strcpy(text, FE_FindTextRes(2409));
                fe->question = 2;
                break;
            case FE_CARD_OP_SAVING:
                strcpy(text, FE_FindTextRes(2410));
                fe->question = 2;
                break;
            case FE_CARD_OP_SAVE_FAILED:
                strcpy(text, FE_FindTextRes(2412));
                break;
            case FE_CARD_OP_LOAD_FAILED:
                strcpy(text, FE_FindTextRes(2413));
                break;
            case FE_CARD_OP_SAVED:
                strcpy(text, FE_FindTextRes(2414));
                break;
            case FE_CARD_OP_LOADED:
                strcpy(text, FE_FindTextRes(2415));
                break;
            case FE_CARD_OP_CHECKING:
                strcpy(text, FE_FindTextRes(2407));
                break;
            case FE_CARD_OP_SAVE_FOUND:
                strcpy(text, FE_FindTextRes(2416));
                break;
            case FE_CARD_OP_SAVE_NOT_FOUND:
                strcpy(text, FE_FindTextRes(2417));
                break;
            case FE_CARD_OP_SAVE_ABORTED:
                strcpy(text, FE_FindTextRes(2418));
                break;
            case FE_CARD_OP_LOAD_ABORTED:
                strcpy(text, FE_FindTextRes(2419));
                break;
            case FE_CARD_OP_NO_SPACE:
                strcpy(text, FE_FindTextRes(2420));
                break;
            case FE_CARD_OP_IDLE:
            case FE_CARD_OP_ASK_SAVE:
            case FE_CARD_OP_ASK_LOAD:
                strcpy(text, FE_FindTextRes(2421));
                break;
            }
        } else if (gFEData.cardState == FE_CARD_CHECKING) {
            strcpy(text, FE_FindTextRes(2407));
        } else {
            i = gFEData.operation;
            if (i == FE_CARD_OP_SAVE_FAILED) {
                strcpy(text, FE_FindTextRes(2412));
            } else if (i == FE_CARD_OP_LOAD_FAILED) {
                strcpy(text, FE_FindTextRes(2413));
            } else if (i == FE_CARD_OP_LOAD_ABORTED) {
                strcpy(text, FE_FindTextRes(2411));
            } else if (i == FE_CARD_OP_NO_SPACE) {
                strcpy(text, FE_FindTextRes(2420));
            } else {
                if (i == 0) {
                    if (gFEData.prevOperation == FE_CARD_OP_SAVE_FAILED || gFEData.prevOperation == FE_CARD_OP_LOAD_FAILED) {
                        i = gFEData.prevOperation;
                        goto show;
                    }
                }
                if (gFEData.scansToWait == 0) {
                    strcpy(text, FE_FindTextRes(2405));
                } else {
                    text[0] = 0;
                }
            }
        }
        FE_SelectFont(4);
        FE_SetFontDropShadow(2.0f, 1.0f);
        FE_DrawStringBox(230, 230, 230, text, 201, 170 - (strlen(text) >= 17 ? 4 : 0), 400, 227, 1);
        FE_SetFontDropShadow(0.0f, 0.0f);
    }
    if (fe->question) {
        FE_SelectFont(0);
        FE_SetFontDropShadow(2.0f, 1.0f);
        FE_DrawStringBox(224, 224, 10, FE_FindTextRes(2403), FE_CARD_WARNING_BOX, 1);
        FE_SetFontDropShadow(0.0f, 0.0f);
        fe->question--;
#ifdef VERSION_RELEASE
        if (gFEData.step >= 0 && (gFEData.operation == FE_CARD_OP_SAVING || gFEData.operation == FE_CARD_OP_SAVED ||
                                  gFEData.prevOperation == FE_CARD_OP_SAVED)) {
            i = gFEData.step < 0 ? 0 : (gFEData.step > fe->numSteps ? fe->numSteps : gFEData.step);
            FE_FillRect(5, 5, 5, 191, 265, 328, 276, -216);
            FE_FillRect(123, 123, 235, 190, 265, 326 - (s32)(136.0f * ((f32)i / fe->numSteps)), 274, 0);
            FE_FrameRect(240, 240, 240, 190, 265, 326, 274, 1, 0);
        }
#endif
    }
    FE_GrabInputs();
    for (i = 0; i < gFEData.numPlayers; i++) {
        if (!enabled) {
#ifdef VERSION_RELEASE
            if (gFEData.dirState != FE_DIR_ASK_FORMAT) {
                fe->inputs[i] = 0;
                fe->inputTime[i] = gSimuTick;
                fe->inputHeld[i] = 1;
            }
#else
            fe->inputs[i] = 0;
            fe->inputTime[i] = gSimuTick;
            fe->inputHeld[i] = 1;
#endif
        } else if (gFEData.askToSave != 0 && !gFEData.saveAccepted && gFEData.dirState != FE_DIR_ASK_FORMAT && gFEData.operation != FE_CARD_OP_ASK_SAVE &&
                   gFEData.operation != FE_CARD_OP_ASK_LOAD) {
            if (fe->inputs[i] & PAD_TRIANGLE) {
                fe->inputs[i] ^= PAD_TRIANGLE;
            }
        }
    }
    fe->asking = 0;
    if (gFEData.dirState == FE_DIR_ASK_FORMAT) {
        s32 answer = FE_RenderQuestion(0, 150, FE_FindTextRes(2400), &gFEData.answer, player);

        if (answer != -1) {
            if (answer == 0) {
                gFEData.dirState = FE_DIR_NOT_READ;
            } else if ((u8)MemCrd_Format(gFEData.slot, 0)) {
                gFEData.dirState = FE_DIR_NOT_READ;
            } else {
                gFEData.dirState = FE_DIR_FORMATTING;
            }
        }
        fe->asking = 1;
    } else {
        if (gFEData.dirState == FE_DIR_READ) {
            if (state != FE_CARD_CHECKING) {
                FE_MemCardHandleOperations(1);
            }
            if (gFEData.operation == FE_CARD_OP_IDLE) {
                goto check;
            }
            goto done;
        } else {
#ifdef VERSION_RELEASE
            pFEndData->questionOpen = 0;
#endif
            if (gFEData.cardState != FE_CARD_CHECKING && gFEData.scansToWait == 0) {
                fe->saveNow = 0;
            }
            FE_Handle_BasicMenuControls(fe->memCardMenu, 3);
        }
check:
        if (fe->sel != fe->prevSel && fe->sel < first) {
            fe->sel = fe->prevSel;
        }
    }
done:
    FE_ReleaseInputs();
    if (fe->leaving) {
        fe->saveNow = 0;
        gFEData.saveAccepted = 0;
        if (gFEData.askToSave) {
            fe->next = gFEData.askToSave;
            gFEData.askToSave = 0;
        }
    }
}

#ifdef VERSION_RELEASE
#define NO_RECORD     "{{{{"
#define HALL_NAME     FE_FindTextRes(2615)
#define HALL_OVERALL  FE_FindTextRes(2617)
#define HALL_TROPHY   FE_FindTextRes(2608)
#define HALL_CHAMPION (gFEData.hallTable ? 2622 : 2614)
#else
#define NO_RECORD     "----"
#define HALL_NAME     "Name"
#define HALL_OVERALL  "Overall"
#define HALL_TROPHY   "Trophy"
#define HALL_CHAMPION 2614
#endif

void FE_HandleET_HallOfChamps(void)
{
    s32 r, g, b;
    char text[32];
    s32 player;
    s32 i;
    s32 n;
    f32 opacity;
    s32 cup;
    s32 num;
    char number[20];
    u8 temp;
    FE_Manager *fe;
    s32 count;

    fe = pFEndData;
    if (gFEData.numPlayers == 2) {
        player = -1;
    } else {
        player = 0;
    }
    if (gFEData.difficulty > 0) {
        cup = 0;
    } else {
        cup = 1;
    }
    opacity = fe->screenVar / 10000.0f;
    if (fe->entering) {
        FE_SetupBackground(5);
        gFEData.championship = 1;
        num = 13;
        cup = gFEData.hallCup;
        fe->scroll[0].id = CUP(cup - 1);
        fe->scroll[1].id = cup;
        fe->scroll[2].id = CUP(cup + 1);
        fe->scroll[3].id = 0;
        for (i = 0; i < 4; i++) {
            fe->scroll[i].sub = 0;
            fe->scroll[i].image = i;
            if (i < 4) {
                FE_SetupCupImage(fe->scroll[i].id, fe->scroll[i].image);
            }
        }
        fe->mapDistance = 0;
        fe->scrollSpeed = 0;
        fe->scrollX = 0;
        fe->scrollOn = 0;
        fe->screenVar = -3000;
        fe->question = 0;
        fe->numNames = 0;
        fe->prevSel = fe->sel = gFEData.hallTable;
    } else {
        num = 13;
        cup = gFEData.hallCup;
    }
    FE_RenderBackground(0x800);
    FE_FindPulse(&r, &g, &b, 2);
    r = r * 8;
    g = g * 8;
    b = b * 8;
    FE_GrabInputs();
    FE_RenderHelp(0, pButtonHelp[22], 33, 400, 36, 474, 0);
    if (fe->scrollSpeed < 0) {
        if (fe->scrollX > -119) {
            fe->scrollX += fe->scrollSpeed;
            if (fe->scrollX < -118) {
                if (FE_CheckInput(PAD_RIGHT, 0, 0)) {
                    fe->scrollOn = 1;
                    goto next;
                }
                fe->scrollX = -119;
            }
            for (i = 0; i < 4; i++) {
                FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, 1);
            }
        } else {
next:
            temp = fe->scroll[0].image;
            fe->scroll[0] = fe->scroll[1];
            fe->scroll[1] = fe->scroll[2];
            fe->scroll[2] = fe->scroll[3];
            cup = fe->scroll[1].id;
            fe->scroll[3].image = temp;
stopped:
            if (fe->scrollOn) {
                fe->scrollX += 119;
                fe->scroll[3].sub = 0;
                fe->scroll[3].id = CUP(cup + 2);
                FE_SetupCupImage(fe->scroll[3].id, fe->scroll[3].image);
                for (i = 0; i < 4; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, 1);
                }
            } else {
                for (i = 0; i < 3; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, i * 119 + 78, 40, 0, 1);
                }
                fe->scrollSpeed = 0;
            }
        }
    } else if (fe->scrollSpeed > 0) {
        if (fe->scrollX < 0) {
            fe->scrollX += fe->scrollSpeed;
            if (fe->scrollX >= 0) {
                if (FE_CheckInput(PAD_LEFT, 0, 0)) {
                    fe->scrollOn = 1;
                    goto prev;
                }
                fe->scrollX = 0;
            }
            for (i = 0; i < 4; i++) {
                FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, 1);
            }
        } else {
prev:
            cup = fe->scroll[1].id;
            if (!fe->scrollOn) {
                goto stopped;
            }
            if (fe->scrollOn) {
                fe->scrollX -= 119;
                temp = fe->scroll[3].image;
                fe->scroll[3] = fe->scroll[2];
                fe->scroll[2] = fe->scroll[1];
                fe->scroll[1] = fe->scroll[0];
                fe->scroll[0].image = temp;
                fe->scroll[0].id = CUP(cup - 2);
                fe->scroll[0].sub = 0;
                FE_SetupCupImage(fe->scroll[0].id, fe->scroll[0].image);
                for (i = 0; i < 4; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, 1);
                }
            } else {
                for (i = 0; i < 3; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, i * 119 + 78, 40, 0, 1);
                }
                fe->scrollSpeed = 0;
            }
        }
    } else {
        for (i = 0; i <= 2; i++) {
            FE_RenderTrackImage(fe->scroll[i].image, i * 119 + 78, 40, 0, 1);
        }
    }
    gFEData.hallCup = cup;
    FE_SelectFont(3);
    FE_SetFontDropShadow(2.0f, 1.0f);
    FE_DrawString(230, 230, 230, FE_FindTextRes(gFEData.hallCup + 5080), 254, 145, 1);
    FE_DecorateFrame(0, 0, 0, 197, 39, 312, 120, 1);
    FE_RenderMenuHilite(58.0f, 205.0f + gFEData.hallTable * 27);
    FE_SelectFont(1);
    FE_SetFontDropShadow(2.0f, 1.0f);
    FE_SetFontGlow(0.8f);
    strcpy(text, FE_FindTextRes(2611));
    if (gFEData.champs1[gFEData.hallCup][0].time) {
        count = 0;
        for (i = 0; i < 5; i++) {
            if (gFEData.champs1[gFEData.hallCup][i].time) {
                count++;
            }
        }
        if (count > 1) {
            sprintf(number, "%i %s", count, FE_FindTextRes(2609));
        } else {
            sprintf(number, "%i %s", count, FE_FindTextRes(2608));
        }
    } else {
        strcpy(number, FE_FindTextRes(2610));
    }
    strcat(text, number);
    strcat(text, ")");
    FE_DrawString(200, 175, gFEData.hallTable == 0 ? b / 3 + 10 : 200, text, 63, 196, 0);
    strcpy(text, FE_FindTextRes(2612));
    if (gFEData.champs2[gFEData.hallCup][0].time) {
        count = 0;
        for (i = 0; i < 5; i++) {
            if (gFEData.champs2[gFEData.hallCup][i].time) {
                count++;
            }
        }
        if (count > 1) {
            sprintf(number, "%i %s", count, FE_FindTextRes(2609));
        } else {
            sprintf(number, "%i %s", count, FE_FindTextRes(2608));
        }
    } else {
        strcpy(number, FE_FindTextRes(2610));
    }
    strcat(text, number);
    strcat(text, ")");
    FE_DrawString(200, 175, gFEData.hallTable == 1 ? b / 3 + 10 : 200, text, 63, 223, 0);
    FE_SetFontGlow(0.0f);
    FE_SelectFont(0);
    FE_SetFontDropShadow(1.0f, 1.0f);
    FE_SetFontDropShadow(0.0f, 0.0f);
    if (fe->screenVar > 0 && ((gFEData.hallTable == 0 && gFEData.champs1[gFEData.hallCup][0].time) ||
                              (gFEData.hallTable == 1 && gFEData.champs2[gFEData.hallCup][0].time))) {
        FE_SetFontOpacity(opacity);
        FE_SetImageOpacity(opacity);
        FE_FillRect(106, 108, 220, 67, 272, 241, 362, -((s32)(150.0f * opacity) + 1));
        FE_FillRect(30, 30, 30, 67, 272, 241, 295, -((s32)(255.0f * opacity) + 1));
        FE_DrawLine(160, 160, 160, 67, 295, 241, 295, 1, -((s32)(255.0f * opacity) + 1));
        FE_DecorateFrame(r / 2 + 82, g / 2 + 82, b / 2 + 92, 67, 272, 239, 362, 2);
        FE_SetFontDropShadow(1.0f, 1.0f);
        FE_SelectFont(0);
        FE_DrawString(230, 230, 230, FE_FindTextRes(HALL_CHAMPION), 153, 275, 1);
#ifdef VERSION_RELEASE
        {
            f32 distance = 2.0f;

            FE_SetFontDropShadow(distance, 1.0f);
        }
#else
        {
            f32 opacity = 1.0f;

            FE_SetFontDropShadow(2.0f, opacity);
        }
#endif
        if (gFEData.hallTable == 0) {
            if (gFEData.champs1[gFEData.hallCup][0].time) {
                FE_SelectFont(1);
                FE_DrawString(200, 200, 200, FE_GetChampName(gFEData.champs1[gFEData.hallCup][0].name), 153, 305, 1);
                FE_SelectFont(0);
                FE_DrawTime(224, 224, 10, 123, 332, gFEData.champs1[gFEData.hallCup][0].time);
            }
        } else if (gFEData.champs2[gFEData.hallCup][0].time) {
            FE_SelectFont(1);
            FE_DrawString(200, 200, 200, FE_GetChampName(gFEData.champs2[gFEData.hallCup][0].name1), 153, 298, 1);
            FE_DrawString(200, 200, 200, FE_GetChampName(gFEData.champs2[gFEData.hallCup][0].name2), 153, 317, 1);
            FE_SelectFont(0);
            FE_DrawTime(224, 224, 10, 123, 342, gFEData.champs2[gFEData.hallCup][0].time);
        }
        FE_SetFontOpacity(1.0f);
        FE_SetFontDropShadow(0.0f, 0.0f);
        FE_SetImageOpacity(1.0f);
    }
    FE_SelectFont(1);
    FE_SetFontGlow(1.0f);
#ifdef VERSION_RELEASE
    i = 0;
    if (gFEData.hallTable == 0) {
        if (gFEData.champs1[gFEData.hallCup][0].time) {
            {
                f32 posX = 348.0f;
                f32 posY = i + 380;
                f32 yaw = 0.017453292f * (f32)(fe->angle % 360);
                f32 pitch = 0.0f;
                f32 roll = 0.0f;

                FE_RenderInterfaceModel(0, posX, posY, 1.14f, yaw, pitch, roll,
                                        3 - gFEData.champs1[gFEData.hallCup][0].award);
            }
        } else {
            FE_DrawString(200, 200, 200, FE_FindTextRes(2604), 348, 315, 1);
        }
    } else {
        if (gFEData.champs2[gFEData.hallCup][0].time) {
#else
    if (gFEData.hallTable == 0) {
        if (gFEData.champs1[gFEData.hallCup][0].time) {
            {
                f32 x = 348.0f;
                f32 y = 380.0f;

                FE_RenderInterfaceModel(0, x, y, 1.14f, 0.017453292f * (f32)(fe->angle % 360), 0.0f, 0.0f,
                                        3 - gFEData.champs1[gFEData.hallCup][0].award);
            }
        } else {
            FE_DrawString(200, 200, 200, FE_FindTextRes(2604), 348, 315, 1);
        }
    } else {
        if (gFEData.champs2[gFEData.hallCup][0].time) {
#endif
#ifdef VERSION_RELEASE
            FE_RenderInterfaceModel(0, 348.0f, i + 380, 1.14f, 0.017453292f * (f32)(fe->angle % 360), 0.0f, 0.0f,
                                    3 - gFEData.champs2[gFEData.hallCup][0].award);
#else
            {
                f32 yaw = 0.017453292f * (f32)(fe->angle % 360);
                f32 pitch = 0.0f;

                FE_RenderInterfaceModel(0, 348.0f, 380.0f, 1.14f, yaw, pitch, 0.0f,
                                        3 - gFEData.champs2[gFEData.hallCup][0].award);
            }
#endif
        } else {
            FE_DrawString(200, 200, 200, FE_FindTextRes(2604), 348, 315, 1);
        }
    }
    FE_SetFontGlow(0.0f);
    if (FE_CheckInput(PAD_RIGHT, player, 0)) {
        if (fe->scrollSpeed == 0) {
            fe->scrollSpeed = -1;
            fe->scrollX = 0;
            fe->scroll[3].id = CUP(cup + 2);
            fe->scroll[3].sub = 0;
            fe->unk_8E4 = -1;
            fe->changed = 1;
            FE_SetupCupImage(fe->scroll[3].id, fe->scroll[3].image);
        }
        fe->scrollOn = 0;
    } else if (FE_CheckInput(PAD_LEFT, player, 0)) {
        if (fe->scrollSpeed == 0) {
            fe->scrollSpeed = 1;
            fe->scrollX = -119;
            temp = fe->scroll[3].image;
            fe->scroll[3] = fe->scroll[2];
            fe->scroll[2] = fe->scroll[1];
            fe->scroll[1] = fe->scroll[0];
            fe->scroll[0].image = temp;
            fe->scroll[0].id = CUP(cup - 2);
            fe->scroll[0].sub = 0;
            fe->unk_8E4 = -1;
            fe->changed = 1;
            FE_SetupCupImage(fe->scroll[0].id, fe->scroll[0].image);
        }
        fe->scrollOn = 0;
    } else if (FE_CheckInput(PAD_UP, player, 1)) {
        fe->sel = gFEData.hallTable = WRAP_RANGE(gFEData.hallTable - 1, 0, 1);
    } else if (FE_CheckInput(PAD_DOWN, player, 1)) {
        fe->sel = gFEData.hallTable = WRAP_RANGE(gFEData.hallTable + 1, 0, 1);
    } else if (FE_CheckInput(PAD_SQUARE, player, 1)) {
        gFECurrentLocale = gFEData.hallCup;
        fe->next = FE_SCREEN_HALL_SCORES;
    } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
        gFECurrentLocale = gFEData.locale;
        fe->next = FE_SCREEN_MAIN;
    }
    FE_ReleaseInputs();
    if (fe->scrollSpeed > 0) {
        fe->screenVar = -3000;
        fe->scrollSpeed = FloatToInt(0.3f * gSimuTickLastFrameDuration);
    } else if (fe->scrollSpeed < 0) {
        fe->screenVar = -3000;
        fe->scrollSpeed = FloatToInt(-0.3f * gSimuTickLastFrameDuration);
    }
    n = fe->screenVar + 120;
    fe->screenVar = n < -10000 ? -10000 : (n > 10000 ? 10000 : n);
    fe->angle += FloatToInt(0.07f * gSimuTickLastFrameDuration);
}

void FE_HandleET_HallScores(void)
{
    FE_Manager *fe;
    s32 i;
    s32 limit;

    fe = pFEndData;
    if (fe->entering) {
        FE_SetupBackground(8);
        fe->question = -1;
        fe->asking = 6;
    }
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, pButtonHelp[3], 33, 400, 36, 474, 0);
    FE_SelectFont(3);
#ifdef VERSION_RELEASE
    FE_SetFontDropShadow(3.0f, 0.75f);
#else
    {
        f32 distance = 3.0f;
        f32 opacity = 0.75f;

        FE_SetFontDropShadow(distance, opacity);
    }
#endif
    FE_DrawString(230, 230, 230, FE_FindTextRes(gFEData.hallCup + 5080), 255, 52, 1);
    FE_SelectFont(1);
    FE_SetFontDropShadow(2.0f, 0.75f);
    FE_DrawString(224, 224, 10, HALL_NAME, 87, 152 - (gFEData.hallTable ? 47 : 39), 0);
    FE_DrawString(224, 224, 10, HALL_OVERALL, 234, 152 - (gFEData.hallTable ? 47 : 39), 0);
    FE_DrawString(224, 224, 10, HALL_TROPHY, 361, 152 - (gFEData.hallTable ? 47 : 39), 0);
    FE_SetFontDropShadow(1.0f, 1.0f);
    if (gFEData.hallTable == 0) {
        limit = fe->asking + 158;
        for (i = 0; i < 5; i++) {
            if (i * 42 + 161 >= limit) {
                break;
            }
            FE_SelectFont(0);
            FE_DrawInt32(230, 230, 230, i + 1, 56, i * 42 + 149, 2);
            if (gFEData.champs1[gFEData.hallCup][i].time) {
                FE_SelectFont(4);
                FE_DrawString(230, 230, 230, gFEData.champs1[gFEData.hallCup][i].name, 88, i * 42 + 149, 0);
                FE_SelectFont(0);
                FE_DrawTime(230, 230, 230, 235, i * 42 + 152, gFEData.champs1[gFEData.hallCup][i].time);
                FE_DrawString(230, 230, 230, pAwardType[gFEData.champs1[gFEData.hallCup][i].award], 362, i * 42 + 152, 0);
            } else {
                FE_SelectFont(0);
                FE_DrawString(230, 230, 230, NO_RECORD, 90, i * 42 + 150, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 237, i * 42 + 150, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 364, i * 42 + 150, 0);
            }
        }
    } else if (gFEData.hallTable == 1) {
        limit = fe->asking + 156;
        for (i = 0; i < 5; i++) {
            if (i * 47 + 159 >= limit) {
                break;
            }
            FE_SelectFont(0);
            FE_DrawInt32(230, 230, 230, i + 1, 56, i * 47 + 147, 2);
            if (gFEData.champs2[gFEData.hallCup][i].time) {
                FE_SelectFont(4);
                FE_DrawString(230, 230, 230, FE_GetChampName(gFEData.champs2[gFEData.hallCup][i].name1), 88, i * 47 + 138, 0);
                FE_DrawString(230, 230, 230, FE_GetChampName(gFEData.champs2[gFEData.hallCup][i].name2), 88, i * 47 + 156, 0);
                FE_SelectFont(0);
                FE_DrawTime(230, 230, 230, 235, i * 47 + 150, gFEData.champs2[gFEData.hallCup][i].time);
                FE_DrawString(230, 230, 230, pAwardType[gFEData.champs2[gFEData.hallCup][i].award], 362, i * 47 + 150, 0);
            } else {
                FE_SelectFont(0);
                FE_SelectFont(0);
                FE_DrawString(230, 230, 230, NO_RECORD, 90, i * 47 + 148, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 237, i * 47 + 148, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 364, i * 47 + 148, 0);
            }
        }
    }
    FE_SetFontDropShadow(0.0f, 0.0f);
    FE_GrabInputs();
    if (FE_CheckInput(PAD_TRIANGLE, -1, 1)) {
        if (fe->prevScreen == FE_SCREEN_TRACK_SELECT) {
            fe->next = FE_SCREEN_TRACK_SELECT;
        } else {
            fe->next = FE_SCREEN_HALL_OF_CHAMPS;
        }
    }
    FE_ReleaseInputs();
    if (fe->asking < 360) {
        fe->asking += gSimuTickLastFrameDuration;
        if (fe->asking > 360) {
            fe->asking = 360;
        }
    }
}

void FE_HandleET_Controller(void)
{
    char help[2][128];
    s32 r, g, b;
    s32 top;
#ifdef VERSION_RELEASE
    s32 start;
#else
    s32 answer;
#endif
    char title[36];
    u8 join;
    u8 drawTitle;
    s32 y;
    s32 n;
    s32 p;
    s32 i;
    s32 shift;
    FE_Manager *fe;
    s32 j;

    fe = pFEndData;
    drawTitle = 1;
    join = 0;
    if (fe->entering) {
        FE_SetupBackground(4);
        FE_SetupTXFImage(256, 256, 2, 0, 256, 256, 256, 256);
        FE_ConfigController(-1, 0, 0);
        fe->savedNumPlayers = gFEData.numPlayers;
        for (p = 0; p < 2; p++) {
            fe->padType[p] = -1;
            gFEData.controllerType[p] = -1;
            fe->slide[p] = 0;
            fe->player[p] = 0;
        }
        fe->slideDir[0] = -1;
        fe->slideDir[1] = -1;
        fe->screenVar = gFEData.controllerConfig[0];
        fe->question = 0;
        gFEData.numPlayers = 1;
        if (fe->lastPlayer == 1) {
            join = 1;
        }
#ifdef VERSION_RELEASE
        pCurrentCtrlActions = pCtrlActions;
#endif
    }
    FE_RenderBackground(0x800);
    fe->questionOpen = 0;
    strcpy(help[0], pButtonHelp[12]);
    strcpy(help[1], pButtonHelp[12]);
    FE_FindPulse(&r, &g, &b, 1);
    for (i = 0; i < 2; i++) {
        y = i * 185;
        fe->newPadType[i] = Input_GetPadType(i);
        if (fe->newPadType[i] > 1) {
            fe->newPadType[i] = 4;
        } else {
            fe->newPadType[i] = 0;
        }
        if (fe->newPadType[i] != fe->padType[i]) {
            if (i == 1 && gFEData.numPlayers == 1 && fe->padType[1] == 0) {
                gFEData.numPlayers = 2;
#ifndef VERSION_RELEASE
                UAudio_AddCockpitSound(0x48, -1);
#endif
            }
            fe->padType[i] = fe->newPadType[i];
            switch (fe->newPadType[i]) {
            case 2:
                gFEData.controllerType[i] = 2;
                break;
            case 3:
                gFEData.controllerType[i] = 1;
                break;
            case 4:
                gFEData.controllerType[i] = 0;
                break;
            default:
                gFEData.controllerType[i] = -1;
                fe->player[i] = 0;
                break;
            }
            if (gFEData.controllerType[i] == -1 && i == 1) {
                gFEData.numPlayers = 1;
            }
        }
        FE_FillRect(59, 61, 50, 33, y + 52, 442, y + 201, -191);
#ifdef VERSION_RELEASE
        top = y + 50 - fe->slide[i] / 1000;
        shift = fe->slide[i] / 1000;
#else
        shift = fe->slide[i] / 1000;
        top = y + 50 - shift;
#endif
        FE_FillRect(59, 61, 50, 33, top, 175, y + 48, -201);
        FE_DrawLine(171, 157, 135, 34, y + 49, 174, y + 49, 1, -129);
        FE_DrawLine(240, 220, 190, 34, y + 49 - shift, 174, y + 49 - shift, 1, 0);
        FE_DrawLine(240, 220, 190, 34, top, 35, top, 1, 0);
        FE_DrawLine(240, 220, 190, 173, top, 174, top, 1, 0);
        FE_DrawLine(240, 220, 190, 33, top, 33, y + 53, 1, 0);
        FE_DrawLine(240, 220, 190, 174, top, 174, y + 51, 1, 0);
        FE_DecorateFrame(240, 220, 190, 33, y + 52, 441, y + 201, 0);
        if (gFEData.controllerType[i] != -1 && i < gFEData.numPlayers) {
            u8 *config = pCtrlLayoutVis_Dual[gFEData.controllerConfig[i]];

            FE_SelectFont(0);
            sprintf(title, "%s %i", FE_FindTextRes(2507), gFEData.controllerConfig[i] + 1);
            FE_DrawString(224, 224, 10, title, 47, y + 32, 0);
#ifdef VERSION_RELEASE
            {
                f32 y0 = y - 2;

                FE_RenderImage(gFEData.controllerType[i], 105.0f, y0, 361.0f, y + 254, 0.0f);
            }
#else
            FE_RenderImage(gFEData.controllerType[i], 105.0f, y - 2, 361.0f, y + 254, 0.0f);
#endif
            FO_vSetCurrentSpacingScaleFactor(1.05f);
            FE_SetFontDropShadow(1.0f, 0.95f);
            for (j = 0; j < 9; j++) {
                FE_DrawString(155, 155, 155, FE_CTRL_ACTIONS[config[j + 1]], 134, y + 55 + j * 16, 2);
                FE_DrawString(155, 155, 155, FE_CTRL_ACTIONS[config[j + 10]], 330, y + 55 + j * 16, 0);
            }
            FE_DrawString(155, 155, 155, FE_CTRL_ACTIONS[config[0]], 242, y + 62, 1);
            FE_SetFontDropShadow(0.0f, 0.0f);
            if (drawTitle) {
#ifdef VERSION_RELEASE
                FO_vSetCurrentSpacingScaleFactor(1.0f);
#endif
                FE_DrawString(224, 224, 10, FE_CTRL_ACTIONS[20], 237, 400, 1);
                drawTitle = 0;
            }
            FO_vSetCurrentSpacingScaleFactor(1.1f);
            if (fe->player[i] == 0 && Input_GetPadType(0) > 1) {
                FE_RenderHelp(i, help[i], 178, y + 31, 178, 441, 2);
            }
        } else {
            FE_SelectFont(0);
            FE_DrawString(224, 224, 10, FE_FindTextRes(2506), 42, y + 32, 0);
            if (gFEData.controllerType[i] == -1) {
                sprintf(fe->text, "%s%ld", FE_FindTextRes((Input_GetPadType(i) == 1 ? 1 : 0) + 4002), i + 1);
                FE_SelectFont(1);
                FE_DrawString(r + 155, g + 155, b + 155, fe->text, 237, y + 77, 1);
            } else {
                FE_SelectFont(1);
                FE_DrawString(224, 224, 10, FE_FindTextRes(4001), 237, y + 72, 1);
                FE_SelectFont(0);
                FE_SetFontDropShadow(1.0f, 0.95f);
#ifdef VERSION_RELEASE
                FE_DrawString(r + 155, g + 155, b + 155, FE_FindTextRes(2500), 237, y + 97, 1);
                FE_DrawString(r + 155, g + 155, b + 155, FE_FindTextRes(2501), 237, y + 113, 1);
#else
                FE_DrawString(r + 155, g + 155, b + 155, FE_FindTextRes(2500), 237, y + 96, 1);
#endif
                FE_SetFontDropShadow(0.0f, 0.0f);
            }
        }
    }
    FE_GrabInputs();
#ifdef VERSION_RELEASE
    start = gFEData.numPlayers == 1 ? FE_CheckInput(PAD_CROSS, 1, 1) : 0;
    if (fe->player[1] == 0 && (start || join) && gFEData.numPlayers == 1) {
        gFEData.numPlayers = 2;
        if (start) {
            UAudio_AddCockpitSound(0x48, -1);
        }
    }
#else
    if (fe->player[1] == 0 && (FE_CheckInput(PAD_CROSS, 1, 1) || join) && gFEData.numPlayers == 1) {
        gFEData.numPlayers = 2;
        UAudio_AddCockpitSound(0x48, -1);
    }
#endif
    for (p = 0; p < gFEData.numPlayers; p++) {
        y = p * 185;
        if (fe->player[p] == 1) {
            fe->lastPlayer = -1;
#ifdef VERSION_RELEASE
            j = FE_RenderQuestion(0, y + 55, FE_FindTextRes(2502), &fe->namePrompt[p], p);
            if (j != -1) {
                if (fe->lastPlayer >= 0) {
                    if (j) {
                        Input_SetVibrationStatus(p, 1);
                        Input_VibrateBuzz(p, 1);
                    } else {
                        Input_SetVibrationStatus(p, 0);
                    }
                    gFEData.vibration[p] = j ? 1 : 0;
                }
                fe->player[p] = 0;
            }
#else
            answer = FE_RenderQuestion(0, y + 59, FE_FindTextRes(2502), &fe->namePrompt[p], p);
            if (answer != -1) {
                if (fe->lastPlayer >= 0) {
                    if (answer) {
                        Input_SetVibrationStatus(p, 1);
                        Input_VibrateBuzz(p, 1);
                    } else {
                        Input_SetVibrationStatus(p, 0);
                    }
                    gFEData.vibration[p] = answer ? 1 : 0;
                }
                fe->player[p] = 0;
            }
#endif
        } else {
            i = fe->player[p] = 0;
            if (FE_CheckInput(PAD_LEFT, p, 1)) {
                i = -1;
            } else if (FE_CheckInput(PAD_RIGHT, p, 1)) {
                i = 1;
            }
            if (i) {
#ifdef VERSION_RELEASE
                n = gFEData.controllerConfig[p] + i;
                gFEData.controllerConfig[p] = WRAP(n, 3);
#else
                n = gFEData.controllerConfig[p] + i;
                gFEData.controllerConfig[p] = CLAMP(n, 2);
#endif
                fe->changed = 1;
            } else if (FE_CheckInput(PAD_TRIANGLE, p, 1)) {
                fe->next = FE_SCREEN_GAME_OPTIONS;
            } else if (FE_CheckInput(PAD_L1, p, 1) && Input_CanPadVibrate(p)) {
                fe->namePrompt[p] = gFEData.vibration[p];
                fe->player[p] = 1;
                UAudio_AddCockpitSound(0x48, -1);
            }
        }
    }
    FE_ReleaseInputs();
    for (i = 0; i < 2; i++) {
        if (gFETransitionActive == 0) {
            fe->slide[i] -= fe->slideDir[i] * (gSimuTickLastFrameDuration * 50);
            if (fe->slide[i] < 0) {
                fe->slide[i] = 0;
                fe->slideDir[i] = 0;
            } else if (fe->slide[i] > 20000) {
                fe->slide[i] = 20000;
                fe->slideDir[i] = 0;
            }
        }
    }
    if (fe->leaving) {
        gFEData.numPlayers = fe->savedNumPlayers;
#ifdef VERSION_RELEASE
        if (fe->screenVar != gFEData.controllerConfig[0]) {
            gFEData.controlsPending = 1;
        }
#endif
    }
}

void FE_HandleET_SetName(void)
{
    char letter[2];
    s32 r, g, b;
    FE_Manager *fe;
    s32 i;
    s32 j;
    s32 y;
    s32 end;
    s32 player;
#ifndef VERSION_RELEASE
    s32 pan;
#endif
    s32 x0;
    s32 y0;
    s32 x1;
    s32 y1;
    s32 w;
    f32 open;

    fe = pFEndData;
    if (fe->entering) {
        FE_SetupBackground(2);
        FE_SetupGenImage(0, 0, 192, 128, 190, 115);
        FE_SetupGenImage(1, 1, 160, 48, 151, 47);
        FE_SetupGenImage(2, 2, 160, 48, 151, 47);
        fe->question = 0;
        fe->asking = 0;
        fe->fade[1] = fe->fade[0] = 0;
        fe->column[0] = fe->column[1] = 6;
        fe->row[0] = fe->row[1] = 4;
        if (fe->prevScreen != FE_SCREEN_PLAYER_STATS) {
            fe->numNames = gFEData.numPlayers;
            fe->player[0] = 0;
            fe->player[1] = 1;
        }
        if (gFEData.names[fe->player[0]].set == 0) {
            strcpy(fe->names[fe->player[0]], "");
        } else {
            strcpy(fe->names[fe->player[0]], gFEData.names[fe->player[0]].name);
        }
        if (gFEData.names[fe->player[1]].set == 0) {
            strcpy(fe->names[fe->player[1]], "");
        } else {
            strcpy(fe->names[fe->player[1]], gFEData.names[fe->player[1]].name);
        }
    }
    FE_FindPulse(&r, &g, &b, 1);
    y = fe->numNames == 1 ? 0 : -10;
    letter[1] = 0;
    end = fe->numNames * 204 + 4 + (fe->numNames == 2 ? 2 : -7);
    open = (f32)fe->asking / end;
    FE_RenderBackground(0x800);
    if (fe->prevScreen == FE_SCREEN_TRACK_SELECT || fe->prevScreen == FE_SCREEN_GAME_OPTIONS) {
        i = 4;
    } else {
        i = 16;
    }
    if (fe->numNames == 1) {
        FE_RenderHelp(0, pButtonHelp[i], 33, y + 400, 36, 474, 0);
    } else {
#ifdef VERSION_RELEASE
        FE_RenderHelp(fe->player[0], pButtonHelp[fe->column[0] != 255 ? i : 13], 44, y + 203, 36, 451, 2);
        switch (fe->column[1]) {
        case 255:
            i = 13;
            break;
        }
        FE_RenderHelp(fe->player[1], pButtonHelp[i], 44, y + 410, 36, 471, 2);
#else
        if (fe->column[0] != 255) {
            FE_RenderHelp(fe->player[0], pButtonHelp[i], 44, y + 203, 36, 451, 2);
        }
        if (fe->column[1] != 255) {
            FE_RenderHelp(fe->player[1], pButtonHelp[i], 44, y + 410, 36, 471, 2);
        }
#endif
        FE_DrawLine(258, 258, 280, 41, 227, 427, 227, 2, 0);
    }
    for (i = 0; i < fe->numNames; i++) {
        s32 top = y + i * 204;

        player = fe->player[i];
        y0 = (s16)(top + 66);
        y1 = (s16)(top + 180);
        y1 = (s16)(y0 + open * (y1 - y0));
        FE_FillRect(50, 50, 50, 263, y0, 423, y1, -161);
        FE_DecorateFrame(0, 0, 0, 263, y0, 422, y1 - 1, 2);
        FE_FrameRect(128, 128, 80, 263, y0, 422, y1 - 1, 1, -256);
        y0 = (s16)(top + 70);
        y1 = (s16)(top + 117);
        y1 = (s16)(y0 + open * (y1 - y0));
#ifdef VERSION_RELEASE
        {
            f32 right = 418.0f;
            f32 z = 0.0f;

            FE_RenderImage(player + 1, 267.0f, y0, right, y1, z);
        }
#else
        FE_RenderImage(player + 1, 267.0f, y0, 418.0f, y1, 0.0f);
#endif
        FE_SelectFont(0);
        FE_DrawStringBox(224, 224, 10, FE_FindTextRes(fe->namePrompt[player] + 2000), 266, y0 + 72, 414, y1 + 85, 1);
        if (fe->asking == end) {
            if (fe->column[i] != 255) {
                if (fe->fade[i] < 100) {
                    fe->fade[i] = fe->fade[i] + (s32)(0.2f * gSimuTickLastFrameDuration);
                    if (fe->fade[i] > 100) {
                        fe->fade[i] = 100;
                    }
                }
            } else if (fe->fade[i] > 0) {
                fe->fade[i] = fe->fade[i] - (s32)(0.25f * gSimuTickLastFrameDuration);
                if (fe->fade[i] < 0) {
                    fe->fade[i] = 0;
                }
            }
            FE_SelectFont(1);
            for (j = 0; j < strlen(fe->names[player]); j++) {
                letter[0] = fe->names[player][j];
                FE_DrawString(5, 5, 5, letter, j * 18 + 277, top + 93, 1);
            }
            if (fe->column[i] != 255 && j < 8) {
#ifdef VERSION_RELEASE
                FE_FillRect(b * 2 + 20, b * 2 + 20, b * 2 + 110, j * 18 + 272, top + 94, j * 18 + 288, top + 113,
                            -(b * 3 + 155));
#else
                s32 glow = b * 2;

                FE_FillRect(glow + 20, glow + 20, glow + 110, j * 18 + 272, top + 94, j * 18 + 288, top + 113,
                            -(glow + b + 155));
#endif
            }
            if (fe->column[i] != 255 || fe->fade[i]) {
                FE_SetImageOpacity(0.01f * fe->fade[i]);
#ifdef VERSION_RELEASE
                {
                    f32 imageTop = top + 65;
                    f32 right = 237.0f;
                    f32 bottom = top + 181;

                    FE_RenderImage(0, 47.0f, imageTop, right, bottom, 0.0f);
                }
#else
                FE_RenderImage(0, 47.0f, top + 65, 237.0f, top + 181, 0.0f);
#endif
                FE_DecorateFrame(0, 0, 0, 47, top + 65, 237, top + 182, 1);
                FE_SetImageOpacity(1.0f);
                w = fe->row[i] < 4 ? 1 : 3;
                x0 = (s16)(fe->column[i] * 21 + 47);
                y0 = (s16)(top + (fe->row[i] * 23 + 65));
                x1 = (s16)(fe->column[i] * 21 + 47 + w * 21);
                y1 = (s16)(top + (fe->row[i] * 23 + 89));
                FE_FillRect(128, 128, 128, x0, y0, x1 - 1, y1 - 1, -(r + 1) * 4);
                FE_FrameRect(r * 8, g * 8, b * 8, x0, y0, x1, y1, 2, 0);
            }
        }
    }
    FE_GrabInputs();
    for (i = 0; i < fe->numNames; i++) {
        player = fe->player[i];
#ifndef VERSION_RELEASE
        pan = fe->numNames == 1 ? -1 : player;
#endif
        if (FE_CheckInput(PAD_CROSS, player, 1)) {
            if (fe->row[i] == 4) {
                if (fe->column[i] == 0) {
                    if (strlen(fe->names[player]) < 8) {
                        fe->names[player][strlen(fe->names[player]) + 1] = 0;
                        fe->names[player][strlen(fe->names[player])] = ' ';
                        FE_NAME_SOUND(0x57);
                    } else {
                        FE_NAME_SOUND(0x4C);
                    }
                } else if (fe->column[i] == 3) {
                    if (strlen(fe->names[player])) {
                        fe->names[player][strlen(fe->names[player]) - 1] = 0;
                        FE_NAME_SOUND(0x58);
                    }
                } else if (fe->column[i] == 6) {
#ifndef VERSION_RELEASE
                    if (strlen(fe->names[player])) {
                        strcpy(gFEData.names[player].name, fe->names[player]);
                        gFEData.names[player].set = 1;
                    } else {
                        gFEData.names[player].set = 0;
                    }
#endif
                    if (fe->numNames == 1 || (fe->column[i == 0 ? 1 : 0] == 255 && fe->row[i == 0 ? 1 : 0] == 255)) {
                        if (fe->prevScreen == FE_SCREEN_TRACK_LOADING || fe->prevScreen == FE_SCREEN_PLAYER_STATS) {
                            fe->next = FE_SCREEN_TRACK_SCORES;
                        } else {
                            if (fe->prevScreen == FE_SCREEN_TRACK_SELECT) {
                                fe->question = 1;
                            }
                            fe->next = 0;
                        }
                    } else {
                        FE_NAME_SOUND(0x48);
                    }
                    fe->column[i] = fe->row[i] = 255;
                }
            } else if (fe->column[i] != 255) {
                if (strlen(fe->names[player]) < 8) {
                    fe->names[player][strlen(fe->names[player]) + 1] = 0;
                    fe->names[player][strlen(fe->names[player])] = letterGrid[fe->row[i]][fe->column[i]];
                    if ((fe->names[player][strlen(fe->names[player]) - 1] < '0' || fe->names[player][strlen(fe->names[player]) - 1] > '9') &&
                        (strlen(fe->names[player]) == 1 || fe->names[player][strlen(fe->names[player]) - 2] == ' ')) {
                        fe->names[player][strlen(fe->names[player]) - 1] -= 0x20;
                    }
                    FE_NAME_SOUND(0x56);
                } else {
                    FE_NAME_SOUND(0x4C);
                }
            }
        } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
#ifdef VERSION_RELEASE
            if (fe->column[player] == 255) {
                fe->column[player] = 6;
                fe->row[player] = 4;
                UAudio_AddCockpitSound(0x5C, -1);
            } else
#endif
                if (fe->prevScreen == FE_SCREEN_TRACK_SELECT || fe->prevScreen == FE_SCREEN_GAME_OPTIONS) {
                fe->next = 0;
            }
        } else if (fe->column[i] != 255) {
            FE_RoamGrid(i, player);
        }
    }
    FE_ReleaseInputs();
    if (fe->asking < end) {
        fe->asking = fe->asking + (s32)(0.8f * gSimuTickLastFrameDuration);
        if (fe->asking > end) {
            fe->asking = end;
        }
    }
    if (fe->leaving) {
#ifdef VERSION_RELEASE
        for (i = 0; i < fe->numNames; i++) {
            player = fe->player[i];
            if (fe->column[i] == 255) {
                if (strlen(fe->names[player])) {
                    strcpy(gFEData.names[player].name, fe->names[player]);
                    gFEData.names[player].set = 1;
                } else {
                    gFEData.names[player].set = 0;
                }
            }
        }
#endif
        if (fe->question) {
            FE_PrepareRace(0);
            pFEndData->next = FE_SCREEN_START_RACE;
        }
    }
}

#ifdef VERSION_RELEASE
void FE_FadeMusic(s32 direction);
void UAudio_StartFrontEndCars(s32 count);
void UAudio_StopFrontEndCars(void);

#define CAR_CLASS    ability
#define SOUND_PLAYER -1
#else
#define CAR_CLASS    j
#define SOUND_PLAYER class
#endif

void FE_HandleET_CarSelect(void)
{
    s32 j;
    s32 i;
    FE_Manager *fe;
    s32 r, g, b;
    s32 class;
    s32 y;
    char number[16];
    s32 width;
    s32 top;
#ifdef VERSION_RELEASE
    s32 ability;
#endif

    fe = pFEndData;
    if (fe->entering) {
        FE_PollCarLoading(1);
        for (i = 0; i < gFEData.numPlayers; i++) {
            fe->carSpeed[i] = 0;
            fe->carX[i] = 0;
            fe->carOn[i] = 0;
            fe->vehicles[i] = 0;
        }
        if (fe->prevScreen != FE_SCREEN_CAR_SELECT) {
            fe->carMode[0] = FE_CAR_OWN;
            fe->carMode[1] = gFEData.numPlayers == 1 ? FE_CAR_CHOSEN : FE_CAR_OWN;
            fe->pickingRivals = 0;
            for (j = 0; j < 8; j++) {
                fe->savedRacers[j].team = 100;
            }
            for (i = 0; i < gFEData.numPlayers; i++) {
                FE_GotoCar(i, gFEData.playerCar[i], gFEData.playerSkin[i]);
            }
        } else {
            for (i = 0; i < gFEData.numPlayers; i++) {
                if (fe->carMode[i] == FE_CAR_OWN) {
                    FE_GotoCar(i, gFEData.playerCar[i], gFEData.playerSkin[i]);
                } else if (fe->carMode[i] == FE_CAR_TEAMMATE) {
                    FE_GotoCar(i, gFEData.teammateCar[i], gFEData.teammateSkin[i]);
                } else if (fe->carMode[i] > 0 && fe->carMode[i] < 8) {
                    FE_GotoCar(i, gFEData.rivalCar[fe->carMode[i] - 1], gFEData.rivalSkin[fe->carMode[i] - 1]);
                }
            }
        }
        if (fe->pickingRivals == 0) {
            fe->savedNumPlayers = gFEData.numPlayers;
        } else if (fe->pickingRivals == 1) {
            fe->savedNumPlayers = 1;
        }
        if (fe->savedNumPlayers == 1) {
            FE_SetupBackground(9);
            FE_SetupTXFImage(144, 16, 1, 7, 16, 16, 16, 16);
        } else {
            FE_SetupBackground(-1);
            FE_SetupGenImage(3, 8, 128, 128, 128, 128);
            FE_SetupGenImage(4, 9, 128, 128, 128, 128);
        }
        if (fe->prevScreen != FE_SCREEN_CAR_SELECT) {
#ifdef VERSION_RELEASE
            FE_FadeMusic(-1);
            {
                f32 pitch = 0.3926991f;
                f32 yaw = 0.0f;

                FE_PrepareTrack(fe->savedNumPlayers, 1, 0, yaw, pitch);
            }
        } else {
            FE_PrepareTrack(fe->savedNumPlayers, 1, 3, 0.0f, 0.3926991f);
        }
        UAudio_StartFrontEndCars(fe->savedNumPlayers);
#else
            FE_PrepareTrack(fe->savedNumPlayers, 1, 0, 0.0f, 0.3926991f);
        } else {
            FE_PrepareTrack(fe->savedNumPlayers, 1, 3, 0.0f, 0.3926991f);
        }
#endif
    }
    FE_PollCarLoading(0);
    if (fe->savedNumPlayers == 1) {
        FE_RenderBackground(0x800);
    }
    FE_FindPulse(&r, &g, &b, 2);
    r = r * 8;
    g = g * 8;
    b = b * 8;
    FE_GrabInputs();
    FE_SimulateTrack(fe->savedNumPlayers);
    for (i = 0; i < fe->savedNumPlayers; i++) {
        if (fe->savedNumPlayers == 1) {
            width = 107;
        } else {
            width = 91;
        }
        FE_RenderTrack(i, fe->savedNumPlayers, 1);
        if (fe->carSpeed[i] < 0) {
            if (fe->carX[i] > -width) {
                fe->carX[i] += fe->carSpeed[i];
                if (fe->carX[i] <= -width) {
                    if (FE_CheckInput(PAD_RIGHT, i, 0)) {
                        fe->carOn[i] = 1;
                        goto next;
                    }
                    fe->carX[i] = -width;
                }
                FE_RenderCarSlots(i, 0, 3, 1);
            } else {
next:
                y = fe->carSlots[i][0].image;
                for (j = 0; j < 3; j++) {
                    fe->carSlots[i][j] = fe->carSlots[i][j + 1];
                }
                fe->carSlots[i][3].image = y;
                fe->car[i] = fe->carSlots[i][1].car;
                if (!fe->carOn[i]) {
                    FE_LoadCarResource(i, fe->carSlots[i][1].car, fe->carSkin[i]);
                }
                if (fe->carOn[i]) {
                    fe->carX[i] += width;
                    fe->carSlots[i][3].skin = fe->carSkin[i];
                    if (fe->car[i] >= 34) {
                        fe->carSlots[i][3].car = -(34 - (s8)fe->car[i]);
                    } else {
                        fe->carSlots[i][3].car = (s8)fe->car[i] + 2;
                    }
                    FE_SetupCarImage(fe->carPictures[fe->carSlots[i][3].car][fe->carSlots[i][3].skin].id, fe->carSlots[i][3].image);
                    FE_RenderCarSlots(i, 0, 3, 1);
                } else {
                    FE_RenderCarSlots(i, 0, 2, 0);
                    fe->carSpeed[i] = 0;
                }
            }
        } else if (fe->carSpeed[i] > 0) {
            if (fe->carX[i] < 0) {
                fe->carX[i] += fe->carSpeed[i];
                if (fe->carX[i] >= 0) {
                    if (FE_CheckInput(PAD_LEFT, i, 0)) {
                        fe->carOn[i] = 1;
                        goto prev;
                    }
                    fe->carX[i] = 0;
                }
                FE_RenderCarSlots(i, 0, 3, 1);
            } else {
prev:
                fe->car[i] = fe->carSlots[i][1].car;
                if (!fe->carOn[i]) {
                    FE_LoadCarResource(i, fe->carSlots[i][1].car, fe->carSkin[i]);
                }
                if (fe->carOn[i]) {
                    fe->carX[i] -= width;
                    j = fe->carSlots[i][3].image;
                    fe->carSlots[i][3] = fe->carSlots[i][2];
                    fe->carSlots[i][2] = fe->carSlots[i][1];
                    fe->carSlots[i][1] = fe->carSlots[i][0];
                    fe->carSlots[i][0].image = j;
                    fe->carSlots[i][0].skin = fe->carSkin[i];
                    if (fe->car[i] < 2) {
                        fe->carSlots[i][0].car = (s8)fe->car[i] + 34;
                    } else {
                        fe->carSlots[i][0].car = (s8)fe->car[i] - 2;
                    }
                    FE_SetupCarImage(fe->carPictures[fe->carSlots[i][0].car][fe->carSlots[i][0].skin].id, fe->carSlots[i][0].image);
                    FE_RenderCarSlots(i, 0, 3, 1);
                } else {
                    FE_RenderCarSlots(i, 0, 2, 0);
                    fe->carSpeed[i] = 0;
                }
            }
        } else {
            FE_RenderCarSlots(i, 0, 2, 0);
        }
        if (fe->savedNumPlayers == 1) {
            y = fe->carSkin[0] * 43;
            FE_DecorateFrame(r / 2 + 82, g / 2 + 82, b / 2 + 92, 237, 34, 340, 101, 1);
            FE_FillRect(140, 142, 142, 34, y + 40, 119, y + 66, -201);
            FE_DecorateFrame(0, 0, 0, 34, y + 40, 118, y + 66, 2);
            FE_SelectFont(1);
            FE_SetFontDropShadow(2.0f, 0.95f);
            if (fe->carSkin[0] != 0) {
                y = 230;
            } else {
                y = 10;
            }
            FE_DrawString(230, 230, y, FE_FindTextRes(4008), 72, 42, 1);
            y = fe->carSkin[0] != 1 ? 230 : 10;
            FE_DrawString(230, 230, y, FE_FindTextRes(4009), 71, 85, 1);
            if (fe->carSkin[0] != 2) {
                y = 230;
            } else {
                y = 10;
            }
            FE_DrawString(230, 230, y, FE_FindTextRes(4010), 71, 128, 1);
            FE_SetFontDropShadow(0.0f, 0.0f);
            FE_SelectFont(3);
            FE_SetFontOpacity(0.22f);
            FE_DrawString(5, 5, 5, pDriverID[fe->carSlots[0][1].car].name, 293, 135, 1);
            FE_SetFontOpacity(1.0f);
            FE_DrawString(230, 230, 230, pDriverID[fe->carSlots[0][1].car].name, 286, 128, 1);
            if (FE_GetCarLock(fe->car[0], fe->carSkin[0]) == 1) {
                CAR_CLASS = pDriverID[fe->carSlots[0][1].car].physics;
                FE_SelectFont(0);
                FO_vSetCurrentScaleFactor(0.84f, 0.9f * gScrnY_ModScale);
                FO_vSetCurrentSpacingScaleFactor(1.05f);
                FE_SetFontGlow(0.6f);
#ifdef VERSION_RELEASE
                FE_SetFontDropShadow(2.0f, 1.0f);
#else
                {
                    f32 opacity = 1.0f;

                    FE_SetFontDropShadow(2.0f, opacity);
                }
#endif
                FE_DrawString(200, 200, 200, FE_FindTextRes(2905), 438, 341, 2);
                FE_DrawString(200, 200, 200, FE_FindTextRes(2906), 438, 356, 2);
                FE_DrawString(200, 200, 200, FE_FindTextRes(2907), 438, 371, 2);
                FE_SetFontGlow(0.0f);
#ifdef VERSION_RELEASE
                {
                    f32 distance = 0.0f;

                    FE_SetFontDropShadow(distance, 0.0f);
                }
#else
                {
                    f32 opacity = 0.0f;

                    FE_SetFontDropShadow(0.0f, opacity);
                }
#endif
                y = (s32)(21.0f * pCarAbilities[CAR_CLASS].bars[0]) - 11;
                FE_FillRect(5, 5, 5, 442, 343, y * 6 + 443, 352, -181);
                for (j = 0; j < y; j++) {
#ifdef VERSION_RELEASE
                    {
                        f32 z = 0.0f;
                        f32 x0 = j * 6 + 442;

                        FE_RenderImage(7, x0, 345.0f, j * 6 + 448, 351.0f, z);
                    }
#else
                    {
                        f32 x0 = j * 6 + 442;
                        f32 y0 = 345.0f;
                        f32 x1 = j * 6 + 448;
                        f32 y1 = 351.0f;

                        FE_RenderImage(7, x0, y0, x1, y1, 0.0f);
                    }
#endif
                }
                y = (s32)(21.0f * pCarAbilities[CAR_CLASS].bars[1]) - 11;
                FE_FillRect(5, 5, 5, 442, 358, y * 6 + 443, 367, -181);
                for (j = 0; j < y; j++) {
#ifdef VERSION_RELEASE
                    {
                        f32 x0 = j * 6 + 442;
                        f32 x1 = j * 6 + 448;
                        f32 y1 = 366.0f;

                        FE_RenderImage(7, x0, 360.0f, x1, y1, 0.0f);
                    }
                }
                y = (s32)(21.0f * pCarAbilities[CAR_CLASS].bars[2]) - 11;
                FE_FillRect(5, 5, 5, 442, 373, y * 6 + 443, 382, -181);
                for (j = 0; j < y; j++) {
                    {
                        f32 x0 = j * 6 + 442;
                        f32 x1 = j * 6 + 448;
                        f32 y1 = 381.0f;

                        FE_RenderImage(7, x0, 375.0f, x1, y1, 0.0f);
                    }
#else
                    FE_RenderImage(7, j * 6 + 442, 360.0f, j * 6 + 448, 366.0f, 0.0f);
                }
                y = (s32)(21.0f * pCarAbilities[CAR_CLASS].bars[2]) - 11;
                FE_FillRect(5, 5, 5, 442, 373, y * 6 + 443, 382, -181);
                for (j = 0; j < y; j++) {
                    FE_RenderImage(7, j * 6 + 442, 375.0f, j * 6 + 448, 381.0f, 0.0f);
#endif
                }
            }
            if (fe->carMode[0] != FE_CAR_CHOSEN) {
                FE_RenderCarModel(0, 1, 1);
                if (fe->carSpeed[0] == 0) {
                    if (FE_GetCarLock(fe->car[0], fe->carSkin[0]) == 0) {
                        fe->lockDir[0] = -1;
                        fe->lockShown[0] = 1;
                    } else {
                        fe->lockDir[0] = 1;
                    }
                    if (fe->lockDir[0] == 1 && fe->lockTime[0] == 0) {
                        fe->lockShown[0] = 0;
                    }
                }
                if (fe->lockShown[0]) {
#ifdef VERSION_RELEASE
                    {
                        f32 posY = -((FE_SLIDE_END - fe->lockTime[0]) / 5000.0f);
                        f32 roll = 0.0f;
                        f32 posX = 0.0f;

                        FE_RenderInterfaceModel(0, posX, posY, 1.0f, 0.0f, 0.0f, roll, 4);
                    }
#else
                    FE_RenderInterfaceModel(0, 0.0f, -((FE_SLIDE_END - fe->lockTime[0]) / 5000.0f), 1.0f, 0.0f,
                                            0.0f, 0.0f, 4);
#endif
                }
                FE_RenderTrack(0, 1, 0);
                FE_RenderCarModel(0, 1, 0);
                PR_vSetCurrentViewportFromCamera(fe->camera[0]);
                if (FE_GetCarLock(fe->car[0], fe->carSkin[0]) == 0 && fe->slide[0] == FE_SLIDE_END) {
                    Vec4 position = { 0.0f, 0.0f, 1.0f, 0.0f };

                    position.x = 0.7519531f * gScrnX_ModScale;
                    position.y = 0.7826087f * gScrnY_ModScale;
                    {
                        Vec4 inner = { 0.9f, 0.75f, 0.0f, 0.0f };
                        Vec4 outer = { 0.35f, 0.35f, 0.4f, 0.0f };

                        outer.w = 0.09f + 0.001f * (gGameTick % 40);
                        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                                          80.0f / 512.0f * gScrnX_ModScale, 0.0f, 7, 0.0f, 0);
                        outer.w = 0.13f;
                        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                                          0.0625f * gScrnX_ModScale, 0.0f, 2, 0.0f, 0);
                        ColGlow_RenderAllGlowInCurrentList(0);
                        gCurrentGlowDefsThisFrame->count = 0;
                    }
                    FE_DecorateString(1, FE_FindTextRes(4011), 385, 346);
#ifdef VERSION_RELEASE
                    {
                        f32 posY = 340.0f;

                        FE_RenderInterfaceModel(0, 385.0f, posY, 3.4f, 0.017453292f * (fe->angle % 360), 0.0f,
                                                0.0f, 0);
                    }
#else
                    {
                        f32 posX = 385.0f;
                        f32 yaw = 0.017453292f * (fe->angle % 360);
                        f32 posY = 340.0f;
                        f32 scale = 3.4f;

                        FE_RenderInterfaceModel(0, posX, posY, scale, yaw, 0.0f, 0.0f, 0);
                    }
#endif
                }
            }
            y = 18;
            FE_RenderHelp(0, pButtonHelp[y], 33, 400, 36, 474, 1);
            if (fe->carMode[0] == FE_CAR_TEAMMATE && gFETransitionActive != -1) {
                FE_FillRect(25, 65, 0, 31, 175, 127, 194, 0);
                FE_DecorateFrame(r, g, b, 30, 174, 126, 194, 2);
                FE_SelectFont(1);
                FE_DrawString(230, 230, 230, FE_FindTextRes(2902), 33, 173, 0);
            } else if (fe->carMode[0] > 0 && fe->carMode[0] < 8) {
#ifdef VERSION_RELEASE
                FE_FillRect(25, 65, 0, 36, 172, 137, 192, 0);
                FE_DecorateFrame(r, g, b, 34, 172, 137, 192, 0);
                FE_SelectFont(1);
                sprintf(number, "%s %ld", FE_FindTextRes(2903), fe->carMode[0]);
                FE_DrawString(230, 230, 230, number, 83, 171, 1);
                FE_RenderHelp(0, pButtonHelp[19], 24, 201, 0, 0, 0);
                if (gFEData.raceType != FE_RACE_SHOWDOWN && gFEData.raceType != FE_RACE_2P_SHOWDOWN) {
                    FE_RenderHelp(0, pButtonHelp[11], 24, 221, 0, 0, 0);
                }
#else
                FE_FillRect(25, 65, 0, 31, 172, 131, 192, 0);
                FE_DecorateFrame(r, g, b, 30, 172, 131, 192, 0);
                FE_SelectFont(1);
                sprintf(number, "%s %ld", FE_FindTextRes(2903), fe->carMode[0]);
                FE_DrawString(230, 230, 230, number, 78, 171, 1);
                FE_RenderHelp(0, pButtonHelp[19], 42, 201, 0, 0, 0);
#endif
            }
        } else {
            char text[128];

            top = i != 0 ? -9 : 0;
            DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
            DL_vSetDisplayListPosition(2, 0.0f);
            DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
            DS_vAddChangingStates();
            DS_FlushStates();
            if (fe->carMode[i] != FE_CAR_TEAMMATE) {
                if (fe->carMode[i] != FE_CAR_CHOSEN && fe->next != FE_SCREEN_CAR_SELECT) {
                    FE_SetImageOpacity(0.85f);
                } else {
                    FE_SetImageOpacity(0.675f);
                }
#ifdef VERSION_RELEASE
                {
                    f32 y0 = top + 102;
                    f32 x1 = 116.64f;
                    f32 offset = 112.64f;

                    FE_RenderImage(i + 8, 4.0f, y0, x1, offset + (top + 102), 1.0f);
                }
#else
                {
                    f32 y0 = top + 102;
                    f32 y1 = 112.64f + (top + 102);
                    f32 z = 1.0f;

                    FE_RenderImage(i + 8, 4.0f, y0, 116.64f, y1, z);
                }
#endif
                FE_SetImageOpacity(1.0f);
            }
            FE_DecorateFrame(r / 2 + 82, g / 2 + 82, b / 2 + 92, 265, top + 26, 352, top + 81, 2);
            j = top + fe->carSkin[i] * 34;
            FE_FillRect(140, 142, 142, 33, j + 33, 120, j + 55, -201);
            FE_DecorateFrame(r, g, b, 33, j + 33, 119, j + 55, 2);
            FE_SelectFont(1);
            FE_SetFontDropShadow(2.0f, 0.95f);
            FE_DrawString(230, 230, 230, pDriverID[fe->carSlots[i][1].car].name, 136, top + 85, 0);
            FE_SelectFont(1);
            y = fe->carSkin[i] != 0 ? 230 : 10;
            FE_DrawString(230, 230, y, FE_FindTextRes(4008), 38, top + 34, 0);
            y = fe->carSkin[i] != 1 ? 230 : 10;
            FE_DrawString(230, 230, y, FE_FindTextRes(4009), 38, top + 68, 0);
            y = fe->carSkin[i] != 2 ? 230 : 10;
            FE_DrawString(230, 230, y, FE_FindTextRes(4010), 38, top + 102, 0);
            {
                f32 distance = 0.0f;

                FE_SetFontDropShadow(distance, 0.0f);
            }
#ifdef VERSION_RELEASE
            if (fe->carMode[i] == FE_CAR_OWN) {
                y = 17;
            } else if (fe->carMode[i] != FE_CAR_CHOSEN) {
                y = 18;
            } else {
                y = 14;
            }
#else
            y = -1;
            if (fe->carMode[i] == FE_CAR_OWN) {
                y = 17;
            } else if (fe->carMode[i] != FE_CAR_CHOSEN) {
                y = 18;
            }
#endif
            if (y != -1) {
                FE_RenderHelp(i, pButtonHelp[y], 33, top + 200, 36, (y == 18 ? 35 : 9) + 474, 3);
            }
            if (fe->carMode[i] == FE_CAR_TEAMMATE) {
                FE_FillRect(25, 65, 0, 30, top + 154, 123, top + 176, 0);
                FE_DecorateFrame(r, g, b, 29, top + 154, 123, top + 176, 2);
                FE_SelectFont(1);
                FE_DrawString(255, 255, 255, FE_FindTextRes(2902), 32, top + 154, 0);
            }
            if (fe->carMode[i] != FE_CAR_CHOSEN && fe->next != FE_SCREEN_CAR_SELECT) {
                FE_RenderCarModel(i, 2, 1);
                if (fe->carSpeed[i] == 0) {
                    if (FE_GetCarLock(fe->car[i], fe->carSkin[i]) == 0) {
                        fe->lockDir[i] = -1;
                        fe->lockShown[i] = 1;
                    } else {
                        fe->lockDir[i] = 1;
                    }
                    if (fe->lockDir[i] == 1 && fe->lockTime[i] == 0) {
                        fe->lockShown[i] = 0;
                    }
                }
                if (fe->lockShown[i]) {
                    {
                        f32 posX = 0.0f;
                        f32 posY = -((FE_SLIDE_END - fe->lockTime[i]) / 5000.0f);
                        f32 pitch = 0.0f;

                        FE_RenderInterfaceModel(i, posX, posY, 1.0f, 0.0f, pitch, 0.0f, 4);
                    }
                }
                FE_RenderTrack(i, 2, 0);
                FE_RenderCarModel(i, 2, 0);
                PR_vSetCurrentViewportFromCamera(fe->camera[i]);
                if (FE_GetCarLock(fe->car[i], fe->carSkin[i]) == 0 && fe->slide[i] == FE_SLIDE_END) {
                    FE_DecorateString(1, FE_FindTextRes(4011), 425, top + 163);
#ifdef VERSION_RELEASE
                    {
                        f32 posX = 425.0f;
                        f32 scale = 2.9f;
                        f32 posY = top + 157;

                        FE_RenderInterfaceModel(i, posX, posY, scale, 0.017453292f * (fe->angle % 360), 0.0f, 0.0f,
                                                0);
                    }
#else
                    {
                        f32 posY = top + 157;
                        f32 scale = 2.9f;

                        FE_RenderInterfaceModel(i, 425.0f, posY, scale, 0.017453292f * (fe->angle % 360), 0.0f,
                                                0.0f, 0);
                    }
#endif
                }
            } else if (fe->carMode[i] == FE_CAR_CHOSEN || fe->next == FE_SCREEN_CAR_SELECT) {
                if (Input_GetPadType(i) > 1) {
                    FE_SelectFont(1);
                    FE_DrawString(r / 2 + 65, g / 2 + 65, 20, FE_FindTextRes(2904), 260, top + 144, 0);
                    FE_DecorateFrame(0, 0, 0, 255, top + 141, 333, top + 169, 1);
                }
            }
            if (Input_GetPadType(i) <= 1) {
                /*
                 * BUG (release and prototype): This test for an unsupported controller is always false, because
                 * Input_GetPadType returns an unsigned byte. The type of an unsupported controller is 1, not -1. Thus
                 * the game shows "No controller" when an unsupported controller is connected.
                 */
                sprintf(text, "%s%i", FE_FindTextRes((Input_GetPadType(i) == -1 ? 1 : 0) + 4002), i + 1);
                FE_DecorateString(1, text, 254, 130);
            }
#ifdef VERSION_RELEASE
            if (i == 0) {
                FE_DrawLine(85, 100, 85, 0, 223, 512, 223, 1, 0);
            }
#else
            FE_DrawLine(85, 100, 85, 0, 223, 512, 223, 1, 0);
#endif
        }
    }
    for (i = 0; i < fe->savedNumPlayers; i++) {
        if (i == 0 && fe->savedNumPlayers == 1 && gFEData.numPlayers == 2) {
            class = -1;
        } else {
            class = i;
        }
        if (fe->carMode[i] != FE_CAR_CHOSEN) {
            FE_GotoCar(i, -1, -1);
            if (FE_CheckInput(PAD_RIGHT, class, 0)) {
                if (fe->carSpeed[i] == 0) {
                    fe->carSpeed[i] = -8;
                    fe->carX[i] = 0;
                    fe->carSlots[i][3].skin = fe->carSkin[i];
                    if (fe->car[i] >= 34) {
                        fe->carSlots[i][3].car = -(34 - (s8)fe->car[i]);
                    } else {
                        fe->carSlots[i][3].car = (s8)fe->car[i] + 2;
                    }
                    FE_SetupCarImage(fe->carPictures[fe->carSlots[i][3].car][fe->carSlots[i][3].skin].id, fe->carSlots[i][3].image);
                    UAudio_AddCockpitSound(0x47, SOUND_PLAYER);
                }
                fe->carOn[i] = 0;
            } else if (FE_CheckInput(PAD_LEFT, class, 0)) {
                if (fe->carSpeed[i] == 0) {
                    fe->carSpeed[i] = 8;
                    fe->carX[i] = -width;
                    j = fe->carSlots[i][3].image;
                    fe->carSlots[i][3] = fe->carSlots[i][2];
                    fe->carSlots[i][2] = fe->carSlots[i][1];
                    fe->carSlots[i][1] = fe->carSlots[i][0];
                    fe->carSlots[i][0].image = j;
                    fe->carSlots[i][0].skin = fe->carSkin[i];
                    if (fe->car[i] < 2) {
                        fe->carSlots[i][0].car = (s8)fe->car[i] + 34;
                    } else {
                        fe->carSlots[i][0].car = (s8)fe->car[i] - 2;
                    }
                    FE_SetupCarImage(fe->carPictures[fe->carSlots[i][0].car][fe->carSlots[i][0].skin].id, fe->carSlots[i][0].image);
                    UAudio_AddCockpitSound(0x47, SOUND_PLAYER);
                }
                fe->carOn[i] = 0;
            } else {
                y = 0;
                if (FE_CheckInput(PAD_UP, class, 1)) {
                    y = -1;
                } else if (FE_CheckInput(PAD_DOWN, class, 1)) {
                    y = 1;
                }
                if (y) {
                    y = fe->carSkin[i] + y;
                    y = y < 0 ? 0 : (y > 2 ? 2 : y);
                    if (y != fe->carSkin[i]) {
                        fe->slideDir[i] = 0;
                        fe->carSkin[i] = y;
                        for (j = 0; j < 4; j++) {
                            FE_SetupCarImage(fe->carPictures[fe->carSlots[i][j].car][fe->carSlots[i][j].skin = fe->carSkin[i]].id, fe->carSlots[i][j].image);
                        }
                        UAudio_AddCockpitSound(0x46, SOUND_PLAYER);
                        FE_LoadCarResource(i, fe->carSlots[i][1].car, fe->carSkin[i]);
                    }
                }
            }
        }
        if (FE_CheckInput(PAD_CROSS, class, 1) && fe->carSpeed[i] == 0) {
            if (FE_GetCarLock(fe->car[i], fe->carSkin[i]) == 1) {
                if (fe->carMode[i] != FE_CAR_CHOSEN) {
                    UAudio_AddCockpitSound(0x48, SOUND_PLAYER);
                }
                if (fe->carMode[i] == FE_CAR_OWN) {
                    fe->savedRacers[i].player = i;
                    fe->savedRacers[i].carType = fe->car[i];
                    fe->savedRacers[i].level = fe->carSkin[i];
                    fe->savedRacers[i].team = i;
                } else if (fe->carMode[i] == FE_CAR_TEAMMATE) {
                    fe->savedRacers[i + gFEData.numPlayers].player = -1;
                    fe->savedRacers[i + gFEData.numPlayers].carType = fe->car[i];
                    fe->savedRacers[i + gFEData.numPlayers].level = fe->carSkin[i];
                    fe->savedRacers[i + gFEData.numPlayers].team = i;
                } else if (fe->carMode[i] > 0 && fe->carMode[i] < 8) {
                    j = fe->carMode[i] - 1 + (fe->pickTeammate ? gFEData.numPlayers * 2 : gFEData.numPlayers);
                    fe->savedRacers[j].player = -1;
                    fe->savedRacers[j].carType = fe->car[i];
                    fe->savedRacers[j].level = fe->carSkin[i];
#ifdef VERSION_RELEASE
                    fe->savedRacers[j].team = j;
#else
                    fe->savedRacers[j].team = j + 1;
#endif
                    if (fe->carMode[i] == fe->numRivals) {
                        fe->carMode[i] = FE_CAR_CHOSEN;
                    } else {
                        fe->carMode[0]++;
                        FE_GotoCar(0, gFEData.rivalCar[fe->carMode[0] - 1], gFEData.rivalSkin[fe->carMode[0] - 1]);
                    }
                }
                if (fe->carMode[i] == FE_CAR_OWN) {
                    if (fe->pickTeammate) {
                        fe->carMode[i] = FE_CAR_TEAMMATE;
                        FE_GotoCar(i, gFEData.teammateCar[i], gFEData.teammateSkin[i]);
                    } else {
                        fe->carMode[i] = FE_CAR_CHOSEN;
                    }
                } else if (fe->carMode[i] == FE_CAR_TEAMMATE) {
                    fe->carMode[i] = FE_CAR_CHOSEN;
                }
                if (fe->pickingRivals != 1 && fe->carMode[0] == FE_CAR_CHOSEN && fe->carMode[1] == FE_CAR_CHOSEN && fe->pickRivals &&
                    fe->numRivals > 0) {
                    fe->carMode[0] = 1;
                    fe->pickingRivals = 1;
                    if (gFEData.numPlayers == 1) {
                        FE_GotoCar(0, gFEData.rivalCar[0], gFEData.rivalSkin[0]);
                    } else {
                        fe->next = FE_SCREEN_CAR_SELECT;
#ifdef VERSION_RELEASE
                        UAudio_StopFrontEndCars();
#endif
                    }
                }
                if (fe->carMode[0] == FE_CAR_CHOSEN && fe->carMode[1] == FE_CAR_CHOSEN) {
                    fe->next = FE_SCREEN_TRACK_SELECT;
                }
            } else {
                UAudio_AddCockpitSound(0x4C, SOUND_PLAYER);
            }
        } else if (FE_CheckInput(PAD_TRIANGLE, class, 1)) {
            if (fe->carMode[i] == FE_CAR_OWN) {
                UAudio_AddCockpitSound(0x48, SOUND_PLAYER);
            } else {
                UAudio_AddCockpitSound(0x5C, SOUND_PLAYER);
            }
            if (fe->carMode[i] == FE_CAR_OWN) {
                fe->next = FE_SCREEN_RACE_SELECT;
            } else if (fe->carMode[i] == FE_CAR_TEAMMATE) {
                fe->carMode[i] = FE_CAR_OWN;
                FE_GotoCar(i, gFEData.playerCar[i], gFEData.playerSkin[i]);
            } else if (fe->carMode[i] == FE_CAR_CHOSEN) {
                if (fe->pickTeammate) {
                    fe->carMode[i] = FE_CAR_TEAMMATE;
                    FE_GotoCar(i, gFEData.teammateCar[i], gFEData.teammateSkin[i]);
                } else {
                    fe->carMode[i] = FE_CAR_OWN;
                    FE_GotoCar(i, gFEData.playerCar[i], gFEData.playerSkin[i]);
                }
            } else if (fe->pickingRivals == 1) {
                if (fe->carMode[0] > 1) {
                    fe->carMode[0]--;
                    j = fe->carMode[i] - 1 + (fe->pickTeammate ? gFEData.numPlayers * 2 : gFEData.numPlayers);
                    fe->savedRacers[j].team = 100;
                    FE_GotoCar(0, gFEData.rivalCar[fe->carMode[0] - 1], gFEData.rivalSkin[fe->carMode[0] - 1]);
                } else if (gFEData.numPlayers == 2) {
                    if (fe->pickTeammate) {
                        fe->carMode[0] = fe->carMode[1] = FE_CAR_TEAMMATE;
                    } else {
                        fe->carMode[0] = fe->carMode[1] = FE_CAR_OWN;
                    }
                    fe->pickingRivals = 0;
                    fe->next = FE_SCREEN_CAR_SELECT;
#ifdef VERSION_RELEASE
                    UAudio_StopFrontEndCars();
#endif
                } else {
                    if (fe->pickTeammate) {
                        fe->carMode[0] = FE_CAR_TEAMMATE;
                        FE_GotoCar(0, gFEData.teammateCar[0], gFEData.teammateSkin[0]);
                    } else {
                        fe->carMode[0] = FE_CAR_OWN;
                        FE_GotoCar(0, gFEData.playerCar[0], gFEData.playerSkin[0]);
                    }
                    fe->pickingRivals = 0;
                }
            }
        } else if (FE_CheckInput(PAD_SQUARE, class, 1)) {
            if (fe->carMode[i] > 0 && fe->carMode[i] < 8) {
                for (j = fe->carMode[i]; j <= fe->numRivals; j++) {
                    y = j + (fe->pickTeammate ? gFEData.numPlayers * 2 : gFEData.numPlayers) - 1;
                    fe->savedRacers[y].player = -1;
                    fe->savedRacers[y].team = 100;
                }
                fe->carMode[i] = FE_CAR_CHOSEN;
                fe->next = FE_SCREEN_TRACK_SELECT;
#ifdef VERSION_RELEASE
            }
        } else if (FE_CheckInput(PAD_CIRCLE, class, 1)) {
            if (gFEData.raceType != FE_RACE_SHOWDOWN && gFEData.raceType != FE_RACE_2P_SHOWDOWN) {
                if (fe->carMode[i] > 0 && fe->carMode[i] < 8) {
                    if (FE_GetCarLock(fe->car[i], fe->carSkin[i]) == 1) {
                        for (j = fe->carMode[i]; j <= fe->numRivals; j++) {
                            y = j + (fe->pickTeammate ? gFEData.numPlayers * 2 : gFEData.numPlayers) - 1;
                            fe->savedRacers[y].player = -1;
                            fe->savedRacers[y].carType = fe->car[i];
                            fe->savedRacers[y].level = fe->carSkin[i];
                            /*
                             * BUG (release only): The team must be the racer index y, not the opponent number j. In a
                             * single race with 2 players, y is j + 1. Thus the first opponent that this button fills
                             * gets the team of player 2 or of the opponent before it. Attacks between these two cars
                             * have no effect.
                             */
                            fe->savedRacers[y].team = j;
                        }
                        fe->carMode[i] = FE_CAR_CHOSEN;
                        fe->next = FE_SCREEN_TRACK_SELECT;
                    } else {
                        UAudio_AddCockpitSound(0x4C, -1);
                    }
                }
#endif
            }
        } else if (FE_CheckInput(PAD_R1, class, 1)) {
            if (fe->carSpeed[i] == 0 && fe->carMode[i] != FE_CAR_CHOSEN) {
                if (fe->car[i] < 11) {
                    j = 11;
                } else if (fe->car[i] < 14) {
                    j = 14;
                } else if (fe->car[i] < 18) {
                    j = 18;
                } else if (fe->car[i] < 22) {
                    j = 22;
                } else if (fe->car[i] < 36) {
                    j = 0;
                }
                FE_GotoCar(i, j, fe->carSkin[i]);
                UAudio_AddCockpitSound(0x50, SOUND_PLAYER);
            }
        } else if (FE_CheckInput(PAD_L1, class, 1)) {
            if (fe->carSpeed[i] == 0 && fe->carMode[i] != FE_CAR_CHOSEN) {
                if (fe->car[i] < 11) {
                    j = 22;
                } else if (fe->car[i] < 14) {
                    j = 0;
                } else if (fe->car[i] < 18) {
                    j = 11;
                } else if (fe->car[i] < 22) {
                    j = 14;
                } else if (fe->car[i] < 36) {
                    j = 18;
                }
                FE_GotoCar(i, j, fe->carSkin[i]);
                UAudio_AddCockpitSound(0x4F, SOUND_PLAYER);
            }
        }
    }
    FE_ReleaseInputs();
    fe->angle++;
    for (i = 0; i < fe->savedNumPlayers; i++) {
        if (fe->carSpeed[i] > 0) {
            fe->carSpeed[i] = (s32)(0.5f * gSimuTickLastFrameDuration);
        } else if (fe->carSpeed[i] < 0) {
            fe->carSpeed[i] = (s32)(0.5f * -gSimuTickLastFrameDuration);
        }
    }
    if (fe->leaving) {
        DL_vClearAllDisplayLists();
        if (fe->next != FE_SCREEN_CAR_SELECT) {
#ifdef VERSION_RELEASE
            UAudio_StopFrontEndCars();
            FE_FadeMusic(1);
#endif
            FE_PrepareTrack(fe->savedNumPlayers, 1, 1, 0.0f, 0.0f);
        }
    }
}

void FE_HandleET_TrackSelect(void)
{
    s32 r, g, b;
    s32 player;
    s32 num;
    s32 cup;
    s32 i;
    s32 j;
    s32 n;
    s32 bonus;
    s32 tick;
    f32 opacity;
    u8 temp;
    FE_Manager *fe;

    fe = pFEndData;
    player = gFEData.numPlayers == 2 ? -1 : 0;
    if (gFEData.difficulty > 0) {
        bonus = 0;
    } else {
        bonus = 1;
    }
    if (fe->entering) {
        if (fe->prevScreen == FE_SCREEN_HALL_SCORES) {
            gFEData.hallCup = gFEData.locale;
            gFEData.hallTable = gFEData.track;
        } else if (fe->prevScreen == FE_SCREEN_CAR_SELECT) {
            for (i = 0; i < 8; i++) {
                gCarSetup.cars[i] = fe->savedRacers[i];
            }
        }
        gFEData.teamRace = gFEData.raceType == FE_RACE_CHAMP_CYBER || gFEData.raceType == FE_RACE_2P_COOP || gFEData.raceType == FE_RACE_2P_CHAMP_COOP;
        gFEData.championship = !(gFEData.raceType == FE_RACE_SINGLE || gFEData.raceType == FE_RACE_STUNT || gFEData.raceType == FE_RACE_SHOWDOWN ||
                                 gFEData.raceType == FE_RACE_2P_SINGLE || gFEData.raceType == FE_RACE_2P_COOP || gFEData.raceType == FE_RACE_2P_STUNT ||
                                 gFEData.raceType == FE_RACE_2P_SHOWDOWN);
        gFEData.stuntChallenge = gFEData.raceType == FE_RACE_STUNT || gFEData.raceType == FE_RACE_2P_STUNT;
        FE_SetupBackground(gFEData.championship ? 10 : 1);
        pTrkOrder = gFEData.stuntChallenge ? pTrkOrder_Stunt : pTrkOrder_Normal;
        if (!gFEData.championship) {
            if (gFEData.stuntChallenge) {
                gFEData.shownTrack[0] = gFEData.stuntLocale;
                gFEData.shownTrack[1] = gFEData.stuntTrack;
            } else {
                gFEData.shownTrack[0] = gFEData.raceLocale;
                gFEData.shownTrack[1] = gFEData.raceTrack;
            }
        }
        num = gFEData.championship ? 13 : (gFEData.stuntChallenge ? 3 : 15);
        cup = gFEData.championship ? gFEData.cup : gFEData.shownTrack[1] + gFEData.shownTrack[0] * 2;
        fe->scroll[0].id = CUP(cup - 1);
        fe->scroll[1].id = cup;
        fe->scroll[2].id = CUP(cup + 1);
        fe->scroll[3].id = 0;
        for (i = 0; i < 4; i++) {
            fe->scroll[i].sub = 0;
            fe->scroll[i].image = i;
            if (i < 3) {
                if (gFEData.championship) {
                    FE_SetupCupImage(fe->scroll[i].id, fe->scroll[i].image);
                } else {
                    FE_SetupTrackImage(pTrkOrder[fe->scroll[i].id], fe->scroll[i].image);
                }
            }
        }
        fe->mapDistance = 0;
        fe->scrollSpeed = 0;
        fe->scrollX = 0;
        fe->scrollOn = 0;
        fe->screenVar = -3000;
        fe->question = 0;
        fe->numNames = 0;
    } else {
        num = gFEData.championship ? 13 : (gFEData.stuntChallenge ? 3 : 15);
        cup = gFEData.championship ? gFEData.cup : gFEData.shownTrack[1] + gFEData.shownTrack[0] * 2;
    }
    FE_RenderBackground(0x800);
    FE_FindPulse(&r, &g, &b, 2);
    r *= 8;
    g *= 8;
    b *= 8;
    FE_GrabInputs();
    if (gFEData.championship) {
        FE_RenderHelp(0, pButtonHelp[20], 33, 400, 36, 474, 0);
    } else if (!gFEData.stuntChallenge) {
        FE_RenderHelp(0, pButtonHelp[21], 33, 400, 36, 474, 0);
    } else {
        FE_RenderHelp(0, pButtonHelp[23], 33, 400, 36, 474, 0);
    }
    if (fe->scrollSpeed < 0) {
        if (fe->scrollX > -119) {
            fe->scrollX += fe->scrollSpeed;
            if (fe->scrollX < -118) {
                /*
                 * BUG (release and prototype): This test reads only controller 1. The other tests in this function
                 * use the variable "player", which includes controller 2 in a 2-player game. When player 2 holds the
                 * button, the scroll stops for a moment at each picture. The test for the left button has the same
                 * fault.
                 */
                if (FE_CheckInput(PAD_RIGHT, 0, 0)) {
                    fe->scrollOn = 1;
                    goto next;
                }
                fe->scrollX = -119;
            }
            for (i = 0; i < 4; i++) {
                FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, gFEData.championship);
            }
        } else {
next:
            temp = fe->scroll[0].image;
            fe->scroll[0] = fe->scroll[1];
            fe->scroll[1] = fe->scroll[2];
            fe->scroll[2] = fe->scroll[3];
            cup = fe->scroll[1].id;
            fe->scroll[3].image = temp;
stopped:
            if (fe->scrollOn) {
                fe->scrollX += 119;
                fe->scroll[3].sub = 0;
                fe->scroll[3].id = CUP(cup + 2);
                if (gFEData.championship) {
                    FE_SetupCupImage(fe->scroll[3].id, fe->scroll[3].image);
                } else {
                    FE_SetupTrackImage(pTrkOrder[fe->scroll[3].id], fe->scroll[3].image);
                }
                for (i = 0; i < 4; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, gFEData.championship);
                }
            } else {
                for (i = 0; i < 3; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, i * 119 + 78, 40, 0, gFEData.championship);
                }
                fe->scrollSpeed = 0;
            }
        }
    } else if (fe->scrollSpeed > 0) {
        if (fe->scrollX < 0) {
            fe->scrollX += fe->scrollSpeed;
            if (fe->scrollX >= 0) {
                if (FE_CheckInput(PAD_LEFT, 0, 0)) {
                    fe->scrollOn = 1;
                    goto prev;
                }
                fe->scrollX = 0;
            }
            for (i = 0; i < 4; i++) {
                FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, gFEData.championship);
            }
        } else {
prev:
            cup = fe->scroll[1].id;
            if (!fe->scrollOn) {
                goto stopped;
            }
            if (fe->scrollOn) {
                fe->scrollX -= 119;
                temp = fe->scroll[3].image;
                fe->scroll[3] = fe->scroll[2];
                fe->scroll[2] = fe->scroll[1];
                fe->scroll[1] = fe->scroll[0];
                fe->scroll[0].image = temp;
                fe->scroll[0].id = CUP(cup - 2);
                fe->scroll[0].sub = 0;
                if (gFEData.championship) {
                    FE_SetupCupImage(fe->scroll[0].id, fe->scroll[0].image);
                } else {
                    FE_SetupTrackImage(pTrkOrder[fe->scroll[0].id], fe->scroll[0].image);
                }
                for (i = 0; i < 4; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, fe->scrollX + (i * 119 + 78), 40, 0, gFEData.championship);
                }
            } else {
                for (i = 0; i < 3; i++) {
                    FE_RenderTrackImage(fe->scroll[i].image, i * 119 + 78, 40, 0, gFEData.championship);
                }
                fe->scrollSpeed = 0;
            }
        }
    } else {
        for (i = 0; i <= 2; i++) {
            FE_RenderTrackImage(fe->scroll[i].image, i * 119 + 78, 40, 0, gFEData.championship);
        }
    }
    if (gFEData.championship) {
        gFEData.cup = cup;
#ifndef VERSION_RELEASE
        FE_SelectFont(1);
        FE_SetFontDropShadow(2.0f, 0.75f);
        FE_DrawString(r / 2 + 127, g / 2 + 127, 60,
                      FE_FindTextRes(pCupLayout[gFEData.cup][0].track + pCupLayout[gFEData.cup][0].group * 10 + 5000),
                      33, 139, 0);
        FE_DrawString(r / 2 + 127, g / 2 + 127, 60,
                      FE_FindTextRes(pCupLayout[gFEData.cup][1].track + pCupLayout[gFEData.cup][1].group * 10 + 5000),
                      33, 187, 0);
        FE_DrawString(r / 2 + 127, g / 2 + 127, 60,
                      FE_FindTextRes(pCupLayout[gFEData.cup][2].track + pCupLayout[gFEData.cup][2].group * 10 + 5000),
                      33, 235, 0);
        FE_SetFontDropShadow(0.0f, 0.0f);
#endif
        FE_SelectFont(3);
        FE_SetFontDropShadow(3.0f, 0.5f);
        FE_DrawString(230, 230, 230, FE_FindTextRes(gFEData.cup + 5080), 253, 144, 1);
        FE_SetFontDropShadow(0.0f, 0.0f);
        FE_DecorateFrame(r / 2 + 82, g / 2 + 82, b / 2 + 92, 197, 39, 312, 120, 1);

        tick = gSimuTick * 8;
        fe->mapDistance = (tick) % 88000 - 13000;
        FE_RenderSplineMap(pCupLayout[gFEData.cup][2].group, pCupLayout[gFEData.cup][2].track - 1,
                           0.2f - -0.5f / 88000.0f * (fe->mapDistance - 88000), -0.5f / 88000.0f * (fe->mapDistance - 88000));
        fe->mapDistance = (tick + 29333) % 88000 - 13000;
        FE_RenderSplineMap(pCupLayout[gFEData.cup][1].group, pCupLayout[gFEData.cup][1].track - 1,
                           0.2f - -0.5f / 88000.0f * (fe->mapDistance - 88000), -0.5f / 88000.0f * (fe->mapDistance - 88000));
        fe->mapDistance = (tick + 58666) % 88000 - 13000;
        FE_RenderSplineMap(pCupLayout[gFEData.cup][0].group, pCupLayout[gFEData.cup][0].track - 1,
                           0.2f - -0.5f / 88000.0f * (fe->mapDistance - 88000), -0.5f / 88000.0f * (fe->mapDistance - 88000));
#ifdef VERSION_RELEASE
        FE_SelectFont(1);
        FE_SetFontDropShadow(2.0f, 0.75f);
        if (fe->mapDistance >= -10000 && fe->mapDistance <= 19332) {
            tick = 100;
            FE_SetFontGlow(1.8f);
        } else {
            tick = 0;
        }
        if (pCupLayout[gFEData.cup][0].group == 1 && pCupLayout[gFEData.cup][0].track == 1) {
            FO_vSetCurrentScaleFactor(0.9f, gScrnY_ModScale);
        }
        FE_DrawString(r / 2 + 127, g / 2 + 127, tick + 60,
                      FE_FindTextRes(pCupLayout[gFEData.cup][0].track + pCupLayout[gFEData.cup][0].group * 10 + 5000),
                      33, 139, 0);
        FO_vSetCurrentScaleFactor(1.0f, gScrnY_ModScale);
        FE_SetFontGlow(0.0f);
        if (fe->mapDistance >= 19333 && fe->mapDistance <= 48665) {
            tick = 100;
            FE_SetFontGlow(1.8f);
        } else {
            tick = 0;
        }
        FE_DrawString(r / 2 + 127, g / 2 + 127, tick + 60,
                      FE_FindTextRes(pCupLayout[gFEData.cup][1].track + pCupLayout[gFEData.cup][1].group * 10 + 5000),
                      33, 187, 0);
        FE_SetFontGlow(0.0f);
        if (fe->mapDistance < -10000 || (fe->mapDistance >= 48666 && fe->mapDistance <= 77998)) {
            tick = 100;
            FE_SetFontGlow(1.8f);
        } else {
            tick = 0;
        }
        FE_DrawString(r / 2 + 127, g / 2 + 127, tick + 60,
                      FE_FindTextRes(pCupLayout[gFEData.cup][2].track + pCupLayout[gFEData.cup][2].group * 10 + 5000),
                      33, 235, 0);
        FE_SetFontGlow(0.0f);
        FE_SetFontDropShadow(0.0f, 0.0f);
#endif
        if (FE_GetTrackLock(gFEData.cup, gFEData.shownTrack[1]) == 0) {
            Vec4 position = { 0.0f, 0.0f, 1.0f, 0.0f };

            position.x = 0.171875f * gScrnX_ModScale;
            position.y = 0.79152733f * gScrnY_ModScale;
            {
                Vec4 inner = { 0.9f, 0.75f, 0.0f, 0.0f };
                Vec4 outer = { 0.35f, 0.35f, 0.4f, 0.0f };

                outer.w = 0.09f + 0.001f * (gGameTick % 40);
                ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                                  80.0f / 512.0f * gScrnX_ModScale, 0.0f, 7, 0.0f, 0);
                outer.w = 0.13f;
                ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                                  32.0f / 512.0f * gScrnX_ModScale, 0.0f, 2, 0.0f, 0);
                ColGlow_RenderAllGlowInCurrentList(0);
                gCurrentGlowDefsThisFrame->count = 0;
            }
            PR_vSetCurrentViewportFromCamera(fe->camera[0]);
            FE_DecorateString(1, FE_FindTextRes(4011), 88, 350);
            {
                f32 posX = 88.0f;

                FE_RenderInterfaceModel(0, posX, 344.0f, 3.3124f, 0.017453292f * (fe->angle % 360), 0.0f, 0.0f, 0);
            }
        } else {
            opacity = fe->screenVar / 10000.0f;
            if (gFEData.teamRace) {
                if (gFEData.champs2[gFEData.cup][0].time) {
                    FE_RenderStatBox(31, 280, 110, 88, FE_FindTextRes(2613), gFEData.champs2[gFEData.cup][0].name1,
                                     gFEData.champs2[gFEData.cup][0].name2,
                                     -gFEData.champs2[gFEData.cup][0].award, opacity);
                }
            } else {
                if (gFEData.champs1[gFEData.cup][0].time) {
                    FE_RenderStatBox(31, 290, 110, 75, FE_FindTextRes(2613), gFEData.champs1[gFEData.cup][0].name,
                                     NULL, -gFEData.champs1[gFEData.cup][0].award, opacity);
                }
            }
        }
    } else {
        gFEData.shownTrack[0] = pTrkOrder[cup] / 2;
        gFEData.shownTrack[1] = pTrkOrder[cup] % 2;
        FE_SelectFont(3);
        FE_SetFontOpacity(0.22f);
        FE_DrawString(5, 5, 5, FE_FindTextRes(gFEData.shownTrack[1] + gFEData.shownTrack[0] * 10 + 5001), 260, 141, 1);
        FE_SetFontOpacity(1.0f);
        FE_DrawString(230, 230, 230, FE_FindTextRes(gFEData.shownTrack[1] + gFEData.shownTrack[0] * 10 + 5001), 253, 134, 1);
        FE_DecorateFrame(r / 2 + 82, g / 2 + 82, b / 2 + 92, 197, 39, 312, 112, 1);
        FE_RenderSplineMap(gFEData.shownTrack[0], gFEData.shownTrack[1], 0.0f, 0.0f);
        if (FE_GetTrackLock(gFEData.shownTrack[0], gFEData.shownTrack[1]) == 0) {
            Vec4 position = { 0.0f, 0.0f, 1.0f, 0.0f };

            position.x = 0.171875f * gScrnX_ModScale;
            position.y = 0.79152733f * gScrnY_ModScale;
            {
                Vec4 inner = { 0.9f, 0.75f, 0.0f, 0.0f };
                Vec4 outer = { 0.35f, 0.35f, 0.4f, 0.0f };

                outer.w = 0.09f + 0.001f * (gGameTick % 40);
                ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                                  80.0f / 512.0f * gScrnX_ModScale, 0.0f, 7, 0.0f, 0);
                outer.w = 0.13f;
                ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                                  32.0f / 512.0f * gScrnX_ModScale, 0.0f, 2, 0.0f, 0);
                ColGlow_RenderAllGlowInCurrentList(0);
                gCurrentGlowDefsThisFrame->count = 0;
            }
            PR_vSetCurrentViewportFromCamera(fe->camera[0]);
            FE_DecorateString(1, FE_FindTextRes(4011), 88, 350);
            FE_RenderInterfaceModel(0, 88.0f, 344.0f, 3.38f, 0.017453292f * (fe->angle % 360), 0.0f, 0.0f, 0);
        } else {
            opacity = fe->screenVar / 10000.0f;
            if (gFEData.raceType != FE_RACE_SHOWDOWN && gFEData.raceType != FE_RACE_2P_SHOWDOWN) {
                if (gFEData.stuntChallenge) {
                    if (gFEData.stuntRecords[gFEData.shownTrack[0]][gFEData.shownTrack[1]][0].score > 0) {
                        FE_RenderStatBox(32, 291, 109, 75, FE_FindTextRes(2615),
                                         gFEData.stuntRecords[gFEData.shownTrack[0]][gFEData.shownTrack[1]][0].name,
                                         "StuntChallenge",
                                         gFEData.stuntRecords[gFEData.shownTrack[0]][gFEData.shownTrack[1]][0].score, opacity);
                    }
                } else {
                    if (gFEData.raceRecords[gFEData.shownTrack[0]][gFEData.shownTrack[1]][0].time) {
                        FE_RenderStatBox(32, 291, 109, 75, FE_FindTextRes(2615),
                                         gFEData.raceRecords[gFEData.shownTrack[0]][gFEData.shownTrack[1]][0].name, NULL,
                                         gFEData.raceRecords[gFEData.shownTrack[0]][gFEData.shownTrack[1]][0].time, opacity);
                    }
                }
            }
        }
        gFEData.shownTrack[0] = cup / 2;
        gFEData.shownTrack[1] = cup % 2;
        if (gFEData.stuntChallenge) {
            gFEData.stuntLocale = gFEData.shownTrack[0];
            gFEData.stuntTrack = gFEData.shownTrack[1];
        } else {
            gFEData.raceLocale = gFEData.shownTrack[0];
            gFEData.raceTrack = gFEData.shownTrack[1];
        }
    }
    if (FE_CheckInput(PAD_RIGHT, player, 0)) {
        if (fe->scrollSpeed == 0) {
            fe->scrollSpeed = -1;
            fe->scrollX = 0;
            fe->scroll[3].id = CUP(cup + 2);
            fe->scroll[3].sub = 0;
            fe->unk_8E4 = -1;
            fe->changed = 1;
            if (gFEData.championship) {
                FE_SetupCupImage(fe->scroll[3].id, fe->scroll[3].image);
            } else {
                FE_SetupTrackImage(pTrkOrder[fe->scroll[3].id], fe->scroll[3].image);
            }
        }
        fe->scrollOn = 0;
    } else if (FE_CheckInput(PAD_LEFT, player, 0)) {
        if (fe->scrollSpeed == 0) {
            fe->scrollSpeed = 1;
            fe->scrollX = -119;
            temp = fe->scroll[3].image;
            fe->scroll[3] = fe->scroll[2];
            fe->scroll[2] = fe->scroll[1];
            fe->scroll[1] = fe->scroll[0];
            fe->scroll[0].image = temp;
            fe->scroll[0].id = CUP(cup - 2);
            fe->scroll[0].sub = 0;
            fe->unk_8E4 = -1;
            fe->changed = 1;
            if (gFEData.championship) {
                FE_SetupCupImage(fe->scroll[0].id, fe->scroll[0].image);
            } else {
                FE_SetupTrackImage(pTrkOrder[fe->scroll[0].id], fe->scroll[0].image);
            }
        }
        fe->scrollOn = 0;
    } else if (FE_CheckInput(PAD_SQUARE, player, 1)) {
        if (fe->scrollSpeed == 0) {
            if (!gFEData.championship) {
                gFEData.names[0].record = gFEData.names[1].record = -1;
                gFECurrentLocale = cup;
                gFEData.locale = pTrkOrder[cup] / 2;
                gFEData.track = pTrkOrder[cup] % 2;
                fe->next = FE_SCREEN_TRACK_SCORES;
            } else {
                gFEData.locale = gFEData.hallCup;
                gFEData.track = gFEData.hallTable;
                gFEData.hallCup = gFEData.cup;
                gFEData.hallTable = gFEData.teamRace ? 1 : 0;
                fe->next = FE_SCREEN_HALL_SCORES;
            }
        }
    } else if (FE_CheckInput(PAD_CROSS, player, 1)) {
        if (FE_GetTrackLock(gFEData.championship ? gFEData.cup : pTrkOrder[cup] / 2, pTrkOrder[cup] % 2) == 0 ||
            fe->scrollSpeed != 0) {
            if (fe->scrollSpeed == 0) {
                UAudio_AddCockpitSound(76, -1);
            }
        } else if (gFEData.championship) {
            gFEData.locale = gFEData.cup;
            gFEData.track = 0;
            fe->next = FE_SCREEN_SET_NAME;
        } else {
            UAudio_AddCockpitSound(72, -1);
            fe->next = 0;
            fe->numNames = 1;
            gFEData.locale = pTrkOrder[cup] / 2;
            gFEData.track = pTrkOrder[cup] % 2;
        }
    } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
        gFECurrentLocale = gFEData.locale;
        fe->next = FE_SCREEN_CAR_SELECT;
    }
    FE_ReleaseInputs();
    if (fe->scrollSpeed > 0) {
        fe->screenVar = -3000;
        fe->scrollSpeed = FloatToInt(0.3f * gSimuTickLastFrameDuration);
    } else if (fe->scrollSpeed < 0) {
        fe->screenVar = -3000;
        fe->scrollSpeed = FloatToInt(-0.3f * gSimuTickLastFrameDuration);
    }
    n = fe->screenVar + 120;
    fe->screenVar = n < -10000 ? -10000 : (n > 10000 ? 10000 : n);
    fe->angle += FloatToInt(0.07f * gSimuTickLastFrameDuration);
    if (fe->leaving) {
        if (fe->numNames) {
            FE_PrepareRace(0);
            pFEndData->next = FE_SCREEN_START_RACE;
        } else if (fe->next == FE_SCREEN_SET_NAME) {
            gFEData.race = 0;
            gFEData.track = 0;
            gFEData.championship = 1;
            for (j = 0; j < gFEData.numPlayers; j++) {
                fe->namePrompt[j] = 1;
            }
        }
    }
}

void FE_HandleET_TrackScores(void)
{
    FE_Manager *fe;
    s32 player;
    s32 limit;
    s32 i;
    s32 color[3];

    fe = pFEndData;
    player = gFEData.numPlayers == 2 ? -1 : 0;
    if (fe->entering) {
        FE_SetupBackground(gFEData.stuntChallenge ? 23 : 3);
        fe->question = -1;
        fe->rank[0] = fe->rank[1] = fe->lapRecord = -1;
        for (i = 0; i < 2; i++) {
            if (gFEData.names[i].record >= 99) {
                strcpy(gFEData.raceRecords[gFEData.locale][gFEData.track][10].name, gFEData.names[i].name);
                gFEData.names[i].record -= 100;
                fe->lapRecord = i;
            }
            if (gFEData.names[i].record >= 0) {
                if (gFEData.stuntChallenge) {
                    strcpy(gFEData.stuntRecords[gFEData.locale][gFEData.track][gFEData.names[i].record].name, gFEData.names[i].name);
                } else {
                    strcpy(gFEData.raceRecords[gFEData.locale][gFEData.track][gFEData.names[i].record].name, gFEData.names[i].name);
                }
                fe->rank[i] = gFEData.names[i].record;
            }
        }
        fe->asking = 6;
    }
    FE_RenderBackground(0x800);
    if (fe->prevScreen == FE_SCREEN_TRACK_SELECT) {
        FE_RenderHelp(0, pButtonHelp[3], 33, 400, 36, 474, 0);
    } else {
        FE_RenderHelp(0, pButtonHelp[9], 33, 400, 36, 474, 0);
    }
    FE_SelectFont(3);
    FE_SetFontDropShadow(2.0f, 0.75f);
    FE_DrawString(230, 230, 230, fe->trackNames[gFEData.locale][gFEData.track].name, 255, 37, 1);
    FE_SelectFont(1);
    if (gFEData.stuntChallenge) {
        FE_DrawString(224, 224, 10, FE_FindTextRes(2615), 127, 104, 0);
        FE_DrawString(224, 224, 10, FE_FindTextRes(2621), 310, 104, 0);
    } else {
        FE_DrawString(224, 224, 10, FE_FindTextRes(2615), 79, 104, 0);
        FE_DrawString(224, 224, 10, FE_FindTextRes(2616), 224, 104, 0);
        FE_DrawString(224, 224, 10, FE_FindTextRes(2617), 361, 104, 0);
        FE_SelectFont(0);
        FE_DrawString(224, 224, 10, FE_FindTextRes(2618), 79, 332, 0);
    }
    limit = fe->asking + 66;
    FE_SetFontDropShadow(1.0f, 1.0f);
    for (i = 0; i < 10; i++) {
        if (i * 19 + 139 >= limit) {
            break;
        }
        if (i == fe->rank[0]) {
            FE_FindPulse(&color[0], &color[1], &color[2], 2);
            color[0] = color[0] * 3 + 200;
            color[1] = color[1] * 3 + 200;
            color[2] = 50;
        } else if (i == fe->rank[1]) {
            FE_FindPulse(&color[0], &color[1], &color[2], 2);
            color[0] = color[0] * 3 + 224;
            color[1] = color[1] * 2 + 112;
            color[2] = 5;
        } else {
            color[0] = 230;
            color[1] = 230;
            color[2] = 230;
        }
        if (gFEData.stuntChallenge) {
            FE_SelectFont(0);
            FE_DrawInt32(color[0], color[1], color[2], i + 1, 96, i * 19 + 128, 2);
            FO_vSetCurrentSpacingScaleFactor(1.15f);
            FO_vSetCurrentScaleFactor(1.1f, 1.1f * gScrnY_ModScale);
            if (gFEData.stuntRecords[gFEData.locale][gFEData.track][i].score >= 0) {
                FE_DrawString(color[0], color[1], color[2], gFEData.stuntRecords[gFEData.locale][gFEData.track][i].name, 128, i * 19 + 127, 0);
                FE_DrawInt32(color[0], color[1], color[2], gFEData.stuntRecords[gFEData.locale][gFEData.track][i].score, 353, i * 19 + 130, 1);
            } else {
                FE_SelectFont(0);
                FE_DrawString(230, 230, 230, NO_RECORD, 130, i * 19 + 129, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 344, i * 19 + 129, 0);
            }
        } else {
            FE_SelectFont(0);
            FE_DrawInt32(color[0], color[1], color[2], i + 1, 48, i * 19 + 127, 2);
            if (gFEData.raceRecords[gFEData.locale][gFEData.track][i].time) {
                FE_DrawString(color[0], color[1], color[2], gFEData.raceRecords[gFEData.locale][gFEData.track][i].name, 80, i * 19 + 127, 0);
                FE_SelectFont(0);
                FE_DrawTime(color[0], color[1], color[2], 225, i * 19 + 130, gFEData.raceRecords[gFEData.locale][gFEData.track][i].lap);
                FE_DrawTime(color[0], color[1], color[2], 362, i * 19 + 130, gFEData.raceRecords[gFEData.locale][gFEData.track][i].time);
            } else {
                FE_SelectFont(0);
                FE_DrawString(230, 230, 230, NO_RECORD, 82, i * 19 + 129, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 227, i * 19 + 129, 0);
                FE_DrawString(230, 230, 230, NO_RECORD, 364, i * 19 + 129, 0);
            }
        }
    }
    if (gFEData.stuntChallenge == 0 && limit > 366) {
        if (fe->lapRecord == 0) {
            FE_FindPulse(&color[0], &color[1], &color[2], 2);
            color[0] = color[0] * 3 + 200;
            color[1] = color[1] * 3 + 200;
            color[2] = 50;
        } else if (fe->lapRecord == 1) {
            FE_FindPulse(&color[0], &color[1], &color[2], 2);
            color[0] = color[0] * 3 + 224;
            color[1] = color[1] * 2 + 112;
            color[2] = 5;
        } else {
            color[0] = color[1] = color[2] = 245;
        }
#ifdef VERSION_RELEASE
        FE_SelectFont(0);
#else
        FE_SelectFont(4);
#endif
        if (gFEData.raceRecords[gFEData.locale][gFEData.track][10].time) {
            FE_DrawString(color[0], color[1], color[2], gFEData.raceRecords[gFEData.locale][gFEData.track][10].name, 80, 354, 0);
#ifndef VERSION_RELEASE
            FE_SelectFont(0);
#endif
            FE_DrawTime(color[0], color[1], color[2], 225, 357, gFEData.raceRecords[gFEData.locale][gFEData.track][10].lap);
            FE_DrawTime(color[0], color[1], color[2], 362, 357, gFEData.raceRecords[gFEData.locale][gFEData.track][10].time);
        } else {
#ifndef VERSION_RELEASE
            FE_SelectFont(0);
#endif
            FE_DrawString(230, 230, 230, NO_RECORD, 82, 356, 0);
            FE_DrawString(230, 230, 230, NO_RECORD, 227, 356, 0);
            FE_DrawString(230, 230, 230, NO_RECORD, 364, 356, 0);
        }
    }
    FE_SetFontDropShadow(0.0f, 0.0f);
    FE_GrabInputs();
    if (FE_CheckInput(PAD_CROSS, player, 1)) {
        if (fe->prevScreen != FE_SCREEN_TRACK_SELECT) {
            fe->next = FE_CheckEventStatus();
        }
    } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
        if (fe->prevScreen == FE_SCREEN_TRACK_SELECT) {
            fe->next = FE_SCREEN_TRACK_SELECT;
        }
    }
    FE_ReleaseInputs();
    if (fe->asking < 360) {
        fe->asking += gSimuTickLastFrameDuration;
        if (fe->asking > 360) {
            fe->asking = 360;
        }
    }
}

#define STAT(y, title, value1, place1, value2, place2) \
    { \
        if (y < limit) { \
            FE_DrawString(224, 224, 10, FE_FindTextRes(title), statNameX, y, 2); \
            if ((place1) == -1) { \
                FE_DrawInt32(230, 230, 230, (value1), player1StatX, y, 1); \
            } else if ((place1) == -2) { \
                FE_DrawTime(230, 230, 230, player1StatX - 30, y, value1); \
            } else if ((place1) == -3) { \
                sprintf(text, "%i/%i", (value1), (value2)); \
                FO_vSetCurrentSpacingScaleFactor(1.3f); \
                FE_DrawString(230, 230, 230, text, player1StatX, y, 1); \
                FO_vSetCurrentSpacingScaleFactor(1.1f); \
            } else { \
                FE_DrawTime(230, 230, 230, player1StatX - 44, y, value1); \
                sprintf(text, "(%i)", (place1)); \
                FE_DrawString(230, 230, 230, text, player1StatX + 26, y, 0); \
            } \
            if (gFEData.numPlayers > 1) { \
                if ((place2) == -1) { \
                    FE_DrawInt32(230, 230, 230, (value2), player2StatX, y, 1); \
                } else if ((place2) == -2) { \
                    FE_DrawTime(230, 230, 230, player2StatX - 30, y, (value2)); \
                } else { \
                    FE_DrawTime(230, 230, 230, player2StatX - 44, y, (value2)); \
                    sprintf(text, "(%i)", (place2)); \
                    FE_DrawString(230, 230, 230, text, player2StatX + 26, y, 0); \
                } \
            } \
        } \
    }

void FE_HandleET_PlayerStats(void)
{
    s32 limit;
    FE_Manager *fe = pFEndData;
    s32 player;

    if (gFEData.numPlayers == 2) {
        player = -1;
    } else {
        player = 0;
    }
    if (fe->entering) {
        FE_SetupBackground(16);
        FE_SetupGenImage(3, 0, 160, 48, 4, 4);
        fe->question = -1;
        fe->asking = 6;
    }
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, pButtonHelp[9], 33, 400, 36, 474, 0);
#ifdef VERSION_RELEASE
    {
        f32 tl = 0.0f;
        f32 tr = 0.0f;
        f32 br = 0.45f;

        FE_SetAlphaModifier(tl, tr, br, 0.45f);
    }
    FE_RenderImage(0, player1StatX - 52, playerStatY[0] - 100, player1StatX + 55, playerStatY[0] - 80, 0.0f);
    if (gFEData.numPlayers > 1) {
        {
            f32 x0 = player2StatX - 52;
            f32 z = 0.0f;
            f32 x1 = player2StatX + 55;

            FE_RenderImage(0, x0, playerStatY[0] - 100, x1, playerStatY[0] - 80, z);
        }
    }
    FE_SetAlphaModifier(0.45f, 0.45f, 0.0f, 0.0f);
    {
        f32 z = 0.0f;
        f32 x0 = player1StatX - 52;

        FE_RenderImage(0, x0, playerStatY[0] - 80, player1StatX + 55, playerStatY[8] + 60, z);
    }
#else
    FE_SetAlphaModifier(0.0f, 0.0f, 0.45f, 0.45f);
    FE_RenderImage(0, player1StatX - 52, playerStatY[0] - 100, player1StatX + 55, playerStatY[0] - 80, 0.0f);
    if (gFEData.numPlayers > 1) {
        FE_RenderImage(0, player2StatX - 52, playerStatY[0] - 100, player2StatX + 55, playerStatY[0] - 80, 0.0f);
    }
    FE_SetAlphaModifier(0.45f, 0.45f, 0.0f, 0.0f);
    FE_RenderImage(0, player1StatX - 52, playerStatY[0] - 80, player1StatX + 55, playerStatY[8] + 60, 0.0f);
#endif
    if (gFEData.numPlayers > 1) {
        FE_RenderImage(0, player2StatX - 52, playerStatY[0] - 80, player2StatX + 55, playerStatY[8] + 60, 0.0f);
    }
    FE_SetAlphaModifier(1.0f, 1.0f, 1.0f, 1.0f);
    {
        f32 distance = 2.0f;
        f32 opacity = 0.75f;

        FE_SetFontDropShadow(distance, opacity);
    }
    FE_SelectFont(1);
    FE_DrawString(200, 200, 50, gFEData.names[0].name, player1StatX, playerStatY[0] - 72, 1);
    if (gFEData.numPlayers > 1) {
        FE_DrawString(224, 112, 5, gFEData.names[1].name, player2StatX, playerStatY[0] - 72, 1);
    }
    FE_SelectFont(4);
    FO_vSetCurrentSpacingScaleFactor(1.18f);
    FO_vSetCurrentScaleFactor(1.0f, 1.1f);
    FE_DrawString(200, 200, 50, pDriverID[gCarSetup.cars[FE_FindPlayer(0)].carType].name, player1StatX, playerStatY[0] - 47, 1);
    if (gFEData.numPlayers > 1) {
        FE_DrawString(224, 112, 5, pDriverID[gCarSetup.cars[FE_FindPlayer(1)].carType].name, player2StatX, playerStatY[0] - 47, 1);
    }
    limit = fe->asking + 66;
    FE_SelectFont(0);
    FO_vSetCurrentScaleFactor(1.05f, 1.05f * gScrnY_ModScale);
    FE_SetFontDropShadow(2.0f, 1.0f);
    if (gFEData.stuntChallenge == 0) {
        char text[16];

        STAT(playerStatY[0], 2955, gRaceStats[0].bestLap / 12, -2, gRaceStats[1].bestLap / 12, -2);
        STAT(playerStatY[1], 2956, gRaceStats[0].time / 12, -2, gRaceStats[1].time / 12, -2);
        STAT(playerStatY[2], 2952, gRaceStats[0].score, -1, gRaceStats[1].score, -1);
        STAT(playerStatY[3], 2951, gRaceStats[0].stunts, -1, gRaceStats[1].stunts, -1);
        STAT(playerStatY[4], 2954, gRaceStats[0].powerUpsUsed, -1, gRaceStats[1].powerUpsUsed, -1);
        if (gFEData.numPlayers == 1) {
            STAT(playerStatY[5], 2960, gGlobalsBuffer->shortcutsUsed, -3, gGlobalsBuffer->numShortcuts, -3);
        }
        STAT(playerStatY[6], 2957, gRaceStats[0].lapTimes[0] / 12, gRaceStats[0].places[0], gRaceStats[1].lapTimes[0] / 12, gRaceStats[1].places[0]);
        if (gFEData.laps >= 2) {
            STAT(playerStatY[7], 2958, gRaceStats[0].lapTimes[1] / 12, gRaceStats[0].places[1], gRaceStats[1].lapTimes[1] / 12, gRaceStats[1].places[1]);
            if (gFEData.laps >= 3) {
                {
                    s32 *y = &playerStatY[8];

                    STAT(*y, 2959, gRaceStats[0].lapTimes[2] / 12, gRaceStats[0].places[2], gRaceStats[1].lapTimes[2] / 12, gRaceStats[1].places[2]);
                }
            }
        }
    } else {
        char text[16];

        STAT(playerStatY[0], 2952, gRaceStats[0].score, -1, gRaceStats[1].score, -1);
        STAT(playerStatY[1], 2951, gRaceStats[0].stunts, -1, gRaceStats[1].stunts, -1);
        STAT(playerStatY[2], 2961, gRaceStats[0].powerUpsTaken, -1, gRaceStats[1].powerUpsTaken, -1);
        {
            s32 *y = &playerStatY[3];

            STAT(*y, 2956, gRaceStats[0].time / 12, -2, gRaceStats[1].time / 12, -2);
        }
    }
    FE_SetFontDropShadow(0.0f, 0.0f);
    FE_GrabInputs();
    if (FE_CheckInput(PAD_CROSS, player, 1)) {
        fe->next = FE_CheckEventStatus();
    }
    FE_ReleaseInputs();
    if (fe->asking < 360) {
        fe->asking += gSimuTickLastFrameDuration;
        if (fe->asking > 360) {
            fe->asking = 360;
        }
    }
}

void FE_HandleET_ChampScores(void)
{
    s32 points;
    s32 y;
    FE_Manager *fe;
    FE_Standing order[8];
    CarSelection racers2[8];
    s32 limit;
    s32 r, g, b;
    s32 i;
    s32 j;
    FE_Standing order2[8];
    char *name;
    s32 time;
    s32 player;
    s32 n;

    if (gFEData.numPlayers == 2) {
        player = -1;
    } else {
        player = 0;
    }
    fe = pFEndData;
    if (fe->entering) {
        FE_SetupBackground(6);
        fe->question = 0;
        fe->screenVar = 0;
        fe->mapDistance = 0;
        fe->sel = fe->prevSel = 0;
        for (i = 0; i < gCarSetup.count; i++) {
            gFEData.standings[i].points += pChampPoints[gFEData.standings[i].place - 1];
            gFEData.standings[i].totalTime += gFEData.standings[i].time;
            order[gFEData.standings[i].place - 1] = gFEData.standings[i];
            fe->savedRacers[gFEData.standings[i].place - 1] = gCarSetup.cars[i];
        }
        for (i = 0; i < gCarSetup.count; i++) {
            gFEData.standings[i] = order[i];
            gCarSetup.cars[i] = fe->savedRacers[i];
        }
        if (gFEData.teamRace) {
            for (i = 0; i < gCarSetup.count / 2; i++) {
                n = 0;
                for (j = 0; j < gCarSetup.count; j++) {
                    if (gCarSetup.cars[j].team == i) {
                        fe->teams[i][n++] = j;
                    }
                }
            }
        }
        if (gFEData.teamRace) {
            for (i = 0; i < gCarSetup.count / 2; i++) {
                n = 3;
                for (j = 0; j < gCarSetup.count / 2; j++) {
                    if (j != i) {
                        if (gFEData.standings[fe->teams[i][0]].points + gFEData.standings[fe->teams[i][1]].points > gFEData.standings[fe->teams[j][0]].points + gFEData.standings[fe->teams[j][1]].points) {
                            n--;
                        } else if (gFEData.standings[fe->teams[i][0]].points + gFEData.standings[fe->teams[i][1]].points == gFEData.standings[fe->teams[j][0]].points + gFEData.standings[fe->teams[j][1]].points &&
                                   gFEData.standings[fe->teams[i][0]].totalTime + gFEData.standings[fe->teams[i][1]].totalTime < gFEData.standings[fe->teams[j][0]].totalTime + gFEData.standings[fe->teams[j][1]].totalTime) {
                            n--;
                        } else if (gFEData.standings[fe->teams[i][0]].points + gFEData.standings[fe->teams[i][1]].points == gFEData.standings[fe->teams[j][0]].points + gFEData.standings[fe->teams[j][1]].points &&
                                   gFEData.standings[fe->teams[i][0]].totalTime + gFEData.standings[fe->teams[i][1]].totalTime == gFEData.standings[fe->teams[j][0]].totalTime + gFEData.standings[fe->teams[j][1]].totalTime && i < j) {
                            n--;
                        }
                    }
                }
                fe->teams[i][2] = n;
            }
            for (i = 0; i < gCarSetup.count / 2; i++) {
                n = 0;
                if (gFEData.standings[fe->teams[i][1]].points > gFEData.standings[fe->teams[i][0]].points) {
                    n = 1;
                } else if (gFEData.standings[fe->teams[i][1]].points == gFEData.standings[fe->teams[i][0]].points && gFEData.standings[fe->teams[i][1]].totalTime < gFEData.standings[fe->teams[i][0]].totalTime) {
                    n = 1;
                }
                gFEData.standings[fe->teams[i][n]].place = fe->teams[i][2] * 2;
                gFEData.standings[fe->teams[i][n ? 0 : 1]].place = fe->teams[i][2] * 2 + 1;
            }
        } else {
            for (i = 0; i < gCarSetup.count; i++) {
                n = gCarSetup.count - 1;
                for (j = 0; j < gCarSetup.count; j++) {
                    if (j != i) {
                        if (gFEData.standings[i].points > gFEData.standings[j].points) {
                            n--;
                        } else if (gFEData.standings[i].points == gFEData.standings[j].points &&
                                   gFEData.standings[i].totalTime < gFEData.standings[j].totalTime) {
                            n--;
                        } else if (gFEData.standings[i].points == gFEData.standings[j].points &&
                                   gFEData.standings[i].totalTime == gFEData.standings[j].totalTime && i < j) {
                            n--;
                        }
                    }
                }
                gFEData.standings[i].place = n;
            }
        }
        fe->asking = 6;
    }
    FE_FindPulse(&r, &g, &b, 1);
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, pButtonHelp[10], 33, 400, 36, 474, 0);
    FE_SelectFont(3);
    {
        f32 distance = 3.0f;

        FE_SetFontDropShadow(distance, 0.75f);
    }
    FE_DrawString(240, 240, 240, FE_FindTextRes(gFEData.cup + 5080), 255, 43, 1);
#ifdef VERSION_RELEASE
    {
        f32 posY = 95.0f + 24.0f * fe->mapDistance;
        f32 x = 82.0f;

        FE_RenderMenuHilite(x, posY);
    }
    FE_SelectFont(1);
    {
        f32 distance = 2.0f;

        FE_SetFontDropShadow(distance, 0.95f);
    }
#else
    FE_RenderMenuHilite(82.0f, 95.0f + 24.0f * fe->mapDistance);
    FE_SelectFont(1);
    FE_SetFontDropShadow(2.0f, 0.95f);
#endif
    j = fe->mapDistance;
    FE_DrawString(j == 0 ? r * 2 + 180 : 200, j == 0 ? g * 2 + 180 : 200, j == 0 ? 15 : 200,
                  FE_FindTextRes(2619), 87, 87, 0);
    j = fe->mapDistance;
    FE_DrawString(j == 1 ? r * 2 + 180 : 200, j == 1 ? g * 2 + 180 : 200, j == 1 ? 15 : 200,
                  FE_FindTextRes(2620), 87, 111, 0);
    limit = fe->asking + 66;
    FE_SetFontDropShadow(1.0f, 1.0f);
    if (fe->mapDistance) {
        for (i = 0; i < gCarSetup.count; i++) {
            if (i * 22 + 182 >= limit) {
                break;
            }
            b = 5;
            if (gCarSetup.cars[i].team == gCarSetup.cars[FE_FindPlayer(0)].team) {
                r = 200;
                g = 200;
            } else if (gFEData.numPlayers == 2 && gCarSetup.cars[i].team == gCarSetup.cars[FE_FindPlayer(1)].team) {
                r = 224;
                g = 112;
            } else {
                r = 230;
                g = 230;
                b = 230;
            }
            FE_SelectFont(0);
            FE_DrawInt32(r, g, b, i + 1, 56, i * 22 + 170, 2);
            FE_SelectFont(4);
            n = gCarSetup.cars[i].player;
            if (n == -1) {
                j = gCarSetup.cars[i].carType;
                name = pDriverID[j].name;
                y = i * 22 + 170;
            } else {
                name = gFEData.names[n].name;
                y = i * 22 + 170;
            }
            FE_DrawString(r, g, b, name, 88, y, 0);
            FE_SelectFont(0);
            FE_DrawTime(r, g, b, 260, i * 22 + 173, gFEData.standings[i].time);
            FE_DrawInt32(r, g, b, pChampPoints[i], (pChampPoints[i] < 10 ? 3 : 0) + 390, i * 22 + 173, 0);
        }
    } else {
        for (j = 0; j < gCarSetup.count; j++) {
            for (i = 0; i < gCarSetup.count; i++) {
                if (gFEData.standings[i].place == j) {
                    break;
                }
            }
            if (gFEData.teamRace) {
                n = j / 2 * 49 + 180;
                n += j == j / 2 * 2 ? -9 : 9;
            } else {
                n = j * 22 + 173;
            }
            if (n + 9 >= limit) {
                break;
            }
            b = 5;
            if (gCarSetup.cars[i].team == gCarSetup.cars[FE_FindPlayer(0)].team) {
                r = 200;
                g = 200;
            } else if (gFEData.numPlayers == 2 && gCarSetup.cars[i].team == gCarSetup.cars[FE_FindPlayer(1)].team) {
                r = 224;
                g = 112;
            } else {
                r = 230;
                g = 230;
                b = 230;
            }
            FE_SelectFont(4);
            {
                s32 who = gCarSetup.cars[i].player;

                if (who == -1) {
                    name = pDriverID[gCarSetup.cars[i].carType].name;
                } else {
                    name = gFEData.names[who].name;
                }
            }
            FE_DrawString(r, g, b, name, 88, n - 3, 0);
            FE_SelectFont(0);
            if (gFEData.teamRace) {
                if (j != j / 2 * 2) {
                    n = j / 2 * 49 + 179;
                    time += gFEData.standings[i].totalTime;
                    points += gFEData.standings[i].points;
                    FE_DrawTime(r, g, b, 260, n, time);
                    FE_SelectFont(4);
                    FE_DrawInt32(r, g, b, points, (points < 10 ? 3 : -1) + 390, n - 3, 0);
                    FE_SelectFont(0);
                    FE_DrawInt32(r, g, b, j / 2 + 1, 56, n - 3, 2);
                } else {
                    time = gFEData.standings[i].totalTime;
                    points = gFEData.standings[i].points;
                }
            } else {
                FE_DrawTime(r, g, b, 260, n, gFEData.standings[i].totalTime);
                FE_DrawInt32(r, g, b, gFEData.standings[i].points, (gFEData.standings[i].points < 10 ? 3 : 0) + 390, n, 0);
                FE_SelectFont(0);
                FE_DrawInt32(r, g, b, j + 1, 56, n - 3, 2);
            }
        }
    }
    FE_SetFontDropShadow(0.0f, 0.0f);
    FE_GrabInputs();
    if (fe->question) {
        s32 answer = FE_RenderQuestion(0, 79, FE_FindTextRes(2600), &gFEData.answer, player);

        if (answer != -1) {
            if (answer) {
                if (FE_CheckLockingStatus()) {
                    fe->next = FE_SCREEN_FEATURES_UNLOCKED;
                } else {
                    fe->next = FE_SCREEN_MAIN;
                    if (gFEData.askToSave) {
                        fe->questionOpen = 1;
                    }
                }
            }
            fe->question = 0;
        }
    } else if (FE_CheckInput(PAD_CROSS, player, 1)) {
        fe->screenVar = FE_CheckEventStatus();
        if (fe->screenVar == FE_SCREEN_MAIN && gFEData.askToSave) {
            fe->next = FE_SCREEN_MAIN;
        } else {
            fe->next = 0;
        }
    } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
        fe->question = 1;
        gFEData.answer = 0;
        UAudio_AddCockpitSound(0x48, -1);
    } else if (FE_CheckInput(PAD_UP, player, 1) || FE_CheckInput(PAD_DOWN, player, 1)) {
        fe->mapDistance = (s16)(fe->mapDistance ? 0 : 1);
        fe->sel = !fe->prevSel;
    }
    FE_ReleaseInputs();
    if (fe->asking < 300) {
        fe->asking += gSimuTickLastFrameDuration;
        if (fe->asking > 300) {
            fe->asking = 300;
        }
    }
    if (fe->leaving) {
        if (fe->next != FE_SCREEN_MAIN && fe->next != FE_SCREEN_FEATURES_UNLOCKED && fe->next != FE_SCREEN_MEMORY_CARD) {
            for (i = 0; i < gCarSetup.count; i++) {
                order2[gFEData.standings[i].place] = gFEData.standings[i];
                racers2[gFEData.standings[i].place] = gCarSetup.cars[i];
            }
            for (i = 0; i < gCarSetup.count; i++) {
                gFEData.standings[i] = order2[i];
                gCarSetup.cars[i] = racers2[i];
            }
            fe->next = fe->screenVar;
        }
    }
}

void FE_HandleET_ChampAwards(void)
{
    s32 x;
    s32 y;
    s32 i;
    f32 opacity;
    FE_Manager *fe;
    s32 n;
    s32 player;
    s32 j;

    fe = pFEndData;
    n = fe->numAwards;
    if (fe->entering) {
        FE_SetupBackground(7);
        fe->question = gFEData.numPlayers;
        if (fe->numAwards > 0) {
            FE_PollCarLoading(1);
            n = --fe->numAwards;
            gFEData.numPlayers = fe->awards[n].twoPlayers == 0 ? 1 : 2;
            FE_LoadCarResource(0, fe->car[0] = fe->awards[n].car1, fe->carSkin[0] = fe->awards[n].skin1);
            if (fe->awards[n].twoPlayers > 0) {
                FE_LoadCarResource(1, fe->car[1] = fe->awards[n].car2, fe->carSkin[1] = fe->awards[n].skin2);
            }
            if (fe->awards[n].twoPlayers == 0) {
                for (i = 0; i < 5; i++) {
                    if (!gFEData.champs1[gFEData.cup][i].time) {
                        break;
                    }
                    if (fe->awards[n].award < gFEData.champs1[gFEData.cup][i].award) {
                        break;
                    }
                    if (fe->awards[n].time < gFEData.champs1[gFEData.cup][i].time && fe->awards[n].award == gFEData.champs1[gFEData.cup][i].award) {
                        break;
                    }
                }
                if (i < 5) {
                    for (j = 4; j > i; j--) {
                        strcpy(gFEData.champs1[gFEData.cup][j].name, gFEData.champs1[gFEData.cup][j - 1].name);
                        gFEData.champs1[gFEData.cup][j].award = gFEData.champs1[gFEData.cup][j - 1].award;
                        gFEData.champs1[gFEData.cup][j].time = gFEData.champs1[gFEData.cup][j - 1].time;
                    }
                    strcpy(gFEData.champs1[gFEData.cup][i].name, fe->awards[n].name1);
                    gFEData.champs1[gFEData.cup][i].award = fe->awards[n].award;
                    gFEData.champs1[gFEData.cup][i].time = fe->awards[n].time;
                }
            } else if (fe->awards[n].twoPlayers == 1) {
                for (i = 0; i < 5; i++) {
                    if (!gFEData.champs2[gFEData.cup][i].time) {
                        break;
                    }
                    if (fe->awards[n].award < gFEData.champs2[gFEData.cup][i].award) {
                        break;
                    }
                    if (fe->awards[n].time < gFEData.champs2[gFEData.cup][i].time && fe->awards[n].award == gFEData.champs2[gFEData.cup][i].award) {
                        break;
                    }
                }
                if (i < 5) {
                    for (j = 4; j > i; j--) {
                        gFEData.champs2[gFEData.cup][j] = gFEData.champs2[gFEData.cup][j - 1];
                    }
                    strcpy(gFEData.champs2[gFEData.cup][i].name1, fe->awards[n].name1);
                    strcpy(gFEData.champs2[gFEData.cup][i].name2, fe->awards[n].name2);
                    gFEData.champs2[gFEData.cup][i].award = fe->awards[n].award;
                    gFEData.champs2[gFEData.cup][i].time = fe->awards[n].time;
                }
            }
            fe->asking = 146;
            fe->spin = 25000;
            FE_PrepareTrack(1, gFEData.numPlayers, 0, 0.5235988f, 0.0f);
        } else {
            fe->next = FE_SCREEN_RACE_SELECT;
        }
    }
    player = fe->question == 2 ? -1 : 0;
    FE_PollCarLoading(0);
    FE_RenderBackground(0x800);
    FE_RenderHelp(player, pButtonHelp[9], 33, 400, 36, 474, 0);
    FE_SimulateTrack(1);
    FE_RenderTrack(0, 1, 1);
    FE_SelectFont(3);
#ifdef VERSION_RELEASE
    {
        f32 opacity = 0.9f;

        FE_SetFontDropShadow(2.0f, opacity);
    }
    FE_DrawString(230, 230, 230, FE_FindTextRes(gFEData.cup + 5080), 307, 55, 1);
    FE_SelectFont(1);
    FE_SetFontGlow(1.0f);
    {
        f32 distance = 3.0f;

        FE_SetFontDropShadow(distance, 0.9f);
    }
#else
    {
        f32 distance = 2.0f;
        f32 opacity = 0.9f;

        FE_SetFontDropShadow(distance, opacity);
    }
    FE_DrawString(230, 230, 230, FE_FindTextRes(gFEData.cup + 5080), 307, 55, 1);
    FE_SelectFont(1);
    FE_SetFontGlow(1.0f);
    FE_SetFontDropShadow(3.0f, 0.9f);
#endif
    FE_DrawString(230, 230, 230, pAwardType[fe->awards[n].award], 306, 86, 1);
    FE_SetFontGlow(0.0f);
    FE_SetFontDropShadow(2.0f, 0.9f);
    if (fe->awards[n].twoPlayers == 0) {
        x = 120;
        y = 210;
    } else {
        x = 110;
        y = 210;
    }
    opacity = 150.0f;
    FE_FillRect(106, 108, 220, -100, y, x - fe->asking, y + 30, -((s32)opacity + 1));
    FE_DecorateFrame(100, 100, 100, -100, y, x - fe->asking, y + 30, 1);
    FE_DrawString(230, 230, 230, FE_GetChampName(fe->awards[n].name1), x - fe->asking - 8, y + 5, 2);
    if (fe->awards[n].twoPlayers == 1) {
        y += 42;
        x += 43;
        FE_FillRect(106, 108, 220, -100, y, x - fe->asking, y + 30, -((s32)opacity + 1));
        FE_DecorateFrame(100, 100, 100, -100, y, x - fe->asking, y + 30, 1);
        FE_DrawString(230, 230, 230, FE_GetChampName(fe->awards[n].name2), x - fe->asking - 8, y + 7, 2);
    }
    FE_SelectFont(0);
    y += 42;
    x += 2;
    FE_FillRect(106, 108, 220, -100, y, x - fe->asking, y + 30, -((s32)opacity + 1));
    FE_DecorateFrame(100, 100, 100, -100, y, x - fe->asking, y + 24, 0);
    FE_DrawTime(230, 230, 230, x - 68 - fe->asking, y + 5, fe->awards[n].time);
    FE_RenderCarModel(0, 1, 0);
    FE_SetFontDropShadow(0.0f, 0.0f);
    PR_vSetCurrentViewportFromCamera(fe->camera[0]);
#ifdef VERSION_RELEASE
    FE_RenderInterfaceModel(0, 107.0f, 167.0f, 1.21f, 0.017453292f * (f32)(fe->angle % 360), 0.0f, 0.0f,
                            3 - fe->awards[n].award);
#else
    {
        f32 pitch = 0.0f;

        FE_RenderInterfaceModel(0, 107.0f, 167.0f, 1.21f, 0.017453292f * (f32)(fe->angle % 360), pitch, 0.0f,
                                3 - fe->awards[n].award);
    }
#endif
    FE_GrabInputs();
    if (FE_CheckInput(PAD_CROSS, player, 1)) {
        if (fe->numAwards > 0) {
            fe->next = FE_SCREEN_CHAMP_AWARDS;
        } else {
            fe->next = FE_CheckEventStatus();
        }
    }
    FE_ReleaseInputs();
    if (gFETransitionActive == 0 && fe->spin > 0) {
        fe->spin -= gSimuTickLastFrameDuration * 400;
        if (fe->spin < 0) {
            fe->spin = 0;
        }
    }
    if (fe->asking > 0) {
        fe->asking -= gSimuTickLastFrameDuration;
        if (fe->asking < 0) {
            fe->asking = 0;
        }
    }
    if (fe->leaving) {
        if (fe->next != FE_SCREEN_CHAMP_AWARDS) {
            DL_vClearAllDisplayLists();
            FE_PrepareTrack(gFEData.numPlayers, 1, 1, 0.0f, 0.0f);
        }
        gFEData.numPlayers = fe->question;
    }
    fe->angle += 2;
}

void FE_HandleET_FeaturesUnlocked(void)
{
    FE_Manager *fe;
    s32 player;
    s32 i;
    s32 cup;
    s32 skin;
    s32 two;
    char text[48];

    fe = pFEndData;
    player = gFEData.numPlayers == 2 ? -1 : 0;
    if (fe->entering) {
        FE_SetupBackground(19);
        fe->angle = 0;
        fe->screenVar = 0;
        fe->numSteps = 0;
        if (fe->prevScreen == FE_SCREEN_FEATURES_UNLOCKED) {
            return;
        }
        fe->unlockText = Circular_MemAllocFunc(128, 1, 0);
setup:
        FE_PollCarLoading(1);
        {
            f32 yaw = 0.5235988f;
            f32 pitch = 0.0f;

            FE_PrepareTrack(1, 1, 0, yaw, pitch);
        }
        fe->numNames = 0;
        fe->unlockType = 0;
        if (fe->newCup >= 0) {
            if (fe->unlockType == 0) {
                fe->unlockType = 1;
                strcpy(fe->unlockText, FE_FindTextRes(2710));
                gFEData.cup = WRAP(fe->newCup, 13);
                fe->newCup = -(fe->newCup + 1);
                FE_GetPassword(-1);
            }
            fe->numNames++;
        }
        if (fe->newTrack.group >= 0 && fe->newTrack.track) {
            if (fe->unlockType == 0) {
                fe->unlockType = 2;
                fe->unlocked = fe->newTrack;
                strcpy(fe->unlockText, FE_FindTextRes(2720));
                fe->newTrack.group = fe->newTrack.track = -1;
                if (fe->unlocked.group == pCupLayout[13][0].group && fe->unlocked.track == pCupLayout[13][0].track) {
                    FE_GetPassword(-1);
                }
            }
            fe->numNames++;
        }
        if (fe->newSkin >= 0) {
            if (fe->unlockType == 0) {
                fe->unlockType = 3;
                strcpy(fe->unlockText, FE_FindTextRes(2740));
                fe->unlocked.group = fe->newSkin;
                fe->newSkin = -1;
#ifdef VERSION_RELEASE
                if (gFEData.playerSkin[0] < (u8)fe->unlocked.group) {
                    gFEData.playerSkin[0] = fe->unlocked.group;
                }
                if (gFEData.numPlayers == 2 && gFEData.playerSkin[1] < (u8)fe->unlocked.group) {
                    gFEData.playerSkin[1] = fe->unlocked.group;
                }
#else
                fe->carSkin[0]++;
#endif
                FE_LoadCarResource(0, fe->car[0], fe->carSkin[0] = fe->unlocked.group);
            }
            fe->numNames++;
        }
        if (fe->numNewCars > 0) {
            if (fe->unlockType == 0) {
                skin = (gFEData.locks.b[1] == 1 ? 1 : 0) + (gFEData.locks.b[2] == 1 ? 1 : 0);
                fe->unlockType = 4;
                fe->numNewCars--;
                fe->unlocked.group = fe->newCars[0];
                for (i = 0; i < fe->numNewCars; i++) {
                    fe->newCars[i] = fe->newCars[i + 1];
                }
                strcpy(fe->unlockText, FE_FindTextRes(2750));
                FE_LoadCarResource(0, fe->car[0] = fe->unlocked.group, fe->carSkin[0] = skin);
                if (fe->unlocked.group >= 22) {
                    FE_GetPassword(fe->unlocked.group);
                } else {
                    fe->currentPassword[0] = 0;
                }
            }
            fe->numNames += (u8)(fe->numNewCars + 1);
        }
        if (fe->numNames) {
            if (fe->screenVar) {
                fe->next = FE_SCREEN_FEATURES_UNLOCKED;
            }
            return;
        }
        Circular_MemFreeFunc(fe->unlockText);
        fe->unlockText = NULL;
        if (fe->movie > 0) {
            for (i = 0; i < gFEData.numPlayers; i++) {
                gFEData.playerSkin[i] = 0;
            }
        }
        return;
    }
    FE_PollCarLoading(0);
    FE_RenderBackground(0x800);
    FE_RenderHelp(0, pButtonHelp[9], 33, 400, 36, 474, 0);
    FE_FillRect(10, 10, 10, 45, 104, 434, 135, -201);
    FE_DecorateFrame(148, 148, 160, 44, 104, 434, 135, 1);
    FE_SelectFont(0);
    FE_DrawString(224, 224, 10, fe->unlockText, 239, 112, 1);
    FE_SelectFont(3);
    {
        f32 distance = 2.0f;
        f32 opacity = 1.0f;

        FE_SetFontDropShadow(distance, opacity);
    }
    FE_DrawString(230, 230, 230, FE_FindTextRes(2700), 239, 55, 1);
    FE_SetFontDropShadow(0.0f, 0.0f);
    if (fe->leaving == 0) {
        FE_SimulateTrack(1);
        FE_RenderTrack(0, 1, 1);
        switch (fe->unlockType) {
        case 1:
            cup = -1 - fe->newCup;
            FE_SelectFont(1);
            FE_SetFontDropShadow(2.0f, 0.5f);
            FE_SetFontGlow(1.0f);
            FE_DrawString(230, 230, 230, FE_FindTextRes(cup + 5080), 253, 184, 1);
            FE_SetFontGlow(0.0f);
#ifdef VERSION_RELEASE
            {
                f32 opacity = 0.0f;
                f32 distance = 0.0f;

                FE_SetFontDropShadow(distance, opacity);
            }
#else
            FE_SetFontDropShadow(0.0f, 0.0f);
#endif
            if (fe->numSteps == 0) {
                FE_SetupCupImage(gFEData.cup, 0);
                fe->numSteps = 1;
            }
#ifdef VERSION_RELEASE
            {
                f32 z = 0.0f;
                f32 y0 = 232.0f;
                f32 x1 = 312.0f;
                f32 x0 = 197.0f;

                FE_RenderImage(0, x0, y0, x1, 304.0f, z);
            }
#else
            {
                f32 y0 = 232.0f;
                f32 y1 = 304.0f;
                f32 z = 0.0f;

                FE_RenderImage(0, 197.0f, y0, 312.0f, y1, z);
            }
#endif
            FE_DecorateFrame(0, 0, 0, 197, 232, 312, 304, 1);
            strcpy(text, FE_FindTextRes(2103));
            strcat(text, fe->currentPassword);
            FE_DecorateString(2, text, 259, 353);
            break;
        case 2:
            FE_SelectFont(1);
            {
                f32 distance = 2.0f;

                FE_SetFontDropShadow(distance, 0.5f);
            }
            FE_SetFontGlow(1.0f);
            FE_DrawString(230, 230, 230, FE_FindTextRes(fe->unlocked.track + fe->unlocked.group * 10 + 5000), 253, 164, 1);
            FE_SetFontGlow(0.0f);
            fe->mapDistance = 1500;
#ifdef VERSION_RELEASE
            i = fe->unlocked.group;
            FE_RenderSplineMap(i, fe->unlocked.track - 1, 0.0f, 0.32f);
#else
            i = fe->unlocked.track - 1;
            {
                f32 x = 0.0f;
                f32 scale = 0.32f;

                FE_RenderSplineMap(fe->unlocked.group, i, x, scale);
            }
#endif
            if (fe->unlocked.group == pCupLayout[13][0].group && fe->unlocked.track == pCupLayout[13][0].track) {
                strcpy(text, FE_FindTextRes(2103));
                strcat(text, fe->currentPassword);
                FE_DecorateString(2, text, 259, 353);
            }
            break;
        case 3: {
            char *names[3] = { NULL, NULL, NULL };

            names[0] = FE_FindTextRes(2751);
            names[1] = FE_FindTextRes(2752);
            names[2] = FE_FindTextRes(2753);
            two = gFEData.locks.b[2] == 1 ? 1 : 0;
            skin = gFEData.locks.b[1] == 1 ? 1 : 0;
            FE_SelectFont(1);
            {
                f32 distance = 2.0f;

                FE_SetFontDropShadow(distance, 0.5f);
            }
            FE_SetFontGlow(1.0f);
            FE_DrawString(230, 230, 230, names[skin + two], 253, 170, 1);
            FE_SetFontGlow(0.0f);
            break;
        }
        case 4:
            FE_SelectFont(1);
#ifdef VERSION_RELEASE
            {
                f32 distance = 2.0f;
                f32 opacity = 0.5f;

                FE_SetFontDropShadow(distance, opacity);
            }
#else
            FE_SetFontDropShadow(2.0f, 0.5f);
#endif
            FE_SetFontGlow(1.0f);
            FE_DrawString(230, 230, 230, pDriverID[fe->unlocked.group].name, 253, 156, 1);
            FE_SetFontGlow(0.0f);
            if (fe->currentPassword[0]) {
                strcpy(text, FE_FindTextRes(2105));
                strcat(text, fe->currentPassword);
                FE_DecorateString(2, text, 253, 192);
            }
            break;
        }
        FE_RenderCarModel(0, 1, 0);
        FE_SetFontDropShadow(0.0f, 0.0f);
        PR_vSetCurrentViewportFromCamera(fe->camera[0]);
    }
    FE_GrabInputs();
    if (FE_CheckInput(PAD_CROSS, player, 1)) {
        if (fe->numNames > 1) {
            fe->next = 0;
        } else {
            fe->next = FE_CheckEventStatus();
        }
    }
    FE_ReleaseInputs();
    if (fe->leaving) {
        DL_vClearAllDisplayLists();
        FE_PrepareTrack(1, 1, 1, 0.5235988f, 0.0f);
        if (fe->numNames) {
            fe->screenVar = 1;
            goto setup;
        }
    }
    fe->angle++;
}

void FE_HandleET_AboutEA(void)
{
    s32 i;
    s32 r, g, b;
    s32 n;
    FE_Manager *fe;
#ifdef VERSION_RELEASE
    s32 arg;
#endif
    char path[64];

    fe = pFEndData;
    n = 3 - (gFEData.grandChampion ? 0 : 1);

    if (fe->entering) {
        FE_SetupBackground(17);
        FE_PollCarLoading(1);
        /*
         * BUG (release only): The jumps below skip "arg = 0", so the video callback reads an uninitialized value as
         * its button state. This occurs when the ending movie starts after the player opens the last cup. If the
         * value has bit 0 or bit 1 set, a held Start or Cross button can stop the movie immediately.
         */
        if (fe->movie == -1) {
            fe->sel = 2;
            goto choose;
        }
        if (fe->movie == -2) {
            sprintf(path, "%s%sINTRO.FLM", "\\DATA\\", "OPENING\\");
            goto play;
        }
        FE_FindMenuSelection(fe->aboutMenu, n);
    }
    FE_GrabInputs();
    if (FE_Handle_BasicMenuControls(fe->aboutMenu, n) == -1) {
#ifdef VERSION_RELEASE
        arg = 0;
#endif
choose:
        if (fe->sel == 1) {
            sprintf(path, "%s%sCREDITS.FLM", "\\DATA\\", "ABOUTEA\\");
        } else if (fe->sel == 2) {
            sprintf(path, "%s%sPAYOFF.FLM", "\\DATA\\", "ABOUTEA\\");
        } else {
            sprintf(path, "%s%sINTRO.FLM", "\\DATA\\", "OPENING\\");
        }
play:
        UAudio_SwitchAudio(0);
        VI_vInitModule();
#ifdef VERSION_RELEASE
        VI_vFadeToBlackAndStreamFullScreenVideoSequence(path, PV_boVideoSequenceCallback, &arg, 2);
#else
        VI_vFadeToBlackAndStreamFullScreenVideoSequence(path, PV_boVideoSequenceCallback, NULL, 1);
#endif
        VI_vCloseModule();
        if (fe->movie < -1) {
            fe->screen = FE_SCREEN_MAIN;
        }
        fe->movie = 0;
        fe->background = -1;
        FE_SetupBackground(17);
        gFETransitionLevel = 0;
        gFETransitionActive = 1;
    } else {
        FE_RenderBackground(0x800);
        if (fe->movie == 0) {
            FE_RenderHelp(0, fe->aboutMenu[fe->sel].help, 33, 400, 36, 474, 0);
        } else {
            FE_RenderHelp(0, pButtonHelp[27], 33, 400, 36, 474, 0);
        }
        for (i = 0; i < n; i++) {
            FE_FindPulse(&r, &g, &b, i == fe->sel);
            FE_RenderMenuItem(r, g, b, fe->aboutMenu, i, n);
        }
    }
    FE_ReleaseInputs();
}

void FE_HandleET_TrackLoading(void)
{
    FE_RenderBackground(0x800);
}

STATIC void FE_RenderMenuItem(s32 r, s32 g, s32 b, FE_MenuItem *menu, s32 i, s32 n)
{
    FE_Manager *fe = pFEndData;
#ifdef VERSION_RELEASE
    s32 x;
    f32 opacity;
    s32 y;
    s32 t;
#else
    s32 x;
    s32 y;
    f32 dist;
    s32 t;
    f32 opacity;
#endif
    u8 active;

    if (r == -1 && g == -1 && b == -1) {
        active = 0;
    } else {
        active = 1;
    }
    x = menu[i].x - fe->slideX;
    y = menu[i].y + 3;
    if (r != 21 || g != 21 || b != 0) {
        menu[i].selected = 1;
    } else {
        menu[i].selected = 0;
    }
    FE_SelectFont(1);
    if ((r != 21 || g != 21 || b != 0) && active) {
        FE_RenderMenuHilite(x - 3, y + 10);
        FE_DrawString(0, 0, 0, menu[i].text, x + 3, y + 2, 0);
        FE_DrawString((r / 3 + 21) * 8, (g / 3 + 21) * 8, 24, menu[i].text, x + 1, y, 0);
        if (menu[i].type == 1 && menu[i].fade < 10000) {
            if (menu[i].fade == 0) {
                UAudio_AddCockpitSound(0x51, -1);
            }
            menu[i].fade += gSimuTickLastFrameDuration * 65;
            if (menu[i].fade > 10000) {
                menu[i].fade = 10000;
            }
        }
    } else {
        t = 1.5f * fe->idleTime;
#ifdef VERSION_RELEASE
        t = t % 42000 - 0x8000 - 0x1C40;
#else
        t = t % 42000 - 40000;
#endif
#ifdef VERSION_RELEASE
        if (active) {
            opacity = 0.95f;
        } else {
            opacity = 0.45f;
        }
        FE_SetFontDropShadow(2.0f, opacity);
#else
        {
            f32 distance = 2.0f;

            FE_SetFontDropShadow(distance, active ? 0.95f : 0.45f);
        }
#endif
        if (active && t >= i * 200 - 200 && t < i * 200 + 400) {
            t = t - i * 200 - 300;
            FE_SetFontGlow(1.0f + 1.5f * (__abs(t) / 300.0f));
        } else {
            FE_SetFontGlow(active ? 1.0f : 0.8f);
        }
        FE_DrawString(active ? 230 : 95, active ? 230 : 95, active ? 230 : 95, menu[i].text, x, y, 0);
        FE_SetFontGlow(0.0f);
        FE_SetFontDropShadow(0.0f, 0.0f);
        if (menu[i].type == 1 && menu[i].fade > 0) {
            menu[i].fade -= gSimuTickLastFrameDuration * 65;
            if (menu[i].fade < 0) {
                menu[i].fade = 0;
            }
        }
    }
}

STATIC void FE_RenderMenuTag(s32 r, s32 g, s32 b, FE_MenuItem *item, char *tag, s32 n)
{
    char c;
    s32 x;
    char text[32];
    s32 y;
    s32 width;
    u32 i;
    u16 red;
    FE_Manager *fe;
    u16 blue;

    fe = pFEndData;
    x = item->x + 9;
    y = item->y - 1;
    width = item->tagWidth * item->fade / 10000;
    x += item->tagX;
    y++;
    if (r != 21 || g != 21 || b != 0) {
        red = 224;
        blue = 10;
    } else {
        blue = red = 230;
    }
    if (width) {
        FE_FillRect(53, 54, 110, x + 162 - fe->slideX, y, x + 161 + width - fe->slideX, y + 26, -181);
        FE_DrawLine(200, 200, 100, x + 162 - fe->slideX, y, x + 158 + width - fe->slideX, y, 1, -201);
        FE_DrawLine(200, 200, 100, x + 162 - fe->slideX, y + 26, x + 158 + width - fe->slideX, y + 26, 1, -201);
        FE_DrawLine(53, 54, 110, x + 161 + width - fe->slideX, y + 3, x + 161 + width - fe->slideX, y + 25, 1, -181);
        FE_DrawLine(53, 54, 110, x + 162 + width - fe->slideX, y + 4, x + 162 + width - fe->slideX, y + 24, 1, -181);
        FE_DrawLine(53, 54, 110, x + 163 + width - fe->slideX, y + 6, x + 163 + width - fe->slideX, y + 22, 1, -181);
        FE_DrawLine(200, 200, 100, x + 163 + width - fe->slideX, y + 6, x + 163 + width - fe->slideX, y + 22, 1, -201);
        FE_DrawLine(200, 200, 100, x + 160 + width - fe->slideX, y + 3, x + 160 + width - fe->slideX, y + 4, 1, -201);
        FE_DrawLine(200, 200, 100, x + 160 + width - fe->slideX, y + 24, x + 160 + width - fe->slideX, y + 25, 1, -201);
        FE_DrawLine(200, 200, 100, x + 161 + width - fe->slideX, y + 3, x + 161 + width - fe->slideX, y + 5, 1, -201);
        FE_DrawLine(200, 200, 100, x + 161 + width - fe->slideX, y + 23, x + 161 + width - fe->slideX, y + 25, 1, -201);
        FE_DrawLine(200, 200, 100, x + 162 + width - fe->slideX, y + 4, x + 162 + width - fe->slideX, y + 7, 1, -201);
        FE_DrawLine(200, 200, 100, x + 162 + width - fe->slideX, y + 21, x + 162 + width - fe->slideX, y + 24, 1, -201);
        FE_DrawLine(200, 200, 100, x + 158 + width - fe->slideX, y + 1, x + 161 + width - fe->slideX, y + 1, 1, -201);
        FE_DrawLine(200, 200, 100, x + 158 + width - fe->slideX, y + 25, x + 161 + width - fe->slideX, y + 25, 1, -201);
    }
    {
        Vec4 position = { 0.0f, 0.0f, 1.0f, 0.0f };

        position.x = 0.001953125f * (14.5f + (x + 141 - fe->slideX)) * gScrnX_ModScale;
        position.y = 1.0f / 448.5f * (y + 13) * gScrnY_ModScale;
        {
            Vec4 inner = { 1.0f, 0.75f, 0.0f, 0.0f };
            Vec4 outer = { 1.0f, 1.0f, 1.0f, 0.0f };

            outer.w = 0.12f + 0.001f * (gGameTick % 50);
            ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 20.0f / 512.0f * gScrnX_ModScale, 12.0f / 512.0f * gScrnX_ModScale,
                              12, 0.017453292f * (gGameTick / 8), 0);
            position.x -= 0.01f;
            ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 12.0f / 512.0f * gScrnX_ModScale, 10.0f / 512.0f * gScrnX_ModScale,
                              12, 0.017453292f * (gGameTick / 8), 0);
            if (item->type == 1) {
                f32 size = 13.0f * (gGameTick / 20 % 50 > 25 ? 50 - gGameTick / 20 % 50 : gGameTick / 20 % 50) / 25.0f;
                f32 grow;

                position.x -= 0.02f;
                outer.w *= 0.6f * (item->fade / 10000.0f);
                ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 12.0f / 512.0f * gScrnX_ModScale, 0.1f / 512.0f * gScrnX_ModScale,
                                  12, 0.017453292f * gGameTick, 0);
                position.x += 0.029f;
                outer.w = 0.07f * (item->fade / 10000.0f);
                grow = 10.0f * (item->fade / 10000.0f);
                ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 0.001953125f * (size + grow) * gScrnX_ModScale, 0.001953125f * (size - 2.0f + grow) * gScrnX_ModScale,
                                  3, 0.0f, 0);
                grow = 10.0f * (item->fade / 10000.0f);
                ColGlow_AddPacked(&position, ColGlow_PackColor(&outer), ColGlow_PackColor(&inner), 0.001953125f * (size - 2.0f + grow) * gScrnX_ModScale, 0.001953125f * (size - 4.0f + grow) * gScrnX_ModScale,
                                  3, 0.0f, 0);
            }
            ColGlow_RenderAllGlowInCurrentList(0);
            gCurrentGlowDefsThisFrame->count = 0;
        }
    }
    FE_RenderImage(10, x + 139 - fe->slideX, y - 4, x + 171 - fe->slideX, y + 28, 0.0f);
    FE_SelectFont(1);
#ifdef VERSION_RELEASE
    if (strcasecmp(tag, "memory card (PS2)") == 0 || strcasecmp(tag, "carte m\351moire (PS2)") == 0 ||
        strcasecmp(tag, "blick nach hinten") == 0) {
#else
    if (!strcmp(tag, "Memory card (PS2)")) {
#endif
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        FO_vSetCurrentScaleFactor(0.94f, 0.95f);
        x -= 4;
        y++;
    }
    text[0] = 0;
    for (i = 0; i < strlen(tag); i++) {
        text[strlen(text) + 1] = 0;
        c = tag[i];
        text[strlen(text)] = c;
        if (x + 110 + FE_GetStringWidth(text) >= x + 106 - fe->slideX + width) {
            text[strlen(text) - 1] = 0;
            break;
        }
    }
    FE_DrawString(5, 5, 5, text, x + 185 - fe->slideX, y + 5, 0);
    {
        s32 left = x + 183 - fe->slideX;

        FE_DrawString(red, red, blue, text, left, y + 3, 0);
    }
    FE_SelectFont(1);
}

STATIC void FE_RenderMenuInfo(s32 w, s32 h, const char *text)
{
    FE_Manager *fe = pFEndData;
    f32 opacity = fe->infoTime / 1024.0f;

    if (!w || !h || !text) {
        return;
    }
    FE_SetImageOpacity(opacity);
    FE_SelectFont(0);
    FE_FillRect(189, 162, 144, 429 - w, 83, 431, h + 83, -(FloatToInt(190.0f * opacity) + 1));
    FE_DecorateFrame(160, 160, 170, 430 - w, 83, 430, h + 83, 1);
    FE_SetFontDropShadow(1.0f, 1.0f);
    FE_DrawStringBox(224, 224, 10, text, 433 - w, 85, 424, h + 85, 1);
    FE_SetFontDropShadow(0.0f, 0.0f);
    FE_SetImageOpacity(1.0f);
}

void FE_RenderMenuHilite(f32 x, f32 y)
{
    Vec4 position = { 0.0f, 0.0f, 1.0f, 0.0f };
    f32 swing;
    f32 phase;
    s32 time;

    position.x = 0.001953125f * (0.5f + x) * gScrnX_ModScale;
    position.y = 1.0f / 448.5f * (0.5f + y) * gScrnY_ModScale;
    {
        Vec4 inner = { 1.0f, 0.75f, 0.0f, 0.0f };
        Vec4 outer = { 0.35f, 0.35f, 0.4f, 0.0f };

        outer.w = 0.11f + 0.001f * (gGameTick % 40);
        time = gSimuTick / 10;
        phase = time / 1000.0f;
        if (time % 4000 >= 2000) {
            swing = (1000 - time % 2000) / 1000.0f;
        } else {
            swing = (time % 2000 - 1000) / 1000.0f;
        }
        outer.w = 0.11f;
        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 20.0f / 512.0f * gScrnX_ModScale, 0.0f,
                          12, 0.017453292f * gGameTick, 0);
        outer.w = 0.05f;
        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 0.001953125f * (28.0f + 0.1f * (gGameTick % 40)) * gScrnX_ModScale, 0.0f,
                          7, 0.0f, 0);
        outer.w = 0.03f;
        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 0.001953125f * (28.0f + 0.1f * (gGameTick % 40)) * gScrnX_ModScale, 0.0f,
                          7, 0.017453292f * (gGameTick / 10), 0);
        outer.w = 0.06f + 0.06f * (1.0f - fabsf(swing));
        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 28.0f / 512.0f * gScrnX_ModScale, 26.0f / 512.0f * gScrnX_ModScale,
                          3, 0.5f, 0);
        outer.w = 0.06f + 0.06f * (1.0f - fabsf(swing));
        ColGlow_AddPacked(&position, ColGlow_PackColor(&outer), ColGlow_PackColor(&inner), 26.0f / 512.0f * gScrnX_ModScale, 24.0f / 512.0f * gScrnX_ModScale,
                          3, 0.5f, 0);
        outer.w = 0.03f;
        position.x -= 0.035f * swing * cosf(1.5707964f * phase);
        position.y -= 0.035f * swing * sinf(1.5707964f * phase);
        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 17.0f / 512.0f * gScrnX_ModScale, 15.0f / 512.0f * gScrnX_ModScale,
                          3, 0.1f, 0);
        ColGlow_AddPacked(&position, ColGlow_PackColor(&outer), ColGlow_PackColor(&inner), 15.0f / 512.0f * gScrnX_ModScale, 13.0f / 512.0f * gScrnX_ModScale,
                          3, 0.1f, 0);
        position.x += 0.06f * swing * cosf(1.5707964f * phase);
        position.y += 0.06f * swing * sinf(1.5707964f * phase);
        ColGlow_AddPacked(&position, ColGlow_PackColor(&outer), ColGlow_PackColor(&outer), 10.0f / 512.0f * gScrnX_ModScale, 0.0f,
                          3, 0.1f, 0);
        position.x += 0.05f * swing * cosf(1.5707964f * phase);
        position.y += 0.05f * swing * sinf(1.5707964f * phase);
        ColGlow_AddPacked(&position, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), 12.0f / 512.0f * gScrnX_ModScale, 10.0f / 512.0f * gScrnX_ModScale,
                          3, 0.1f, 0);
        ColGlow_AddPacked(&position, ColGlow_PackColor(&outer), ColGlow_PackColor(&inner), 10.0f / 512.0f * gScrnX_ModScale, 8.0f / 512.0f * gScrnX_ModScale,
                          3, 0.1f, 0);
        ColGlow_RenderAllGlowInCurrentList(0);
        gCurrentGlowDefsThisFrame->count = 0;
    }
}

STATIC void FE_RenderStatBox(s32 x, s32 y, s32 w, s32 h, const char *title, const char *name1,
                             const char *name2, s32 value, f32 opacity)
{
    s32 alpha;
    u8 stunt = 0;

    if (opacity <= 0.0f) {
        return;
    }
    FE_SetFontOpacity(opacity);
    FE_SetImageOpacity(0.85f * opacity);
    alpha = -((s32)(125.0f * opacity) + 1);
    FE_FillRect(106, 108, 220, x, y, x + w + 2, y + h, alpha);
    FE_FillRect(30, 30, 30, x, y, x + w + 2, y + 22, -((s32)(250.0f * opacity) + 1));
    FE_DrawLine(200, 180, 60, x, y + 22, x + w + 2, y + 22, 1, alpha);
    FE_DecorateFrame(0, 0, 0, x, y, x + w, y + h, 0);
    {
        f32 distance = 1.0f;

        FE_SetFontDropShadow(distance, 1.0f);
    }
    FE_SelectFont(0);

    FE_DrawString(230, 230, 230, title, x + w / 2, y + 3, 1);
    if (name2 && !strcmp(name2, "StuntChallenge")) {
        stunt = 1;
    }
    FE_SetFontDropShadow(2.0f, 1.0f);
    if (!name2 || stunt) {
        FE_SelectFont(1);
        FE_DrawString(200, 200, 200, FE_GetChampName(name1), x + w / 2 - 2, y + 27, 1);
        FE_SelectFont(0);
        if (stunt) {
            FE_DrawInt32(224, 224, 10, value, x + w / 2 - 2, y + 54, 1);
        } else if (value > 0) {
            FE_DrawTime(224, 224, 10, x + w / 2 - 32, y + 54, value);
        } else {
            FE_DrawString(224, 224, 10, pAwardType[-value], x + w / 2 - 2, y + 54, 1);
        }
    } else {
        FE_SelectFont(1);
        FE_DrawString(200, 200, 200, FE_GetChampName(name1), x + w / 2 - 2, y + 26, 1);
        FE_DrawString(200, 200, 200, FE_GetChampName(name2), x + w / 2 - 2, y + 45, 1);
        FE_SelectFont(0);
        if (value > 0) {
            FE_DrawTime(224, 224, 10, x + w / 2 - 32, y + 70, value);
        } else {
            FE_DrawString(224, 224, 10, pAwardType[-value], x + w / 2 - 2, y + 70, 1);
        }
    }
    FE_SetFontOpacity(1.0f);
    FE_SetFontDropShadow(0.0f, 0.0f);
    FE_SetImageOpacity(1.0f);
}

STATIC s8 FE_Handle_BasicMenuControls(FE_MenuItem *menu, s32 n)
{
    s32 result;
    FE_Manager *fe;
    s32 player;

    if (gFEData.numPlayers == 2) {
        player = -1;
    } else {
        player = 0;
    }
    fe = pFEndData;
    result = 0;
    if (FE_CheckInput(PAD_UP, player, 1)) {
        if (fe->sel == 0) {
            fe->sel = n - 1;
        } else {
            fe->sel--;
        }
        result = 1;
        pFEndData->infoTime = -0x1000;
        pFEndData->unk_0CE = 1;
    } else if (FE_CheckInput(PAD_DOWN, player, 1)) {
        if (fe->sel == n - 1) {
            fe->sel = 0;
        } else {
            fe->sel++;
        }
        result = 1;
        pFEndData->infoTime = -0x1000;
        pFEndData->unk_0CE = 1;
    } else if (FE_CheckInput(PAD_CROSS, player, 1)) {
        if (menu[fe->sel].next >= 0) {
            result = 1;
            fe->next = menu[fe->sel].next;
        } else {
            result = -1;
        }
    } else if (FE_CheckInput(PAD_TRIANGLE, player, 1)) {
        if (menu[fe->sel].prev >= 0) {
            result = 1;
            fe->next = menu[fe->sel].prev;
        }
    }
    return result;
}

STATIC void FE_FindMenuSelection(FE_MenuItem *menu, s32 n)
{
    s32 i;
    FE_Manager *fe = pFEndData;

    for (i = 0; i < n; i++) {
        if (menu[i].selected) {
            fe->sel = fe->prevSel = i;
        }
        if (menu[i].type != 2) {
            menu[i].fade = 0;
        } else {
            menu[i].fade = 10000;
        }
    }
}

GLOBAL(u8 pMenuData_MainOptions[0xE0]);
GLOBAL(u8 pMenuData_RaceSelect1[0xA0]);
GLOBAL(u8 pMenuData_RaceSelect2[0xA0]);
GLOBAL(u8 pMenuData_RaceOptions1[0x60]);
GLOBAL(u8 pMenuData_RaceOptions2[0x80]);
GLOBAL(u8 pMenuData_GameOptions[0xC0]);
GLOBAL(u8 pMenuData_AudioOptions[0xC0]);
GLOBAL(u8 pMenuData_MemoryCard[0x60]);
GLOBAL(u8 pMenuData_AboutEA[0x60]);
GLOBAL(char letterGrid[5][9]);
GLOBAL(s32 pTrkOrder_Normal[15]);
GLOBAL(s32 pTrkOrder_Stunt[3]);
GLOBAL(s32 playerStatY[9]);
GLOBAL(s32 statNameX);
GLOBAL(s32 player1StatX);
GLOBAL(s32 player2StatX);
GLOBAL(s32 *pTrkOrder);
GLOBAL(char *pAwardType[3]);
GLOBAL(char *pSoundMode[3]);
GLOBAL(char *pVoiceFrequency[4]);
GLOBAL(char *pMirror[2]);
GLOBAL(char *pClear[2]);
GLOBAL(char *pLoadSave[2]);
GLOBAL(char *pSetName[2]);
GLOBAL(char *pRaceType2_Champ[2]);
GLOBAL(char *pRaceType2_Single[2]);
GLOBAL(u8 pRaceType1_Champ[0x4]);
GLOBAL(u8 pRaceType1_Single[0x4]);
GLOBAL(char *pPowerUps[2]);
GLOBAL(char *pLevelOfDifficulty[6]);
GLOBAL(char *pButtonHelp[31]);
