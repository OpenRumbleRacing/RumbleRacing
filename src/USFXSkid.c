/*
 * This file controls the marks that the wheels of the vehicles make on the ground. Each wheel
 * has a skid mark object, which contains strips of edges. The type of the surface and the slip
 * of the wheel set the type of the mark. The module adds edges to a strip while the wheel
 * moves, and it decreases the brightness of the old edges. It sends the vertices to the skid
 * packets, which draw the marks.
 */

#include "types.h"
#include "lltexgrp.h"
#include "ucirc.h"
#include "uparticl.h"
#include "usfx.h"
#include "uvupkt.h"
#include "vu0cross.h"

#include "uskid.h"

typedef struct {
    s32 texture;
    f32 fadeRate;
} StripInfo;

extern SkidMark   *gpTreadEffects;
extern StripInfo   gStripInfo[11];
extern VP_TexCoord gstpTreadUVs[800];
extern TerrainEffect gTerrainData[];
extern TerrainEffect gWallData[];

void  SkidMark_Simulate(SkidMark *mark, f32 dt);

void  SK_vRegisterCurrentSkidPacket(void *skid, s32 section);
void  SK_vSetCurrentSkidPacketDataSequence(void *skid, s32 count, Vec4 *vertices, VP_TexCoord *texCoords,
                                           VP_Color *colors);
void  SK_vSetCurrentSkidPacketTexture(void *skid, TX_TextureGroup *group, TX_Texture *texture);
void  SK_vReleaseSkid(void *skid);
void *SK_spCreateSkid(void);

#define RING_NEXT(i, count) ((i) >= (count) - 1 ? 0 : (i) + 1)

static inline void SkidMark_AddToSection(SkidMark *mark, SkidStrip *strip)
{
    s32 slot = -1;
    s32 i;

    for (i = 0; i < SKID_SECTIONS; i++) {
        if (strip->sections[i].count > 0) {
            if (strip->sections[i].section == mark->section) {
                strip->sections[i].count++;
                slot = -1;
                break;
            }
        } else {
            slot = i;
        }
    }
    if (slot != -1) {
        strip->sections[slot].section = mark->section;
        strip->sections[slot].count++;
    }
}

static inline void SkidMark_ClearStrip(SkidStrip *strip)
{
    s32 i;

    strip->last = -1;
    strip->first = -1;
    strip->flags = 0;
    for (i = 0; i < SKID_SECTIONS; i++) {
        strip->sections[i].count = 0;
    }
}

static inline void SkidMark_ClearStripAt(SkidMark *mark, s16 index)
{
    s32 i;

    mark->strips[index].last = -1;
    mark->strips[index].first = -1;
    mark->strips[index].flags = 0;
    for (i = 0; i < SKID_SECTIONS; i++) {
        mark->strips[index].sections[i].count = 0;
    }
}

static inline void SkidMark_SetColor(VP_Color *color, u8 alpha)
{
    color->r = 128;
    color->g = 128;
    color->b = 129;
    color->a = alpha;
}

STATIC void SkidMark_ManagePacketRendering(SkidMark *mark, u8 force, s32 extend)
{
    Vec4 direction;
    Vec4 side;
    TX_TextureGroup *group;

    f32 length;

    u8 flush;

    flush = 0;
    if (force) {
        flush = 1;
    }
    if (mark->section != mark->packetSection && mark->packetSection != -1) {
        flush = 1;
    }
    if (flush && mark->numVertices > 2) {
        SK_vSetCurrentSkidPacketDataSequence(mark->skid, mark->numVertices, mark->vertices, gstpTreadUVs, mark->colors);
        SK_vRegisterCurrentSkidPacket(mark->skid, mark->packetSection);
        group = TG_spGetTextureGroup(0);
        SK_vSetCurrentSkidPacketTexture(mark->skid, group,
                                        ParticleSystem_GetTexture(gStripInfo[mark->packetType].texture));
        CopyQuad(&mark->vertices[0], &mark->vertices[mark->numVertices - 2]);
        CopyQuad(&mark->vertices[1], &mark->vertices[mark->numVertices - 1]);
        *(s32 *)&mark->colors[0] = *(s32 *)&mark->colors[mark->numVertices - 2];
        *(s32 *)&mark->colors[1] = *(s32 *)&mark->colors[mark->numVertices - 1];
        mark->numVertices = 2;
    }
    mark->packetSection = mark->section;
    Vec_Sub(&direction, &mark->lastEdge, &mark->position);
    length = Vec_Length(&direction);
    if (!(length <= 0.000001f)) {
        Vec_Scale(&direction, &direction, 1.0f / length);
    }
    mark->numExtra = 0;
    if (extend) {
        if (!(mark->strips[mark->currStrip].flags & STRIP_ENDED) && mark->strips[mark->currStrip].first != -1 &&
            !(length <= 0.00625f)) {
            Vec4 *vertex = &mark->vertices[mark->numVertices];
            VP_Color *color = &mark->colors[mark->numVertices];

            Vec_CrossTo(&side, &direction, &mark->normal);
            Vec_Scale(&side, &side, mark->halfWidth);
            Vec_AddTo(vertex, &mark->position, &side);
            vertex->y += 0.004f;
            color->a = 0;
            color->r = 128;
            color->g = 128;
            color->b = 129;
            vertex++;
            color++;
            Vec_SubTo(vertex, &mark->position, &side);
            vertex->y += 0.004f;
            color->a = 0;
            color->r = 128;
            color->g = 128;
            color->b = 129;
            mark->numExtra = 2;
        }
    }
    SK_vSetCurrentSkidPacketDataSequence(mark->skid, mark->numVertices + mark->numExtra, mark->vertices,
                                         gstpTreadUVs, mark->colors);
}

