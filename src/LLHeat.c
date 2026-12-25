/*
 * This file prepares the data for a heat wave effect on the screen. It makes a table of sine
 * values and sets the data for a grid of points. For each frame, it increases two time
 * counters. The file does not draw the effect.
 */

#include "types.h"
#include "umath.h"
#include "umisc.h"
#include "uvupkt.h"

typedef struct {
    VP_DataSequence sequence;
    s32         unk_002C;
    Vec4        vertices[12 * 24];
    VP_Color    colors[12 * 24];
    VP_TexCoord texCoords[12 * 24];
    VP_TexCoord offsets[12][24];
    u8          unk_28B0[0x900];
    f32         sines[60];
    s32 unk_32A0;
    s32 unk_32A4;
} HE_HeatMgr;

extern HE_HeatMgr *HE_spCurrentHeatWaveMgr_s;

STATIC void HE_vBuildTables(void);
STATIC void HE_vInitGridDataSequence(void);

STATIC void HE_vInitGridDataSequence(void)
{
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;
    VP_DataSequence *sequence = &HE_spCurrentHeatWaveMgr_s->sequence;

    VP_SetFormat(mgr, 1, &spVUPacketFormats_g[1]);
    mgr->format->initDataSequence(sequence);
    sequence->count = 24;
    sequence->texCoordSkip = 23;
    sequence->colorSkip = 23;
    sequence->vertexSkip = 23;
    sequence->vertices = HE_spCurrentHeatWaveMgr_s->vertices;
    sequence->colors = HE_spCurrentHeatWaveMgr_s->colors;
    sequence->texCoords = HE_spCurrentHeatWaveMgr_s->texCoords;
}

STATIC void HE_vBuildTables(void)
{
    s32 i, j, k;
    VP_TexCoord *offset;

    for (i = 0; i < 60; i++) {
        HE_spCurrentHeatWaveMgr_s->sines[i] =
            0.01f * MA_fpSinTable_g[FloatToInt(ANGLE_UNITS * (6.2831855f * i / 60.0f)) & 0x3FFF];
    }
    for (j = 0; j < 12; j++) {
        for (k = 0; k < 24; k++) {
            offset = &HE_spCurrentHeatWaveMgr_s->offsets[j][k];
            offset->u = 0.0f;
            offset->v = 0.0f;
        }
    }
}

STATIC void HE_vBuildGrid(void)
{
    s32 i, j;

    for (i = 0; i < 12; i++) {
        for (j = 0; j < 16; j++) {
        }
    }
}

void HE_vInitModule(void)
{
    HE_vBuildGrid();
    HE_vBuildTables();
    HE_vInitGridDataSequence();
    HE_spCurrentHeatWaveMgr_s->unk_32A0 = 0;
    HE_spCurrentHeatWaveMgr_s->unk_32A4 = 0;
}

void HE_vCloseModule(void)
{
}

void HE_vManageHeatWave(s32 ticks)
{
    HE_spCurrentHeatWaveMgr_s->unk_32A0 += ticks;
    HE_spCurrentHeatWaveMgr_s->unk_32A4 += ticks;
}

GLOBAL(HE_HeatMgr *HE_spCurrentHeatWaveMgr_s);
GLOBAL(u8 HE_sHeatWaveMgr_s[0x32B0]);
