/*
 * This file declares the data and the functions of the stars in the night sky. The data contains
 * one packet for the stars that do not change and one list for the stars that change.
 */

#ifndef USTAR_H
#define USTAR_H
#include "types.h"

#include "vu0.h"

typedef struct {
#ifndef VERSION_RELEASE
    u8   unk_00[0x20];
#endif
    Vec4 position;
    f32  sin;
    f32  cos;
    u8   unk_38[4];
    f32  halfSize;
    f32  r, g, b, a;
#ifdef VERSION_RELEASE
    u8   unk_30[0x20];
#endif
    f32  size;
    u8   unk_54[0xC];
    f32  angle;
    u8   unk_64[0xC];
#ifdef VERSION_RELEASE
    u8   unk_70[0x10];
#endif
} ST_Star;
#ifdef VERSION_RELEASE
ASSERT_SIZE(ST_Star, 0x80);
#else
ASSERT_SIZE(ST_Star, 0x70);
#endif

typedef struct {
    s32      count;
    ST_Star *stars;
} ST_StarList;

typedef struct {
    u8         *packet;
    s32         packetSize;
    ST_StarList dynamic;
    ST_Star    *stars;
    u8          enabled;
} ST_StarMgr;
ASSERT_SIZE(ST_StarMgr, 0x18);

extern ST_StarMgr *ST_spCurrentStarMgr_g;

void ST_vInitModule(void);
void ST_vCloseModule(void);
void ST_vGenerateStars(s32 flags);
void ST_vAddStarsToDisplayList(void);

#endif
