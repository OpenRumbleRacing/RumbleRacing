/*
 * This file draws the small map of the track on the screen. It builds the road and its
 * shadow one time, from the nodes of a path network. For each frame, it adds the start line
 * and one dot for each car. The dot of the player's car changes its size continuously. Each
 * player view has its own map position and map size.
 */

#include "types.h"
#include "lldisst.h"
#include "lllist.h"
#include "llprims.h"
#include "lltexgrp.h"
#include "uactcar.h"
#include "ucirc.h"
#include "umath.h"
#include "urace.h"
#include "uvupkt.h"
#include "vu0extra.h"
#include "ps2hw.h"
#include "utrkmap.h"
#include "clib.h"

#define TM_BUFFER_SIZE 4000
#define TM_SHADOW      0.00006f

extern AINetwork   *gNetworkList[32];
extern s32        gNumNetworks;
extern CameraTarget  gCameraTarget[];
extern s32        gNumCarsInRace;
extern CarActor    *gCarList[14];
extern Vec4       gTeamColors[8];

#ifdef __MWERKS__
static inline void Vec_SubFrom3(const void *b, void *d)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(d)
        lqc2 vf10, 0(b)
        vsub.xyz vf11, vf9, vf10
        sqc2 vf11, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_SubFrom3(const void *b, void *d)
{
    Vec_Sub3(d, b, d);
}
#endif

#define MIN(a, b) ((a) <= (b) ? (a) : (b))
#define MAX(a, b) ((a) <= (b) ? (b) : (a))

static inline void VP_SetColor(VP_Color *color, u8 r, u8 g, u8 b, u8 a)
{
    color->r = r;
    color->g = g;
    color->b = b;
    color->a = a;
}

static inline void VP_WaitForCopy(VP_VUPacketMgr *mgr)
{
    if (mgr->copying) {
        while (!(D_STAT & D_STAT_FROM_SPR)) {
        }
        mgr->copying = 0;
    }
}

static inline void VP_Reset(VP_VUPacketMgr *mgr)
{
    mgr->formatID = 0;
    mgr->startPacket = 1;
    mgr->vuInputSize = 0;
    mgr->vuOutputSize = 0;
    VP_WaitForCopy(mgr);
    VP_SelectBuffer(mgr, 0);
}

#define PR_SET_RECT(vertices, texCoords, x0, y0, x1, y1)    \
    {                                                       \
        Vec4 *v_ = vertices;                                \
        Vec4 *t_ = texCoords;                               \
        f32 y0_;                                            \
        f32 y1_;                                            \
        y1_ = y1;                                           \
        y0_ = y0;                                           \
        if (v_) {                                           \
            v_[0].x = x0;                                   \
            v_[0].y = y0_;                                  \
            v_[0].z = 1.0f;                                 \
            v_[0].w = 1.0f;                                 \
            v_[1].x = x1;                                   \
            v_[1].y = y1_;                                  \
            v_[1].z = 1.0f;                                 \
            v_[1].w = 1.0f;                                 \
        }                                                   \
        if (t_) {                                           \
            t_[0].x = 0.0f;                                 \
            t_[0].y = 0.0f;                                 \
            t_[0].z = 0.0f;                                 \
            t_[0].w = 1.0f;                                 \
            t_[1].x = 1.0f;                                 \
            t_[1].y = 1.0f;                                 \
            t_[1].z = 0.0f;                                 \
            t_[1].w = 1.0f;                                 \
        }                                                   \
    }

static inline void TM_ToMap(Vec4 *d, const f32 *p)
{
    d->x = (1.0f - 2.0f * (TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3)) *
           (TM_spCurrentTrackMapMgr_g->invSize3 * (p[0] - TM_spCurrentTrackMapMgr_g->min.x) +
            TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3);
    d->y = (1.0f - 2.0f * (TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3)) *
           (TM_spCurrentTrackMapMgr_g->invSize3 *
                ((p[2] - TM_spCurrentTrackMapMgr_g->min.z) +
                 (TM_spCurrentTrackMapMgr_g->size3 -
                  (TM_spCurrentTrackMapMgr_g->max.z - TM_spCurrentTrackMapMgr_g->min.z))) +
            TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3);
    d->z = 0.1f * (TM_spCurrentTrackMapMgr_g->invSize3 * (p[1] - TM_spCurrentTrackMapMgr_g->min.y));
    d->w = 1.0f;
    d->z = 1.0f;
}

