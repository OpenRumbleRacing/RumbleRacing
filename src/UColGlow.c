/*
 * This file draws the glows of the game, for example the light around a lamp or an effect. At
 * the start, it makes the shapes of the glows: discs and stars. Other modules put glows in a
 * list during the frame. Then this file reads the list and adds each glow to the display list
 * with its position, size, angle and colors. The race and the front end use this file.
 */

#include "ucolglow.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "llprims.h"
#include "ucirc.h"
#include "umath.h"
#include "uviewprt.h"
#include "ucamera.h"
#ifdef VERSION_RELEASE
#include "utrkvis.h"
#endif

typedef struct {
    u32 *packet;
    s32  size;
} GlowStrip;

#define GLOW_SHAPES 13

typedef struct {
    GlowStrip strips[GLOW_SHAPES];
    s32       count;
} GlowStripList;
ASSERT_SIZE(GlowStripList, 0x6C);

typedef struct {
    u32 vifTransform;
    f32 position[4];
    f32 axisX[4];
    f32 axisY[4];
    f32 size[4];
    u32 vifColors;
    u32 innerColor;
    u32 outerColor;
} GlowScratch;
ASSERT_SIZE(GlowScratch, 0x50);

#define GLOW_SCRATCH ((GlowScratch *)0x70000000)

extern GlowStripList gGlowStripList;
#ifdef VERSION_RELEASE
extern DS_Batch *spGlow_StatesBatch_s;
extern DS_Batch *spGlow_OnTopStatesBatch_s;
extern DS_Batch *spGlow_RestoreStatesBatch_s;
#endif
extern u32   gGlowLoadMatrixVifPacket[4];
extern u8    GlowStartLdMat[];
extern Mat44 gmat44fltIdentity;

STATIC void ColGlow_MakeShapes(void);

static inline f32 ColGlow_Sin(f32 angle)
{
    return MA_fpSinTable_g[FloatToInt(ANGLE_UNITS * angle) & 0x3FFF];
}

static inline f32 ColGlow_Cos(f32 angle)
{
    return MA_fpSinTable_g[FloatToInt(4096.0f + ANGLE_UNITS * angle) & 0x3FFF];
}

static inline s32 VM_GetLOD(VM_Viewport *viewport, f32 depth, f32 *ratio)
{
    f32 *distances = viewport->lodDistances;

    if (depth < distances[1]) {
        if (depth < distances[0]) {
            if (depth < 0.0f) {
                *ratio = 0.0f;
            } else {
                *ratio = depth * distances[3];
            }
            return 0;
        }
        return 1;
    }
    if (depth < distances[2]) {
        return 2;
    }
    return 3;
}

#ifdef VERSION_RELEASE
static inline void DL_CopyAndAddBatch(DS_Batch *batch)
{
    if (batch->poolMark) {
        DL_vCopyAndAddDataToDisplayList(batch, batch->poolMark);
    }
}
#endif

#ifdef __MWERKS__
static inline void Vec_TransformPointLoaded(void *d, const void *v)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        vmulax.xyzw ACC, vf1, vf9x
        vmadday.xyzw ACC, vf2, vf9y
        vmaddaz.xyzw ACC, vf3, vf9z
        vmaddw.xyzw vf10, vf4, vf0w
        sqc2 vf10, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_TransformPointLoaded(void *d, const void *v)
{
    Vec4 point = *(const Vec4 *)v;

    point.w = 1.0f;
    Vec_TransformLoaded(d, &point);
}
#endif

void ColGlow_InitModule(void)
{
    s32 i;

    gGlowStripList.count = 0;
    for (i = 0; i < GLOW_SHAPES; i++) {
        gGlowStripList.strips[i].packet = NULL;
    }
    ColGlow_MakeShapes();
    gCurrentGlowDefsThisFrame = NULL;
#ifdef VERSION_RELEASE
    spGlow_StatesBatch_s = DS_spGetUnusedBatchFromPool();
    spGlow_OnTopStatesBatch_s = DS_spGetUnusedBatchFromPool();
    spGlow_RestoreStatesBatch_s = DS_spGetUnusedBatchFromPool();
    spGlow_OnTopStatesBatch_s->poolMark = 0;
    DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(1));
    DS_RecordBatch(spGlow_OnTopStatesBatch_s);
    spGlow_RestoreStatesBatch_s->poolMark = 0;
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(2));
    DS_RecordBatch(spGlow_RestoreStatesBatch_s);
