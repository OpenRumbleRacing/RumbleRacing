/*
 * This file draws the text and the menus on top of the race picture. It shows the messages
 * for each player, the time to the nearest car, the countdown at the start and the
 * controller warnings. It also draws the pause menu, the audio menu and the results menu
 * after a race. The file reads the buttons of the players and changes the menu selection,
 * the volumes and the game status.
 */

#include "types.h"

#include "llprims.h"
#include "lldisst.h"
#include "lldisp.h"
#include "ufont.h"
#include "uactcar.h"
#ifdef VERSION_RELEASE
#include "uvehicle.h"
#endif
#include "fe_utils.h"

#define HUD_X(x) (kNumInv512 * (x))
#define HUD_Y(y) (kNumInv448 * (y))

#define PI 3.1415927f

#define PAD_ACCEPT      0x40
#define PAD_UP          0x1000
#define PAD_RIGHT       0x2000
#define PAD_DOWN        0x4000
#define PAD_LEFT        0x8000
#define PRESSED(button) ((buttons & (button)) && !(lastButtons & (button)))
#define HELD(button)    ((buttons & (button)) && (lastButtons & (button)))

#define GAME_STATUS_13 13

typedef struct {
    Vec4 v[2];
} HudCorners;

typedef struct {
    s8 player;
    u8 driver;
    u8 unk_02[6];
} CarSelection;

typedef struct {
    u8 count;
    CarSelection cars[8];
} CarSetup;

typedef struct {
    s32 unk_00[7];
    s32 powerUps[2];
    s32 lookBack;
    s32 unk_28[3];
} UserKeys;
ASSERT_SIZE(UserKeys, 0x34);

typedef struct {
    s32 unk_00[19];
    s32 score;
    s32 powerUpsTaken[3];
} RaceStats;
ASSERT_SIZE(RaceStats, 0x5C);

typedef struct {
    char *name;
    u8 unk_04[0x18];
} DriverID;
ASSERT_SIZE(DriverID, 0x1C);

typedef struct {
    s32 difficulty;
    u8 unk_04[0x20];
    s32 powerUps;
    s32 raceType;
    s32 replaying;
    u8 unk_30[4];
    s32 voiceFrequency;
} Variables;

typedef struct {
    CarActor *actor;
    void *vehicle;
    u8 unk_08[0xC];
} CameraTarget;
ASSERT_SIZE(CameraTarget, 0x14);

typedef struct {
    s32 team;
    s32 places[2];
    s32 points;
#ifdef VERSION_RELEASE
    s32 time;
#endif
} TeamScore;

#ifdef VERSION_RELEASE
enum {
    HUD_TEXT_OUT_OF_TIME,
    HUD_TEXT_RACE_COMPLETED,
    HUD_TEXT_WRONG_WAY,
    HUD_TEXT_REPLAY_TITLE,
    HUD_TEXT_POINTS_UNIT,
    HUD_TEXT_NO_CONTROLLER,
    HUD_TEXT_CONTROLLER_PORT,
    HUD_TEXT_CHANGE,
    HUD_TEXT_ACCEPT,
    HUD_TEXT_EXIT,
    HUD_TEXT_TIMER_BONUS,
    HUD_TEXT_LAP_BONUS,
    HUD_TEXT_SECONDS,
    HUD_TEXT_REPLAY_STOPPED,
    HUD_TEXT_PRESS_FOR_RESULTS,
    HUD_TEXT_TOO_LONG,
    HUD_TEXT_DISQUALIFIED,
    HUD_TEXT_PRESS_TO_EXIT,
    HUD_TEXT_GO,
    HUD_TEXT_FAR,
    HUD_TEXT_RESULTS_FOR,
    HUD_TEXT_STUNT_CHALLENGE,
    HUD_TEXT_DIFFICULTY,
    HUD_TEXT_FORGIVING,
    HUD_TEXT_INTENSE,
    HUD_TEXT_NO_MERCY,
    HUD_TEXT_POWER_UPS,
    HUD_TEXT_ACTIVE,
    HUD_TEXT_POWER_UPS_OFF,
    HUD_TEXT_POINTS,
    HUD_TEXT_TOTAL,
    HUD_TEXT_TIME,
    HUD_TEXT_BEST_LAP,
    HUD_TEXT_RACING,
    HUD_TEXT_TEAM,
    HUD_TEXT_RESULTS_RESTART,
    HUD_TEXT_SHOW_REPLAY,
    HUD_TEXT_RESULTS_CONTINUE,
    HUD_TEXT_EXIT_RACE,
    HUD_TEXT_YES,
    HUD_TEXT_NO,
    HUD_TEXT_OFF,
    HUD_TEXT_RACE_PAUSED,
    HUD_TEXT_REPLAY_PAUSED,
    HUD_TEXT_CONTINUE,
    HUD_TEXT_AUDIO_OPTIONS,
    HUD_TEXT_GAUGES,
    HUD_TEXT_RESTART_RACE,
    HUD_TEXT_RESTART_REPLAY,
    HUD_TEXT_QUIT,
    HUD_TEXT_EFFECTS_VOLUME,
    HUD_TEXT_ENGINE_VOLUME,
    HUD_TEXT_MUSIC_VOLUME,
    HUD_TEXT_VOICE_VOLUME,
    HUD_TEXT_VOICE_FREQUENCY,
    HUD_TEXT_SOUND_MODE,
    HUD_TEXT_EXIT_AUDIO,
    HUD_TEXT_WAITING,
    HUD_TEXT_REPLAY,
    HUD_TEXT_SERIES,
    HUD_TEXT_RACE,
    HUD_TEXT_MINIMUM,
    HUD_TEXT_STANDARD,
    HUD_TEXT_FULL,
    HUD_TEXT_LOW,
    HUD_TEXT_MEDIUM,
    HUD_TEXT_HIGH,
    HUD_TEXT_MONO,
    HUD_TEXT_STEREO,
    HUD_TEXT_DOLBY,
    HUD_TEXT_COLON,
};
#endif

extern DriverID pDriverID[36];
extern CarSetup gCarSetup;
extern Variables *gGlobalsBuffer;
extern CameraTarget gCameraTarget[];
extern RaceStats gRaceStats[2];
extern UserKeys gUserKeysArray[2];
extern Vec4 gTeamColors[8];
extern CarActor *gCarList[8];
extern CarActor *gLocalPlayers[2];
extern s32 gNumCarsInRace;
extern s32 gNumPlayers;
extern s32 gGameTick;
extern s32 gGameTimeout;
extern s32 gSimuTick;
extern s32 gSimuTickLastFrameDuration;
extern s32 gTimeBeforeEnd;
extern s32 gRaceResultsSimTimeout;
extern u8 gSplitScreen;
extern u8 gGameStatus;
extern u8 gOutOfReplayBuffer;
extern u8 gWaitingForController;
extern u8 gDoRestart;
extern u8 gDoReplay;
extern s8 gGamePauser;
extern u8 gCurReplayMenuSelStatus;
extern u8 gCurReplayMenuSelection;
extern u8 gWaitingToExitPauseMenu;
extern s8 gCurPauseMenuTravelSoundID;
extern s8 gCurPauseMenuSelStatus;
extern s8 gCurPauseMenuSelection;
extern s8 gCurPauseMenu_ActiveMenuID;

int sprintf(char *dst, const char *fmt, ...);
char *strcpy(char *dst, const char *src);
char *strcat(char *dst, const char *src);
u32 strlen(const char *s);
void FO_vSetCurrentFont(s32 font);
void FO_vAddStringToDisplayList(f32 x, f32 y, const char *string);
void PR_vSetCurrentViewport(s32 x, s32 y, s32 w, s32 h);
s32 Misc_Rand2(void);
s32 Stream_GetRandomStreamIndex(s32 group, s32 interval);
s32 Stream_GetFirstStreamIndexForCategory(s32 category);
void Stream_RequestPlayBack(s32 stream, CarActor *car, s32 arg);
s32 TrkInfo_FindNbPointsOnCurve(void);
void TrkInfo_CurvePos(s32 point, Vec4 *position);
f32 float_Atan(f32 x);
f32 ActCar_GetRelativeYaw(f32 yaw, f32 from);
void ActCar_GetDistanceInfo(CarActor *car, CarActor *lead, f32 *distance, f32 *time);
void ActCar_FinishRace(void);
#ifdef VERSION_RELEASE
void UAudio_AddCockpitSound(s16 sound, s8 player);
void UAudio_StopCockpitSound(void);
void UAudio_MuteSfxAndEngines(void);
void Stream_RestartMusic(void);
#else
void UAudio_AddCockpitSound(s32 sound, s32 player);
#endif
void UAudio_DelTravelSound(s32 id);
s32 UAudio_GetSfxVolume(void);
s32 UAudio_GetEngineVolume(void);
s32 UAudio_GetMusicVolume(void);
s32 UAudio_GetAnnouncerVolume(void);
void UAudio_SetSfxVolume(s32 volume);
void UAudio_SetEngineVolume(s32 volume);
void UAudio_SetMusicVolume(s32 volume);
void UAudio_SetAnnouncerVolume(s32 volume);
s32 UAudio_GetMode(void);
void UAudio_SetMode(s32 mode);

const f32 kNumInv512 = 1.0f / 511.0f;
const f32 kNumInv448 = 1.0f / 447.0f;
#ifdef VERSION_RELEASE
static char *kHudText[] = {
    "OUT OF TIME",
    "RACE COMPLETED",
    "WRONG WAY",
    "REPLAY",
    "points",
    "No controller in",
    "controller port",
    "Change:",
    "Accept:",
    "Exit:",
    "Timer Bonus!",
    "Lap Bonus!",
    "seconds",
    "Replay stopped due to race duration!",
    "Press any button for results menu...",
    "This race has taken too long...",
    "You will soon be disqualified!",
    "press a button to exit",
    "GO!!!",
    "(Far)",
    "Race Results for",
    "Stunt Challenge",
    "Difficulty: ",
    "Forgiving",
    "Intense",
    "No Mercy",
    "     Power-Ups: ",
    "Active",
    "Off",
    "Points",
    "Total",
    "Time",
    "Best Lap",
    "Racing...",
    "Team",
    "Restart Race",
    "Show Replay",
    "Continue",
    "Exit Race",
    "YES",
    "NO",
    "Off",
    "Race Paused",
    "Replay Paused",
    "Continue",
    "Audio Options...",
    "Gauges: ",
    "Restart Race",
    "Restart Replay",
    "Quit ",
    "Effects Volume:",
    "Engine Volume:",
    "Music Volume:",
    "Voice Volume:",
    "Voice Frequency: ",
    "Sound Mode: ",
    "Exit Audio Menu...",
    "Waiting for controller...",
    "Replay",
    "Series",
    "Race",
    "Minimum",
    "Standard",
    "Full",
    "Low",
    "Medium",
    "High",
    "Mono",
    "Stereo",
    "Dolby",
    ":",
};
static char *kHudText_Stunts[5][4] = {
    { "Weak!", "Impressive...Not!", "Denied!", "Choke!" },
    { "Good Stunt!", "Nice Move!", "Radical!", "Tight Move!" },
    { "Unbelievable!", "Slick Move!", "Fresh!", "Super Charged!" },
    { "Amazing!", "Smokin'", "Bring It!", "Superb!" },
    { "Stunt King!", "Sweet!", "Wicked!", "Aye Carumba!" },
};
static Vec4 kMenuColor_BlinkText = { 0.0f, 0.0f, 0.0f, 0.5f };
#endif
static Vec4 kMenuColor_HighlightText = { 0.8f, 0.8f, 0.0f, 0.5f };
static Vec4 kMenuColor_Text = { 1.0f, 1.0f, 1.0f, 0.5f };
static Vec4 kMenuColor_PlayerText = { 0.1f, 0.9f, 0.1f, 0.5f };
static Vec4 kMenuColor_LightGreen = { 0.4f, 1.0f, 0.4f, 0.5f };
static Vec4 kMenuColor_Blue = { 0.4f, 0.4f, 1.0f, 0.5f };
#ifndef VERSION_RELEASE
static Vec4 kMenuColor_Purple = { 1.0f, 0.2f, 1.0f, 0.5f };
#endif
static Vec4 kMenuColor_Red = { 0.9f, 0.1f, 0.1f, 0.5f };
#ifdef VERSION_RELEASE
static Vec4 kMenuColor_MediumRed = { 1.0f, 0.2f, 0.2f, 0.5f };
#else
static Vec4 kMenuColor_MediumRed = { 1.0f, 0.1f, 0.1f, 0.5f };
#endif
static Vec4 kMenuColor_LightRed = { 1.0f, 0.3f, 0.3f, 0.5f };
static Vec4 kMenuColor_Title = { 1.0f, 1.0f, 0.2f, 0.5f };
static Vec4 kMenuColor_Title2 = { 0.3f, 0.3f, 1.0f, 0.5f };
static Vec4 kMenuColor_Cyan = { 0.3f, 1.0f, 1.0f, 0.5f };
static Vec4 kMenuColor_Border = { 0.0f, 0.0f, 0.1f, 0.325f };
static Vec4 kMenuColor_InnerWindow = { 0.0f, 0.0f, 0.0f, 0.325f };
static Vec4 kMenuColor_SliderColor = { 0.4f, 0.4f, 0.4f, 0.3f };
static Vec4 kMenuColor_ThumbColor = { 1.0f, 1.0f, 1.0f, 0.3f };
static Vec4 kMenuColor_DarkWindow = { 0.0f, 0.0f, 0.0f, 0.4f };
#ifdef VERSION_RELEASE
static Vec4 *kMenuColor_Stunts[5] = {
    &kMenuColor_Red,
    &kMenuColor_Blue,
    &kMenuColor_Title,
    &kMenuColor_LightGreen,
    &kMenuColor_Cyan,
};
static Vec4 kMenuColor_DemoColor = { 1.0f, 1.0f, 1.0f, 0.375f };
#else
static Vec4 kMenuColor_DemoColor = { 1.0f, 1.0f, 1.0f, 0.25f };
#endif

s32 gForceFinishingPosition;

static inline void Hud_SetCorners(HudCorners *corners, f32 x0, f32 y0, f32 x1, f32 y1)
{
    if (corners != NULL) {
        corners->v[0].x = x0;
        corners->v[0].y = y0;
        corners->v[0].z = 1.0f;
        corners->v[0].w = 1.0f;
        corners->v[1].x = x1;
        corners->v[1].y = y1;
        corners->v[1].z = 1.0f;
        corners->v[1].w = 1.0f;
    }
}

