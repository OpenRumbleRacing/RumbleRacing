/*
 * This file contains tools for the special effects. The first part controls an object pool,
 * which is a memory block with a list of free objects and a list of active objects. The
 * second part builds GIF packets that draw quads with a texture and a blend mode. The
 * effects code uses the object pool for trail points and the GIF packets for particles.
 */

#include "types.h"
#include "ucamera.h"
#include "ucirc.h"
#include "ps2hw.h"
#include "lldisp.h"
#include "lllist.h"

typedef struct PoolObject {
    struct PoolObject *next;
} PoolObject;

typedef struct {
    void       *buffer;
    PoolObject *active;
    PoolObject *free;
} ObjectPool;

#define GIF_PACKET_QUADS 5000

extern u8    gbTextured;
extern s32   gCurrParticleGifPacketWord;
extern u128 *gParticleGifPackets;
extern u128  gcZBuff1_NoUpdate;
extern u128  gcZBuff1_Update;
extern u128  gcTest1_Add;
extern u128  gcTest1_Opaque;
extern u128  gcAlpha1_Sub;
extern u128  gcAlpha1_Add;
extern u128  gcAlpha1_Opaque;
extern u128  gcDefColoringGifTag;
extern u128  gcDefTextureAndColoringGifTag;
extern u128  gcSetPrimitiveMode1;
extern u128  gcSetPrimitiveMode0;
extern u128  gcSetAlphaMode1;
extern u128  gcSetAlphaMode0;

typedef union {
    u128 quad;
    u64  dwords[2];
    u32  words[4];
} GifQuad;

#ifdef __MWERKS__
static inline s64 Quad_IsSet(register u128 x)
{
    register s64 any;

    asm {
        .set noreorder
        pcpyud any, x, x
        or any, any, x
        .set reorder
    }
    return any;
}
#else
static inline s64 Quad_IsSet(u128 x)
{
    return x.lo | x.hi;
}
#endif

void ObjectPool_Free(ObjectPool *pool)
{
    if (pool->buffer) {
        Circular_MemFreeFunc(pool->buffer);
        pool->buffer = NULL;
    }
}

s32 ObjectPool_Init(ObjectPool *pool, s32 size, s32 count)
{
    s32 i;

    pool->buffer = Circular_MemAllocFunc(size * count, 2, OBJECT_ALIGN);
    if (!pool->buffer) {
        return 0;
    }
    for (i = 0; i < count - 1; i++) {
        ((PoolObject *)((u8 *)pool->buffer + i * size))->next = (PoolObject *)((u8 *)pool->buffer + (i + 1) * size);
    }
    ((PoolObject *)((u8 *)pool->buffer + i * size))->next = NULL;
    pool->free = pool->buffer;
    pool->active = NULL;
    return 1;
}

PoolObject *ObjectPool_ActivateObject(ObjectPool *pool)
{
    PoolObject *object = pool->free;

    if (object) {
        pool->free = object->next;
        object->next = pool->active;
        pool->active = object;
    }
    return object;
}

void ObjectPool_DeactivateObject(ObjectPool *pool, PoolObject *prev, PoolObject *object)
{
    if (prev) {
        prev->next = object->next;
    } else {
        pool->active = object->next;
    }
    object->next = pool->free;
    pool->free = object;
}

