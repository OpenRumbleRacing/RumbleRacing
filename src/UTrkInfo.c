/*
 * This file reads the data of a track and answers questions about the track. It finds the
 * height of the ground at a point, and the fences that a line or a box touches. It also finds
 * the nearest point on the curve of the track. It calculates the light on each object. It
 * draws the sky, the clouds and the glows of the track lights. The cars, the effects and the
 * cameras use these functions.
 */

#include "types.h"
#include "ures.h"
#include "ucirc.h"
#include "lldisst.h"
#include "dsregs.h"
#include "llobj.h"
#include "lltexgrp.h"
#include "ulighttrail.h"
#include "umath.h"
#include "usunflr.h"
#include "ustar.h"
#include "uobject3d.h"
#include "ucolglow.h"
#include "utrkinfo.h"
#include "utrkvis.h"
#include "uviewprt.h"
#include "vu0extra.h"
#include "ulightenv.h"
#include "uobject.h"
#include "ps2hw.h"

typedef struct {
    f32 x, y, z;
    s16 byX;
    u8  segment;
    u8  unk_0F;
} TrkCurvePoint;

typedef struct {
    s32           type;
    s32           size;
    s32           numPoints;
    s32           unk_0C;
    TrkCurvePoint points[1];
} TrkCurve;

typedef struct {
    TrkCurve *curve;
    Resource *track;
    u8        unk_08[4];
    struct TrkGrid *grid;
    u8        numSlices;
    u8        numSkyObjects;
    u8        unk_12[2];
    struct TrkSlice *slices;
    struct TrkSkyObject  *skyObjects;
    u8       *visTable;
} TrkInfo;

extern f32      fSkyLayersAdditionalRotation_s;
extern f32      fSkyLayersAdditionalRotationSpeed_s;
extern f32      fLowerSkyLayerTranslucencyLevel_s;
extern void    *gpTrackMesh;
extern TrkInfo *gpTrack;

struct TrkChunk;
s32  TrkInfo_ParseTrack(struct TrkChunk *chunk, u32 size);

extern s32       gAnimationTickCounter;
extern DS_Batch *spTrkInfo_RestoreEnvironmentStatesBatch_s;
extern DS_Batch *sppClippedEnvironmentStatesBatchBuffer_s[2][2];
extern DS_Batch *sppNonClippedEnvironmentStatesBatchBuffer_s[2][2];
extern DS_Batch *sppClippedRenderingStatesBatchBuffer_s[2][2][9];
extern DS_Batch *sppNonClippedRenderingStatesBatchBuffer_s[2][2][9];

STATIC void TrkInfo_InitStateBatches(void);

extern OL_Object *gpPanoramaMesh;

typedef struct TrkChunk {
    s32 type;
    s32 size;
} TrkChunk;

typedef struct {
    Vec4 position;
    u32  innerColor;
    u32  outerColor;
    u8   shape;
    u8   unk_19[3];
    s32  trail;
} TrkLight;
ASSERT_SIZE(TrkLight, 0x20);

typedef struct TrkGlow {
    Vec4 position;
    f32  color[3];
    struct TrkGlow *next;
} TrkGlow;

typedef struct TrkSlice {
    u8        unk_00[0xC];
    TrkLight *lights;
    u8        unk_10[0xC];
    TrkGlow  *glows;
    Vec4      position;
    u8        unk_30[9];
    u8        numLights;
    u8        numGlows;
    u8        unk_3B;
    u32       skyMask;
} TrkSlice;

typedef struct TrkSkyObject {
    u8   unk_00[0x20];
    Vec4 center;
    f32  radius;
    u8   group;
    u8   lodMask;
    u8  unk_36[2];
    f32 lodScale;
    u8  unk_3C[4];
} TrkSkyObject;

typedef struct TrkGrid {
    s32   type;
    s32   size;
    u8    unk_08[8];
    u16   width;
    u16   height;
    u8    unk_14[0xC];
    Vec4  boxMin;
    Vec4  boxMax;
    Vec4 *vertices;
    s32   cellData;
    TrkPoly *polygons;
    TrkFence *fences;
    s32   cells[1];
} TrkGrid;

typedef struct {
    s32      type;
    s32      size;
    s32      width;
    s32      height;
    f32      x;
    f32      z;
    TrkGlow *cells[1];
} TrkGlowGrid;

typedef struct {
    s32 type;
    s32 size;
    s32 numLights;
    s32 numGlows;
} TrkLightChunk;

typedef struct {
    TrkGlowGrid *glowGrid;
    u8           unk_04[4];
    u8           kind;
    u8           unk_09[7];
    Vec4         direction;
    Vec4         position;
    Vec4         color;
} TrkSun;

extern TrkSun  gDefaultSun;
extern TrkSun *gpSun;
extern s32     ipEnvironmentTextureDescriptors_s[4][2];
extern TX_Texture *sppEnvironmentTextures_g[4];

void HashCol_CreateCollisionList(u32 count);
STATIC void TrkInfo_InitDefaultLightingEnv(TrkSun *sun);
STATIC void TrkInfo_GetLightTrails(void);

typedef struct {
    Vec4     direction;
    TrkGlow *glow;
    f32      invDistance;
    u8       unk_18[8];
} TrkNearLight;

typedef struct {
    Vec4 normal;
    Vec4 center;
    Vec4 up;
    Vec4 along;
    Vec4 delta;
    Vec4 rows[3];
    Vec4 constants;
} TrkFenceBox;

#define NO_CEILING   65536.0f
#define MAX_FENCES   64
#define SKY_LAYERS   8

#define SKY_SORTED  1
#define SKY_BLENDED 2
#define SKY_FADED   4

extern f32               gfTrackSkyRadius;
extern Vec4              gxTrackSkyCenter;
extern const char       *gCallerFile;
extern s32               gCallerLine;
extern s32               gFrameIndex;
extern char            (*gSpecialInfoBuffer)[80];
extern s32               gSpecialInfoBufferLineNumber;
extern s32               ipLayerTable_s[SKY_LAYERS];
extern DS_Batch         *spClippedEnvironmentStatesBatch_s;
extern DS_Batch         *spNonClippedEnvironmentStatesBatch_s;
extern DS_Batch         *sppClippedRenderingStatesBatch_s[9];
extern DS_Batch         *sppNonClippedRenderingStatesBatch_s[9];

void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
int  sprintf(char *out, const char *fmt, ...);
void ExceptionAlert(void);

#ifdef __MWERKS__
static inline f32 Vec_Direction(void *d, const void *a, const void *b)
{
    register f32 r;

    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        vsub.xyz vf9, vf9, vf10
        vmove.w vf11, vf9
        vmul.xyz vf10, vf9, vf9
        vaddy.x vf10, vf10, vf10y
        vaddz.x vf10, vf10, vf10z
        vrsqrt Q, vf0w, vf10x
        vwaitq
        vmulq.xyz vf11, vf9, Q
        cfc2 $8, vi22
        mtc1 $8, r
        sqc2 vf11, 0(d)
        .set reorder
    }
    return r;
}

static inline f32 VU0_PlaneAt(const void *a, const void *b, const void *c, const void *p, void *normal)
{
    register f32 r;

    asm {
        .set noreorder
        lqc2 vf10, 0(a)
        lqc2 vf11, 0(b)
        lqc2 vf12, 0(c)
        lqc2 vf13, 0(p)
        vcallms 0x1a8
        vnop
        .set reorder
    }
    if (normal) {
        asm {
            .set noreorder
            sqc2 vf14, 0(normal)
            .set reorder
        }
    }
    asm {
        .set noreorder
        qmfc2 $8, vf17
        mtc1 $8, r
        .set reorder
    }
    return r;
}

static inline void VU0_BoxBounds(Vec4 *bounds, const Mat44 *m, const void *offset, const void *size)
{
    asm {
        .set noreorder
        lqc2 vf5, 0(m)
        lqc2 vf6, 0x10(m)
        lqc2 vf7, 0x20(m)
        lqc2 vf8, 0x30(m)
        lqc2 vf29, 0(offset)
        lqc2 vf28, 0(size)
        vcallms 0x848
        vnop
        sqc2 vf18, 0(bounds)
        sqc2 vf19, 0x10(bounds)
        .set reorder
    }
}

static inline void VU0_StartBoxTests(const void *size, const TrkFenceBox *box)
{
    asm {
        .set noreorder
        lqc2 vf18, 0(size)
        lqc2 vf19, 0x80(box)
        vcallms 0xad0
        nop
        .set reorder
    }
}

static inline void VU0_TestBox(const TrkFenceBox *box)
{
    asm {
        .set noreorder
        lqc2 vf14, 0(box)
        lqc2 vf12, 0x20(box)
        lqc2 vf13, 0x30(box)
        lqc2 vf9, 0x50(box)
        lqc2 vf10, 0x60(box)
        lqc2 vf11, 0x70(box)
        vcallms 0x3b8
        nop
        .set reorder
    }
}

static inline void VU0_Nop(void)
{
    asm {
        vnop
    }
}

static inline s32 VU0_BoxTestResult(void)
{
    register s32 r;

    asm {
        cfc2 r, vi1
    }
    return r;
}

