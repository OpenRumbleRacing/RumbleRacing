/*
 * This file loads groups of textures. It reads a texture file and copies the images, their mip
 * levels and their color tables into the video memory. It can also keep a copy in the main
 * memory. Other functions find a texture by its number, clear its video memory and release a
 * texture group.
 */

#include "lltex.h"
#include "sce.h"
#include "ures.h"
#include "ucirc.h"

TX_TextureGroup *TX_spParseTextureGroupFromStream(u8 *p, s32 keep);

typedef struct {
    s32 tag;
    s32 size;
} TX_Chunk;

typedef struct {
    s32 tag;
    s32 size;
    s32 count;
} TX_TextureChunk;

void *Mem_cpy(void *dst, void *src, u32 size);
s32 VA_iMemoryMgrAlloc(void *mgr, s32 blocks);

extern u8 TX_sboPatch_Texture_Discarding;
extern u8 VA_gsVMemoryMgr[0x410];
extern u8 TX_uiCLUTImageSizeLookup[257][2];

void VA_vMemoryMgrFree(void *mgr, s32 vramBase);
void *Mem_set(void *dst, s32 value, s32 size);

TX_TextureGroup *TX_spDownloadData(Resource *res)
{
    TX_TextureGroup *group = TX_spParseTextureGroupFromStream((u8 *)res->data, 0);

    Circular_MemFreeFunc(res);
    return group;
}

static inline TX_Mip *TX_GetMip(void *texture, s32 level)
{
    TX_Mip *mip = texture;

    return mip + level;
}

TX_TextureGroup *TX_spParseTextureGroupFromStream(u8 *p, s32 keep)
{
    s32 k;
    TX_Clut *clut;
    s32 j;
    s32 count;
    TX_GroupHeader *header;
    GsLoadImage image;
    TX_Mip *mip;
    s32 i;
    u8 *q;
    TX_TextureGroup *group;
    TX_Chunk *chunk;
    s32 n;
    s32 level;

    header = (TX_GroupHeader *)(p + 0x10);
    p += 0x18;
    q = Circular_MemAllocFunc(header->numIds * 4 + 0x20 + header->numTextures * sizeof(TX_Texture) +
                                  header->numCluts * sizeof(TX_Clut),
                              2, 16);
    group = (TX_TextureGroup *)q;
    *(TX_GroupHeader *)q = *header;
    q += sizeof(TX_TextureGroup);
    group->ids = (s32 *)q;
    q += group->numIds * 4;
    group->spTextures = (TX_Texture *)q;
    q += group->numTextures * sizeof(TX_Texture);
    group->spCluts = (TX_Clut *)q;

    for (i = 0; i < group->numIds; i++) {
        group->ids[i] = *(s32 *)p;
        p += 4;
    }

    n = 0;
    for (k = 0; k < group->numChunks; k++) {
        count = ((TX_TextureChunk *)p)->count;

        p += sizeof(TX_TextureChunk);
        for (j = 0; j < count; j++, n++) {
            group->spTextures[n] = *(TX_Texture *)p;
            p += sizeof(TX_Texture);
        }
    }

    chunk = (TX_Chunk *)p;
    p += sizeof(TX_Chunk);
    for (k = 0; k < group->numCluts; k++) {
        group->spCluts[k] = ((TX_Clut *)p)[k];
    }
    p += chunk->size;

    chunk = (TX_Chunk *)p;
    p += sizeof(TX_Chunk);
    if (keep) {
        group->pixels = Circular_MemAllocFunc(chunk->size, 2, 16);
        Mem_cpy(group->pixels, p, chunk->size);
    } else {
        group->pixels = NULL;
    }
    if (TX_sboPatch_Texture_Discarding) {
        group->numBlocks -= 0x400;
    }
    if (keep) {
        group->vramBase = 0;
    } else {
        group->vramBase = VA_iMemoryMgrAlloc(VA_gsVMemoryMgr, group->numBlocks);
    }

    for (j = 0; j < group->numTextures; j++) {
        TX_Texture *texture = &group->spTextures[j];

        for (level = 0; level < texture->numLevels; level++) {
            mip = TX_GetMip(texture, level);

            mip->tbp += (s16)group->vramBase;
            if (TX_sboPatch_Texture_Discarding) {
                if (level == 0) {
                    continue;
                }
                mip->tbp -= 0x400;
            }
            if (!keep) {
                sceGsSetDefLoadImage(&image, mip->tbp, mip->tbw, texture->psm, 0, 0, texture->width >> level, mip->height);
                FlushCache(0);
                sceGsExecLoadImage(&image, p + mip->offset);
                sceGsSyncPath(0, 0);
            }
        }
        if (TX_sboPatch_Texture_Discarding) {
            texture->numLevels--;
            for (i = 0; i < texture->numLevels; i++) {
                ((TX_Mip *)texture)[i] = ((TX_Mip *)texture)[i + 1];
            }
            texture->width >>= 1;
            texture->height >>= 1;
            texture->tw--;
            texture->th--;
        }
    }

    p += chunk->size;
    if (keep) {
        group->clutData = Circular_MemAllocFunc(chunk->size, 2, 16);
        Mem_cpy(group->clutData, p + sizeof(TX_Chunk), chunk->size);
    } else {
        group->clutData = NULL;
    }

    for (k = 0; k < group->numCluts; k++) {
        clut = &group->spCluts[k];

        clut->cbp += (s16)group->vramBase;
        if (TX_sboPatch_Texture_Discarding) {
            clut->cbp -= 0x400;
        }
        if (!keep) {
            sceGsSetDefLoadImage(&image, clut->cbp, 1, clut->cpsm, 0, 0, TX_uiCLUTImageSizeLookup[clut->numColors][0],
                                 TX_uiCLUTImageSizeLookup[clut->numColors][1]);
            FlushCache(0);
            chunk = (TX_Chunk *)p;
            sceGsExecLoadImage(&image, (u8 *)(chunk + 1) + clut->offset);
            sceGsSyncPath(0, 0);
        }
    }
    return group;
}

