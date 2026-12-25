/*
 * This file declares the data and the functions of the sun, its glow and its lens flares. It also
 * declares the area of depth values near the sun. The sun module uses these values to calculate
 * how much of the sun is visible.
 */

#ifndef USUNFLR_H
#define USUNFLR_H
#include "types.h"

#include "vu0.h"

#define SF_ZONE_W 8
#define SF_ZONE_H 5

typedef struct {
    Vec4 innerColor;
    Vec4 outerColor;
    f32  position;
    f32  innerRadius;
    f32  outerRadius;
    f32  angle;
    u8   unk_30[4];
    u8   onTop;
    u8   shape;
    u8   unk_36[0xA];
} SF_Element;
ASSERT_SIZE(SF_Element, 0x40);

typedef struct {
    SF_Element elements[2];
    s32        count;
} SF_SunList;
ASSERT_SIZE(SF_SunList, 0x90);

typedef struct {
    SF_Element elements[6];
    s32        count;
} SF_GlowList;
ASSERT_SIZE(SF_GlowList, 0x190);

typedef struct {
    SF_Element elements[45];
    s32        count;
} SF_FlareList;
ASSERT_SIZE(SF_FlareList, 0xB50);

typedef struct {
    u32 depths[SF_ZONE_H][SF_ZONE_W];
    s32 vram;
    s32 x;
    s32 y;
    s32 w;
    s32 h;
    f32 sunX;
    f32 sunY;
    f32 visible[2];
    u8  isFirst;
    u8  unk_C5[0x3B];
} SF_ZBufferZone;
ASSERT_SIZE(SF_ZBufferZone, 0x100);

typedef struct {
    Vec4          sunPosition;
    Vec4          color;
    Vec4          vertices[200];
    Vec4          colors[200];
    SF_SunList   *sunLists;
    SF_GlowList  *glowLists;
    SF_FlareList *flareLists;
    u8            kind;
    s32           unk_1930;
    f32           strength;
    f32           sunSize[3];
    f32           weightScale;
    s32           numVertices;
    s32           numZones;
    u8            unk_1950[0x30];
    SF_ZBufferZone zones[2];
    u8            enabled;
    u8            unk_1B81[0x3F];
} SF_SunFlareMgr;
ASSERT_SIZE(SF_SunFlareMgr, 0x1BC0);

extern SF_SunFlareMgr *SF_spCurrentSunFlareMgr_g;

void SF_vInitModule(s32 numViewports);
void SF_vCloseModule(void);
void SF_vDownloadZBufferData(void);
void SF_vUpdateSunFlare(void);
void SF_vAddSunFlareToDisplayList(void);

#endif
