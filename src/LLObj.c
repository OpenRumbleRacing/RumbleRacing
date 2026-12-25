/*
 * This file reads the 3D objects from the resource data and makes a tree of elements for each
 * object. It puts the correct texture registers into the draw data of each element. A callback
 * function can replace a texture, for example with the name of a player. The module also
 * compares a bounding sphere with the view frustum of a camera. It calculates the matrices for
 * environment maps and changes the flags of the elements.
 */

#include "llobj.h"
#include "ucirc.h"
#include "vu0extra.h"

typedef struct {
    s32 a[4];
} OL_CLUTCacheEntry;

typedef struct {
    u8  used[0x40];
    OL_CLUTCacheEntry entries[0x40];
    s32 count;
    s32 unk_444[3];
} OL_CLUTCache;

OL_ObjMgr *OL_gspCurrentObjMgr;

#ifdef __MWERKS__
extern s32 gPrimitiveCounters[8];
extern s32 gSequenceCounters[8];
extern Mat44 gmat44fltIdentity;
f32 floorf(f32 x);

typedef struct {
    u8   unk_00[0xC];
    f32  depthOffset;
    s32  color[4];
    Vec4 offset;
    Vec4 eye;
} OL_EnvParams;
#endif

STATIC void OL_vInitCLUTCache(OL_CLUTCache *cache)
{
    s32 i;

    cache->count = 0;
    for (i = 0; i < 0x40; i++) {
        cache->used[i] = 0;
    }
    for (i = 0; i < 0x40; i++) {
        cache->entries[i].a[0] = -1;
    }
}

STATIC void OL_vCloseCLUTCache(OL_CLUTCache *cache)
{
}

OL_Object *OL_spDownloadData(Resource *res)
{
    TG_TextureGroupManager *mgr = TG_spGetCurrentTextureGroupManager();

    return OL_spParseObjectFromStream(res->data, mgr);
}

OL_Object *OL_spParseObjectFromStream(u8 *stream, TG_TextureGroupManager *mgr)
{
    OL_Object *object;
    u8 *base = stream;
    u8 *mem;
    OL_FileHeader *header = (OL_FileHeader *)(base + 0x10);

    stream = base + 0x18;
    object = (OL_Object *)(mem = (u8 *)Circular_MemAllocFunc(header->numElements * sizeof(OL_Element) + sizeof(OL_Object)
                                      + (header->numElements - 1) * sizeof(OL_Element *), 2, 0x10));
    object->extra = NULL;
    object->stream = base;
    object->header = header;
    mem += sizeof(OL_Object);
    object->elements = (OL_Element *)mem;
    mem += object->header->numElements * sizeof(OL_Element);

    if (!mgr) {
        mgr = TG_spGetCurrentTextureGroupManager();
    }
    OL_iReadElementsAndSonAndBuildTree(object->elements, mgr, &stream, &mem);
    return object;
}

void OL_vFreeObject(OL_Object *object)
{
    if (object->extra) {
        Circular_MemFreeFunc(object->extra);
    }
    Circular_MemFreeFunc(object);
}