void SFXUtil_InitGlobalParticleGifData(void)
{
    GifQuad quad;
    u32 zbuffer;

    quad.words[0] = 0x8003;
    quad.words[1] = 0x10000000;
    quad.words[2] = 0xE;
    quad.words[3] = 0;
    gcDefTextureAndColoringGifTag = quad.quad;
    quad.words[0] = 0x8002;
    quad.words[1] = 0x10000000;
    quad.words[2] = 0xE;
    quad.words[3] = 0;
    gcDefColoringGifTag = quad.quad;
    quad.dwords[0] = 0x44;
    quad.dwords[1] = GS_ALPHA_1;
    gcAlpha1_Opaque = quad.quad;
    quad.dwords[0] = 0x48;
    quad.dwords[1] = GS_ALPHA_1;
    gcAlpha1_Add = quad.quad;
    quad.dwords[0] = 0x42;
    quad.dwords[1] = GS_ALPHA_1;
    gcAlpha1_Sub = quad.quad;
    quad.dwords[0] = 0x70000;
    quad.dwords[1] = GS_TEST_1;
    gcTest1_Opaque = quad.quad;
    quad.dwords[0] = 0x30000;
    quad.dwords[1] = GS_TEST_1;
    gcTest1_Add = quad.quad;
    zbuffer = Displ_GetZBuffInfo();
    quad.words[0] = zbuffer;
    quad.words[1] = 0;
    quad.dwords[1] = GS_ZBUF_1;
    gcZBuff1_Update = quad.quad;
    quad.words[0] = zbuffer;
    quad.words[1] = 1;
    quad.dwords[1] = GS_ZBUF_1;
    gcZBuff1_NoUpdate = quad.quad;
    quad.words[0] = 0x8001;
    quad.words[1] = 0x10000000;
    quad.words[2] = 0xE;
    quad.words[3] = 0;
    gcSetAlphaMode0 = quad.quad;
    quad.dwords[1] = GS_TEXA;
    quad.dwords[0] = 0x4000008080;
    gcSetAlphaMode1 = quad.quad;
    quad.words[0] = 0x8001;
    quad.words[1] = 0x10000000;
    quad.words[2] = 0xE;
    quad.words[3] = 0;
    gcSetPrimitiveMode0 = quad.quad;
    quad.dwords[1] = GS_PRMODECONT;
    quad.dwords[0] = 1;
    gcSetPrimitiveMode1 = quad.quad;
}

void SFXUtil_SetAlphaMode(void)
{
    s32 i = gCurrParticleGifPacketWord / 4;

    gParticleGifPackets[i++] = gcSetAlphaMode0;
    gParticleGifPackets[i++] = gcSetAlphaMode1;
    gCurrParticleGifPacketWord = i * 4;
}

void SFXUtil_SetPrimitiveMode(void)
{
    s32 i = gCurrParticleGifPacketWord / 4;

    gParticleGifPackets[i++] = gcSetPrimitiveMode0;
    gParticleGifPackets[i++] = gcSetPrimitiveMode1;
    gCurrParticleGifPacketWord = i * 4;
}

void *SFXUtil_GifPacket_Start(void)
{
    gParticleGifPackets = DL_xpLockDisplayListBuffer(GIF_PACKET_QUADS);
    gCurrParticleGifPacketWord = 4;
    return gParticleGifPackets;
}

void SFXUtil_GifPacket_End(void)
{
    u32 *packet = (u32 *)gParticleGifPackets;

    if (gCurrParticleGifPacketWord <= 4) {
        DL_vUnlockAndAddDataToDisplayList(0);
    } else {
        packet[0] = 0;
        packet[1] = 0;
        packet[2] = 0x13000000;
        packet[3] = 0x50000000 | (gCurrParticleGifPacketWord / 4 - 1);
        DL_vUnlockAndAddDataToDisplayList(gCurrParticleGifPacketWord / 4);
    }
}