static inline void VU0_GetContact(TrkFenceHit *contact, const void *center)
{
    asm {
        .set noreorder
        lqc2 vf4, 0(center)
        lqc2 vf14, 0x20(contact)
        vcallms 0xa00
        vnop
        sqc2 vf15, 0(contact)
        sqc2 vf17, 0x10(contact)
        .set reorder
    }
}
#else
static inline f32 Vec_Direction(void *d, const void *a, const void *b)
{
    f32 *o = d;
    const f32 *p = a, *q = b;
    f32 x = p[0] - q[0], y = p[1] - q[1], z = p[2] - q[2];
    f32 inv = 1.0f / sqrtf(x * x + y * y + z * z);

    o[3] = p[3];
    o[0] = x * inv;
    o[1] = y * inv;
    o[2] = z * inv;
    return inv;
}

f32  VU0_PlaneAt(const void *a, const void *b, const void *c, const void *p, void *normal);
void VU0_BoxBounds(Vec4 *bounds, const Mat44 *m, const void *offset, const void *size);
void VU0_StartBoxTests(const void *size, const TrkFenceBox *box);
void VU0_TestBox(const TrkFenceBox *box);
void VU0_Nop(void);
s32  VU0_BoxTestResult(void);
void VU0_GetContact(TrkFenceHit *contact, const void *center);
s32  VU0_IsPointOverPoly(const TrkPoly *poly, const Vec4 *vertices, const Vec4 *p);
#endif

STATIC f32 TrkInfo_GetElevNormal(Vec4 *a, Vec4 *b, Vec4 *c, Vec4 *position, Vec4 *normal);

#define Abs(x) ((((x) >> 31) + (s32)(x)) ^ ((x) >> 31))

static inline void LightTrail_Draw(s32 index)
{
    LT_LightTrail *trail = &LT_spCurrentLightTrailMgr_g->current->trails[index];

    trail->next = LT_spCurrentLightTrailMgr_g->current->first;
    LT_spCurrentLightTrailMgr_g->current->first = trail;
}

static inline f32 TrkInfo_GetPolyElevation(TrkPoly *poly, s32 triangle, Vec4 *vertices, Vec4 *position, Vec4 *normal)
{
    if (triangle == 1) {
        return TrkInfo_GetElevNormal(&vertices[poly->vertices[0]], &vertices[poly->vertices[1]],
                                     &vertices[poly->vertices[3]], position, normal);
    }
    return TrkInfo_GetElevNormal(&vertices[poly->vertices[1]], &vertices[poly->vertices[2]],
                                 &vertices[poly->vertices[3]], position, normal);
}

#define CLAMP_TO_TRACK(value, axis, bit)    \
    if (value < grid->boxMin.axis) {        \
        value = grid->boxMin.axis;          \
        bad |= bit;                         \
    } else if (value > grid->boxMax.axis) { \
        value = grid->boxMax.axis;          \
        bad |= bit;                         \
    }

static inline s32 TrkInfo_GetSkyLod(VM_Viewport *viewport, f32 d, f32 *ratio)
{
    f32 *distances = viewport->lodDistances;

    if (d < distances[1]) {
        if (d < distances[0]) {
            if (d < 0.0f) {
                *ratio = 0.0f;
            } else {
                *ratio = d * distances[3];
            }
            return 0;
        }
        return 1;
    }
    if (d < distances[2]) {
        return 2;
    }
    return 3;
}

static inline s32 TrkInfo_GetSkyRotation(OL_Element *element)
{
    if (element->header->flags & OL_SKY_ROTATES) {
        return element->header->skyRotation + 1;
    }
    return 0;
}

STATIC void TrkInfo_GetLightTrails(void)
{
    TrkSlice *slice;
    TrkLight *light;
    s32 i;
    s32 j;
    LT_LightTrailDef def;

    def.position.w = 1.0f;
    def.life = 0.15f;
    def.width = 0.07f;
    def.minDistance = 0.00012f;
    slice = gpTrack->slices;
    for (i = gpTrack->numSlices; i > 0; i--) {
        light = slice->lights;
        for (j = slice->numLights; j > 0; j--) {
            def.color.x = 0.95f;
            def.color.y = 0.95f;
            def.color.z = 0.75f;
            def.color.w = 1.0f;
            def.position.x = light->position.x;
            def.position.y = light->position.y;
            def.position.z = light->position.z;
            light->trail = LT_iGetLightTrail(&def);
            light++;
        }
        slice++;
    }
}

void TrkInfo_ComputeTrackSkyCenter(void)
{
    s32 i;
    s32 count;
    TrkSkyObject *object;

    if (!gpPanoramaMesh) {
        return;
    }
    object = gpTrack->skyObjects;
    count = gpTrack->numSkyObjects;
    gfTrackSkyRadius = 0.0f;
    for (i = 0; i < count; i++, object++) {
        if (object->radius > gfTrackSkyRadius) {
            gfTrackSkyRadius = object->radius;
            CopyQuad(&gxTrackSkyCenter, &object->center);
        }
    }
}

STATIC void TrkInfo_BuildEnvironmentTexturesData(void)
{
    TextureID id, def;
    s32 i;
    u32 texture;

    for (i = 0; i < 4; i++) {
        id.pos.x = ipEnvironmentTextureDescriptors_s[i][0] >> 4;
        id.pos.y = ipEnvironmentTextureDescriptors_s[i][1] >> 4;
        texture = id.id;
        if (TX_uiFindTextureIndexFromID(TG_spGetTextureGroup(1), texture) == TX_INVALID_INDEX) {
            def.pos.x = ipEnvironmentTextureDescriptors_s[0][0] >> 4;
            def.pos.y = ipEnvironmentTextureDescriptors_s[0][1] >> 4;
            if (TX_uiFindTextureIndexFromID(TG_spGetTextureGroup(1), def.id) == TX_INVALID_INDEX) {
                sppEnvironmentTextures_g[i] = TG_spGetTextureGroup(1)->spTextures;
            }
        } else {
            TX_TextureGroup *group = TG_spGetTextureGroup(1);

            sppEnvironmentTextures_g[i] = &group->spTextures[TX_uiFindTextureIndexFromID(group, texture)];
        }
    }
}

STATIC void TrkInfo_InitStateBatches(void)
{
    s32 i, j, k;

    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 9; k++) {
                sppNonClippedRenderingStatesBatchBuffer_s[i][j][k] = DS_spGetUnusedBatchFromPool();
                sppClippedRenderingStatesBatchBuffer_s[i][j][k] = DS_spGetUnusedBatchFromPool();
            }
            sppNonClippedEnvironmentStatesBatchBuffer_s[i][j] = DS_spGetUnusedBatchFromPool();
            sppClippedEnvironmentStatesBatchBuffer_s[i][j] = DS_spGetUnusedBatchFromPool();
        }
    }
    spTrkInfo_RestoreEnvironmentStatesBatch_s = DS_spGetUnusedBatchFromPool();
    DS_ClearChanges();
    spTrkInfo_RestoreEnvironmentStatesBatch_s->poolMark = 0;
    DS_RecordBatch(spTrkInfo_RestoreEnvironmentStatesBatch_s);
}

STATIC void TrkInfo_CloseStateBatches(void)
{
    s32 i, j, k;

    DS_ReleaseBatch(spTrkInfo_RestoreEnvironmentStatesBatch_s);
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 9; k++) {
                DS_ReleaseBatch(sppNonClippedRenderingStatesBatchBuffer_s[i][j][k]);
                DS_ReleaseBatch(sppClippedRenderingStatesBatchBuffer_s[i][j][k]);
            }
            DS_ReleaseBatch(sppNonClippedEnvironmentStatesBatchBuffer_s[i][j]);
            DS_ReleaseBatch(sppClippedEnvironmentStatesBatchBuffer_s[i][j]);
        }
    }
}

void TrkInfo_InitModule(void)
{
    gpTrackMesh = NULL;
    gpTrack = NULL;
    gpDrivableVertices = NULL;
    gpDrivablePolygons = NULL;
    gAnimationTickCounter = 0;
    TrkInfo_InitStateBatches();
    fSkyLayersAdditionalRotation_s = 0.0f;
    TrkInfo_SetLowerSkyLayerTranslucencyLevel(0.0f);
    TrkInfo_SetSkyLayersAdditionalRotationSpeed(0.0f);
}

void TrkInfo_CloseModule(void)
{
    if (gpTrack && gpTrack->track) {
        Circular_MemFreeFunc(gpTrack->track);
    }
    gpTrack = NULL;
    TrkInfo_CloseStateBatches();
}

void *TrkInfo_ReturnTrackMesh(void)
{
    return gpTrackMesh;
}

void TrkInfo_UpdateAnimationCounter(s32 ticks)
{
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    gAnimationTickCounter += ticks;
    DS_gspCurrentDisplayState->animationPhase = (f32)(gAnimationTickCounter % 1200000) / 1200000.0f;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_ANIMATION;
    DS_vAddChangingStates();
    DS_FlushStates();
}

