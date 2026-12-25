/*
 * This file declares the function that gives the limits of the frame buffers and the depth
 * buffer in the video memory.
 */

#ifndef LLDISP_H
#define LLDISP_H
#include "types.h"

s32 Displ_GetFrameBufferInformation(s32 *a, s32 *b);
u32 Displ_GetZBuffInfo(void);
s32 Displ_CloseModule(void);
void Displ_SwapScreens(void);
void Displ_WaitVBL(void);

#endif