STATIC void TM_vFindTrackMapNetwork(void)
{
    s32 i;
    AINetwork **network = gNetworkList;

    TM_spCurrentTrackMapMgr_g->network = NULL;
    for (i = 0; i < gNumNetworks; network++, i++) {
        if ((*network)->type == 1) {
            TM_spCurrentTrackMapMgr_g->network = *network;
            return;
        }
    }
}

STATIC void TM_vLocalRenderTrackMap(TM_Viewport *vp)
{
    DS_SetPrimMode(PRMODE_IIP | PRMODE_ABE);
    DS_SetAlpha(ALPHA_BLEND);
    DS_SetVuProgram(VU_PRELIT);
    DS_SetNoClip(1);
    DS_SetTransform(DS_TO_SCREEN, (Mat44 *)PR_gspCurrentPrimitiveMgr);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vAddDataToDisplayList(TM_spCurrentTrackMapMgr_g->buffer, TM_spCurrentTrackMapMgr_g->size);
}

STATIC s32 TM_iAddCarDotRects(TM_Viewport *vp, Vec4 **vertices, Vec4 **colors, Vec4 **texCoords,
                              Vec4 *position, Vec4 *color, f32 size)
{
    Vec4 p;

    TM_ToMap(&p, &position->x);
    PR_SET_RECT(*vertices, *texCoords, 0.01f + p.x - 0.5f * size, 0.01f + p.y - 0.5f * size,
                0.01f + p.x + 0.5f * size, 0.01f + p.y + 0.5f * size);
    *vertices += 2;
    *texCoords += 2;
    (*colors)->x = 0.0f;
    (*colors)->y = 0.0f;
    (*colors)->z = 0.0f;
    (*colors)->w = 0.4f;
    (*colors)++;
    (*colors)->x = 0.0f;
    (*colors)->y = 0.0f;
    (*colors)->z = 0.0f;
    (*colors)->w = 0.4f;
    (*colors)++;
    PR_SET_RECT(*vertices, *texCoords, p.x - 0.5f * size, p.y - 0.5f * size,
                p.x + 0.5f * size, p.y + 0.5f * size);
    *vertices += 2;
    *texCoords += 2;
    CopyQuad(*colors, color);
    (*colors)++;
    CopyQuad(*colors, color);
    (*colors)++;
    return 2;
}

static inline void TM_SetTriangleColors(Vec4 *c)
{
    c[0].x = 0.95f;
    c[0].y = 0.95f;
    c[0].z = 0.95f;
    c[0].w = 1.0f;
    c[1].x = 0.95f;
    c[1].y = 0.95f;
    c[1].z = 0.95f;
    c[1].w = 0.0f;
    c[2].x = 0.95f;
    c[2].y = 0.95f;
    c[2].z = 0.95f;
    c[2].w = 0.0f;
}

#define TM_START_SIZE (6.0e-5f * TM_spCurrentTrackMapMgr_g->size3)
STATIC void TM_vBuildStartEndLineData(TM_Viewport *vp)
{
    Vec4 p;
    Vec4 *v;
    s32 i;
    s32 j;
    f32 dy;
    f32 dx;
    Vec4 *c;

    CopyQuad(&p, &TM_spCurrentTrackMapMgr_g->start);
    dy = TM_spCurrentTrackMapMgr_g->startY;
    dx = TM_spCurrentTrackMapMgr_g->startX;
    v = vp->lines[0].vertices;
    c = vp->lines[0].colors;
    for (i = 0; i < 2; i++) {
        CopyQuad(&v[0], &p);
        CopyQuad(&v[1], &p);
        CopyQuad(&v[2], &p);
        v[1].x += dx * (2.0f * TM_START_SIZE);
        v[1].y += dy * (2.0f * TM_START_SIZE);
        v[2].x += dy * (2.0f * TM_START_SIZE);
        v[2].y -= dx * (2.0f * TM_START_SIZE);
        TM_SetTriangleColors(c);
        v += 3;
        c += 3;
        CopyQuad(&v[0], &p);
        CopyQuad(&v[1], &p);
        CopyQuad(&v[2], &p);
        v[1].x -= dx * (2.0f * TM_START_SIZE);
        v[1].y -= dy * (2.0f * TM_START_SIZE);
        v[2].x += dy * (2.0f * TM_START_SIZE);
        v[2].y -= dx * (2.0f * TM_START_SIZE);
        TM_SetTriangleColors(c);
        v += 3;
        c += 3;
        CopyQuad(&v[0], &p);
        CopyQuad(&v[1], &p);
        CopyQuad(&v[2], &p);
        v[1].x += dx * (2.0f * TM_START_SIZE);
        v[1].y += dy * (2.0f * TM_START_SIZE);
        v[2].x -= dy * (2.0f * TM_START_SIZE);
        v[2].y += dx * (2.0f * TM_START_SIZE);
        TM_SetTriangleColors(c);
        v += 3;
        c += 3;
        CopyQuad(&v[0], &p);
        CopyQuad(&v[1], &p);
        CopyQuad(&v[2], &p);
        v[1].x -= dx * (2.0f * TM_START_SIZE);
        v[1].y -= dy * (2.0f * TM_START_SIZE);
        v[2].x -= dy * (2.0f * TM_START_SIZE);
        v[2].y += dx * (2.0f * TM_START_SIZE);
        TM_SetTriangleColors(c);
        p.x += 0.003f;
        p.y += 0.003f;
        v = vp->lines[1].vertices;
        c = vp->lines[1].colors;
    }
    for (j = 0; j < TM_NUM_CORNERS; j++, c++) {
        c->x = 0.0f;
        c->y = 0.0f;
        c->z = 0.0f;
    }
}

