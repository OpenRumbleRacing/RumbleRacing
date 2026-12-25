/*
 * This file prepares and draws the 3D objects that the game puts in the world. It finds if an
 * object is in view and sends its model to the display list. It selects the light, the
 * transparency and the reflection layers from the distance of the object. It also adds the
 * shadow of the object.
 */

#include "uobject.h"
#include "lldisst.h"
#include "dsregs.h"
#include "ps2hw.h"
#include "lllist.h"
#include "llobj.h"
#include "uobject3d.h"
#include "uviewprt.h"
#include "ucamera.h"
#include "vu0extra.h"
#include "ulightenv.h"
#include "usimpleshad.h"

#define OBJECT_SCRATCH_BATCH     ((DS_Batch *)0x70000000)
#define OBJECT_SCRATCH_ENV_BATCH ((DS_Batch *)0x70000800)

extern u8          gDrawingMirror[2];
extern f32         fUserDefinedProgressiveTranslucency_g;
extern u8          boUseUserDefinedProgressiveTranslucency_g;
extern u8          gInFrontEnd;
extern TX_Texture *sppEnvironmentTextures_g[4];
extern DS_Batch   *spO3D_RestoreEnvironmentStatesBatch_s;

void CO_vIncrementCommandDataOBJCNT(u8 row, u8 column);
void OL_vUpdateCounters(OL_Element *element);
void OL_vBuildElementEnvironmentMappingMatrices(OL_Element *element, Camera *camera, Mat44 *object, u16 reflection,
                                                Mat44 *first, Mat44 *second);
void Object3D_vSetLightingEnvironmentDisplayStates(Camera *camera, Mat44 *matrix, LightingEnv *env, u8 useEye,
                                                   f32 w);
void Object_vAddObjectAloneToDisplayList(Object *self, Camera *camera);

#ifdef VERSION_RELEASE
extern s32 gNumPlayers;

#ifdef __MWERKS__
static inline void Object_Prefetch(Object *self)
{
    asm {
        pref 0, 0(self)
    }
}
#else
#define Object_Prefetch(self)
#endif
#endif

static inline void Object_SetTex1First(s32 mxl, s32 l, f32 k, s32 filter)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[0].tex1 = (s64)i << 32 | ((s64)l << 19 | (s64)mxl << 2) | filter;
    ds->contexts[0].changed |= DS_CTX_TEX1;
}

static inline void Object_SetTex1Second(s32 l, f32 k, s32 filter)
{
    s32 i = FloatToInt(16.0f * k);
    DS_DisplayState *ds = DS_gspCurrentDisplayState;

    ds->contexts[1].tex1 = (s64)i << 32 | (s64)l << 19 | filter;
    ds->contexts[1].changed |= DS_CTX_TEX1;
}

static inline OL_Element *OL_GetNext(OL_Element *element)
{
    return element->next;
}

static inline void OL_GetColor(OL_Element *element, f32 scale, s32 *r, s32 *g, s32 *b, s32 *a)
{
    *r = element->header->color[0];
    *g = element->header->color[1];
    *b = element->header->color[2];
    *a = FloatToInt((f32)(u32)element->header->color[3] * scale);
}

static inline void SS_SetSize(SS_ShadowBuffer *buffer, Vec4 *halfSize, f32 radius)
{
    if (buffer) {
        CopyQuad(&buffer->halfSize, halfSize);
        buffer->objectRadius = radius;
        buffer->texture = 0;
        buffer->scaledRadius = 1.3f * buffer->objectRadius;
        Vec_Scale(&buffer->scaledHalfSize, &buffer->halfSize, 1.3f);
    }
}

STATIC void Object_InitShadows(Object *self)
{
    if (self->model && (self->flags & (OBJECT_SHADOW | OBJECT_SIMPLE_SHADOW)) == (OBJECT_SHADOW | OBJECT_SIMPLE_SHADOW)) {
        self->shadowBuffer = SS_spCreateSimpleShadowBuffer();
        SS_SetSize(self->shadowBuffer, (Vec4 *)&self->model->boxMax, self->model->radius);
    }
}

