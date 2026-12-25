/*
 * This file makes and draws the stars of the night sky. It puts the stars at random positions
 * on a dome above the track. Most data stays the same, but a second set of stars changes its
 * brightness in each frame. The file adds the two sets to the display list for the current
 * viewport.
 */

#include "types.h"
#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "lltexgrp.h"
#include "ucirc.h"
#include "umath.h"
#include "umisc.h"
#include "ustar.h"
#include "uviewprt.h"
#include "uvupkt.h"
#include "vu0.h"
#include "ucamera.h"

extern f32         gfTrackSkyRadius;
extern Vec4        gxTrackSkyCenter;

void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);

STATIC void ST_vUpdateDynamicStars(void)
{
    ST_Star *star;
    s32 n;

    star = ST_spCurrentStarMgr_g->stars;
    n = ST_spCurrentStarMgr_g->dynamic.count;
    for (; n > 0; n--) {
        f32 range = n & 1 ? 0.3f : 0.5f;

        star->a = 176.0f * (1.0f - range * Misc_Rand2Float());
        star++;
    }
}

STATIC s32 ST_iGenerateVUStarsData(ST_StarList *list, u8 *buffer, s32 room)
{
    u8 *oldBuffer;
    VP_VUPacketMgr *mgr;
    s32 oldRoom;
    s32 size;

    mgr = VP_spCurrentVUPacketMgr_g;
    if (buffer) {
        oldBuffer = VP_GetBuffer(mgr, &oldRoom);
        VP_SetBuffer(mgr, buffer, room);
    }
    VP_SetFormat(mgr, 4, &spVUPacketFormats_g[4]);
    mgr->format->addDataSequence((VP_DataSequence *)list);
    VP_vFlushCurrentVUData();
    if (buffer) {
        size = (mgr->cursor - buffer) / 16;
        VP_SetBuffer(mgr, oldBuffer, oldRoom);
        return size;
    }
    return 0;
}

static inline void ST_SetAngle(ST_Star *star, f32 angle)
{
    s32 index;
    f32 *table;

    table = MA_fpSinTable_g;
    index = FloatToInt(angle * ANGLE_UNITS);
    star->sin = table[index & 0x3FFF];
    star->cos = table[(index + 0x1000) & 0x3FFF];
}

STATIC void ST_vGenerateStarsParticles(ST_StarList *list)
{
    f32 range;
    ST_Star *star;
    Mat44 matrix;
    f32 yaw;
    Vec4 position;
    s32 n;

    position.x = 0.8f * gfTrackSkyRadius;
    position.y = 0.0f;
    position.z = 0.0f;
#ifndef __MWERKS__
    position.w = 0.0f;
#endif
    Mat_SetIdentity(&matrix);
    star = list->stars;
    n = list->count;
    for (; n > 0; n--) {
        yaw = 2.0f * PI * Misc_Rand2Float();
        mat44flt_EulerAngles(yaw, 0.0f, PI / 2.0f * Misc_Rand2Float(), &matrix);
        Mat_Load(&matrix);
        Vec_TransformLoaded(&star->position, &position);
        star->position.y *= 0.5f;
        Vec_Add(&star->position, &star->position, &gxTrackSkyCenter);
        star->b = star->g = star->r = 96.0f * Misc_Rand2Float();
        range = n & 1 ? 0.3f : 0.5f;
        star->a = 176.0f * (1.0f - range * Misc_Rand2Float());
        star->angle = 0.0f;
        star->size = 25.0f;
        star->halfSize = star->size * 0.5f;
        ST_SetAngle(star, star->angle);
        star++;
    }
}