STATIC void TM_vRenderStartEndLine(TM_Viewport *vp)
{
    DS_SetPrimMode(PRMODE_IIP | PRMODE_ABE);
    DS_SetAlpha(ALPHA_BLEND);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(3, vp->lines[1].vertices, vp->lines[1].colors, NULL, TM_NUM_CORNERS);
    PR_vAddPrimsToDisplayList(3, vp->lines[0].vertices, vp->lines[0].colors, NULL, TM_NUM_CORNERS);
}

STATIC void TM_vRenderCarDots(TM_Viewport *vp)
{
    Vec4 vertices[32];
    Vec4 colors[32];
    Vec4 texCoords[32];
    Vec4 *v __attribute__((aligned(16)));
    Vec4 *c __attribute__((aligned(16)));
    Vec4 *t __attribute__((aligned(16)));
    Vec4 position;
    Vec4 color;
    TextureID id;
    TX_TextureGroup *group;
    TX_Texture *texture;
    CarActor **car;
    CarActor *me;
    f32 size;
    s32 count;
    s32 frame;
    s32 textureID;
    s32 i;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    v = vertices;
    c = colors;
    t = texCoords;
    count = 0;
    car = &gCarList[gNumCarsInRace - 1];
    me = (CarActor *)gCameraTarget[vp->index].actor;
    for (i = 0; i < gNumCarsInRace; i++) {
        if (*car == me) {
            car--;
        } else {
            CopyQuad(&position, &(*car)->position);
            CopyQuad(&color, &gTeamColors[(*car)->team]);
            color.w = 0.5f;
            count += TM_iAddCarDotRects(vp, &v, &c, &t, &position, &color, 0.08f);
            car--;
        }
    }
    CopyQuad(&position, &me->position);
    CopyQuad(&color, &gTeamColors[me->team]);
    color.w = 0.5f;
    size = 0.08f;
    frame = TM_spCurrentTrackMapMgr_g->time & 0x1FF;
    if (frame < 256) {
        size += 0.04f * (frame / 256.0f);
    } else {
        size += 0.04f * ((512 - frame) / 256.0f);
    }
    count += TM_iAddCarDotRects(vp, &v, &c, &t, &position, &color, size);

    DS_SetPrimMode(PRMODE_IIP | PRMODE_TME | PRMODE_ABE);
    id.pos.x = 7;
    id.pos.y = 63;
    textureID = id.id;
    group = TG_spGetTextureGroup(0);
    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_SetAlpha(ALPHA_BLEND);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, vertices, colors, texCoords, count * 2);
}

void TM_vInitModule(void)
{
    TM_spCurrentTrackMapMgr_g->buffer = Circular_MemAllocFunc(64000, 2, 16);
    TM_spCurrentTrackMapMgr_g->viewports[0].index = 0;
    TM_spCurrentTrackMapMgr_g->viewports[1].index = 1;
    TM_spCurrentTrackMapMgr_g->numViews = 0;
    TM_spCurrentTrackMapMgr_g->time = 0;
}

void TM_vCloseModule(void)
{
    Circular_MemFreeFunc(TM_spCurrentTrackMapMgr_g->buffer);
}