void TrkInfo_ComputeLightingEnvironment(Object *object, TrkPoly *poly, TrkPoly **others)
{
    s32 numLights;
    LightingEnv *env;
    TrkGlowGrid *grid;
    TrkGlow **cell;
    TrkGlow *glow;
    TrkNearLight *light;
    s32 ambient;
    s32 sun;
    s32 i;
    TrkPoly **polys = others;
    s32 x, z;
    s32 row, column;
    s32 nearest, farthest;
    f32 inv;
    f32 level;
    TrkNearLight lights[2];
    Vec4 direction;

    if (polys) {
        ambient = 0;
        sun = 0;
        for (i = 0; i < 4; i++) {
            if (polys[i]) {
                ambient += polys[i]->ambient;
                sun += polys[i]->sun;
            }
        }
        ambient += ambient * 2;
        ambient += poly->ambient * 4;
        sun += sun * 2;
        sun += poly->sun * 4;
    } else {
        ambient = poly->ambient * 16;
        sun = poly->sun * 16;
    }
    env = object->lightEnv;
    ambient >>= 1;
    env->inWorldSpace = 1;
    Vec_Scale3(&env->colors.row[0], &gpSun->color, 0.00048828125f * (f32)sun);
    env->colors.row[0].w = 0.0f;
    if (object->flags & 8) {
        env->colors.row[LIGHT_AMBIENT].x = 0.0009765625f * (f32)ambient;
        env->colors.row[LIGHT_AMBIENT].y = 0.0009765625f * (f32)ambient;
        env->colors.row[LIGHT_AMBIENT].z = 0.00146484375f * (f32)ambient;
    } else {
        env->colors.row[LIGHT_AMBIENT].x = env->colors.row[LIGHT_AMBIENT].y = env->colors.row[LIGHT_AMBIENT].z = 0.00048828125f * (f32)ambient;
    }
    CopyQuad(&env->directions[0], &gpSun->direction);
    ZERO_QUAD(env->directions[1]);
    ZERO_QUAD(env->directions[2]);
    numLights = 1;
    grid = gpSun->glowGrid;
    if (grid) {
        x = FloatToInt(0.125f * (object->matrix.row[3].x - grid->x - 4.0f));
        z = FloatToInt(0.125f * (object->matrix.row[3].z - grid->z - 4.0f));
        cell = &grid->cells[x + z * grid->width];
        lights[1].invDistance = 0.0f;
        lights[0].invDistance = 0.0f;
        nearest = 0;
        farthest = 1;
        for (row = 2; row > 0; row--) {
            for (column = 2; column > 0; column--) {
                for (glow = *cell++; glow; glow = glow->next) {
                    inv = Vec_Direction(&direction, &glow->position, &object->matrix.row[3]);
                    if (inv > lights[farthest].invDistance) {
                        light = &lights[farthest];
                        light->invDistance = inv;
                        light->glow = glow;
                        CopyQuad(&light->direction, &direction);
                        if (inv > lights[nearest].invDistance) {
                            farthest ^= nearest;
                            nearest ^= farthest;
                            farthest ^= nearest;
                        }
                    }
                }
            }
            cell += grid->width - 2;
        }
        for (light = lights; light <= &lights[1]; light++) {
            if (light->invDistance != 0.0f) {
                level = light->glow->position.w * light->invDistance - 1.0f;
                if (level > 0.0f) {
                    if (level > 2.0f) {
                        level = 2.0f;
                    }
                    CopyQuad(&env->directions[numLights], &light->direction);
                    Vec_Scale3(&env->colors.row[numLights], light->glow->color, level);
                    env->colors.row[numLights].w = 0.0f;
                    numLights++;
                }
            }
        }
    }
    env->numLights = numLights;
    object->groundFlags = poly->flags;
}

void TrkInfo_FreezeLightingEnvironment(Object *object)
{
    LightingEnv *env;
    Mat44 *m;
    Vec4 v;
    Mat44 inverse;
    Mat44 directions;
    Mat44 scaled;
    const Vec4 *scale;

    env = object->lightEnv;
    if (env->scaled) {
        scale = &env->invScale;
        m = &scaled;
        Mat_ScaleRows(m, &object->matrix, scale);
    } else {
        m = &object->matrix;
    }
    inverse.row[0].x = m->row[0].x;
    inverse.row[0].y = m->row[1].x;
    inverse.row[0].z = m->row[2].x;
    inverse.row[1].x = m->row[0].y;
    inverse.row[1].y = m->row[1].y;
    inverse.row[1].z = m->row[2].y;
    inverse.row[2].x = m->row[0].z;
    inverse.row[2].y = m->row[1].z;
    inverse.row[2].z = m->row[2].z;
    if (env->scaled) {
        Mat_ScaleRows(&inverse, &inverse, &env->invScale);
    }
    ClearQuad(&directions.row[0]);
    ClearQuad(&directions.row[1]);
    ClearQuad(&directions.row[2]);
    ClearQuad(&directions.row[3]);
    directions.row[3].w = 1.0f;
    Mat_Load(&inverse);
    Vec_RotateLoaded(&v, &env->directions[0]);
    directions.row[0].x = v.x;
    directions.row[1].x = v.y;
    directions.row[2].x = v.z;
    if (env->numLights > 1) {
        Vec_RotateLoaded(&v, &env->directions[1]);
        directions.row[0].y = v.x;
        directions.row[1].y = v.y;
        directions.row[2].y = v.z;
        if (env->numLights > 2) {
            Vec_RotateLoaded(&v, &env->directions[2]);
            directions.row[0].z = v.x;
            directions.row[1].z = v.y;
            directions.row[2].z = v.z;
        }
    }
    Mat_Copy(env, &directions);
    env->inWorldSpace = 0;
}

void TrkInfo_InitLightingEnv(LightingEnv *env)
{
    ZERO_QUAD(env->unk_30);
    env->unk_30.w = 1.0f;
    env->colors.row[LIGHT_AMBIENT].w = 1.0f;
    env->inWorldSpace = 0;
    env->scaled = 0;
}

STATIC void TrkInfo_InitDefaultLightingEnv(TrkSun *sun)
{
    LightingEnv *env = &gDefaultLightEnv;
    u8 kind;

    Vec_Normalize3(&sun->direction, &sun->position);
    sun->direction.w = 0.0f;
    CopyQuad(&env->directions[0], &sun->direction);
    if (sun != &gDefaultSun) {
        Vec4 *color = &sun->color;

        Vec_Scale(color, color, 0.0078125f);
    }
    CopyQuad(&env->colors.row[0], &sun->color);
    env->colors.row[0].w = 0.0f;
    ClearQuad(&env->directions[1]);
    ClearQuad(&env->directions[2]);
    Vec_SetOrigin(&env->unk_30);
    ClearQuad(&env->colors.row[1]);
    ClearQuad(&env->colors.row[2]);
    env->colors.row[LIGHT_AMBIENT].x = 0.4f;
    env->colors.row[LIGHT_AMBIENT].y = 0.4f;
    env->colors.row[LIGHT_AMBIENT].z = 0.4f;
    env->colors.row[LIGHT_AMBIENT].w = 1.0f;
    env->numLights = 1;
    env->inWorldSpace = 1;
    env->unk_92 = 0;
    CopyQuadTo(&sun->position, &SF_spCurrentSunFlareMgr_g->sunPosition);
    CopyQuad(&SF_spCurrentSunFlareMgr_g->color, &sun->color);
    if (!sun->kind) {
        SF_spCurrentSunFlareMgr_g->enabled = 0;
    } else {
        SF_spCurrentSunFlareMgr_g->enabled = 1;
        kind = sun->kind;
        kind--;
        SF_spCurrentSunFlareMgr_g->kind = kind;
        if (kind == 3 || kind == 4) {
            ST_spCurrentStarMgr_g->enabled = 1;
        } else {
            ST_spCurrentStarMgr_g->enabled = 0;
        }
    }
}