s32 OL_iReadElementsAndSonAndBuildTree(OL_Element *element, TG_TextureGroupManager *mgr,
                                       u8 **stream, u8 **mem)
{
    OL_CLUTCache cache;
    u64 tex0;
    u64 miptbp1;
    u64 clamp;
    s32 context;
    s32 i;
    OL_TexPacket *packet;
    TX_TextureGroup *group;
    TG_TextureGroupManager *prev;
    TX_Texture *texture;
    s32 *offset;
    s32 groupID;
    s32 textureID;
    s32 count = 1;
    u8 *chunk;

    *stream += 8;
    chunk = *stream;
    *stream = chunk + sizeof(OL_ElementHeader);
    element->header = (OL_ElementHeader *)chunk;
    element->sphere[0] = element->header->sphere[0];
    element->sphere[1] = element->header->sphere[1];
    element->sphere[2] = element->header->sphere[2];
    element->sphere[3] = element->header->sphere[3];

    chunk = *stream;
    *stream = chunk + 8;
    offset = (s32 *)*stream;
    element->texOffsets = offset;
    *stream += ((u32 *)chunk)[1];

    *stream += 8;
    element->data = (u32 *)*stream;
    *stream += element->header->dataWords * 4;

    if (element->header->numTextures) {
        OL_vInitCLUTCache(&cache);
        for (i = 0; i < element->header->numTextures; i++) {
            u8 found;
            u32 prmode;
            u64 reg;

            packet = (OL_TexPacket *)&element->data[*offset];
            if (packet->miptbp1[0] != OL_NO_TEXTURE) {
                prev = TG_spGetCurrentTextureGroupManager();
                TG_vSetCurrentTextureGroupManager(mgr);
                groupID = packet->miptbp1[0] + TG_iGetTextureGroupIDOffset(packet->miptbp1[0]);
                textureID = packet->tex0[0];
                group = TG_spGetTextureGroup(groupID);
                TG_vSetCurrentTextureGroupManager(prev);
                texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];

                found = 0;
                if (OL_gspCurrentObjMgr->lookup) {
                    found = OL_gspCurrentObjMgr->lookup(element, groupID, textureID, &context,
                                                        &tex0, &miptbp1, &clamp);
                }
                if (!found) {
                    tex0 = TX_TEX0(texture, &group->spCluts[texture->clut]);
                    miptbp1 = TX_MIPTBP1(texture);
                    clamp = TX_CLAMP(texture);
                    context = texture->numLevels;
                }

                packet->tex0[0] = (s32)(tex0 & 0xFFFFFFFF);
                packet->tex0[1] = (s32)(tex0 >> 32 & 0xFFFFFFFF);
                reg = context - 1 ? (s64)GS_TEX0_1 : (s64)(GS_TEX0_1 + 1);
                packet->tex0[2] = (s32)(reg & 0xFFFFFFFF);
                packet->tex0[3] = (s32)(reg >> 32 & 0xFFFFFFFF);
                packet->miptbp1[0] = (s32)(miptbp1 & 0xFFFFFFFF);
                packet->miptbp1[1] = (s32)(miptbp1 >> 32 & 0xFFFFFFFF);
                prmode = packet->prmode[0];
                if (context - 1) {
                    prmode &= ~PRMODE_CTXT;
                } else {
                    prmode |= PRMODE_CTXT;
                }
                packet->prmode[0] = prmode;
                packet->clamp[0] = (s32)(clamp & 0xFFFFFFFF);
                packet->clamp[1] = (s32)(clamp >> 32 & 0xFFFFFFFF);
                if (context - 1) {
                    reg = (s64)GS_CLAMP_1;
                } else {
                    reg = (s64)(GS_CLAMP_1 + 1);
                }
                packet->clamp[2] = (s32)(reg & 0xFFFFFFFF);
                packet->clamp[3] = (s32)(reg >> 32 & 0xFFFFFFFF);
            }
            offset++;
        }
        OL_vCloseCLUTCache(&cache);
    }

    element->sons = NULL;
    if (element->header->numSons) {
        OL_Element *son = element + 1;

        element->sons = (OL_Element **)*mem;
        *mem += element->header->numSons * sizeof(OL_Element *);
        for (i = 0; i < element->header->numSons; i++) {
            s32 read;

            element->sons[element->header->numSons - i - 1] = son;
            if (i) {
                son->next = element->lastSon;
            } else {
                son->next = NULL;
            }
            element->lastSon = son;
            son->parent = element;
            read = OL_iReadElementsAndSonAndBuildTree(son, mgr, stream, mem);
            son += read;
            count += read;
        }
    }
    return count;
}

void OL_vForceElementAndSonsTexturing(OL_Element *element, s32 on)
{
    s32 i;
    s32 *offset = element->texOffsets;

    if (element->header->numTextures) {
        for (i = 0; i < element->header->numTextures; i++) {
            OL_TexPacket *packet = (OL_TexPacket *)&element->data[*offset];

            if (packet->miptbp1[0] != OL_NO_TEXTURE) {
                u32 prmode = packet->prmode[0];

                if (on) {
                    prmode |= PRMODE_TME;
                } else {
                    prmode &= ~PRMODE_TME;
                }
                packet->prmode[0] = prmode;
            }
            offset++;
        }
    }
    for (i = 0; i < element->header->numSons; i++) {
        OL_vForceElementAndSonsTexturing(element->sons[i], on);
    }
}

void OL_vSetElementAndSonsFlags(OL_Element *element, u32 flags, s32 set)
{
    s32 i;
    OL_Element *son;

    if (set) {
        element->header->flags |= flags;
    } else {
        element->header->flags &= ~flags;
    }
    son = element->lastSon;
    for (i = 0; i < element->header->numSons; i++) {
        OL_vSetElementAndSonsFlags(son, flags, set);
        son = son->next;
    }
}

s32 OL_eTestElementBoundingSphereWithViewingFrustumRatio(OL_Element *element, OL_View *view, f32 *depth, u8 frustum,
                                                         f32 ratio)
{
    Vec4 centre;

    Mat_Load(&view->toView);
    Vec_TransformLoaded(&centre, element->sphere);
    if (depth) {
        *depth = centre.z;
    }
    return OL_eTestBoundingSphere(&centre.x, element->header->radius * ratio, view, frustum);
}

