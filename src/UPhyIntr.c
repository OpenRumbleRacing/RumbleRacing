/*
 * This file connects the physics code to the track and to the draw code. It finds fences, the
 * height of the ground, and the nearest position on the network of the computer cars. The
 * physics, collision and camera modules use these functions. The file also draws rectangles
 * and value bars on the screen, which show values of the physics.
 */

#include "types.h"
#include "lldisst.h"
#include "uactcar.h"
#include "uobject.h"
#include "utrkinfo.h"
#include "vu0extra.h"

typedef struct {
    f32 value;
    f32 max;
    s32 horizontal;
    s32 x;
    s32 y;
    s32 thickness;
    s32 length;
    u8  r;
    u8  g;
    u8  b;
    u8  unk_1F;
} FloatBar;
ASSERT_SIZE(FloatBar, 0x20);

typedef struct {
    s32 x;
    s32 y;
    s32 z;
    f32 q;
    s32 clipped;
} ScreenPoint;

extern s32         gsNumFloatBars;
extern FloatBar    gsFloatBar[20];
extern const char *gCallerFile;
extern s32         gCallerLine;
extern AINetwork  *gAICarNetwork;
extern u8          gInFrontEnd;

s32   Network_FindValidConnectingPoint(AINetwork *network, s32 node);
void *SFXUtil_GifPacket_Start(void);
void  SFXUtil_GifPacket_End(void);
void  SFXUtil_GifPacket_AddQuad(ScreenPoint *points, s32 *order, u8 r, u8 g, u8 b, u8 a);

void PhysicsInterface_GetHotSpot(Object *object, s32 index, Vec4 *out)
{
    Object3D *model = object->model;

    CopyQuad(out, Object3D_HotSpot(model, index));
}

#ifdef VERSION_RELEASE
void PhysicsInterface_FenceTestFunc(Vec4 *from, Vec4 *to, Vec4 *hit, Vec4 *start, Vec4 *end, s32 *kind)
#else
void PhysicsInterface_FenceTestFunc(Vec4 *from, Vec4 *to, Vec4 *hit, Vec4 *start, Vec4 *end, s32 *kind,
                                    const char *file, s32 line)
#endif
{
    TrkFence *fence;

#ifndef VERSION_RELEASE
    gCallerFile = file;
    gCallerLine = line;
#endif
    fence = TrkInfo_CollideWithFenceFunc(from, to, hit, "UPhyIntr.c", 389);
#ifndef VERSION_RELEASE
    gCallerFile = NULL;
#endif
    if (fence) {
        *kind = fence->kind;
        CopyQuad(start, &gpDrivableVertices[fence->vertices[0]]);
        CopyQuad(end, &gpDrivableVertices[fence->vertices[1]]);
        hit->w = 0.0f;
    } else {
        *kind = -1;
    }
}

void PhysicsInterface_GetTrackPosAndOrientation(Vec4 *in, Vec4 *out, Mat44 *matrix, s32 unused)
{
    Vec4 v;
    AINetwork *network;
    AINode *node;
    AINode *to;
    s32 i;

    if (gAICarNetwork) {
        i = ActCar_FindNearestPoint(in, 1);
        network = gAICarNetwork;
        node = i + network->nodes;
        i = Network_FindValidConnectingPoint(network, i);
        to = &gAICarNetwork->nodes[i];
        out->x = node->x;
        out->y = node->y;
        out->z = node->z;
        out->w = 1.0f;
        v.x = to->x;
        v.y = to->y;
        v.z = to->z;
        v.w = 1.0f;
        Vec_Sub(&matrix->row[2], out, &v);
        Vec_Normalize(&matrix->row[2], &matrix->row[2]);
        matrix->row[1].x = 0.0f;
        matrix->row[1].y = 1.0f;
        matrix->row[1].z = 0.0f;
        matrix->row[1].w = 0.0f;
        Vec_Cross(&matrix->row[0], &matrix->row[1], &matrix->row[2]);
    } else {
        Mat_SetIdentity(matrix);
        TrkInfo_CurvePos(0, out);
    }
}

#ifdef VERSION_RELEASE
s32 PhysicsInterface_GetTrackDirection(Vec4 *position, Vec4 *direction)
{
    Vec4 b;
    Vec4 a;
    AINetwork *network;
    AINode *node;
    AINode *to;
    s32 i;

    if (gAICarNetwork) {
        i = ActCar_FindNearestPoint(position, 1);
        network = gAICarNetwork;
        node = i + network->nodes;
        i = Network_FindValidConnectingPoint(network, i);
        to = &gAICarNetwork->nodes[i];
        a.x = node->x;
        a.y = node->y;
        a.z = node->z;
        a.w = 1.0f;
        b.x = to->x;
        b.y = to->y;
        b.z = to->z;
        b.w = 1.0f;
        Vec_Sub(direction, &a, &b);
        Vec_Normalize3(direction, direction);
        return 1;
    }
    return 0;
}
#endif

