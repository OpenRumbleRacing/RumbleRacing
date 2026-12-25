/*
 * This file finds the sound data for the track surfaces. One function uses the surface type of
 * a fence, and the other uses the surface type of the ground. The vehicle code uses the data
 * to select a collision sound.
 */

#include "types.h"

typedef struct {
    u8 unk_00[4];
} NoiseInfo;

extern NoiseInfo fenceNoiseLookup[19];
extern NoiseInfo groundNoiseLookup[20];

NoiseInfo *UAudio_LookupFenceNoiseInfo(s32 surface)
{
    if (surface < 0 || surface >= 19u) {
        surface = 0;
    }
    return &fenceNoiseLookup[surface];
}

NoiseInfo *UAudio_LookupGroundNoiseInfo(s32 surface)
{
    if (surface < 0 || surface >= 20u) {
        surface = 0;
    }
    return &groundNoiseLookup[surface];
}

GLOBAL(NoiseInfo fenceNoiseLookup[19]);
GLOBAL(NoiseInfo groundNoiseLookup[20]);