void Object_InitModule(void)
{
}

void Object_CloseModule(void)
{
}

void Object_Init(Object *self, Object3D *model, s32 flags)
{
    f32 scale;

    Mat_SetIdentity(&self->matrix);
    self->model = model;
    self->flags = flags;
    self->lod = 0;
    self->lightEnv = NULL;
    self->shadowBuffer = NULL;
    if (model) {
        self->radius = model->radius;
        self->lodRatio = 0.0f;
        if (model->lods[0] != model->lods[1] || model->lods[0] != model->lods[2] || model->lods[0] != model->lods[3]) {
            self->flags |= OBJECT_HAS_LODS;
            scale = 0.5f / model->radius;
            if (scale < 0.1f) {
                scale = 0.1f;
            } else if (scale > 2.5f) {
                scale = 2.5f;
            }
            self->lodScale = scale;
        }
    }
    self->groundFlags = 0;
    Object_InitShadows(self);
}

void Object_Close(Object *object)
{
    if (object->shadowBuffer) {
        SS_vReleaseSimpleShadowBuffer(object->shadowBuffer);
    }
}

void Object_vAddObjectToDisplayList(Object *self, Camera *camera)
{
    Vec4 center;
    OL_Element *element;

    Object_vAddObjectAloneToDisplayList(self, camera);
    if (!gDrawingMirror[VM_GetCurrentIndex()] && self->flags & OBJECT_SHADOW) {
        if (self->flags & OBJECT_SIMPLE_SHADOW) {
            Mat_Load(&self->matrix);
            Vec_TransformLoaded(&center, self->model->lods[0]->lastSon->sphere);
            if (self->shadowBuffer) {
                Object_AddSimpleShadow(self, camera, &center,
                                       self->flags & OBJECT_MOVES ? SHADOW_MOVING : SHADOW_STILL);
            }
        } else {
            element = self->model->altLods[self->lod];
            if (element) {
                SH_vBuildAndAddElementShadowToDisplayList(element->sons[0], camera, &self->matrix, self->ground);
            }
        }
    }
}