static inline void Hud_SetTex1(s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | (s64)l << 19 | 0x6C;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void FO_PackColor(u8 *dst, const Vec4 *color)
{
    dst[0] = (u32)(255.0f * color->x);
    dst[1] = (u32)(255.0f * color->y);
    dst[2] = (u32)(255.0f * color->z);
    dst[3] = (u32)(255.0f * color->w);
}

static inline FO_Packet *FO_GetCurrent(void)
{
    return &FO_sgspCurrentFontMgr->current;
}

static inline void FO_SetColor(const Vec4 *color)
{
    FO_GetCurrent()->colorIndex = FO_COLOR_CUSTOM;
    FO_PackColor((u8 *)&FO_GetCurrent()->color, color);
}

static inline void FO_SetShadowColor(const Vec4 *color)
{
    FO_GetCurrent()->shadowColorIndex = FO_COLOR_CUSTOM;
    FO_PackColor((u8 *)&FO_GetCurrent()->shadowColor, color);
}

static inline void FO_SetShadowOffset(f32 x, f32 y)
{
    FO_Packet *current = &FO_sgspCurrentFontMgr->current;

    current->shadowX = x;
    current->shadowY = y;
}

#ifdef VERSION_RELEASE
#define Hud_MarkAnswer(text, start, end) \
    { \
        text[strlen(text) - (start)] = 1; \
        text[strlen(text) - (start) + 1] = gGameTick & 0x100 ? 13 : 2; \
        text[strlen(text) - (end)] = 2; \
    }
#else
static inline void Hud_MarkAnswer(char *text, u8 start, u8 end)
{
    text[strlen(text) - start] = 1;
    text[strlen(text) - start + 1] = gGameTick & 0x100 ? 13 : 2;
    text[strlen(text) - end] = 2;
}
#endif

static inline f32 Hud_Clamp(f32 x, f32 low, f32 high)
{
    return x < low ? low : (x > high ? high : x);
}

STATIC void Hud_DrawLine(const Vec4 *color, f32 x0, f32 y0, f32 x1, f32 y1)
{
    HudCorners corners;

    PR_SetColor(color);
    Hud_SetCorners(&corners, x0 * (1.0 / 511.0), y0 * (1.0 / 447.0), x1 * (1.0 / 511.0), y1 * (1.0 / 447.0));
    PR_vAddPrimsToDisplayList(1, corners.v, NULL, NULL, 2);
}

STATIC void Hud_DrawRect(const Vec4 *color, f32 x, f32 y, f32 w, f32 h)
{
    HudCorners corners;

    DS_SetPrimMode(0x40);
    DS_SetAlpha(0x44);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_SetColor(color);
    Hud_SetCorners(&corners, x, y, x + w, y + h);
    PR_vAddPrimsToDisplayList(6, corners.v, NULL, NULL, 2);
}

STATIC void Hud_DrawPicture(f32 alpha, f32 x, f32 y, s32 u, s32 v, f32 w, f32 h, f32 texW, f32 texH)
{
    HudCorners corners;
    Vec4 uvs[2];
    Vec4 colors[2];
    TextureID id;
    TX_TextureGroup *group;
    TX_Texture *texture;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    DS_SetAlpha(0x44);
    DS_SetPrimMode(0x50);
    Hud_SetTex1(0, -4.0f);
    group = TG_spGetTextureGroup(0);
    id.pos.x = (u + 0x500) >> 4;
    id.pos.y = (v + 0x300) >> 4;
    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, id.id)];
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    if (!w) {
        Hud_SetCorners(&corners, HUD_X(x), HUD_Y(y), HUD_X(x + texW), HUD_Y(y + texH));
    } else {
        Hud_SetCorners(&corners, HUD_X(x), HUD_Y(y), HUD_X(x + w), HUD_Y(y + h));
    }
    uvs[0].x = uvs[0].y = 0.0f;
    uvs[0].z = 0.0f;
    uvs[0].w = 1.0f;
    if (!w) {
        uvs[1].x = uvs[1].y = 1.0f;
    } else {
        uvs[1].x = texW;
        uvs[1].y = texH;
    }
    uvs[1].z = 0.0f;
    uvs[1].w = 1.0f;
    colors[0].x = colors[1].x = 0.5f;
    colors[0].y = colors[1].y = 0.5f;
    colors[0].z = colors[1].z = 0.5f;
    colors[0].w = colors[1].w = 0.5f * alpha;
    PR_vAddPrimsToDisplayList(6, corners.v, colors, uvs, 2);
}

STATIC void Hud_DrawBorder(f32 x, f32 y, f32 w, f32 h)
{
    {
        f32 alpha = 1.0f;
        f32 top = y - 5.0f;
        f32 left = x - 5.0f;

        Hud_DrawPicture(alpha, left, top, 0x00, 0xC0, 12.0f, 12.0f, 0.75f, 0.6875f);
    }
    Hud_DrawPicture(1.0f, x + w - 40.0f, y - 16.0f, 0x40, 0xA0, 45.0f, 32.0f, 0.6875f, 1.0f);
    {
        f32 left = x - 5.0f;
        f32 alpha = 1.0f;
        f32 width = 44.0f;

        Hud_DrawPicture(alpha, left, y + h - 14.0f, 0x40, 0x80, width, 32.0f, 0.671875f, 1.0f);
    }
    {
        f32 alpha = 1.0f;
        f32 width = 12.0f;
        f32 texW = 0.6875f;

        Hud_DrawPicture(alpha, x + w - 7.0f, y + h - 6.0f, 0x20, 0xD0, width, 12.0f, texW, 0.6875f);
    }
    {
        f32 alpha = 1.0f;
        f32 width = 5.0f;
        f32 texW = 0.3125f;
        f32 height = h - 20.0f;

        Hud_DrawPicture(alpha, x - 5.0f, 6.0f + y, 0x00, 0xD0, width, height, texW, 0.25f);
    }
    {
        f32 top = y - 5.0f;
        f32 width = w - 46.0f;
        f32 alpha = 1.0f;
        f32 height = 6.0f;

        Hud_DrawPicture(alpha, 6.0f + x, top, 0x10, 0xC0, width, height, 0.25f, 0.375f);
    }
    {
        f32 width = 9.0f;
        f32 texW = 0.5625f;

        Hud_DrawPicture(1.0f, x + w - 4.0f, 16.0f + y, 0x20, 0xC0, width, h - 22.0f, texW, 0.25f);
    }
    {
        f32 texW = 0.25f;
        f32 texH = 0.5f;
        f32 top = y + h - 2.0f;
        f32 width = w - 46.0f;

        Hud_DrawPicture(1.0f, 39.0f + x, top, 0x10, 0xD0, width, 8.0f, texW, texH);
    }
}

static inline f32 Hud_TextWidth(char *text)
{
    return 512.0f * FO_fGetStringSize(text);
}

#ifdef VERSION_RELEASE
STATIC void Hud_DrawHelp(s32 canExit, f32 y)
{
    f32 w;
    f32 x;
    f32 changeX;
    f32 acceptX;
    f32 exitX;

    w = canExit ? 128.0f : 109.0f;
    x = 256.0f - 0.5f * w;
    if (canExit) {
        changeX = 12.0f + x;
        acceptX = 2.0f + x;
        exitX = 74.0f + x;
    } else {
        changeX = 2.0f + x;
        acceptX = 19.0f + x;
    }
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(x), HUD_Y(y), HUD_X(w), 39.0f * kNumInv448);
    FO_vSetCurrentTextMode(0);
    FO_SetColor(&kMenuColor_Text);
    {
        f32 scale = 1.0f;

        FO_vSetCurrentScaleFactor(scale, scale);
    }
    {
        f32 px = HUD_X(changeX);

        FO_vAddStringToDisplayList(px, HUD_Y(2.0f + y), kHudText[HUD_TEXT_CHANGE]);
    }
    FO_vAddStringToDisplayList(HUD_X(acceptX), HUD_Y(20.0f + y), kHudText[HUD_TEXT_ACCEPT]);
    if (canExit) {
        FO_vAddStringToDisplayList(HUD_X(exitX), HUD_Y(20.0f + y), kHudText[HUD_TEXT_EXIT]);
        x = FO_fGetStringSize(kHudText[HUD_TEXT_EXIT]);
        x = exitX + 512.0f * x;
        {
            f32 px = 3.0f + x;

            Hud_DrawPicture(1.0f, px, 21.0f + y, 0x00, 0x80, 0.0f, 0.0f, 16.0f, 16.0f);
        }
    }
    x = Hud_TextWidth(kHudText[HUD_TEXT_ACCEPT]);
    {
        f32 a = 1.0f;
        f32 h = 16.0f;

        Hud_DrawPicture(a, 3.0f + (acceptX + x), 21.0f + y, 0x10, 0x80, 0.0f, 0.0f, 16.0f, h);
    }
    x = FO_fGetStringSize(kHudText[HUD_TEXT_CHANGE]);
    x = changeX + 512.0f * x;
    {
        f32 a = 1.0f;
        f32 px = 3.0f + x;
        f32 w = 22.0f;

        Hud_DrawPicture(a, px, 2.0f + y, 0x20, 0x90, 0.0f, 0.0f, w, 16.0f);
    }
    {
        f32 a = 1.0f;
        f32 w = 32.0f;
        f32 zw = 0.0f;
        f32 h = 12.0f;

        Hud_DrawPicture(a, 18.0f + x, 6.0f + y, 0x20, 0x80, zw, 0.0f, w, h);
    }
}
#else
STATIC void Hud_DrawHelp(s32 canExit, f32 y)
{
    f32 w;
    f32 x;
    f32 changeX;
    f32 acceptX;
    f32 exitX;

    w = canExit ? 128.0f : 108.0f;
    x = 256.0f - 0.5f * w;
    if (canExit) {
        changeX = 12.0f + x;
        acceptX = 2.0f + x;
        exitX = 74.0f + x;
    } else {
        changeX = 2.0f + x;
        acceptX = 19.0f + x;
    }
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(x), HUD_Y(y), HUD_X(w), 39.0f * kNumInv448);
    FO_vSetCurrentTextMode(0);
    FO_SetColor(&kMenuColor_Text);
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    {
        f32 textY = HUD_Y(2.0f + y);

        FO_vAddStringToDisplayList(HUD_X(changeX), textY, "Change:");
    }
    FO_vAddStringToDisplayList(HUD_X(acceptX), HUD_Y(20.0f + y), "Accept:");
    if (canExit) {
        FO_vAddStringToDisplayList(HUD_X(exitX), HUD_Y(20.0f + y), "Exit:");
        {
            f32 width = 0.0f;
            f32 height = 0.0f;
            f32 texW = 16.0f;
            f32 top = 21.0f + y;

            Hud_DrawPicture(1.0f, 36.0f + exitX, top, 0x00, 0x80, width, height, texW, 16.0f);
        }
    }
    {
        f32 width = 0.0f;
        f32 top = 21.0f + y;

        Hud_DrawPicture(1.0f, 55.0f + acceptX, top, 0x10, 0x80, width, 0.0f, 16.0f, 16.0f);
    }
    Hud_DrawPicture(1.0f, 60.0f + changeX, 2.0f + y, 0x20, 0x90, 0.0f, 0.0f, 22.0f, 16.0f);
    Hud_DrawPicture(1.0f, 74.0f + changeX, 6.0f + y, 0x20, 0x80, 0.0f, 0.0f, 32.0f, 12.0f);
}
#endif

#ifndef VERSION_RELEASE
#pragma optimization_level 3
#endif

#ifdef VERSION_RELEASE
void Hud_DrawControllerStatus(void)
{
    char text[32];
    s32 i;
    CarDriver *driver;
    f32 w;
    f32 textW;
    f32 x;
    f32 y;

    if (gWaitingForController) {
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        if (gGameTick & 0x200) {
            FO_SetColor(&kMenuColor_HighlightText);
        } else {
            FO_SetColor(&kMenuColor_MediumRed);
        }
        FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
        FO_SetShadowOffset(0.005f, 0.006f);
        FO_vSetCurrentFont(2);
        FO_vSetCurrentScaleFactor(0.9f, 0.9f);
        FO_vSetCurrentTextMode(0x10002);
        for (i = 0; i < gNumPlayers; i++) {
            driver = gLocalPlayers[i]->driver;
            if (gWaitingForController & 1 << driver->number) {
                sprintf(text, "%s %ld", kHudText[HUD_TEXT_CONTROLLER_PORT], driver->number + 1);
                w = FO_fGetStringSize(kHudText[HUD_TEXT_NO_CONTROLLER]);
                textW = FO_fGetStringSize(text);
                w = textW <= w ? w : textW;
                w += 0.018f + 0.01f;
                x = driver->number == 0 ? 0.04f : 1.0f - w - 0.04f;
                y = 0.828f;
                Hud_DrawRect(&kMenuColor_ThumbColor, x, y, w, 0.132f);
                {
                    f32 v3 = w - 0.01f;

                    Hud_DrawRect(&kMenuColor_DarkWindow, 0.005f + x, 0.833f, v3, 0.122f);
                }
                y += 0.009f;
                x += 0.5f * w;
                FO_vAddStringToDisplayList(x, y, kHudText[HUD_TEXT_NO_CONTROLLER]);
                y += 0.05f;
                FO_vAddStringToDisplayList(x, y, text);
            }
        }
        FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    }
}
#else
void Hud_DrawControllerStatus(void)
{
    char text[32];
    s32 i;
    CarDriver *driver;

    if (gWaitingForController) {
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        if (gGameTick & 0x200) {
            FO_SetColor(&kMenuColor_HighlightText);
        } else {
            FO_SetColor(&kMenuColor_MediumRed);
        }
        FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
        FO_SetShadowOffset(0.005f, 0.006f);
        FO_vSetCurrentFont(2);
        FO_vSetCurrentScaleFactor(0.9f, 0.9f);
        FO_vSetCurrentTextMode(0x10000);
        for (i = 0; i < gNumPlayers; i++) {
            f32 x;
            f32 y;

            driver = gLocalPlayers[i]->driver;
            if (gWaitingForController & 1 << driver->number) {
                if (driver->number == 0) {
                    x = 0.042f;
                } else {
                    x = 0.614f;
                }
                y = 0.844f;
                Hud_DrawRect(&kMenuColor_DarkWindow, x, y, 0.35f, 0.118f);
                FO_vAddStringToDisplayList(0.007f + x, 0.844f, "No controller in");
                y += 0.05f;
                sprintf(text, "controller port %ld", driver->number + 1);
                FO_vAddStringToDisplayList(x, y, text);
            }
        }
        FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    }
}
#endif