STATIC void SkidMark_CreateSectionEdge(SkidMark *mark, SkidEdge *edge, Vec4 *position, Vec4 *normal, Vec4 *direction,
                                       u8 mode)
{
    Vec4 side;
    Vec4 *vertex;
    VP_Color *color;
    s32 isFirst;
    u8 alpha;

    edge->life = 1.0f;
    edge->alpha = mark->alpha;
    if (mode == 0) {
        SkidStrip *strip = &mark->strips[mark->currStrip];

        CopyQuad(&edge->position, position);
        SkidMark_AddToSection(mark, strip);
        edge->section = mark->section;
    } else {
        if (mode == 1) {
            CopyQuad(position, &edge->position);
        } else {
            SkidStrip *strip = &mark->strips[mark->currStrip];

            SkidMark_AddToSection(mark, strip);
            edge->section = mark->section;
        }
        if (mark->numVertices > SKID_MAX_VERTICES - 4) {
            SkidMark_ManagePacketRendering(mark, 1, 0);
        }
        vertex = &mark->vertices[mark->numVertices];
        color = &mark->colors[mark->numVertices];
        Vec_Cross(&side, normal, direction);
        Vec_Normalize(&side, &side);
        Vec_Scale(&side, &side, mark->halfWidth);
        Vec_AddTo(&vertex[0], position, &side);
        Vec_SubTo(&vertex[1], position, &side);
        vertex[0].y += 0.004f;
        vertex[1].y += 0.004f;
        isFirst = !mark->numVertices;
        if (isFirst) {
            alpha = 0;
        } else {
            alpha = FloatToInt(128.0f * edge->alpha);
        }
        SkidMark_SetColor(&color[0], alpha);
        SkidMark_SetColor(&color[1], alpha);
        mark->numVertices += 2;
    }
}

s32 SkidMark_Init(SkidMark *mark, SkidMarkInit *init)
{
    s32 i;
    s32 j;

    mark->maxEdges = init->maxEdges;
    mark->maxStrips = init->maxStrips;
    mark->spacing = init->spacing;
    mark->halfWidth = init->halfWidth;
    if (mark->maxEdges % 2) {
        mark->maxEdges++;
    }
    if (mark->maxEdges > 400) {
        mark->maxEdges = 400;
    }
    if (mark->maxStrips > 16) {
        mark->maxStrips = 16;
    }
    mark->edges = Circular_MemAllocFunc(init->maxEdges * sizeof(SkidEdge), 2, OBJECT_ALIGN);
    mark->strips = Circular_MemAllocFunc(init->maxStrips * sizeof(SkidStrip), 2, OBJECT_ALIGN);
    mark->currEdge = 0;
    mark->currStrip = 0;
    mark->firstStrip = 0;
    mark->opacity = 0.5f;
    mark->lastType = 0;
    mark->type = 0;
    mark->section = 0;
    mark->dirt = 0.0f;
    mark->unk_076 = 0;
    mark->unk_077 = 0;
    mark->next = NULL;
    mark->slip = 0.0f;
    mark->section = 0;
    mark->contact = 2;
    mark->reset = 0;
    mark->flags = 0;
    mark->surface = 0;
    if (mark->strips) {
        for (i = 0; i < mark->maxStrips; i++) {
            mark->strips[i].last = -1;
            mark->strips[i].first = -1;
            mark->strips[i].flags = 0;
            for (j = 0; j < SKID_SECTIONS; j++) {
                mark->strips[i].sections[j].count = 0;
            }
        }
    } else if (mark->edges) {
        Circular_MemFreeFunc(mark->edges);
        mark->edges = NULL;
        return 0;
    }
    mark->numVertices = 0;
    mark->packetSection = -1;
    mark->skid = SK_spCreateSkid();
    return 1;
}

