/*
 * This file contains the main loop of the game. It runs the front end and the races one after
 * the other, and it does not stop. For each part, it starts the modules, loads the track, runs
 * the loop, and then stops the modules. In each frame of a race, it updates the clocks,
 * simulates the race, draws the player views, and controls the pause. Before the first front
 * end, it examines the memory card and shows a message about the saved data. This file also
 * declares many of the global variables that other files use.
 */

#include "types.h"
#include "fe_core.h"
#include "fe_utils.h"
#include "llcon.h"
#include "lldisst.h"
#include "dsregs.h"
#include "lllist.h"
#include "llvmem.h"
#include "uactcar.h"
#include "ucirc.h"
#include "ucolglow.h"
#include "ufont.h"
#include "ulighttrail.h"
#include "umath.h"
#include "urace.h"
#include "ures.h"
#include "utrkinfo.h"
#include "ustar.h"
#include "usunflr.h"
#include "uviewprt.h"
#include "uvupkt.h"
#include "vu0.h"
#include "ucamera.h"
#include "usimpleshad.h"
#include "ps2hw.h"
#include "lltime.h"
#include "utrkmap.h"
#include "clib.h"
#include "sce.h"
#include "lldisp.h"
#include "llinput.h"
#include "llprims.h"
#include "llfileio.h"
#include "llobj.h"
#include "llpict.h"
#include "llvideo.h"
#include "uactbase.h"
#include "uaudio.h"
#include "ucollide.h"
#include "uhudmain.h"
#include "umisc.h"
#include "uobject.h"
#include "uobject3d.h"
#include "uparticl.h"
#include "upowerup.h"
#include "usfx.h"
#include "ushadow.h"
#include "uvehicle.h"

extern s64 gTheHiResGameTickCounter;
extern s64 gTheHiResSimuTickCounter;

extern s32 gFrameIndex;

void DS_vSetCurrentBuffer(s32 index);
void VM_vSetCurrentBuffer(s32 index);

extern u8    gOrderedCarResourcesToLoad[8];
extern u8    gInFrontEnd;

s32 Stream_StartLoadingResource(s32 stream, s32 car);

extern u8  gGameStatus;
extern s32 gSimuTick;
extern s32 gGameTick;

extern Variables *gGlobalsBuffer;

void Stream_Progress(void);
s32  Stream_GetLoadingQuotient(void);
void FE_DrawProgressBar(s32 quotient);
s32  Stream_ReturnEOFstate(void);
void RE_vClearCurrentFrameBuffer(s32 a, s32 b);
void RE_vRestoreFieldMode(void);
void PN_vClearGlobalPlayerNameTexture(void);

s32  DL_iGetNumberOfDisplayLists(void);
void Timing_RecordStart(void);
void Timing_RecordEnd(void);
s32  LLVU1_ReadAndResetCollectDataCounter(void);
void ExceptionAlert(void);
int  sprintf(char *out, const char *fmt, ...);

#define COUNTS_PER_FIELD 4920120.0f
#ifdef VERSION_RELEASE
#define DMA_LOW          ((f32)(0.9f * (294912000.0 / 59.94)))
#define DMA_HIGH         ((f32)(0.98f * (294912000.0 / 59.94)))
#else
#define DMA_LOW          (0.8f * COUNTS_PER_FIELD)
#define DMA_HIGH         (0.97f * COUNTS_PER_FIELD)
#endif

extern Camera gLastCamera;
extern char       gMissionName[0x40];
extern char     (*gSpecialInfoBuffer)[80];
extern s32        gSpecialInfoBufferLineNumber;

#ifdef VERSION_RELEASE
#define COCKPIT_PLAYER(player) -1
#define SPY_CAMERA 0
#define DISPLAYS(mask) 1
#define PRESSED(driver, button) ((driver)->buttons & (button) && !((driver)->lastButtons & (button)))
#else
#define COCKPIT_PLAYER(player) (player)
#define SPY_CAMERA (gSpyCameraOn & 2)
#define DISPLAYS(mask) (gDisplayMask & (mask))
#define PRESSED(driver, button) ((driver)->buttons & (button))
#endif

#define TICKS_PER_COUNT  4.0690106e-06f
#define TICKS_PER_FIELD  20.02002f
#define TICKS_PER_SECOND 1200.0f

extern s64          gHiResGameTickCounterAtStart;
extern s64          gHiResSimuTickCounterLastFrame;
extern s32          gGameTickLastFrameDuration;
extern s32          gSimuTickLastFrameDuration;
extern s32          gMemoSimuTickLastFrameDuration;
extern s32          gMemoSimuTick;
extern s32          gGameTimeout;
extern s32          gTimeBeforeEnd;
extern s32          gRaceResultsSimTimeout;
extern s32          gNbLoadedActors;
extern s32          gNb1PlayerOnlyActors;
extern s32          gNbActiveColliders;
extern s32          gNb1PlayerOnlyParticleFountain;
extern s32          gNbParticleFountain;
extern s32          gNb1PlayerOnlyParticleInfo;
extern s32          gNbParticleInfo;
extern s32          gNb1PlayerOnlyStaticActor;
extern s32          gNbStaticActor;
extern Camera      *xpMirrorCameras[2];
extern s32          gNumPlayerView;
extern s32          gNumPlayers;
extern s32          gNumCarsInRace;
extern s32          gNewEasterEggFlags;
extern s32          gSaveEasterEggFlags;
extern s32          gSimuFrameIndex;
extern s32          gForceSlowMotion;
extern s32          doRenderingThisFrame;
extern s32          gSkipSimulation;
extern u8           gSlowMotionOn;
extern u8           gFastForwardOn;
extern s32          gSequenceCounters[8];
extern s32          gPrimitiveCounters[8];
extern u8           gCurReplayMenuSelStatus;
extern u8           gCurReplayMenuSelection;
extern s32          gPauseMenu_SaveLastPadValues[2];
extern u8           gWaitingToExitPauseMenu;
extern s8           gCurPauseMenuTravelSoundID;
extern s8           gCurPauseMenuSelStatus;
extern s8           gCurPauseMenuSelection;
extern s8           gCurPauseMenu_ActiveMenuID;
extern s8           gGamePauser;
extern u8           gOutOfReplayBuffer;
extern u8           gWaitingForController;
extern u8           gDoRestart;
extern u8           gDoReplay;
extern u8           gDrawingBackView[2];
extern u8           gDrawingMirror[2];
extern u8           gSplitScreen;
extern u8           gSkipSecondViewPort;
extern CarActor    *gCarList[8];
extern CarActor    *gLocalPlayers[2];
extern s32          gPrevEndStatus;
extern u8           gShowIntro;
extern char        *stringOut;
#ifdef VERSION_RELEASE
extern char        *gTextChecking;
extern char        *gTextNoCard;
extern char        *gTextUnformatted;
extern char        *gTextNoSpace;
extern char        *gTextLoaded;
extern char        *gTextNotFound;
extern char        *gTextCorrupt;
extern char        *gTextContinue;
extern char        *gTextRetry;
extern char        *gEnglishChecking;
extern char        *gEnglishNoCard;
extern char        *gEnglishUnformatted;
extern char        *gEnglishNoSpace;
extern char        *gEnglishLoaded;
extern char        *gEnglishNotFound;
extern char        *gEnglishCorrupt;
extern char        *gEnglishContinue;
extern char        *gEnglishRetry;
extern char        *gStateFileName;
extern char        *currentMess;
extern void        *gStateFile;
extern s32          gStateFileSize;
extern u32          gCpuLoadMonitoring[20];
#endif

extern CameraTarget        gCameraTarget[];
extern Camera             *gpPlayerCamera[2];
extern UserKeys            gUserKeysArray[2];
extern u8                  gSpyCameraOn;
extern void               *gCurBackgroundPic;
extern s16                 gOdev;
extern u32                 gDisplayMask;
extern GlowDefList         gGlowDefsThisFrame;
extern GlowDefList        *gCurrentGlowDefsThisFrame;
extern f32                *FA_spCurrentFadeMgr_g;
extern VA_MemoryMgr        VA_gsVMemoryMgr;
extern VA_MemoryMgr        VA_gspZMemoryMgr[2];