#ifdef __MWERKS__
static inline void Vec_Sub3(void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(b)
        lqc2 vf10, 0(a)
        lqc2 vf11, 0(d)
        vsub.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}

static inline void Vec_Normalize3(void *d, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        vmul.xyz vf10, vf9, vf9
        vmove.w vf11, vf9
        vaddy.x vf10, vf10, vf10y
        vaddz.x vf10, vf10, vf10z
        vrsqrt Q, vf0w, vf10x
        vwaitq
        vmulq.xyz vf11, vf9, Q
        sqc2 vf11, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_Sub3(void *d, const void *a, const void *b)
{
    f32 *p = d;
    s32 i;

    for (i = 0; i < 3; i++) {
        p[i] = ((const f32 *)b)[i] - ((const f32 *)a)[i];
    }
}

static inline void Vec_Normalize3(void *d, const void *a)
{
    const f32 *p = a;

    Vec_Scale3(d, a, 1.0f / sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]));
}
#endif

static inline f32 Atan2(const Vec4 *v)
{
    f32 ratio;
    f32 z = v->z;

    if (z == 0.0f) {
        if (v->x < 0.0f) {
            return -PI / 2.0f;
        }
        return PI / 2.0f;
    }
    ratio = v->x / z;
    if (z < 0.0f) {
        if (v->x < 0.0f) {
            return float_Atan(ratio) - PI;
        }
        return PI + float_Atan(ratio);
    }
    return float_Atan(ratio);
}

#pragma inline_intrinsics on
#ifdef VERSION_RELEASE
STATIC void Hud_DrawPlayerSpecificStuff(s32 viewport, s32 config, f32 y)
{
    char text[32];
    char scoreText[32];
    Vec4 color;
    Vec4 from;
    Vec4 to;
    CarDriver *driver;
    CarActor *car;
    f32 scale;
    f32 alpha;
    f32 fade;
    f32 yaw;
    s32 level;
    s32 point;
    s32 numPoints;
    s32 next;
    s32 stream;

    FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
    FO_vSetCurrentAddMode(1);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    car = gLocalPlayers[viewport];
    driver = car->driver;
    FO_SetShadowOffset(0.004f, 0.004f);

    if (gGamePauser < 0 && driver->stuntTime >= 0) {
        s32 keys = gUserKeysArray[driver->number].lookBack;

        if (!(driver->buttons & keys)) {
            level = driver->stuntLevel + 1;
            if (level > 4) {
                level = 4;
            }
            CopyQuad(&color, kMenuColor_Stunts[level]);
            strcpy(text, kHudText_Stunts[level][driver->stuntPhrase]);
            if (gGlobalsBuffer->raceType == 1 && driver->stuntScore > 0) {
                sprintf(scoreText, "%ld %s!", driver->stuntScore, kHudText[HUD_TEXT_POINTS_UNIT]);
            } else {
                scoreText[0] = 0;
            }
            if (driver->stuntTime > 1458) {
                f32 k = 0.4f;

                alpha = 0.5f - (1.0f / 342.0f) * (k * (driver->stuntTime - 1458));
            } else if (driver->stuntTime > 1200) {
                alpha = 0.5f;
            } else {
                alpha = (1.0f / 1200.0f) * (0.5f * driver->stuntTime);
            }
            scale = 1.0f;
            if (driver->stuntTime > 1629) {
                f32 k = 1.0f / 171.0f;

                scale += k * (driver->stuntTime - 1629);
            }
            color.w = alpha;
            FO_SetColor(&color);
            color.x = 0.0f;
            color.y = 0.0f;
            color.z = 0.0f;
            color.w = alpha;
            FO_SetShadowColor(&color);
            FO_vSetCurrentScaleFactor(scale, scale);
            FO_vSetCurrentFont(2);
            FO_vSetCurrentTextMode(0x10002);
            {
                f32 x = 0.5f;
                f32 lineY = 0.1f + y;

                FO_vAddStringToDisplayList(x, lineY, text);
            }
            if (scoreText[0]) {
                FO_vAddStringToDisplayList(0.5f, 0.16f + y, scoreText);
            }
            FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
            {
                f32 height = 1.0f;
                f32 width = 1.0f;

                FO_vSetCurrentScaleFactor(width, height);
            }
        }
    }

    if (gGamePauser < 0 && driver->bonusTime >= 0) {
        switch (driver->bonusShown) {
        case 0:
            CopyQuad(&color, &kMenuColor_Blue);
            strcpy(text, kHudText[HUD_TEXT_TIMER_BONUS]);
            break;
        default:
            CopyQuad(&color, &kMenuColor_LightGreen);
            strcpy(text, kHudText[HUD_TEXT_LAP_BONUS]);
            break;
        }
        sprintf(scoreText, "%ld %s", driver->bonusSeconds, kHudText[HUD_TEXT_SECONDS]);
        if (driver->bonusTime > 1200) {
            fade = 0.5f;
        } else {
            fade = (1.0f / 1200.0f) * (0.5f * driver->bonusTime);
        }
        color.w = fade;
        FO_SetColor(&color);
        color.x = 0.0f;
        color.y = 0.0f;
        color.z = 0.0f;
        color.w = fade;
        FO_SetShadowColor(&color);
        {
            f32 width = 1.0f;

            FO_vSetCurrentScaleFactor(width, 1.0f);
        }
        FO_vSetCurrentFont(2);
        FO_vSetCurrentTextMode(0x10002);
        {
            f32 lineY = 0.24f + y;
            f32 x = 0.5f;

            FO_vAddStringToDisplayList(x, lineY, text);
        }
        {
            f32 x = 0.5f;

            FO_vAddStringToDisplayList(x, 0.3f + y, scoreText);
        }
        FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
        FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    }

    FO_vSetCurrentFont(0);
    if (gGamePauser < 0 && gGlobalsBuffer->replaying && viewport == 0 && gGameTick & 0x800 && gGameStatus != GAME_STATUS_13) {
        FO_SetColor(&kMenuColor_HighlightText);
        FO_vSetCurrentTextMode(2);
        FO_vAddStringToDisplayList(0.5f, 0.023f + y, kHudText[HUD_TEXT_REPLAY_TITLE]);
    }

    if (gGamePauser < 0 && gOutOfReplayBuffer == 1 && gGameStatus != GAME_STATUS_13 && gTimeBeforeEnd <= 0) {
        FO_SetColor(&kMenuColor_Title);
        FO_vSetCurrentTextMode(0x10002);
        FO_vAddStringToDisplayList(0.5f, 0.16f + y, kHudText[HUD_TEXT_REPLAY_STOPPED]);
        FO_vAddStringToDisplayList(0.5f, 0.24f + y, kHudText[HUD_TEXT_PRESS_FOR_RESULTS]);
    } else if (gGamePauser < 0 && !gGlobalsBuffer->replaying && gGameTimeout > 1440000 && !car->finishTime) {
        FO_SetColor(&kMenuColor_Title);
        FO_vSetCurrentTextMode(0x10002);
        {
            f32 x = 0.5f;

            FO_vAddStringToDisplayList(x, 0.16f + y, kHudText[HUD_TEXT_TOO_LONG]);
        }
        FO_vAddStringToDisplayList(0.5f, 0.24f + y, kHudText[HUD_TEXT_DISQUALIFIED]);
    } else if (gGamePauser < 0 && !gGlobalsBuffer->replaying && !car->finishTime && gGlobalsBuffer->raceType != 1) {
        if (car->car->suspension.wheelsOnGround) {
            numPoints = TrkInfo_FindNbPointsOnCurve();
            point = CAR_SEGMENT(car);
            TrkInfo_CurvePos(point, &from);
            next = point + 1;
            if (next >= numPoints) {
                next = 0;
            }
            TrkInfo_CurvePos(next, &to);
            Vec_Sub3(&from, &from, &to);
            Vec_Normalize3(&from, &from);
            yaw = ActCar_GetRelativeYaw(-Atan2(&from), car->heading);
            if (AbsFloat(yaw) > 3.0f * PI / 4.0f) {
                driver->wrongWayTime += gSimuTickLastFrameDuration;
                if (driver->wrongWayTime >= 1200 && !(driver->wrongWayTime & 0x200) && (driver->wrongWayTime < 12000 || driver->wrongWayTime & 0x400)) {
                    FO_SetColor(&kMenuColor_HighlightText);
                    FO_vSetCurrentTextMode(0x10002);
                    FO_vAddStringToDisplayList(0.5f, 0.2f + y, kHudText[HUD_TEXT_WRONG_WAY]);
                    stream = Stream_GetRandomStreamIndex(76, 8);
                    if (stream >= 0) {
                        Stream_RequestPlayBack(stream, car, 1);
                    }
                }
            } else {
reset:
                driver->wrongWayTime = -1;
            }
        } else {
            goto reset;
        }
    } else if (gGamePauser < 0 && car->finishTime && gNumPlayers > 1 && gGameStatus != GAME_STATUS_13 && gGameTick & 0x400) {
        FO_SetColor(&kMenuColor_PlayerText);
        FO_vSetCurrentTextMode(0x10002);
        FO_vAddStringToDisplayList(0.5f, 0.2f + y,
                                   gGlobalsBuffer->raceType == 1 ? kHudText[HUD_TEXT_OUT_OF_TIME] : kHudText[HUD_TEXT_RACE_COMPLETED]);
    }
}
#else
STATIC void Hud_DrawPlayerSpecificStuff(s32 viewport, s32 config, f32 y)
{
    char text[32];
    Vec4 color;
    Vec4 from;
    Vec4 to;
    CarDriver *driver;
    CarActor *car;
    f32 alpha;
    f32 yaw;
    s32 point;
    s32 numPoints;
    s32 next;
    s32 stream;

    FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
    FO_vSetCurrentAddMode(1);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    car = gLocalPlayers[viewport];
    driver = car->driver;
    FO_SetShadowOffset(0.004f, 0.004f);

    if (driver->stuntTime >= 0) {
        switch ((driver->stuntScore - 500) / 1000) {
        case 0:
            CopyQuad(&color, &kMenuColor_Blue);
            if (driver->stuntScore & 1) {
                strcpy(text, "Nice Stunt!");
            } else {
                strcpy(text, "Nice Move!");
            }
            break;
        case 1:
            CopyQuad(&color, &kMenuColor_Title);
            if (driver->stuntScore & 1) {
                strcpy(text, "Radical!");
            } else {
                strcpy(text, "Tricky Stunt!");
            }
            break;
        case 2:
            CopyQuad(&color, &kMenuColor_LightGreen);
            if (driver->stuntScore & 1) {
                strcpy(text, "Unbelievable!");
            } else {
                strcpy(text, "Mega Stunt!");
            }
            break;
        case 3:
            CopyQuad(&color, &kMenuColor_Cyan);
            if (driver->stuntScore & 1) {
                strcpy(text, "Amazing!");
            } else {
                strcpy(text, "Bring it!");
            }
            break;
        case 4:
            CopyQuad(&color, &kMenuColor_Purple);
            if (driver->stuntScore & 1) {
                strcpy(text, "Awesome!");
            } else {
                strcpy(text, "Over the Top!");
            }
            break;
        case 5:
            CopyQuad(&color, &kMenuColor_Red);
            if (driver->stuntScore & 1) {
                strcpy(text, "Phat Stunt!");
            } else {
                strcpy(text, "You da Man!");
            }
            break;
        case 6:
            CopyQuad(&color, &kMenuColor_HighlightText);
            if (driver->stuntScore & 1) {
                strcpy(text, "Hella Cool!");
            } else {
                strcpy(text, "Slick Move!");
            }
            break;
        case 7:
            CopyQuad(&color, &kMenuColor_LightRed);
            if (driver->stuntScore & 1) {
                strcpy(text, "Boo Ya!");
            } else {
                strcpy(text, "Sweet!!!");
            }
            break;
        case 8:
            CopyQuad(&color, &kMenuColor_LightGreen);
            if (driver->stuntScore & 1) {
                strcpy(text, "Woah, Nelly!");
            } else {
                strcpy(text, "Mama Mia!");
            }
            break;
        default:
            CopyQuad(&color, &kMenuColor_Title2);
            if (driver->stuntScore & 1) {
                strcpy(text, "Aye Carumba!");
            } else {
                strcpy(text, "Wicked!!!");
            }
            break;
        }
        if (gGlobalsBuffer->raceType == 1) {
            sprintf(text, "%ld points!", driver->stuntScore & ~1);
        }
        alpha = driver->stuntTime > 1200 ? 0.5f : (1.0f / 1200.0f) * (0.5f * driver->stuntTime);
        color.w = alpha;
        FO_SetColor(&color);
        color.x = 0.0f;
        color.y = 0.0f;
        color.z = 0.0f;
        color.w = alpha;
        FO_SetShadowColor(&color);
        FO_vSetCurrentScaleFactor(1.0f, 1.0f);
        FO_vSetCurrentFont(2);
        FO_vSetCurrentTextMode(0x10002);
        if (gSplitScreen) {
            FO_vAddStringToDisplayList((1.0f / 2.0f), 0.1f + y, text);
        } else {
            FO_vAddStringToDisplayList(0.5f, 0.1f + y, text);
        }
        FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
        FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    }

    FO_vSetCurrentFont(0);
    if (gGlobalsBuffer->replaying && viewport == 0 && gGameTick & 0x800 && gGameStatus != GAME_STATUS_13) {
        FO_SetColor(&kMenuColor_HighlightText);
        FO_vSetCurrentTextMode(2);
        FO_vAddStringToDisplayList(0.5f, 0.023f + y, "REPLAY");
    }
#ifndef VERSION_RELEASE
    if (!gGlobalsBuffer->replaying && !car->finishTime && driver->powerUpHintTime > 72000) {
        FO_SetColor(&kMenuColor_PlayerText);
        FO_vSetCurrentTextMode(0);
        if (gGameTick & 0x800) {
            FO_vAddStringToDisplayList(0.2f, 0.2f + y, "Press Key");
        } else {
            FO_vAddStringToDisplayList(0.2f, 0.2f + y, "To Use");
        }
    }
#endif

    if (gOutOfReplayBuffer == 1 && gGameStatus != GAME_STATUS_13 && gTimeBeforeEnd <= 0) {
        FO_SetColor(&kMenuColor_Title);
        FO_vSetCurrentTextMode(0x10002);
        FO_vAddStringToDisplayList((1.0f / 2.0f), 0.16f + y, "Replay stopped due to race duration!");
        FO_vAddStringToDisplayList(0.5f, 0.24f + y, "Press any key for results menu...");
    } else if (gGameTimeout > 1440000 && !car->finishTime) {
        FO_SetColor(&kMenuColor_Title);
        FO_vSetCurrentTextMode(0x10002);
        FO_vAddStringToDisplayList(0.5f, 0.16f + y, "This race has taken too long...");
        FO_vAddStringToDisplayList(0.5f, 0.24f + y, "You will soon be disqualified!");
    } else if (!gGlobalsBuffer->replaying && !car->finishTime && gGlobalsBuffer->raceType != 1) {
        /*
         * PROBABLE FIXED BUG (prototype only): The code also measures the direction when the car is in the air. If a
         * stunt keeps the car turned backward for more than 1 second, the message "WRONG WAY" shows. The release
         * measures the direction only when a wheel is on the ground.
         */
        numPoints = TrkInfo_FindNbPointsOnCurve();
        point = CAR_SEGMENT(car);
        TrkInfo_CurvePos(point, &from);
        next = point + 1;
        if (next >= numPoints) {
            next = 0;
        }
        TrkInfo_CurvePos(next, &to);
        Vec_Sub3(&from, &from, &to);
        Vec_Normalize3(&from, &from);
        yaw = ActCar_GetRelativeYaw(-Atan2(&from), car->heading);
        if (AbsFloat(yaw) > 3.0f * PI / 4.0f) {
            driver->wrongWayTime += gSimuTickLastFrameDuration;
            if (driver->wrongWayTime >= 1200 && !(gGameTick & 0x200)) {
                FO_SetColor(&kMenuColor_HighlightText);
                FO_vSetCurrentTextMode(0x10002);
                FO_vAddStringToDisplayList(0.5f, 0.2f + y, "WRONG WAY");
                stream = Stream_GetRandomStreamIndex(76, 8);
                if (stream >= 0) {
                    Stream_RequestPlayBack(stream, car, 1);
                }
            }
        } else {
            driver->wrongWayTime = -1;
        }
        /*
     * FIXED BUG (prototype only): This test does not check that the car is finished. In a stunt race for two players,
     * "OUT OF TIME" flashes from the start. In the replay of another race for two players, "RACE COMPLETED" flashes.
     * The release also tests car->finishTime.
     */
    } else if (gNumPlayers > 1 && gGameStatus != GAME_STATUS_13 && gGameTick & 0x400) {
        FO_SetColor(&kMenuColor_PlayerText);
        FO_vSetCurrentTextMode(0x10002);
        FO_vAddStringToDisplayList(0.5f, 0.2f + y, gGlobalsBuffer->raceType == 1 ? "OUT OF TIME" : "RACE COMPLETED");
    }
}
#endif