#endif
}

void ColGlow_CloseModule(void)
{
    s32 i;

#ifdef VERSION_RELEASE
    DS_ReleaseBatch(spGlow_StatesBatch_s);
    DS_ReleaseBatch(spGlow_OnTopStatesBatch_s);
    DS_ReleaseBatch(spGlow_RestoreStatesBatch_s);
#endif
    for (i = 0; i < gGlowStripList.count; i++) {
        Circular_MemFreeFunc(gGlowStripList.strips[i].packet);
    }
}

void ColGlow_RenderAllGlowInCurrentList(VM_Viewport *viewport)
{
    s32 n;
    GlowScratch *scratch;
    s32 star;
    f32 s;
    s32 index;
    s32 disc;
    Vec4 position;
    f32 *table;
    s32 lod;
    s32 onTop;
    f32 size;
    f32 ratio;
    GlowDef *def;
    f32 c;
    s32 halo;
    s32 shape;
    Camera *camera;
    GlowStrip *strip;
#ifdef VERSION_RELEASE
    s32 sorted;
    DS_Batch *batch;
#endif

#ifdef VERSION_RELEASE
    sorted = -1;
#endif
    if (gCurrentGlowDefsThisFrame && gCurrentGlowDefsThisFrame->count > 0) {
#ifdef VERSION_RELEASE
        spGlow_StatesBatch_s->poolMark = 0;
#else
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
#endif
        if (viewport) {
            camera = viewport->camera;
            Camera_SetupTransformation(camera, &camera->world);
            Mat_Load(&camera->worldToView);
            DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
            DS_EnableTransform(DS_TO_SCREEN, 1);
            DS_SetTransform(DS_TO_GS_CLIP, &camera->toGSClip);
            DS_EnableTransform(DS_TO_GS_CLIP, 1);
        } else {
            Mat_Load(&gmat44fltIdentity);
            DS_SetTransform(DS_TO_SCREEN, &PR_gspCurrentPrimitiveMgr->toScreen);
            DS_EnableTransform(DS_TO_SCREEN, 1);
            DS_SetTransform(DS_TO_GS_CLIP, &PR_gspCurrentPrimitiveMgr->toGSClip);
            DS_EnableTransform(DS_TO_GS_CLIP, 1);
        }
        DS_SetAlpha((u64)0x80 << 32 | ALPHA_ADD);
        DS_SetZMask(1);
        DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
#ifdef VERSION_RELEASE
        batch = spGlow_StatesBatch_s;
        DS_RecordBatch(batch);
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        DL_CopyAndAddBatch(spGlow_StatesBatch_s);
#else
        DS_vAddChangingStates();
        DS_FlushStates();
#endif
        DL_vAddDataToDisplayList(gGlowLoadMatrixVifPacket, 1);

        scratch = GLOW_SCRATCH;
        scratch->vifTransform = 0x6C04C000;
        scratch->position[3] = 1.0f;
        scratch->axisX[2] = 0.0f;
        scratch->axisX[3] = 0.0f;
        scratch->axisY[2] = 0.0f;
        scratch->axisY[3] = 0.0f;
        scratch->size[2] = 0.0f;
        scratch->size[3] = 0.0f;
        scratch->vifColors = 0x6E02C004;
        onTop = 0;
again:
        def = gCurrentGlowDefsThisFrame->defs;
        for (n = gCurrentGlowDefsThisFrame->count; n > 0; n--, def++) {
            if (!(def->onTop ^ onTop)) {
                Vec_TransformPointLoaded(&position, &def->position);
                if (position.z > 0.0f) {
#ifdef VERSION_RELEASE
                    if (def->sorted) {
                        DL_vSetCurrentDisplayList(1);
                        DL_vSetDisplayListPosition(DL_SORTED, position.z);
                        if (onTop) {
                            DL_AddBatch(spGlow_OnTopStatesBatch_s);
                        }
                        DL_CopyAndAddBatch(spGlow_StatesBatch_s);
                        DL_vAddDataToDisplayList(gGlowLoadMatrixVifPacket, 1);
                        sorted = 0;
                    } else if (sorted != -1) {
                        DL_vSetCurrentDisplayList(1);
                        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
                        sorted = -1;
                    }
#endif
                    if (def->angle != 0.0f) {
                        table = MA_fpSinTable_g;
                        index = FloatToInt(ANGLE_UNITS * def->angle);
                        s = table[index & 0x3FFF];
                        c = table[(index + 0x1000) & 0x3FFF];
                    } else {
                        s = 0.0f;
                        c = 1.0f;
                    }
                    scratch->position[0] = position.x;
                    scratch->position[1] = position.y;
                    scratch->position[2] = position.z;
                    scratch->axisX[0] = c;
                    scratch->axisX[1] = s;
                    scratch->axisY[0] = -s;
                    scratch->axisY[1] = c;
                    scratch->size[0] = def->innerRadius;
                    scratch->size[1] = def->outerRadius;
                    scratch->innerColor = def->innerColor;
                    scratch->outerColor = def->outerColor;
                    shape = def->shape;
                    if (shape & 0x80) {
                        if (onTop) {
                            lod = 0;
                        } else {
                            lod = VM_GetLOD(viewport, position.z, &ratio);
                        }
                        scratch->innerColor = def->innerColor;
                        scratch->outerColor = def->outerColor;
                        disc = shape & 3;
                        if (disc) {
                            scratch->size[0] = 0.0f;
                            scratch->size[1] = 0.5f * (def->innerRadius * disc);
                            DL_vCopyAndAddDataToDisplayList(scratch, sizeof(GlowScratch) / 16);
                            strip = &gGlowStripList.strips[3 - lod];
                            DL_vAddDataToDisplayList(strip->packet, strip->size);
                        }
                        star = shape >> 2 & 7;
                        if (star) {
                            scratch->size[0] = def->innerRadius;
                            scratch->size[1] = 1.5f * def->innerRadius;
                            DL_vCopyAndAddDataToDisplayList(scratch, sizeof(GlowScratch) / 16);
                            strip = &gGlowStripList.strips[star + 3];
                            DL_vAddDataToDisplayList(strip->packet, strip->size);
                        }
                        halo = shape >> 5 & 3;
                        if (halo) {
                            size = 0.4f * (def->innerRadius * halo);
                            scratch->size[0] = size;
                            scratch->size[1] = 0.015625f + size;
                            DL_vCopyAndAddDataToDisplayList(scratch, sizeof(GlowScratch) / 16);
                            strip = &gGlowStripList.strips[3 - lod];
                            DL_vAddDataToDisplayList(strip->packet, strip->size);
                            scratch->size[1] = size - 0.015625f;
                            DL_vCopyAndAddDataToDisplayList(scratch, sizeof(GlowScratch) / 16);
                            DL_vAddDataToDisplayList(strip->packet, strip->size);
                        }
                    } else {
                        scratch->size[0] = def->innerRadius;
                        scratch->size[1] = def->outerRadius;
                        scratch->innerColor = def->innerColor;
                        scratch->outerColor = def->outerColor;
                        DL_vCopyAndAddDataToDisplayList(scratch, sizeof(GlowScratch) / 16);
                        strip = &gGlowStripList.strips[shape];
                        DL_vAddDataToDisplayList(strip->packet, strip->size);
                    }
#ifdef VERSION_RELEASE
                    if (def->sorted) {
                        DL_AddBatch(spGlow_RestoreStatesBatch_s);
                    }
#endif
                }
            }
        }
        if (!onTop) {
            onTop = 1;
#ifdef VERSION_RELEASE
            DL_vSetCurrentDisplayList(1);
            DL_vSetDisplayListPosition(DL_LAST, 0.0f);
            DL_AddBatch(spGlow_OnTopStatesBatch_s);
#else
            DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(1));
            DS_vAddChangingStates();
            DS_FlushStates();
#endif
            goto again;
        }
#ifdef VERSION_RELEASE
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        DL_AddBatch(spGlow_RestoreStatesBatch_s);
#else
        DS_SetZMask(0);
        DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(2));
        DS_vAddChangingStates();
        DS_FlushStates();
