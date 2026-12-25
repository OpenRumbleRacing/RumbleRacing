/*
 * This file runs the main loop of the game. Before the loop, it starts the graphics, memory
 * and font modules. In each frame, the loop reads the controllers, changes the buffers, calls
 * the game function and shows the display lists. When the game function returns zero, the file
 * closes the modules.
 */

#include "types.h"

#include "lldisp.h"
#include "llvmem.h"
#include "ufont.h"
#include "lldisst.h"
#include "llinput.h"
#include "lllist.h"
#include "llprims.h"
#include "llpict.h"
#include "ucirc.h"
#include "umath.h"

extern VA_MemoryMgr VA_gsVMemoryMgr;
extern VA_MemoryMgr VA_gspZMemoryMgr[2];

void DS_vCloseModule(void);
void LLVU1_InitModule(void);
void RE_vClearCurrentFrameBuffer(s32 a, s32 b);
void NL_vInitModules(void);
void NL_vCloseModules(void);

extern s32 gFrameIndex;

void DS_vSetCurrentBuffer(s32 index);

STATIC void NL_vInitModules(void)
{
    s32 zEnd;
    s32 zBase;
    s32 i;

    Circular_InitModule();
    MF_vInitModule();
    VA_vMemoryMgrInit(&VA_gsVMemoryMgr, 0x4000, Displ_GetFrameBufferInformation(&zBase, &zEnd));
    for (i = 0; i < 2; i++) {
        VA_vMemoryMgrInit(&VA_gspZMemoryMgr[i], zEnd + 1, zBase);
    }
    FO_vInitModule();
    LLVU1_InitModule();
    DL_vInitModule();
    DS_vInitModule();
    PR_vInitModule();
    PI_vInitModule();
}

STATIC void NL_vCloseModules(void)
{
    s32 i;

    PI_vCloseModule();
    PR_vCloseModule();
    DS_vCloseModule();
    DL_vCloseModule();
    FO_vCloseModule();
    VA_vMemoryMgrClose(&VA_gsVMemoryMgr);
    for (i = 0; i < 2; i++) {
        VA_vMemoryMgrClose(&VA_gspZMemoryMgr[i]);
    }
    MF_vCloseModule();
    Circular_CloseModule();
}

STATIC void NL_vInit(void)
{
    NL_vInitModules();
    FO_vLoadDefaultFont(0);
    FO_vSetCurrentFont(0);
}

STATIC void NL_vClose(void)
{
    FO_vFreeFontID(0);
    NL_vCloseModules();
}

STATIC void NL_vSwapAllBuffers(void)
{
    DS_vSetCurrentBuffer(gFrameIndex & 1);
    DL_vSetCurrentBuffer(gFrameIndex & 1);
    PR_vSetCurrentBuffer(gFrameIndex & 1);
}

STATIC void NL_vPlayGameLoop(u8 (*loop)(void *arg), void *arg)
{
    for (;;) {
        Input_Update();
        NL_vSwapAllBuffers();
        if (!loop(arg)) {
            break;
        }
        Displ_SwapScreens();
        FO_vAddAllToMainDisplayList();
        DL_vDisplayAllDisplayLists();
    }
}

void NL_vHandleNoLoadingGameLoop(void (*init)(void *arg), void (*close)(void *arg), u8 (*loop)(void *arg),
                                 void *arg)
{
    NL_vInit();
    init(arg);
    NL_vPlayGameLoop(loop, arg);
    RE_vClearCurrentFrameBuffer(1, 1);
    close(arg);
    NL_vClose();
}