#pragma optimization_level reset
#pragma inline_intrinsics reset

#ifdef VERSION_RELEASE
void Hud_DrawDemoStuff(s32 viewport)
{
    f32 size;
    f32 x;

    FO_SetColor(&kMenuColor_DemoColor);
    FO_vSetCurrentFont(0);
    FO_vSetCurrentScaleFactor(0.8f, 0.8f);
    FO_SetShadowOffset(0.004f, 0.005f);
    FO_vSetCurrentTextMode(0x10002);
    size = FO_fGetStringSize(kHudText[HUD_TEXT_PRESS_TO_EXIT]);
    x = 1.0f - 0.5f * size - 0.05f;
    FO_vAddStringToDisplayList(x, 0.925f, kHudText[HUD_TEXT_PRESS_TO_EXIT]);
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    FO_vSetCurrentTextMode(0);
    Hud_DrawPicture(0.9f, 512.0f * (x - 0.125f), 350.0f, 0x80, 0x80, 0.0f, 0.0f, 128.0f, 64.0f);
}
#else
void Hud_DrawDemoStuff(s32 viewport)
{
    Hud_DrawPicture(0.9f, 360.0f, 364.0f, 0x80, 0x80, 0.0f, 0.0f, 128.0f, 64.0f);
    FO_SetColor(&kMenuColor_DemoColor);
    FO_vSetCurrentFont(0);
    FO_vSetCurrentScaleFactor(0.7f, 0.7f);
    FO_vAddStringToDisplayList(0.704f, 0.925f, "Press a button to exit");
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);
}
#endif

void Hud_DrawPlayerSeparator(s32 viewport)
{
    if (gSplitScreen && viewport == 0) {
#ifdef VERSION_RELEASE
        f32 left = 0.0f;
        f32 width = 0.999f;

        PR_vSetCurrentViewport(0, 0, 512, 448);
        Hud_DrawRect(&kMenuColor_InnerWindow, left, 0.495f, width, 0.016f);
#else
        PR_vSetCurrentViewport(0, 0, 512, 448);
        Hud_DrawRect(&kMenuColor_InnerWindow, 0.0f, 0.495f, 0.999f, 0.016f);
#endif
    }
}

STATIC void Hud_DrawCountdown(f32 y)
{
    Vec4 color;
    char *text;
    f32 offset;
    f32 textY;
    f32 alpha;
    f32 scale;
    s32 stream;

    alpha = Hud_Clamp((1.0f / 1200.0f) * (0.5f * (1200 - gSimuTick % 1200)), 0.01f, 1.0f);
    scale = Hud_Clamp((1.0f / 1200.0f) * (4.0f * (1200 - gSimuTick % 1200)), 0.05f, 4.0f);
    offset = 0.05f * scale;
    if (gSimuTick < 1200) {
        CopyQuad(&color, &kMenuColor_Text);
        text = "3";
    } else if (gSimuTick < 2400) {
        CopyQuad(&color, &kMenuColor_Red);
        text = "2";
    } else if (gSimuTick < 3600) {
        if (gLocalPlayers[0] && gSimuTick > 3000 && gGlobalsBuffer->voiceFrequency >= 0) {
            stream = Stream_GetFirstStreamIndexForCategory(70);
            if (stream >= 0) {
                Stream_RequestPlayBack(stream + (Misc_Rand2() & 3), gLocalPlayers[0], 1);
            }
        }
        CopyQuad(&color, &kMenuColor_Title);
        text = "1";
    } else {
        CopyQuad(&color, &kMenuColor_PlayerText);
#ifdef VERSION_RELEASE
        text = kHudText[HUD_TEXT_GO];
#else
        text = "GO!!!";
#endif
    }
    color.w = alpha;
    FO_SetColor(&color);
    FO_vSetCurrentScaleFactor(scale, scale);
    FO_vSetCurrentFont(2);
    FO_vSetCurrentTextMode(2);
    if (gSplitScreen) {
        f32 x = 0.5f;

        FO_vAddStringToDisplayList(x, 0.25f + y - offset, text);
    } else {
#ifdef VERSION_RELEASE
        FO_vAddStringToDisplayList(0.5f, 0.4f + y - offset, text);
#else
        textY = 0.4f + y;
        FO_vAddStringToDisplayList(0.5f, textY - offset, text);
#endif
    }
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);
}

u8 Hud_GetDeltaTime(CarActor *car, char *text)
{
    f32 distance;
    f32 time;
    char buffer[64];
    CarActor *ahead;
    CarActor *other;
    char *name;
    s32 tenths;
    s32 place;
    s32 result;

    text[0] = 0;
#ifndef VERSION_RELEASE
    if (car->type == 1 && car->driver->wrongWayTime > 600) {
        return 0;
    }
#endif
    place = car->place;
    if (place > 0) {
        ahead = gCarList[place - 1];
    } else {
        ahead = NULL;
    }
    if (place < gNumCarsInRace - 1) {
        other = gCarList[place + 1];
    } else {
        other = NULL;
    }
    if (ahead || other) {
        if (ahead && ahead->finishTime) {
            ahead = NULL;
            if (!other) {
                return 0;
            }
        }
        if (gGamePauser < 0 && car->type == 1 && other) {
            s32 keys = gUserKeysArray[car->driver->number].lookBack;

            if (car->driver->buttons & keys) {
                ahead = NULL;
            }
        }
        other = ahead ? ahead : other;
        ActCar_GetDistanceInfo(car, other, &distance, &time);
        if (other->type == 1) {
            name = gFEData.names[gCarSetup.cars[other->selection].player].name;
        } else {
            name = pDriverID[gCarSetup.cars[other->selection].driver].name;
        }
        if (time <= 99.0f) {
            buffer[0] = ahead ? '-' : '+';
            tenths = FloatToInt(10.0f * time);
            sprintf(buffer + 1, "%02d.%01d %s", tenths / 10, tenths % 10, name);
        } else {
#ifdef VERSION_RELEASE
            sprintf(buffer, "%s %s", kHudText[HUD_TEXT_FAR], name);
#else
            sprintf(buffer, "(Far) %s", name);
#endif
        }
        strcpy(text, buffer);
        result = ahead ? (u8)2 : (u8)1;
        return result;
    }
    return 0;
}

#ifdef VERSION_RELEASE
void Hud_Draw(s32 viewport)
{
    s32 config;
    CarActor *car;
    s32 i;
    f32 y;
    s32 phase;

    phase = gGameTick % 1200;
    kMenuColor_BlinkText.x = 0.35f * kMenuColor_HighlightText.x + (phase < 600 ? (1.0f / 600.0f) * (0.65f * kMenuColor_HighlightText.x * phase)
                                                                               : (1.0f / 600.0f) * (0.65f * kMenuColor_HighlightText.x * (1200 - phase)));
    kMenuColor_BlinkText.y = 0.35f * kMenuColor_HighlightText.y + (phase < 600 ? (1.0f / 600.0f) * (0.65f * kMenuColor_HighlightText.y * phase)
                                                                               : (1.0f / 600.0f) * (0.65f * kMenuColor_HighlightText.y * (1200 - phase)));
    kMenuColor_BlinkText.z = 0.35f * kMenuColor_HighlightText.z + (phase < 600 ? (1.0f / 600.0f) * (0.65f * kMenuColor_HighlightText.z * phase)
                                                                               : (1.0f / 600.0f) * (0.65f * kMenuColor_HighlightText.z * (1200 - phase)));
    kMenuColor_BlinkText.w = kMenuColor_HighlightText.w;
    car = gCameraTarget[viewport].actor;
    if (car->type == 1 || car->type == 7) {
        if (gNumPlayers == 0) {
            Hud_DrawDemoStuff(viewport);
            return;
        }
        if (car->type == 1) {
            config = car->driver->hudDetail;
        } else {
            config = gLocalPlayers[0]->driver->hudDetail;
        }
        if (gSplitScreen) {
            if (viewport == 0) {
                y = 0.04f;
            } else {
                y = 0.51f;
            }
        } else {
            y = 0.04f;
        }
        PR_vSetCurrentViewport(0, 0, 512, 448);
        FO_vSetCurrentViewport(0, 0, 512, 448);
        FO_vSetCurrentAddMode(1);
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        if (car->type == 1) {
            Hud_DrawPlayerSpecificStuff(viewport, config, y);
        }
        if (gSimuTick < 4800 && gGamePauser < 0) {
            Hud_DrawCountdown(y);
        }
        FO_vSetCurrentTextMode(0);
        FO_SetColor(&kMenuColor_Text);
        if (!car->finishTime) {
            for (i = 0; i < gNumCarsInRace; i++) {
                if (gCarList[i] != car && gCarList[i]->team == car->team) {
                    break;
                }
            }
        }
    }
}
#else
void Hud_Draw(s32 viewport)
{
    char text[64];
    s32 config;
    CarActor *car;
    s32 i;
    f32 y;

    car = gCameraTarget[viewport].actor;
    if (car->type == 1 || car->type == 7) {
        if (gNumPlayers == 0) {
            Hud_DrawDemoStuff(viewport);
            return;
        }
        if (car->type == 1) {
            config = car->driver->hudDetail;
        } else {
            config = gLocalPlayers[0]->driver->hudDetail;
        }
        if (gSplitScreen) {
            if (viewport == 0) {
                y = 0.04f;
            } else {
                y = 0.51f;
            }
        } else {
            y = 0.04f;
        }
        PR_vSetCurrentViewport(0, 0, 512, 448);
        FO_vSetCurrentViewport(0, 0, 512, 448);
        FO_vSetCurrentAddMode(1);
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        if (car->type == 1) {
            Hud_DrawPlayerSpecificStuff(viewport, config, y);
        }
        if (gSimuTick < 4800 && gGamePauser < 0) {
            Hud_DrawCountdown(y);
        }
        FO_vSetCurrentTextMode(0);
        FO_SetColor(&kMenuColor_Text);
        if (!car->finishTime) {
            for (i = 0; i < gNumCarsInRace; i++) {
                if (gCarList[i] != car && gCarList[i]->team == car->team) {
                    break;
                }
            }
            text[0] = 0;
            FO_vSetCurrentFont(0);
            FO_vSetCurrentScaleFactor(1.0f, 1.0f);
            FO_SetColor(&kMenuColor_Text);
            FO_vAddStringToDisplayList(0.3f, y, text);
        }
    }
}
#endif

STATIC void Hud_DrawSlider(s32 x, s32 y, s32 w, s32 value)
{
    s32 thumb;

    Hud_DrawRect(&kMenuColor_SliderColor, HUD_X(x), HUD_Y(y), HUD_X(w), HUD_Y(14.0f));
#ifdef VERSION_RELEASE
    w -= 15;
    thumb = x + w * (value + 1) / 100;
#else
    thumb = x + (w - 15) * (value + 1) / 100;
#endif
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(thumb + 1), HUD_Y(y + 1), HUD_X(12.0f), HUD_Y(12.0f));
    Hud_DrawRect(&kMenuColor_ThumbColor, HUD_X(thumb + 2), HUD_Y(y + 2), HUD_X(10.0f), HUD_Y(10.0f));
}

#ifdef VERSION_RELEASE
STATIC void Hud_GetConfirmText(s32 yes, char *text, s32 *start, s32 *end)
{
    if (!yes) {
        strcpy(text, ": **NO*/YES ?");
        *start = 11;
        *end = 7;
    } else {
        strcpy(text, ": NO/**YES* ?");
        *start = 8;
        *end = 3;
    }
}
#endif

