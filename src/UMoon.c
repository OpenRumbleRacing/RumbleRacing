/*
 * This file draws the moon and the glow around it. It makes a ring of vertices for the glow,
 * and the glow becomes transparent at its outer edge. Then it draws the moon as a square with
 * a texture that always points to the camera. The sun flare module calls this file.
 */

#include "types.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "llprims.h"
#include "lltexgrp.h"
#include "umath.h"
#include "uviewprt.h"
#include "uvupkt.h"
#include "vu0.h"
#include "ucamera.h"

#define MOON_SEGMENTS 32

#define MOON_SCALE      1.8f
#define MOON_RADIUS     0.04f
#define MOON_GLOW_INNER 0.032f
#define MOON_GLOW_OUTER 0.065f

typedef struct {
    u8 r, g, b, a;
} __attribute__((aligned(16))) AlignedColor;

void MO_vAddMoonAndAssociatedGlowToDisplaylist(Vec4 *position, Vec4 *color)
{
    Vec4 glow;
    VP_ColorSequence sequence;
    Vec4 vertices[MOON_SEGMENTS * 2 + 2];
    VP_Color colors[MOON_SEGMENTS * 2 + 2];
    Vec4 center;
    Vec4 view;
    AlignedColor inner;
    AlignedColor outer;
    Vec4 corners[2];
    Vec4 texCoords[2];
    Vec4 moonColor;
    TextureID id;
    Camera *camera;
    VP_VUPacketMgr *mgr;
    TX_TextureGroup *group;
    TX_Texture *texture;
    Vec4 *vertex;
    VP_Color *c;
    f32 *table;
    s32 index;
    s32 i;
    s32 textureID;
    Vec4 *row;
    f32 angle;
    f32 sin;
    f32 cos;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    mgr = VP_spCurrentVUPacketMgr_g;
    camera = VM_GetCurrentCamera();
    Camera_SetupTransformation(camera, 0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    PR_gspCurrentPrimitiveMgr->matrix = &camera->toScreen;
    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&view, position);
    row = &camera->world.row[2];
    Vec_AddScaled(&center, row, position, 0.0f);

    vertex = vertices;
    c = colors;
    sequence.vertices = vertices;
    sequence.colors = colors;
    sequence.count = MOON_SEGMENTS * 2 + 2;
    CopyQuad(&glow, color);
    glow.w = 0.25f;
    inner.r = FloatToInt(255.0f * glow.x);
    inner.g = FloatToInt(255.0f * glow.y);
    inner.b = FloatToInt(255.0f * glow.z);
    inner.a = FloatToInt(255.0f * glow.w);
    glow.w = 0.0f;
    outer.r = FloatToInt(255.0f * glow.x);
    outer.g = FloatToInt(255.0f * glow.y);
    outer.b = FloatToInt(255.0f * glow.z);
    outer.a = FloatToInt(255.0f * glow.w);
    for (i = 0; i < MOON_SEGMENTS; i++) {
        angle = 2.0f * PI * i / (f32)MOON_SEGMENTS;
        table = MA_fpSinTable_g;
        index = FloatToInt(ANGLE_UNITS * angle);
        sin = table[index & 0x3FFF];
        cos = table[(index + 0x1000) & 0x3FFF];
        CopyQuad(vertex, &center);
        Vec_AddScaled(vertex, &camera->world.row[0], &center, MOON_SCALE * (MOON_GLOW_INNER * view.z) * cos);
        Vec_AddScaled(vertex, &camera->world.row[1], vertex, MOON_SCALE * (MOON_GLOW_INNER * view.z) * sin);
        vertex++;
        *(u32 *)c = *(u32 *)&inner;
        c->b |= 1;
        c++;
        Vec_AddScaled(vertex, &camera->world.row[0], &center, MOON_SCALE * (MOON_GLOW_OUTER * view.z) * cos);
        Vec_AddScaled(vertex, &camera->world.row[1], vertex, MOON_SCALE * (MOON_GLOW_OUTER * view.z) * sin);
        vertex++;
        *(u32 *)c = *(u32 *)&outer;
        c->b |= 1;
        c++;
    }
    CopyQuad(&vertex[0], &vertices[0]);
    CopyQuad(&vertex[1], &vertices[1]);
    *(u32 *)&c[0] = *(u32 *)&colors[0];
    *(u32 *)&c[1] = *(u32 *)&colors[1];
    colors[0].b &= ~1;
    colors[1].b &= ~1;

    DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
    DS_SetVuProgram(VU_PRELIT);
    DS_SetAlpha(ALPHA_BLEND);
    DS_SetNoClip(0);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetTransform(DS_TO_WCLIP, &camera->toWClip);
    DS_EnableTransform(DS_TO_WCLIP, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, 0);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();
    VP_SetFormat(mgr, 2, &spVUPacketFormats_g[2]);
    mgr->format->initDataSequence((VP_DataSequence *)&sequence);
    mgr->format->addDataSequence((VP_DataSequence *)&sequence);
    VP_vFlushCurrentVUData();

    Vec_AddScaled(&corners[0], &camera->world.row[0], position, -(MOON_SCALE * (MOON_RADIUS * view.z)));
    Vec_AddScaled(&corners[0], &camera->world.row[1], &corners[0], -(MOON_SCALE * (MOON_RADIUS * view.z)));
    Vec_AddScaled(&corners[1], &camera->world.row[0], position, MOON_SCALE * (MOON_RADIUS * view.z));
    Vec_AddScaled(&corners[1], &camera->world.row[1], &corners[1], MOON_SCALE * (MOON_RADIUS * view.z));
    texCoords[0].x = 1.0f;
    texCoords[0].y = 1.0f;
    texCoords[0].z = 0.0f;
    texCoords[0].w = 1.0f;
    texCoords[1].x = 0.0f;
    texCoords[1].y = 0.0f;
    texCoords[1].z = 0.0f;
    texCoords[1].w = 1.0f;
    CopyQuad(&moonColor, color);
    moonColor.w = 0.5f;
    PR_SetColor(&moonColor);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME);
    id.pos.x = 48;
    id.pos.y = 32;
    textureID = id.id;
    group = TG_spGetTextureGroup(1);
    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_SetTex1(camera->mipL, camera->mipK);
    DS_vAddChangingStates();
    DS_FlushStates();
    PR_vAddPrimsToDisplayList(6, corners, NULL, texCoords, 2);
}