void PhysicsInterface_DrawRect(u8 r, u8 g, u8 b, s32 x, s32 y, s32 w, s32 h, s32 unused)
{
    ScreenPoint points[4];
    s32 order[4] = { 0, 1, 2, 3 };
    s32 i;
    ScreenPoint *p;
    s32 left;
    s32 top;

    y = y * 5 / 8;
    h = h * 5 / 8;
    left = x + 1800;
    top = y + 1938;
    p = points;
    for (i = 0; i < 4; i++) {
        p->z = -1;
        p->q = 0.0f;
        p++;
    }
    points[0].x = left;
    points[0].y = top;
    points[1].x = left;
    points[1].y = top + h;
    points[2].x = left + w;
    points[2].y = top;
    points[3].x = left + w;
    points[3].y = top + h;
    DS_SetZMask(1);
    DS_SetPrimMode(0x248);
    DS_SetAlpha(0x48);
    DS_vAddChangingStates();
    DS_FlushStates();
    SFXUtil_GifPacket_Start();
    SFXUtil_GifPacket_AddQuad(points, order, r, g, b, 0x80);
    SFXUtil_GifPacket_End();
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void PhysicsInterface_DrawAllFloatBars(void)
{
    s32 size;
    s32 i;
    s32 middle;
    s32 center;

    for (i = 0; i < gsNumFloatBars; i++) {
        size = FloatToInt((f32)(gsFloatBar[i].length / 2) * AbsFloat(gsFloatBar[i].value) / gsFloatBar[i].max);
        if (size > gsFloatBar[i].length / 2) {
            size = gsFloatBar[i].length / 2;
        }
        if (gsFloatBar[i].horizontal) {
            middle = gsFloatBar[i].x + gsFloatBar[i].length / 2;
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                      gsFloatBar[i].y, gsFloatBar[i].length, 2, 0);
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                      gsFloatBar[i].y + gsFloatBar[i].thickness - 2, gsFloatBar[i].length, 2, 0);
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                      gsFloatBar[i].y, 2, gsFloatBar[i].thickness, 0);
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b,
                                      gsFloatBar[i].x + gsFloatBar[i].length - 2, gsFloatBar[i].y, 2,
                                      gsFloatBar[i].thickness, 0);
            if (gsFloatBar[i].value > 0.0f) {
                PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, middle - size,
                                          gsFloatBar[i].y, size, gsFloatBar[i].thickness, 0);
            } else {
                PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, middle, gsFloatBar[i].y,
                                          size, gsFloatBar[i].thickness, 0);
            }
        } else {
            center = gsFloatBar[i].y + gsFloatBar[i].length / 2;
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                      gsFloatBar[i].y, gsFloatBar[i].thickness, 2, 0);
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                      gsFloatBar[i].y + gsFloatBar[i].length - 2, gsFloatBar[i].thickness, 2, 0);
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                      gsFloatBar[i].y, 2, gsFloatBar[i].length, 0);
            PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b,
                                      gsFloatBar[i].x + gsFloatBar[i].thickness - 2, gsFloatBar[i].y, 2,
                                      gsFloatBar[i].length, 0);
            if (gsFloatBar[i].value > 0.0f) {
                PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x,
                                          center - size, gsFloatBar[i].thickness, size, 0);
            } else {
                PhysicsInterface_DrawRect(gsFloatBar[i].r, gsFloatBar[i].g, gsFloatBar[i].b, gsFloatBar[i].x, center,
                                          gsFloatBar[i].thickness, size, 0);
            }
        }
    }
    gsNumFloatBars = 0;
}

void Interface_GetNearestValidTerrainInfo(TrkPoly **poly, Vec4 *position, f32 *height, Vec4 *normal)
{
    Vec4 v;
    s32 node;

    if (gInFrontEnd) {
        if (poly) {
            *poly = gpDrivablePolygons;
        }
        if (height) {
            *height = gpDrivableVertices[gpDrivablePolygons->vertices[0]].y;
        }
        if (normal) {
            normal->x = 0.0f;
            normal->y = 1.0f;
            normal->z = 0.0f;
            normal->w = 1.0f;
        }
    } else {
        node = ActCar_FindNearestPoint(position, 0);
        if (node >= 0) {
            AINode *n = &gAICarNetwork->nodes[node];
            v.x = n->x;
            v.y = n->y;
            v.z = n->z;
            v.w = 1.0f;
            *height = TrkInfo_GetTerrainInfoFunc(poly, &v, normal, "UPhyIntr.c", 597);
        }
    }
}

GLOBAL(u8 gsNumFloatBars[0x4]);
GLOBAL(u8 gsFloatBar[0x280]);
