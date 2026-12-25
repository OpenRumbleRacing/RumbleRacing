/*
 * This file declares the code of UVUPkt.c, which builds data packets for the VU1 processor.
 * It gives the packet formats for triangle strips, particles, flat rectangles and flat
 * cylinders. It also gives the structures that contain the vertices, the colors and the
 * texture coordinates of a packet. Short inline functions select the format and set the
 * output buffer.
 */

#ifndef UVUPKT_H
#define UVUPKT_H
#include "types.h"
#include "vu0.h"

typedef struct {
    u64 nloop : 15;
    u64 eop   : 1;
    u64 pad   : 48;
    u64 regs;
} VP_GifTag;

typedef struct {
    f32 u, v;
} VP_TexCoord;

typedef struct {
    u8 r, g, b, a;
} VP_Color;

typedef struct {
    s32          count;
    s32          vertexSkip;
    s32          firstVertex;
    s32          colorSkip;
    s32          firstColor;
    s32          texCoordSkip;
    s32          firstTexCoord;
    Vec4        *vertices;
    VP_TexCoord *texCoords;
    VP_Color    *colors;
    s32          unk_28;
} VP_DataSequence;
ASSERT_SIZE(VP_DataSequence, 0x2C);

typedef struct {
    s32       count;
    s32       vertexSkip;
    s32       firstVertex;
    s32       colorSkip;
    s32       firstColor;
    Vec4     *vertices;
    VP_Color *colors;
} VP_ColorSequence;

typedef struct {
    void (*start)(void);
    void (*addDataSequence)(VP_DataSequence *);
    void (*endPacket)(void);
    void (*initDataSequence)(VP_DataSequence *);
} VP_Format;

enum {
    VP_FORMAT_NONE          = 0,
    VP_FORMAT_TEXTURED_STRIP = 1,
    VP_FORMAT_STRIP         = 2,
    VP_FORMAT_PARTICLE      = 3,
    VP_FORMAT_FLAT_RECT     = 4,
    VP_FORMAT_FLAT_CYLINDER = 5
};

typedef struct {
    s32       *stripCount;
    VP_GifTag *gifTag;
} VP_PacketTags;

typedef struct {
    s32   buffer;
    u128 *start;
    u128 *write;
    VP_Format *format;
    u8    formatID;
    u8    unk_11[3];
    s32   vuInputSize;
    s32   vuOutputSize;
    u8    startPacket;
    u8    copying;
    u8    unk_1E[2];
    u8   *cursor;
    s32   room;
    VP_PacketTags tags;
} VP_VUPacketMgr;
ASSERT_SIZE(VP_VUPacketMgr, 0x30);

typedef struct {
    s32   count;
    void *particles;
} VP_ParticleSequence;

extern VP_VUPacketMgr *VP_spCurrentVUPacketMgr_g;
extern VP_Format spVUPacketFormats_g[];

void VP_vFlushCurrentVUData(void);

static inline void VP_SetFormat(VP_VUPacketMgr *mgr, u8 formatID, VP_Format *format)
{
    VP_vFlushCurrentVUData();
    mgr->formatID = formatID;
    mgr->format = format;
    mgr->format->start();
}

static inline u8 *VP_GetBuffer(VP_VUPacketMgr *mgr, s32 *room)
{
    if (room != NULL) {
        *room = mgr->room;
    }
    return mgr->cursor;
}

static inline void VP_SetBuffer(VP_VUPacketMgr *mgr, u8 *buffer, s32 room)
{
    mgr->cursor = buffer;
    mgr->room = room;
}

static inline void VP_SelectBuffer(VP_VUPacketMgr *mgr, s32 buffer)
{
    mgr->buffer = buffer;
    mgr->start = (u128 *)((u8 *)0x70000000 + buffer * 0x2000);
    mgr->write = mgr->start;
}

void VP_vInitModule(void);
void VP_vCloseModule(void);

#endif
