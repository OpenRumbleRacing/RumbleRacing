/*
 * This file draws the simple shadow of an object on the track. It finds the track polygons
 * below the object and puts a prepared shadow texture on them. It can turn the texture and
 * change its size to agree with the object. Each object keeps its last shadow packet, thus the
 * game can draw the same shadow again without a new calculation.
 */

#include "types.h"

#include "ucirc.h"
#include "lldisst.h"
#include "lllist.h"
#include "ps2hw.h"
#include "ushadow.h"
#include "ucamera.h"
#include "usimpleshad.h"

typedef struct {
    s32 group;
    s32 x;
    s32 y;
} SS_ShadowTexture;

extern SS_ShadowTexture SS_sShadowTextures[2];

extern s32 gSequenceCounters[8];
extern s32 gPrimitiveCounters[8];

#define SS_MAX_POLYGONS 128

#ifdef __MWERKS__
static inline f32 DivSqrt(f32 a, f32 b)
{
    register f32 r;

    asm volatile {
        rsqrt.s r, a, b
    }
    return r;
}

static inline void SS_BeginShadow(const Vec4 *min, const Vec4 *max, const Vec4 *scale, const Vec4 *position)
{
    asm {
        lqc2 vf9, 0(min)
        lqc2 vf10, 0(max)
        lqc2 vf11, 0(scale)
        lqc2 vf12, 0(position)
    }
}

static inline void SS_ScaleAxes(Vec4 *lengths, Vec4 *out, const Mat44 *m, const Vec4 *size)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(size)
        lqc2 vf10, 0(m)
        vmulx.xyzw vf12, vf10, vf9x
        lqc2 vf11, 0x10(m)
        sqc2 vf12, 0(out)
        vmuly.xyzw vf13, vf11, vf9y
        vmul.xyzw vf15, vf12, vf12
        lqc2 vf10, 0x20(m)
        sqc2 vf13, 0x10(out)
        vmulz.xyzw vf14, vf10, vf9z
        vaddz.x vf15, vf15, vf15z
        vmul.xyzw vf16, vf13, vf13
        vmul.xyzw vf17, vf14, vf14
        sqc2 vf14, 0x20(out)
        vaddx.z vf16, vf16, vf16x
        vaddx.z vf15, vf17, vf17x
        vmr32.y vf15, vf16
        sqc2 vf15, 0(lengths)
        .set reorder
    }
}
#else
static inline void SS_BeginShadow(const Vec4 *min, const Vec4 *max, const Vec4 *scale, const Vec4 *position)
{
    Shadow_Begin(position, scale, max, min);
}

static inline f32 DivSqrt(f32 a, f32 b)
{
    return a / sqrtf(b);
}

static inline void SS_ScaleAxes(Vec4 *lengths, Vec4 *out, const Mat44 *m, const Vec4 *size)
{
    Vec_Scale(&out[0], &m->row[0], size->x);
    Vec_Scale(&out[1], &m->row[1], size->y);
    Vec_Scale(&out[2], &m->row[2], size->z);
    lengths->x = out[0].x * out[0].x + out[0].z * out[0].z;
    lengths->y = out[1].x * out[1].x + out[1].z * out[1].z;
    lengths->z = out[2].x * out[2].x + out[2].z * out[2].z;
    lengths->w = out[0].w * out[0].w;
}
#endif

#define SS_RotateTexCoord(t, cosU, sinU, cosV, sinV) \
    { \
        u = (t)->u - 0.5f; \
        v = (t)->v - 0.5f; \
        (t)->u = 0.5f + (sinU * u + -cosU * v); \
        (t)->v = 0.5f + (cosV * u + sinV * v); \
    }