SkidMark *SkidMark_Create(SkidMarkInit *init)
{
    SkidMark *mark = Circular_MemAllocFunc(sizeof(SkidMark), 2, OBJECT_ALIGN);

    if (!mark) {
        return NULL;
    }
    if (!SkidMark_Init(mark, init)) {
        Circular_MemFreeFunc(mark);
        return NULL;
    }
    if (gpTreadEffects) {
        mark->next = gpTreadEffects;
    }
    gpTreadEffects = mark;
    return mark;
}

void SkidMark_Destroy(SkidMark *mark)
{
    SkidMark *m = gpTreadEffects;
    SkidMark *prev = NULL;

    SK_vReleaseSkid(mark->skid);
    while (m) {
        if (m == mark) {
            if (!prev) {
                gpTreadEffects = m->next;
            } else {
                prev->next = m->next;
            }
            break;
        }
        prev = m;
        m = m->next;
    }
    if (mark->edges) {
        Circular_MemFreeFunc(mark->edges);
    }
    if (mark->strips) {
        Circular_MemFreeFunc(mark->strips);
    }
    Circular_MemFreeFunc(mark);
}

void SkidMark_InitModule(void)
{
    f32 u = 0.0f;
    f32 v = 0.0f;
    s32 i;

    gpTreadEffects = NULL;
    for (i = 0; i < 800; i++) {
        gstpTreadUVs[i].u = u;
        gstpTreadUVs[i].v = v;
        if (u == 0.0f) {
            u = 1.0f;
        } else {
            u = 0.0f;
            v = v == 0.0f ? 1.0f : 0.0f;
        }
    }
}

void SkidMark_CloseModule(void)
{
    SkidMark *mark = gpTreadEffects;

    while (mark) {
        SkidMark *next = mark->next;

        SkidMark_Destroy(mark);
        mark = next;
    }
}

void SkidMark_SimulateAll(f32 dt)
{
    SkidMark *mark;

    for (mark = gpTreadEffects; mark; mark = mark->next) {
        SkidMark_Simulate(mark, dt);
    }
}

STATIC u8 SkidMark_UpdateEdge(SkidEdge *edge, f32 fadeRate, f32 dt)
{
    f32 fade = fadeRate * dt;

    if (fade == 0.0f) {
        fade = 0.01f;
    }
    if (edge->life < fade) {
        edge->life = 0.0f;
        return 1;
    }
    edge->life -= fade;
    return 0;
}

STATIC void SkidMark_CheckAndFreeCurrEdge(SkidMark *mark)
{
    SkidStrip *strip = &mark->strips[mark->firstStrip];
    s16 next;
    s32 i;

    if (strip->flags & STRIP_USED) {
        next = RING_NEXT(mark->currEdge, mark->maxEdges);
        if (next == strip->first) {
            strip->first = RING_NEXT(strip->first, mark->maxEdges);
            for (i = 0; i < SKID_SECTIONS; i++) {
                if (strip->sections[i].count > 0) {
                    if (strip->sections[i].section == mark->edges[next].section) {
                        strip->sections[i].count--;
                    }
                    break;
                }
            }
            if (strip->flags & STRIP_ENDED && strip->first == strip->last) {
                SkidMark_ClearStrip(strip);
                mark->firstStrip = RING_NEXT(mark->firstStrip, mark->maxStrips);
            }
        }
    }
}

STATIC void SkidMark_AddSegment(SkidMark *mark, Vec4 *position, Vec4 *normal, Vec4 *direction)
{
    Vec4 first;
    SkidStrip *strip = &mark->strips[mark->currStrip];

    SkidMark_CheckAndFreeCurrEdge(mark);
    if (!(strip->flags & STRIP_STARTED)) {
        SkidMark_CreateSectionEdge(mark, &mark->edges[strip->first], &first, normal, direction, 1);
        strip->flags |= STRIP_STARTED;
    }
    SkidMark_CreateSectionEdge(mark, &mark->edges[mark->currEdge], position, normal, direction, 2);
    mark->currEdge = RING_NEXT(mark->currEdge, mark->maxEdges);
}

