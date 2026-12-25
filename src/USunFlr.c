/*
 * This file draws the sun, its glow, its lens flares and the light that it adds to the full
 * screen. It finds the position of the sun on the screen for each viewport. Then it reads
 * the depth values near that position to calculate how much of the sun is visible. This
 * value controls the brightness of the flares. For a track at night, the file draws the
 * stars, and also the moon if the track has one.
 */

#include "types.h"
#include "lldisst.h"
#include "lllist.h"
#include "llprims.h"
#include "ucolglow.h"
#include "umath.h"
#include "umisc.h"
#include "usunflr.h"
#include "ustar.h"
#include "uviewprt.h"
#include "vu0.h"
#include "ucamera.h"
#include "clib.h"
#include "sce.h"

#define SF_NUM_AMPLITUDES 11
#define SF_SIDE_STEPS 10

typedef struct {
    f32 alpha;
    f32 step;
} SF_Amplitude;

typedef struct {
    u8 unk_00[0x70];
} __attribute__((aligned(16))) GsStoreImage;

extern SF_SunList      SF_uipSunFlareListsForSun_g[3];
extern SF_GlowList     SF_uipSunFlareListsForGlows_g[3];
extern SF_FlareList    SF_uipSunFlareListsForFlares_g[3];
extern SF_Amplitude    SF_fpSaturationAlphaAmplitudes_s[SF_NUM_AMPLITUDES];
extern f32             SF_fpZBufferVerticesWeight_s[SF_ZONE_H][SF_ZONE_W];
extern s32             gFrameIndex;
extern u8              VA_gsVMemoryMgr[0x410];

void sceGsSetDefStoreImage(GsStoreImage *image, s16 sbp, s16 sbw, s16 spsm, s16 x, s16 y, s16 w, s16 h);
void sceGsExecStoreImage(GsStoreImage *image, void *dst);
s32  VA_iMemoryMgrAlloc(void *mgr, s32 blocks);
void VA_vMemoryMgrFree(void *mgr, s32 data);
void PR_vSetCurrentViewportFromCamera(Camera *camera);
void MO_vAddMoonAndAssociatedGlowToDisplaylist(Vec4 *position, Vec4 *color);

STATIC void SF_vSaveZBufferInformation(void)
{
    s32 x;
    s32 y;
    SF_ZBufferZone *zone;
    Camera *camera;

    zone = &SF_spCurrentSunFlareMgr_g->zones[VM_GetCurrentIndex()];
    camera = VM_GetCurrentCamera();
    x = FloatToInt(zone->sunX) - 4;
    y = FloatToInt(zone->sunY) - 2;
    if (x >= camera->scaledViewW || y >= camera->scaledViewH || x + SF_ZONE_W <= 0 || y + SF_ZONE_H <= 0 || zone->isFirst) {
        zone->w = 0;
        zone->h = 0;
        zone->isFirst = 0;
        return;
    }
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    zone->x = 0;
    zone->y = 0;
    zone->w = SF_ZONE_W;
    zone->h = SF_ZONE_H;
    if (x < 0) {
        zone->w = x + SF_ZONE_W;
        x = 0;
    }
    if (y < 0) {
        zone->h = y + SF_ZONE_H;
        y = 0;
    }
    if (x + SF_ZONE_W > camera->scaledViewW) {
        zone->w = FloatToInt(camera->scaledViewW) - x;
        zone->x = SF_ZONE_W - zone->w;
        x = FloatToInt(camera->scaledViewW) - SF_ZONE_W;
    }
    if (y + SF_ZONE_H > camera->scaledViewH) {
        zone->h = FloatToInt(camera->scaledViewH) - y;
        zone->y = SF_ZONE_H - zone->h;
        y = FloatToInt(camera->scaledViewH) - SF_ZONE_H;
    }
    DS_vExecuteVRAMBlit(0xE00, zone->vram, 0x31, SF_ZONE_W, SF_ZONE_H, 0x200,
                        x + FloatToInt(camera->viewX * camera->pixelScaleX),
                        y + FloatToInt(camera->viewY * camera->pixelScaleY), 0x40, 0x20, 0x10);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void SF_vBuildSaturationPolys(void)
{
    s32 n;
    s32 i;

    n = 0;
    n++;
    for (i = 0; i < SF_SIDE_STEPS; i++) {
        SF_spCurrentSunFlareMgr_g->vertices[n].x = 0.1f * i;
        SF_spCurrentSunFlareMgr_g->vertices[n].y = 1.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].z = 1.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].w = 1.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].x = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].y = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].z = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].w = 0.0f;
        n++;
    }
    for (i = 0; i < SF_SIDE_STEPS; i++) {
        SF_spCurrentSunFlareMgr_g->vertices[n].x = 1.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].y = 1.0f - 0.1f * i;
        SF_spCurrentSunFlareMgr_g->vertices[n].z = 1.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].w = 1.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].x = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].y = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].z = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].w = 0.0f;
        n++;
    }
    for (i = 0; i < SF_SIDE_STEPS; i++) {
        SF_spCurrentSunFlareMgr_g->vertices[n].x = 1.0f - 0.1f * i;
        SF_spCurrentSunFlareMgr_g->vertices[n].y = 0.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].z = 1.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].w = 1.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].x = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].y = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].z = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].w = 0.0f;
        n++;
    }
    for (i = 0; i < SF_SIDE_STEPS; i++) {
        SF_spCurrentSunFlareMgr_g->vertices[n].x = 0.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].y = 0.1f * i;
        SF_spCurrentSunFlareMgr_g->vertices[n].z = 1.0f;
        SF_spCurrentSunFlareMgr_g->vertices[n].w = 1.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].x = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].y = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].z = 0.0f;
        SF_spCurrentSunFlareMgr_g->colors[n].w = 0.0f;
        n++;
    }
    CopyQuadTo(&SF_spCurrentSunFlareMgr_g->vertices[1], &SF_spCurrentSunFlareMgr_g->vertices[n]);
    CopyQuadTo(&SF_spCurrentSunFlareMgr_g->colors[1], &SF_spCurrentSunFlareMgr_g->colors[n]);
    n++;
    SF_spCurrentSunFlareMgr_g->numVertices = n;
}