void Object_vAddObjectAloneToDisplayList(Object *self, Camera *camera)
{
    Vec4 center;
    Mat44 first;
    Mat44 second;
    Vec4 color;
    TextureID id;
    s32 lod;
    s32 j;
    u8 envBuilt;
    u8 useEye;
    s32 i;
    u8 clip;
    s32 numGroups;
    s32 numSons;
    s32 numLayers;
    OL_Element *group;
    OL_Element *son;
    LightingEnv *env;
    DS_Batch *envBatch;
    OL_Element *element;
    s32 k;
    s32 alpha;
    OL_Element *layer;
    s32 noClip;
    DS_Batch *batch;
    f32 radius;
    f32 eye;
    f32 reflect;
    f32 fade;
    f32 distance;

#ifdef VERSION_RELEASE
    Object_Prefetch(self);
#else
    CO_vIncrementCommandDataOBJCNT(2, 2);
#endif
    envBuilt = 0;
    env = self->lightEnv;
    if (!env) {
        env = &gDefaultLightEnv;
    }
    lod = self->lod;
    element = self->model->lods[lod];
    if (lod) {
        alpha = 0x80;
        reflect = 0.0f;
        useEye = 0;
    } else {
        distance = self->lodRatio;
        fade = distance < 0.5f ? 0.0f : 2.0f * (distance - 0.5f);
        alpha = FloatToInt(48.0f * fade) + 0x50;
        if (boUseUserDefinedProgressiveTranslucency_g) {
            alpha = FloatToInt(128.0f * fUserDefinedProgressiveTranslucency_g);
        }
        reflect = 1.0f - distance;
        if (gTimingOfDMAtoVIF1.load > 0.5f) {
            reflect *= gTimingOfDMAtoVIF1.load > 0.75f ? 0.0f : 4.0f * (0.75f - gTimingOfDMAtoVIF1.load);
        }
#ifdef VERSION_RELEASE
        if (gNumPlayers > 1) {
            useEye = 0;
            if (self->flags & OBJECT_NO_REFLECTION) {
                reflect = 0.0f;
            }
            alpha = 0x80;
        } else
#endif
        if ((eye = 0.5f * reflect) > 0.0f) {
            useEye = 1;
        } else {
            useEye = 0;
        }
    }
    DS_ClearChanges();
    Camera_SetTransformationMatrix(camera, &self->matrix);
    Camera_SetupTransformation_ToView(camera);
    radius = self->model->radius * (self->flags & OBJECT_SCALED ? self->scale : 1.0f);
    Mat_Load(&camera->toView);
    Vec_TransformLoaded(&center, &self->model->sphere);
    switch ((u8)OL_eTestBoundingSphere(&center.x, radius, (OL_View *)camera, 0)) {
    case OL_SPHERE_INSIDE:
        clip = 0;
        break;
    case OL_SPHERE_NEAR:
        clip = 1;
        break;
    case OL_SPHERE_CLIPPED:
        if ((u8)OL_eTestBoundingSphere(&center.x, radius, (OL_View *)camera, 2) == OL_SPHERE_CLIPPED) {
            clip = 1;
        } else {
            clip = 0;
        }
        break;
    case OL_SPHERE_OUTSIDE:
        return;
    }
    if (clip) {
        Camera_SetupTransformation_ToScreenToClip(camera);
        noClip = 0;
        DS_SetTransform(DS_TO_GS_CLIP, &camera->toGSClip);
        DS_EnableTransform(DS_TO_GS_CLIP, 1);
    } else {
#ifdef VERSION_RELEASE
        if (camera->unk_4B4 * center.z > radius) {
            return;
        }
#endif
        Camera_SetupTransformation_ToScreen(camera);
        noClip = 1;
    }
    batch = OBJECT_SCRATCH_BATCH;
    envBatch = OBJECT_SCRATCH_ENV_BATCH;
    Object3D_vSetLightingEnvironmentDisplayStates(camera, &self->matrix, env, useEye, eye);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetAlpha((s64)alpha << 32 | ALPHA_BLEND_FIX);
    Object_SetTex1First(3, camera->mipL, camera->mipK, TEX1_TRILINEAR);
    Object_SetTex1Second(camera->mipL, camera->mipK, TEX1_TRILINEAR);
    batch->poolMark = 0;
    DS_RecordBatch(batch);
    DS_gspCurrentDisplayState->noClip = noClip;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_NO_CLIP;
    Mat_Load2(&camera->toView);
    numGroups = element->header->numSons;
    group = element->sons[0];
    if (!group->header->numSons) {
        numGroups = 1;
        group = element;
    }
    for (i = 0; i < numGroups; i++) {
#ifndef VERSION_RELEASE
        if (clip) {
            CO_vIncrementCommandDataOBJCNT(2, 1);
        } else {
            CO_vIncrementCommandDataOBJCNT(2, 0);
        }
#endif
        numSons = group->header->numSons;
        son = group->sons[0];
        for (j = 0; j < numSons; j++) {
            if (!(son->header->flags & OL_USE_CURRENT_LIST)) {
                Vec_TransformLoaded2(&center, son->sphere);
                DL_vSetCurrentDisplayList(son->header->displayList);
                DL_vSetDisplayListPosition(DL_SORTED, center.z + son->header->radius);
            }
            if (batch->poolMark) {
                DL_vCopyAndAddDataToDisplayList(batch, batch->poolMark);
            }
            if (useEye && son->header->flags & OL_SPECULAR) {
                DS_SetVuProgram(VU_SPECULAR_LIT);
            } else {
                DS_SetVuProgram(son->header->vuProgram);
            }
            DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
            DS_vAddChangingStates();
            DS_FlushStates();
            if (son->header->dataWords) {
                DL_vAddDataToDisplayList(son->data, son->header->dataWords >> 2);
            }
#ifndef VERSION_RELEASE
            OL_vUpdateCounters(son);
#endif
            if (reflect > 0.0f) {
                numLayers = son->header->numSons;
                if (numLayers) {
                    layer = son->sons[0];
                    for (k = 0; k < numLayers; k++) {
                        if (!envBuilt) {
                            OL_vBuildElementEnvironmentMappingMatrices(NULL, camera, &self->matrix, self->groundFlags,
                                                                       &first, &second);
                            DS_SetTransform(DS_ENV_MAP_FIRST, &first);
                            DS_EnableTransform(DS_ENV_MAP_FIRST, 1);
                            DS_SetTransform(DS_ENV_MAP_SECOND, &second);
                            DS_EnableTransform(DS_ENV_MAP_SECOND, 1);
                            DS_SetZMask(1);
                            if (gInFrontEnd) {
                                s64 tex0, clamp, miptbp1;
                                TX_TextureGroup *textures;
                                TX_Texture *texture;
                                u32 textureID;

                                id.pos.x = 40;
                                id.pos.y = 40;
                                textureID = id.id;
                                textures = TG_spGetTextureGroup(1);
                                texture = &textures->spTextures[TX_uiFindTextureIndexFromID(textures, textureID)];
                                tex0 = TX_GetTex0(texture, textures);
                                clamp = TX_GetClamp(texture);
                                miptbp1 = TX_GetMiptbp1(texture);
                                DS_SetTexture(tex0, miptbp1, clamp);
                            } else {
                                s64 tex0, clamp, miptbp1;
                                TX_TextureGroup *textures;
                                TX_Texture *texture;

                                texture = sppEnvironmentTextures_g[(self->groundFlags >> 4) & 3];
                                textures = TG_spGetTextureGroup(1);
                                tex0 = TX_GetTex0(texture, textures);
                                clamp = TX_GetClamp(texture);
                                miptbp1 = TX_GetMiptbp1(texture);
                                DS_SetTexture(tex0, miptbp1, clamp);
                            }
                            Object_SetTex1First(3, camera->mipL, camera->mipK, TEX1_BILINEAR);
                            Object_SetTex1Second(camera->mipL, camera->mipK, TEX1_BILINEAR);
                            envBatch->poolMark = 0;
                            DS_RecordBatch(envBatch);
                            envBuilt = 1;
                        }
                        if (envBatch->poolMark) {
                            DL_vCopyAndAddDataToDisplayList(envBatch, envBatch->poolMark);
                        }
                        DS_SetVuProgram(VU_ENV_MAP);
                        OL_GetColor(layer, reflect, (s32 *)&color.x, (s32 *)&color.y, (s32 *)&color.z, (s32 *)&color.w);
                        DS_SetColor((s32 *)&color.x);
                        DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
                        DS_vAddChangingStates();
                        DS_FlushStates();
                        if (layer->header->dataWords) {
                            DL_vAddDataToDisplayList(layer->data, layer->header->dataWords >> 2);
                        }
#ifndef VERSION_RELEASE
                        OL_vUpdateCounters(layer);
#endif
                        if (spO3D_RestoreEnvironmentStatesBatch_s->poolMark) {
                            DL_vAddDataToDisplayList(spO3D_RestoreEnvironmentStatesBatch_s,
                                                     spO3D_RestoreEnvironmentStatesBatch_s->poolMark);
                        }
                        layer = OL_GetNext(layer);
                    }
                }
            }
            son = OL_GetNext(son);
        }
        group = OL_GetNext(group);
    }
}

GLOBAL(LightingEnv gDefaultLightEnv);
