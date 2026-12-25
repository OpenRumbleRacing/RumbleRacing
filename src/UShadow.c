/*
 * This file draws the detailed shadow of an object on the track. First, it draws the object
 * from above into a small part of the frame buffer. Then it finds the track polygons below the
 * object and draws the shadow on them as a texture. The distance to the camera sets the size
 * of the shadow texture. The file also calculates how dark a shadow is, and the simple shadow
 * module uses the same calculation.
 */

#include "types.h"
#include "ucirc.h"
#include "lldisst.h"
#include "dsregs.h"
#include "lllist.h"
#include "ps2hw.h"
#include "llprims.h"
#include "ushadow.h"
#include "sce.h"
#include "utrkinfo.h"
#include "uviewprt.h"
#include "ucamera.h"

extern s32 gNumPlayers;

extern u8 VA_gsVMemoryMgr[0x410];

void VA_vMemoryMgrFree(void *mgr, void *data);

typedef struct {
    u8             clut[256][4];
    TrkCell    *cells[20];
    u8             unk_450[0x28];
    s32            vram;
    Camera        *camera;
    s32            unk_480;
    ShadowPolygon *polygons;
    s32            maxPolygons;
    s32            numPolygons;
    Vec4           min;
    Vec4           max;
    Vec4           minStart;
    Vec4           maxStart;
    Vec4           scale;
    Vec4           center;
    f32            radius;
    u8             clipping;
    u8             unk_4F5[3];
    f32            alpha;
    f32            alphaScale;
    s32            width;
    s32            height;
    u8             inScratchpad;
    u8             unk_509[3];
    f32            groundOffset;
    s32            displayList;
    u8             unk_514[0xC];
} SH_ShadowMgr;
ASSERT_SIZE(SH_ShadowMgr, 0x520);

extern SH_ShadowMgr       *SH_gspCurrentShadowMgr;
extern s32                 SH_gipShadowSizes[4][2];
extern s32                 gSequenceCounters[8];
extern s32                 gPrimitiveCounters[8];
extern s32                 gFrameIndex;
extern s16                 gOdev;

s32  VA_iMemoryMgrAlloc(void *mgr, s32 blocks);

void OL_vUpdateCounters(OL_Element *element);

void Camera_SetYawPitchRoll(Camera *camera, s32 update, f32 yaw, f32 pitch, f32 roll);
void Camera_SetViewport(f32 x, f32 y, f32 w, f32 h, Camera *camera, s32 update);
void Camera_SetAspectRatio(Camera *camera, f32 x, f32 y, s32 update);

#define SH_FRAME_BLOCK (gFrameIndex & 1 ? 0x700 : 0)

#define GS_FRAME(page, width, psm, mask) ((s64)(page) | (s64)(width) << 16 | (s64)(psm) << 24 | (s64)(mask) << 32)
#define GS_TEX0(block, width, psm, tw, th, tcc, clut, load)                                                         \
    ((s64)(clut) << 37 |                                                                                            \
     ((s64)(th) << 30 | ((s64)(tw) << 26 | ((s64)(width) << 14 | (s64)(psm) << 20 | (s64)(block))) |                 \
      (s64)(tcc) << 34) |                                                                                            \
     (s64)(load) << 61)

static inline void SH_SetFrame(s32 block, s32 width, s32 psm, u32 mask)
{
    s32 page = block >> 5;
    s32 fbw = (width + 63) / 64;
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->frame = GS_FRAME(page, fbw, psm, mask);
    context->changed |= DS_CTX_FRAME;
    context++;
    context->frame = GS_FRAME(page, fbw, psm, mask);
    context->changed |= DS_CTX_FRAME;
}

#define SH_CentreXYOffset(width, height) \
{ \
    s32 x; \
    s32 y; \
    DS_Context *context; \
    y = 0x800 - (height) / 2; \
    x = 0x800 - (width) / 2; \
    y <<= 4; \
    x <<= 4; \
    context = DS_gspCurrentDisplayState->contexts; \
    context->xyoffset = (s64)x | (s64)y << 32; \
    context->changed |= DS_CTX_XYOFFSET; \
    context++; \
    context->xyoffset = (s64)x | (s64)y << 32; \
    context->changed |= DS_CTX_XYOFFSET; \
}