STATIC void SF_vUpdateAlphaAmplitudeTable(void)
{
    s32 i;
    SF_Amplitude *p;

    p = SF_fpSaturationAlphaAmplitudes_s;
    for (i = 0; i < SF_NUM_AMPLITUDES; i++, p++) {
        if (p->alpha + p->step >= 1.0f || p->alpha + p->step <= 0.0f) {
            p->step = -p->step;
        }
        p->alpha += p->step;
    }
}

STATIC void SF_vAddSaturationPolys(f32 strength, f32 x, f32 y, Vec4 *color)
{
    f32 alpha;
    s32 i;
    s32 k;

    SF_vUpdateAlphaAmplitudeTable();
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetZMask(1);
    DS_SetTest(0x3180B);
    DS_SetPrimMode(0x48);
    DS_SetAlpha(0x48);
    PR_vSetCurrentViewportFromCamera((void *)VM_gspCurrentViewportMgr->spCurrent->camera);
    PR_gspCurrentPrimitiveMgr->matrix = NULL;
    DS_vAddChangingStates();
    DS_FlushStates();

    alpha = 0.25f * strength;
    k = 0;
    SF_spCurrentSunFlareMgr_g->vertices[0].x = x;
    SF_spCurrentSunFlareMgr_g->vertices[0].y = y;
    SF_spCurrentSunFlareMgr_g->vertices[0].z = 1.0f;
    SF_spCurrentSunFlareMgr_g->vertices[0].w = 1.0f;
    CopyQuad(&SF_spCurrentSunFlareMgr_g->colors[0], color);
    SF_spCurrentSunFlareMgr_g->colors[0].w = 1.0f;
    SF_spCurrentSunFlareMgr_g->colors[0].w = alpha;
    for (i = 1; i < SF_spCurrentSunFlareMgr_g->numVertices - 1; i++) {
        SF_spCurrentSunFlareMgr_g->colors[i].w = alpha * SF_fpSaturationAlphaAmplitudes_s[k].alpha;
        k++;
        if (k == SF_NUM_AMPLITUDES) {
            k = 0;
        }
    }
    SF_spCurrentSunFlareMgr_g->colors[i].w = SF_spCurrentSunFlareMgr_g->colors[1].w;
    PR_vAddPrimsToDisplayList(5, SF_spCurrentSunFlareMgr_g->vertices, SF_spCurrentSunFlareMgr_g->colors, NULL,
                              SF_spCurrentSunFlareMgr_g->numVertices);
    DS_SetZMask(0);
    DS_SetTest(0x5180B);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC f32 SF_fComputeZBufferCoverage(SF_ZBufferZone *zone, Vec4 *sun)
{
    f32 sum;
    s32 z;
    s32 x;
    s32 y;

    z = FloatToInt(sun->z / sun->w);
    sum = 0.0f;
    for (y = zone->y; y < zone->y + zone->h; y++) {
        for (x = zone->x; x < zone->x + zone->w; x++) {
            if ((zone->depths[y][x] & 0xFFFFFF) < (u32)(z + 16)) {
                sum += SF_fpZBufferVerticesWeight_s[y][x];
            }
        }
    }
    return sum * SF_spCurrentSunFlareMgr_g->weightScale;
}

STATIC void SF_vLocalAddSunFlareToDisplayList(void)
{
    Vec4 position;
    Vec4 world;
    Vec4 inner;
    Vec4 outer;
    Vec4 view;
    Camera *camera;
    SF_FlareList *flares;
    SF_SunList *suns;
    f32 edge;
    f32 visible;
    f32 heightNoise;
    SF_ZBufferZone *zone;
    f32 dy;
    SF_Element *element;
    f32 dx;
    f32 adx;
    f32 widthNoise;
    f32 ady;
    SF_GlowList *glows;
    f32 angle;
    f32 x;
    f32 y;
    f32 ax;
    s32 i;
    f32 ay;
    f32 depth;
    f32 bright;
    f32 wash;

    zone = &SF_spCurrentSunFlareMgr_g->zones[VM_GetCurrentIndex()];
    camera = VM_GetCurrentCamera();
    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&view, &SF_spCurrentSunFlareMgr_g->sunPosition);
    edge = 0.0f;
    if (view.z < 0.0f) {
        return;
    }
    visible = 0.5f * (zone->visible[0] + zone->visible[1]);
    dx = (zone->sunX - camera->scaledHalfViewW) / camera->scaledHalfViewW;
    dy = (zone->sunY - camera->scaledHalfViewH) / camera->scaledHalfViewH;
    adx = AbsFloat(dx);
    ady = AbsFloat(dy);
    if (dx >= -1.0f && dy >= -1.0f && dx <= 1.0f && dy <= 1.0f) {
        if (adx < ady) {
            edge = 1.0f - ady;
        } else {
            edge = 1.0f - adx;
        }
    }
    angle = acosf(dx / sqrtf(dx * dx + dy * dy));
    if (dy < 0.0f) {
        angle = 2.0f * PI - angle;
    }
    x = dx * camera->tanX;
    y = dy * camera->tanY;
    ax = AbsFloat(x);
    ay = AbsFloat(y);
    if (ax - SF_spCurrentSunFlareMgr_g->sunSize[SF_spCurrentSunFlareMgr_g->kind] > 1.0f ||
        ay - SF_spCurrentSunFlareMgr_g->sunSize[SF_spCurrentSunFlareMgr_g->kind] > 1.0f) {
        return;
    }

    depth = -200.0f + view.z;
    flares = &SF_spCurrentSunFlareMgr_g->flareLists[SF_spCurrentSunFlareMgr_g->kind];
    element = flares->elements;
    bright = edge * (SF_spCurrentSunFlareMgr_g->strength * visible);
    if (bright > 0.3f) {
        bright = 0.3f;
    }
    if (bright != 0.0f) {
        for (i = 0; i < flares->count; i++, element++) {
            if (element->onTop) {
                position.x = element->position * x;
                position.y = element->position * y;
                position.z = 1.0f;
                position.w = 1.0f;
            } else {
                position.x = depth * (element->position * x);
                position.y = depth * (element->position * y);
                position.z = depth;
                position.w = 1.0f;
            }
            Mat_Load(&camera->world);
            Vec_TransformLoaded(&world, &position);
            Vec_Scale(&inner, &element->innerColor, bright);
            Vec_Scale(&outer, &element->outerColor, bright);
            Vec_Mul(&inner, &inner, &SF_spCurrentSunFlareMgr_g->color);
            Vec_Mul(&outer, &outer, &SF_spCurrentSunFlareMgr_g->color);
            if (element->onTop) {
                ColGlow_AddPacked(&world, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), element->innerRadius,
                                  element->outerRadius, element->shape, element->angle + angle, 1);
            } else {
                ColGlow_AddPacked(&world, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer), element->innerRadius * depth,
                                  element->outerRadius * depth, element->shape, element->angle + angle, 0);
            }
        }
    }

    suns = &SF_spCurrentSunFlareMgr_g->sunLists[SF_spCurrentSunFlareMgr_g->kind];
    element = suns->elements;
    for (i = 0; i < suns->count; i++, element++) {
        widthNoise = 1.0f + (Misc_Rand2Float() - 0.5f) / 20.0f;
        heightNoise = 1.0f + (Misc_Rand2Float() - 0.5f) / 20.0f;
        position.x = depth * (element->position * x);
        position.y = depth * (element->position * y);
        position.z = depth;
        position.w = 1.0f;
        Mat_Load(&camera->world);
        Vec_TransformLoaded(&world, &position);
        Vec_Mul(&inner, &element->innerColor, &SF_spCurrentSunFlareMgr_g->color);
        Vec_Mul(&outer, &element->outerColor, &SF_spCurrentSunFlareMgr_g->color);
        ColGlow_AddPacked(&world, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                          widthNoise * (element->innerRadius * depth), heightNoise * (element->outerRadius * depth),
                          element->shape, element->angle, 0);
    }

    wash = edge * (SF_spCurrentSunFlareMgr_g->strength * visible);
    glows = &SF_spCurrentSunFlareMgr_g->glowLists[SF_spCurrentSunFlareMgr_g->kind];
    element = glows->elements;
    if (edge > 0.1f) {
        edge = 1.0f;
    } else {
        edge = edge / 0.1f;
    }
    bright = edge * (SF_spCurrentSunFlareMgr_g->strength * visible);
    if (bright != 0.0f && visible != 0.0f) {
        for (i = 0; i < glows->count; i++, element++) {
            widthNoise = 1.0f + (Misc_Rand2Float() - 0.5f) / 6.0f;
            heightNoise = 1.0f + (Misc_Rand2Float() - 0.5f) / 6.0f;
            position.x = element->position * x;
            position.y = element->position * y;
            position.z = 1.0f;
            position.w = 1.0f;
            Mat_Load(&camera->world);
            Vec_TransformLoaded(&world, &position);
            Vec_Scale(&inner, &element->innerColor, bright);
            Vec_Scale(&outer, &element->outerColor, bright);
            Vec_Mul(&inner, &inner, &SF_spCurrentSunFlareMgr_g->color);
            Vec_Mul(&outer, &outer, &SF_spCurrentSunFlareMgr_g->color);
            ColGlow_AddPacked(&world, ColGlow_PackColor(&inner), ColGlow_PackColor(&outer),
                              widthNoise * (element->innerRadius * visible), heightNoise * (element->outerRadius * visible),
                              element->shape, element->angle + angle, 1);
        }
#ifdef VERSION_RELEASE
        SF_vAddSaturationPolys(wash, 0.5f * (dx + 1.0f), 0.5f * (dy + 1.0f), &SF_spCurrentSunFlareMgr_g->color);
#else
        SF_vAddSaturationPolys(wash, 0.5f * (1.0f + dx), 0.5f * (1.0f + dy), &SF_spCurrentSunFlareMgr_g->color);
#endif
    }
}

