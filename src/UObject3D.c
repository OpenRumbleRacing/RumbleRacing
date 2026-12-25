/*
 * This file loads the 3D models of the game and adds them to the display list. It reads the
 * data chunks of a model file and changes the identifiers and offsets into pointers. For
 * each model, it keeps the levels of detail, the breakable parts and the explosion
 * fragments. When the game draws a model, the file selects the level of detail and sets the
 * lights. The file does not draw a model that is out of the camera view.
 */

#include "uobject3d.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "dsregs.h"
#include "lllist.h"
#include "ucarsetup.h"
#include "ucirc.h"
#include "ucamera.h"
#include "vu0extra.h"
#include "ulightenv.h"

#define CAR_ID_BASE 10000
#define ARROW_ID 6001
#define CAR_TEXTURE_GROUP 2

typedef struct
{
    u8 unk_00[0x20];
    Object3D_Vec4 color;
} PN_Name;
ASSERT_SIZE(PN_Name, 0x30);

typedef struct
{
    PN_Name names[2];
    s32 current;
    u8 unk_64[0xC];
} PN_PlayerNameTextureMgr;
ASSERT_SIZE(PN_PlayerNameTextureMgr, 0x70);

typedef struct
{
    u8 unk_00[9];
    u8 nameColor;
    u8 unk_0A[0x12];
} CarInfo;
ASSERT_SIZE(CarInfo, 0x1C);

typedef union
{
    u128 quad;
    u32 words[4];
} VIFTag;

#define O3D_SCRATCH_BATCH ((DS_Batch *)0x70000000)

DS_Batch *spO3D_RestoreEnvironmentStatesBatch_s;
static VIFTag xRunFragmentVIFTag_s;
static VIFTag xUploadFragmentVIFTag_s;
f32 fUserDefinedProgressiveTranslucency_g;
u8 boUseUserDefinedProgressiveTranslucency_g;

extern u8 gInFrontEnd;
extern u8 gOrderedCarResourcesToLoad[16];
extern u8 gFEndVRAMLoc;
void TG_vFreeTextureGroupID(s32 id);
extern u8 gDiscardComingCarData;
extern Object3D_Vec4 gNameplateColor[7];
extern CarInfo pDriverID[20];
extern PN_PlayerNameTextureMgr *PN_gspCurrentPlayerNameTextureMgr;
extern Mat44 gmat44fltIdentity;

void CO_vIncrementCommandDataOBJCNT(u8 row, u8 column);
void OL_vUpdateCounters(OL_Element *element);

STATIC void Object3D_BuildFragmentsStaticData(void);
void Object3D_vSetLightingEnvironmentDisplayStates(Camera *camera, Mat44 *matrix, LightingEnv *env, s32 useEye,
                                                   f32 w);