static inline void SH_SetXYOffset(s32 ofx, s32 ofy, s32 half)
{
    s16 y0;
    DS_Context *context;
    s16 x0;
    s32 y;
    s32 x;

    y = (y0 = ofy) & 0xFFFF;
    x = (x0 = ofx) & 0xFFFF;
    context = DS_gspCurrentDisplayState->contexts;
    y += half << 3;
    context->xyoffset = (s64)x | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
    context++;
    context->xyoffset = (s64)x | (s64)y << 32;
    context->changed |= DS_CTX_XYOFFSET;
}

static inline s32 SH_WidthBit(s32 x)
{
#ifdef __MWERKS__
    register s32 n;

    asm {
        .set noreorder
        plzcw n, x
        .set reorder
    }
    n = 30 - n;
    return n;
#else
    return HighestBit(x);
#endif
}

static inline s32 SH_IsPower(s32 x, s32 n)
{
    return x == 1 << n;
}

static inline s32 SH_WidthLog2(s32 x)
{
    s32 n = SH_WidthBit(x);

    if (SH_IsPower(x, n)) {
        return n;
    }
    return n + 1;
}

static inline s32 SH_HeightLog2(s32 x)
{
    s32 n = HighestBit(x);

    if (SH_IsPower(x, n)) {
        return n;
    }
    return n + 1;
}

static inline void SH_SetShadowTexture(s32 width, s32 height, s32 clut)
{
    s32 tbw = (width + 63) / 64;
    s32 tw = SH_WidthLog2(width);
    s32 th = SH_HeightLog2(height);
    DS_Context *context = DS_gspCurrentDisplayState->contexts;

    context->tex0 = GS_TEX0(0, tbw, 0x1B, tw, th, 1, clut, 1);
    context->textureRegs = 4;
    context->changed |= DS_CTX_TEXTURE;
    context++;
    context->tex0 = GS_TEX0(0, tbw, 0x1B, tw, th, 1, clut, 1);
    context->textureRegs = 4;
    context->changed |= DS_CTX_TEXTURE;
}

#ifdef __MWERKS__
static inline void SH_SetTransform(s32 index, const Mat44 *s)
{
    if (!s) {
        Mat44 *m = &DS_GetCurrentDisplayState()->transforms[index].matrix;
        asm {
            .set noreorder
            pand $8, $0, $0
            lui $8, 0x3F80
            sq $8, 0(m)
            pextlw $8, $8, $0
            sq $8, 0x10(m)
            pextlw $9, $0, $8
            sq $9, 0x20(m)
            pextlw $9, $8, $0
            sq $9, 0x30(m)
            .set reorder
        }
    } else {
        Mat44 *m = &DS_GetCurrentDisplayState()->transforms[index].matrix;
        asm {
            .set noreorder
            lq $8, 0(s)
            lq $9, 0x10(s)
            sq $8, 0(m)
            lq $8, 0x20(s)
            sq $9, 0x10(m)
            lq $9, 0x30(s)
            sq $8, 0x20(m)
            sq $9, 0x30(m)
            .set reorder
        }
    }
    DS_gspCurrentDisplayState->changed |= 1 << index;
}
#else
#define SH_SetTransform DS_SetTransform
#endif

STATIC void SH_vManageContextualFadingLODDistance(f32 *start, f32 *end)
{
    if (gNumPlayers > 1) {
        *end = *start + 0.25f * (*end - *start);
    }
}

STATIC void SH_vSetShadowSize(s32 width, s32 height)
{
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;

    mgr->width = width;
    mgr->height = height;
    Camera_SetFieldOfView(mgr->camera, 0, 0.31415927f);
    Camera_SetFrameBuffer(mgr->camera, 0, mgr->width, mgr->height, 1.0f, 1.0f);
    Camera_SetViewport(0.0f, 0.0f, mgr->width, mgr->height, mgr->camera, 0);
    Camera_SetAspectRatio(mgr->camera, mgr->width / mgr->height, 1.0f, 0);
}

static inline f32 SH_Near(VM_Viewport *v) { return v->lodDistances[0]; }
static inline f32 SH_Far(VM_Viewport *v) { return v->lodDistances[1]; }

