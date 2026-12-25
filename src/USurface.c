/*
 * This file makes and draws curved transparent surfaces for the special effects. It calculates
 * a grid of vertices from a shape function, for example a sphere. It sets the colors of the
 * edges and of the center, and it prepares the packets for VU1 one time. The game uses these
 * surfaces for effects on vehicles, tires and power-ups.
 */

#include "types.h"
#include "lldisst.h"
#include "ucirc.h"
#include "umath.h"
#include "usurface.h"
#include "uviewprt.h"
#include "uvupkt.h"
#include "ucamera.h"
#include "vu0extra.h"
#include "ps2hw.h"

#define SURFACE_PACKET_QUADS 500

typedef struct {
    u8 r, g, b, a;
} __attribute__((aligned(16))) SurfaceColor;

extern SFXSurface *gpSFXSurface;

void SFXSurface_Simulate(void *surface);
void SFXSurface_Render(SFXSurface *surface);

STATIC void SFXSurface_BuildVUData(SFXSurface *surface)
{
    VP_ColorSequence sequence;
    s32 oldRoom;
    s32 i;
    VP_VUPacketMgr *mgr;
    u8 *oldBuffer;

    mgr = VP_spCurrentVUPacketMgr_g;
    oldBuffer = VP_GetBuffer(mgr, &oldRoom);
    VP_SetBuffer(mgr, surface->packet, SURFACE_PACKET_QUADS);
    VP_SetFormat(mgr, 2, &spVUPacketFormats_g[2]);
    mgr->format->initDataSequence((VP_DataSequence *)&sequence);
    sequence.count = surface->rows * 2;
    sequence.vertexSkip = surface->columns - 1;
    sequence.colorSkip = surface->columns - 1;
    sequence.vertices = surface->vertices;
    sequence.colors = surface->colors;
    for (i = 0; i < surface->columns - 1; i++) {
        sequence.firstVertex = i;
        sequence.firstColor = i;
        mgr->format->addDataSequence((VP_DataSequence *)&sequence);
        VP_vFlushCurrentVUData();
    }
    surface->packetSize = (mgr->cursor - surface->packet) / 16;
    VP_SetBuffer(mgr, oldBuffer, oldRoom);
}

SFXSurface *SFXSurface_Create(SFXSurfaceInit *init)
{
    SurfaceColor edge;
    SurfaceColor inner;
    SFXSurface *surface;
    s32 row;
    s32 column;
    s32 first;
    s32 last;
    f32 pitch;
    f32 pitchStep;
    f32 yawStep;
    f32 yaw;

    surface = Circular_MemAllocFunc(sizeof(SFXSurface), 2, OBJECT_ALIGN);
    if (!surface) {
        return NULL;
    }
    surface->vertices = Circular_MemAllocFunc(init->rows * (init->columns * (s32)sizeof(Vec4)), 2, OBJECT_ALIGN);
    if (!surface->vertices) {
        Circular_MemFreeFunc(surface);
        return NULL;
    }
    surface->colors = Circular_MemAllocFunc(init->columns * (s32)sizeof(VP_Color) * init->rows, 2, OBJECT_ALIGN);
    if (!surface->colors) {
        Circular_MemFreeFunc(surface->vertices);
        Circular_MemFreeFunc(surface);
        return NULL;
    }
    surface->packet = Circular_MemAllocFunc(SURFACE_PACKET_QUADS * 16, 2, OBJECT_ALIGN);
    if (!surface->packet) {
        Circular_MemFreeFunc(surface->colors);
        Circular_MemFreeFunc(surface->vertices);
        Circular_MemFreeFunc(surface);
        return NULL;
    }
    Mat_SetIdentity(&surface->matrix);
    CopyQuad(&surface->matrix.row[3], &init->position);
    surface->columns = init->columns;
    surface->rows = init->rows;
    CopyQuad(&surface->color, &init->color);
    surface->sideScale = init->sideScale;
    surface->endScale = init->endScale;
    surface->flags = init->flags;
    surface->unk_C4 = init->unk_54;
    surface->unk_C8 = init->unk_58;
    surface->radius = init->radius;
    surface->unitSize.x = 1.0f;
    surface->unitSize.y = 1.0f;
    surface->unitSize.z = 1.0f;
    surface->unitSize.w = 0.0f;
    Vec_Scale3(&surface->size, &surface->unitSize, surface->radius);
    surface->invSize.x = 1.0f / surface->size.x;
    surface->invSize.y = 1.0f / surface->size.y;
    surface->invSize.z = 1.0f / surface->size.z;
    surface->invSize.w = 1.0f;
    yawStep = (init->yawMax - init->yawMin) / (init->columns - 1);
    pitchStep = (init->pitchMax - init->pitchMin) / (init->rows - 1);
    pitch = init->pitchMin;
    if (surface->flags & SURFACE_COLORED) {
        inner.r = FloatToInt(255.0f * surface->color.x);
        inner.g = FloatToInt(255.0f * surface->color.y);
        inner.b = FloatToInt((f32)(FloatToInt(255.0f * surface->color.z) | 1));
        inner.a = FloatToInt(255.0f * surface->color.w);
        edge.r = FloatToInt(255.0f * (surface->color.x * surface->sideScale));
        edge.g = FloatToInt(255.0f * (surface->color.y * surface->sideScale));
        edge.b = FloatToInt(255.0f * (surface->color.z * surface->sideScale)) | 1;
        edge.a = FloatToInt(255.0f * (surface->color.w * surface->sideScale));
        first = 0;
        last = init->columns - 1;
        for (row = 0; row < init->rows; row++) {
            surface->colors[first].r = edge.r;
            surface->colors[first].g = edge.g;
            surface->colors[first].b = edge.b;
            surface->colors[first].a = edge.a;
            surface->colors[last].r = edge.r;
            surface->colors[last].g = edge.g;
            surface->colors[last].b = edge.b;
            surface->colors[last].a = edge.a;
            first += init->columns;
            last += init->columns;
        }
        edge.r = FloatToInt(255.0f * (surface->color.x * surface->endScale));
        edge.g = FloatToInt(255.0f * (surface->color.y * surface->endScale));
        edge.b = FloatToInt(255.0f * (surface->color.z * surface->endScale)) | 1;
        edge.a = FloatToInt(255.0f * (surface->color.w * surface->endScale));
        first = 1;
        last = (init->rows - 1) * init->columns + 1;
        for (row = 1; row < init->columns - 1; row++) {
            surface->colors[first].r = edge.r;
            surface->colors[first].g = edge.g;
            surface->colors[first].b = edge.b;
            surface->colors[first].a = edge.a;
            surface->colors[last].r = edge.r;
            surface->colors[last].g = edge.g;
            surface->colors[last].b = edge.b;
            surface->colors[last].a = edge.a;
            first++;
            last++;
        }
        for (row = 1; row < init->rows - 1; row++) {
            for (column = 1; column < init->columns - 1; column++) {
                surface->colors[row * init->columns + column].r = inner.r;
                surface->colors[row * init->columns + column].g = inner.g;
                surface->colors[row * init->columns + column].b = inner.b;
                surface->colors[row * init->columns + column].a = inner.a;
            }
        }
    }
    for (row = 0; row < init->rows; row++) {
        yaw = init->yawMin;
        for (column = 0; column < init->columns; column++) {
            init->radiusFunc(&surface->vertices[row * init->columns + column], pitch, yaw, 1.0f);
            yaw += yawStep;
        }
        pitch += pitchStep;
    }
    SFXSurface_BuildVUData(surface);
    return surface;
}