#endif
    }
}

STATIC GlowVertex *ColGlow_AddVertex(GlowVertex *out, s32 *pos, u32 color)
{
    out->x = pos[0];
    out->y = pos[1];
    out->z = pos[2];
    out->flags = color;
    return out + 1;
}

STATIC GlowVertex *ColGlow_StartGlowStrip(s32 shape, s32 count)
{
    u32 *packet;

    gGlowStripList.count++;
    packet = Circular_MemAllocFunc((count + 2) * sizeof(GlowVertex), 2, 0x10);
    gGlowStripList.strips[shape].packet = packet;
    gGlowStripList.strips[shape].size = count + 2;
    packet[0] = (count + 1) << 16 | 0x6C00C006;
    packet[1] = count | 0x8000;
    packet[2] = 0x20264000;
    packet[3] = 0x41;
    packet[4] = 0;
    return (GlowVertex *)(packet + 5);
}

STATIC void ColGlow_EndGlowStrip(u32 *packet)
{
    packet[0] = 0x17000000;
    packet[1] = 0;
    packet[2] = 0;
}

STATIC void ColGlow_CreateRing(s32 shape, s32 sides)
{
    GlowVertex *out;
    s32 i;
    s32 flags;
    f32 angle;
    f32 pos[4];

    out = ColGlow_StartGlowStrip(shape, (sides + 1) * 2);
    flags = 2;
    for (i = 0; i <= sides; i++) {
        angle = 2.0f * PI / sides * i;
        pos[0] = ColGlow_Cos(angle);
        pos[1] = ColGlow_Sin(angle);
        pos[2] = 0.0f;
        out = ColGlow_AddVertex(out, (s32 *)pos, flags | 1);
        out = ColGlow_AddVertex(out, (s32 *)pos, flags);
        flags = 0;
    }
    ColGlow_EndGlowStrip((u32 *)out);
}