STATIC void SH_vSetShadowSizeFromLOD(Camera *camera, Vec4 *position)
{
    VM_Viewport *viewport = VM_gspCurrentViewportMgr->spCurrent;
    f32 start = SH_Near(viewport) / 2.0f;
    f32 end = SH_Far(viewport);
    f32 distance;
    s32 lod;

    distance = Camera_GetVectorDistanceAlongZAxis(camera, position);
    if (!(distance < end)) {
        lod = 3;
    } else if (distance < start) {
        lod = 0;
    } else {
        lod = FloatToInt(4.0f * ((distance - start) / (end - start)));
    }
    SH_vSetShadowSize(SH_gipShadowSizes[lod][0], SH_gipShadowSizes[lod][1]);
}

STATIC void SH_vSetupDisplayList(void)
{
    DL_vSetCurrentDisplayList(SH_gspCurrentShadowMgr->displayList);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
}

STATIC void SH_vClearShadowPolysBuffer(void)
{
    SH_gspCurrentShadowMgr->numPolygons = 0;
}

STATIC void SH_vAddShadowPolysToDisplayList(Camera *camera, f32 radius)
{
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;
    s32 color[4];
    s32 alpha;
    f32 z;

    Camera_SetTransformationMatrix(camera, NULL);
    switch (mgr->clipping) {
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
    }
    DS_SetVuProgram(VU_PRELIT);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    z = camera->toScreen.row[3].z;
    camera->toScreen.row[3].z = z + 160.0f * (1.0f / 305.0f * camera->distance);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    camera->toScreen.row[3].z = z;
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    Shadow_SetTex1(camera->mipL, camera->mipK);
    DS_SetClamp(5);
    DS_SetAlpha(ALPHA_ABCD(2, 1, 0, 1));
    SH_SetShadowTexture(mgr->width, mgr->height, mgr->vram);
    DS_SetFba(1);
    SH_SetFrame(SH_FRAME_BLOCK, 512, 0, 0x7F000000);
    DS_SetTest(TEST_ALPHA(6, 0x40, 3) | TEST_DATE | TEST_Z(2));
    DS_vAddChangingStates();
    DS_FlushStates();
    alpha = FloatToInt(mgr->alpha * mgr->alphaScale) & 0xFF;
    color[0] = 128;
    color[1] = 128;
    color[2] = 128;
    color[3] = alpha;
    VP_iBuildAndAddVUData_TriQuads(NULL, 0, mgr->polygons, mgr->numPolygons, color);
    SH_SetFrame(SH_FRAME_BLOCK, 512, 1, 0xFF000000);
    DS_SetFba(0);
    DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(2));
    DS_vAddChangingStates();
    DS_FlushStates();
}

static inline TrkPoly *SH_GetPolygon(s32 index)
{
    return &gpDrivablePolygons[index];
}