STATIC void SF_vStoreZBufferZone(s32 index)
{
    GsStoreImage image;
    SF_ZBufferZone *zone;

    zone = &SF_spCurrentSunFlareMgr_g->zones[index];
    sceGsSetDefStoreImage(&image, zone->vram, 1, 0x30, 0x20, 0x10, SF_ZONE_W, SF_ZONE_H);
    FlushCache(0);
    sceGsExecStoreImage(&image, zone->depths);
    sceGsSyncPath(0, 0);
}

void SF_vInitModule(s32 numViewports)
{
    s32 row;
    Vec4 color;
    s32 i;
    SF_SunList *list;
    s32 n;
    s32 k;
    f32 sum;
    s32 kind;
    SF_Element *element;
    s32 column;
    SF_ZBufferZone *zone;

    sum = 0.0f;
    SF_spCurrentSunFlareMgr_g->unk_1930 = 0;
    SF_spCurrentSunFlareMgr_g->strength = 1.0f;
    SF_spCurrentSunFlareMgr_g->sunLists = SF_uipSunFlareListsForSun_g;
    SF_spCurrentSunFlareMgr_g->glowLists = SF_uipSunFlareListsForGlows_g;
    SF_spCurrentSunFlareMgr_g->flareLists = SF_uipSunFlareListsForFlares_g;
    for (row = 0; row < SF_ZONE_H; row++) {
        for (column = 0; column < SF_ZONE_W; column++) {
            sum += SF_fpZBufferVerticesWeight_s[row][column];
        }
    }
    SF_spCurrentSunFlareMgr_g->weightScale = 1.0f / sum;
    for (kind = 0; kind < 3; kind++) {
        SF_spCurrentSunFlareMgr_g->sunSize[kind] = 0.0f;
        list = &SF_spCurrentSunFlareMgr_g->sunLists[kind];
        element = list->elements;
        for (n = 0; n < list->count; n++, element++) {
            if (SF_spCurrentSunFlareMgr_g->sunSize[kind] < element->innerRadius) {
                SF_spCurrentSunFlareMgr_g->sunSize[kind] = element->innerRadius;
            }
        }
    }
    SF_vBuildSaturationPolys();
    SF_spCurrentSunFlareMgr_g->numZones = numViewports;
    for (i = 0; i < numViewports; i++) {
        zone = &SF_spCurrentSunFlareMgr_g->zones[i];
        zone->vram = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, 0x20);
        zone->isFirst = 1;
        for (k = 0; k < 2; k++) {
            zone->visible[k] = 0.0f;
        }
        zone->w = 0;
        zone->h = 0;
    }
    SF_spCurrentSunFlareMgr_g->enabled = 1;
    SF_spCurrentSunFlareMgr_g->kind = 1;
    ST_spCurrentStarMgr_g->enabled = 0;
    color.x = 128.0f;
    color.y = 128.0f;
    color.z = 64.0f;
    color.w = 128.0f;
    CopyQuad(&SF_spCurrentSunFlareMgr_g->color, &color);
}

