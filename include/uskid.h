/*
 * This file declares the data for the skid marks that wheels make on the ground. A skid mark
 * contains a list of edges and a list of strips. The file also declares the functions that make,
 * remove and reset a skid mark.
 */

#ifndef USKID_H
#define USKID_H
#include "types.h"

#include "uvupkt.h"
#include "vu0.h"

#define SKID_MAX_VERTICES 70
#define SKID_SECTIONS     5

typedef struct {
    Vec4 position;
    u8   unk_10[0x10];
    f32  life;
    f32  alpha;
    u16  section;
} SkidEdge;
ASSERT_SIZE(SkidEdge, 0x30);

typedef struct {
    s16 first;
    s16 last;
    u8  flags;
    u8  type;
    struct {
        u16 section;
        u16 count;
    } sections[SKID_SECTIONS];
} SkidStrip;
ASSERT_SIZE(SkidStrip, 0x1A);

#define STRIP_USED    1
#define STRIP_ENDED   2
#define STRIP_STARTED 4

typedef struct SkidMark {
    struct SkidMark *next;
    Vec4       position;
    Vec4       normal;
    u8         surface;
    u8         contact;
    u8         unk_032[2];
    f32        slip;
    u8         section;
    u8         lastSurface;
    f32        opacity;
    u8         type;
    u8         lastType;
    f32        alpha;
    f32        dirt;
    Vec4       lastEdge;
    Vec4       lastPosition;
    s16        currEdge;
    s16        currStrip;
    s16        firstStrip;
    u8         unk_076;
    u8         unk_077;
    s32        maxEdges;
    s32        maxStrips;
    f32        spacing;
    f32        halfWidth;
    SkidEdge  *edges;
    SkidStrip *strips;
    u8         reset;
    void      *skid;
    s32        numVertices;
    Vec4       vertices[SKID_MAX_VERTICES];
    VP_Color   colors[SKID_MAX_VERTICES];
    s32        numExtra;
    s32        packetSection;
    s32        packetType;
    f32        load;
    s32        flags;
} SkidMark;
ASSERT_SIZE(SkidMark, 0x630);

typedef struct {
    s32 maxEdges;
    s32 maxStrips;
    f32 spacing;
    f32 halfWidth;
} SkidMarkInit;

SkidMark *SkidMark_Create(SkidMarkInit *init);
void SkidMark_Destroy(SkidMark *mark);
void SkidMark_Reset(SkidMark *mark);

#endif