#pragma inline_intrinsics on
#ifdef VERSION_RELEASE
STATIC void Hud_DrawReplayMenu(void)
{
    s32 pointsX;
    s32 timeX;
    s32 shift;
    s32 score;
    s32 bestLap;
    u32 raceTime;
    char *timeHeading;
    char *heading;
    s32 team;
    s32 rank;
    char *title;
    FE_Standing *standing;
    s32 h;
    s32 lineY;
    u8 allDone;
    FO_AddMode addMode;
    s32 top;
    f32 helpY;
    s32 columnX;
    char text[64];
    char confirm[32];
    TeamScore scores[4];
    s32 start;
    s32 i;
    f32 innerH;
    s32 w;
    s32 base;
    s32 end;
    u8 selected;
    TeamScore swap;
    s32 numTeams;
    f32 textY;
    s32 x;
    s32 j;
    CarActor *car;

    h = gNumCarsInRace * 18 + 0x54;
    numTeams = gNumCarsInRace >> 1;
    if (gFEData.teamRace) {
        h += numTeams * 9 * 2;
        for (i = 0; i < numTeams; i++) {
            scores[i].team = i;
            scores[i].places[1] = -1;
            scores[i].places[0] = -1;
            scores[i].points = 0;
            scores[i].time = 0;
        }
    }
    top = 224 - (h + 0x30) / 2;
    addMode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(1);
    FO_vSetCurrentFont(3);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    helpY = top + 31;
    innerH = h + 6;
    if (!gWaitingForController) {
        Hud_DrawHelp(0, 14.0f + (helpY + innerH));
    }

    w = gGlobalsBuffer->raceType == 1 ? 0x13C : 0x15E;
    x = 256 - w / 2;
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 5), HUD_Y(top - 15), HUD_X(518 - (x * 2 - 3)), HUD_Y(46.0f));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 5), HUD_Y(top + 31), HUD_X(3.0f), HUD_Y(h + 9));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(512 - (x - 1)), HUD_Y(top + 31), HUD_X(3.0f), HUD_Y(h + 9));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 2), HUD_Y(top + 37 + h), HUD_X(512 - (x * 2 - 4)), HUD_Y(3.0f));
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(x - 2), HUD_Y(helpY), HUD_X(512 - (x * 2 - 4)), HUD_Y(innerH));
    Hud_DrawBorder(x - 3, top - 13, 518 - (x * 2 - 3), h + 0x37);

    sprintf(text, "%s %s", kHudText[HUD_TEXT_RESULTS_FOR], gFEData.trackName);
    FO_vSetCurrentFont(3);
    FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
    FO_SetShadowOffset(0.006f, 0.007f);
    FO_vSetCurrentTextMode(0x10002);
    FO_SetColor(&kMenuColor_Title);
    FO_vSetCurrentScaleFactor(1.2f, 1.2f);
    FO_vAddStringToDisplayList(0.5f, HUD_Y(top - 10), text);
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);

    if (gGlobalsBuffer->raceType == 1) {
        title = kHudText[HUD_TEXT_STUNT_CHALLENGE];
    } else {
        text[0] = 0;
        strcat(text, kHudText[HUD_TEXT_DIFFICULTY]);
        switch (gGlobalsBuffer->difficulty) {
        case 0:
            strcat(text, kHudText[HUD_TEXT_FORGIVING]);
            break;
        case 1:
            strcat(text, kHudText[HUD_TEXT_INTENSE]);
            break;
        default:
            strcat(text, kHudText[HUD_TEXT_NO_MERCY]);
            break;
        }
        strcat(text, kHudText[HUD_TEXT_POWER_UPS]);
        switch (gGlobalsBuffer->powerUps) {
        case 0:
            strcat(text, kHudText[HUD_TEXT_OFF]);
            break;
        default:
            strcat(text, kHudText[HUD_TEXT_ACTIVE]);
            break;
        }
        title = text;
    }
    FO_SetColor(&kMenuColor_Title2);
    FO_vSetCurrentTextMode(2);
    FO_vAddStringToDisplayList(0.5f, HUD_Y(top + 12), title);

    FO_vSetCurrentTextMode(2);
    if (gGlobalsBuffer->raceType == 1) {
        heading = kHudText[HUD_TEXT_POINTS];
        pointsX = x + w - 0x88;
    } else {
        heading = kHudText[HUD_TEXT_TOTAL];
        pointsX = x + w - 0x88;
    }
    FO_vAddStringToDisplayList(HUD_X(pointsX), HUD_Y(top + 33), heading);
    if (gGlobalsBuffer->raceType == 1) {
        timeHeading = kHudText[HUD_TEXT_TIME];
        timeX = x + w - 0x30;
    } else {
        timeHeading = kHudText[HUD_TEXT_BEST_LAP];
        timeX = x + w - 0x30;
    }
    FO_vAddStringToDisplayList(HUD_X(timeX), HUD_Y(top + 33), timeHeading);

    allDone = 1;
    FO_SetColor(&kMenuColor_Text);
    lineY = top + 0x33;
    for (rank = 0; rank < gNumCarsInRace; rank++) {
        FO_vSetCurrentTextMode(0);
        sprintf(text, "%ld.", rank + 1);
        textY = HUD_Y(lineY);
        FO_vAddStringToDisplayList(HUD_X(x + 12), textY, text);
        if (gFEData.teamRace && gCarList[rank]->finishTime) {
            if (scores[gCarList[rank]->team].places[0] < 0) {
                scores[gCarList[rank]->team].places[0] = rank;
            } else {
                scores[gCarList[rank]->team].places[1] = rank;
            }
            scores[gCarList[rank]->team].time += gCarList[rank]->finishTime;
        }
        if (gCarList[rank]->type != 1) {
            sprintf(text, "%s", pDriverID[gCarSetup.cars[gCarList[rank]->selection].driver].name);
        } else {
            sprintf(text, "%s", gFEData.names[gCarSetup.cars[gCarList[rank]->selection].player].name);
        }
        if (gGlobalsBuffer->raceType == 0) {
            sprintf(text + strlen(text), " (%d)", gCarList[rank]->selection + 1);
        }
        if (gFEData.teamRace) {
            FO_SetColor(&gTeamColors[gCarList[rank]->team]);
        } else if (gCarList[rank]->type == 1 && !gFEData.teamRace) {
            FO_SetColor(&kMenuColor_PlayerText);
        } else {
            FO_SetColor(&kMenuColor_Text);
        }
        FO_vAddStringToDisplayList(HUD_X(x + 30), textY, text);
        FO_SetColor(&kMenuColor_Text);

        standing = &gFEData.standings[gCarList[rank]->selection];
        if (gCarList[rank]->finishTime && !standing->place) {
            standing->time = (gCarList[rank]->finishTime + 1) / 12;
            standing->place = rank + 1;
        }
        FO_vSetCurrentTextMode(2);
        if (gGlobalsBuffer->raceType == 1) {
            sprintf(text, "%d", gRaceStats[gCarList[rank]->driver->number].score);
            columnX = x + w - 0x88;
        } else {
            if (gCarList[rank]->finishTime) {
                raceTime = standing->time;
                sprintf(text, "%02d:%02d.%02d", raceTime / 6000, raceTime / 100 % 60, raceTime % 100);
            } else {
                strcpy(text, kHudText[HUD_TEXT_RACING]);
                allDone = 0;
            }
            columnX = x + w - 0x88;
        }
        FO_vAddStringToDisplayList(HUD_X(columnX), textY, text);
        if (gGlobalsBuffer->raceType == 1) {
            if (gCarList[rank]->finishTime) {
                u32 time = standing->time;

                /*
                 * PROBABLE BUG (release and prototype): The code rounds the seconds up, but not the minutes. If the
                 * race time is just below a full minute, the seconds become 00 and the minutes stay the same. The
                 * results menu then shows one minute too little.
                 */
                sprintf(text, "%02d:%02d", time / 6000, (time + 49) / 100 % 60);
            } else {
                strcpy(text, kHudText[HUD_TEXT_RACING]);
                allDone = 0;
            }
            columnX = x + w - 0x30;
        } else {
            bestLap = gCarList[rank]->bestLap;
            if (bestLap > 0) {
                sprintf(text, "%02ld:%02ld.%02ld", bestLap / 72000, bestLap / 1200 % 60, bestLap / 12 % 100);
                columnX = x + w - 0x30;
            } else {
                text[0] = 0;
            }
        }
        if (text[0]) {
            FO_vAddStringToDisplayList(HUD_X(columnX), textY, text);
        }
        lineY += 18;
    }

    if (allDone && gGamePauser < 0) {
        if (gRaceResultsSimTimeout < 0) {
            gRaceResultsSimTimeout = 0;
        }
        if (gRaceResultsSimTimeout < 72000) {
            gRaceResultsSimTimeout += gSimuTickLastFrameDuration;
        }
        if (gRaceResultsSimTimeout >= 72000) {
            UAudio_MuteSfxAndEngines();
            Stream_RestartMusic();
            gGamePauser = 0;
        }
    }
    if (gOutOfReplayBuffer && gGamePauser < 0) {
        UAudio_MuteSfxAndEngines();
        Stream_RestartMusic();
        gGamePauser = 0;
        ActCar_RestoreFinishTimes();
    }

    if (gFEData.teamRace) {
        for (i = 0; i < numTeams; i++) {
            for (j = 0; j < 2; j++) {
                switch (scores[i].places[j]) {
                case 0:
                    scores[i].points += 10;
                    break;
                case 1:
                    scores[i].points += 8;
                    break;
                case 2:
                    scores[i].points += 6;
                    break;
                case 3:
                    scores[i].points += 4;
                    break;
                case 4:
                    scores[i].points += 3;
                    break;
                case 5:
                    scores[i].points += 2;
                    break;
                case 6:
                    scores[i].points += 1;
                    break;
                }
            }
        }
        for (i = 0; i < numTeams; i++) {
            for (j = i + 1; j < numTeams; j++) {
                if (scores[j].points > scores[i].points ||
                    (scores[j].points == scores[i].points && scores[j].time < scores[i].time)) {
                    swap = scores[i];
                    scores[i] = scores[j];
                    scores[j] = swap;
                }
            }
        }
        FO_SetColor(&kMenuColor_Text);
        for (team = 0; team < numTeams; team++) {
            FO_vSetCurrentTextMode(0);
            sprintf(text, "%ld.", team + 1);
            FO_vAddStringToDisplayList(HUD_X(x + 12), HUD_Y(top + 0x3B + gNumCarsInRace * 18 + team * 18), text);
            sprintf(text, "%s %ld", kHudText[HUD_TEXT_TEAM], scores[team].team + 1);
            FO_SetColor(&gTeamColors[scores[team].team]);
            FO_vAddStringToDisplayList(HUD_X(x + 30), HUD_Y(top + 0x3B + gNumCarsInRace * 18 + team * 18), text);
            FO_vSetCurrentTextMode(2);
            FO_SetColor(&kMenuColor_Text);
            if (scores[team].places[0] >= 0 && scores[team].places[1] >= 0) {
                sprintf(text, "%ld %s", scores[team].points, kHudText[HUD_TEXT_POINTS_UNIT]);
                if (scores[team].points == 1) {
                    text[strlen(text) - 1] = 0;
                }
            } else {
                strcpy(text, kHudText[HUD_TEXT_RACING]);
            }
            FO_vAddStringToDisplayList(HUD_X(x + w - 0x88), HUD_Y(top + 0x3B + gNumCarsInRace * 18 + team * 18), text);
        }
    }

    if (gFEData.championship && gCurReplayMenuSelection == 0) {
        gCurReplayMenuSelection = 1;
    }
    FO_vSetCurrentTextMode(0);
    base = top + 35 + h;
    h = base - 0x37;
    numTeams = base - 0x36;
    for (i = 0; i < 3; i++) {
        if (i == 0 && gFEData.championship) {
            continue;
        }
        switch (i) {
        case 0:
            strcpy(text, kHudText[HUD_TEXT_RESULTS_RESTART]);
            break;
        case 1:
            strcpy(text, kHudText[HUD_TEXT_SHOW_REPLAY]);
            break;
        case 2:
            if (gFEData.championship) {
                strcpy(text, kHudText[HUD_TEXT_RESULTS_CONTINUE]);
            } else {
                strcpy(text, kHudText[HUD_TEXT_EXIT_RACE]);
            }
            break;
        }
        shift = gFEData.championship ? 12 : 0;
        selected = 1;
        if (i == gCurReplayMenuSelection) {
            if (gCurReplayMenuSelStatus > 0) {
                Hud_GetConfirmText(gCurReplayMenuSelStatus == 2, confirm, &start, &end);
                strcat(text, confirm);
                Hud_MarkAnswer(text, start, end);
                selected = 0;
            }
            Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 2), HUD_Y(h - shift + i * 18),
                         HUD_X(512 - (x * 2 - 4)), HUD_Y(20.0f));
        }
        if (i == gCurReplayMenuSelection) {
            if (selected) {
                FO_SetColor(&kMenuColor_BlinkText);
            } else {
                FO_SetColor(&kMenuColor_HighlightText);
            }
        } else {
            FO_SetColor(&kMenuColor_Text);
        }
        FO_vAddStringToDisplayList(HUD_X(x + 12), HUD_Y(numTeams - shift + i * 18), text);
    }
    FO_vSetCurrentAddMode(addMode);
}
#else
STATIC void Hud_DrawReplayMenu(void)
{
    s32 shift;
    char *heading;
    s32 team;
    s32 rank;
    char *title;
    FE_Standing *standing;
    s32 h;
    s32 lineY;
    FO_AddMode addMode;
    s32 top;
    f32 helpY;
    s32 columnX;
    char text[64];
    TeamScore scores[4];
    u8 allDone;
    u8 start;
    s32 i;
    f32 innerH;
    s32 w;
    s32 base;
    u8 end;
    TeamScore swap;
    s32 numTeams;
    f32 textY;
    s32 x;
    s32 j;
    CarActor *car;
    s32 rectY;
    s32 labelY;

    h = gNumCarsInRace * 18 + 0x54;
    numTeams = gNumCarsInRace >> 1;
    if (gFEData.teamRace) {
        h += numTeams * 9 * 2;
        for (i = 0; i < numTeams; i++) {
            scores[i].team = i;
            scores[i].places[1] = -1;
            scores[i].places[0] = -1;
            scores[i].points = 0;
        }
    }
    top = 224 - (h + 0x30) / 2;
    addMode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(1);
    FO_vSetCurrentFont(3);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    helpY = top + 31;
    innerH = h + 6;
    Hud_DrawHelp(0, 14.0f + (helpY + innerH));

    w = gGlobalsBuffer->raceType == 1 ? 0x13C : 0x15E;
    x = 256 - w / 2;
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 5), HUD_Y(top - 15), HUD_X(518 - (x * 2 - 3)), HUD_Y(46.0f));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 5), HUD_Y(top + 31), HUD_X(3.0f), HUD_Y(h + 9));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(512 - (x - 1)), HUD_Y(top + 31), HUD_X(3.0f), HUD_Y(h + 9));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 2), HUD_Y(top + 37 + h), HUD_X(512 - (x * 2 - 4)), HUD_Y(3.0f));
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(x - 2), HUD_Y(helpY), HUD_X(512 - (x * 2 - 4)), HUD_Y(innerH));
    Hud_DrawBorder(x - 3, top - 13, 518 - (x * 2 - 3), h + 0x37);

    sprintf(text, "Race Results for %s", gFEData.trackName);
    FO_vSetCurrentFont(3);
    FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
    FO_SetShadowOffset(0.006f, 0.007f);
    FO_vSetCurrentTextMode(0x10002);
    FO_SetColor(&kMenuColor_Title);
    FO_vSetCurrentScaleFactor(1.2f, 1.2f);
    FO_vAddStringToDisplayList(0.5f, HUD_Y(top - 10), text);
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);

    if (gGlobalsBuffer->raceType == 1) {
        title = "Stunt Challenge";
    } else {
        text[0] = 0;
        strcat(text, "Difficulty: ");
        switch (gGlobalsBuffer->difficulty) {
        case 0:
            strcat(text, "Normal");
            break;
        case 1:
            strcat(text, "Hard");
            break;
        default:
            strcat(text, "No Mercy");
            break;
        }
        strcat(text, "     Power-Ups: ");
        switch (gGlobalsBuffer->powerUps) {
        case 0:
            strcat(text, "Off");
            break;
        default:
            strcat(text, "On");
            break;
        }
        title = text;
    }
    FO_SetColor(&kMenuColor_Title2);
    FO_vSetCurrentTextMode(2);
    FO_vAddStringToDisplayList(0.5f, HUD_Y(top + 12), title);

    FO_vSetCurrentTextMode(0);
    if (gGlobalsBuffer->raceType == 1) {
        heading = "Points";
        columnX = x + w - 0x95;
    } else {
        heading = "Total";
        columnX = x + w - 0xA8;
    }
    FO_vAddStringToDisplayList(HUD_X(columnX), HUD_Y(top + 33), heading);
    if (gGlobalsBuffer->raceType == 1) {
        heading = "Time";
        columnX = x + w - 0x3B;
    } else {
        heading = "Best Lap";
        columnX = x + w - 0x4E;
    }
    FO_vAddStringToDisplayList(HUD_X(columnX), HUD_Y(top + 33), heading);

    allDone = 1;
    FO_SetColor(&kMenuColor_Text);
    lineY = top + 0x33;
    for (rank = 0; rank < gNumCarsInRace; rank++) {
        sprintf(text, "%ld.", rank + 1);
        textY = HUD_Y(lineY);
        FO_vAddStringToDisplayList(HUD_X(x + 12), textY, text);
        if (gFEData.teamRace && gCarList[rank]->finishTime) {
            if (scores[gCarList[rank]->team].places[0] < 0) {
                scores[gCarList[rank]->team].places[0] = rank;
            } else {
                scores[gCarList[rank]->team].places[1] = rank;
            }
        }
        if (gCarList[rank]->type != 1) {
            sprintf(text, "%s", pDriverID[gCarSetup.cars[gCarList[rank]->selection].driver].name);
        } else {
            sprintf(text, "%s", gFEData.names[gCarSetup.cars[gCarList[rank]->selection].player].name);
        }
        if (gGlobalsBuffer->raceType == 0) {
            sprintf(text + strlen(text), " (%d)", gCarList[rank]->selection + 1);
        }
        if (gFEData.teamRace) {
            FO_SetColor(&gTeamColors[gCarList[rank]->team]);
        } else if (gCarList[rank]->type == 1 && !gFEData.teamRace) {
            FO_SetColor(&kMenuColor_PlayerText);
        } else {
            FO_SetColor(&kMenuColor_Text);
        }
        FO_vAddStringToDisplayList(HUD_X(x + 30), textY, text);
        FO_SetColor(&kMenuColor_Text);

        standing = &gFEData.standings[gCarList[rank]->selection];
        if (gCarList[rank]->finishTime && !standing->place) {
            standing->time = (gCarList[rank]->finishTime + 1) / 12;
            standing->place = rank + 1;
        }
        if (gGlobalsBuffer->raceType == 1) {
            sprintf(text, "%d", gRaceStats[gCarList[rank]->driver->number].score);
            columnX = x + w - 0x7F;
            FO_vSetCurrentTextMode(2);
        } else {
            if (gCarList[rank]->finishTime) {
                u32 time = standing->time;

                sprintf(text, "%02d:%02d.%02d", time / 6000, time / 100 % 60, time % 100);
            } else {
                strcpy(text, "Racing...");
                allDone = 0;
            }
            columnX = x + w - 0xA8;
        }
        FO_vAddStringToDisplayList(HUD_X(columnX), textY, text);
        FO_vSetCurrentTextMode(0);
        if (gGlobalsBuffer->raceType == 1) {
            if (gCarList[rank]->finishTime) {
                u32 time = standing->time;

                sprintf(text, "%02d:%02d", time / 6000, (time + 49) / 100 % 60);
            } else {
                strcpy(text, "Racing...");
                allDone = 0;
            }
            columnX = x + w - 0x3E;
        } else {
            s32 time = gCarList[rank]->bestLap;

            if (time > 0) {
                sprintf(text, "%02ld:%02ld.%02ld", time / 72000, time / 1200 % 60, time / 12 % 100);
                columnX = x + w - 0x4E;
            } else {
                text[0] = 0;
            }
        }
        if (text[0]) {
            FO_vAddStringToDisplayList(HUD_X(columnX), textY, text);
        }
        lineY += 18;
    }

    if (allDone && gGamePauser < 0) {
        if (gRaceResultsSimTimeout < 0) {
            gRaceResultsSimTimeout = 0;
        }
        if (gRaceResultsSimTimeout < 72000) {
            gRaceResultsSimTimeout += gSimuTickLastFrameDuration;
        }
        if (gRaceResultsSimTimeout >= 72000) {
            gGamePauser = 0;
        }
    }

    if (gFEData.teamRace) {
        for (i = 0; i < numTeams; i++) {
            for (j = 0; j < 2; j++) {
                switch (scores[i].places[j]) {
                case 0:
                    scores[i].points += 10;
                    break;
                case 1:
                    scores[i].points += 8;
                    break;
                case 2:
                    scores[i].points += 6;
                    break;
                case 3:
                    scores[i].points += 4;
                    break;
                case 4:
                    scores[i].points += 3;
                    break;
                case 5:
                    scores[i].points += 2;
                    break;
                case 6:
                    scores[i].points += 1;
                    break;
                }
            }
        }
        for (i = 0; i < numTeams; i++) {
            for (j = i + 1; j < numTeams; j++) {
                if (scores[j].points > scores[i].points) {
                    swap = scores[i];
                    scores[i] = scores[j];
                    scores[j] = swap;
                }
            }
        }
        FO_SetColor(&kMenuColor_Text);
        for (team = 0; team < numTeams; team++) {
            sprintf(text, "%ld.", team + 1);
            FO_vAddStringToDisplayList(HUD_X(x + 12), HUD_Y(top + 0x3B + gNumCarsInRace * 18 + team * 18), text);
            sprintf(text, "Team %ld", scores[team].team + 1);
            FO_SetColor(&gTeamColors[scores[team].team]);
            FO_vAddStringToDisplayList(HUD_X(x + 30), HUD_Y(top + 0x3B + gNumCarsInRace * 18 + team * 18), text);
            FO_SetColor(&kMenuColor_Text);
            if (scores[team].places[0] >= 0 && scores[team].places[1] >= 0) {
                sprintf(text, "%ld point", scores[team].points);
                if (scores[team].points != 1) {
                    strcat(text, "s");
                }
            } else {
                strcpy(text, "Racing...");
            }
            FO_vAddStringToDisplayList(HUD_X(x + w - 0xA8), HUD_Y(top + 0x3B + gNumCarsInRace * 18 + team * 18), text);
        }
    }

    if (gFEData.championship && gCurReplayMenuSelection == 0) {
        gCurReplayMenuSelection = 1;
    }
    base = top + 35 + h;
    rectY = base - 0x37;
    labelY = base - 0x36;
    for (i = 0; i < 3; i++) {
        if (i == 0 && gFEData.championship) {
            continue;
        }
        switch (i) {
        case 0:
            strcpy(text, "Restart Race");
            break;
        case 1:
            strcpy(text, "Show Replay");
            break;
        case 2:
            if (gFEData.championship) {
                strcpy(text, "Continue");
            } else {
                strcpy(text, "Exit Race");
            }
            break;
        }
        shift = gFEData.championship ? 12 : 0;
        if (i == gCurReplayMenuSelection) {
            if (gCurReplayMenuSelStatus > 0) {
                if (gCurReplayMenuSelStatus == 1) {
                    strcat(text, ": **NO*/YES ?");
                    start = 11;
                    end = 7;
                } else {
                    strcat(text, ": NO/**YES* ?");
                    start = 8;
                    end = 3;
                }
                Hud_MarkAnswer(text, start, end);
            }
            Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 2), HUD_Y(rectY - shift + i * 18),
                         HUD_X(512 - (x * 2 - 4)), HUD_Y(20.0f));
        }
        if (i == gCurReplayMenuSelection) {
            FO_SetColor(&kMenuColor_HighlightText);
        } else {
            FO_SetColor(&kMenuColor_Text);
        }
        FO_vAddStringToDisplayList(HUD_X(x + 12), HUD_Y(labelY - shift + i * 18), text);
    }
    FO_vSetCurrentAddMode(addMode);
}
#endif
#pragma inline_intrinsics reset