void TM_vBuildTrackMapDataFromNetwork(void)
{
    s32 i;
    s32 numNodes;
    VP_ColorSequence left;
    VP_ColorSequence right;
    Vec4 min;
    Vec4 max;
    Vec4 toPrev;
    Vec4 toNext;
    Vec4 here;
    Vec4 offset;
    s32 room;
    s32 newRoom;
    f32 *table;
    AINode *node;
    f32 x;
    f32 sin;
    AINode *next;
    Vec4 *v1;
    s32 count;
    s32 j;
    VP_Color *c1;
    f32 y;
    VP_Color *base;
    f32 scale;
    f32 cos;
    VP_Color *c2;
    f32 angle;
    AINode *prev;
    VP_VUPacketMgr *mgr;
    Vec4 *v2;
    u8 *cursor;
    s32 index;
    AINetwork *network;

    mgr = VP_spCurrentVUPacketMgr_g;
    TM_vFindTrackMapNetwork();
    network = TM_spCurrentTrackMapMgr_g->network;
    if (!network) {
        return;
    }
    node = network->nodes;
    numNodes = 1;
    count = 2;
    min.x = node->x;
    min.y = node->y;
    min.z = node->z;
    max.x = min.x;
    max.y = min.y;
    max.z = min.z;
    while (1) {
        min.x = MIN(min.x, node->x);
        min.y = MIN(min.y, node->y);
        min.z = MIN(min.z, node->z);
        max.x = MAX(max.x, node->x);
        max.y = MAX(max.y, node->y);
        max.z = MAX(max.z, node->z);
        count += 2;
        if (!node->links[0]) {
            break;
        }
        node = &network->nodes[node->links[0]];
        numNodes++;
    }
    v1 = &TM_spCurrentTrackMapMgr_g->min;
    v1->x = min.x;
    v1->y = min.y;
    v1->z = min.z;
    v1 = &TM_spCurrentTrackMapMgr_g->max;
    v1->x = max.x;
    v1->y = max.y;
    v1->z = max.z;
    Vec_Sub3(&TM_spCurrentTrackMapMgr_g->extent, &min, &max);
    TM_spCurrentTrackMapMgr_g->size3 = TM_spCurrentTrackMapMgr_g->extent.x;
    TM_spCurrentTrackMapMgr_g->size3 = MAX(TM_spCurrentTrackMapMgr_g->size3, TM_spCurrentTrackMapMgr_g->extent.y);
    TM_spCurrentTrackMapMgr_g->size3 = MAX(TM_spCurrentTrackMapMgr_g->size3, TM_spCurrentTrackMapMgr_g->extent.z);
    TM_spCurrentTrackMapMgr_g->invExtent.x = 1.0f / TM_spCurrentTrackMapMgr_g->extent.x;
    TM_spCurrentTrackMapMgr_g->invExtent.y = 1.0f / TM_spCurrentTrackMapMgr_g->extent.y;
    TM_spCurrentTrackMapMgr_g->invExtent.z = 1.0f / TM_spCurrentTrackMapMgr_g->extent.z;
    TM_spCurrentTrackMapMgr_g->invSize3 = 1.0f / TM_spCurrentTrackMapMgr_g->size3;

    left.vertices = Circular_MemAllocFunc(count * 40, 1, 16);
    right.vertices = (Vec4 *)left.vertices + count;
    left.colors = (VP_Color *)((Vec4 *)right.vertices + count);
    right.colors = left.colors + count;
    v1 = left.vertices;
    v2 = right.vertices;
    c1 = left.colors;
    c2 = right.colors;
    prev = network->nodes;
    node = &network->nodes[prev->links[0]];
    for (i = 0; i < numNodes; i++) {
        next = &network->nodes[node->links[0]];
        here.x = node->x;
        here.y = 0.0f;
        here.z = node->z;
        toPrev.x = prev->x;
        toPrev.y = 0.0f;
        toPrev.z = prev->z;
        Vec_SubFrom3(&here, &toPrev);
        Vec_Normalize3(&toPrev, &toPrev);
        toNext.x = next->x;
        toNext.y = 0.0f;
        toNext.z = next->z;
        Vec_SubFrom3(&here, &toNext);
        Vec_Normalize3(&toNext, &toNext);
        angle = acosf(toPrev.x * toNext.x + toPrev.y * toNext.y + toPrev.z * toNext.z);
        table = MA_fpSinTable_g;
        index = FloatToInt(ANGLE_UNITS * (0.5f * angle));
        sin = table[index & 0x3FFF];
        cos = table[(index + 0x1000) & 0x3FFF];
        x = toPrev.x * cos + toPrev.z * sin;
        y = -toPrev.x * sin + toPrev.z * cos;
        scale = MAX(node->width, 4.0f);
        scale = 0.25f * scale * (TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3);
        TM_ToMap(v1, &node->x);
        if (node->flags & 1) {
            CopyQuad(&TM_spCurrentTrackMapMgr_g->start, v1);
            TM_spCurrentTrackMapMgr_g->startX = x;
            TM_spCurrentTrackMapMgr_g->startY = y;
        }
        CopyQuad(&v1[1], &v1[0]);
        CopyQuad(&v2[0], &v1[0]);
        CopyQuad(&v2[1], &v1[0]);
        v1->x += x * scale;
        v1->y += y * scale;
        v2->x -= x * scale;
        v2->y -= y * scale;
        v1++;
        v1++;
        v2++;
        v2++;
        base = c1;
        VP_SetColor(c1, 255, 255, 255, 0);
        c1++;
        VP_SetColor(c1, base->r, base->g, base->b, 60);
        c1++;
        VP_SetColor(c2, base->r, base->g, base->b, 0);
        c2++;
        VP_SetColor(c2, base->r, base->g, base->b, 60);
        c2++;
        prev = node;
        node = next;
    }
    CopyQuad(&v1[0], &((Vec4 *)left.vertices)[0]);
    CopyQuad(&v1[1], &((Vec4 *)left.vertices)[1]);
    *(u32 *)&c1[0] = *(u32 *)&left.colors[0];
    *(u32 *)&c1[1] = *(u32 *)&left.colors[1];
    CopyQuad(&v2[0], &((Vec4 *)right.vertices)[0]);
    CopyQuad(&v2[1], &((Vec4 *)right.vertices)[1]);
    *(u32 *)&c2[0] = *(u32 *)&right.colors[0];
    *(u32 *)&c2[1] = *(u32 *)&right.colors[1];
    left.count = count;
    right.count = count;

    VP_Reset(mgr);
    cursor = VP_GetBuffer(mgr, &room);
    VP_SetBuffer(mgr, TM_spCurrentTrackMapMgr_g->buffer, TM_BUFFER_SIZE);
    VP_SetFormat(mgr, 2, &spVUPacketFormats_g[2]);
    mgr->format->initDataSequence((VP_DataSequence *)&left);
    mgr->format->initDataSequence((VP_DataSequence *)&right);
    mgr->format->addDataSequence((VP_DataSequence *)&left);
    mgr->format->addDataSequence((VP_DataSequence *)&right);

    c1 = left.colors;
    v1 = left.vertices;
    c2 = right.colors;
    v2 = right.vertices;
    offset.x = TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3;
    offset.y = TM_SHADOW * TM_spCurrentTrackMapMgr_g->size3;
    offset.z = 0.0f;
    offset.w = 1.0f;
    for (j = 0; j < count; j++) {
        VP_SetColor(c1, 0, 0, 1, c1->a);
        VP_SetColor(c2, 0, 0, 1, c2->a);
        Vec_Add(v1, &offset, v1);
        Vec_Add(v2, &offset, v2);
        c1++;
        c2++;
        v1++;
        v2++;
    }
    mgr->format->addDataSequence((VP_DataSequence *)&left);
    mgr->format->addDataSequence((VP_DataSequence *)&right);
    VP_vFlushCurrentVUData();
    VP_GetBuffer(mgr, &newRoom);
    TM_spCurrentTrackMapMgr_g->size = TM_BUFFER_SIZE - newRoom;
    VP_SetBuffer(mgr, cursor, room);
    VP_WaitForCopy(mgr);
    Circular_MemFreeFunc(left.vertices);
}