void SFXSurface_Destroy(SFXSurface *surface)
{
    Circular_MemFreeFunc(surface->packet);
    Circular_MemFreeFunc(surface->colors);
    Circular_MemFreeFunc(surface->vertices);
    Circular_MemFreeFunc(surface);
}

void SFXSurface_Simulate(void *surface)
{
}

void SFXSurface_Render(SFXSurface *surface)
{
    Mat44 matrix;
    Camera *camera;
    s32 alpha;

    camera = VM_GetCurrentCamera();
    Mat_SetIdentity(&matrix);
    CopyQuad(&matrix.row[3], &surface->matrix.row[3]);
    Mat_ScaleRows(&matrix, &surface->matrix, &surface->size);
    Camera_SetupTransformation(camera, &matrix);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetPrimMode(PRMODE_IIP | PRMODE_ABE);
    DS_SetTest(TEST_Z(ZTST_GEQUAL));
    alpha = FloatToInt(255.0f * surface->color.w);
    DS_SetAlpha((s64)alpha << 32 | ALPHA_ABCD(0, 2, 2, 1));
    DS_SetVuProgram(VU_PRELIT);
    DS_SetNoClip(0);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, &surface->invSize);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_SetZMask(1);
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vAddDataToDisplayList(surface->packet, surface->packetSize);
    DS_SetZMask(0);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
}

void SFXSurface_SimulateAll(void)
{
    if (gpSFXSurface) {
        SFXSurface_Simulate(gpSFXSurface);
    }
}

void SFXSurface_RenderAll(void)
{
    if (gpSFXSurface) {
        SFXSurface_Render(gpSFXSurface);
    }
}

void SFXSurface_ConstantRadiusFunction(Vec4 *out, f32 pitch, f32 yaw, f32 radius)
{
    s32 angle;
    f32 *table;
    f32 sin;
    f32 cos;
    f32 sinPitch;
    f32 cosPitch;

    if (0.0f == yaw) {
        out->y = 1.0f;
        out->z = 0.0f;
        out->x = 0.0f;
    } else {
        table = MA_fpSinTable_g;
        angle = FloatToInt(ANGLE_UNITS * yaw);
        sin = table[angle & 0x3FFF];
        cos = table[(angle + 0x1000) & 0x3FFF];
        if (0.0f == pitch) {
            out->x = 0.0f;
            out->y = cos;
            out->z = sin;
        } else {
            angle = FloatToInt(ANGLE_UNITS * pitch);
            sinPitch = table[angle & 0x3FFF];
            cosPitch = table[(angle + 0x1000) & 0x3FFF];
            out->y = cos;
            out->x = sin * sinPitch;
            out->z = sin * cosPitch;
        }
    }
    out->w = 0.0f;
    Vec_Scale(out, out, radius);
    out->w = 1.0f;
}

GLOBAL(SFXSurface *gpSFXSurface);