STATIC void SS_vComputeUVRotationAndScaling(Mat44 *matrix, Vec4 *size, f32 *cosine, f32 *sine, f32 *scaleU, f32 *scaleV,
                                            f32 radius)
{
    Vec4 axes[3];
    Vec4 lengths;
    f32 x;
    f32 y;
    f32 z;
    f32 inverse;

    SS_ScaleAxes(&lengths, axes, matrix, size);
    x = lengths.x;
    y = lengths.y;
    z = lengths.z;
    if (!(x < y) && !(x <= z)) {
        x = DivSqrt(1.0f, x);
        *cosine = axes[0].x * x;
        *sine = axes[0].z * x;
        *scaleV = radius * x;
        *scaleU = DivSqrt(radius, y <= z ? z : y);
    } else if (!(y <= z)) {
        inverse = DivSqrt(1.0f, y);
        *cosine = axes[1].x * inverse;
        *sine = axes[1].z * inverse;
        *scaleV = radius * inverse;
        *scaleU = DivSqrt(radius, x <= z ? z : x);
    } else {
        inverse = DivSqrt(1.0f, z);
        *cosine = axes[2].x * inverse;
        *sine = axes[2].z * inverse;
        *scaleV = radius * inverse;
        *scaleU = DivSqrt(radius, x <= y ? y : x);
    }
}