s32 TrkInfo_ParseTrack(TrkChunk *chunk, u32 size)
{
    s32 n;
    TrkChunk *vertices;
    TrkGrid *grid;
    TrkSun *sun;
    TrkChunk *polygons;
    TrkInfo *track;
    s32 v;
    TrkLight *lights;
    TrkGlow *lightsEnd;
    TrkCurve *curve;
    TrkChunk *fences;
    TrkGlow *glows;
    TrkChunk *vis;
    s32 i;
    TrkChunk *data;
    TrkLightChunk *lightChunk;
    TrkGlowGrid *glowGrid;

    track = NULL;
    grid = NULL;
    vertices = NULL;
    polygons = NULL;
    fences = NULL;
    vis = NULL;
    lights = NULL;
    glows = NULL;
    glowGrid = NULL;
    sun = &gDefaultSun;
    data = chunk;
    do {
        n = chunk->size;

        switch (chunk->type) {
        case 'Curv':
            curve = (TrkCurve *)chunk;
            break;
        case 'Trck':
            track = (TrkInfo *)chunk;
            break;
        case 'GrIn':
            grid = (TrkGrid *)chunk;
            break;
        case 'GrVx':
            vertices = chunk;
            break;
        case 'GrPi':
            polygons = chunk;
            break;
        case 'GrFi':
            fences = chunk;
            break;
        case 'Visi':
            vis = chunk;
            break;
        case 'Ligh':
            lightChunk = (TrkLightChunk *)chunk;
            lights = (TrkLight *)(lightChunk + 1);
            lightsEnd = (TrkGlow *)((TrkLight *)chunk + lightChunk->numLights);
            glows = (TrkGlow *)((u8 *)lightsEnd + sizeof(TrkLightChunk));
            break;
        case 'GrLi':
            glowGrid = (TrkGlowGrid *)chunk;
            break;
        case 'SunI':
            sun = (TrkSun *)chunk;
            break;
        }
        chunk = (TrkChunk *)((u8 *)chunk + n);
    } while ((u32)((u8 *)chunk - (u8 *)data) < size);

    track->slices = (TrkSlice *)(track + 1);
    track->skyObjects = (TrkSkyObject *)(track->slices + track->numSlices);
    grid->vertices = (Vec4 *)(vertices + 2);
    gpDrivableVertices = (Vec4 *)(vertices + 2);
    grid->polygons = (TrkPoly *)(polygons + 2);
    gpDrivablePolygons = (TrkPoly *)(polygons + 2);
    grid->fences = (TrkFence *)(fences + 2);
    grid->cellData = (s32)&grid->cells[grid->width * grid->height];
    {
        s32 *cell = grid->cells;

        for (i = grid->width * grid->height - 1; i >= 0; i--) {
            v = *cell;
            if (v < 0) {
                *cell = 0;
            } else {
                *cell = grid->cellData + v;
            }
            cell++;
        }
    }
    track->grid = grid;
    track->curve = curve;
    track->visTable = (u8 *)vis;
    gpTrack = track;
    HashCol_CreateCollisionList(curve->numPoints);

    sun->glowGrid = glowGrid;
    if (glowGrid) {
        TrkGlow **cell = glowGrid->cells;
        TrkGlow *glow;

        for (i = glowGrid->width * glowGrid->height; i > 0; i--) {
            *cell = (s32)*cell >= 0 ? glows + (s32)*cell : NULL;
            cell++;
        }
        glow = glows;
        for (i = lightChunk->numGlows; i > 0; i--) {
            glow->next = (struct TrkGlow *)((s32)glow->next >= 0 ? glows + (s32)glow->next : NULL);
            glow++;
        }
    }
    TrkInfo_InitDefaultLightingEnv(sun);
    gpSun = sun;
    TrkInfo_BuildEnvironmentTexturesData();
    {
        TrkSlice *slice = track->slices;

        for (i = track->numSlices; i > 0; i--) {
            slice->lights = lights;
            slice->glows = glows;
            lights += slice->numLights;
            glows += slice->numGlows;
            slice++;
        }
    }
    {
        TrkSkyObject *object = track->skyObjects;

        for (i = track->numSkyObjects; i > 0; i--) {
            if (object->lodMask != 0xFF) {
                object->lodScale = 4.5763335f / object->lodScale;
            }
            object++;
        }
    }
    TrkInfo_GetLightTrails();
    return 1;
}

u8 *TrkInfo_GetVisibilityTable(s32 zone)
{
    if (gpTrack) {
        return gpTrack->visTable + gpTrack->numSlices * zone + 16;
    }
    return NULL;
}

void TrkInfo_DownloadTrack(Resource *res)
{
    TrkInfo_ParseTrack(res->data, res->size);
    gpTrack->track = res;
}

void TrkInfo_DownloadTrackMesh(Resource *res)
{
    Resources_Add(res);
    if (res->key2 == 1) {
        gpTrackMesh = OL_spDownloadData(res);
    } else if (res->key2 == 2) {
        gpPanoramaMesh = OL_spDownloadData(res);
    }
}

static inline void DS_ResetBatch(DS_Batch *batch)
{
    batch->poolMark = 0;
}

STATIC void TrkInfo_PrepareRendering(Camera *camera)
{
    DS_Batch *last;
    s32 i;
    DS_Batch *batch;
    s32 index;
    Mat44 a;
    Mat44 b;
    Mat44 m;
    Vec4 center;

    Mat_SetIdentity(&m);
    index = VM_GetCurrentIndex();
    for (i = 0; i < 9; i++) {
        sppNonClippedRenderingStatesBatch_s[i] = sppNonClippedRenderingStatesBatchBuffer_s[gFrameIndex & 1][index][i];
        sppClippedRenderingStatesBatch_s[i] = sppClippedRenderingStatesBatchBuffer_s[gFrameIndex & 1][index][i];
    }
    spNonClippedEnvironmentStatesBatch_s = sppNonClippedEnvironmentStatesBatchBuffer_s[gFrameIndex & 1][index];
    spClippedEnvironmentStatesBatch_s = sppClippedEnvironmentStatesBatchBuffer_s[gFrameIndex & 1][index];
    DS_ClearChanges();
    for (i = 0; i < 9; i++) {
        mat44flt_EulerAngles(0.00005f * ((f32)i * (f32)gFrameIndex) + (f32)i * fSkyLayersAdditionalRotation_s,
                             0.0f, 0.0f, &m);
        Mat_Load(&m);
        Vec_RotateLoaded(&center, &gxTrackSkyCenter);
        Vec_SubTo3(&m.row[3], &gxTrackSkyCenter, &center);
        Camera_SetupTransformation(camera, &m);
        DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
        DS_EnableTransform(DS_TO_SCREEN, 1);
        TK_SetTex1(camera, TEX1_TRILINEAR);
        DS_ResetBatch(sppNonClippedRenderingStatesBatch_s[i]);
        batch = sppNonClippedRenderingStatesBatch_s[i];
        DS_RecordBatch(batch);

        DS_gspCurrentDisplayState->changed |= DS_CHANGED_TRANSFORM(DS_TO_SCREEN);
        DS_SetTransform(DS_TO_CLIP, &camera->toClip);
        DS_EnableTransform(DS_TO_CLIP, 1);
        Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
        DS_vSetCameraClippingPlanes(camera);
        DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
        DS_EnableTransform(DS_TO_WCLIP, 1);
        TK_SetTex1(camera, TEX1_TRILINEAR);
        DS_ResetBatch(sppClippedRenderingStatesBatch_s[i]);
        batch = sppClippedRenderingStatesBatch_s[i];
        DS_RecordBatch(batch);
    }
    Camera_SetupTransformation(camera, NULL);
    OL_vBuildElementEnvironmentMappingMatrices(NULL, camera, NULL, 0, &a, &b);
    DS_SetTransform(DS_ENV_MAP_FIRST, &a);
    DS_EnableTransform(DS_ENV_MAP_FIRST, 1);
    DS_SetTransform(DS_ENV_MAP_SECOND, &b);
    DS_EnableTransform(DS_ENV_MAP_SECOND, 1);
    TK_SetTex1(camera, TEX1_BILINEAR);
    spNonClippedEnvironmentStatesBatch_s->poolMark = 0;
    last = spNonClippedEnvironmentStatesBatch_s;
    DS_RecordBatch(last);

    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TRANSFORM(DS_ENV_MAP_FIRST);
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TRANSFORM(DS_ENV_MAP_SECOND);
    DS_SetTransform(DS_TO_GS_CLIP, &camera->toGSClip);
    DS_EnableTransform(DS_TO_GS_CLIP, 1);
    TK_SetTex1(camera, TEX1_BILINEAR);
    spClippedEnvironmentStatesBatch_s->poolMark = 0;
    last = spClippedEnvironmentStatesBatch_s;
    DS_RecordBatch(last);
}

STATIC void TrkInfo_DrawPanoramaObj(Camera *camera, OL_Element *element, f32 depth, DS_Batch *states,
                                    DS_Batch *environment, u32 flags)
{
    s32 j;
    s32 numSons;
    OL_Element *son;
    OL_Element *group;
    s32 i;
    s32 numGroups;
    s32 sonFlags;
    Vec4 color;

    DS_ClearChanges();
    numGroups = element->header->numSons;
    group = element->sons[0];
    for (i = 0; i < numGroups; i++) {
        DL_vSetCurrentDisplayList(group->header->displayList);
        if (flags & SKY_SORTED) {
            DL_vSetDisplayListPosition(DL_SORTED, depth);
        } else {
            DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
        }
        DL_AddBatch(states);
        DS_SetVuProgram(group->header->vuProgram);
        DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
        if (flags & SKY_BLENDED) {
            if (flags & SKY_FADED) {
                DS_SetAlpha((s64)(s32)(flags >> 16 & 0xFFFF) << 32 | ALPHA_BLEND_FIX);
            } else {
                DS_SetAlpha(ALPHA_BLEND);
            }
        }
        DS_vAddChangingStates();
        DS_FlushStates();
        if (group->header->dataWords) {
            DL_vAddDataToDisplayList(group->data, group->header->dataWords >> 2);
        }
#ifndef VERSION_RELEASE
        OL_vUpdateCounters(group);
#endif
        numSons = group->header->numSons;
        if (numSons) {
            son = group->sons[0];
            for (j = 0; j < numSons; j++) {
                DL_AddBatch(environment);
                TK_GetColor(son, &color, 1.0f);
                DS_SetColor(&color);
                sonFlags = son->header->flags;
                if (sonFlags & 2) {
                    DS_SetUnk4FC(2.0f);
                }
                if (sonFlags & 4) {
                    DS_SetUnk4FC(-2.0f);
                }
                DS_SetVuProgram(VU_ENV_MAP);
                DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
                DS_vAddChangingStates();
                DS_FlushStates();
                if (son->header->dataWords) {
                    DL_vAddDataToDisplayList(son->data, son->header->dataWords >> 2);
                }
#ifndef VERSION_RELEASE
                OL_vUpdateCounters(son);
#endif
                DL_AddBatch(spTrkInfo_RestoreEnvironmentStatesBatch_s);
                son = son->next;
            }
        }
        group = group->next;
    }
}

void TrkInfo_SetLowerSkyLayerTranslucencyLevel(f32 level)
{
    fLowerSkyLayerTranslucencyLevel_s = level;
}