STATIC void SkidMark_NextStrip(SkidMark *mark)
{
    s32 i;

    mark->currStrip = RING_NEXT(mark->currStrip, mark->maxStrips);
    if (mark->strips[mark->currStrip].flags & STRIP_USED) {
        mark->firstStrip = RING_NEXT(mark->currStrip, mark->maxStrips);
        mark->strips[mark->currStrip].last = -1;
        mark->strips[mark->currStrip].first = -1;
        mark->strips[mark->currStrip].flags = 0;
        for (i = 0; i < SKID_SECTIONS; i++) {
            mark->strips[mark->currStrip].sections[i].count = 0;
        }
    }
}

STATIC void SkidMark_Update(SkidMark *mark, s32 extend, f32 dt)
{
    s32 index;
    SkidStrip *strip;
    Vec4 direction;
    StripInfo *info;
    Vec4 normal;
    Vec4 step;
    Vec4 position;
    u8 isGone;
    s32 numGone;
    f32 length;
    s32 edge;
    s32 end;
    s16 j;

    if (extend && mark->strips[mark->currStrip].flags & STRIP_USED) {
        CopyQuad(&mark->lastPosition, &mark->position);
        Vec_SubTo(&direction, &mark->position, &mark->lastEdge);
        length = Vec_Length(&direction);
        if (!(length <= 0.000001f)) {
            Vec_Scale(&direction, &direction, 1.0f / length);
        }
        if (!(length <= mark->spacing)) {
            Vec_Scale(&step, &direction, mark->spacing);
            CopyQuad(&position, &mark->lastEdge);
            CopyQuad(&normal, &mark->normal);
            do {
                Vec_Add(&position, &step, &position);
                SkidMark_AddSegment(mark, &position, &normal, &direction);
                length -= mark->spacing;
            } while (!(length <= mark->spacing));
            CopyQuad(&mark->lastEdge, &position);
        }
    }

    index = mark->firstStrip;
    strip = &mark->strips[index];
    while (strip->flags & STRIP_USED) {
        numGone = 0;
        info = &gStripInfo[strip->type];
        if (info->fadeRate != 0.0f) {
            edge = strip->first;
            if (!(strip->flags & STRIP_ENDED)) {
                end = mark->currEdge;
            } else {
                end = (s16)RING_NEXT(strip->last, mark->maxEdges);
            }
            do {
                isGone = SkidMark_UpdateEdge(&mark->edges[edge], info->fadeRate, dt);
                if (isGone == 1) {
                    numGone++;
                }
                edge = (s16)RING_NEXT(edge, mark->maxEdges);
            } while (edge != end);
            if (numGone >= 2) {
                strip->first = RING_NEXT(strip->first, mark->maxEdges);
                if (strip->first == strip->last) {
                    j = mark->firstStrip;
                    if (index != j) {
                        for (; j != index; j = RING_NEXT(j, mark->maxStrips)) {
                            SkidMark_ClearStripAt(mark, j);
                        }
                    }
                    SkidMark_ClearStrip(strip);
                    if (mark->firstStrip == mark->currStrip) {
                        mark->firstStrip = mark->currStrip = RING_NEXT(index, mark->maxStrips);
                    } else {
                        mark->firstStrip = RING_NEXT(index, mark->maxStrips);
                    }
                }
            }
        }
        index = (s16)RING_NEXT(index, mark->maxStrips);
        strip = &mark->strips[index];
        if (index == mark->firstStrip) {
            break;
        }
    }
}

STATIC void SkidMark_End(SkidMark *mark, Vec4 *position, Vec4 *normal)
{
    Vec4 direction;
    SkidStrip *strip = &mark->strips[mark->currStrip];
    s32 i;

    Vec_SubTo(&direction, position, &mark->lastEdge);
    CopyQuad(&mark->lastEdge, position);
    CopyQuad(&mark->lastPosition, position);
    if (strip->flags & STRIP_ENDED || strip->first == -1) {
        return;
    }
    if (AbsFloat(direction.x) < 64.0f && AbsFloat(direction.y) < 64.0f && AbsFloat(direction.z) < 64.0f) {
        if (!(strip->flags & STRIP_STARTED)) {
            SkidMark_ClearStrip(strip);
            return;
        }
        strip->last = mark->currEdge == 0 ? mark->maxEdges - 1 : mark->currEdge - 1;
        for (i = 0; i < SKID_SECTIONS; i++) {
            if (strip->sections[i].count > 0) {
                if (strip->sections[i].section == mark->edges[mark->currEdge].section) {
                    strip->sections[i].count--;
                }
                break;
            }
        }
    } else {
        Vec_Normalize(&direction, &direction);
        strip->last = mark->currEdge;
        SkidMark_AddSegment(mark, position, normal, &direction);
    }
    strip->flags |= STRIP_ENDED;
    SkidMark_NextStrip(mark);
}