void Hud_DisplayReplayMenu(void)
{
    s32 i;
    u8 changed;
    s32 buttons;
    s32 lastButtons;

    if (!gLocalPlayers[0]) {
        ActCar_FinishRace();
    } else {
        Hud_DrawReplayMenu();
#ifdef VERSION_RELEASE
        if (gWaitingForController) {
            return;
        }
#endif
        for (i = 0; i < 2; i++) {
            if (gLocalPlayers[i]) {
                changed = 0;
                buttons = gLocalPlayers[i]->driver->buttons;
                lastButtons = gLocalPlayers[i]->driver->lastButtons;
                if (PRESSED(PAD_ACCEPT)) {
                    switch (gCurReplayMenuSelStatus) {
                    case 0:
                        gCurReplayMenuSelStatus = 1;
                        break;
                    case 1:
                        gCurReplayMenuSelStatus = 0;
                        break;
                    case 2:
#ifdef VERSION_RELEASE
                        gGameStatus = 11;
                        ActCar_FinishRace();
#else
                        ActCar_FinishRace();
                        gGameStatus = 11;
#endif
                        if (gCurReplayMenuSelection == 1) {
                            gDoReplay = 1;
                        } else if (gCurReplayMenuSelection == 0) {
                            gDoRestart = 1;
                        }
                        break;
                    }
                    changed = 1;
                } else if (PRESSED(PAD_LEFT) || PRESSED(PAD_RIGHT)) {
                    if (gCurReplayMenuSelStatus) {
                        gCurReplayMenuSelStatus = 3 - (u32)gCurReplayMenuSelStatus;
                        changed = 1;
                    }
                } else if (PRESSED(PAD_UP) || PRESSED(PAD_DOWN)) {
                    gCurReplayMenuSelStatus = 0;
                    if (buttons & PAD_UP) {
                        switch (gCurReplayMenuSelection) {
                        case 0:
                            gCurReplayMenuSelection = 2;
                            break;
                        case 1:
                            gCurReplayMenuSelection = gFEData.championship ? 2 : 0;
                            break;
                        case 2:
                            gCurReplayMenuSelection = 1;
                            break;
                        }
                    } else {
                        switch (gCurReplayMenuSelection) {
                        case 0:
                            gCurReplayMenuSelection = 1;
                            break;
                        case 1:
                            gCurReplayMenuSelection = 2;
                            break;
                        case 2:
                            gCurReplayMenuSelection = gFEData.championship ? 1 : 0;
                            break;
                        }
                    }
                    changed = 1;
                }
                if (changed) {
#ifdef VERSION_RELEASE
                    UAudio_AddCockpitSound(0x22, -1);
#else
                    UAudio_AddCockpitSound(0x22, gLocalPlayers[i]->driver->number);
#endif
                }
            }
        }
    }
}

#ifdef VERSION_RELEASE
static u8 kPauseMenuText[2][7] = {
    { HUD_TEXT_CONTINUE, HUD_TEXT_AUDIO_OPTIONS, HUD_TEXT_GAUGES, HUD_TEXT_RESTART_RACE, HUD_TEXT_RESTART_REPLAY,
      HUD_TEXT_QUIT },
    { HUD_TEXT_EFFECTS_VOLUME, HUD_TEXT_ENGINE_VOLUME, HUD_TEXT_MUSIC_VOLUME, HUD_TEXT_VOICE_VOLUME,
      HUD_TEXT_VOICE_FREQUENCY, HUD_TEXT_SOUND_MODE, HUD_TEXT_EXIT_AUDIO },
};
#else
static char *gPauseMenuStrings[2][7] = {
    { "Continue", "Audio Options...", "Gauges: ", "Restart Race", "Restart Replay", "Quit ", "" },
    { "Effects Volume:", "Engine Volume:", "Music Volume:", "Voice Volume:", "Voice Frequency: ", "Sound Mode: ",
      "Exit Audio Menu..." },
};
#endif
static inline char *Hud_GetPauseTitle(void)
{
#ifdef VERSION_RELEASE
    return gGlobalsBuffer->replaying ? kHudText[HUD_TEXT_REPLAY_PAUSED] : kHudText[HUD_TEXT_RACE_PAUSED];
#else
    return gGlobalsBuffer->replaying ? "Replay Paused" : "Race Paused";
#endif
}