void SF_vCloseModule(void)
{
    s32 i;

    for (i = 0; i < SF_spCurrentSunFlareMgr_g->numZones; i++) {
        VA_vMemoryMgrFree(VA_gsVMemoryMgr, SF_spCurrentSunFlareMgr_g->zones[i].vram);
    }
}

void SF_vDownloadZBufferData(void)
{
    s32 i;

    if (!SF_spCurrentSunFlareMgr_g->enabled) {
        return;
    }
    for (i = 0; i < SF_spCurrentSunFlareMgr_g->numZones; i++) {
        SF_vStoreZBufferZone(i);
    }
}

void SF_vAddSunFlareToDisplayList(void)
{
    if (SF_spCurrentSunFlareMgr_g->enabled) {
        if (SF_spCurrentSunFlareMgr_g->kind == 4 || SF_spCurrentSunFlareMgr_g->kind == 3) {
            if (SF_spCurrentSunFlareMgr_g->kind == 3) {
                MO_vAddMoonAndAssociatedGlowToDisplaylist(&SF_spCurrentSunFlareMgr_g->sunPosition,
                                                          &SF_spCurrentSunFlareMgr_g->color);
            }
            ST_vAddStarsToDisplayList();
        } else {
            SF_vLocalAddSunFlareToDisplayList();
        }
    }
}