STATIC void SkidMark_Start(SkidMark *mark, Vec4 *position, Vec4 *normal)
{
    TX_TextureGroup *group;
    SkidStrip *strip = &mark->strips[mark->currStrip];

    if (mark->numVertices > 2) {
        SK_vSetCurrentSkidPacketDataSequence(mark->skid, mark->numVertices, mark->vertices, gstpTreadUVs, mark->colors);
        SK_vRegisterCurrentSkidPacket(mark->skid, mark->section);
    }
    mark->packetType = mark->type;
    group = TG_spGetTextureGroup(0);
    SK_vSetCurrentSkidPacketTexture(mark->skid, group, ParticleSystem_GetTexture(gStripInfo[mark->type].texture));
    mark->numVertices = 0;
    CopyQuad(&mark->lastEdge, position);
    CopyQuad(&mark->lastPosition, position);
    SkidMark_CheckAndFreeCurrEdge(mark);
    strip->type = mark->type;
    strip->first = mark->currEdge;
    strip->last = -1;
    strip->flags = STRIP_USED;
    SkidMark_CreateSectionEdge(mark, &mark->edges[mark->currEdge], position, normal, position, 0);
    mark->currEdge = RING_NEXT(mark->currEdge, mark->maxEdges);
}

void SkidMark_Reset(SkidMark *mark)
{
    mark->reset = 1;
}

void SkidMark_Simulate(SkidMark *mark, f32 dt)
{
    TerrainEffect *surface;
    f32 amount;
    f32 softness;
    f32 weight;

    if (mark->contact & 2) {
        surface = mark->surface >= TERRAIN_EFFECTS ? NULL : &gTerrainData[mark->surface];
    } else {
        surface = mark->surface >= 19 ? NULL : &gWallData[mark->surface];
    }
    if (mark->reset) {
        mark->contact = 0;
        mark->reset = 0;
    }
    if (mark->contact) {
        if (surface->dirt != 0.0f) {
            mark->dirt = surface->dirt;
        } else if (mark->dirt != 0.0f) {
            if (2.0f * dt > mark->dirt) {
                mark->dirt = 0.0f;
                mark->unk_076 = 0;
            } else {
                mark->dirt -= 2.0f * dt;
            }
        }
        softness = surface->softness;
    } else {
        if (mark->dirt != 0.0f) {
            if (2.0f * dt > mark->dirt) {
                mark->dirt = 0.0f;
            } else {
                mark->dirt -= 2.0f * dt;
            }
        }
        softness = 0.0f;
    }
    amount = softness + (mark->slip + mark->dirt);
    if (mark->flags & 1) {
        amount += 0.9f;
    }
    weight = 0.02f * (mark->load * mark->halfWidth);
    if (!(weight <= 1.0f)) {
        amount *= weight;
    }
    if (!(amount <= 1.0f)) {
        amount = 1.0f;
    }
    mark->alpha = amount * mark->opacity;
    if (mark->contact) {
        if (mark->flags & 1) {
            mark->type = 10;
        } else if (mark->slip == 0.0f) {
            if (softness != 0.0f) {
                mark->type = surface->rollType;
            } else if (mark->dirt != 0.0f) {
                mark->type = 4;
            } else {
                mark->type = 0;
            }
        } else {
            mark->type = surface->slipType;
        }
    } else {
        mark->type = 0;
    }
    if (!mark->edges) {
        if (mark->slip == 0.0f || mark->dirt != 0.0f || softness != 0.0f) {
            CopyQuad(&mark->lastPosition, &mark->position);
        }
    } else if (mark->lastType != mark->type) {
        SkidMark_End(mark, &mark->position, &mark->normal);
        if (mark->type) {
            SkidMark_Start(mark, &mark->position, &mark->normal);
        }
    } else if (mark->strips[mark->firstStrip].flags) {
        SkidMark_Update(mark, mark->type == 10 || mark->slip != 0.0f || mark->dirt != 0.0f || softness != 0.0f, dt);
    }
    mark->lastType = mark->type;
    mark->lastSurface = mark->surface;
    SkidMark_ManagePacketRendering(mark, 0, 1);
}

GLOBAL(StripInfo gStripInfo[11]);
GLOBAL(SkidMark *gpTreadEffects);
GLOBAL(VP_TexCoord gstpTreadUVs[800]);