#ifdef __MWERKS__
static inline void Vec_SetZero(void *d)
{
    asm {
        .set noreorder
        sq $0, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_SetZero(void *d)
{
    f32 *o = d;

    o[0] = o[1] = o[2] = o[3] = 0.0f;
}
#endif

void Object3D_InitModule(void)
{
    spO3D_RestoreEnvironmentStatesBatch_s = DS_spGetUnusedBatchFromPool();
    DS_ClearChanges();
    DS_SetZMask(0);
    spO3D_RestoreEnvironmentStatesBatch_s->poolMark = 0;
    DS_RecordBatch(spO3D_RestoreEnvironmentStatesBatch_s);
    Object3D_BuildFragmentsStaticData();
    boUseUserDefinedProgressiveTranslucency_g = 0;
}

void Object3D_CloseModule(void)
{
    spO3D_RestoreEnvironmentStatesBatch_s->poolMark = -1;
    DS_gspCurrentDisplayState->numUsedBatches--;
}

STATIC void Object3D_ParseO3D(Object3D *object, s32 resourceID, OL_Object **models)
{
    OL_Object *model;
    s32 i;

    for (i = 0; i < OBJECT3D_LODS; i++)
    {
        model = models[(s32)object->lods[i]];
        if (model)
        {
            object->lods[i] = model->elements;
        }
        else
        {
            object->lods[i] = NULL;
        }

        if ((s32)object->altLods[i] >= 0)
        {
            model = models[(s32)object->altLods[i]];
        }
        else
        {
            model = NULL;
        }
        if (model)
        {
            object->altLods[i] = model->elements;
        }
        else
        {
            object->altLods[i] = NULL;
        }
    }
    if (object->parts)
    {
        object->parts = (Object3D_Parts *)((u8 *)object + (0x10 + (s32)object->parts));
    }
}

STATIC void Object3D_BuildFragmentsStaticData(void)
{
    xUploadFragmentVIFTag_s.quad = QUAD_ZERO;
    xUploadFragmentVIFTag_s.words[3] = VIF_UNPACK_V4_32 | 0x91 << 16 | 0x8000;
    xRunFragmentVIFTag_s.quad = QUAD_ZERO;
    xRunFragmentVIFTag_s.words[3] = VIF_MSCNT;
}

void Object3D_vSetFragmentsDisplayStatesAndDisplayListPosition(Camera *camera, Vec4 *position, LightingEnv *env)
{
    Vec4 view;

    if (!env)
    {
        env = &gDefaultLightEnv;
    }
    Camera_SetupTransformation(camera, NULL);
    Mat_Load(&camera->toView);
    Vec_TransformLoaded(&view, position);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_SORTED, view.z);
    Object3D_vSetLightingEnvironmentDisplayStates(camera, &gmat44fltIdentity, env, 0, 0.0f);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_GS_CLIP, &camera->toGSClip);
    DS_EnableTransform(DS_TO_GS_CLIP, 1);
    DS_gspCurrentDisplayState->prmodecont.ac = 0;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_PRMODECONT;
    DS_SetVuProgram(VU_EXPLOSION_FACES);
    DS_SetNoClip(0);
#ifdef VERSION_RELEASE
    DS_SetAlpha(ALPHA_BLEND);
#endif
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();
}

void Object3D_AddFragmentsToDisplayList(Camera *camera, Vec4 *position, LightingEnv *env,
                                        Object3D_Fragments *fragments, u8 *matrices, void *shared)
{
    Object3D_Fragment *fragment;
    s32 i;

    Object3D_vSetFragmentsDisplayStatesAndDisplayListPosition(camera, position, env);
    fragment = fragments->fragments;
    for (i = fragments->count; i != 0; i--)
    {
        DL_vAddDataToDisplayList(&xUploadFragmentVIFTag_s, 1);
        DL_vAddDataToDisplayList(fragment, 0x67);
        DL_vAddDataToDisplayList(matrices, 0x18);
        DL_vAddDataToDisplayList(shared, 0x12);
        DL_vAddDataToDisplayList(&xRunFragmentVIFTag_s, 1);
        matrices += 0x180;
        fragment++;
    }
}