void SFXUtil_GifPacket_AddQuad(ScreenPoint *points, s32 *order, u8 r, u8 g, u8 b, u8 a)
{
    u32 *packet = (u32 *)gParticleGifPackets;
    s32 word = gCurrParticleGifPacketWord;
    f32 u0 = 0.0f;
    f32 u1 = 1.0f;
    f32 q;

    if ((word + 100) / 4 <= GIF_PACKET_QUADS) {
        packet[word++] = 0x8004;
        packet[word++] = 0x30004000 | (0x4C | (gbTextured == 0 ? 0 : 1) << 4) << 15;
        packet[word++] = 0x412;
        packet[word++] = 0;

        q = points[order[0]].q;
        ((f32 *)packet)[word++] = u0 * q;
        ((f32 *)packet)[word++] = u0 * q;
        ((f32 *)packet)[word++] = q;
        packet[word++] = 0;
        packet[word++] = r;
        packet[word++] = g;
        packet[word++] = b;
        packet[word++] = a;
        packet[word++] = points[order[0]].x << 4;
        packet[word++] = points[order[0]].y << 4;
        packet[word++] = points[order[0]].z << 4;
        packet[word++] = 0;

        q = points[order[1]].q;
        ((f32 *)packet)[word++] = u1 * q;
        ((f32 *)packet)[word++] = u0 * q;
        ((f32 *)packet)[word++] = q;
        packet[word++] = 0;
        packet[word++] = r;
        packet[word++] = g;
        packet[word++] = b;
        packet[word++] = a;
        packet[word++] = points[order[1]].x << 4;
        packet[word++] = points[order[1]].y << 4;
        packet[word++] = points[order[1]].z << 4;
        packet[word++] = 0;

        q = points[order[2]].q;
        ((f32 *)packet)[word++] = u0 * q;
        ((f32 *)packet)[word++] = u1 * q;
        ((f32 *)packet)[word++] = q;
        packet[word++] = 0;
        packet[word++] = r;
        packet[word++] = g;
        packet[word++] = b;
        packet[word++] = a;
        packet[word++] = points[order[2]].x << 4;
        packet[word++] = points[order[2]].y << 4;
        packet[word++] = points[order[2]].z << 4;
        packet[word++] = 0;

        q = points[order[3]].q;
        ((f32 *)packet)[word++] = u1 * q;
        ((f32 *)packet)[word++] = u1 * q;
        ((f32 *)packet)[word++] = q;
        packet[word++] = 0;
        packet[word++] = r;
        packet[word++] = g;
        packet[word++] = b;
        packet[word++] = a;
        packet[word++] = points[order[3]].x << 4;
        packet[word++] = points[order[3]].y << 4;
        packet[word++] = points[order[3]].z << 4;
        packet[word++] = 0;
        gCurrParticleGifPacketWord = word;
    }
}

void SFXUtil_GifPacket_DefineTextureAndDrawMode(u128 tex0, u8 mode)
{
    s32 i = gCurrParticleGifPacketWord >> 2;
    u128 *packets = gParticleGifPackets;

    if (Quad_IsSet(tex0)) {
        packets[i] = gcDefTextureAndColoringGifTag;
        i++;
        packets[i] = tex0;
        i++;
        gbTextured = 1;
    } else {
        packets[i] = gcDefColoringGifTag;
        i++;
        gbTextured = 0;
    }
    switch (mode) {
    case 2:
        packets[i] = gcAlpha1_Add;
        i++;
        packets[i] = gcZBuff1_NoUpdate;
        i++;
        break;
    case 3:
        packets[i] = gcAlpha1_Sub;
        i++;
        packets[i] = gcZBuff1_NoUpdate;
        i++;
        break;
    case 1:
    case 0:
    default:
        packets[i] = gcAlpha1_Opaque;
        i++;
        packets[i] = gcZBuff1_Update;
        i++;
        break;
    }
    gCurrParticleGifPacketWord = i << 2;
}

GLOBAL(s32 gCurrParticleGifPacketWord);
GLOBAL(u8 gbTextured);
GLOBAL(u128 gcZBuff1_NoUpdate);
GLOBAL(u128 gcZBuff1_Update);
GLOBAL(u128 gcTest1_Add);
GLOBAL(u128 gcTest1_Opaque);
GLOBAL(u128 gcAlpha1_Sub);
GLOBAL(u128 gcAlpha1_Add);
GLOBAL(u128 gcAlpha1_Opaque);
GLOBAL(u128 gcDefColoringGifTag);
GLOBAL(u128 gcDefTextureAndColoringGifTag);
GLOBAL(u128 gcSetPrimitiveMode1);
GLOBAL(u128 gcSetPrimitiveMode0);
GLOBAL(u128 gcSetAlphaMode1);
GLOBAL(u128 gcSetAlphaMode0);
GLOBAL(u128 *gParticleGifPackets);