void TrkInfo_ManageSetSkyLayersAdditionalRotation(void)
{
    fSkyLayersAdditionalRotation_s += fSkyLayersAdditionalRotationSpeed_s;
}

void TrkInfo_SetSkyLayersAdditionalRotationSpeed(f32 speed)
{
    fSkyLayersAdditionalRotationSpeed_s = speed;
}

void TrkInfo_DisplayPanorama(VM_Viewport *viewport, Camera *self)
{
#ifdef VERSION_RELEASE
    s32 count;
    u32 shown;
    DS_Batch *environment;
    s32 lod;
    s32 i;
    s32 alpha;
    TrkSkyObject *object;
    Vec4 center;
    DS_Batch **states;
    u8 clip;
    u8 visible;
    u32 mask;
    s32 rotation;
    OL_Element *element;
    u32 flags;
    Camera *camera = self;
    f32 ratio;
#else
    DS_Batch **states;
    s32 count;
    f32 ratio;
    Vec4 center;
    s32 rotation;
    u8 visible;
    s32 alpha;
    u8 clip;
    OL_Element *element;
    Camera *camera = self;
    s32 lod;
    u32 mask;
    s32 i;
    TrkSkyObject *object;
    u32 shown;
    u32 flags;
    DS_Batch *environment;
#endif

    if (!gpPanoramaMesh) {
        return;
    }
    mask = gpTrack->slices[camera->terrain->section].skyMask;
    object = gpTrack->skyObjects;
    count = gpTrack->numSkyObjects;
    TrkInfo_PrepareRendering(camera);
    for (i = 0; i < SKY_LAYERS; i++) {
        ipLayerTable_s[i] = -1;
    }
    shown = 0;
    Mat_Load2(&camera->toView);
    for (i = 0; i < count; i++, object++) {
        if (!(1 << object->group & mask)) {
            continue;
        }
#ifndef VERSION_RELEASE
        CO_vIncrementCommandDataOBJCNT(1, 2);
#endif
        element = gpPanoramaMesh->elements->sons[i];
        if (element->header->flags & OL_SKY_LAYER) {
            ipLayerTable_s[element->header->skyLayer] = i;
            continue;
        }
        Vec_TransformLoaded2(&center, &object->center);
        if (object->lodMask != 0xFF) {
            if (shown & 1 << object->group) {
                continue;
            }
            lod = TrkInfo_GetSkyLod(viewport, object->lodScale * (center.z - object->radius), &ratio);
            if (!(1 << lod & object->lodMask)) {
                continue;
            }
            shown |= 1 << object->group;
        }
        switch ((u8)OL_eTestBoundingSphere(&center.x, object->radius, (OL_View *)camera, 0)) {
        case OL_SPHERE_OUTSIDE:
            visible = 0;
            break;
        case OL_SPHERE_INSIDE:
            visible = 1;
            clip = 0;
            break;
        case OL_SPHERE_NEAR:
            visible = 1;
            clip = 1;
            break;
        case OL_SPHERE_CLIPPED:
            visible = 1;
            if ((u8)OL_eTestBoundingSphere(&center.x, object->radius, (OL_View *)camera, 2) == OL_SPHERE_CLIPPED) {
                clip = 1;
            } else {
                clip = 0;
            }
            break;
        }
        if (visible) {
            if (clip) {
                environment = spClippedEnvironmentStatesBatch_s;
                states = sppClippedRenderingStatesBatch_s;
                DS_SetNoClip(0);
#ifndef VERSION_RELEASE
                CO_vIncrementCommandDataOBJCNT(1, 1);
#endif
            } else {
                environment = spNonClippedEnvironmentStatesBatch_s;
                states = sppNonClippedRenderingStatesBatch_s;
                DS_SetNoClip(1);
#ifndef VERSION_RELEASE
                CO_vIncrementCommandDataOBJCNT(1, 0);
#endif
            }
            rotation = TrkInfo_GetSkyRotation(element);
            TrkInfo_DrawPanoramaObj(camera, element, center.z + object->radius, states[rotation], environment, SKY_SORTED);
        }
    }
    alpha = FloatToInt(128.0f * fLowerSkyLayerTranslucencyLevel_s);
    for (i = SKY_LAYERS - 1; i >= 0; i--) {
        if (ipLayerTable_s[i] != -1) {
            element = gpPanoramaMesh->elements->sons[ipLayerTable_s[i]];
            Mat_Load(&camera->toView);
            Vec_TransformLoaded(&center, &gpTrack->skyObjects[ipLayerTable_s[i]].center);
            states = sppClippedRenderingStatesBatch_s;
            environment = spClippedEnvironmentStatesBatch_s;
            DS_SetNoClip(0);
            rotation = TrkInfo_GetSkyRotation(element);
            flags = SKY_BLENDED;
            if (i < 2) {
                flags |= alpha << 16 | SKY_FADED;
            }
            TrkInfo_DrawPanoramaObj(camera, element, center.z + gpTrack->skyObjects[ipLayerTable_s[i]].radius,
                                    states[rotation], environment, flags);
        }
    }
}

void TrkInfo_DrawLightGlows(TK_TrackVisibility *vis)
{
    s32 i;
    s32 j;
    TrkSlice *slice;
    TrkLight *light;
    TK_VisEntry *entry;

    slice = gpTrack->slices;
    entry = vis->entries;
    for (i = vis->count; i > 0; i--, slice++, entry++) {
        if (entry->flags & TK_IN_VIEW) {
            light = slice->lights;
            for (j = slice->numLights; j > 0; j--, light++) {
                ColGlow_AddPacked(&light->position, light->innerColor, light->outerColor, light->position.w, 0.0f,
                                  light->shape + 0x80, 0.0f, 0);
                LightTrail_Draw(light->trail);
            }
        }
    }
}

STATIC s32 TrkInfo_IsPointOverTrackPoly(TrkPoly *poly, Vec4 *vertices, Vec4 *position)
{
#ifdef __MWERKS__
    register s32 result;

    asm {
        .set noreorder
        addi result, $0, 0
        lhu $8, 0(poly)
        lqc2 vf14, 0(position)
        sll $8, $8, 4
        lhu $9, 2(poly)
        addu $8, $8, vertices
        lhu $10, 4(poly)
        sll $9, $9, 4
        lqc2 vf10, 0($8)
        addu $9, $9, vertices
        lhu $11, 6(poly)
        sll $10, $10, 4
        lqc2 vf11, 0($9)
        addu $10, $10, vertices
        lqc2 vf12, 0($10)
        sll $11, $11, 4
        addu $11, $11, vertices
        lqc2 vf13, 0($11)
        vcallms 0x228
        qmfc2.i $8, vf15
        sll $8, $8, 0
        blez $8, first
        qmfc2 $8, vf16
        beq $10, $11, done
        qmfc2 $9, vf17
        sll $8, $8, 0
        bgtz $8, done
        sll $9, $9, 0
        bgtz $9, done
        nop
        b done
        addi result, $0, 2
    first:
        qmfc2 $8, vf18
        sll $8, $8, 0
        bgtz $8, done
        qmfc2 $9, vf19
        sll $9, $9, 0
        blezl $9, done
        addi result, $0, 1
    done:
        .set reorder
    }
    return result;
#else
    return VU0_IsPointOverPoly(poly, vertices, position);
#endif
}

STATIC f32 TrkInfo_GetElevNormal(Vec4 *a, Vec4 *b, Vec4 *c, Vec4 *position, Vec4 *normal)
{
    return VU0_PlaneAt(a, b, c, position, normal);
}

#define CLAMP_CELL(x, n) (FloatToInt(x) < 0 ? 0 : FloatToInt(x) > (n) - 1 ? (n) - 1 : FloatToInt(x))
s32 TrkInfo_GetGridInfo(TrkCell **out, s32 unused, Vec4 *position, f32 radius)
{
    TrkGrid *grid;
    s32 *cell;
    s32 maxX, maxZ, minX, minZ;
    s32 w, h;
    s32 x, z;
    s32 count;
    s32 skip;
    f32 px, pz;
    f32 x1, z1;

    grid = gpTrack->grid;
    px = position->x - grid->boxMin.x;
    pz = position->z - grid->boxMin.z;
    x1 = px + radius;
    z1 = pz + radius;
    px -= radius;
    pz -= radius;
    maxX = CLAMP_CELL(x1, grid->width);
    maxZ = CLAMP_CELL(z1, grid->height);
    minX = CLAMP_CELL(px, grid->width);
    minZ = CLAMP_CELL(pz, grid->height);
    h = maxZ - minZ + 1;
    w = maxX - minX + 1;
    count = 0;
    cell = &grid->cells[minX + grid->width * minZ];
    skip = grid->width - w;
    for (z = 0; z < h; z++) {
        for (x = 0; x < w; x++) {
            if (*cell) {
                out[count++] = (TrkCell *)*cell;
            }
            cell++;
        }
        cell += skip;
    }
    return count;
}