STATIC void ST_vGenerateStarsData(s32 flags)
{
    VP_VUPacketMgr *mgr;
    s32 numDynamic;
    s32 numStatic;
    ST_StarList list;

    mgr = VP_spCurrentVUPacketMgr_g;
    if (flags & 1) {
        numStatic = 400;
        numDynamic = 50;
    } else {
        numStatic = 100;
        numDynamic = 350;
    }
    VP_SetFormat(mgr, 4, &spVUPacketFormats_g[4]);
    mgr->format->initDataSequence((VP_DataSequence *)&list);
    list.stars = Circular_MemAllocFunc(numStatic * sizeof(ST_Star), 2, 16);
    list.count = numStatic;
    ST_vGenerateStarsParticles(&list);
    ST_spCurrentStarMgr_g->packetSize = ST_iGenerateVUStarsData(&list, ST_spCurrentStarMgr_g->packet, 2000);
    Circular_MemFreeFunc(list.stars);

    mgr->format->initDataSequence((VP_DataSequence *)&ST_spCurrentStarMgr_g->dynamic);
    ST_spCurrentStarMgr_g->dynamic.stars = ST_spCurrentStarMgr_g->stars = Circular_MemAllocFunc(numDynamic * sizeof(ST_Star), 2, 16);
    ST_spCurrentStarMgr_g->dynamic.count = numDynamic;
    ST_vGenerateStarsParticles(&ST_spCurrentStarMgr_g->dynamic);
}

void ST_vInitModule(void)
{
    ST_spCurrentStarMgr_g->packet = NULL;
    ST_spCurrentStarMgr_g->packetSize = 0;
    ST_spCurrentStarMgr_g->stars = 0;
    ST_spCurrentStarMgr_g->enabled = 0;
}

void ST_vCloseModule(void)
{
    if (ST_spCurrentStarMgr_g->packet) {
        Circular_MemFreeFunc(ST_spCurrentStarMgr_g->packet);
        ST_spCurrentStarMgr_g->packet = NULL;
    }
    if (ST_spCurrentStarMgr_g->stars) {
        Circular_MemFreeFunc(ST_spCurrentStarMgr_g->stars);
        ST_spCurrentStarMgr_g->stars = NULL;
    }
}

void ST_vGenerateStars(s32 flags)
{
    if (ST_spCurrentStarMgr_g->enabled) {
        ST_spCurrentStarMgr_g->packet = Circular_MemAllocFunc(32000, 2, 16);
        ST_vGenerateStarsData(flags);
    }
}

void ST_vAddStarsToDisplayList(void)
{
    Camera *camera;
    TextureID id;
    TX_TextureGroup *group;
    TX_Texture *texture;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;
    s32 textureID;

    if (!ST_spCurrentStarMgr_g->enabled) {
        return;
    }
    ST_vUpdateDynamicStars();
    if (!ST_spCurrentStarMgr_g->packetSize) {
        return;
    }
    camera = VM_gspCurrentViewportMgr->spCurrent->camera;
    Camera_SetupTransformation(camera, 0);
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME);
    DS_SetAlpha(ALPHA_ADD);
    id.pos.x = 6;
    id.pos.y = 63;
    textureID = id.id;
    group = TG_spGetTextureGroup(0);
    texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, textureID)];
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_SetVuProgram(VU_FLAT_RECT_FIX);
    DS_SetNoClip(0);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetRectClipBox(2048.0f, 2048.0f, 2000.01f, 2000.0f);
    DS_gspCurrentDisplayState->projection[0] = camera->aspectY * camera->invPixelRatio;
    DS_gspCurrentDisplayState->projection[1] = camera->scaledViewRatio;
    DS_gspCurrentDisplayState->projection[2] = camera->distance;
    DS_gspCurrentDisplayState->projection[3] = camera->halfViewW;
    DS_gspCurrentDisplayState->projection[4] = camera->centerX - 2048.0f;
    DS_gspCurrentDisplayState->projection[5] = camera->centerY - 2048.0f;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_PROJECTION;
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vAddDataToDisplayList(ST_spCurrentStarMgr_g->packet, ST_spCurrentStarMgr_g->packetSize);
    ST_iGenerateVUStarsData(&ST_spCurrentStarMgr_g->dynamic, NULL, 0);
}

GLOBAL(ST_StarMgr *ST_spCurrentStarMgr_g);
GLOBAL(u8 ST_sStarMgr_g[0x18]);
