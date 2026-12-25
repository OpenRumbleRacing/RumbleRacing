/*
 * This file contains the main function of the program. It starts the basic modules, such as
 * memory, files, audio, controllers and memory cards. Then it starts the game. After the game
 * stops, it closes the modules in the opposite sequence.
 */

#include "types.h"
#include "llmem.h"
#include "lldisp.h"
#include "llinput.h"
#include "llcon.h"
#include "llfileio.h"
#include "uaudio.h"
#include "ucirc.h"
#include "umath.h"

extern s32 *gGlobalsBuffer;
extern s32 *gLocalVars;
extern s32 *gTimerVars;
extern s32 *gRandomVars;
extern u8   gInFrontEnd;
extern u8   gFEData[0x5100];
extern u64  gMissionName[8];

void *Mem_AllocFunc(s32 size, s32 align);
void  ExceptionPatch(void);
void  ExceptionRemove(void);
void  Replay_InitModule(void);
void  SifMgr_InitModule(void);
void  SifMgr_CloseModule(void);
void  MemCrd_InitModule(void);
void  MemCrd_CloseModule(void);
void  Displ_InitModule(void);

void MA_vMain(s32 argc, char **argv);
void MA_vOnceClose(void);

STATIC void MA_vOnceInit(s32 argc, char **argv)
{
    s32 i;

#ifndef VERSION_RELEASE
    ExceptionPatch();
#endif
    gGlobalsBuffer = Mem_AllocFunc(21 * sizeof(s32), 16);
    for (i = 0; i < 17; i++) {
        gGlobalsBuffer[i] = 0;
    }
    gLocalVars = Mem_AllocFunc(100 * sizeof(s32), 16);
    gTimerVars = Mem_AllocFunc(32 * sizeof(s32), 16);
    gRandomVars = Mem_AllocFunc(32 * sizeof(s32), 16);
    gInFrontEnd = 1;
    gFEData[0] = 0;
    gMissionName[0] = *(u64 *)"FE2.TRK";
    Replay_InitModule();
    MF_vInitOnce();
    Circular_InitOnceAfterBoot();
    SifMgr_InitModule();
    File_InitOnce();
    UAudio_InitModule();
    Input_InitModule(1);
    MemCrd_InitModule();
    Displ_InitModule();
#ifndef VERSION_RELEASE
    CO_vInitModule();
#endif
}

STATIC void MA_vOnceClose(void)
{
    Mem_FreeFunc(gGlobalsBuffer);
    Mem_FreeFunc(gLocalVars);
    Mem_FreeFunc(gTimerVars);
    Mem_FreeFunc(gRandomVars);
#ifndef VERSION_RELEASE
    CO_vCloseModule();
#endif
    Displ_CloseModule();
    MemCrd_CloseModule();
    Input_CloseModule();
    UAudio_CloseModule();
    SifMgr_CloseModule();
    Circular_FinalCleanUp();
    MF_vCloseOnce();
#ifndef VERSION_RELEASE
    ExceptionRemove();
#endif
}

s32 main(s32 argc, char **argv)
{
    MA_vOnceInit(argc, argv);
    MA_vMain(argc, argv);
    MA_vOnceClose();
    return 0;
}
