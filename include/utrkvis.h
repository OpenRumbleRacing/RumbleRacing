/*
 * This file declares the types and the constants that the game uses to draw the visible
 * sections of the track. It also contains inline functions for texture filters, element colors
 * and draw state batches. The track visibility module uses this file, and UTrkInfo.c uses its
 * inline functions to draw the sky.
 */

#ifndef UTRKVIS_H
#define UTRKVIS_H
#include "types.h"

#include "ucamera.h"
#include "lldisst.h"
#include "llobj.h"
#include "uviewprt.h"
#include "vu0.h"

void OL_vUpdateCounters(OL_Element *element);
void CO_vIncrementCommandDataOBJCNT(u8 row, u8 column);
void OL_vBuildElementEnvironmentMappingMatrices(OL_Element *element, Camera *camera, Mat44 *object, s32 arg,
                                                Mat44 *a, Mat44 *b);

static inline void TK_SetTex1First(s32 mxl, s32 filter, s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | ((s64)l << 19 | (s64)mxl << 2) | (s64)filter;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void TK_SetTex1Second(s32 filter, s32 l, f32 k)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[1].tex1 = (s64)i << 32 | (s64)l << 19 | (s64)filter;
    ds->contexts[1].changed |= DS_CTX_TEX1;
}

static inline void TK_SetTex1(Camera *camera, s32 filter)
{
    TK_SetTex1First(3, filter, camera->mipL, camera->mipK);
    TK_SetTex1Second(filter, camera->mipL, camera->mipK);
}

#define TK_SetNearerTransform(camera)                                                       \
    z = (camera)->toScreen.row[3].z;                                                        \
    (camera)->toScreen.row[3].z = z + 40.0f * (0.0032786886f * (camera)->distance);         \
    DS_SetTransform(DS_TO_SCREEN, &(camera)->toScreen);                                                \
    DS_EnableTransform(DS_TO_SCREEN, 1);                                                               \
    (camera)->toScreen.row[3].z = z

static inline void TK_GetRGB(OL_Element *element, s32 *r, s32 *g, s32 *b)
{
    *r = element->header->color[0];
    *g = element->header->color[1];
    *b = element->header->color[2];
}

static inline void TK_GetAlpha(OL_Element *element, s32 *a, f32 scale)
{
    *a = FloatToInt((f32)(u32)element->header->color[3] * scale);
}

static inline void TK_GetColor(OL_Element *element, Vec4 *color, f32 scale)
{
    TK_GetRGB(element, (s32 *)&color->x, (s32 *)&color->y, (s32 *)&color->z);
    TK_GetAlpha(element, (s32 *)&color->w, scale);
}

static inline void DS_SetUnk4FC(f32 value)
{
    DS_gspCurrentDisplayState->depthOffset = value;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_UNK_4F0;
}

static inline void DS_ReleaseBatch(DS_Batch *batch)
{
    batch->poolMark = -1;
    DS_gspCurrentDisplayState->numUsedBatches--;
}

static inline void DL_AddBatch(DS_Batch *batch)
{
    if (batch->poolMark) {
        DL_vAddDataToDisplayList(batch, batch->poolMark);
    }
}

void TK_vInitTrackVisibility(TK_TrackVisibility *vis);
void TK_vShutTrackVisibility(TK_TrackVisibility *vis);
void TK_vSetCurrentBuffer(TK_TrackVisibility *vis, s32 index);
void TK_vClearTrackVisibility(TK_TrackVisibility *vis);

#endif
