/*
 * This file makes the data packets that VU1 uses to draw. It has a packet format for each type
 * of shape: strips with a texture, strips without a texture, particles, flat rectangles and
 * flat cylinders. The file divides long data into parts that fit in the VU1 memory. It writes
 * each packet in the scratchpad, and DMA copies the packet to the display list or to a given
 * buffer. The particle, star, lightning, skid mark and surface modules use these packets.
 */

#include "uvupkt.h"
#include "lllist.h"
#include "ps2hw.h"
#include "uparticl.h"
#include "sce.h"

void vPrelitTriangleStripWithUVs_EndCurrentVUPacket(void);
void vParticle_EndCurrentVUPacket(void);
void vFlatRect_EndCurrentVUPacket(void);
void vFlatCylinder_EndCurrentVUPacket(void);

#define VP_MIN(a, b) ((a) <= (b) ? (a) : (b))

#define VP_GET_ROOM(room, mgr, size)           \
    room = ((size) - (mgr)->vuInputSize) / 2;  \
    room2 = (0xDF - (mgr)->vuOutputSize) / 2;  \
    room = room <= room2 ? room : room2

static inline s32 VP_GetRoom(VP_VUPacketMgr *mgr, s32 size)
{
    s32 room = (size - mgr->vuInputSize) / 2;
    s32 room2 = (0xDF - mgr->vuOutputSize) / 2;

    return room <= room2 ? room : room2;
}

static inline u8 VP_IsPending(VP_VUPacketMgr *mgr)
{
    return mgr->vuInputSize || mgr->vuOutputSize;
}

#define VP_UNPACK(num, addr, code)    ((num) << 16 | (u32)(addr) | (code))

#define VP_ADD_CODE(code)               \
    out = mgr->write++;                 \
    ZERO_QUAD(*out);                    \
    ((u32 *)out)[3] = code

#ifdef VERSION_RELEASE
static inline s32 VP_GetRectRoom(VP_VUPacketMgr *mgr, s32 size)
{
    return VP_MIN((size - mgr->vuInputSize) / 3, (0xDF - mgr->vuOutputSize) / 12);
}

static inline s32 VP_GetCylinderRoom(VP_VUPacketMgr *mgr, s32 size)
{
    return VP_MIN((size - mgr->vuInputSize) / 2, (0xDF - mgr->vuOutputSize) / 6);
}

static inline u32 VP_UnpackV4(s32 num, s32 addr)
{
    return num << 16 | (addr | 0x8000) | VIF_UNPACK_V4_32;
}

static inline u128 *VP_Next(VP_VUPacketMgr *mgr)
{
    return mgr->write++;
}
#endif

static inline void VP_AddMscnt(VP_VUPacketMgr *mgr)
{
    u128 *out;

    VP_ADD_CODE(VIF_MSCNT);
}