void SF_vUpdateSunFlare(void)
{
    Vec4 sun;
    SF_ZBufferZone *zone;
    Camera *camera;
    f32 scale;

    if (SF_spCurrentSunFlareMgr_g->enabled) {
        zone = &SF_spCurrentSunFlareMgr_g->zones[VM_GetCurrentIndex()];
        camera = VM_GetCurrentCamera();
        Mat_Load(&camera->worldToScreen);
        Vec_TransformLoaded(&sun, &SF_spCurrentSunFlareMgr_g->sunPosition);
        scale = 1.0f / sun.w;
        zone->sunX = camera->scaledHalfViewW + (sun.x * scale - camera->centerX);
        zone->sunY = camera->scaledHalfViewH + (sun.y * scale - camera->centerY);
        zone->visible[1 - (gFrameIndex & 1)] = SF_fComputeZBufferCoverage(zone, &sun);
        SF_vSaveZBufferInformation();
    }
}

GLOBAL(SF_FlareList SF_uipSunFlareListsForFlares_g[3]);
GLOBAL(SF_SunFlareMgr *SF_spCurrentSunFlareMgr_g);
GLOBAL(SF_SunList SF_uipSunFlareListsForSun_g[3]);
GLOBAL(SF_GlowList SF_uipSunFlareListsForGlows_g[3]);
GLOBAL(SF_Amplitude SF_fpSaturationAlphaAmplitudes_s[SF_NUM_AMPLITUDES]);
GLOBAL(f32 SF_fpZBufferVerticesWeight_s[SF_ZONE_H][SF_ZONE_W]);
GLOBAL(u8 SF_sSunFlareMgr_g[0x1BC0]);