STATIC void Object3D_InitFragmentVIFHeaders(Object3D_Fragments *fragments)
{
    TX_TextureGroup *group;
    Object3D_Fragment *frag;
    u32 alphaMask;
    s32 remaining;
    TX_Texture *texture;
    s32 textureID;
    u32 alpha;

    if (!fragments)
    {
        return;
    }
    remaining = fragments->count;
    frag = fragments->fragments;
    alphaMask = 0;
    while (remaining)
    {
        group = TG_spGetTextureGroup((s32)frag->miptbp1);
        textureID = (s32)frag->tex0;
        texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
        if (texture->hasAlpha)
        {
            alpha = 1;
        }
        else
        {
            alpha = 0;
        }

        frag->gifTag[0] = (u64)0x10000000 << 32 | 4;
        frag->gifTag[1] = 0xE;
        frag->tex0 = TX_TEX0(texture, &group->spCluts[texture->clut]);
        frag->tex0Reg[0] = texture->numLevels - 1 ? GS_TEX0_1 : GS_TEX0_1 + 1;
        frag->miptbp1 = TX_MIPTBP1(texture);
        frag->miptbp1Reg[0] = GS_MIPTBP1_1;
#ifdef VERSION_RELEASE
        frag->prmode = (u64)alpha << 6 | PRMODE_TME | (s64)(texture->numLevels - 1 ? 0 : 1) << 9;
#else
        frag->prmode = PRMODE_ABE | PRMODE_TME | (s64)(texture->numLevels - 1 ? 0 : 1) << 9;
#endif
        frag->prmodeReg[0] = GS_PRMODE;
        frag->clamp = TX_CLAMP(texture);
        frag->clampReg[0] = texture->numLevels - 1 ? GS_CLAMP_1 : GS_CLAMP_1 + 1;
        frag->vertexTag[0] = (u64)0x3001C000 << 32 | 0x8048;
        frag->vertexTag[1] = 0x412;

        alphaMask <<= 1;
        alphaMask |= alpha;
        frag++;
        remaining--;
    }
    fragments->alphaMask = alphaMask;
}

STATIC Object3D *Object3D_ParseData(void *data, u32 size, s32 resourceID)
{
    OL_Object *models[OBJECT3D_MAX_OBF];
    u32 chunkSize;
    Object3D *object;
    s32 id;
    Object3D_Chunk *chunk;
    Object3D *last;
    s32 partID;
    Object3D_Fragments *fragments;
    s32 i;

    chunk = (Object3D_Chunk *)data;
    last = NULL;
    fragments = NULL;
    object = NULL;
    partID = -2;

    for (i = 0; i < OBJECT3D_MAX_OBF; i++)
    {
        models[i] = NULL;
    }

    do
    {
        chunkSize = chunk->size;
        switch (chunk->tag)
        {
        case TAG_PART:
            if (partID != -2 && object)
            {
                Object3D_ParseO3D(object, resourceID, models);
                object->next = last;
                object->partID = partID;
                object->fragments = fragments;
                Object3D_InitFragmentVIFHeaders(fragments);
                last = object;
                fragments = NULL;
                object = NULL;
            }
            partID = chunk->id;
            break;
        case TAG_GMD:
            object = (Object3D *)chunk;
            break;
        case TAG_EXPF:
            fragments = (Object3D_Fragments *)chunk;
            break;
        case TAG_OBF:
        {
            OL_Object *model;

            id = chunk->id;
            model = OL_spParseObjectFromStream((u8 *)(chunk + 1), NULL);

            chunk->object = model;
            models[id] = model;
            break;
        }
        }
        chunk = (Object3D_Chunk *)((u8 *)chunk + chunkSize);
    } while ((u32)chunk - (u32)data < size);

    if (object)
    {
        Object3D_ParseO3D(object, resourceID, models);
        object->next = last;
        object->partID = partID;
        object->fragments = fragments;
        Object3D_InitFragmentVIFHeaders(fragments);
        last = object;
    }
    return last;
}

STATIC void Object3D_DisposeMemUsedByObject3D(void *data, u32 size)
{
    Object3D_Chunk *chunk = (Object3D_Chunk *)data;
    u32 chunkSize;

    do
    {
        chunkSize = chunk->size;
        if (chunk->tag == TAG_OBF)
        {
            OL_vFreeObject((OL_Object *)chunk->object);
        }
        chunk = (Object3D_Chunk *)((u8 *)chunk + chunkSize);
    } while ((u32)chunk - (u32)data < size);
}

STATIC void Object3D_DisposeStreamedData(Resource *res)
{
    if (res->key1 == TAG_O3DA)
    {
        Object3D_Array *array = (Object3D_Array *)res->data;
        u32 i;
        u8 *cur = (u8 *)array + array->dataOffset;

        for (i = 0; i < array->count; i++)
        {
            u32 size = array->entries[i].size;

            Object3D_DisposeMemUsedByObject3D(cur, size);
            cur += size;
        }
    }
    else
    {
        Object3D_DisposeMemUsedByObject3D((void *)res->actorID, res->size);
    }
}