s32 OL_eTestBoundingSphere(f32 *centre, f32 radius, OL_View *view, u8 frustum)
{
    f32 xz, x, yz, y;
    f32 side, side2, plane, plane2;
    s32 result;

    if (!(centre[2] + radius <= 2048.0f)) {
        return OL_SPHERE_OUTSIDE;
    }
    if (centre[2] + radius < view->nearZ) {
        return OL_SPHERE_OUTSIDE;
    }

    result = OL_SPHERE_INSIDE;
    switch (frustum) {
    case 0:
        xz = view->frustums[0].xz;
        x = view->frustums[0].x;
        yz = view->frustums[0].yz;
        y = view->frustums[0].y;
        break;
    case 1:
        xz = view->frustums[1].xz;
        x = view->frustums[1].x;
        yz = view->frustums[1].yz;
        y = view->frustums[1].y;
        break;
    case 2:
        xz = view->frustums[2].xz;
        x = view->frustums[2].x;
        yz = view->frustums[2].yz;
        y = view->frustums[2].y;
        break;
    }

    plane = centre[2] * -xz;
    side = centre[0] * x;
    if (!(side + plane < radius)) {
        result = OL_SPHERE_OUTSIDE;
    } else {
        if (-(side + plane) <= radius) {
            result = OL_SPHERE_CLIPPED;
        }
        if (!(-side + plane < radius)) {
            result = OL_SPHERE_OUTSIDE;
        } else {
            if (-(-side + plane) <= radius) {
                result = OL_SPHERE_CLIPPED;
            }
            side2 = centre[1];
            plane2 = centre[2] * -yz;
            side2 *= y;
            if (!(side2 + plane2 < radius)) {
                result = OL_SPHERE_OUTSIDE;
            } else {
                if (-(side2 + plane2) <= radius) {
                    result = OL_SPHERE_CLIPPED;
                }
                if (!(-side2 + plane2 < radius)) {
                    result = OL_SPHERE_OUTSIDE;
                } else if (-(-side2 + plane2) <= radius) {
                    result = OL_SPHERE_CLIPPED;
                }
            }
        }
    }

    if ((u8)result != OL_SPHERE_OUTSIDE && centre[2] - radius <= view->nearZ) {
        result = OL_SPHERE_NEAR;
    }
    return result;
}

void OL_vBuildElementEnvironmentMappingMatrices(OL_Element *element, OL_View *view, Mat44 *matrix, u32 flags,
                                                Mat44 *axes, OL_EnvParams *params)
{
    Mat44 inverse;
    f32 u;
    f32 v;

    if (matrix) {
        CopyQuad(&axes->row[0], &matrix->row[0]);
        CopyQuad(&axes->row[1], &matrix->row[1]);
        CopyQuad(&axes->row[2], &matrix->row[2]);
        axes->row[0].y = matrix->row[0].z;
        axes->row[1].y = matrix->row[1].z;
        axes->row[2].y = matrix->row[2].z;
        axes->row[0].z = matrix->row[0].y;
        axes->row[1].z = matrix->row[1].y;
        axes->row[2].z = matrix->row[2].y;
        Mat_InvertAndLoad(&inverse, matrix);
        Mat_Load(&inverse);
        Vec_TransformLoaded(&params->eye, &view->position);
        if (flags & 0x40) {
            u = 0.5f + 0.08f * matrix->row[3].x;
            if (flags & 4) {
                u += 0.5f;
            }
            u -= floorf(u);
            v = 0.5f + 0.08f * matrix->row[3].z;
            if (flags & 8) {
                v += 0.5f;
            }
            v -= floorf(v);
            params->offset.x = u;
            params->offset.y = v;
            params->offset.z = 0.0f;
            params->offset.w = 1.0f;
        } else {
            params->offset.x = 0.5f;
            params->offset.y = 0.5f;
            params->offset.z = 0.0f;
            params->offset.w = 1.0f;
        }
    } else {
        CopyQuad(&axes->row[0], &gmat44fltIdentity.row[0]);
        CopyQuad(&axes->row[1], &gmat44fltIdentity.row[1]);
        CopyQuad(&axes->row[2], &gmat44fltIdentity.row[2]);
        axes->row[0].y = gmat44fltIdentity.row[0].z;
        axes->row[1].y = gmat44fltIdentity.row[1].z;
        axes->row[2].y = gmat44fltIdentity.row[2].z;
        axes->row[0].z = gmat44fltIdentity.row[0].y;
        axes->row[1].z = gmat44fltIdentity.row[1].y;
        axes->row[2].z = gmat44fltIdentity.row[2].y;
        CopyQuad(&params->eye, &view->position);
        params->offset.x = 0.5f;
        params->offset.y = 0.5f;
        params->offset.z = 0.0f;
        params->offset.w = 1.0f;
    }
    params->depthOffset = 2.0f;
    if (element) {
        params->color[0] = element->header->color[0];
        params->color[1] = element->header->color[1];
        params->color[2] = element->header->color[2];
        params->color[3] = element->header->color[3];
    }
}

void OL_vUpdateCounters(OL_Element *element)
{
    s32 i;

    for (i = 0; i < 7; i++) {
        gPrimitiveCounters[i] += element->header->primitives[i];
        gSequenceCounters[i] += element->header->sequences[i];
    }
}

void OL_vInitModule(void)
{
    OL_gspCurrentObjMgr->lookup = NULL;
}

void OL_vCloseModule(void)
{
}

GLOBAL(u8 OL_gsObjMgr[0x4]);