void TX_vFreeTextureGroup(TX_TextureGroup *group)
{
    if (group->pixels) {
        Circular_MemFreeFunc(group->pixels);
    }
    if (group->clutData) {
        Circular_MemFreeFunc(group->clutData);
    }
    if (group->vramBase) {
        VA_vMemoryMgrFree(VA_gsVMemoryMgr, group->vramBase);
    }
    Circular_MemFreeFunc(group);
}

u32 TX_uiFindTextureIndexFromID(TX_TextureGroup *group, u32 id)
{
    u32 i;

    for (i = 0; i < group->numTextures; i++) {
        TX_Texture *t = &group->spTextures[i];

        if (t->id == id) {
            return i;
        }
    }
    return TX_INVALID_INDEX;
}

void TX_vClearVRAMTextureZone(TX_TextureGroup *group, u32 id)
{
    s32 bits;
    void *data;
    s32 size;
    s32 i;
    TX_Texture *texture;
    TX_Mip *mip;
    GsLoadImage image;

    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, id)];
    switch (texture->psm) {
    case PSMCT32:
        bits = 32;
        break;
    case PSMCT24:
        bits = 24;
        break;
    case PSMCT16:
        bits = 16;
        break;
    case PSMT8:
        bits = 8;
        break;
    case PSMT4:
    case PSMT4HH:
    case PSMT4HL:
        bits = 4;
        break;
    }
    size = texture->width * texture->height;
    size = size * bits / 8;
    data = Circular_MemAllocFunc(size, 1, 16);
    Mem_set(data, 0, size);
    for (i = 0; i < texture->numLevels; i++) {
        mip = &((TX_Mip *)texture)[i];
        sceGsSetDefLoadImage(&image, mip->tbp, mip->tbw, texture->psm, 0, 0, texture->width >> i, mip->height);
        FlushCache(0);
        sceGsSyncPath(0, 0);
        sceGsExecLoadImage(&image, data);
    }
    sceGsSyncPath(0, 0);
    Circular_MemFreeFunc(data);
}

GLOBAL(u8 TX_uiCLUTImageSizeLookup[257][2]);
GLOBAL(u8 TX_sboPatch_Texture_Discarding);
