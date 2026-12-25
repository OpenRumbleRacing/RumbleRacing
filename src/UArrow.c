/*
 * This file draws the arrows above the cars in a team race. For each player, it adds an arrow
 * above each other car of the same team. The arrow has the color of the team, turns
 * continuously, and becomes larger when its distance from the camera increases.
 */

#include "types.h"

#include "fe_utils.h"
#include "llobj.h"
#include "lllist.h"
#include "uactcar.h"
#include "uobject.h"
#include "uviewprt.h"
#include "urace.h"
#include "ucamera.h"
#include "vu0extra.h"

typedef struct {
    u8 unk_000[0x10];
    Object object;
    Object3D *object3D;
    u8 unk_0A4[0xC];
    LightingEnv lightEnv;
    u8 unk_150[0x10];
    f32 angle;
} AR_ArrowMgr;
ASSERT_SIZE(AR_ArrowMgr, 0x170);

extern Vec4 AR_xArrowColors_s[4];
extern AR_ArrowMgr *AR_spCurrentArrowMgr_g;

extern CarActor *gCarList[8];
extern CarActor *gLocalPlayers[2];

void *Mem_cpy(void *dst, const void *src, s32 size);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);
void Object_Init(void *object, Object3D *model, s32 flags);
void Object_vAddObjectToDisplayList(void *object, void *camera);

STATIC void AR_vAddArrowToCurrentViewport(s32 team, Object *object)
{
    VM_Viewport *viewport;
    Camera *camera;
    Mat44 *matrix;
    Vec4 scale;
    Vec4 screen;
    f32 size;

    if (AR_spCurrentArrowMgr_g->object3D) {
        matrix = &AR_spCurrentArrowMgr_g->object.matrix;
        CopyQuad(&AR_spCurrentArrowMgr_g->lightEnv.colors.row[LIGHT_AMBIENT], &AR_xArrowColors_s[team]);
        camera = VM_GetCurrentCamera();
        mat44flt_EulerAngles(AR_spCurrentArrowMgr_g->angle, 0.0f, 0.0f, matrix);
        Mat_Load(&camera->worldToScreen);
        Vec_TransformLoaded(&screen, &object->center);
        size = 1.0f + 2.0f * (screen.w - 4.0f) / 26.0f;
        size = size < 1.0f ? 1.0f : size > 3.0f ? 3.0f
                                                : size;
        scale.x = size;
        scale.y = size;
        scale.z = size;
        scale.w = 0.0f;
        Mat_ScaleRows(matrix, matrix, &scale);
        AR_spCurrentArrowMgr_g->object.scale = size;
        CopyQuad(&matrix->row[3], &object->center);
        matrix->row[3].y += 0.15f + object->model->boxMax.v[1];
        DL_vSetCurrentDisplayList(0);
        DL_vSetDisplayListPosition(DL_LAST, 0.0f);
        Object_vAddObjectToDisplayList(&AR_spCurrentArrowMgr_g->object, camera);
    }
}

void AR_vInitModule(void)
{
    Mem_cpy(&AR_spCurrentArrowMgr_g->lightEnv, &gDefaultLightEnv, sizeof(LightingEnv));
    AR_spCurrentArrowMgr_g->object3D = NULL;
    AR_spCurrentArrowMgr_g->angle = 0.0f;
}

void AR_vCloseModule(void)
{
    Object3D **object = &AR_spCurrentArrowMgr_g->object3D;

    if (*object) {
        *object = NULL;
    }
}

void AR_vSetArrowObject3D(Object3D *object)
{
    AR_spCurrentArrowMgr_g->object3D = object;
    OL_vSetElementAndSonsFlags(AR_spCurrentArrowMgr_g->object3D->lods[0], OL_USE_CURRENT_LIST, 1);
    Object_Init(&AR_spCurrentArrowMgr_g->object, AR_spCurrentArrowMgr_g->object3D, 0);
    AR_spCurrentArrowMgr_g->object.lightEnv = &AR_spCurrentArrowMgr_g->lightEnv;
    AR_spCurrentArrowMgr_g->object.flags |= 2;
}

void AR_vUpdate(s32 ticks)
{
    AR_spCurrentArrowMgr_g->angle += 0.0039999997f * ticks;
}

void AR_vAddArrowsToCurrentViewport(s32 player)
{
    s32 i;
    s32 team;

    if (gFEData.teamRace) {
        team = gCarSetup.cars[gLocalPlayers[player]->selection].team;
        for (i = 0; i < gCarSetup.count; i++) {
            CarActor *car = gCarList[i];

            if (gCarSetup.cars[car->selection].player != player && team == gCarSetup.cars[car->selection].team) {
                AR_vAddArrowToCurrentViewport(team, ACTOR_OBJECT(car));
            }
        }
    }
}

GLOBAL(Vec4 AR_xArrowColors_s[4]);
GLOBAL(AR_ArrowMgr *AR_spCurrentArrowMgr_g);
GLOBAL(u8 AR_sArrowMgr_g[0x170]);
