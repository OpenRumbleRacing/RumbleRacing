/*
 * This file declares the functions of the main memory heap of the game. Most modules use these
 * functions to get and release memory.
 */

#ifndef UCIRC_H
#define UCIRC_H
#include "types.h"

#ifdef VERSION_RELEASE
#define OBJECT_ALIGN 64
#else
#define OBJECT_ALIGN 16
#endif

void  Circular_CloseModule(void);
void *Circular_MemAllocFunc(s32 size, s32 flags, s32 align);
void  Circular_MemFreeFunc(void *ptr);
void Circular_FinalCleanUp(void);
void Circular_InitOnceAfterBoot(void);
void Circular_InitModule(void);
s32 Circular_ComputeTotalFreeMem(void);
s32 Circular_GetBiggerBlock(void);

#endif