STATIC void ColGlow_CreateStarSmooth(s32 shape, s32 points)
{
    GlowVertex *out;
    s32 i;
    s32 j;
    s32 done;
    f32 base;
    s32 flags;
    f32 angle;
    f32 radius;
    f32 step;
    f32 pos[4];

    out = ColGlow_StartGlowStrip(shape, points * 7 * 2);
    for (i = 0; i < points; i++) {
        step = PI;
        flags = 2;
        angle = step / points;
        base = PI / 2.0f + angle * i;
        for (j = 0; j <= 4; j++) {
            angle = base + PI / 2.0f * j;
            if (j & 1) {
                radius = 0.03125f;
            } else {
                radius = 1.0f;
            }
            pos[0] = radius * ColGlow_Cos(angle);
            pos[1] = radius * ColGlow_Sin(angle);
            pos[2] = 0.0f;
            out = ColGlow_AddVertex(out, (s32 *)pos, flags | 1);
            out = ColGlow_AddVertex(out, (s32 *)pos, flags);
            flags = 0;
        }
        j = 0;
        flags = 2;
        done = 0;
        do {
            if (j == 2) {
                j++;
            } else if (j == 4) {
                done = 1;
                j = 2;
            }
            angle = base + PI / 2.0f * j;
            if (j & 1) {
                radius = 0.03125f;
            } else {
                radius = 1.0f;
            }
            pos[0] = radius * ColGlow_Cos(angle);
            pos[1] = radius * ColGlow_Sin(angle);
            pos[2] = 0.0f;
            out = ColGlow_AddVertex(out, (s32 *)pos, flags | 1);
            if (j == 1) {
                flags = 0;
            }
            j++;
        } while (!done);
    }
    ColGlow_EndGlowStrip((u32 *)out);
}

STATIC void ColGlow_MakeShapes(void)
{
    gGlowLoadMatrixVifPacket[0] = 0x14000000 | (u32)GlowStartLdMat >> 3;
    gGlowLoadMatrixVifPacket[1] = 0;
    gGlowLoadMatrixVifPacket[2] = 0;
    gGlowLoadMatrixVifPacket[3] = 0;
    ColGlow_CreateRing(8, 3);
    ColGlow_CreateRing(9, 4);
    ColGlow_CreateRing(10, 5);
    ColGlow_CreateRing(11, 6);
    ColGlow_CreateRing(12, 8);
    ColGlow_CreateRing(0, 10);
    ColGlow_CreateRing(1, 16);
    ColGlow_CreateRing(2, 24);
    ColGlow_CreateRing(3, 32);
    ColGlow_CreateStarSmooth(4, 1);
    ColGlow_CreateStarSmooth(5, 2);
    ColGlow_CreateStarSmooth(6, 3);
    ColGlow_CreateStarSmooth(7, 4);
}

GLOBAL(u32 gGlowLoadMatrixVifPacket[4]);
GLOBAL(GlowStripList gGlowStripList);
GLOBAL(GlowDefList *gCurrentGlowDefsThisFrame);
GLOBAL(u8 gGlowDefsThisFrame[0x1E10]);
