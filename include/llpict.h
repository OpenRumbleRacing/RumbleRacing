/*
 * This file declares the data and the functions for pictures. The game draws these pictures on
 * the screen, for example in the menus.
 */

#ifndef LLPICT_H
#define LLPICT_H
#include "types.h"

typedef struct {
    s32 vram;
    s32 psm;
    s32 width;
    s32 height;
    s32 bufferWidth;
    s32 tw;
    s32 th;
    f32 maxU;
    f32 maxV;
} PI_Picture;

void PI_vInitModule(void);
void PI_vCloseModule(void);
void PI_vFreePicture(PI_Picture *picture);

#endif