#ifdef VERSION_RELEASE
STATIC void Hud_DrawPauseMenu(CarActor *car, s32 numLines)
{
    char text[48];
    char confirm[40];
    u8 selected;
    FO_AddMode addMode;
    s32 x;
    s32 w;
    s32 y;
    s32 innerH;
    s32 line;
    char *title;
    s32 item;
    char *label;
    s32 volume;
    s32 start;
    s32 end;
    CarDriver *driver;
    s32 sliderY;
    s32 config;

    innerH = numLines * 18 + 8;
    x = 153;
    y = 150;
    w = 206;
    selected = 0;
    addMode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(1);
    FO_vSetCurrentFont(3);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    if (!gWaitingForController) {
        Hud_DrawHelp(1, 56.0f + (innerH + 150));
    }
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x), HUD_Y(y), HUD_X(w), HUD_Y(28.0f));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 3), HUD_Y(y), HUD_X(3.0f), HUD_Y((numLines + 2) * 18 + 3));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x + w), HUD_Y(y), HUD_X(3.0f), HUD_Y((numLines + 2) * 18 + 3));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x), HUD_Y(y + (numLines + 2) * 18), HUD_X(w), HUD_Y(3.0f));
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(x), HUD_Y(y + 28), HUD_X(w), HUD_Y(innerH));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x), HUD_Y(y + gCurPauseMenuSelection * 18 + 32), HUD_X(w),
                 HUD_Y(20.0f));
    Hud_DrawBorder(x, y, w + 6, (numLines + 2) * 18 + 3);

    title = Hud_GetPauseTitle();
    FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
    FO_SetShadowOffset(0.006f, 0.007f);
    FO_vSetCurrentTextMode(0x10002);
    FO_SetColor(&kMenuColor_Title);
    FO_vSetCurrentScaleFactor(1.2f, 1.2f);
    FO_vAddStringToDisplayList(0.5f, HUD_Y(y + 5), title);
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    y += 33;
    FO_vSetCurrentTextMode(0);

    item = 0;
    line = 0;
    do {
        if (gCurPauseMenu_ActiveMenuID == 0 && item == 3 && gFEData.championship) {
            continue;
        }
        if (gCurPauseMenu_ActiveMenuID == 0 && item == 4 && !gGlobalsBuffer->replaying) {
            continue;
        }
        if (line == gCurPauseMenuSelection) {
            FO_SetColor(&kMenuColor_BlinkText);
            selected = 1;
        } else {
            FO_SetColor(&kMenuColor_Text);
        }
        if (gCurPauseMenu_ActiveMenuID == 0 && item == 0 && gWaitingForController) {
            if (line == gCurPauseMenuSelection) {
                FO_SetColor(&kMenuColor_MediumRed);
            } else {
                FO_SetColor(&kMenuColor_LightRed);
            }
            sprintf(text, kHudText[HUD_TEXT_WAITING]);
        } else {
            strcpy(text, kHudText[kPauseMenuText[gCurPauseMenu_ActiveMenuID][item]]);
        }

        label = text;
        if (gCurPauseMenu_ActiveMenuID == 0) {
            switch (item) {
            case 5:
                if (gGlobalsBuffer->replaying) {
                    strcat(label, kHudText[HUD_TEXT_REPLAY]);
                } else if (gFEData.championship) {
                    strcat(label, kHudText[HUD_TEXT_SERIES]);
                } else {
                    strcat(label, kHudText[HUD_TEXT_RACE]);
                }
                break;
            case 2:
                if (car) {
                    driver = car->driver;
                    config = driver->hudDetail;
                    switch (config) {
                    case 0:
                        strcat(label, kHudText[HUD_TEXT_MINIMUM]);
                        break;
                    case 1:
                        strcat(label, kHudText[HUD_TEXT_STANDARD]);
                        break;
                    case 2:
                        strcat(label, kHudText[HUD_TEXT_FULL]);
                        break;
                    }
                }
                break;
            }
        } else {
            switch (item) {
            case 0:
                volume = (UAudio_GetSfxVolume() + 1) * 100 / 128;
                goto slider;
            case 1:
                volume = (UAudio_GetEngineVolume() + 1) * 100 / 128;
                goto slider;
            case 2:
                volume = (UAudio_GetMusicVolume() + 1) * 100 / 128;
                goto slider;
            case 3:
                volume = (UAudio_GetAnnouncerVolume() + 1) * 100 / 128;
slider:
                sliderY = y + 2;
                Hud_DrawSlider(281, sliderY, 64, volume);
                break;
            case 4:
                switch (gGlobalsBuffer->voiceFrequency) {
                case -1:
                    strcat(label, kHudText[HUD_TEXT_OFF]);
                    break;
                case 0:
                    strcat(label, kHudText[HUD_TEXT_LOW]);
                    break;
                case 1:
                    strcat(label, kHudText[HUD_TEXT_MEDIUM]);
                    break;
                case 2:
                    strcat(label, kHudText[HUD_TEXT_HIGH]);
                    break;
                }
                break;
            case 5:
                switch (UAudio_GetMode()) {
                case 0:
                    strcat(label, kHudText[HUD_TEXT_MONO]);
                    break;
                case 1:
                    strcat(label, kHudText[HUD_TEXT_STEREO]);
                    break;
                case 2:
                    strcat(label, kHudText[HUD_TEXT_DOLBY]);
                    break;
                }
                break;
            }
        }

        if (line == gCurPauseMenuSelection && gCurPauseMenuSelStatus > 0) {
            Hud_GetConfirmText(gCurPauseMenuSelStatus != 1, confirm, &start, &end);
            strcat(label, confirm);
            Hud_MarkAnswer(label, start, end);
            if (selected) {
                FO_SetColor(&kMenuColor_HighlightText);
            }
        }
        FO_vAddStringToDisplayList(HUD_X(x + 8), HUD_Y(y), label);
        y += 18;
        line++;
    } while (item++, line < numLines);
    FO_vSetCurrentAddMode(addMode);
}
#else
STATIC void Hud_DrawPauseMenu(CarActor *car, s32 numLines)
{
    char text[48];
    FO_AddMode addMode;
    s32 x;
    s32 w;
    s32 y;
    s32 innerH;
    s32 line;
    char *title;
    s32 item;
    char *label;
    s32 volume;
    u8 start;
    u8 end;
    CarDriver *driver;
    char **strings;
    s32 sliderY;
    s32 frequency;
    s32 mode;
    s32 config;

    innerH = numLines * 18 + 8;
    x = 153;
    y = 150;
    w = 206;
    addMode = FO_eGetCurrentAddMode();
    FO_vSetCurrentAddMode(1);
    FO_vSetCurrentFont(3);
    FO_vSetCurrentSpacingScaleFactor(1.0f);
    Hud_DrawHelp(1, 56.0f + (innerH + 150));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x), HUD_Y(y), HUD_X(w), HUD_Y(28.0f));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x - 3), HUD_Y(y), HUD_X(3.0f), HUD_Y((numLines + 2) * 18 + 3));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x + w), HUD_Y(y), HUD_X(3.0f), HUD_Y((numLines + 2) * 18 + 3));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x), HUD_Y(y + (numLines + 2) * 18), HUD_X(w), HUD_Y(3.0f));
    Hud_DrawRect(&kMenuColor_InnerWindow, HUD_X(x), HUD_Y(y + 28), HUD_X(w), HUD_Y(innerH));
    Hud_DrawRect(&kMenuColor_Border, HUD_X(x), HUD_Y(y + gCurPauseMenuSelection * 18 + 32), HUD_X(w),
                 HUD_Y(20.0f));
    Hud_DrawBorder(x, y, w + 6, (numLines + 2) * 18 + 3);

    title = Hud_GetPauseTitle();
    FO_sgspCurrentFontMgr->current.shadowColorIndex = 0;
    FO_SetShadowOffset(0.006f, 0.007f);
    FO_vSetCurrentTextMode(0x10002);
    FO_SetColor(&kMenuColor_Title);
    FO_vSetCurrentScaleFactor(1.2f, 1.2f);
    FO_vAddStringToDisplayList(0.5f, HUD_Y(y + 5), title);
    FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    y += 33;
    FO_vSetCurrentTextMode(0);

    item = 0;
    line = 0;
    do {
        if (gCurPauseMenu_ActiveMenuID == 0 && item == 3 && gFEData.championship) {
            continue;
        }
        if (gCurPauseMenu_ActiveMenuID == 0 && item == 4 && !gGlobalsBuffer->replaying) {
            continue;
        }
        if (line == gCurPauseMenuSelection) {
            FO_SetColor(&kMenuColor_HighlightText);
        } else {
            FO_SetColor(&kMenuColor_Text);
        }
        if (gCurPauseMenu_ActiveMenuID == 0 && item == 0 && gWaitingForController) {
            if (line == gCurPauseMenuSelection) {
                FO_SetColor(&kMenuColor_MediumRed);
            } else {
                FO_SetColor(&kMenuColor_LightRed);
            }
            sprintf(text, "Waiting for controller...");
        } else {
            strings = gPauseMenuStrings[gCurPauseMenu_ActiveMenuID];
            strcpy(text, strings[item]);
        }

        label = text;
        if (gCurPauseMenu_ActiveMenuID == 0) {
            switch (item) {
            case 5:
                if (gGlobalsBuffer->replaying) {
                    strcat(label, "Replay");
                } else if (gFEData.championship) {
                    strcat(label, "Series");
                } else {
                    strcat(label, "Race");
                }
                break;
            case 2:
                if (car) {
                    driver = car->driver;
                    config = driver->hudDetail;
                    switch (config) {
                    case 0:
                        strcat(label, "Minimum");
                        break;
                    case 1:
                        strcat(label, "Standard");
                        break;
                    case 2:
                        strcat(label, "Full");
                        break;
                    }
                }
                break;
            }
        } else {
            switch (item) {
            case 0:
                volume = (UAudio_GetSfxVolume() + 1) * 100 / 128;
                goto slider;
            case 1:
                volume = (UAudio_GetEngineVolume() + 1) * 100 / 128;
                goto slider;
            case 2:
                volume = (UAudio_GetMusicVolume() + 1) * 100 / 128;
                goto slider;
            case 3:
                volume = (UAudio_GetAnnouncerVolume() + 1) * 100 / 128;
slider:
                sliderY = y + 2;
                Hud_DrawSlider(281, sliderY, 64, volume);
                break;
            case 4:
                frequency = gGlobalsBuffer->voiceFrequency;
                switch (frequency) {
                case -1:
                    strcat(label, "Off");
                    break;
                case 0:
                    strcat(label, "Low");
                    break;
                case 1:
                    strcat(label, "Medium");
                    break;
                case 2:
                    strcat(label, "High");
                    break;
                }
                break;
            case 5:
                mode = UAudio_GetMode();
                switch (mode) {
                case 0:
                    strcat(label, "Mono");
                    break;
                case 1:
                    strcat(label, "Stereo");
                    break;
                case 2:
                    strcat(label, "Dolby");
                    break;
                }
                break;
            }
        }

        if (line == gCurPauseMenuSelection && gCurPauseMenuSelStatus > 0) {
            if (gCurPauseMenuSelStatus == 1) {
                strcat(label, ": **NO*/YES ?");
                start = 11;
                end = 7;
            } else if (gCurPauseMenuSelection == numLines - 1 && gForceFinishingPosition > 0) {
                strcat(label, ": NO/**YES-#* ?");
                label[strlen(label) - 4] = '0' + (s8)gForceFinishingPosition;
                start = 10;
                end = 3;
            } else {
                strcat(label, ": NO/**YES* ?");
                start = 8;
                end = 3;
            }
            Hud_MarkAnswer(label, start, end);
        }
        FO_vAddStringToDisplayList(HUD_X(x + 8), HUD_Y(y), label);
        y += 18;
        line++;
    } while (item++, line < numLines);
    FO_vSetCurrentAddMode(addMode);
}
#endif