static inline void VP_AddUnpackOne(VP_VUPacketMgr *mgr)
{
    u128 *out;

    VP_ADD_CODE(VP_UNPACK(1, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
}

static inline u32 VP_UnpackCode(s32 num, u32 addr, u32 code)
{
    num <<= 16;
    return num | addr | code;
}

static inline u32 VP_UnpackPairs(s32 num, u32 addr, u32 code)
{
    return num << 16 | addr | code;
}

static inline void VP_AddUsed(VP_VUPacketMgr *mgr, s32 n)
{
    mgr->vuInputSize += n;
}

static inline u128 *VP_At(u128 *p, s32 n)
{
    return p + n;
}

typedef struct {
    s32   count;
    s32   flags;
    u128 *points;
    u128 *colors;
} VP_CylinderSequence;

#define VP_GET_STRIP_ROOM(room, mgr, size)     \
    room = VP_MIN(((size) - (mgr)->vuInputSize) / 3, (0xDF - (mgr)->vuOutputSize) / 3); \
    room &= ~3

#ifdef VERSION_RELEASE
#define VP_GET_RECT_ROOM(room, mgr, size)      \
    room = VP_MIN(((size) - (mgr)->vuInputSize) / 3, (0xDF - (mgr)->vuOutputSize) / 12)
#else
#define VP_GET_RECT_ROOM(room, mgr, size)      \
    room = ((size) - (mgr)->vuInputSize) / 3;  \
    room2 = (0xDF - (mgr)->vuOutputSize) / 12; \
    room = room <= room2 ? room : room2
#endif

#ifdef VERSION_RELEASE
#define VP_PHYSICAL(p) ((void *)((u32)(p) & 0xCFFFFFFF))
#else
#define VP_PHYSICAL(p) ((void *)(p))
#endif

#define VP_SEND_BUFFER(dest)                                    \
    size = mgr->write - mgr->start;                         \
    dest = (void *)mgr->cursor;                                     \
    if (!dest) {                                            \
        dest = VP_PHYSICAL(DL_xpLockDisplayListBuffer(size)); \
        DL_vUnlockAndAddDataToDisplayList(size);            \
    } else {                                                \
        mgr->cursor = (u8 *)dest + size * 16;                     \
        mgr->room -= size;                                  \
    }                                                       \
    if (mgr->copying) {                                     \
        while (!(D_STAT & D_STAT_FROM_SPR)) {               \
        }                                                   \
        mgr->copying = 0;                                   \
    }                                                       \
    FlushCache(0);                                          \
    D8_QWC = size;                                          \
    D8_MADR = (u32)dest;                                    \
    D8_SADR = (u32)mgr->start;                              \
    D_CTRL.release = 0;                                     \
    D_STAT = D_STAT_FROM_SPR;                               \
    D8_CHCR = CHCR_STR;                                     \
    mgr->copying = 1;                                       \
    VP_SelectBuffer(mgr, 1 - mgr->buffer)

#ifdef __MWERKS__
static inline void Vec_Lerp(void *d, const void *a, const void *b, f32 s)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        vsub.xyzw vf10, vf10, vf9
        qmtc2 $8, vf11
        vaddax.xyzw ACC, vf9, vf0x
        vmaddx.xyzw vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_Lerp(void *d, const void *a, const void *b, f32 s)
{
    s32 i;

    for (i = 0; i < 4; i++) {
        ((f32 *)d)[i] = ((const f32 *)a)[i] + (((const f32 *)b)[i] - ((const f32 *)a)[i]) * s;
    }
}
#endif

void VP_vFlushCurrentVUData(void)
{
    s32 size;
    u128 *out;
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;

    if (mgr->formatID) {
        mgr->format->endPacket();
    }
    if (VP_IsPending(mgr)) {
        VP_ADD_CODE(VIF_MSCNT);
    }
    if (VP_IsPending(mgr)) {
        VP_SEND_BUFFER(out);
    } else {
        VP_SelectBuffer(mgr, mgr->buffer);
    }
    mgr->startPacket = 1;
    mgr->vuInputSize = 0;
    mgr->vuOutputSize = 0;
    VP_ADD_CODE(VIF_FLUSHA);
    if (mgr->copying) {
        while (!(D_STAT & D_STAT_FROM_SPR)) {
        }
        mgr->copying = 0;
    }
}

void VP_vInitModule(void)
{
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;

    mgr->cursor = NULL;
    mgr->room = 0;
    mgr->copying = 0;
}

void VP_vCloseModule(void)
{
}

void vPrelitTriangleStripWithUVs_StartVUPacketFormat(void)
{
}

void vPrelitTriangleStripWithUVs_AddDataSequence(void *data)
{
    s32 count;
    u128 *vertices;
    VP_TexCoord *texCoords;
    s32 i;
    u128 *end;
    s32 vertexSkip;
    s32 quads;
    s32 colorSkip;
    s32 k;
    s32 size;
    s32 room;
    VP_Color *first;
    u32 *colorOut;
    VP_DataSequence *seq;
    s32 n;
    u64 *texSrc;
    u8 startPacket;
    u64 *texOut;
    VP_PacketTags *tags;
    VP_VUPacketMgr *mgr;
    u128 *src;
    u128 *out;
    s32 left;
    s32 texSkip;
    s32 half;
    VP_Color *colors;
    s32 j;
    u32 *colorSrc;
    s32 rest;

    mgr = VP_spCurrentVUPacketMgr_g;
    startPacket = 0;
    seq = data;
    if (seq->count <= 2) {
        return;
    }
#ifndef VERSION_RELEASE
    CO_vAddCommandDataVURCNT(1, seq->count - 2);
#endif
    tags = &mgr->tags;
    count = seq->count;
    vertices = (u128 *)(seq->vertices + seq->firstVertex);
    colors = seq->colors + seq->firstColor;
    texCoords = seq->texCoords + seq->firstTexCoord;
    vertexSkip = seq->vertexSkip;
    colorSkip = seq->colorSkip;
    texSkip = seq->texCoordSkip;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    for (;;) {
        if (!startPacket) {
            VP_GET_STRIP_ROOM(room, mgr, 0xDF);
            if (room < 3) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vPrelitTriangleStripWithUVs_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_ADD_CODE(VIF_MSCNT);
            }
            if (VP_IsPending(mgr)) {
                s32 size;

                VP_SEND_BUFFER(out);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            VP_GET_STRIP_ROOM(room, mgr, 0xDE);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            startPacket = 0;
            out = mgr->write++;
            tags->stripCount = (s32 *)out;
            mgr->vuInputSize++;
            ZERO_QUAD(*out);
        }
        (*tags->stripCount)++;
        if (count <= room) {
            n = count;
        } else {
            n = room;
        }
        VP_AddUnpackOne(mgr);
        out = mgr->write++;
        tags->gifTag = (VP_GifTag *)out;
        ((u64 *)out)[0] = (s64)n | 0x3002400000000000;
        ((u64 *)out)[1] = 0x412;
        mgr->vuInputSize++;
        size = n * 3;
        mgr->vuOutputSize += size + 1;

        VP_ADD_CODE(VP_UNPACK(n, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write;
        mgr->write = out + n;
        src = vertices;
        for (k = n >> 1; k > 0; k--) {
            out[0] = *src++;
            out[1] = *src;
            out += 2;
            src += vertexSkip;
        }
        vertices += ((n - 2) >> 1) * (vertexSkip + 1);
        mgr->vuInputSize += n;

        out = mgr->write++;
        ZERO_QUAD(*out);
        ((u32 *)out)[1] = VIF_STMASK;
        ((u32 *)out)[2] = 0x50;
        ((u32 *)out)[3] = VP_UNPACK(n, mgr->vuInputSize | 0x8000, VIF_UNPACK_V2_32);
        texOut = (u64 *)mgr->write;
        mgr->write += n / 2;
        texSrc = (u64 *)texCoords;
        left = n;
        if (texSkip == 1) {
            half = left >> 1;
            for (i = half; i > 0; i--) {
                *(u128 *)texOut = *(u128 *)texSrc;
                texSrc += 2;
                texOut += 2;
            }
            left -= half * 2;
        }
        for (i = left >> 1; i > 0; i--) {
            texOut[0] = *texSrc++;
            texOut[1] = *texSrc;
            texOut += 2;
            texSrc += texSkip;
        }
        texCoords += ((n - 2) >> 1) * (texSkip + 1);
        mgr->vuInputSize += n;

        VP_ADD_CODE(VP_UNPACK(n, mgr->vuInputSize | 0xC000, VIF_UNPACK_V4_8));
        out = mgr->write;
        size = n / 4 + 1;
        end = out + size;
        mgr->write += size;
        ZERO_QUAD(end[-1]);
        colorOut = (u32 *)out;
        first = (VP_Color *)out;
        rest = n;
        colorSrc = (u32 *)colors;
        if (colorSkip == 1) {
            quads = rest >> 2;
            for (j = quads; j > 0; j--) {
                *(u128 *)colorOut = *(u128 *)colorSrc;
                colorSrc += 4;
                colorOut += 4;
            }
            rest -= quads * 4;
        }
        for (j = rest >> 1; j > 0; j--) {
            colorOut[0] = *colorSrc++;
            colorOut[1] = *colorSrc;
            colorOut += 2;
            colorSrc += colorSkip;
        }
        first[0].b &= 0xFE;
        colors += ((n - 2) >> 1) * (colorSkip + 1);
        first[1].b &= 0xFE;
        mgr->vuInputSize += n;
        count -= n;
        if (!count) {
            break;
        }
        count += 2;
    }
}

void vPrelitTriangleStripWithUVs_EndCurrentVUPacket(void)
{
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;
    u8 pending = mgr->vuInputSize || mgr->vuOutputSize;

    if (pending) {
        mgr->tags.gifTag->eop = 1;
    }
}

void vPrelitTriangleStripWithUVs_InitDataSequenceParamStruct(VP_DataSequence *seq)
{
    seq->vertexSkip = 1;
    seq->firstVertex = 0;
    seq->colorSkip = 1;
    seq->firstColor = 0;
    seq->texCoordSkip = 1;
    seq->firstTexCoord = 0;
}

void vPrelitTriangleStripWithoutUVs_StartVUPacketFormat(void)
{
}

void vPrelitTriangleStripWithoutUVs_AddDataSequence(void *data)
{
    VP_PacketTags *tags;
    s32 room;
    VP_Color *first;
    s32 count;
    s32 size;
    s32 n;
    VP_ColorSequence *seq;
    u8 startPacket;
    u128 *src;
    u128 *vertices;
    s32 vertexSkip;
    u32 *colorOut;
    s32 quads;
    VP_Color *colors;
    s32 i;
    u128 *end;
    u32 *colorSrc;
    s32 left;
    u128 *out;
    VP_VUPacketMgr *mgr;
    s32 k;
    s32 colorSkip;

    mgr = VP_spCurrentVUPacketMgr_g;
    startPacket = 0;
    seq = data;
    if (seq->count <= 2) {
        return;
    }
#ifndef VERSION_RELEASE
    CO_vAddCommandDataVURCNT(2, seq->count - 2);
#endif
    tags = &mgr->tags;
    count = seq->count;
    vertices = (u128 *)(seq->vertices + seq->firstVertex);
    vertexSkip = seq->vertexSkip;
    colors = seq->colors + seq->firstColor;
    colorSkip = seq->colorSkip;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    for (;;) {
        if (!startPacket) {
            VP_GET_STRIP_ROOM(room, mgr, 0xDF);
            if (room < 3) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vPrelitTriangleStripWithUVs_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_ADD_CODE(VIF_MSCNT);
            }
            if (VP_IsPending(mgr)) {
                s32 size;

                VP_SEND_BUFFER(out);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            VP_GET_STRIP_ROOM(room, mgr, 0xDE);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            startPacket = 0;
            out = mgr->write++;
            tags->stripCount = (s32 *)out;
            mgr->vuInputSize++;
            ZERO_QUAD(*out);
        }
        (*tags->stripCount)++;
        if (count <= room) {
            n = count;
        } else {
            n = room;
        }
        VP_AddUnpackOne(mgr);
        out = mgr->write++;
        tags->gifTag = (VP_GifTag *)out;
        ((u64 *)out)[0] = (s64)n | 0x3002400000000000;
        ((u64 *)out)[1] = 0x412;
        mgr->vuInputSize++;
        size = n * 3;
        mgr->vuOutputSize += size + 1;

        VP_ADD_CODE(VP_UNPACK(n, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write;
        mgr->write = out + n;
        src = vertices;
        for (k = n >> 1; k > 0; k--) {
            out[0] = *src++;
            out[1] = *src;
            out += 2;
            src += vertexSkip;
        }
        vertices += ((n - 2) >> 1) * (vertexSkip + 1);
        mgr->vuInputSize += n;
        mgr->vuInputSize += n;

        VP_ADD_CODE(VP_UnpackCode(n, mgr->vuInputSize | 0xC000, VIF_UNPACK_V4_8));
        out = mgr->write;
        size = n / 4 + 1;
        end = out + size;
        mgr->write += size;
        ZERO_QUAD(end[-1]);
        colorOut = (u32 *)out;
        first = (VP_Color *)out;
        left = n;
        colorSrc = (u32 *)colors;
        if (colorSkip == 1) {
            quads = left >> 2;
            for (i = quads; i > 0; i--) {
                *(u128 *)colorOut = *(u128 *)colorSrc;
                colorSrc += 4;
                colorOut += 4;
            }
            left -= quads * 4;
        }
        for (i = left >> 1; i > 0; i--) {
            colorOut[0] = *colorSrc++;
            colorOut[1] = *colorSrc;
            colorOut += 2;
            colorSrc += colorSkip;
        }
        first[0].b &= 0xFE;
        colors += ((n - 2) >> 1) * (colorSkip + 1);
        first[1].b &= 0xFE;
        mgr->vuInputSize += n;
        count -= n;
        if (!count) {
            break;
        }
        count += 2;
    }
}

void vPrelitTriangleStripWithoutUVs_EndCurrentVUPacket(void)
{
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;
    u8 pending = mgr->vuInputSize || mgr->vuOutputSize;

    if (pending) {
        mgr->tags.gifTag->eop = 1;
    }
}

void vPrelitTriangleStripWithoutUVs_InitDataSequenceParamStruct(VP_DataSequence *seq)
{
    seq->vertexSkip = 1;
    seq->firstVertex = 0;
    seq->colorSkip = 1;
    seq->firstColor = 0;
}

void vParticle_StartVUPacketFormat(void)
{
}

void vParticle_AddDataSequence(void *data)
{
#ifdef VERSION_RELEASE
    Particle *particle;
    s32 i;
    VP_VUPacketMgr *mgr;
    s32 room2;
    s32 n;
    s32 size;
    s32 count;
    u8 startPacket;
    u128 *out;
    s32 room;
    VP_ParticleSequence *sequence;
#else
    Particle *particle;
    s32 room2;
    s32 count;
    u8 startPacket;
    s32 size;
    s32 i;
    VP_VUPacketMgr *mgr;
    u128 *out;
    s32 n;
    s32 room;
    VP_ParticleSequence *sequence;
#endif

    mgr = VP_spCurrentVUPacketMgr_g;
    startPacket = 0;
    sequence = data;
    if (!sequence->count) {
        return;
    }
#ifndef VERSION_RELEASE
    CO_vAddCommandDataVURCNT(3, sequence->count);
#endif
    count = sequence->count;
    particle = (Particle *)sequence->particles;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    do {
        if (!startPacket) {
            room = VP_GetRoom(mgr, 0xDF);
            if (room <= 0) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vParticle_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_ADD_CODE(VIF_MSCNT);
            }
            if (VP_IsPending(mgr)) {
                VP_SEND_BUFFER(out);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            VP_GET_ROOM(room, mgr, 0xDE);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            out = mgr->write++;
            startPacket = 0;
            mgr->vuInputSize++;
            ZERO_QUAD(*out);
        }
        if (count <= room) {
            n = count;
        } else {
            n = room;
        }
        VP_AddUnpackOne(mgr);
        out = mgr->write++;
        ((u64 *)out)[0] = (s64)n | 0x2000400000008000;
        ((u64 *)out)[1] = 0x41;
        mgr->vuInputSize++;
        mgr->vuOutputSize += n * 2 + 1;
        VP_ADD_CODE(VP_UnpackCode(n * 2, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write;
        mgr->write = out + n * 2;
        for (i = n; i > 0; i--) {
            out[0] = *(u128 *)&particle->position;
            out[1] = *(u128 *)&particle->color;
            out += 2;
            particle = (Particle *)((u8 *)particle + SIMPLE_PARTICLE_SIZE);
        }
        count -= n;
        VP_AddUsed(mgr, n * 2);
    } while (count);
}

void vParticle_EndCurrentVUPacket(void)
{
}

void vParticle_InitDataSequenceParamStruct(void)
{
}

#ifdef VERSION_RELEASE
#ifdef __MWERKS__
static inline void Prefetch(const void *p)
{
    asm {
        .set noreorder
        pref 0, 0(p)
        .set reorder
    }
}
#else
static inline void Prefetch(const void *p)
{
    __builtin_prefetch(p);
}
#endif
#endif

void vFlatRect_StartVUPacketFormat(void)
{
}

#ifdef VERSION_RELEASE
void vFlatRect_AddDataSequence(void *data)
{
    s32 n;
    s32 room;
    u128 *out;
    s32 room2;
    Particle *particle;
    u128 *tag;
    s32 i;
    u8 startPacket;
    s32 count;
    u8 *next;
    VP_VUPacketMgr *mgr;
    VP_ParticleSequence *sequence;
    u8 *dest;
    s32 size;

    mgr = VP_spCurrentVUPacketMgr_g;
    sequence = data;
    startPacket = 0;
    if (!sequence->count) {
        return;
    }
    count = sequence->count;
    particle = (Particle *)sequence->particles;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    do {
        if (!startPacket) {
            room = VP_GetRectRoom(mgr, 0xDF);
            if (room <= 0) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vFlatRect_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_AddMscnt(mgr);
            }
            if (VP_IsPending(mgr)) {
                VP_SEND_BUFFER(dest);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            VP_GET_RECT_ROOM(room, mgr, 0xDE);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            tag = mgr->write++;
            startPacket = 0;
            mgr->vuInputSize++;
            ZERO_QUAD(*tag);
        }
        if (count <= room) {
            n = count;
        } else {
            n = room;
        }
        VP_ADD_CODE(VP_UNPACK(1, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = VP_Next(mgr);
        ((u64 *)out)[0] = (s64)n | 0x3002400000008000;
        ((u64 *)out)[1] = 0x412;
        mgr->vuInputSize++;
        mgr->vuOutputSize += n * 3 * 4 + 1;
        size = n * 3;
        VP_ADD_CODE(VP_UnpackV4(n * 3, mgr->vuInputSize));
        out = mgr->write;
        mgr->write += size;
        i = n;
        Prefetch((u8 *)particle + SIMPLE_PARTICLE_SIZE);
        while (i > 0) {
            u128 position = ((u128 *)particle)[0];
            u128 rotation = ((u128 *)particle)[1];
            u128 color = ((u128 *)particle)[2];

            next = (u8 *)particle + 2 * SIMPLE_PARTICLE_SIZE;
            i--;
            Prefetch(next);
            out[0] = position;
            out[1] = rotation;
            out[2] = color;
            particle = (Particle *)((u8 *)particle + SIMPLE_PARTICLE_SIZE);
            out += 3;
        }
        VP_AddUsed(mgr, n * 3);
        count -= n;
    } while (count);
}
#else
void vFlatRect_AddDataSequence(void *data)
{
    s32 n;
    Particle *particle;
    VP_ParticleSequence *sequence;
    s32 room2;
    u128 *out;
    s32 count;
    u8 startPacket;
    s32 size;
    s32 i;
    VP_VUPacketMgr *mgr;
    s32 room;

    mgr = VP_spCurrentVUPacketMgr_g;
    startPacket = 0;
    sequence = data;
    if (!sequence->count) {
        return;
    }
    CO_vAddCommandDataVURCNT(4, sequence->count);
    count = sequence->count;
    particle = (Particle *)sequence->particles;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    do {
        if (!startPacket) {
            VP_GET_RECT_ROOM(room, mgr, 0xDF);
            if (room <= 0) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vFlatRect_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_ADD_CODE(VIF_MSCNT);
            }
            if (VP_IsPending(mgr)) {
                VP_SEND_BUFFER(out);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            VP_GET_RECT_ROOM(room, mgr, 0xDE);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            startPacket = 0;
            out = mgr->write++;
            mgr->vuInputSize++;
            ZERO_QUAD(*out);
        }
        if (count <= room) {
            n = count;
        } else {
            n = room;
        }
        VP_AddUnpackOne(mgr);
        out = mgr->write++;
        ((u64 *)out)[0] = (s64)n | 0x3002400000008000;
        ((u64 *)out)[1] = 0x412;
        mgr->vuInputSize++;
        mgr->vuOutputSize += n * 3 * 4 + 1;
        size = n * 3;
        VP_ADD_CODE(VP_UNPACK(size, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write;
        mgr->write += n * 3;
        for (i = n; i > 0; i--) {
            out[0] = ((u128 *)particle)[2];
            out[1] = ((u128 *)particle)[3];
            out[2] = ((u128 *)particle)[4];
            out += 3;
            particle = (Particle *)((u8 *)particle + 0x70);
        }
        count -= n;
        mgr->vuInputSize += n * 3;
    } while (count);
}
#endif

void vFlatRect_EndCurrentVUPacket(void)
{
}

void vFlatRect_InitDataSequenceParamStruct(void)
{
}

void vFlatCylinder_StartVUPacketFormat(void)
{
}

#ifdef VERSION_RELEASE
void vFlatCylinder_AddDataSequence(void *data)
{
    u128 *colors;
    s32 resume;
    u128 *pointsPrev;
    s32 more;
    VP_VUPacketMgr *mgr;
    VP_CylinderSequence *sequence;
    u8 *dest;
    s32 size;
    u128 *colorsPrev;
    u128 *points;
    s32 count;
    s32 step;
    u128 *colorsEnd;
    Vec4 begin[2];
    s32 room;
    u128 *pointsEnd;
    u128 *out;
    s32 n;
    Vec4 end[2];
    s32 i;
    u128 *tag;
    u8 startPacket;
    VP_PacketTags *tags;

    mgr = VP_spCurrentVUPacketMgr_g;
    startPacket = 0;
    resume = 0;
    sequence = data;
    if (sequence->count < 2) {
        return;
    }
    tags = &mgr->tags;
    step = sequence->flags & 1 ? 0 : 1;
    count = sequence->count;
    points = sequence->points;
    colors = sequence->colors;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    for (;;) {
        more = 0;
        if (!startPacket) {
            room = VP_GetCylinderRoom(mgr, 0xDF);
            if (room < 4) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vFlatCylinder_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_AddMscnt(mgr);
            }
            if (VP_IsPending(mgr)) {
                VP_SEND_BUFFER(dest);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            room = VP_MIN((0xDE - mgr->vuInputSize) / 2, (0xDF - mgr->vuOutputSize) / 6);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            startPacket = 0;
            tag = mgr->write++;
            tags->stripCount = (s32 *)tag;
            mgr->vuInputSize++;
            ZERO_QUAD(*tag);
        }
        (*tags->stripCount)++;
        if (count + resume <= room) {
            n = count + resume;
        } else {
            n = room;
            pointsEnd = VP_At(points + n - resume, -1);
            pointsPrev = VP_At(pointsEnd, -1);
            colorsEnd = VP_At(colors, step * (n - resume - 1));
            colorsPrev = colorsEnd - step;
            Vec_Lerp(&end[0], pointsPrev, pointsEnd, 0.5f);
            Vec_Lerp(&end[1], colorsPrev, colorsEnd, 0.5f);
            more = 1;
        }
        VP_ADD_CODE(VP_UNPACK(1, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = VP_Next(mgr);
        tags->gifTag = (VP_GifTag *)out;
        ((u64 *)out)[0] = (s64)n | 0x3002400000000000;
        ((u64 *)out)[1] = 0x412;
        mgr->vuInputSize++;
        mgr->vuOutputSize += n * 3 * 2 + 1;
        VP_ADD_CODE(VP_UnpackPairs(n * 2, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write;
        mgr->write = out + n * 2;
        if (resume) {
            out[0] = *(u128 *)&begin[0];
            out[1] = *(u128 *)&begin[1];
            out += 2;
        }
        for (i = n - resume - more; i > 0; i--) {
            out[0] = *points++;
            out[1] = *colors;
            out += 2;
            colors += step;
        }
        if (more) {
            out[0] = *(u128 *)&end[0];
            out[1] = *(u128 *)&end[1];
        }
        mgr->vuInputSize += n * 2;
        count = count - (n - resume - more);
        if (!count) {
            break;
        }
        resume = 1;
        CopyQuad(&begin[0], &end[0]);
        CopyQuad(&begin[1], &end[1]);
    }
}
#else
void vFlatCylinder_AddDataSequence(void *data)
{
    u128 *colors;
    u8 startPacket;
    s32 resume;
    s32 more;
    VP_VUPacketMgr *mgr;
    s32 room;
    u8 *dest;
    s32 size;
    u128 *points;
    u128 *colorsEnd;
    s32 count;
    s32 step;
    u128 *pointsPrev;
    Vec4 begin[2];
    VP_CylinderSequence *sequence;
    u128 *pointsEnd;
    Vec4 end[2];
    s32 n;
    s32 i;
    VP_PacketTags *tags;
    u128 *colorsPrev;
    u128 *out;

    mgr = VP_spCurrentVUPacketMgr_g;
    startPacket = 0;
    resume = 0;
    sequence = data;
    if (sequence->count < 2) {
        return;
    }
    CO_vAddCommandDataVURCNT(5, sequence->count);
    tags = &mgr->tags;
    step = sequence->flags & 1 ? 0 : 1;
    count = sequence->count;
    points = sequence->points;
    colors = sequence->colors;
    if (mgr->startPacket) {
        mgr->startPacket = 0;
        startPacket = 1;
    }
    for (;;) {
        more = 0;
        if (!startPacket) {
            room = VP_MIN((0xDF - mgr->vuInputSize) / 2, (0xDF - mgr->vuOutputSize) / 6);
            if (room < 4) {
                startPacket = 1;
            }
        }
        if (startPacket) {
            vFlatCylinder_EndCurrentVUPacket();
            if (VP_IsPending(mgr)) {
                VP_AddMscnt(mgr);
            }
            if (VP_IsPending(mgr)) {
                VP_SEND_BUFFER(dest);
            } else {
                VP_SelectBuffer(mgr, mgr->buffer);
            }
            mgr->vuInputSize = 0;
            mgr->vuOutputSize = 0;
            room = VP_MIN((0xDE - mgr->vuInputSize) / 2, (0xDF - mgr->vuOutputSize) / 6);
            VP_ADD_CODE(VIF_UNPACK_V4_32 | 1 << 16 | 0x8000);
            startPacket = 0;
            out = mgr->write++;
            tags->stripCount = (s32 *)out;
            mgr->vuInputSize++;
            ZERO_QUAD(*out);
        }
        (*tags->stripCount)++;
        if (count + resume <= room) {
            n = count + resume;
        } else {
            n = room;
            pointsEnd = points + n - resume - 1;
            pointsPrev = VP_At(pointsEnd, -1);
            colorsEnd = colors + step * (n - resume - 1);
            colorsPrev = colorsEnd - step;
            Vec_Lerp(&end[0], pointsPrev, pointsEnd, 0.5f);
            Vec_Lerp(&end[1], colorsPrev, colorsEnd, 0.5f);
            more = 1;
        }
        VP_ADD_CODE(VP_UNPACK(1, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write++;
        tags->gifTag = (VP_GifTag *)out;
        ((u64 *)out)[0] = (s64)n | 0x3002400000000000;
        ((u64 *)out)[1] = 0x412;
        mgr->vuInputSize++;
        mgr->vuOutputSize += n * 3 * 2 + 1;
        VP_ADD_CODE(VP_UnpackPairs(n * 2, mgr->vuInputSize | 0x8000, VIF_UNPACK_V4_32));
        out = mgr->write;
        mgr->write = out + n * 2;
        if (resume) {
            out[0] = *(u128 *)&begin[0];
            out[1] = *(u128 *)&begin[1];
            out += 2;
        }
        for (i = n - resume - more; i > 0; i--) {
            out[0] = *points++;
            out[1] = *colors;
            out += 2;
            colors += step;
        }
        if (more) {
            out[0] = *(u128 *)&end[0];
            out[1] = *(u128 *)&end[1];
        }
        VP_AddUsed(mgr, n * 2);
        count = count - (n - resume - more);
        if (!count) {
            break;
        }
        resume = 1;
        CopyQuad(&begin[0], &end[0]);
        CopyQuad(&begin[1], &end[1]);
    }
}
#endif

void vFlatCylinder_EndCurrentVUPacket(void)
{
    VP_VUPacketMgr *mgr = VP_spCurrentVUPacketMgr_g;
    u8 pending = mgr->vuInputSize || mgr->vuOutputSize;

    if (pending) {
        mgr->tags.gifTag->eop = 1;
    }
}

void vFlatCylinder_InitDataSequenceParamStruct(void)
{
}

GLOBAL(VP_Format spVUPacketFormats_g[]);
GLOBAL(VP_VUPacketMgr *VP_spCurrentVUPacketMgr_g);
GLOBAL(u8 VP_sVUPacketMgr_g[0x30]);