#pragma fast_fptosi on
void TM_vRenderTrackMap(s32 viewport)
{
    s32 x;
    s32 y;
    s32 w;
    s32 h;
    TM_Viewport *vp;

    if (TM_spCurrentTrackMapMgr_g->network) {
        vp = &TM_spCurrentTrackMapMgr_g->viewports[viewport];
        PR_vGetCurrentViewport(&x, &y, &w, &h);
        PR_vSetCurrentViewport((s32)(512.0f * vp->x), (s32)(448.0f * vp->y),
                               (s32)(512.0f * vp->w), (s32)(448.0f * vp->h));
        DL_vSetCurrentDisplayList(1);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        TM_vLocalRenderTrackMap(vp);
        TM_vRenderStartEndLine(vp);
        TM_vRenderCarDots(vp);
        PR_vSetCurrentViewport(x, y, w, h);
    }
}
#pragma fast_fptosi off

void TM_vSetViewport(s32 viewport, f32 x, f32 y, f32 w, f32 h)
{
    TM_Viewport *vp = &TM_spCurrentTrackMapMgr_g->viewports[viewport];

    vp->x = x;
    vp->y = y;
    vp->w = w;
    vp->h = h;
    TM_vBuildStartEndLineData(vp);
}

GLOBAL(TM_TrackMapMgr *TM_spCurrentTrackMapMgr_g);
GLOBAL(u8 TM_sTrackMapMgr_g[0x6D0]);