#ifdef VERSION_RELEASE
f32 (TrkInfo_GetTerrainInfoFunc)(TrkPoly **lastPoly, Vec4 *position, Vec4 *normal)
#else
f32 TrkInfo_GetTerrainInfoFunc(TrkPoly **lastPoly, Vec4 *position, Vec4 *normal, const char *file, s32 line)
#endif
{
    TrkGrid *grid;
    Vec4 *vertices;
    s32 n;
    TrkPoly *poly;
    TrkPoly *polyBelow;
    TrkPoly *polyAbove;
    TrkCell *cell;
    TrkPoly *polygons;
    u16 *index;
    s32 x, z, triangle;
    f32 height;
    s32 flags;
    f32 below, above;
    Vec4 normalBelow;
    Vec4 normalAbove;

    grid = gpTrack->grid;
    vertices = grid->vertices;
    if (lastPoly) {
        poly = *lastPoly;
        if (poly && !(poly->flags & TRK_POLY_STACKED)) {
            triangle = TrkInfo_IsPointOverTrackPoly(poly, vertices, position);
            if (triangle) {
                if (triangle == 1) {
                    height = TrkInfo_GetElevNormal(&vertices[poly->vertices[0]], &vertices[poly->vertices[1]],
                                                   &vertices[poly->vertices[3]], position, normal);
                    goto found;
                }
                height = TrkInfo_GetElevNormal(&vertices[poly->vertices[1]], &vertices[poly->vertices[2]],
                                               &vertices[poly->vertices[3]], position, normal);
                goto found;
            }
        }
    }
    x = FloatToInt(position->x - grid->boxMin.x);
    z = FloatToInt(position->z - grid->boxMin.z);
    if (x >= 0 && x < grid->width && z >= 0 && z < grid->height) {
        cell = (TrkCell *)grid->cells[x + grid->width * z];
        if (cell) {
            polygons = grid->polygons;
            index = cell->indices;
            below = NO_GROUND;
            above = NO_CEILING;
            n = cell->numPolygons;
            while (n-- > 0) {
                poly = &polygons[*index++];
                triangle = TrkInfo_IsPointOverTrackPoly(poly, vertices, position);
                if (triangle) {
                    height = TrkInfo_GetPolyElevation(poly, triangle, vertices, position, normal);
                    if (!(poly->flags & TRK_POLY_STACKED)) {
                        goto store;
                    }
                    if (height > position->y) {
                        if (height < above) {
                            above = height;
                            polyAbove = poly;
                            if (normal) {
                                CopyQuad(&normalAbove, normal);
                            }
                        }
                    } else if (height > below) {
                        below = height;
                        polyBelow = poly;
                        if (normal) {
                            CopyQuad(&normalBelow, normal);
                        }
                    }
                }
            }
            if (below != NO_GROUND || above != NO_CEILING) {
                if (below == NO_GROUND) {
useAbove:
                    height = above;
                    poly = polyAbove;
                    if (normal) {
                        CopyQuad(normal, &normalAbove);
                    }
                } else if (above == NO_CEILING) {
useBelow:
                    height = below;
                    poly = polyBelow;
                    if (normal) {
                        CopyQuad(normal, &normalBelow);
                    }
                } else if (above - below < 0.75f || above - 0.125f < position->y) {
                    goto useAbove;
                } else {
                    goto useBelow;
                }
store:
                if (lastPoly) {
                    *lastPoly = poly;
                }
found:
                if (normal) {
                    Vec_Normalize3(normal, normal);
                    normal->w = 0.0f;
                }
                return height;
            }
        }
    }
    if (normal) {
        normal->x = 0.0f;
        normal->y = 1.0f;
        normal->z = 0.0f;
        normal->w = 0.0f;
    }
    if (lastPoly) {
        *lastPoly = NULL;
    }
    return NO_GROUND;
}

#ifdef VERSION_RELEASE
f32 (TrkInfo_GetFloorElevationFunc)(TrkPoly **poly, Vec4 *position, s32 mode)
#else
f32 TrkInfo_GetFloorElevationFunc(TrkPoly **poly, Vec4 *position, s32 mode, s32 id, const char *file, s32 line)
#endif
{
    f32 y;
    f32 height;
    s32 flags;
    f32 highest;

    if (mode != 3) {
        y = position->y;
        position->y = gpTrack->grid->boxMin.y;
        height = TrkInfo_GetTerrainInfoFunc(poly, position, NULL, file, line);
        if (height == NO_GROUND) {
            position->y = y;
            height = gpTrack->grid->boxMin.y;
        } else if (mode == -1 || mode == 1 || mode == 2) {
            position->y = gpTrack->grid->boxMax.y;
            highest = TrkInfo_GetTerrainInfoFunc(poly, position, NULL, file, line);
            if (mode == 1) {
                height = (height + highest) / 2.0f;
            } else {
                height = highest;
            }
        }
        position->y = y;
        return height;
    }
    return 0.0f;
}

STATIC s32 TrkInfo_IsFenceCrossed(TrkFence *fence, Vec4 *vertices, Vec4 *from, Vec4 *to)
{
    Vec4 *a = &vertices[fence->vertices[0]];
    Vec4 *b = &vertices[fence->vertices[1]];
    f32 abX;
    f32 abZ;
    f32 side0;
    f32 wayX;
    f32 wayZ;
    f32 side1;
    f32 height;
    s32 flags;

    abX = b->x - a->x;
    abZ = b->z - a->z;
    side0 = abX * (from->z - a->z) - abZ * (from->x - a->x);
    side1 = abX * (to->z - a->z) - abZ * (to->x - a->x);
    if (side0 * side1 > 0.0f) {
        return 0;
    }
    wayX = to->x - from->x;
    wayZ = to->z - from->z;
    side1 = wayX * (b->z - from->z) - wayZ * (b->x - from->x);
    side0 = wayX * (a->z - from->z) - wayZ * (a->x - from->x);
    if (side0 * side1 > 0.0f) {
        return 0;
    }
    flags = fence->flags;
    if (flags) {
        height = (from->y * (abX * (to->z - b->z) - abZ * (to->x - b->x)) +
                  to->y * (abX * (b->z - from->z) - abZ * (b->x - from->x)) +
                  b->y * ((to->x - a->x) * (from->z - a->z) - (from->x - a->x) * (to->z - a->z)) +
                  a->y * (wayX * (b->z - to->z) - wayZ * (b->x - to->x))) /
                 (abX * wayZ - wayX * abZ);
        if (height > 0.0f) {
            switch (flags & FENCE_ABOVE) {
            case FENCE_ABOVE_NONE:
                return 0;
            case FENCE_ABOVE_HEIGHT:
                if (32.0f * height < (f32)(fence->height + 1)) {
                    return 1;
                }
                return 0;
            case 0:
                break;
            }
            return 1;
        }
        switch (flags & FENCE_BELOW) {
        case FENCE_BELOW_NONE:
            return 0;
        case FENCE_BELOW_HEIGHT:
            if (-32.0f * height < (f32)(fence->height + 1)) {
                return 1;
            }
            return 0;
        case 0:
            break;
        }
        return 1;
    }
    return 1;
}

#ifdef __MWERKS__
static inline f32 Fraction(f32 x)
{
    register f32 r;

    asm volatile {
        cvt.w.s r, x
        cvt.s.w r, r
        sub.s r, x, r
    }
    return r;
}
#else
static inline f32 Fraction(f32 x)
{
    return x - (f32)FloatToInt(x);
}
#endif

#ifdef VERSION_RELEASE
static inline f32 FractionAt(const f32 *p)
{
#ifdef __MWERKS__
    register f32 r;
    register f32 x = *p;

    asm volatile {
        cvt.w.s r, x
        cvt.s.w r, r
        sub.s r, x, r
    }
    return r;
#else
    return Fraction(*p);
#endif
}
#define TRACK_FRACTION(x) FractionAt(&(x))
#else
#define TRACK_FRACTION(x) Fraction(x)
#endif