s32 printf(const char *format, ...);
void *Mem_cpy(void *dst, const void *src, s32 size);
void *PI_spDecodePictureAndLoadIntoVRAM(void *file, s32 size);
void NL_vHandleNoLoadingGameLoop(void (*init)(void *arg), void (*close)(void *arg), u8 (*loop)(void *arg), void *arg);
void *Camera_SelectCamera(void *camera);
void Camera_SetViewport(f32 x, f32 y, f32 w, f32 h, Camera *camera, s32 update);
void Camera_SetYawPitchRoll(Camera *camera, s32 update, f32 yaw, f32 pitch, f32 roll);
char *FE_FindTrack(void);
void FE_PrepData(void);
void FE_FrontEndLoop(void);
void FE_SwapAllBuffers(void);
void FE_PresentIntro(void);
void FE_InitLoadingScreen(void);
u8 FE_SetupBackground(s32 id);
void FE_RenderBackground(s32 depth);
void FE_ClearScreen(f32 r, f32 g, f32 b);
void FE_GrabInputs(void);
void FE_ReleaseInputs(void);
u8 FE_CheckInput(s32 buttons, s32 player, s32 repeat);
void FE_SetFontGlow(f32 glow);
void FE_SetFontDropShadow(f32 distance, f32 opacity);
void FE_DrawString(s32 r, s32 g, s32 b, const char *str, s32 x, s32 y, s32 justify);
s32 FE_DrawStringBox(s32 r, s32 g, s32 b, const char *str, s32 x0, s32 y0, s32 x1, s32 y1, s32 justify);
s32 FE_MemCardUpdateStatus(void);
void FE_MemCardHandleOperations(s32 active);
void PR_vSetCurrentViewportFromCamera(void *camera);
void FO_vSetCurrentViewportFromCamera(void *camera);
void VM_vSetCurrentViewportAssociatedCamera(Camera *camera);
void VM_vSetViewportMgrAssociatedTrackObject(void *object);
void VM_vPrepareViewportMgr(void);
void VM_vComputeAllViewportsTrackVisibility(void);
void VM_vAddAllActorsToAllViewportsRenderList(void *actors);
void VM_vAddCurrentViewportObjectsToViewportObjectsList(void);
void VM_vAddCurrentViewportObjectsToDisplayList(void);
s32 Replay_PlayBackReplayInput(void);
void Replay_RecordReplayInput(u32 value);
void Replay_FinishReplayRecording(void);
s32 Replay_InitReplay(s32 seed);
void ActStat_SimulateAll(void);
void TK_vAddVisibleTrackToDisplayList(void *visibility, void *camera, void *trackObject);
void SK_vAddAllSkidPacketsToDisplayList(void *visibility, void *camera);
void PN_vBuildPlayerNameTextures(void);
void PN_vReleasPlayerNameFontTextureMemory(void);
void PhysicsTest_MakeTestObjects(void);
void Hud_Draw(s32 viewport);
void Hud_DrawPlayerSeparator(s32 viewport);
void Hud_DisplayReplayMenu(void);
void Hud_DisplayPauseMenu(void);
void Hud_DrawControllerStatus(void);
void HashCol_TestAllCollisions(void);
void SupAct_Simulate(s32 time);
void CtrlFct_Simulate(s32 ticks);
void Variables_UpdateTimer(s32 ticks);
void AR_vUpdate(s32 ticks);
void AR_vAddArrowsToCurrentViewport(s32 player);
void HE_vManageHeatWave(s32 ticks);
s32 Stream_GetAVClip(s32 *clip);
void Stream_StartPossiblePlayBack(void);
void Sfx_RenderAllEffects(VM_Viewport *viewport);
void Sfx_RenderAllEffectsAfterRoadLayers(VM_Viewport *viewport);
void ColGlow_RenderAllGlowInCurrentList(VM_Viewport *viewport);
void FA_vAddFadeSpriteToViewport(s32 arg, f32 opacity);
void BL_vClearFrameBufferAlphaChannel(void);
void BL_vSetupFrameBufferBluring(s32 buffer, s32 arg);
void BL_vRemoveCameraZoneFromBluring(s32 buffer, void *camera);
void BL_vRestoreFrameBufferBluring(s32 buffer, s32 arg);
void SH_vInitModule(s32 arg);
void TG_vInitModule(s32 count);
void VM_vInitModule(s32 a, s32 b, s32 c);
#ifdef VERSION_RELEASE
void Stream_InitModule(const char *name, s32 numBlocks);
#else
void Stream_InitModule(const char *name);
#endif
void Stream_FlushChannel(void);
void Timing_InitModuleFunc(void);
void LLVU0_InitModule(void);
void LLVU1_InitModule(void);
void ColGlow_InitModule(void);
void FA_vInitModule(void);
void Variables_InitModule(void);
void PN_vInitModule(void);
void AR_vInitModule(void);
void HE_vInitModule(void);
void SK_vInitModule(void);
void FE_InitModule(void);
void HashCol_InitModule(void);
void CtrlFct_InitModule(void);
void SupAct_InitModule(void);
void ActStat_InitModule(void);
void Network_InitModule(void);
void FE_CloseModule(void);
void Stream_CloseModule(void);
void Variables_CloseModule(void);
void SK_vCloseModule(void);
void HE_vCloseModule(void);
void AR_vCloseModule(void);
void PN_vCloseModule(void);
void FA_vCloseModule(void);
void ColGlow_CloseModule(void);
void VM_vCloseModule(void);
void TG_vCloseModule(void);
void DS_vCloseModule(void);
void SupAct_CloseModule(void);
void ActStat_CloseModule(void);
void CtrlFct_CloseModule(void);
void HashCol_CloseModule(void);
#ifdef VERSION_RELEASE
void Sfx_PostLoad(void);
void MemCrd_ScanAllSlots(void);
void UAudEE_SendCommandsNow(void);
void UAudio_SetMusicVolume(s32 volume);
void UAudio_SetSfxVolume(s32 volume);
void UAudio_SetAnnouncerVolume(s32 volume);
void UAudio_SetEngineVolume(s32 volume);
void UAudio_SetMode(u32 mode);
void FE_RenderMenuHilite(f32 x, f32 y);
void FE_FillRect(s32 r, s32 g, s32 b, s32 x0, s32 y0, s32 x1, s32 y1, s32 alpha);
#endif

static inline s32 TicksBetween(s64 to, s64 from)
{
    s64 counts = to - from;

    return FloatToInt(0.5f + TICKS_PER_COUNT * (f32)(u32)counts);
}

static inline f32 TicksToSeconds(s32 ticks)
{
    return ticks / TICKS_PER_SECOND;
}

#define CLAMP_FRAME(ticks) ((ticks) < 10 ? 10 : (ticks) > 40 ? 40 : (ticks))

static inline void DS_SetXYOffset(s32 ofx, s32 ofy)
{
    s32 y;
    s16 y0;
    DS_Context *context;
    u16 x0;

    y = (y0 = ofy) & 0xFFFF;
    y += !gOdev << 3;
    x0 = ofx;
    context = DS_gspCurrentDisplayState->contexts;
    context->xyoffset = (s64)x0 | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
    context++;
    context->xyoffset = (s64)x0 | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
}

