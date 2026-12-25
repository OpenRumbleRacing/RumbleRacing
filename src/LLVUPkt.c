/*
 * This file builds data packets of quads and triangle strips for vector unit 1. It writes
 * the vertices, the colors and, for quads, the texture coordinates. Then it adds the packets
 * to the display list, or it writes the quads to a buffer that the caller gives. The shadows
 * and the light trails use these functions.
 */

#include "types.h"
#include "lllist.h"
#include "ps2hw.h"

typedef struct {
    u32 vertices[4][4];
    struct {
        u32 u;
        u32 unk_4;
        u32 v;
        u32 lastDrawn;
    } texCoords[4];
} VP_Quad;
ASSERT_SIZE(VP_Quad, 0x80);

typedef union {
    u128 quad;
    u32  word[4];
    u64  dword[2];
    f32  f[4];
} VP_Quadword;

s32 VP_iBuildAndAddVUData_TriQuads(void *buffer, u32 room, VP_Quad *quads, s32 count, u128 *color)
{
    VP_Quadword *vertices;
    VP_Quadword *out;
    VP_Quadword *texCoords;
    s32 i;
    u32 offset;
    s32 n;
    VP_Quadword *start;
    u32 size;

    if (buffer) {
        size = room;
        out = buffer;
        start = buffer;
    } else {
        size = 12000;
        out = DL_xpLockDisplayListBuffer(size);
        start = out;
    }
    while (count) {
        if (count <= 15) {
            n = count;
        } else {
            n = 15;
        }
        count -= n;
        if (((u32)((u8 *)out - (u8 *)start) >> 4) + n * 12 + 4 > size) {
            break;
        }
        out[0].quad = 0;
        out[0].word[3] = (n * 12 + 2) << 16 | VIF_UNPACK_V4_32 | 0x8000;
        out[1].quad = 1;
        out[2].dword[0] = (n * 4) | ((u64)0x30024000 << 32 | 0x8000);
        out[2].dword[1] = 0x412;
        vertices = out + 3;
        offset = n * 4 * sizeof(VP_Quadword);
        texCoords = (VP_Quadword *)(offset + (u32)out) + 3;
        out = texCoords + n * 4;
        for (i = 0; i < n; i++) {
            vertices[0].quad = *(u128 *)quads->vertices[0];
            texCoords[0].word[0] = quads->texCoords[0].u;
            texCoords[0].word[1] = quads->texCoords[0].v;
            texCoords[0].f[2] = 1.0f;
            out[0].quad = *color;
            vertices[1].quad = *(u128 *)quads->vertices[1];
            texCoords[1].word[0] = quads->texCoords[1].u;
            texCoords[1].word[1] = quads->texCoords[1].v;
            texCoords[1].f[2] = 1.0f;
            out[1].quad = *color;
            vertices[2].quad = *(u128 *)quads->vertices[3];
            texCoords[2].word[0] = quads->texCoords[3].u;
            texCoords[2].word[1] = quads->texCoords[3].v;
            texCoords[2].f[2] = 1.0f;
            out[2].quad = *color;
            out[2].word[2] |= 1;
            vertices[3].quad = *(u128 *)quads->vertices[2];
            texCoords[3].word[0] = quads->texCoords[2].u;
            texCoords[3].word[1] = quads->texCoords[2].v;
            texCoords[3].f[2] = 1.0f;
            out[3].quad = *color;
            if (quads->texCoords[0].lastDrawn) {
                out[3].word[2] |= 1;
            }
            vertices += 4;
            texCoords += 4;
            out += 4;
            quads++;
        }
        out->quad = 0;
        out->word[3] = VIF_MSCNT;
        out++;
    }
    size = (u32)((u8 *)out - (u8 *)start) >> 4;
    if (!buffer) {
        DL_vUnlockAndAddDataToDisplayList(size);
    }
    return size;
}

void VP_vBuildAndAddVUData_TriStrips(u128 *vertices, u128 *colors, s32 count)
{
    VP_Quadword *start;
    VP_Quadword *out;
    VP_Quadword *vertex;
    s32 n;
    s32 i;

    out = DL_xpLockDisplayListBuffer(12000);
    start = out;
    while (count) {
        n = count <= 60 ? count : 60;
        out[0].word[0] = 0;
        out[0].word[1] = 0;
        out[0].word[2] = 0;
        out[0].word[3] = (n * 3 + 2) << 16 | VIF_UNPACK_V4_32 | 0x8000;
        out[1].word[0] = 1;
        out[1].word[1] = 0;
        out[1].word[2] = 0;
        out[1].word[3] = 0;
        out[2].dword[0] = (s64)n | ((u64)0x30024000 << 32 | 0x8000);
        out[2].dword[1] = 0x412;
        vertex = out + 3;
        out = out + n + n + 3;
        count -= n;
        for (i = 0; i < n; i++) {
            vertex->quad = *vertices;
            out->quad = *colors;
            if (i >= 2) {
                out->word[2] |= 1;
            } else {
                out->word[2] &= ~1;
            }
            vertex++;
            out++;
            vertices++;
            colors++;
        }
        out->word[0] = 0;
        out->word[1] = 0;
        out->word[2] = 0;
        out->word[3] = VIF_MSCNT;
        out++;
    }
    DL_vUnlockAndAddDataToDisplayList((u32)((u8 *)out - (u8 *)start) >> 4);
}