STATIC void SS_vPrepareAddShadowPolysToDisplayList(SS_ShadowBuffer *buffer, Camera *camera)
{
    TextureID id;
    TX_TextureGroup *group;
    TX_Texture *texture;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;
    s32 textureID;
    s32 alpha;
    s32 x;
    s32 y;
    f32 z;

    Camera_SetTransformationMatrix(camera, NULL);
    switch (buffer->clipping) {
    case OL_SPHERE_INSIDE:
        Camera_SetupTransformation_ToScreen(camera);
        DS_SetNoClip(1);
        break;
    case OL_SPHERE_NEAR:
    case OL_SPHERE_CLIPPED:
        Camera_SetupTransformation_ToScreenToClip(camera);
        DS_SetNoClip(0);
        DS_SetTransform(DS_TO_CLIP, &camera->toClip);
        DS_EnableTransform(DS_TO_CLIP, 1);
        Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
        DS_vSetCameraClippingPlanes(camera);
        DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
        DS_EnableTransform(DS_TO_WCLIP, 1);
        break;
    case OL_SPHERE_OUTSIDE:
        return;
    }
    DS_SetVuProgram(VU_PRELIT);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    z = camera->toScreen.row[3].z;
    camera->toScreen.row[3].z = z + 160.0f * (1.0f / 305.0f * camera->distance);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    camera->toScreen.row[3].z = z;
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    DS_SetZMask(1);
    y = SS_sShadowTextures[buffer->texture].y;
    x = SS_sShadowTextures[buffer->texture].x;
    id.pos.x = x >> 4;
    id.pos.y = y >> 4;
    textureID = id.id;
    group = TG_spGetTextureGroup(SS_sShadowTextures[buffer->texture].group);
    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    alpha = FloatToInt(0.4f * buffer->alpha);
    DS_SetAlpha((s64)(alpha & 0xFF) << 32 | ALPHA_ABCD(2, 0, 2, 1));
    Shadow_SetTex1(camera->mipL, camera->mipK);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void SS_vRestoreAddShadowPolysToDisplayList(void)
{
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void SS_vAddShadowPolysToShadowBuffer(SS_ShadowBuffer *buffer)
{
    s32 color[4];

    buffer->frame = SS_gspCurrentSimpleShadowMgr->frame;
    color[0] = 255;
    color[1] = 255;
    color[2] = 254;
    color[3] = 128;
    buffer->index++;
    if (buffer->index == 2) {
        buffer->index = 0;
    }
    buffer->packetSize = 0;
    buffer->packetSize = VP_iBuildAndAddVUData_TriQuads(buffer->packets[buffer->index], sizeof(buffer->packets[0]) / 16,
                                                        SS_gspCurrentSimpleShadowMgr->polygons,
                                                        SS_gspCurrentSimpleShadowMgr->numPolygons, color);
}

STATIC u8 SS_boBuildShadowMesh(SS_ShadowBuffer *buffer, Camera *camera, Vec4 *position)
{
    Vec4 toCorner;
    Vec4 min;
    Vec4 max;
    TrkCell **cells;
    s32 i;
    s32 j;
    TrkCell *cell;
    TrkPoly *polygon;
    ShadowPolygon *out;
    Vec4 *vertices;
    s32 numCells;

    SS_gspCurrentSimpleShadowMgr->numPolygons = 0;
    cells = SS_gspCurrentSimpleShadowMgr->cells;
    numCells = TrkInfo_GetGridInfo(cells, 80, position, buffer->scaledRadius);
    if (!numCells) {
        return 0;
    }
    SS_gspCurrentSimpleShadowMgr->scale.y = 0.5f / buffer->scaledRadius;
    SS_BeginShadow(&SS_gspCurrentSimpleShadowMgr->minStart, &SS_gspCurrentSimpleShadowMgr->maxStart,
                   &SS_gspCurrentSimpleShadowMgr->scale, position);
    vertices = gpDrivableVertices;
    out = SS_gspCurrentSimpleShadowMgr->polygons;
    for (i = 0; i < numCells; i++) {
        cell = cells[i];
        for (j = 0; j < cell->numPolygons; j++) {
            polygon = &gpDrivablePolygons[cells[i]->indices[j]];
            if (!(polygon->flags & 0x8000)) {
                polygon->flags |= 0x8000;
                if (polygon->surface != TRK_SURFACE_WATER && vertices[polygon->vertices[0]].y <= position->y + buffer->scaledRadius) {
                    if (Shadow_AddPolygon(out, polygon, vertices)) {
                        SS_gspCurrentSimpleShadowMgr->numPolygons++;
#ifndef VERSION_RELEASE
                        if (out->texCoords[0].extra) {
                            gPrimitiveCounters[3] += 2;
                            gSequenceCounters[3] += 2;
                        } else {
                            gPrimitiveCounters[3]++;
                            gSequenceCounters[3]++;
                        }
#endif
                        out++;
                        if (SS_gspCurrentSimpleShadowMgr->numPolygons == SS_MAX_POLYGONS) {
                            goto full;
                        }
                    }
                }
            }
        }
    }
full:
    for (i = 0; i < numCells; i++) {
        cell = cells[i];
        for (j = 0; j < cell->numPolygons; j++) {
            gpDrivablePolygons[cells[i]->indices[j]].flags &= 0x7FFF;
        }
    }
    if (!SS_gspCurrentSimpleShadowMgr->numPolygons) {
        return 0;
    }
    Shadow_End(&max, &min);
    buffer->center.x = 0.5f * (min.x + max.x);
    buffer->center.y = 0.5f * (min.y + max.y);
    buffer->center.z = 0.5f * (min.z + max.z);
    buffer->center.w = 1.0f;
    Vec_SubTo3(&toCorner, &min, &buffer->center);
    buffer->radius = sqrtf(toCorner.x * toCorner.x + toCorner.y * toCorner.y + toCorner.z * toCorner.z);
    return SH_boComputeShadowAlphaRatio(camera, position, &buffer->center, &buffer->alpha, &buffer->clipping,
                                        buffer->radius);
}

STATIC void SS_vRotateAndScaleShadowPolysUVs(f32 cosine, f32 sine, f32 scaleU, f32 scaleV)
{
    ShadowPolygon *polygon;
    f32 u;
    f32 v;
    f32 cosU;
    f32 cosV;
    f32 sinU;
    f32 sinV;
    s32 count;

    polygon = SS_gspCurrentSimpleShadowMgr->polygons;
    count = SS_gspCurrentSimpleShadowMgr->numPolygons;
    cosU = cosine * scaleU;
    sinU = sine * scaleU;
    cosV = cosine * scaleV;
    sinV = sine * scaleV;
    for (; count > 0; count--) {
        SS_RotateTexCoord(&polygon->texCoords[0], cosU, sinU, cosV, sinV);
        SS_RotateTexCoord(&polygon->texCoords[1], cosU, sinU, cosV, sinV);
        SS_RotateTexCoord(&polygon->texCoords[3], cosU, sinU, cosV, sinV);
        if (polygon->texCoords[0].extra) {
            SS_RotateTexCoord(&polygon->texCoords[2], cosU, sinU, cosV, sinV);
        }
        polygon++;
    }
}

void SS_vBuildAndAddShadowToDisplayList(SS_ShadowBuffer *buffer, Camera *camera, Mat44 *matrix, Vec4 *position,
                                        f32 ground)
{
    f32 cosine;
    f32 sine;
    f32 scaleU;
    f32 scaleV;
    u8 visible;

    visible = SS_boBuildShadowMesh(buffer, camera, position);
    if (!buffer->texture) {
        SS_vComputeUVRotationAndScaling(matrix, &buffer->scaledHalfSize, &cosine, &sine, &scaleU, &scaleV, buffer->scaledRadius);
        SS_vRotateAndScaleShadowPolysUVs(cosine, sine, scaleU, scaleV);
    }
    SS_vAddShadowPolysToShadowBuffer(buffer);
    if (visible) {
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        SS_vPrepareAddShadowPolysToDisplayList(buffer, camera);
        DL_vAddDataToDisplayList(buffer->packets[buffer->index], buffer->packetSize);
        SS_vRestoreAddShadowPolysToDisplayList();
    }
}

SS_ShadowBuffer *SS_spCreateSimpleShadowBuffer(void)
{
    SS_ShadowBuffer *buffer = Circular_MemAllocFunc(sizeof(SS_ShadowBuffer), 2, 16);

    if (!buffer) {
        return NULL;
    }
    buffer->index = 0;
    buffer->kind = SHADOW_NONE;
    buffer->packetSize = 0;
    return buffer;
}

void SS_vReleaseSimpleShadowBuffer(void *buffer)
{
    if (buffer) {
        Circular_MemFreeFunc(buffer);
    }
}

void SS_vAddCurrentSimpleShadowBufferDataToDisplay(SS_ShadowBuffer *buffer, Camera *camera, Vec4 *position, f32 ground)
{
    if (buffer->packetSize && SH_boComputeShadowAlphaRatio(camera, position, &buffer->center, &buffer->alpha,
                                                           &buffer->clipping, buffer->radius)) {
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        SS_vPrepareAddShadowPolysToDisplayList(buffer, camera);
        DL_vAddDataToDisplayList(buffer->packets[buffer->index], buffer->packetSize);
        SS_vRestoreAddShadowPolysToDisplayList();
    }
}

void SS_vInitModule(void)
{
    SS_gspCurrentSimpleShadowMgr->polygons = (ShadowPolygon *)0x70000000;
    SS_gspCurrentSimpleShadowMgr->minStart.x = 10000000.0f;
    SS_gspCurrentSimpleShadowMgr->minStart.y = 10000000.0f;
    SS_gspCurrentSimpleShadowMgr->minStart.z = 10000000.0f;
    SS_gspCurrentSimpleShadowMgr->minStart.w = 10000000.0f;
    SS_gspCurrentSimpleShadowMgr->maxStart.x = -10000000.0f;
    SS_gspCurrentSimpleShadowMgr->maxStart.y = -10000000.0f;
    SS_gspCurrentSimpleShadowMgr->maxStart.z = -10000000.0f;
    SS_gspCurrentSimpleShadowMgr->maxStart.w = -10000000.0f;
    SS_gspCurrentSimpleShadowMgr->scale.x = 0.5f;
    SS_gspCurrentSimpleShadowMgr->scale.y = 0.0f;
    SS_gspCurrentSimpleShadowMgr->scale.z = 0.5f;
    SS_gspCurrentSimpleShadowMgr->scale.w = 0.5f;
    SS_gspCurrentSimpleShadowMgr->frame = 0;
}

void SS_vCloseModule(void)
{
}

GLOBAL(SS_SimpleShadowMgr *SS_gspCurrentSimpleShadowMgr);
GLOBAL(SS_ShadowTexture SS_sShadowTextures[2]);
GLOBAL(u8 SS_gsSimpleShadowMgr[0x180]);