static inline void DS_SetFirstTex1(s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | ((s64)l << 19 | 0xC) | 0x160;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void DS_SetFrame(s32 base, s64 width, u64 format)
{
    DS_Context *context = DS_gspCurrentDisplayState->contexts;
    s64 frame = (s64)(base >> 5) | (width << 16 | format);

    context[0].frame = frame;
    context[0].changed |= DS_CTX_FRAME;
    context[1].frame = frame;
    context[1].changed |= DS_CTX_FRAME;
}

static inline void VP_WaitForCopy(VP_VUPacketMgr *mgr)
{
    if (mgr->copying) {
        while (!(D_STAT & D_STAT_FROM_SPR)) {
        }
        mgr->copying = 0;
    }
}

static inline void VP_StartFrame(void)
{
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;

    mgr->formatID = 0;
    mgr->startPacket = 1;
    mgr->vuInputSize = 0;
    mgr->vuOutputSize = 0;
    VP_WaitForCopy(mgr);
    mgr->buffer = 0;
    mgr->start = (u128 *)0x70000000;
    mgr->write = mgr->start;
}

static inline void VP_EndFrame(void)
{
    VP_WaitForCopy(VP_spCurrentVUPacketMgr_g);
}

static inline void VM_SetLodDistances(void)
{
    VM_Viewport *viewport = VM_gspCurrentViewportMgr->spCurrent;
    f32 distance;
#ifdef VERSION_RELEASE
    f32 scale;
    f32 load;
    u32 cpu;
#endif
    s32 i;

#ifdef VERSION_RELEASE
    distance = 0.015f * viewport->camera->distance;
    cpu = gCpuLoadMonitoring[0x13];
    if (cpu > 75) {
        if (cpu > 100) {
            cpu = 100;
        }
        scale = 1.0f - 0.024f * (cpu - 75);
    } else {
        scale = 1.0f;
    }
    load = gTimingOfDMAtoVIF1.load;
    if (load > 0.0f) {
        if (load > 1.0f) {
            load = 1.0f;
        }
        load = 1.0f - 0.6f * load;
        if (load < scale) {
            scale = load;
        }
    }
    distance *= scale;
#else
    distance = 0.015f * viewport->camera->distance;
#endif
    viewport->lodDistances[0] = distance;
    viewport->invLodDistance = 1.0f / distance;
    for (i = 1; i < 3; i++) {
        viewport->lodDistances[i] = 2.0f * viewport->lodDistances[i - 1];
    }
}

static inline void VA_InitMemory(void)
{
    s32 zBase;
    s32 zEnd;
    s32 i;

    VA_vMemoryMgrInit(&VA_gsVMemoryMgr, 0x4000, Displ_GetFrameBufferInformation(&zBase, &zEnd));
    for (i = 0; i < 2; i++) {
        VA_vMemoryMgrInit(&VA_gspZMemoryMgr[i], zEnd + 1, zBase);
    }
}

static inline void VA_CloseMemory(void)
{
    s32 i;

    VA_vMemoryMgrClose(&VA_gsVMemoryMgr);
    for (i = 0; i < 2; i++) {
        VA_vMemoryMgrClose(&VA_gspZMemoryMgr[i]);
    }
}

static inline u8 RB_GetViewConfig(void)
{
    return gFEData.stuntChallenge ? 3 : 0;
}

static inline void TM_vUpdateTime(s32 ticks)
{
    TM_spCurrentTrackMapMgr_g->ticks = ticks;
    TM_spCurrentTrackMapMgr_g->time += ticks;
}

#ifdef VERSION_RELEASE
#define TEXT_RETRY gTextRetry
#define TEXT_CONTINUE gTextContinue
#else
#define TEXT_RETRY "Retry"
#define TEXT_CONTINUE "Continue"
#define MSG_CORRUPT "Corrupt Rumble Racing save data was found on Memory card (8MB)(PS2) in MEMORY CARD slot 1. " \
                    "To overwrite the corrupt save data, simply choose to save game data from within Rumble Racing."
#define MSG_CHECKING "Checking for Memory card (8MB)(PS2)..."
#endif

STATIC void RB_vSetGenericViewportStates(Camera *camera)
{
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetTest(0x5180A);
    DS_SetFirstTex1(camera->mipL, camera->mipK);
    DS_SetTex1(camera->mipL, camera->mipK);
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetTest(0x5180B);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void RB_vSetGenericFrameStates(void)
{
    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetFrame(gFrameIndex & 1 ? 0x700 : 0, 8, 0xFF00000001000000);
    DS_SetXYOffset(0x7000, 0x7900);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void RB_vUpdateMirrorCamera(s32 player, s32 viewport)
{
    Mat44 world;
    Actor *actor = gCameraTarget[player].actor;
    Camera *camera;

    VM_vSetCurrentViewport(viewport);
    camera = VM_gspCurrentViewportMgr->spCurrent->camera;
    Mat_Copy(&world, actor->axes);
    world.row[2].x = -world.row[2].x;
    world.row[2].y = -world.row[2].y;
    world.row[2].z = -world.row[2].z;
    {
        Vec4 *position = &world.row[3];

        Vec_AddScaled(position, &world.row[1], position, 0.0f);
    }
    {
        Vec4 *back = &world.row[2];

        Vec_AddScaled(&world.row[3], back, &world.row[3], 0.12f);
    }
    camera->terrain = actor->terrain;
    Mat_Copy(&camera->world, &world);
    Camera_UpdateTransformInfo(camera);
}

STATIC Camera *RB_xpCreateMirrorCamera(void)
{
    Camera *camera = Camera_Create(-1);

    {
        f32 x = 161.0f;
        f32 y = 10.0f;
        f32 h = 70.0f;
        f32 w = 190.0f;

        Camera_SetViewport(x, y, w, h, camera, 0);
    }
    return camera;
}

STATIC void RB_InitResource(void)
{
    s32 i;
    s32 j;

    gResourceContext.stream = -1;
    gResourceContext.car = 0;
    for (i = 0; i < gCarSetup.count; i++) {
        gOrderedCarResourcesToLoad[i] = i;
    }
    for (i = 0; i < gCarSetup.count - 1; i++) {
        for (j = i + 1; j < gCarSetup.count; j++) {
            u8 a = gOrderedCarResourcesToLoad[i];
            u8 b = gOrderedCarResourcesToLoad[j];

            if (gCarSetup.cars[a].stream > gCarSetup.cars[b].stream) {
                gOrderedCarResourcesToLoad[j] = a;
                gOrderedCarResourcesToLoad[i] = b;
            }
        }
    }
}

s32 RB_LoadResource(s32 stream, s32 car)
{
    LoadingResource *loading = &gResourceContext;

    if (loading->stream >= 0) {
        return 0;
    }
    if (!Stream_StartLoadingResource(stream, car)) {
        return 0;
    }
    loading->stream = stream;
    loading->ended = -1;
    loading->begun = -1;
    return 1;
}

STATIC s32 RB_CarResourcesPreloading(void)
{
    if (gInFrontEnd) {
        return 0;
    }
    if (gResourceContext.car >= gCarSetup.count) {
        return 0;
    }
    RB_LoadResource(gCarSetup.cars[gOrderedCarResourcesToLoad[gResourceContext.car]].stream,
                    gResourceContext.car == gCarSetup.count - 1);
    return 1;
}

void RB_vGameLoopReadHiResCounters(void)
{
    gTheHiResSimuTickCounter = TI_sReadCounter(0);
    gTheHiResGameTickCounter = TI_sReadCounter(1);
}

STATIC void RB_vSynchronizeTimers(void)
{
    do {
        RB_vGameLoopReadHiResCounters();
    } while ((f32)TicksBetween(gTheHiResSimuTickCounter, gHiResSimuTickCounterLastFrame) < TICKS_PER_FIELD);
}

STATIC void RB_vGameLoopHandleTime(void)
{
    s32 i;
    s32 j;
    s32 k;
    s32 ticks;

    gSimuTickLastFrameDuration = TicksBetween(gTheHiResSimuTickCounter, gHiResSimuTickCounterLastFrame);
    gSimuTickLastFrameDuration = CLAMP_FRAME(gSimuTickLastFrameDuration);
    gGameTickLastFrameDuration = TicksBetween(gTheHiResSimuTickCounter, gHiResGameTickCounterAtStart);
    gGameTick += gGameTickLastFrameDuration;
    if (!gInFrontEnd) {
        ActCar_GetPlayerInput();
        if (gGamePauser < 0) {
            if (gGameStatus == 4) {
                for (i = 0; i < gNumPlayers; i++) {
                    if (gLocalPlayers[i]) {
                        gLocalPlayers[i]->driver->lastButtons = gLocalPlayers[i]->driver->savedButtons;
                    }
                }
            }
            if (gGlobalsBuffer->replay) {
                if (gSimuTick > 3600) {
                    gFastForwardOn = 0;
                    gSlowMotionOn = 0;
                    gSkipSimulation = 0;
                    doRenderingThisFrame = 1;
                }
                if (!gSkipSimulation) {
                    if (gGameStatus == 4 && gOutOfReplayBuffer == 1
                        && (gNumPlayers <= 0
                            || (gLocalPlayers[0]->driver->buttons && !gLocalPlayers[0]->driver->lastButtons)
                            || (gLocalPlayers[1] && gLocalPlayers[1]->driver->buttons
                                && !gLocalPlayers[1]->driver->lastButtons))) {
                        gOutOfReplayBuffer = 2;
                        gGameStatus = 13;
                        gCurReplayMenuSelection = 0;
                        gCurReplayMenuSelStatus = 0;
                        UAudio_SwitchOffNormalAudio();
                        Input_StopAllVibration();
                        if (gLocalPlayers[0]) {
                            gLocalPlayers[0]->driver->lastButtons = gLocalPlayers[0]->driver->buttons;
                        }
                        if (gLocalPlayers[1]) {
                            gLocalPlayers[1]->driver->lastButtons = gLocalPlayers[1]->driver->buttons;
                        }
#ifdef VERSION_RELEASE
                        ActCar_RestoreFinishTimes();
#else
                        for (j = 0; j < gNumCarsInRace; j++) {
                            FE_Standing *standing = &gFEData.standings[gCarList[j]->selection];

                            gCarList[j]->finishTime = standing->time * 12;
                            gCarList[j]->bestLap = standing->bestLap * 12;
                        }
                        ActCar_UpdateCarList(0);
#endif
                    }
                    ticks = Replay_PlayBackReplayInput();
                    if (ticks >= 0) {
                        while (ticks > gSimuTickLastFrameDuration) {
                            gTheHiResSimuTickCounter = TI_sReadCounter(0);
                            gSimuTickLastFrameDuration =
                                TicksBetween(gTheHiResSimuTickCounter, gHiResSimuTickCounterLastFrame);
                        }
                        gSimuTickLastFrameDuration = ticks;
                    } else if (ticks == -1) {
                        gGameStatus = 11;
#ifdef VERSION_RELEASE
                    } else if (!gOutOfReplayBuffer) {
                        if (gGameStatus != 13) {
                            gOutOfReplayBuffer = 1;
                        } else {
                            gOutOfReplayBuffer = 2;
                        }
                    }
#else
                    } else if (gGameStatus != 13 && !gOutOfReplayBuffer) {
                        gOutOfReplayBuffer = 1;
                    }
#endif
                }
            } else if (gNumPlayers > 0) {
                gSkipSimulation = 0;
                if (gGamePauser < 0) {
                    if (gGlobalsBuffer->raceType == 1) {
                        if (!gLocalPlayers[0]->finishTime || (gNumPlayers > 1 && !gLocalPlayers[1]->finishTime)) {
                            Replay_RecordReplayInput(gSimuTickLastFrameDuration);
                        }
                    } else if (!gCarList[gNumCarsInRace - 1]->finishTime) {
                        Replay_RecordReplayInput(gSimuTickLastFrameDuration);
                    }
                }
            }
        }
    }
    gHiResGameTickCounterAtStart = gTheHiResGameTickCounter;
    gHiResSimuTickCounterLastFrame = gTheHiResSimuTickCounter;
    if (!gSkipSimulation) {
        if (gGamePauser < 0 && gGameStatus == 4) {
            for (k = 0; k < gNumPlayers; k++) {
                if (gLocalPlayers[k]) {
                    gLocalPlayers[k]->driver->savedButtons = gLocalPlayers[k]->driver->buttons;
                }
            }
        }
        gSimuTick += gSimuTickLastFrameDuration;
    }
}

STATIC void RB_vInitModules(char *track, s32 frontEnd)
{
    gSkipSimulation = 0;
    gSlowMotionOn = 0;
    gFastForwardOn = 0;
    gForceSlowMotion = 0;
    gSimuFrameIndex = 0;
#ifndef VERSION_RELEASE
    gSpyCameraOn = 0;
    gNbActiveColliders = 0;
    gNbLoadedActors = 0;
    gNb1PlayerOnlyActors = 0;
    gNb1PlayerOnlyParticleFountain = 0;
    gNbParticleFountain = 0;
    gNb1PlayerOnlyParticleInfo = 0;
    gNbParticleInfo = 0;
    gNb1PlayerOnlyStaticActor = 0;
    gNbStaticActor = 0;
#endif
    doRenderingThisFrame = 1;
    if (frontEnd) {
        Circular_InitModule();
        MF_vInitModule();
        VA_InitMemory();
        FO_vInitModule();
        LLVU0_InitModule();
        LLVU1_InitModule();
        DL_vInitModule();
        DS_vInitModule();
        TG_vInitModule(14);
        PR_vInitModule();
        TI_vInitModule();
        PI_vInitModule();
        Misc_InitModule(ReadCount());
        SH_vInitModule(0);
        VM_vInitModule(2, 2, 0);
        Object3D_InitModule();
        SS_vInitModule();
        Object_InitModule();
        TrkInfo_InitModule();
        ColGlow_InitModule();
        SF_vInitModule(2);
        LT_vInitModule();
        FA_vInitModule();
        Collider_InitModule();
        Sfx_InitModule();
        Resources_InitModule();
#ifdef VERSION_RELEASE
        UAudio_SubInitModule(1);
#else
        UAudio_SubInitModule();
#endif
        Kernel_InitModule();
        ActBase_InitModule();
        Variables_InitModule();
#ifdef VERSION_RELEASE
        Stream_InitModule(track, 0x40);
#else
        Stream_InitModule(track);
#endif
        RB_InitResource();
        Vehicle_InitModule();
        VP_vInitModule();
        ST_vInitModule();
        PN_vInitModule();
        OL_vInitModule();
        AR_vInitModule();
        HE_vInitModule();
        SK_vInitModule();
        FE_InitModule();
        TI_vStartCounter(0);
        TI_vStartCounter(1);
        if (gShowIntro) {
            FE_PresentIntro();
        }
        gHiResSimuTickCounterLastFrame = TI_sReadCounter(0);
        gHiResGameTickCounterAtStart = TI_sReadCounter(1);
    } else {
        Circular_InitModule();
        MF_vInitModule();
        VA_InitMemory();
        FO_vInitModule();
        LLVU0_InitModule();
        LLVU1_InitModule();
        DL_vInitModule();
        DS_vInitModule();
        TI_vInitModule();
        TG_vInitModule(14);
        PR_vInitModule();
        SH_vInitModule(0);
        VM_vInitModule(2, 2, 0);
        TrkInfo_InitModule();
        RB_InitResource();
        Misc_InitModule(Replay_InitReplay(ReadCount()));
        Resources_InitModule();
#ifdef VERSION_RELEASE
        UAudio_SubInitModule(0);
#else
        UAudio_SubInitModule();
#endif
        Kernel_InitModule();
        ActBase_InitModule();
        Object3D_InitModule();
        SS_vInitModule();
        Object_InitModule();
        HashCol_InitModule();
        CtrlFct_InitModule();
        SupAct_InitModule();
        ActStat_InitModule();
        Variables_InitModule();
        gGameStatus = 1;
        gDoReplay = 0;
        gDoRestart = 0;
        gWaitingForController = 0;
        gOutOfReplayBuffer = 0;
        gGameTimeout = 0;
        gCurReplayMenuSelection = 0;
        gCurReplayMenuSelStatus = 0;
        gGamePauser = -1;
        gTimeBeforeEnd = -1;
        gCurPauseMenu_ActiveMenuID = -1;
        gRaceResultsSimTimeout = -1;
        if (gGlobalsBuffer->replay) {
            gGlobalsBuffer->easterEggs = gSaveEasterEggFlags;
        } else {
            gSaveEasterEggFlags = gGlobalsBuffer->easterEggs;
        }
        gGlobalsBuffer->unk_30 = 4;
        Collider_InitModule();
#ifdef VERSION_RELEASE
        Stream_InitModule(track, 8);
#else
        Stream_InitModule(track);
#endif
        Sfx_InitModule();
        StartLine_InitModule();
        ColGlow_InitModule();
        ActCar_InitModule();
        Network_InitModule();
        PowerUp_InitModule();
        AICamera_InitModule();
        Timing_InitModuleFunc();
        LT_vInitModule();
        FA_vInitModule();
        Vehicle_InitModule();
        VP_vInitModule();
        TM_vInitModule();
        ST_vInitModule();
        PN_vInitModule();
        OL_vInitModule();
        AR_vInitModule();
        HE_vInitModule();
        SK_vInitModule();
        SF_vInitModule(2);
        HU_vInitModule();
    }
    if (gGlobalsBuffer->replay || gInFrontEnd) {
        Input_SetVibrationStatus(0, 0);
        Input_SetVibrationStatus(1, 0);
    } else {
        Input_SetVibrationStatus(0, gFEData.vibration[0]);
        Input_SetVibrationStatus(1, gFEData.vibration[1]);
    }
    FE_InitLoadingScreen();
    gShowIntro = 0;
}

STATIC void RB_vCloseModules(s32 frontEnd)
{
    if (frontEnd) {
        FE_CloseModule();
        Collider_CloseModule();
        UAudio_SwitchAudio(0);
        UAudio_UnloadBanks();
        Stream_CloseModule();
        Variables_CloseModule();
        ActBase_CloseModule();
        Kernel_CloseModule();
        Resources_CloseModule();
        Misc_CloseModule();
        SK_vCloseModule();
        HE_vCloseModule();
        AR_vCloseModule();
        OL_vCloseModule();
        PN_vCloseModule();
        ST_vCloseModule();
        VP_vCloseModule();
        Object_CloseModule();
        SS_vCloseModule();
        Object3D_CloseModule();
        Vehicle_CleanupModule();
        Sfx_CloseModule();
        SF_vCloseModule();
        FA_vCloseModule();
        LT_vCloseModule();
        ColGlow_CloseModule();
        TrkInfo_CloseModule();
        PI_vCloseModule();
        VM_vCloseModule();
        SH_vCloseModule();
        PR_vCloseModule();
        TG_vCloseModule();
        TI_vCloseModule();
        DS_vCloseModule();
        DL_vCloseModule();
        VI_vCloseModule();
        FO_vCloseModule();
        VA_CloseMemory();
        MF_vCloseModule();
        Circular_CloseModule();
    } else {
#ifdef VERSION_RELEASE
        HU_vCloseModule();
#else
        HU_vInitModule();
#endif
        Input_StopAllVibration();
        switch (gGameStatus) {
        case 6:
            gGlobalsBuffer->unk_30 = 2;
            break;
        case 14:
            gGlobalsBuffer->unk_30 = 2;
            break;
        case 5:
            gGlobalsBuffer->unk_30 = 3;
            break;
        case 12:
        case 11:
            gGlobalsBuffer->unk_30 = 0;
            break;
        default:
            gGlobalsBuffer->unk_30 = 4;
            break;
        }
        SF_vCloseModule();
        SK_vCloseModule();
        HE_vCloseModule();
        AR_vCloseModule();
        OL_vCloseModule();
        PN_vCloseModule();
        ST_vCloseModule();
        TM_vCloseModule();
        VP_vCloseModule();
        Vehicle_CleanupModule();
        FA_vCloseModule();
        LT_vCloseModule();
        AICamera_CloseModule();
        ColGlow_CloseModule();
        UAudio_SwitchAudio(0);
#ifdef VERSION_RELEASE
        UAudio_RestoreSfxAndEngines();
#endif
        ActBase_CloseModule();
        Kernel_CloseModule();
        Stream_FlushChannel();
        UAudio_UnloadBanks();
        Stream_CloseModule();
        Variables_CloseModule();
        SupAct_CloseModule();
        ActStat_CloseModule();
        CtrlFct_CloseModule();
        HashCol_CloseModule();
        Object_CloseModule();
        SS_vCloseModule();
        Object3D_CloseModule();
        Resources_CloseModule();
        Misc_CloseModule();
        Collider_CloseModule();
        TrkInfo_CloseModule();
        VM_vCloseModule();
        SH_vCloseModule();
        PR_vInitModule();
        TG_vCloseModule();
        TI_vCloseModule();
        DS_vCloseModule();
        DL_vCloseModule();
        FO_vCloseModule();
        VA_CloseMemory();
        MF_vCloseModule();
        Sfx_CloseModule();
        Circular_CloseModule();
    }
}

STATIC void RB_vLoadTrack(void)
{
    Displ_WaitVBL();
    while ((gGameStatus == 2 && RB_CarResourcesPreloading()) || gGameStatus != 4 || !UAudioDMA_IsDownloadDone()) {
        DL_vWaitForEndOfDrawing();
        DL_vClearCurrentBuffer();
        DS_vClearCurrentBuffer();
        PR_vClearCurrentBuffer();
        Input_Update();
        Stream_Progress();
        FE_DrawProgressBar(Stream_GetLoadingQuotient());
        Displ_WaitVBL();
        DL_vDisplayAllDisplayLists();
    }
    while (!Stream_ReturnEOFstate()) {
        Input_Update();
    }
    RE_vClearCurrentFrameBuffer(0, 1);
    RE_vRestoreFieldMode();
    UAudio_SwitchAudio(1);
    gGlobalsBuffer->unk_30 = 1;
    gSimuTick = 0;
    gGameTick = 0;
    Sfx_InitTextures();
    ParticleSystem_InitParticles();
    PN_vClearGlobalPlayerNameTexture();
}

STATIC void RB_vGameLoopHandlePause(void)
{
#ifndef VERSION_RELEASE
    static s32 pad;
#endif
    s32 i;
    s32 j;
    s32 k;

#ifndef VERSION_RELEASE
    pad = Input_ReadControlPad(0);
    if ((pad & 0xF) == 0xF) {
        if (!(gSpyCameraOn & 1)) {
            gSpyCameraOn ^= 2;
            gSpyCameraOn |= 1;
        }
    } else {
        gSpyCameraOn &= ~1;
    }
#endif
    if (gGamePauser >= 0 && gCurPauseMenu_ActiveMenuID < 0 && !gWaitingForController && !gOutOfReplayBuffer
        && gRaceResultsSimTimeout < 72000) {
        gGamePauser = -1;
        gSimuTick = gMemoSimuTick;
        gSimuTickLastFrameDuration = gMemoSimuTickLastFrameDuration;
        UAudio_SwitchAudio(1);
        for (j = 0; j < gNumPlayers; j++) {
            if (gLocalPlayers[j]) {
#ifdef VERSION_RELEASE
                gLocalPlayers[j]->driver->buttons =
                    gPauseMenu_SaveLastPadValues[j] | (gUserKeysArray[gLocalPlayers[j]->driver->number].camera | PAD_START);
                gLocalPlayers[j]->driver->savedButtons |=
                    gUserKeysArray[gLocalPlayers[j]->driver->number].camera | PAD_START;
#else
                gLocalPlayers[j]->driver->buttons = gPauseMenu_SaveLastPadValues[j];
#endif
            }
        }
    } else {
        if (gGameStatus == 4 && gTimeBeforeEnd > 0) {
            gTimeBeforeEnd -= gSimuTickLastFrameDuration;
            if (gTimeBeforeEnd <= 0) {
                gTimeBeforeEnd = -1;
                if (!gNumPlayers) {
                    gGameStatus = 11;
                } else {
                    Input_StopAllVibration();
#ifndef VERSION_RELEASE
                    UAudio_SwitchOffNormalAudio();
#endif
                    gGameStatus = 13;
                    gCurReplayMenuSelStatus = 0;
                    gCurReplayMenuSelection = 1;
                }
            }
        } else if (gGameStatus != 13 && gGamePauser < 0) {
            gGameTimeout += gSimuTickLastFrameDuration;
            if (gGameTimeout > 1452000) {
                ActCar_FinishRace();
                gGameStatus = 5;
            }
        }
        for (i = 0; i < gNumPlayers; i++) {
            if (!scePadGetState(i, 0)) {
                gWaitingForController |= 1 << i;
#ifdef VERSION_RELEASE
                if (gGamePauser < 0 && gGameStatus != 13) {
                    goto pause;
                }
#else
                if (gGamePauser < 0) {
                    if (gNumPlayers == 2) {
                        i = 1 - i;
                    }
                    goto pause;
                }
#endif
            } else {
                gWaitingForController &= ~(1 << i);
            }
        }
        if (gGameStatus == 4 && gGamePauser < 0) {
            if (!gNumPlayers) {
                if (Input_ReadControlPad(0) || Input_ReadControlPad(1)) {
                    UAudio_AddCockpitSound(0x22, COCKPIT_PLAYER(0));
                    gGameStatus = 5;
                }
            } else {
                for (i = 0; i < gNumPlayers; i++) {
                    if (gLocalPlayers[i] && PRESSED(gLocalPlayers[i]->driver, PAD_START)) {
pause:
                        Input_StopAllVibration();
                        UAudio_SwitchOffNormalAudio();
                        gGamePauser = gLocalPlayers[i]->driver->number;
                        gCurPauseMenuTravelSoundID = -1;
                        gCurPauseMenu_ActiveMenuID = 0;
                        gCurPauseMenuSelection = 0;
                        gCurPauseMenuSelStatus = 0;
                        gWaitingToExitPauseMenu = 0;
                        for (k = 0; k < gNumPlayers; k++) {
                            if (gLocalPlayers[k]) {
                                gPauseMenu_SaveLastPadValues[k] = gLocalPlayers[k]->driver->buttons;
                            }
                        }
                        gMemoSimuTick = gSimuTick;
                        gMemoSimuTickLastFrameDuration = gSimuTickLastFrameDuration;
                        if (!gWaitingForController) {
                            UAudio_AddCockpitSound(0x22, COCKPIT_PLAYER(gLocalPlayers[i]->driver->number));
                        }
                        break;
                    }
                }
            }
        }
    }
    if (gGlobalsBuffer->replay) {
        gGlobalsBuffer->easterEggs = gNewEasterEggFlags;
    } else {
        gNewEasterEggFlags = gGlobalsBuffer->easterEggs;
    }
    if (gDoRestart) {
        for (i = 0; i < gCarSetup.count; i++) {
            gGlobalsBuffer->replay = 0;
            gFEData.standings[i].bestLap = 0;
            gFEData.standings[i].place = 0;
            gFEData.standings[i].time = 0;
        }
    }
    if (gDoReplay) {
        if (!gGlobalsBuffer->replay) {
            Replay_FinishReplayRecording();
        }
        gGlobalsBuffer->replay = 1;
        gDoRestart = 1;
    }
}

static inline s32 RB_LooksBack(s32 i)
{
    s32 key;

    return gLocalPlayers[i]->driver->buttons & (key = gUserKeysArray[i].lookBack);
}

STATIC void RB_vGameLoopHandleSimulation(void)
{
    f32 dt;
    s32 i;

#ifndef VERSION_RELEASE
    CO_vClearCommandDataOBJCNT();
    CO_vClearCommandDataVURCNT();
#endif
    for (i = 0; i < 2; i++) {
        gDrawingMirror[i] = 0;
        gDrawingBackView[i] = 0;
    }
    gSkipSecondViewPort = 0;
    if (gNumPlayerView == 1 && gFEData.lookBack == 1) {
        gSkipSecondViewPort = 1;
    }
    if (gNumPlayerView == 1) {
        if (!gLocalPlayers[0] || !RB_LooksBack(0)
            || gGlobalsBuffer->replay || gLocalPlayers[0]->finishTime || gGamePauser >= 0) {
            gSkipSecondViewPort = 1;
        }
    }
    dt = TicksToSeconds(gSimuTickLastFrameDuration);
    if (!gSkipSimulation && gGamePauser < 0 && !SPY_CAMERA) {
        gSimuFrameIndex++;
        Variables_UpdateTimer(gSimuTickLastFrameDuration);
        Kernel_AllObjectProcessGenericMail();
        Collider_ProcessAllCollisionPairs(dt);
        AR_vUpdate(gSimuTickLastFrameDuration);
        HE_vManageHeatWave(gSimuTickLastFrameDuration);
        ActCar_SimulateAllCars(gSimuTickLastFrameDuration);
        Kernel_AllActorsCallCmd(6, (void *)gSimuTickLastFrameDuration, NULL);
        Kernel_ExplodeDeadActors();
        TM_vUpdateTime(gSimuTickLastFrameDuration);
        Sfx_SimulateAllEffects(dt);
        ActStat_SimulateAll();
        TrkInfo_UpdateAnimationCounter(gSimuTickLastFrameDuration);
        Stream_GetAVClip(NULL);
        Stream_StartPossiblePlayBack();
    }
    if (!gSkipSimulation && gGamePauser < 0) {
        AICamera_Update(dt);
    }
    if (gNumPlayerView == 1 && !gFEData.lookBack) {
        VM_vSetCurrentViewport(1);
        VM_gspCurrentViewportMgr->spCurrent->maxDistance2 = 900.0f;
        VM_vSetCurrentViewportAssociatedCamera(gpPlayerCamera[1]);
        RB_vUpdateMirrorCamera(0, 1);
        gDrawingMirror[1] = 1;
    } else {
        for (i = 0; i < gNumPlayers; i++) {
            VM_vSetCurrentViewport(i);
            if (RB_LooksBack(i) && !gGlobalsBuffer->replay
                && !gLocalPlayers[i]->finishTime && gGamePauser < 0) {
                Mem_cpy(xpMirrorCameras[i], gpPlayerCamera[i], sizeof(Camera));
                VM_vSetCurrentViewportAssociatedCamera(xpMirrorCameras[i]);
                RB_vUpdateMirrorCamera(i, i);
                gDrawingBackView[i] = 1;
            } else {
                VM_vSetCurrentViewportAssociatedCamera(gpPlayerCamera[i]);
            }
        }
    }
    VM_vPrepareViewportMgr();
    VM_vComputeAllViewportsTrackVisibility();
    VM_vAddAllActorsToAllViewportsRenderList(Kernel_ReturnActorList());
    if (!gSkipSimulation && gGamePauser < 0 && !SPY_CAMERA) {
        HashCol_TestAllCollisions();
        SupAct_Simulate(gSimuTickLastFrameDuration);
        CtrlFct_Simulate(gSimuTickLastFrameDuration);
    }
#ifdef VERSION_RELEASE
    UAudio_SetMicrophones();
#else
    UAudio_SetMicrophones(gNumPlayerView);
#endif
    UAudio_Cycle();
}

STATIC void RB_vGameLoopHandleRendering(void)
{
    s32 i;
    VM_Viewport *viewport;
    Camera *camera;

    for (i = 0; i < 8; i++) {
        gPrimitiveCounters[i] = 0;
        gSequenceCounters[i] = 0;
    }
    SS_gspCurrentSimpleShadowMgr->frame++;
    TrkInfo_ManageSetSkyLayersAdditionalRotation();
    RB_vSetGenericFrameStates();
    BL_vClearFrameBufferAlphaChannel();
    VP_StartFrame();
    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        if (i == 1 && gSkipSecondViewPort) {
            break;
        }
        viewport = &VM_gspCurrentViewportMgr->viewports[i];
        gCurrentGlowDefsThisFrame = &gGlowDefsThisFrame;
        gCurrentGlowDefsThisFrame->count = 0;
        VM_vSetCurrentViewport(i);
        Camera_SelectCamera(viewport->camera);
        VM_SetLodDistances();
        Camera_SetupTransformation(viewport->camera, NULL);
        DL_vSetCurrentDisplayListOffset(VM_gspCurrentViewportMgr->spCurrent->displayListOffset);
        RB_vSetGenericViewportStates(viewport->camera);
        DL_vSetCurrentDisplayList(0);
        DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
        camera = viewport->camera;
        DS_SetScissor(camera->viewX, camera->viewX + camera->viewW - 1.0f, camera->viewY / 2.0f,
                      camera->viewY / 2.0f + camera->halfViewH - 1.0f);
        FO_vSetCurrentViewportFromCamera(viewport->camera);
        Camera_ClearViewport(viewport->camera);
        if (DISPLAYS(1)) {
            TrkInfo_DisplayPanorama(viewport, viewport->camera);
        }
        if (DISPLAYS(2)) {
            TK_vAddVisibleTrackToDisplayList(&viewport->visibility, viewport->camera,
                                             VM_gspCurrentViewportMgr->trackObject);
        }
        if (DISPLAYS(8)) {
            SK_vAddAllSkidPacketsToDisplayList(&viewport->visibility, viewport->camera);
            Sfx_RenderAllEffects(viewport);
        }
        if (DISPLAYS(4)) {
            VM_vAddCurrentViewportObjectsToViewportObjectsList();
            VM_vAddCurrentViewportObjectsToDisplayList();
        }
        if (DISPLAYS(8)) {
            Sfx_RenderAllEffectsAfterRoadLayers(viewport);
        }
        if (DISPLAYS(0x20)) {
            LT_SetCurrentViewport(i);
            LT_spCurrentLightTrailMgr_g->current->first = NULL;
            TrkInfo_DrawLightGlows(&viewport->visibility);
            LT_vManageAllLightTrails(viewport->camera, gSimuTickLastFrameDuration);
        }
        AR_vAddArrowsToCurrentViewport(gNumPlayerView == 1 ? 0 : i);
        ColGlow_RenderAllGlowInCurrentList(viewport);
        gCurrentGlowDefsThisFrame->count = 0;
        FA_vAddFadeSpriteToViewport(1, *FA_spCurrentFadeMgr_g);
        if (gSimuTick > 120 && !gDrawingMirror[i]) {
            DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
            DL_vSetDisplayListPosition(DL_LAST, 0.0f);
            PR_vSetCurrentViewportFromCamera(viewport->camera);
            FO_vSetCurrentViewportFromCamera(viewport->camera);
            HU_vManageViewport(i, gSimuTickLastFrameDuration);
            Hud_Draw(i);
        }
        BL_vSetupFrameBufferBluring(gFrameIndex & 1, 1);
        Hud_DrawPlayerSeparator(i);
        LT_SetCurrentViewport(i);
        LT_vRenderAllLightTrails(viewport->camera);
        ColGlow_RenderAllGlowInCurrentList(viewport);
        if (gDrawingMirror[i]) {
            BL_vRemoveCameraZoneFromBluring(gFrameIndex & 1, gpPlayerCamera[i]);
        }
        BL_vRestoreFrameBufferBluring(gFrameIndex & 1, 1);
        if (!gDrawingMirror[i]) {
            gCurrentGlowDefsThisFrame->count = 0;
            SF_vUpdateSunFlare();
            if (DISPLAYS(0x10)) {
                SF_vAddSunFlareToDisplayList();
            }
            ColGlow_RenderAllGlowInCurrentList(viewport);
        }
        if ((i == 0 || gNumPlayerView == 2) && gGamePauser < 0) {
            AICamera_AddBlur(i);
        }
        PR_vSetCurrentViewportFromCamera(viewport->camera);
    }
    VP_EndFrame();
    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetScissor(0.0f, 511.0f, 0.0f, 447.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
    if (gGameStatus == 13) {
        PR_vSetCurrentViewport(0, 0, 512, 448);
        FO_vSetCurrentViewport(0, 0, 512, 448);
        Hud_DisplayReplayMenu();
    } else if (gGamePauser >= 0) {
        PR_vSetCurrentViewport(0, 0, 512, 448);
        FO_vSetCurrentViewport(0, 0, 512, 448);
        Hud_DisplayPauseMenu();
    }
    if (gWaitingForController) {
        Hud_DrawControllerStatus();
    }
    if (gGamePauser < 0) {
        Kernel_PurgeList();
    }
}

STATIC void RB_SwapAllBuffers(void)
{
    DS_vSetCurrentBuffer(gFrameIndex & 1);
    DL_vSetCurrentBuffer(gFrameIndex & 1);
    PR_vSetCurrentBuffer(gFrameIndex & 1);
    VM_vSetCurrentBuffer(gFrameIndex & 1);
}

#ifndef VERSION_RELEASE
#define PRINT_ROW(format, matrix, i)                                                         \
    sprintf(lines[n++], format, *(s32 *)&(matrix).row[i].x, *(s32 *)&(matrix).row[i].y, \
            *(s32 *)&(matrix).row[i].z, *(s32 *)&(matrix).row[i].w)
#endif

STATIC void RB_vGameLoopHandleDisplay(void)
{
#ifndef VERSION_RELEASE
    char lines[25][80];
    s32 n;
#endif
    u32 start;
    u32 now;
    f32 load;
    f32 old;

    DL_vSetCurrentDisplayListOffset(0);
    DL_vSetCurrentDisplayList(DL_iGetNumberOfDisplayLists() - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    FO_vSetCurrentViewport(0, 0, 512, 448);
    PR_vSetCurrentViewport(0, 0, 512, 448);
    DS_SetScissor(0.0f, 511.0f, 0.0f, 223.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
    FO_vAddAllToMainDisplayList();
#ifndef VERSION_RELEASE
    CO_vAddAllToDisplayList();
#endif
    Timing_RecordEnd();
    start = ReadCount();
    DL_vWaitForEndOfDrawing();
#ifndef VERSION_RELEASE
    if (!LLVU1_ReadAndResetCollectDataCounter()) {
        n = 0;
        sprintf(lines[n++], "GIF TAG TRASHING BUG IN %s", gMissionName);
        sprintf(lines[n++], "Please, Get Laurent RIGHT AWAY");
        PRINT_ROW("V2W = { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.world, 0);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.world, 1);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.world, 2);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X } ", gLastCamera.world, 3);
        PRINT_ROW("V2S = { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.screenProjection, 0);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.screenProjection, 1);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.screenProjection, 2);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X } ", gLastCamera.screenProjection, 3);
        PRINT_ROW("V2C = { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.clipProjection, 0);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.clipProjection, 1);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.clipProjection, 2);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X } ", gLastCamera.clipProjection, 3);
        PRINT_ROW("V2GSC={ 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.gsClipProjection, 0);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.gsClipProjection, 1);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.gsClipProjection, 2);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X } ", gLastCamera.gsClipProjection, 3);
        PRINT_ROW("V2WC= { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.wClipProjection, 0);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.wClipProjection, 1);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X },", gLastCamera.wClipProjection, 2);
        PRINT_ROW("      { 0x%08X, 0x%08X, 0x%08X, 0x%08X } ", gLastCamera.wClipProjection, 3);
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = n;
        ExceptionAlert();
    }
#endif
    Displ_SwapScreens();
    Timing_RecordStart();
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
    if (gTimingOfDMAtoVIF1.dmaTime > DMA_LOW) {
        load = (gTimingOfDMAtoVIF1.dmaTime - DMA_LOW) / (DMA_HIGH - DMA_LOW);
    } else {
        load = 0.0f;
    }
    load *= load;
    if (load > 1.25f) {
        load = 1.25f;
    }
    old = gTimingOfDMAtoVIF1.load;
    if (load > old) {
        gTimingOfDMAtoVIF1.load = old + 0.5f * (load - old);
    } else {
        load = 0.01f * (old - load);
        if (load < 0.002f) {
            load = 0.002f;
        }
        if (old < load) {
            gTimingOfDMAtoVIF1.load = 0.0f;
        } else {
            gTimingOfDMAtoVIF1.load = old - load;
        }
    }
    SF_vDownloadZBufferData();
#ifndef VERSION_RELEASE
    gLastCamera = *VM_gspCurrentViewportMgr->viewports[0].camera;
#endif
    DL_vDisplayAllDisplayLists();
}

#ifndef VERSION_RELEASE
STATIC void RB_vGameLoopHandleConsole(void)
{
    CO_vManage();
}

#endif
STATIC void RB_vRunMainLoop(void)
{
    Vec4 position;
    s32 i;
    s32 j;
    s32 k;
    s32 m;

    if (gSplitScreen) {
        gNumPlayerView = 2;
    } else {
        gNumPlayerView = 1;
    }
    Displ_WaitVBL();
    for (i = 0; i < VM_gspCurrentViewportMgr->numUsed; i++) {
        DL_vSetCurrentDisplayListOffset(VM_gspCurrentViewportMgr->viewports[i].displayListOffset);
        DL_vSetCurrentDisplayList(0);
        DL_vSetDisplayListOrdering(1);
    }
    for (j = 0; j < VM_gspCurrentViewportMgr->numUsed; j++) {
        DL_vSetCurrentDisplayListOffset(VM_gspCurrentViewportMgr->viewports[j].displayListOffset);
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListOrdering(4);
    }
    TI_vStartCounter(0);
    TI_vStartCounter(1);
    gHiResSimuTickCounterLastFrame = TI_sReadCounter(0);
    gHiResGameTickCounterAtStart = TI_sReadCounter(1);
    TrkInfo_ComputeTrackSkyCenter();
    ST_vGenerateStars(gSplitScreen ? 1 : 0);
    VM_vSetViewportMgrAssociatedTrackObject(TrkInfo_ReturnTrackMesh());
    ActCar_PlaceCars();
#ifdef VERSION_RELEASE
    Sfx_PostLoad();
#endif
    TM_vBuildTrackMapDataFromNetwork();
    PN_vBuildPlayerNameTextures();
    PN_vReleasPlayerNameFontTextureMemory();
    TM_spCurrentTrackMapMgr_g->numViews = gNumPlayerView;
    if (gNumPlayerView == 1 && gFEData.lookBack == 1) {
        VM_vSetNumberOfUsedViewports(1);
    }
    TrkInfo_CurvePos(0, &position);
    position.y += 0.2f;
    position.z += 2.5f;
    for (k = 0; k < gNumPlayerView; k++) {
        s32 h;

        gpPlayerCamera[k] = Camera_Create(k);
        VM_vSetCurrentViewport(k);
        Camera_SetPosition(gpPlayerCamera[k], &position, 0);
        h = 448 / gNumPlayerView;
        Camera_SetViewport(0.0f, h * k, 512.0f, h, gpPlayerCamera[k], 0);
        Camera_SetYawPitchRoll(gpPlayerCamera[k], 1, PI, 0.0f, 0.0f);
        TrkInfo_GetTerrainInfoFunc(&gpPlayerCamera[k]->terrain, &position, NULL, "Rumble.c", 3797);
        VM_vSetCurrentViewportAssociatedCamera(gpPlayerCamera[k]);
    }
    if (gNumPlayerView == 1 && !gFEData.lookBack) {
        gpPlayerCamera[1] = RB_xpCreateMirrorCamera();
        VM_vSetCurrentViewport(1);
        Camera_SetPosition(gpPlayerCamera[1], &position, 0);
        VM_vSetCurrentViewportAssociatedCamera(gpPlayerCamera[1]);
    }
    for (i = 0; i < gNumPlayers; i++) {
        xpMirrorCameras[i] = RB_xpCreateMirrorCamera();
    }
    PlayerAICameraList_SetupPlayerLists();
    ReplayAICameraList_SetupLists();
    if (gGlobalsBuffer->replay) {
        for (i = 0; i < gNumPlayers; i++) {
            Replay_SetReplayMode(i, 1);
        }
    } else if (gFEData.demo) {
        Replay_SetReplayMode(0, 1);
    } else {
        for (i = 0; i < gNumPlayers; i++) {
            Replay_SetReplayMode(i, 0);
        }
    }
    PhysicsTest_MakeTestObjects();
#ifndef VERSION_RELEASE
    UAudio_SetNumberOfPlayers(gNumPlayerView);
    printf("-----------------------------\n");
    printf("Actors statement\n");
    printf("-----------------------------\n");
    printf("Kind\t\t        1P     2P   Acti Col\n");
    printf("ParticleInfo      %4ld   %4ld           \n", gNbParticleInfo,
           gNbParticleInfo - gNb1PlayerOnlyStaticActor);
    printf("ParticleFountain  %4ld   %4ld           \n", gNbParticleFountain,
           gNbParticleFountain - gNb1PlayerOnlyParticleFountain);
    printf("Static Actor      %4ld   %4ld           \n", gNbStaticActor,
           gNbStaticActor - gNb1PlayerOnlyStaticActor);
    printf("Regula Actor      %4ld   %4ld   %4ld    \n", gNbLoadedActors,
           gNbLoadedActors - gNb1PlayerOnlyActors, gNbActiveColliders);
    printf("-----------------------------\n");
#endif
    if (!gSplitScreen) {
        HU_vSetViewportViewConfig(0, RB_GetViewConfig());
    } else {
        HU_vSetViewportViewConfig(0, (u8)(RB_GetViewConfig() + 1));
        HU_vSetViewportViewConfig(1, (u8)(RB_GetViewConfig() + 2));
    }
    HU_vPostLoadingInit();
    RB_vSynchronizeTimers();
    Timing_RecordStart();
    while (gGameStatus == 4 || gGameStatus == 13) {
        Stream_Progress();
        RB_SwapAllBuffers();
        RB_vGameLoopHandleTime();
        RB_vGameLoopHandleSimulation();
        RB_vGameLoopHandleRendering();
        RB_vGameLoopHandleDisplay();
        RB_vGameLoopHandlePause();
#ifndef VERSION_RELEASE
        RB_vGameLoopHandleConsole();
#endif
    }
#ifdef VERSION_RELEASE
    UAudEE_SendCommandsNow();
#endif
    DL_vWaitForEndOfDrawing();
    for (m = 0; m < gNumPlayers; m++) {
        Camera_Free(xpMirrorCameras[m]);
    }
    RE_vClearCurrentFrameBuffer(1, 0);
}

STATIC void RB_vRunFrontEndLoop(void)
{
    Displ_WaitVBL();
    gHiResSimuTickCounterLastFrame = TI_sReadCounter(0);
    gHiResGameTickCounterAtStart = TI_sReadCounter(1);
#ifndef VERSION_RELEASE
    UAudio_SetNumberOfPlayers(0);
#endif
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListOrdering(1);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListOrdering(4);
    RB_vSynchronizeTimers();
    while (gGameStatus == 4) {
        FE_SwapAllBuffers();
        RB_vSetGenericFrameStates();
        VP_StartFrame();
        RB_vGameLoopHandleTime();
        FE_FrontEndLoop();
        UAudio_Cycle();
#ifndef VERSION_RELEASE
        CO_vManage();
#endif
        VP_EndFrame();
    }
    FE_SwapAllBuffers();
    DL_vWaitForEndOfDrawing();
    Displ_SwapScreens();
}

#ifdef VERSION_RELEASE
#pragma inline_intrinsics on
STATIC void RB_vInitLoadingTexts(s32 language)
{
    gStateFileName = "MC_STATE.LSC";
    gTextChecking = gEnglishChecking;
    gTextNoCard = gEnglishNoCard;
    gTextUnformatted = gEnglishUnformatted;
    gTextNoSpace = gEnglishNoSpace;
    gTextLoaded = gEnglishLoaded;
    gTextNotFound = gEnglishNotFound;
    gTextCorrupt = gEnglishCorrupt;
    gTextContinue = gEnglishContinue;
    gTextRetry = gEnglishRetry;
    strcpy(gMissionName, "FE2.TRK");
}

STATIC void boNoLoadingInitFunc(void *arg)
{
    char name[64];

    VM_vInitModule(2, 2, 0);
    ColGlow_InitModule();
    gCurrentGlowDefsThisFrame = &gGlowDefsThisFrame;
    gFEData.unk_234 = 0;
    FE_InitModule();
    RB_vInitLoadingTexts(0);
    strcpy(name, "\\DATA\\");
    strcat(name, "OPENING\\");
    strcat(name, gStateFileName);
    gStateFile = File_ReadFile(name, &gStateFileSize);
    if (!gStateFile) {
        gCurBackgroundPic = NULL;
    }
    gCurBackgroundPic = PI_spDecodePictureAndLoadIntoVRAM(gStateFile, gStateFileSize);
    stringOut = Circular_MemAllocFunc(300, 2, 16);
    currentMess = gTextChecking;
    gFEData.slot = -1;
    gFEData.scansToWait = 2;
    gFEData.prevOperation = FE_CARD_OP_IDLE;
    gFEData.lastOperation = FE_CARD_OP_IDLE;
    gFEData.operation = FE_CARD_OP_IDLE;
    gFEData.dirState = FE_DIR_NOT_READ;
    pFEndData->saveNow = 0;
    pFEndData->screenVar = 1;
    pFEndData->numSteps = 1;
    MemCrd_ScanAllSlots();
    gSimuTick = 0;
}
#pragma inline_intrinsics reset

STATIC void boNoLoadingCloseFunc(void *arg)
{
    Circular_MemFreeFunc(gStateFile);
    Circular_MemFreeFunc(stringOut);
    FE_SetupBackground(-1);
    ColGlow_CloseModule();
    VM_vCloseModule();
    FE_CloseModule();
}
#else
#pragma inline_intrinsics on
STATIC void boNoLoadingInitFunc(void *arg)
{
    char name[76];
    s32 size;
    void *file;

    VM_vInitModule(2, 2, 0);
    FE_InitModule();
    strcpy(name, "\\DATA\\");
    strcat(name, "OPENING\\");
    strcat(name, "MC_STATE.LSC");
    file = File_ReadFile(name, &size);
    if (!file) {
        gCurBackgroundPic = NULL;
        return;
    }
    gCurBackgroundPic = PI_spDecodePictureAndLoadIntoVRAM(file, size);
    Circular_MemFreeFunc(file);
    gFEData.slot = -1;
    gFEData.scansToWait = 2;
    gFEData.prevOperation = FE_CARD_OP_IDLE;
    gFEData.lastOperation = FE_CARD_OP_IDLE;
    gFEData.operation = FE_CARD_OP_IDLE;
    gFEData.dirState = FE_DIR_NOT_READ;
    pFEndData->saveNow = 0;
    pFEndData->screenVar = 1;
    stringOut = Circular_MemAllocFunc(300, 2, 16);
    gSimuTick = 0;
}
#pragma inline_intrinsics reset

STATIC void boNoLoadingCloseFunc(void *arg)
{
    Circular_MemFreeFunc(stringOut);
    FE_SetupBackground(-1);
    VM_vCloseModule();
    FE_CloseModule();
}
#endif

STATIC void CreateString(char *format, char *out, s32 a, s32 b)
{
    char number[16];
    u32 length = strlen(format);
    s32 i;
    s32 n;
    s32 j;
    char *s;

    out[0] = 0;
    n = 0;
    for (i = 0; i < length; i++) {
        if (format[i] == '$') {
            i++;
            if (format[i] == '1') {
                sprintf(number, "%i", a);
            } else if (format[i] == '2') {
                sprintf(number, "%i", b);
            } else {
                continue;
            }
            s = number;
            for (j = 0; j < strlen(number); j++) {
                out[n++] = *s++;
                out[n] = 0;
            }
        } else {
            out[n++] = format[i];
            out[n] = 0;
        }
    }
}

STATIC void RenderDecision(u8 *selection)
{
    static s32 simpleTimer;
    s32 pulse = simpleTimer * 10 % 512;

    if (pulse > 255) {
        pulse = 511 - pulse;
    }
    if (!*selection) {
#ifdef VERSION_RELEASE
        FE_RenderMenuHilite(182.0f, 294.0f);
#endif
        FE_SetFontGlow(pulse / 256.0f);
#ifdef VERSION_RELEASE
        {
            f32 y = 0.5f, x = 2.0f;

            FE_SetFontDropShadow(x, y);
        }
#else
        {
            f32 x = 2.0f, y = 0.5f;

            FE_SetFontDropShadow(x, y);
        }
#endif
        FE_DrawString(pulse / 2 + 128, pulse / 2 + 128, 60, TEXT_RETRY, 203, 289, 1);
        FE_SetFontDropShadow(0.0f, 0.0f);
        FE_SetFontGlow(0.0f);
        FE_DrawString(130, 130, 130, TEXT_CONTINUE, 304, 289, 1);
    } else {
        FE_DrawString(130, 130, 130, TEXT_RETRY, 203, 289, 1);
#ifdef VERSION_RELEASE
        {
            f32 x = 271.0f, y = 294.0f;

            FE_RenderMenuHilite(x, y);
        }
#endif
        FE_SetFontGlow(pulse / 256.0f);
#ifdef VERSION_RELEASE
        {
            f32 x = 2.0f, y = 0.5f;

            FE_SetFontDropShadow(x, y);
        }
#else
        {
            f32 x;

            FE_SetFontDropShadow(x = 2.0f, 0.5f);
        }
#endif
        FE_DrawString(pulse / 2 + 128, pulse / 2 + 128, 60, TEXT_CONTINUE, 304, 289, 1);
        FE_SetFontDropShadow(0.0f, 0.0f);
        FE_SetFontGlow(0.0f);
    }
    simpleTimer++;
}

#ifdef VERSION_RELEASE
STATIC u8 boNoLoadingLoopFunc(void *arg)
{
    static u8 buttonState = 1;

    gSimuTickLastFrameDuration = CLAMP_FRAME(gSimuTickLastFrameDuration);
    gSimuTick += 20;
    FE_MemCardUpdateStatus();
    if (gSimuTick >= 1950 && currentMess == gTextChecking) {
        if (gFEData.dirState == FE_DIR_READ) {
            FE_MemCardHandleOperations(0);
            if (!pFEndData->screenVar) {
                if (!gFEData.operation) {
                    if (gFEData.prevOperation == FE_CARD_OP_LOAD_FAILED) {
                        currentMess = gTextCorrupt;
                    } else if (gFEData.prevOperation == FE_CARD_OP_LOADED) {
                        if (!pFEndData->numSteps) {
                            gFEData.state = 2;
                        }
                        currentMess = gTextLoaded;
                    }
                }
            } else if (gFEData.operation == FE_CARD_OP_NO_SPACE) {
                CreateString(gTextNoSpace, stringOut, pFEndData->slotInfo->freeClusters - 2, pFEndData->clustersNeeded);
                currentMess = stringOut;
            } else if (gFEData.operation == FE_CARD_OP_SAVE_NOT_FOUND) {
                CreateString(gTextNotFound, stringOut, pFEndData->slotInfo->freeClusters - 2, pFEndData->clustersNeeded);
                currentMess = stringOut;
            } else if (gFEData.operation == FE_CARD_OP_SAVE_FOUND) {
                if (pFEndData->screenVar) {
                    gFEData.operation = FE_CARD_OP_ASK_LOAD;
                    pFEndData->screenVar = 0;
                }
            }
        } else if (gFEData.dirState == FE_DIR_ASK_FORMAT) {
            currentMess = gTextUnformatted;
        } else if (gFEData.dirState == FE_DIR_NOT_READ) {
            CreateString(gTextNoCard, stringOut, pFEndData->clustersNeeded, 0);
            currentMess = stringOut;
        }
    }
    if (pFEndData->numSteps && currentMess != gTextChecking) {
        gFEData.state = 0;
        gFEData.slot = -1;
        gFEData.scansToWait = 2;
        gFEData.prevOperation = FE_CARD_OP_IDLE;
        gFEData.lastOperation = FE_CARD_OP_IDLE;
        gFEData.operation = FE_CARD_OP_IDLE;
        gSimuTick = 0;
        gFEData.dirState = FE_DIR_NOT_READ;
        pFEndData->screenVar = 1;
        pFEndData->numSteps = 0;
        currentMess = gTextChecking;
        MemCrd_ScanAllSlots();
    }
    FE_ClearScreen(0.0f, 0.0f, 0.0f);
    FE_GrabInputs();
    FE_RenderBackground(0x800);
    if (currentMess) {
        FE_SetFontDropShadow(1.0f, 1.0f);
        FO_vSetCurrentSpacingScaleFactor(1.05f);
        FE_DrawStringBox(160, 160, 5, currentMess, 104, 120, 408, 448, 1);
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        FE_SetFontDropShadow(0.0f, 0.0f);
        if (currentMess != gTextChecking) {
            RenderDecision(&buttonState);
            if (FE_CheckInput(PAD_CROSS, -1, 1)) {
                if (buttonState) {
                    UAudio_SendCommand20();
                    return 0;
                }
                gFEData.state = 0;
                gFEData.slot = -1;
                gFEData.scansToWait = 2;
                gFEData.prevOperation = FE_CARD_OP_IDLE;
                gFEData.lastOperation = FE_CARD_OP_IDLE;
                gFEData.operation = FE_CARD_OP_IDLE;
                gSimuTick = 0;
                gFEData.dirState = FE_DIR_NOT_READ;
                pFEndData->screenVar = 1;
                currentMess = gTextChecking;
                UAudio_SetMusicVolume(56);
                UAudio_SetSfxVolume(75);
                UAudio_SetAnnouncerVolume(75);
                UAudio_SetEngineVolume(64);
                UAudio_SetMode(1);
                buttonState = 1;
                UAudio_SendCommand20();
            } else if (FE_CheckInput(PAD_LEFT, -1, 1)) {
                if (buttonState) {
                    buttonState = 0;
                    UAudio_SendCommand20();
                }
            } else if (FE_CheckInput(PAD_RIGHT, -1, 1)) {
                if (!buttonState) {
                    buttonState = 1;
                    UAudio_SendCommand20();
                }
            }
        } else {
            FE_FillRect(0, 0, 0, 20, 390, 300, 430, 0);
        }
    }
    FE_ReleaseInputs();
    return 1;
}
#else
STATIC u8 boNoLoadingLoopFunc(void *arg)
{
    static char *currentMess = MSG_CHECKING;
    static u8 buttonState = 1;

    gSimuTickLastFrameDuration = CLAMP_FRAME(gSimuTickLastFrameDuration);
    gSimuTick += 20;
    FE_MemCardUpdateStatus();
    if (gSimuTick >= 1950 && currentMess == MSG_CHECKING) {
        if (gFEData.dirState == FE_DIR_READ) {
            FE_MemCardHandleOperations(0);
            if (!pFEndData->screenVar) {
                if (!gFEData.operation) {
                    if (gFEData.prevOperation == FE_CARD_OP_LOAD_FAILED) {
                        currentMess = MSG_CORRUPT;
                    } else if (gFEData.prevOperation == FE_CARD_OP_LOADED) {
                        currentMess = "Rumble Racing save data was found on Memory card (8MB)(PS2) in MEMORY CARD "
                                      "slot 1 and successfully loaded. If you continue this data will be used for "
                                      "all statistics and initial settings.";
                        gFEData.state = 2;
                    }
                }
            } else if (gFEData.operation == FE_CARD_OP_NO_SPACE) {
                CreateString("Memory card (8MB)(PS2) in MEMORY CARD slot 1 has $1KB free and not enough space to "
                             "save Rumble Racing data. Rumble Racing requires $2KB to save data. If you continue "
                             "you may not be able to save your game. Continue anyway?",
                             stringOut, pFEndData->slotInfo->freeClusters, pFEndData->clustersNeeded);
                currentMess = stringOut;
            } else if (gFEData.operation == FE_CARD_OP_SAVE_NOT_FOUND) {
                if (gFEData.cardFiles == FE_SAVE_FILE_CORRUPT) {
                    currentMess = MSG_CORRUPT;
                } else {
                    CreateString("Rumble Racing save data was not found on the Memory card (8MB)(PS2) in MEMORY "
                                 "CARD slot 1. Memory card (8MB)(PS2) in MEMORY CARD slot 1 has $1KB free and "
                                 "enough space to save Rumble Racing data. Rumble Racing requires $2KB to save "
                                 "data.",
                                 stringOut, pFEndData->slotInfo->freeClusters, pFEndData->clustersNeeded);
                    currentMess = stringOut;
                }
            } else if (gFEData.operation == FE_CARD_OP_SAVE_FOUND) {
                if (pFEndData->screenVar) {
                    gFEData.operation = FE_CARD_OP_ASK_LOAD;
                    pFEndData->screenVar = 0;
                }
            }
        } else if (gFEData.dirState == FE_DIR_ASK_FORMAT) {
            currentMess = "Memory card (8MB)(PS2) is unformatted and no save game data will be loaded. Continue "
                          "anyway?";
        } else if (gFEData.dirState == FE_DIR_NOT_READ) {
            CreateString("Memory card (8MB)(PS2) is not inserted in MEMORY CARD slot 1. Rumble Racing data cannot "
                         "be saved without a Memory card (8MB)(PS2). If you continue you may not be able to save "
                         "your game. Rumble Racing requires $1KB of free space. Continue anyway?",
                         stringOut, pFEndData->clustersNeeded, 0);
            currentMess = stringOut;
        }
    }
    FE_ClearScreen(0.0f, 0.0f, 0.0f);
    FE_GrabInputs();
    if (currentMess) {
        FE_RenderBackground(0x800);
        FE_SetFontDropShadow(1.0f, 1.0f);
        FO_vSetCurrentSpacingScaleFactor(1.05f);
        FE_DrawStringBox(220, 220, 10, currentMess, 101, 120, 411, 448, 1);
        FO_vSetCurrentSpacingScaleFactor(1.0f);
        FE_SetFontDropShadow(0.0f, 0.0f);
        if (currentMess != MSG_CHECKING) {
            RenderDecision(&buttonState);
            if (FE_CheckInput(PAD_CROSS, 0, 1)) {
                if (buttonState) {
                    return 0;
                }
                gFEData.state = 0;
                gFEData.slot = -1;
                gFEData.scansToWait = 2;
                gFEData.prevOperation = FE_CARD_OP_IDLE;
                gFEData.lastOperation = FE_CARD_OP_IDLE;
                gFEData.operation = FE_CARD_OP_IDLE;
                gSimuTick = 0;
                gFEData.dirState = FE_DIR_NOT_READ;
                pFEndData->screenVar = 1;
                buttonState = 1;
                currentMess = MSG_CHECKING;
            } else if (FE_CheckInput(PAD_LEFT, 0, 1)) {
                if (buttonState) {
                    buttonState = 0;
                }
            } else if (FE_CheckInput(PAD_RIGHT, 0, 1)) {
                if (!buttonState) {
                    buttonState = 1;
                }
            }
        }
    }
    FE_ReleaseInputs();
    return 1;
}
#endif

#pragma inline_intrinsics on
void MA_vMain(s32 argc, char **argv)
{
    NL_vHandleNoLoadingGameLoop(boNoLoadingInitFunc, boNoLoadingCloseFunc, boNoLoadingLoopFunc, NULL);
    for (;;) {
        if (gInFrontEnd) {
            RB_vInitModules(FE_FindTrack(), 1);
            RB_vLoadTrack();
            FE_PrepData();
            RB_vRunFrontEndLoop();
            RB_vCloseModules(1);
            gInFrontEnd = 0;
        } else {
            do {
                RB_vInitModules(FE_FindTrack(), 0);
                RB_vLoadTrack();
                AICamera_PostLoad();
                RB_vRunMainLoop();
                RB_vCloseModules(0);
            } while (gDoRestart);
            gGlobalsBuffer->replay = 0;
            strcpy(gMissionName, "FE2.TRK");
            gInFrontEnd = 1;
        }
        gPrevEndStatus = gGameStatus;
    }
}
#pragma inline_intrinsics reset

GLOBAL(u8 gNameplateColor[0x70]);
GLOBAL(u8 pDriverID[0x3F0]);
GLOBAL(s32 gPrevEndStatus);
GLOBAL(u8 gShowIntro);
GLOBAL(char *stringOut);
GLOBAL(Camera gLastCamera);
GLOBAL(s64 gTheHiResGameTickCounter);
GLOBAL(s64 gTheHiResSimuTickCounter);
GLOBAL(s64 gHiResGameTickCounterAtStart);
GLOBAL(s64 gHiResSimuTickCounterLastFrame);
GLOBAL(s32 gNbLoadedActors);
GLOBAL(s32 gNb1PlayerOnlyActors);
GLOBAL(s32 gNbActiveColliders);
GLOBAL(s32 gNb1PlayerOnlyParticleFountain);
GLOBAL(s32 gNbParticleFountain);
GLOBAL(s32 gNb1PlayerOnlyParticleInfo);
GLOBAL(s32 gNbParticleInfo);
GLOBAL(s32 gNb1PlayerOnlyStaticActor);
GLOBAL(s32 gNbStaticActor);
GLOBAL(Camera *xpMirrorCameras[2]);
GLOBAL(s32 gNumPlayerView);
GLOBAL(s32 gNewEasterEggFlags);
GLOBAL(s32 gSaveEasterEggFlags);
GLOBAL(s32 gSimuFrameIndex);
GLOBAL(s32 gForceSlowMotion);
GLOBAL(s32 doRenderingThisFrame);
GLOBAL(s32 gSkipSimulation);
GLOBAL(u8 gSlowMotionOn);
GLOBAL(u8 gFastForwardOn);
GLOBAL(s32 gSequenceCounters[8]);
GLOBAL(s32 gPrimitiveCounters[8]);
GLOBAL(u8 gCurReplayMenuSelStatus);
GLOBAL(u8 gCurReplayMenuSelection);
GLOBAL(s32 gRaceResultsSimTimeout);
GLOBAL(s32 gPauseMenu_SaveLastPadValues[2]);
GLOBAL(u8 gWaitingToExitPauseMenu);
GLOBAL(s8 gCurPauseMenuTravelSoundID);
GLOBAL(s8 gCurPauseMenuSelStatus);
GLOBAL(s8 gCurPauseMenuSelection);
GLOBAL(s8 gCurPauseMenu_ActiveMenuID);
GLOBAL(s8 gGamePauser);
GLOBAL(LoadingResource gResourceContext);
GLOBAL(u8 gOrderedCarResourcesToLoad[8]);
GLOBAL(CarSetup gCarSetup);
GLOBAL(u8 gOutOfReplayBuffer);
GLOBAL(u8 gWaitingForController);
GLOBAL(u8 gDoRestart);
GLOBAL(u8 gDoReplay);
GLOBAL(u8 gDrawingBackView[2]);
GLOBAL(u8 gDrawingMirror[2]);
GLOBAL(u8 gInFrontEnd);
GLOBAL(u8 gSplitScreen);
GLOBAL(Variables *gGlobalsBuffer);
GLOBAL(u8 gRandomVars[0x4]);
GLOBAL(u8 gTimerVars[0x4]);
GLOBAL(u8 gLocalVars[0x4]);
GLOBAL(s32 gNumPlayers);
GLOBAL(u8 gRPNstrings[0x4]);
GLOBAL(u8 gSndToPlayIndex[0x4]);
GLOBAL(s32 gTimeBeforeEnd);
GLOBAL(u8 gTextToDisplayIndex[0x4]);
GLOBAL(u8 gGameStatus);
GLOBAL(u8 gScanned[0x80]);
GLOBAL(s32 gNumCarsInRace);
GLOBAL(CarActor *gCarList[8]);
GLOBAL(CarActor *gLocalPlayers[2]);
GLOBAL(s32 gGameTimeout);
GLOBAL(s32 gMemoSimuTickLastFrameDuration);
GLOBAL(s32 gMemoSimuTick);
GLOBAL(s32 gSimuTickLastFrameDuration);
GLOBAL(s32 gSimuTick);
GLOBAL(s32 gGameTickLastFrameDuration);
GLOBAL(s32 gGameTick);
GLOBAL(u8 gRaceStats[0xB8]);
GLOBAL(u8 gSkipSecondViewPort);
#ifdef VERSION_RELEASE
GLOBAL(char *gEnglishChecking);
GLOBAL(char *gEnglishNoCard);
GLOBAL(char *gEnglishUnformatted);
GLOBAL(char *gEnglishNoSpace);
GLOBAL(char *gEnglishLoaded);
GLOBAL(char *gEnglishNotFound);
GLOBAL(char *gEnglishCorrupt);
GLOBAL(char *gEnglishContinue);
GLOBAL(char *gEnglishRetry);
GLOBAL(char *gStateFileName);
GLOBAL(char *gTextChecking);
GLOBAL(char *gTextNoCard);
GLOBAL(char *gTextUnformatted);
GLOBAL(char *gTextNoSpace);
GLOBAL(char *gTextLoaded);
GLOBAL(char *gTextNotFound);
GLOBAL(char *gTextCorrupt);
GLOBAL(char *gTextContinue);
GLOBAL(char *gTextRetry);
GLOBAL(char *currentMess);
GLOBAL(void *gStateFile);
GLOBAL(s32 gStateFileSize);
#endif