#ifdef VERSION_RELEASE
TrkFence *(TrkInfo_CollideWithFenceFunc)(Vec4 *from, Vec4 *to, Vec4 *normal)
#else
TrkFence *TrkInfo_CollideWithFenceFunc(Vec4 *from, Vec4 *to, Vec4 *normal, const char *file, s32 line)
#endif
{
#ifdef VERSION_RELEASE
    TrkCell *cell;
    s32 numLines;
    s32 bad;
    f32 fracX, fracZ;
    TrkFence *fence;
    s32 *p;
    u16 *index;
    TrkFence *fences;
    s32 n;
    char lines[25][80];
    Vec4 *b;
    Vec4 *vertices;
    s32 cellX, cellZ;
    TrkGrid *grid;
    Vec4 *a;
    s32 stepX, stepZ;
    s32 endX, endZ;
    f32 x0, z0, x1, z1;
    s32 distX, distZ;
    f32 error;
    s32 steps;
    f32 dx, dz;
#else
    TrkGrid *grid;
    Vec4 *vertices;
    Vec4 *a;
    Vec4 *b;
    TrkFence *fences;
    TrkFence *fence;
    TrkCell *cell;
    s32 *p;
    u16 *index;
    s32 n;
    s32 steps;
    s32 stepX, stepZ;
    s32 cellX, cellZ;
    s32 endX, endZ;
    s32 distX, distZ;
    s32 numLines;
    s32 bad;
    f32 dx, dz;
    f32 error;
    f32 x0, z0, x1, z1;
    f32 fracX, fracZ;
    char lines[25][80];
#endif

    x0 = from->x;
    z0 = from->z;
    grid = gpTrack->grid;
    x1 = to->x;
    vertices = grid->vertices;
    z1 = to->z;
#ifndef VERSION_RELEASE
    bad = 0;
    CLAMP_TO_TRACK(x0, x, 1);
    CLAMP_TO_TRACK(x1, x, 2);
    CLAMP_TO_TRACK(z0, z, 1);
    CLAMP_TO_TRACK(z1, z, 2);
    if (bad) {
        numLines = 0;
        sprintf(lines[numLines++], "CollideWithFence received bad data\n");
        sprintf(lines[numLines++], "worldPos1: %.3f %.3f %.3f %.3f\n", from->x, from->y, from->z, from->w);
        sprintf(lines[numLines++], "worldPos2: %.3f %.3f %.3f %.3f\n", to->x, to->y, to->z, to->w);
        sprintf(lines[numLines++], "Called from line %ld off file %s\n", line, file);
        if (gCallerFile) {
            sprintf(lines[numLines++], "Called from line %ld off file %s\n", gCallerLine, gCallerFile);
        }
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = numLines;
        ExceptionAlert();
    }
#endif
    x0 -= grid->boxMin.x;
    x1 -= grid->boxMin.x;
    z0 -= grid->boxMin.z;
    z1 -= grid->boxMin.z;
    cellX = FloatToInt(x0);
    cellZ = FloatToInt(z0);
    endX = FloatToInt(x1);
    endZ = FloatToInt(z1);
    distZ = endZ - cellZ;
    distX = endX - cellX;
    steps = Abs(distX) + Abs(distZ);
    if (steps) {
        fracX = TRACK_FRACTION(x0);
        fracZ = TRACK_FRACTION(z0);
        stepZ = grid->width;
        stepX = 1;
        dz = z1 - z0;
        dx = x1 - x0;
        if (dx < 0.0f) {
            dx = -dx;
            stepX = -1;
            fracX = 1.0f - fracX;
        }
        if (dz < 0.0f) {
            dz = -dz;
            fracZ = 1.0f - fracZ;
            stepZ = -stepZ;
        }
        error = (1.0f - fracX) * dz - (1.0f - fracZ) * dx;
    }
    fences = grid->fences;
    p = &grid->cells[cellX + grid->width * cellZ];
    while (steps-- >= 0) {
        cell = (TrkCell *)*p;
        if (cell) {
            n = cell->numFences;
            index = &cell->indices[cell->numPolygons];
            while (n-- > 0) {
                fence = &fences[*index++];
                if (TrkInfo_IsFenceCrossed(fence, vertices, from, to)) {
                    if (normal) {
                        a = &vertices[fence->vertices[0]];
                        b = &vertices[fence->vertices[1]];
                        normal->x = b->z - a->z;
                        normal->y = 0.0f;
                        normal->z = a->x - b->x;
                        normal->w = 0.0f;
                        Vec_Normalize3(normal, normal);
                    }
                    return fence;
                }
            }
        }
        if (error > 0.0f) {
            error -= dx;
            p += stepZ;
        } else {
            error += dz;
            p += stepX;
        }
    }
    return NULL;
}
#pragma fast_fptosi reset

s32 TrkInfo_IsPointOutOfWorld(Vec4 *position)
{
    TrkGrid *grid = gpTrack->grid;
    f32 x = position->x;
    f32 z = position->z;
    s32 out = 0;

    if (x < grid->boxMin.x) {
        out |= 1;
    } else if (x > grid->boxMax.x) {
        out |= 2;
    }
    if (z < grid->boxMin.z) {
        out |= 4;
    } else if (z > grid->boxMax.z) {
        out |= 8;
    }
    return out;
}

#ifdef VERSION_RELEASE
s32 TrkInfo_CollideWithMultipleFencesFunc(Vec4 *from, Vec4 *to, TrkFence **hits, Vec4 *normals)
{
#ifdef VERSION_RELEASE
    TrkGrid *grid;
    s32 *p;
    Vec4 *b;
    f32 dx, dz;
    TrkFence *fences;
    Vec4 *vertices;
    s32 distX, distZ;
    s32 endX, endZ;
    Vec4 *a;
    s32 isNew;
    TrkFence *fence;
    s32 steps;
    f32 fracX, fracZ;
    s32 stepX, stepZ;
    Vec4 *normal;
    f32 x0, z0, x1, z1;
    s32 n;
    u16 *index;
    s32 count;
    f32 error;
    s32 cellX, cellZ;
    TrkCell *cell;
#else
    TrkGrid *grid;
    Vec4 *vertices;
    Vec4 *a;
    Vec4 *b;
    TrkFence *fences;
    TrkFence *fence;
    TrkCell *cell;
    s32 *p;
    u16 *index;
    s32 n;
    s32 steps;
    s32 stepX, stepZ;
    s32 cellX, cellZ;
    s32 endX, endZ;
    s32 distX, distZ;
    s32 count;
    s32 isNew;
    f32 dx, dz;
    f32 error;
    f32 x0, z0, x1, z1;
    f32 fracX, fracZ;
    Vec4 *normal;
#endif

    z0 = from->z;
    x0 = from->x;
    grid = gpTrack->grid;
    vertices = grid->vertices;
    x1 = to->x;
    z1 = to->z;
    x0 -= grid->boxMin.x;
    x1 -= grid->boxMin.x;
    z0 -= grid->boxMin.z;
    z1 -= grid->boxMin.z;
    cellX = FloatToInt(x0);
    cellZ = FloatToInt(z0);
    endX = FloatToInt(x1);
    endZ = FloatToInt(z1);
    distX = endX - cellX;
    distZ = endZ - cellZ;
    steps = Abs(distX) + Abs(distZ);
    if (steps) {
        fracX = TRACK_FRACTION(x0);
        fracZ = TRACK_FRACTION(z0);
        dz = z1 - z0;
        dx = x1 - x0;
        stepZ = grid->width;
        stepX = 1;
        if (dx < 0.0f) {
            dx = -dx;
            stepX = -1;
            fracX = 1.0f - fracX;
        }
        if (dz < 0.0f) {
            dz = -dz;
            stepZ = -stepZ;
            fracZ = 1.0f - fracZ;
        }
        error = (1.0f - fracX) * dz - (1.0f - fracZ) * dx;
    }
    count = 0;
    fences = grid->fences;
    p = &grid->cells[cellX + grid->width * cellZ];
    while (steps-- >= 0) {
        cell = (TrkCell *)*p;
        if (cell) {
            index = &cell->indices[cell->numPolygons];
            n = cell->numFences;
            while (n-- > 0) {
                fence = &fences[*index++];
                if (TrkInfo_IsFenceCrossed(fence, vertices, from, to)) {
                    isNew = 1;
                    if (count && hits[0] == fence) {
                        isNew = 0;
                    }
                    if (isNew) {
                        if (normals) {
                            a = &vertices[fence->vertices[0]];
                            normal = &normals[count];
                            b = &vertices[fence->vertices[1]];
                            normal->x = b->z - a->z;
                            normal->y = 0.0f;
                            normal->z = a->x - b->x;
                            normal->w = 0.0f;
                            Vec_Normalize3(normal, normal);
                        }
                        hits[count++] = fence;
                        if (count == 2) {
                            return count;
                        }
                    }
                }
            }
        }
        if (error > 0.0f) {
            error -= dx;
            p += stepZ;
        } else {
            error += dz;
            p += stepX;
        }
    }
    return count;
}
#endif

#ifdef VERSION_RELEASE
s32 (TrkInfo_CollideBBoxWithFencesFunc)(Mat44 *matrix, Vec4 *offset, Vec4 *size, TrkFenceHit *contact)
#else
s32 TrkInfo_CollideBBoxWithFencesFunc(Mat44 *matrix, Vec4 *offset, Vec4 *size, TrkFenceHit *contact,
                                      const char *file, s32 line)
