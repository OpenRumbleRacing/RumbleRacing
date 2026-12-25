/*
 * This file declares the data and the functions of the track map. The map shows the position of
 * each car during the race.
 */

#ifndef UTRKMAP_H
#define UTRKMAP_H

#include "types.h"

#include "uactcar.h"
#include "vu0.h"

#define TM_NUM_CORNERS 12

typedef struct {
    Vec4 vertices[TM_NUM_CORNERS];
    Vec4 colors[TM_NUM_CORNERS];
} TM_Line;

typedef struct {
    f32     x;
    f32     y;
    f32     w;
    f32     h;
    s32     index;
    u8      unk_14[0xC];
    TM_Line lines[2];
} TM_Viewport;
ASSERT_SIZE(TM_Viewport, 0x320);

typedef struct {
    AINetwork    *network;
    void       *buffer;
    s32         size;
    s32         numViews;
    TM_Viewport viewports[2];
    s32         ticks;
    s32         time;
    u8          unk_658[8];
    Vec4        min;
    Vec4        max;
    Vec4        extent;
    Vec4        invExtent;
    f32         size3;
    f32         invSize3;
    u8          unk_6A8[8];
    Vec4        start;
    f32         startY;
    f32         startX;
    u8          unk_6C8[8];
} TM_TrackMapMgr;
ASSERT_SIZE(TM_TrackMapMgr, 0x6D0);

extern TM_TrackMapMgr *TM_spCurrentTrackMapMgr_g;

void TM_vInitModule(void);
void TM_vCloseModule(void);
void TM_vBuildTrackMapDataFromNetwork(void);
void TM_vSetViewport(s32 viewport, f32 x, f32 y, f32 w, f32 h);
void TM_vRenderTrackMap(s32 viewport);

#endif