void Object3D_DownloadData(Resource *res)
{
    Object3D *object;
    void *data;
    s32 id;
    u32 size;

    if ((u32)res->key2 >= CAR_ID_BASE)
    {
        CarSelection *car;
        s32 slot;

        if (gInFrontEnd)
        {
            if (gDiscardComingCarData)
            {
            refuse:
#ifndef VERSION_RELEASE
                if (TG_spGetTextureGroup(gFEndVRAMLoc + 2))
                {
                    TG_vFreeTextureGroupID(gFEndVRAMLoc + 2);
                }
#endif
                Circular_MemFreeFunc(res);
                return;
            }
#ifdef VERSION_RELEASE
            if (FE_AcceptCarObject() < 0)
#else
            if (!FE_AcceptCarObject())
#endif
            {
                goto refuse;
            }
#ifndef VERSION_RELEASE
            TG_vSetTextureGroupIDOffset(CAR_TEXTURE_GROUP, gFEndVRAMLoc);
#endif
            data = res->data;
            id = res->key2;
            size = res->size;
            object = Object3D_ParseData(data, size, id);
            res->actorID = (s32)res->data;
            res->data = object;
            res->destroy = Object3D_DisposeStreamedData;
            FE_DownloadCarObject(res, res->key2);
            return;
        }

        res->key2 = gOrderedCarResourcesToLoad[gResourceContext.car] + CAR_ID_BASE;
        TG_vSetTextureGroupIDOffset(CAR_TEXTURE_GROUP, gOrderedCarResourcesToLoad[gResourceContext.car]);
        car = &gCarSetup.cars[gOrderedCarResourcesToLoad[gResourceContext.car]];
        slot = car->player;
        if (slot != -1)
        {
            PN_vEnableTextureLookupCallback(1);
            PN_gspCurrentPlayerNameTextureMgr->current = slot;
            {
                u8 color = pDriverID[car->carType].nameColor;
                Object3D_Vec4 *dst = &PN_gspCurrentPlayerNameTextureMgr
                                          ->names[PN_gspCurrentPlayerNameTextureMgr->current]
                                          .color;

                CopyQuad(dst, &gNameplateColor[color]);
            }
        }
    }

    data = res->data;
    id = res->key2;
    size = res->size;
    object = Object3D_ParseData(data, size, id);
    res->actorID = (s32)res->data;
    res->data = object;
    res->destroy = Object3D_DisposeStreamedData;
    Resources_Add(res);
    if (res->key2 == ARROW_ID)
    {
        AR_vSetArrowObject3D(object);
    }
    PN_vEnableTextureLookupCallback(0);
}

void Object3D_DownloadDataArray(Resource *res)
{
    Object3D_Array *array = (Object3D_Array *)res->data;
    u32 i;
    u8 *cur = (u8 *)array + array->dataOffset;

    for (i = 0; i < array->count; i++)
    {
        u32 size = array->entries[i].size;

        array->entries[i].object = Object3D_ParseData(cur, size, i + res->key2 * 100000);
        cur += size;
    }
    res->actorID = 0;
    res->destroy = Object3D_DisposeStreamedData;
    Resources_Add(res);
}