#endif
{
    TrkGrid *grid;
    s32 cellZ1;
    TrkFence *fence;
    TrkFence *fences;
    Vec4 *vertices;
    Vec4 *a;
    Vec4 *b;
    s32 *row;
    s32 *p;
    u16 *index;
    s32 bad, numLines, cellX0, cellZ0;
    s32 cellX1;
    TrkCell *cell;
    s32 x, numFences, i, n;
    s32 numContacts;
    f32 x0, z0, x1, z1;
    f32 up, down, lastUp, lastDown;
    TrkFence *list[MAX_FENCES];
    Vec4 lastCenter;
    Vec4 lastNormal;
    TrkFenceBox box;
    Vec4 bounds[2];
    Vec4 center;
    char lines[25][80];

    grid = gpTrack->grid;
    VU0_BoxBounds(bounds, matrix, offset, size);
    x0 = bounds[0].x;
    z0 = bounds[0].z;
    x1 = bounds[1].x;
    z1 = bounds[1].z;
#ifndef VERSION_RELEASE
    bad = 0;
    CLAMP_TO_TRACK(x0, x, 1);
    CLAMP_TO_TRACK(x1, x, 2);
    CLAMP_TO_TRACK(z0, z, 1);
    CLAMP_TO_TRACK(z1, z, 2);
    if (bad) {
        numLines = 0;
        sprintf(lines[numLines++], "CollideBBoxWithFences received bad data\n");
        sprintf(lines[numLines++], "worldPos1: %.3f %.3f\n", x0, z0);
        sprintf(lines[numLines++], "worldPos2: %.3f %.3f\n", x1, z1);
        sprintf(lines[numLines++], "Called from line %ld off file %s\n", line, file);
        if (gCallerFile) {
            sprintf(lines[numLines++], "Called from line %ld off file %s\n", gCallerLine, gCallerFile);
        }
        gSpecialInfoBuffer = lines;
        gSpecialInfoBufferLineNumber = numLines;
        ExceptionAlert();
    }
#endif
    x0 -= grid->boxMin.x;
    x1 -= grid->boxMin.x;
    z0 -= grid->boxMin.z;
    z1 -= grid->boxMin.z;
    cellX0 = FloatToInt(x0);
    cellZ0 = FloatToInt(z0);
    cellX1 = FloatToInt(x1);
    cellZ1 = FloatToInt(z1);

    numFences = 0;
    fences = grid->fences;
    row = &grid->cells[cellX0 + grid->width * cellZ0];
    for (; cellZ0 <= cellZ1; cellZ0++) {
        p = row;
        for (x = cellX0; x <= cellX1; x++) {
            cell = (TrkCell *)*p;
            if (cell) {
                index = &cell->indices[cell->numPolygons];
                n = cell->numFences;
                while (n-- > 0) {
                    fence = &fences[*index++];
                    if (!(fence->mark & FENCE_LISTED)) {
                        if (numFences == MAX_FENCES) {
                            goto listed;
                        }
                        fence->mark |= FENCE_LISTED;
                        list[numFences++] = fence;
                    }
                }
            }
            p++;
        }
        row += grid->width;
    }
    if (numFences == 0) {
        return 0;
    }
listed:
    box.constants.x = 1.0f;
    box.constants.z = 0.001f;
    Vec_TransformLoaded2(&center, offset);
    VU0_StartBoxTests(size, &box);
    vertices = grid->vertices;
    box.normal.y = 0.0f;
    box.normal.w = 0.0f;
    box.up.x = 0.0f;
    box.up.z = 0.0f;
    numContacts = 0;
    for (i = 0; i <= numFences; i++) {
        CopyQuad(&lastCenter, &box.center);
        CopyQuad(&lastNormal, &box.normal);
        lastUp = up;
        lastDown = down;
        if (i < numFences) {
            fence = list[i];
            fence->mark &= ~FENCE_LISTED;
            switch (fence->flags & FENCE_ABOVE) {
            case FENCE_ABOVE_HEIGHT:
                up = 0.03125f * (f32)(fence->height + 1);
                break;
            case 0:
                up = 32.0f;
                break;
            default:
                up = 0.0f;
                break;
            }
            switch (fence->flags & FENCE_BELOW) {
            case FENCE_BELOW_HEIGHT:
                down = 0.03125f * (f32)(fence->height + 1);
                break;
            case 0:
                down = 32.0f;
                break;
            default:
                down = 0.0f;
                break;
            }
            a = &vertices[fence->vertices[0]];
            b = &vertices[fence->vertices[1]];
            box.up.y = 0.5f * (up + down);
            box.center.x = 0.5f * (b->x + a->x);
            box.along.x = 0.5f * (b->x - a->x);
            box.center.y = 0.5f * (up + (b->y + a->y) - down);
            box.along.y = 0.5f * (b->y - a->y);
            box.center.z = 0.5f * (b->z + a->z);
            box.along.z = 0.5f * (b->z - a->z);
            box.normal.x = b->z - a->z;
            box.normal.z = a->x - b->x;
            box.delta.x = box.center.x - center.x;
            box.delta.y = box.center.y - center.y;
            box.delta.z = box.center.z - center.z;
            box.rows[0].x = box.up.x;
            box.rows[1].x = box.up.y;
            box.rows[2].x = box.up.z;
            box.rows[0].y = box.along.x;
            box.rows[1].y = box.along.y;
            box.rows[2].y = box.along.z;
            box.rows[0].z = box.delta.x;
            box.rows[1].z = box.delta.y;
            box.rows[2].z = box.delta.z;
        }
        VU0_Nop();
        if (i) {
            if (VU0_BoxTestResult()) {
                Vec_Normalize3(&contact->normal, &lastNormal);
                VU0_GetContact(contact, &lastCenter);
                contact->fence = list[i - 1];
                contact->above = lastUp;
                contact->below = lastDown;
                contact++;
                numContacts++;
                if (numContacts == MAX_FENCE_HITS) {
                    break;
                }
            }
        }
        if (i < numFences) {
            VU0_TestBox(&box);
        }
    }
    return numContacts;
}

s32 TrkInfo_FindIndexClosestPoint(Vec4 *position)
{
    s32 low;
    TrkCurvePoint *points;
    TrkCurvePoint *point;
    s32 count;
    s32 high, middle;
    s32 best;
    s32 index;
    s32 step;
    s32 done;
    f32 bestDistance;
    f32 px, py, pz;
    f32 x, y, z;

    px = position->x;
    py = position->y;
    pz = position->z;
    y = 0.0f;
    count = gpTrack->curve->numPoints;
    points = gpTrack->curve->points;
    high = count - 1;
    low = 0;
    while (low < high - 1) {
        middle = (low + high) / 2;
        if (points[points[middle].byX].x > px) {
            high = middle;
        } else {
            low = middle;
        }
    }
    best = points[low].byX;
    point = &points[best];
    x = point->x - px;
    z = point->z - pz;
    if (!(py < 0.0f)) {
        y = point->y - py;
    }
    bestDistance = x * x + y * y + z * z;
    step = 1;
    done = 0;
    do {
        low += step;
        if ((u32)low < count) {
            index = points[low].byX;
            point = &points[index];
            x = point->x - px;
            if (!(py < 0.0f)) {
                y = point->y - py;
            }
            z = point->z - pz;
            x *= x;
            if (x < bestDistance) {
                x += y * y + z * z;
                if (x < bestDistance) {
                    bestDistance = x;
                    best = index;
                }
                goto near;
            }
        }
        done |= 1 << ((u32)step >> 31);
        goto turn;
near:
        if (done) {
            step = (step >> 31) * 2 + 1;
        } else {
turn:
            step = -(step + ((step >> 31) * 2 + 1));
        }
    } while (done != 3);
    return best;
}

s32 TrkInfo_CurvePos(s32 index, Vec4 *position)
{
    index %= gpTrack->curve->numPoints;
    position->x = gpTrack->curve->points[index].x;
    position->y = gpTrack->curve->points[index].y;
    position->z = gpTrack->curve->points[index].z;
    position->w = 1.0f;
    return gpTrack->curve->points[index].segment;
}

s32 TrkInfo_FindIndexClosestPointAndSegment(Vec4 *position, s32 *segment)
{
    s32 index = TrkInfo_FindIndexClosestPoint(position);

    if (segment) {
        *segment = gpTrack->curve->points[index].segment;
    }
    return index;
}

s32 TrkInfo_FindNbPointsOnCurve(void)
{
    return gpTrack->curve->numPoints;
}

s32 TrkInfo_FindClosestSegmentIndex(Vec4 *position)
{
    TrkInfo *track = gpTrack;
    TrkSlice *slice;
    s32 i;
    s32 best;
    f32 distance;
    f32 nearest;
    Vec4 squares;

    nearest = 1073741824.0f;
    slice = track->slices;
    for (i = track->numSlices; i > 0; i--, slice++) {
        Vec_SquareDifference(&squares, position, &slice->position);
        distance = squares.x + squares.y + squares.z;
        if (distance < nearest) {
            nearest = distance;
            best = i;
        }
    }
    return track->numSlices - best;
}

GLOBAL(TrkSun gDefaultSun);
GLOBAL(s32 ipEnvironmentTextureDescriptors_s[4][2]);
GLOBAL(const char *gCallerFile);
GLOBAL(f32 fSkyLayersAdditionalRotation_s);
GLOBAL(f32 fSkyLayersAdditionalRotationSpeed_s);
GLOBAL(f32 fLowerSkyLayerTranslucencyLevel_s);
GLOBAL(s32 ipLayerTable_s[SKY_LAYERS]);
GLOBAL(DS_Batch *spTrkInfo_RestoreEnvironmentStatesBatch_s);
GLOBAL(DS_Batch *spClippedEnvironmentStatesBatch_s);
GLOBAL(DS_Batch *spNonClippedEnvironmentStatesBatch_s);
GLOBAL(DS_Batch *sppClippedRenderingStatesBatch_s[9]);
GLOBAL(DS_Batch *sppNonClippedRenderingStatesBatch_s[9]);
GLOBAL(DS_Batch *sppClippedEnvironmentStatesBatchBuffer_s[2][2]);
GLOBAL(DS_Batch *sppNonClippedEnvironmentStatesBatchBuffer_s[2][2]);
GLOBAL(DS_Batch *sppClippedRenderingStatesBatchBuffer_s[2][2][9]);
GLOBAL(DS_Batch *sppNonClippedRenderingStatesBatchBuffer_s[2][2][9]);
GLOBAL(OL_Object *gpPanoramaMesh);
GLOBAL(void *gpTrackMesh);
GLOBAL(s32 gAnimationTickCounter);
GLOBAL(TrkInfo *gpTrack);
GLOBAL(TrkSun *gpSun);
GLOBAL(TX_Texture *sppEnvironmentTextures_g[4]);
GLOBAL(f32 gfTrackSkyRadius);
GLOBAL(Vec4 gxTrackSkyCenter);
GLOBAL(TrkPoly *gpDrivablePolygons);
GLOBAL(Vec4 *gpDrivableVertices);
GLOBAL(s32 gCallerLine);