#ifdef VERSION_RELEASE
void Hud_DisplayPauseMenu(void)
{
    s32 i;
    s32 delta;
    s32 volume;
    s32 numLines;
    s32 sound;
    s32 buttons;
    s32 lastButtons;
    CarDriver *driver;
    CarActor *car;
    s32 moved;
    s32 travel;
    s32 player;

    if (gCurPauseMenu_ActiveMenuID < 0) {
        return;
    }
    if (gCurPauseMenu_ActiveMenuID == 1) {
        numLines = 7;
    } else {
        numLines = 6;
        if (gFEData.championship) {
            numLines--;
        }
        if (!gGlobalsBuffer->replaying) {
            numLines--;
        }
        if (!gFEData.championship && gCurPauseMenuSelection == 3 && gCurPauseMenuSelStatus && gWaitingForController) {
            gCurPauseMenuSelStatus = 0;
        }
    }

    car = NULL;
    for (i = 0; i < 2; i++) {
        if (gGamePauser == i && gLocalPlayers[i]) {
            car = gLocalPlayers[i];
            break;
        }
    }
    Hud_DrawPauseMenu(car, numLines);
    if (car) {
        driver = car->driver;
        buttons = gLocalPlayers[i]->driver->buttons;
        lastButtons = gLocalPlayers[i]->driver->lastButtons;
    }

    sound = 0;
    moved = 0;
    if (!gWaitingForController && car && !gWaitingToExitPauseMenu) {
        if (gCurPauseMenu_ActiveMenuID == 0) {
            if (PRESSED(PAD_LEFT)) {
                sound = 1;
            }
            if (PRESSED(PAD_RIGHT)) {
                sound = 2;
            }
            if (gCurPauseMenuSelection == numLines - 1 && !gCurPauseMenuSelStatus && sound) {
                sound = 1;
            }
        }
        if (PRESSED(PAD_UP)) {
            sound = 1;
            moved = 1;
            gCurPauseMenuSelection--;
            if (gCurPauseMenuSelection < 0) {
                gCurPauseMenuSelection = numLines - 1;
            }
            gCurPauseMenuSelStatus = 0;
        } else if (PRESSED(PAD_DOWN)) {
            sound = 1;
            moved = 1;
            gCurPauseMenuSelection++;
            if (gCurPauseMenuSelection >= numLines) {
                gCurPauseMenuSelection = 0;
            }
            gCurPauseMenuSelStatus = 0;
        } else if (PRESSED(PAD_ACCEPT)) {
            if (gCurPauseMenu_ActiveMenuID == 0) {
                sound = 1;
                if (gCurPauseMenuSelection == numLines - 1) {
                    switch (gCurPauseMenuSelStatus) {
                    case 0:
                        gCurPauseMenuSelStatus = 1;
                        break;
                    case 1:
                        gCurPauseMenuSelStatus = 0;
                        break;
                    case 2:
                        gGameStatus = gGlobalsBuffer->replaying ? 11 : 5;
                        break;
                    }
                } else {
                    switch (gCurPauseMenuSelection) {
                    case 0:
                        if (gWaitingForController) {
                            sound = 0;
                        } else {
resume:
                            gWaitingToExitPauseMenu = 1;
                        }
                        break;
                    case 1:
                        gCurPauseMenu_ActiveMenuID = 1;
                        gCurPauseMenuSelection = 0;
                        break;
                    case 2:
                        sound = 0;
                        break;
                    case 3:
                        if (gWaitingForController) {
                            gCurPauseMenuSelStatus = 0;
                            sound = 0;
                        } else {
                            switch (gCurPauseMenuSelStatus) {
                            case 0:
                                gCurPauseMenuSelStatus = 1;
                                break;
                            case 1:
                                gCurPauseMenuSelStatus = 0;
                                break;
                            case 2:
                                if (gFEData.championship) {
replay:
                                    gDoReplay = 1;
                                    gGameStatus = 5;
                                } else {
                                    gDoRestart = 1;
                                    gGameStatus = 5;
                                }
                                break;
                            }
                        }
                        break;
                    case 4:
                        switch (gCurPauseMenuSelStatus) {
                        case 0:
                            gCurPauseMenuSelStatus = 1;
                            break;
                        case 1:
                            gCurPauseMenuSelStatus = 0;
                            break;
                        case 2:
                            goto replay;
                        }
                        break;
                    }
                }
            } else if (gCurPauseMenu_ActiveMenuID == 1) {
                switch (gCurPauseMenuSelection) {
                case 0:
                case 1:
                case 2:
                case 3:
                case 4:
                case 5:
                    sound = 0;
                    break;
                case 6:
                    sound = 1;
leave:
                    moved = 1;
                    gCurPauseMenu_ActiveMenuID = 0;
                    gCurPauseMenuSelection = 0;
                    break;
                }
            }
        } else if (PRESSED(0x10) || PRESSED(0x800)) {
            if (!gWaitingForController) {
                sound = 1;
                /*
                 * PROBABLE BUG (release only): When the player pushes Start in the audio menu, the race continues
                 * immediately. This path does not set "moved". Thus the code below does not send the stop command for
                 * the test sound of a volume control.
                 */
                if (!(buttons & 0x800) && gCurPauseMenu_ActiveMenuID == 1) {
                    goto leave;
                } else {
                    goto resume;
                }
            }
        } else if (HELD(PAD_RIGHT) || HELD(PAD_LEFT)) {
            delta = -2;
            if (buttons & PAD_RIGHT) {
                delta = 2;
            }
            if (gCurPauseMenu_ActiveMenuID == 1) {
                travel = -1;
                switch (gCurPauseMenuSelection) {
                case 0:
                    travel = 0x120;
                    player = 1;
                    volume = UAudio_GetSfxVolume();
                    UAudio_SetSfxVolume(volume + delta);
                    break;
                case 1:
                    travel = 0x120;
                    player = 5;
                    volume = UAudio_GetEngineVolume();
                    UAudio_SetEngineVolume(volume + delta);
                    break;
                case 2:
                    travel = 0x120;
                    player = 2;
                    volume = UAudio_GetMusicVolume();
                    UAudio_SetMusicVolume(volume + delta);
                    break;
                case 3:
                    travel = 0x120;
                    player = 4;
                    volume = UAudio_GetAnnouncerVolume();
                    UAudio_SetAnnouncerVolume(volume + delta);
                    break;
                }
                if (travel != -1 && gCurPauseMenuTravelSoundID == -1) {
                    UAudio_AddCockpitSound(travel, player);
                    gCurPauseMenuTravelSoundID = 1;
                }
            }
        } else if (PRESSED(PAD_RIGHT) || PRESSED(PAD_LEFT)) {
            if (buttons & PAD_RIGHT) {
                delta = 1;
            } else {
                delta = -1;
            }
            if (gCurPauseMenu_ActiveMenuID == 1) {
                switch (gCurPauseMenuSelection) {
                case 4:
                    sound = 1;
                    delta += gGlobalsBuffer->voiceFrequency;
                    if (delta > 2) {
                        delta = -1;
                    }
                    if (delta < -1) {
                        delta = 2;
                    }
                    gGlobalsBuffer->voiceFrequency = delta;
                    break;
                case 5:
                    sound = 1;
                    delta += UAudio_GetMode();
                    if (delta > 2) {
                        delta = 2;
                    }
                    if (delta < 0) {
                        delta = 0;
                    }
                    UAudio_SetMode(delta);
                    break;
                }
            } else if (gCurPauseMenu_ActiveMenuID == 0) {
                sound = 1;
                switch (gCurPauseMenuSelection) {
                case 2:
                    delta += driver->hudDetail;
                    if (delta < 0) {
                        delta = 0;
                    } else if (delta > 2) {
                        delta = 2;
                    }
                    driver->hudDetail = delta;
                    ActCar_SaveHudDetail();
                    break;
                default:
                    if (gCurPauseMenuSelStatus > 0) {
                        gCurPauseMenuSelStatus = 3 - gCurPauseMenuSelStatus;
                    } else {
                        sound = 0;
                    }
                    break;
                }
            }
        }
    }

    if (sound && car) {
        UAudio_AddCockpitSound(0x22, -1);
    }
    if (moved && gCurPauseMenuTravelSoundID != -1) {
        UAudio_StopCockpitSound();
        gCurPauseMenuTravelSoundID = -1;
    }
    if (gWaitingToExitPauseMenu) {
        gWaitingToExitPauseMenu = 0;
        gCurPauseMenu_ActiveMenuID = -1;
    }
}
#else
void Hud_DisplayPauseMenu(void)
{
    s32 i;
    s32 j;
    s32 delta;
    s32 volume;
    s32 numLines;
    s32 sound;
    s32 buttons;
    s32 lastButtons;
    CarDriver *driver;
    CarActor *car;
    s32 moved;
    CarActor *other;

    if (gCurPauseMenu_ActiveMenuID < 0) {
        return;
    }
    if (gCurPauseMenu_ActiveMenuID == 1) {
        numLines = 7;
    } else {
        numLines = 6;
        if (gFEData.championship) {
            numLines--;
        }
        if (!gGlobalsBuffer->replaying) {
            numLines--;
        }
        if (!gFEData.championship && gCurPauseMenuSelection == 3 && gCurPauseMenuSelStatus && gWaitingForController) {
            gCurPauseMenuSelStatus = 0;
        }
    }

    car = NULL;
    for (i = 0; i < 2; i++) {
        if (gGamePauser == i && gLocalPlayers[i]) {
            car = gLocalPlayers[i];
            break;
        }
    }
    Hud_DrawPauseMenu(car, numLines);
    if (car) {
        driver = car->driver;
        buttons = gLocalPlayers[i]->driver->buttons;
        lastButtons = gLocalPlayers[i]->driver->lastButtons;
    }

    sound = 0;
    moved = 0;
    if (car && !gWaitingToExitPauseMenu) {
        if (gCurPauseMenu_ActiveMenuID == 0) {
            if (PRESSED(PAD_LEFT)) {
                sound = 1;
            }
            if (PRESSED(PAD_RIGHT)) {
                sound = 2;
            }
            if (gCurPauseMenuSelection == numLines - 1 && !gCurPauseMenuSelStatus && sound) {
                sound = 1;
            }
        }
        if (PRESSED(PAD_UP)) {
            if (gCurPauseMenuSelection == numLines - 1 && gCurPauseMenuSelStatus == 2) {
                gForceFinishingPosition++;
                if (gForceFinishingPosition > gNumCarsInRace) {
                    gForceFinishingPosition = 0;
                }
            } else {
                sound = 1;
                moved = 1;
                gCurPauseMenuSelection--;
                if (gCurPauseMenuSelection < 0) {
                    gCurPauseMenuSelection = numLines - 1;
                }
                gCurPauseMenuSelStatus = 0;
            }
        } else if (PRESSED(PAD_DOWN)) {
            if (gCurPauseMenuSelection == numLines - 1 && gCurPauseMenuSelStatus == 2) {
                gForceFinishingPosition--;
                if (gForceFinishingPosition < 0) {
                    gForceFinishingPosition = gNumCarsInRace;
                }
            } else {
                sound = 1;
                moved = 1;
                gCurPauseMenuSelection++;
                if (gCurPauseMenuSelection >= numLines) {
                    gCurPauseMenuSelection = 0;
                }
                gCurPauseMenuSelStatus = 0;
            }
        } else if (PRESSED(PAD_ACCEPT)) {
            if (gCurPauseMenu_ActiveMenuID == 0) {
                sound = 1;
                if (gCurPauseMenuSelection == numLines - 1) {
                    switch (gCurPauseMenuSelStatus) {
                    case 0:
                        gCurPauseMenuSelStatus = 1;
                        break;
                    case 1:
                        gCurPauseMenuSelStatus = 0;
                        break;
                    case 2:
                        gGameStatus = gGlobalsBuffer->replaying ? 11 : 5;
                        if (gForceFinishingPosition > 0) {
                            for (i = 0; i < gNumCarsInRace; i++) {
                                j = gForceFinishingPosition - 1;
                                if (i != j &&
                                    gCarList[i] == gLocalPlayers[car->driver->number]) {
                                    other = gCarList[j];
                                    gCarList[j] = gCarList[i];
                                    gCarList[i] = other;
                                }
                                j = gForceFinishingPosition;
                                if (j >= gNumCarsInRace) {
                                    j = 0;
                                }
                                if (i != j && gCarList[i] == gLocalPlayers[1 - car->driver->number]) {
                                    other = gCarList[j];
                                    gCarList[j] = gCarList[i];
                                    gCarList[i] = other;
                                }
                            }
                            for (i = 0; i < gNumCarsInRace; i++) {
                                if (i == 0) {
                                    gCarList[i]->finishTime = 73200;
                                } else {
                                    gCarList[i]->finishTime = gCarList[i - 1]->finishTime + 1200;
                                }
                                gFEData.standings[gCarList[i]->selection].place = i + 1;
                                gFEData.standings[gCarList[i]->selection].time = (u32)gCarList[i]->finishTime / 12;
                                gFEData.standings[gCarList[i]->selection].bestLap = 2000 + i * 64;
                            }
                            gGameStatus = 11;
                        }
                        break;
                    }
                } else {
                    switch (gCurPauseMenuSelection) {
                    case 0:
                        if (gWaitingForController) {
                            sound = 0;
                        } else {
resume:
                            gWaitingToExitPauseMenu = 1;
                        }
                        break;
                    case 1:
                        gCurPauseMenu_ActiveMenuID = 1;
                        gCurPauseMenuSelection = 0;
                        break;
                    case 2:
                        sound = 0;
                        break;
                    case 3:
                        if (gWaitingForController) {
                            gCurPauseMenuSelStatus = 0;
                            sound = 0;
                        } else {
                            switch (gCurPauseMenuSelStatus) {
                            case 0:
                                gCurPauseMenuSelStatus = 1;
                                break;
                            case 1:
                                gCurPauseMenuSelStatus = 0;
                                break;
                            case 2:
                                if (gFEData.championship) {
replay:
                                    gDoReplay = 1;
                                    gGameStatus = 5;
                                } else {
                                    gDoRestart = 1;
                                    gGameStatus = 5;
                                }
                                break;
                            }
                        }
                        break;
                    case 4:
                        switch (gCurPauseMenuSelStatus) {
                        case 0:
                            gCurPauseMenuSelStatus = 1;
                            break;
                        case 1:
                            gCurPauseMenuSelStatus = 0;
                            break;
                        case 2:
                            goto replay;
                        }
                        break;
                    }
                }
            } else if (gCurPauseMenu_ActiveMenuID == 1) {
                switch (gCurPauseMenuSelection) {
                case 0:
                case 1:
                case 2:
                case 3:
                case 4:
                case 5:
                    sound = 0;
                    break;
                case 6:
                    sound = 1;
leave:
                    moved = 1;
                    gCurPauseMenu_ActiveMenuID = 0;
                    gCurPauseMenuSelection = 0;
                    break;
                }
            }
        } else if (PRESSED(0x10) || PRESSED(0x800)) {
            if (!gWaitingForController) {
                sound = 1;
                if (gCurPauseMenu_ActiveMenuID == 1) {
                    goto leave;
                } else {
                    goto resume;
                }
            }
        } else if (HELD(PAD_RIGHT) || HELD(PAD_LEFT)) {
            delta = -2;
            if (buttons & PAD_RIGHT) {
                delta = 2;
            }
            if (gCurPauseMenu_ActiveMenuID == 1) {
                switch (gCurPauseMenuSelection) {
                case 0:
                    volume = UAudio_GetSfxVolume();
                    UAudio_SetSfxVolume(volume + delta);
                    break;
                case 1:
                    volume = UAudio_GetEngineVolume();
                    UAudio_SetEngineVolume(volume + delta);
                    break;
                case 2:
                    volume = UAudio_GetMusicVolume();
                    UAudio_SetMusicVolume(volume + delta);
                    break;
                case 3:
                    volume = UAudio_GetAnnouncerVolume();
                    UAudio_SetAnnouncerVolume(volume + delta);
                    break;
                }
            }
        } else if (PRESSED(PAD_RIGHT) || PRESSED(PAD_LEFT)) {
            if (buttons & PAD_RIGHT) {
                delta = 1;
            } else {
                delta = -1;
            }
            if (gCurPauseMenu_ActiveMenuID == 1) {
                switch (gCurPauseMenuSelection) {
                case 4:
                    sound = 1;
                    delta += gGlobalsBuffer->voiceFrequency;
                    if (delta > 2) {
                        delta = -1;
                    }
                    if (delta < -1) {
                        delta = 2;
                    }
                    gGlobalsBuffer->voiceFrequency = delta;
                    break;
                case 5:
                    sound = 1;
                    delta += UAudio_GetMode();
                    if (delta > 2) {
                        delta = 2;
                    }
                    if (delta < 0) {
                        delta = 0;
                    }
                    UAudio_SetMode(delta);
                    break;
                }
            } else if (gCurPauseMenu_ActiveMenuID == 0) {
                sound = 1;
                switch (gCurPauseMenuSelection) {
                case 2:
                    delta += driver->hudDetail;
                    if (delta < 0) {
                        delta = 0;
                    } else if (delta > 2) {
                        delta = 2;
                    }
                    driver->hudDetail = delta;
                    break;
                default:
                    if (gCurPauseMenuSelStatus > 0) {
                        gCurPauseMenuSelStatus = 3 - gCurPauseMenuSelStatus;
                    } else {
                        sound = 0;
                    }
                    break;
                }
            }
        }
    }

    if (sound && car) {
        UAudio_AddCockpitSound(0x22, driver->number);
    }
    if (moved && gCurPauseMenuTravelSoundID != -1) {
        UAudio_DelTravelSound(gCurPauseMenuTravelSoundID);
        gCurPauseMenuTravelSoundID = -1;
    }
    if (gWaitingToExitPauseMenu && car && !(buttons & 0x10) && !(buttons & 0x800)) {
        gWaitingToExitPauseMenu = 0;
        gCurPauseMenu_ActiveMenuID = -1;
    }
}
#endif