void Object3D_GetBreakableParts(Object3D *object, s32 part, Object3D_Slot *out)
{
    s32 first;
    s32 n;
    s32 i;

    if (part == -1)
    {
        first = 0;
        part = object->parts->count - 1;
    }
    else
    {
        first = part;
    }
    for (n = first; n <= part; n++)
    {
        CopyQuad(&out->object.boxMin, &object->parts->boxes[n].boxMin);
        CopyQuad(&out->object.boxMax, &object->parts->boxes[n].boxMax);
        for (i = 0; i < OBJECT3D_LODS; i++)
        {
            out->object.lods[i] = object->lods[i]->sons[n];
            out->object.altLods[i] = object->altLods[i] ? object->altLods[i]->sons[n] : NULL;
        }
        out->object.flags = object->flags;
        CopyQuad(&out->object.sphere, out->object.lods[0]->header->sphere);
        out->object.radius = out->object.lods[0]->header->radius;
        out->object.fragments = NULL;
        out->object.parts = NULL;
        out++;
    }
}

void Object3D_vSetLightingEnvironmentDisplayStates(Camera *camera, Mat44 *matrix, LightingEnv *env, s32 useEye,
                                                   f32 w)
{
    Mat44 inverse;
    Mat44 lights;
    Mat44 scaled;
    Vec4 v;
    Mat44 *m;

    if (env->inWorldSpace == 1)
    {
        if (env->scaled)
        {
            Mat_ScaleRows(&scaled, matrix, &env->invScale);
            m = &scaled;
        }
        else
        {
            m = matrix;
        }
        inverse.row[0].x = m->row[0].x;
        inverse.row[0].y = m->row[1].x;
        inverse.row[0].z = m->row[2].x;
        inverse.row[1].x = m->row[0].y;
        inverse.row[1].y = m->row[1].y;
        inverse.row[1].z = m->row[2].y;
        inverse.row[2].x = m->row[0].z;
        inverse.row[2].y = m->row[1].z;
        inverse.row[2].z = m->row[2].z;
        if (env->scaled)
        {
            Mat_ScaleRows(&inverse, &inverse, &env->invScale);
        }
        Vec_SetZero(&lights.row[0]);
        Vec_SetZero(&lights.row[1]);
        Vec_SetZero(&lights.row[2]);
        Vec_SetZero(&lights.row[3]);
        lights.row[3].w = 1.0f;
        Mat_Load(&inverse);
        Vec_RotateLoaded(&v, &env->directions[0]);
        lights.row[0].x = v.x;
        lights.row[1].x = v.y;
        lights.row[2].x = v.z;
        if (env->numLights > 1)
        {
            Vec_RotateLoaded(&v, &env->directions[1]);
            lights.row[0].y = v.x;
            lights.row[1].y = v.y;
            lights.row[2].y = v.z;
            if (env->numLights > 2)
            {
                Vec_RotateLoaded(&v, &env->directions[2]);
                lights.row[0].z = v.x;
                lights.row[1].z = v.y;
                lights.row[2].z = v.z;
            }
        }
        if (useEye)
        {
            inverse.row[0].w = 0.0f;
            inverse.row[1].w = 0.0f;
            inverse.row[2].w = 0.0f;
            inverse.row[3].w = 1.0f;
            Vec_RotateLoaded(&inverse.row[3], &matrix->row[3]);
            inverse.row[3].x = -inverse.row[3].x;
            inverse.row[3].y = -inverse.row[3].y;
            inverse.row[3].z = -inverse.row[3].z;
            inverse.row[3].w = inverse.row[3].w;
            Mat_Load(&inverse);
            Vec_TransformLoaded(&lights.row[3], &camera->world.row[3]);
            lights.row[3].w = w;
        }
        DS_SetTransform(DS_LIGHT_DIRECTIONS, &lights);
        DS_EnableTransform(DS_LIGHT_DIRECTIONS, 1);
    }
    else
    {
        DS_SetTransform(DS_LIGHT_DIRECTIONS, (Mat44 *)env->directions);
        DS_EnableTransform(DS_LIGHT_DIRECTIONS, 1);
    }
    DS_SetTransform(DS_LIGHT_COLORS, &env->colors);
    DS_EnableTransform(DS_LIGHT_COLORS, 1);
}

static inline OL_Element *Object3D_FirstSon(OL_Element *element)
{
    return element->sons[0];
}