STATIC u8 SH_boBuildShadowMesh(Camera *camera, Vec4 *position, f32 radius, f32 height)
{
    Vec4 toCorner;
    TrkCell **cells;
    s32 i;
    s32 j;
    TrkCell *cell;
    TrkPoly *polygon;
    Vec4 *vertices;
    ShadowPolygon *out;
    s32 numCells;
    f32 y;
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;

    SH_vClearShadowPolysBuffer();
    cells = mgr->cells;
    numCells = TrkInfo_GetGridInfo(cells, 20, position, radius);
    if (!numCells) {
        return 0;
    }
    mgr->scale.y = 0.5f / radius;
    Shadow_Begin(position, &mgr->scale, &mgr->maxStart, &mgr->minStart);
    vertices = gpDrivableVertices;
    out = mgr->polygons;
    for (i = 0; i < numCells; i++) {
        cell = cells[i];
        for (j = 0; j < cell->numPolygons; j++) {
            polygon = SH_GetPolygon(cells[i]->indices[j]);
            if (!(polygon->flags & 0x8000)) {
                polygon->flags |= 0x8000;
                if (polygon->surface != TRK_SURFACE_WATER) {
                    y = vertices[polygon->vertices[0]].y;
                    if (y <= 1.0f + position->y && !(y < height - 1.3f)) {
                        if (Shadow_AddPolygon(out, polygon, vertices)) {
                            mgr->numPolygons++;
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
                            if (mgr->numPolygons == mgr->maxPolygons) {
                                goto full;
                            }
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
    if (!mgr->numPolygons) {
        return 0;
    }
    Shadow_End(&mgr->max, &mgr->min);
    mgr->center.x = 0.5f * (mgr->min.x + mgr->max.x);
    mgr->center.y = 0.5f * (mgr->min.y + mgr->max.y);
    mgr->center.z = 0.5f * (mgr->min.z + mgr->max.z);
    mgr->center.w = 1.0f;
    Vec_SubTo3(&toCorner, &mgr->min, &mgr->center);
    mgr->radius = sqrtf(toCorner.x * toCorner.x + toCorner.y * toCorner.y + toCorner.z * toCorner.z);
    return SH_boComputeShadowAlphaRatio(camera, position, &mgr->center, &mgr->alpha, &mgr->clipping, mgr->radius);
}

STATIC void SH_vClearShadowFrameBuffer(void)
{
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;
    Vec4 corners[2];
    Vec4 color;
    Vec4 *c;

    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    PR_vSetCurrentFrameBuffer(mgr->width, mgr->height, 1.0f, 1.0f);
    PR_vSetCurrentViewport(0, 0, mgr->width, mgr->height);
    DS_SetPrimMode(0);
    DS_vAddChangingStates();
    DS_FlushStates();
    color.x = 0.0f;
    color.y = 0.0f;
    color.z = 0.0f;
    color.w = 0.0f;
    c = corners;
    if (c) {
        corners[0].x = 0.0f;
        corners[0].y = 0.0f;
        corners[0].z = 1.0f;
        corners[0].w = 1.0f;
        corners[1].x = 1.0f;
        corners[1].y = 1.0f;
        corners[1].z = 1.0f;
        corners[1].w = 1.0f;
    }
    PR_SetColor(&color);
    PR_vAddPrimsToDisplayList(6, corners, NULL, NULL, 2);
}

STATIC void SH_vDrawShadowIntoShadowBuffer(OL_Element *element, Camera *camera, Mat44 *matrix, Vec4 *position,
                                           f32 radius)
{
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;
    Vec4 eye;
    s32 i;
    s32 numSons;
    OL_Element *son;

    SH_SetFrame(0, mgr->width, 0, 0xBFFFFFFF);
    SH_CentreXYOffset(mgr->width, mgr->height);
    DS_SetZMask(1);
    DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(1));
    DS_SetScissor(0.0f, mgr->width - 1, 0.0f, mgr->height - 1);
    SH_vClearShadowFrameBuffer();
    CopyQuad(&eye, position);
    eye.y += mgr->camera->invTanHalfFov * (1.05f * (radius * mgr->camera->viewW) / mgr->camera->viewH);
    Camera_SetPosition(mgr->camera, &eye, 1);
    Camera_SetupTransformation(mgr->camera, matrix);
    SH_SetTransform(0, &mgr->camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetNoClip(1);
    DS_SetVuProgram(VU_SHADOW_MASK);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();
    numSons = element->header->numSons;
    for (i = 0; i < numSons; i++) {
        son = element->sons[i];
        if (son->header->dataWords) {
            DL_vAddDataToDisplayList(son->data, son->header->dataWords >> 2);
        }
#ifndef VERSION_RELEASE
        OL_vUpdateCounters(son);
#endif
    }
    {
        f32 ratio = 1.0f;

        PR_vSetCurrentFrameBuffer(512, 224, ratio, 0.5f);
    }
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(5, 0x80, 1) | TEST_Z(2));
    SH_SetFrame(SH_FRAME_BLOCK, 512, 1, 0xFF000000);
    SH_SetXYOffset(0x7000, 0x7900, !gOdev);
    DS_SetScissor(camera->viewX, camera->viewX + camera->viewW - 1.0f, camera->viewY / 2.0f,
                  camera->viewY / 2.0f + camera->halfViewH - 1.0f);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void SH_vBuildAndAddElementShadowToDisplayList(OL_Element *element, Camera *camera, Mat44 *matrix, f32 height)
{
    Vec4 center;
    f32 radius;
    u8 visible;

    Mat_Load(matrix);
    Vec_TransformLoaded(&center, (Vec4 *)element->sphere);
    radius = element->header->radius;
    SH_vSetShadowSizeFromLOD(camera, &center);
    visible = SH_boBuildShadowMesh(camera, &center, radius, height);
    if (visible) {
        SH_vSetupDisplayList();
        SH_vDrawShadowIntoShadowBuffer(element, camera, matrix, &center, radius);
        SH_vAddShadowPolysToDisplayList(camera, radius);
    }
}

void SH_vInitModule(u8 inScratchpad)
{
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;
    GsLoadImage image;
    s32 i;
    s32 entry;
    u8 value;

    mgr->inScratchpad = inScratchpad;
    if (inScratchpad) {
        mgr->polygons = (ShadowPolygon *)0x70000000;
        mgr->maxPolygons = 128;
    } else {
        mgr->polygons = Circular_MemAllocFunc(3000 * sizeof(ShadowPolygon), 2, 16);
        mgr->maxPolygons = 3000;
    }
    mgr->minStart.x = 10000000.0f;
    mgr->minStart.y = 10000000.0f;
    mgr->minStart.z = 10000000.0f;
    mgr->minStart.w = 10000000.0f;
    mgr->maxStart.x = -10000000.0f;
    mgr->maxStart.y = -10000000.0f;
    mgr->maxStart.z = -10000000.0f;
    mgr->maxStart.w = -10000000.0f;
    mgr->scale.x = 0.5f;
    mgr->scale.y = 0.0f;
    mgr->scale.z = 0.5f;
    mgr->scale.w = 0.5f;
    mgr->camera = Camera_Create(-1);
    Camera_SetYawPitchRoll(mgr->camera, 0, 0.0f, 1.5707964f, 0.0f);
    for (i = 0; i < 256; i++) {
        entry = i % 8 + i % 16 / 8 * 16 + i % 32 / 16 * 8 + i / 32 * 32;
        value = i & ~0xBF ? 0x80 : 0;
        mgr->clut[entry][0] = value;
        mgr->clut[entry][1] = value;
        mgr->clut[entry][2] = value;
        mgr->clut[entry][3] = value;
    }
    mgr->vram = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, 4);
    sceGsSetDefLoadImage(&image, mgr->vram, 1, 0, 0, 0, 16, 16);
    FlushCache(0);
    sceGsExecLoadImage(&image, mgr->clut);
    sceGsSyncPath(0, 0);
    SH_gspCurrentShadowMgr->alphaScale = 1.0f;
    SH_gspCurrentShadowMgr->groundOffset = 1.3f;
    SH_gspCurrentShadowMgr->displayList = 1;
}

void SH_vCloseModule(void)
{
    SH_ShadowMgr *mgr = SH_gspCurrentShadowMgr;

    if (!mgr->inScratchpad) {
        Circular_MemFreeFunc(mgr->polygons);
    }
    VA_vMemoryMgrFree(VA_gsVMemoryMgr, (void *)mgr->vram);
    Camera_Free(mgr->camera);
}

u8 SH_boComputeShadowAlphaRatio(Camera *camera, Vec4 *position, Vec4 *center, f32 *alpha, u8 *clipping, f32 radius)
{
    Vec4 view;
    f32 start;
    f32 end;
    f32 distance;

    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&view, center);
    start = VM_gspCurrentViewportMgr->spCurrent->lodDistances[0];
    end = VM_gspCurrentViewportMgr->spCurrent->lodDistances[1];
    SH_vManageContextualFadingLODDistance(&start, &end);
    distance = Camera_GetVectorDistanceAlongZAxis(camera, center);
    if (!(distance <= end)) {
        return 0;
    }
    *clipping = OL_eTestBoundingSphere(&view.x, radius, (OL_View *)camera, 0);
    if (*clipping == OL_SPHERE_OUTSIDE) {
        return 0;
    }
    *alpha = 70.0f - 70.0f * (position->y - SH_gspCurrentShadowMgr->groundOffset - center->y);
    if (*alpha < 0.0f) {
        *alpha = 0.0f;
        return 0;
    }
    if (!(*alpha <= 70.0f)) {
        *alpha = 70.0f;
    }
    if (!(distance < start) && distance <= end) {
        *alpha = *alpha * (end - view.z) / (end - start);
    }
    return 1;
}

GLOBAL(SH_ShadowMgr *SH_gspCurrentShadowMgr);
GLOBAL(s32 SH_gipShadowSizes[4][2]);
GLOBAL(u8 SH_gsShadowMgr[0x520]);
