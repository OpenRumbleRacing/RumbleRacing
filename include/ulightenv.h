/*
 * This file declares the light environment of an object. It contains the directions and the
 * colors of the lights and the color of the ambient light. The modules that light or draw
 * objects use this data.
 */

#ifndef ULIGHTENV_H
#define ULIGHTENV_H

#include "types.h"

#define LIGHT_AMBIENT 3

typedef struct LightingEnv {
    Vec4 directions[3];
    Vec4 unk_30;
    Mat44 colors;
    Vec4 invScale;
    s8   numLights;
    s8   inWorldSpace;
    u8   unk_92;
    s8   scaled;
    u8   unk_94[0xC];
} LightingEnv;
ASSERT_SIZE(LightingEnv, 0xA0);

extern LightingEnv gDefaultLightEnv;

#endif