s32 Object3D_boAddObjectToDisplayList(Object3D *object, Camera *camera, Mat44 *matrix)
{
    Vec4 center;
    DS_Batch *batch;
    LightingEnv *env;
    OL_Element *element;
    s32 j;
    s32 i;
    s32 numSons;
    OL_Element *son;
    OL_Element *group;
    u8 clip;
    s32 numGroups;
    s32 noClip;
    f32 radius;

#ifndef VERSION_RELEASE
    CO_vIncrementCommandDataOBJCNT(2, 2);
#endif
    element = object->lods[0];
    env = &gDefaultLightEnv;
    DS_ClearChanges();
    Camera_SetTransformationMatrix(camera, matrix);
    Camera_SetupTransformation_ToView(camera);
    radius = object->radius;
    Mat_Load(&camera->toView);
    Vec_TransformLoaded(&center, &object->sphere);
    switch ((u8)OL_eTestBoundingSphere(&center.x, radius, (OL_View *)camera, 0))
    {
    case OL_SPHERE_INSIDE:
        clip = 0;
        break;
    case OL_SPHERE_NEAR:
        clip = 1;
        break;
    case OL_SPHERE_CLIPPED:
        if ((u8)OL_eTestBoundingSphere(&center.x, radius, (OL_View *)camera, 2) == OL_SPHERE_CLIPPED)
        {
            clip = 1;
        }
        else
        {
            clip = 0;
        }
        break;
    case OL_SPHERE_OUTSIDE:
        return 0;
    }
    if (clip)
    {
        Camera_SetupTransformation_ToScreenToClip(camera);
        noClip = 0;
        DS_SetTransform(DS_TO_GS_CLIP, &camera->toGSClip);
        DS_EnableTransform(DS_TO_GS_CLIP, 1);
    }
    else
    {
        Camera_SetupTransformation_ToScreen(camera);
        noClip = 1;
    }
    batch = O3D_SCRATCH_BATCH;
    Object3D_vSetLightingEnvironmentDisplayStates(camera, matrix, env, 0, 0.0f);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetAlpha((s64)0x50 << 32 | ALPHA_BLEND_FIX);
    DS_SetTex1First(3, camera->mipL, camera->mipK);
    DS_SetTex1(camera->mipL, camera->mipK);
    batch->poolMark = 0;
    DS_RecordBatch(batch);
    DS_gspCurrentDisplayState->noClip = noClip;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_NO_CLIP;
    Mat_Load2(&camera->toView);
    numGroups = element->header->numSons;
    group = Object3D_FirstSon(element);
    if (!group->header->numSons)
    {
        numGroups = 1;
        group = element;
    }
    for (i = 0; i < numGroups; i++)
    {
#ifndef VERSION_RELEASE
        if (clip)
        {
            CO_vIncrementCommandDataOBJCNT(2, 1);
        }
        else
        {
            CO_vIncrementCommandDataOBJCNT(2, 0);
        }
#endif
        numSons = group->header->numSons;
        son = group->sons[0];
        for (j = 0; j < numSons; j++)
        {
            if (!(son->header->flags & OL_USE_CURRENT_LIST))
            {
                Vec_TransformLoaded2(&center, son->sphere);
                DL_vSetCurrentDisplayList(son->header->displayList);
                DL_vSetDisplayListPosition(DL_SORTED, center.z + son->header->radius);
            }
            if (batch->poolMark)
            {
                DL_vCopyAndAddDataToDisplayList(batch, batch->poolMark);
            }
            DS_SetVuProgram(son->header->vuProgram);
            DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
            DS_vAddChangingStates();
            DS_FlushStates();
            if (son->header->dataWords)
            {
                DL_vAddDataToDisplayList(son->data, son->header->dataWords >> 2);
            }
#ifndef VERSION_RELEASE
            OL_vUpdateCounters(son);
#endif
            son = son->next;
        }
        group = group->next;
    }
    return 1;
}
