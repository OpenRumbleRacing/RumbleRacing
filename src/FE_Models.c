/*
 * This file controls the 3D scene of the front end menus. It loads and releases the cars that
 * the menus show, and it moves a camera around each car. It draws the cars, their reflections
 * in the floor and the track behind them. It also draws the small models of the menus, such as
 * the trophies, the lock and the track outlines.
 */

#include "types.h"

#include "fe_core.h"
#include "fe_utils.h"
#include "dsregs.h"
#include "lldisst.h"
#include "lllist.h"
#include "lltexgrp.h"
#include "ucirc.h"
#include "ucolglow.h"
#include "umath.h"
#include "umisc.h"
#include "uobject3d.h"
#include "uparticl.h"
#include "ures.h"
#include "uactcar.h"
#include "uvehicle.h"
#include "uviewprt.h"
#include "vu0extra.h"
#include "ucamera.h"
#include "utrkinfo.h"
#include "ulightenv.h"
#include "ulighttrail.h"
#include "ufont.h"
#include "usfx.h"
#include "usunflr.h"

typedef struct {
    f32 timer;
#ifdef VERSION_RELEASE
    s32 mode;
#endif
    s32 flags;
} FE_VehicleState;

typedef struct {
    f32 yaw;
    f32 distance;
    f32 height;
} FE_CameraBehavior;

extern Camera            *gpCurrentCamera;
extern DriverID         pDriverID[36];
extern s32                gNumCarsInRace;
extern s32                gSimuTickLastFrameDuration;
extern u32                gDisplayMask;
extern s16                gOdev;
extern volatile f32       gScrnY_ModScale;
extern Vec4               gFrontEndCarPosition[2];
extern GlowDefList        gGlowDefsThisFrame;

extern s32                gCarsPerViewport;
extern f32                gCameraCircleRate;
extern Vec4               gvec4flt_1pCarFocus;
extern Vec4               gvec4flt_2pCarFocus1;
extern Vec4               gvec4flt_2pCarFocus2;
extern u8                 gDropCar;
extern f32                gDefaultCameraYaw;
extern FE_VehicleState    gVehicleControl[2];
extern FE_CameraBehavior  gCameraBehavior[2];
extern LightingEnv        gFE_LightEnv2;
extern LightingEnv        gFE_LightEnv;

void     Camera_SetViewport(Camera *camera, s32 update, f32 x, f32 y, f32 w, f32 h);
void     Camera_SetYawPitchRoll(f32 yaw, f32 pitch, f32 roll, Camera *camera, s32 update);
void    *Camera_SelectCamera(Camera *camera);
void     TK_vAddVisibleTrackToDisplayList(void *visibility, void *camera, void *trackObject);
Vehicle *CarInit_CreateVehiclePhysicsFrontEnd(s32 player, Vec4 *position, u16 number, void *data, LightingEnv *env);
void     TG_vFreeTextureGroupID(s32 id);
void     VM_vSetViewportMgrAssociatedTrackObject(void *object);
void     VM_vSetCurrentViewportAssociatedCamera(Camera *camera);
void     VM_vPrepareViewportMgr(void);
void     VM_vComputeAllViewportsTrackVisibility(void);
void     VM_vAddCurrentViewportObjectsToDisplayList(void);
void     FO_vSetCurrentViewportFromCamera(void *camera);
void     PR_vSetCurrentViewportFromCamera(void *camera);
void     Sfx_RenderAllEffects(VM_Viewport *viewport);
void     Sfx_RenderAllEffectsAfterRoadLayers(VM_Viewport *viewport);
void     Object_Init(VehicleObject *object, void *model, s32 flags);
void     Object_vAddObjectToDisplayList(VehicleObject *object, Camera *camera);
void     mat44flt_EulerAngles(Mat44 *matrix, f32 a, f32 b, f32 c);
void     ColGlow_RenderAllGlowInCurrentList(VM_Viewport *viewport);

#ifdef VERSION_RELEASE
extern u32 gCpuLoadMonitoring[20];

void     UAudio_ResendCarData(s32 player);
#endif

#define FE_VEHICLE(player) ((Vehicle *)pFEndData->vehicles[player])

STATIC void FE_InitVehicleControls(s32 player);

#ifdef __MWERKS__
static inline void Vec_AddScaled3By(f32 s, void *d, const void *b, const void *a)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vmove.w vf12, vf9
        vaddax.xyz ACC, vf9, vf0x
        vmaddx.xyz vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}

static inline void Vec_AddScaledBy(f32 s, void *d, const void *a, const void *b)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(a)
        lqc2 vf10, 0(b)
        mfc1 $8, s
        qmtc2 $8, vf11
        vaddax.xyzw ACC, vf9, vf0x
        vmaddx.xyzw vf12, vf10, vf11x
        sqc2 vf12, 0(d)
        .set reorder
    }
}
#else
static inline void Vec_AddScaledBy(f32 s, void *d, const void *a, const void *b)
{
    Vec_AddScaled(d, b, a, s);
}

static inline void Vec_AddScaled3By(f32 s, void *d, const void *b, const void *a)
{
    f32 *o = d;
    const f32 *p = a, *q = b;

    o[0] = p[0] + q[0] * s;
    o[1] = p[1] + q[1] * s;
    o[2] = p[2] + q[2] * s;
    o[3] = p[3];
}
#endif

#define FE_SIN(angle) MA_fpSinTable_g[FloatToInt(angle) & 0x3FFF]
#define FE_YAW_TO_ANGLE ANGLE_UNITS
#define FE_FRAME_TIME   0.0166f

#define SET_VEC3(v, a, b, c) ((v).x = (a), (v).y = (b), (v).z = (c))
#define SET_VEC4(v, a, b, c, d) ((v).x = (a), (v).y = (b), (v).z = (c), (v).w = (d))

#define FE_MOVE_CAMERA(player, axis, amount)                                                            \
    Vec_AddScaled3By(amount, &pFEndData->camera[player]->world.row[3],                                    \
                   &pFEndData->camera[player]->world.row[axis],                                         \
                   &pFEndData->camera[player]->world.row[3])

#define FE_PLACE_CARS(x0, z0, x1, z1)                                       \
    (gFrontEndCarPosition[0].x = (x0), gFrontEndCarPosition[0].z = (z0),    \
     gFrontEndCarPosition[1].x = (x1), gFrontEndCarPosition[1].z = (z1))

#define FE_SetViewportScissor(camera)                                                                   \
    DS_SetScissor((camera)->viewX, (camera)->viewX + (camera)->viewW - 1.0f, (camera)->viewY / 2.0f,    \
                  (camera)->viewY / 2.0f + (camera)->halfViewH - 1.0f)

static inline void FE_SinCos(f32 yaw, f32 *s, f32 *c)
{
    f32 *table = MA_fpSinTable_g;
    s32 angle = FloatToInt(FE_YAW_TO_ANGLE * yaw);

    *s = table[angle & 0x3FFF];
    *c = table[(angle + 0x1000) & 0x3FFF];
}

STATIC void FE_SetGenericViewportStates(Camera *camera)
{
    DL_vSetCurrentDisplayList(0);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetXYOffsetBoth(0x7000, 0x7900);
    DS_SetTex1First(3, camera->mipL, camera->mipK);
    DS_SetTex1(camera->mipL, camera->mipK);
    DS_SetTest(TEST_ALPHA_OFF(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
    DS_SetTest(TEST_ALPHA(ATST_GEQUAL, 0x80, AFAIL_FB_ONLY) | TEST_Z(ZTST_GEQUAL));
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void FE_SetCameraPosition(Camera *camera, Vec4 *position, s32 update)
{
    if (!camera) {
        camera = gpCurrentCamera;
    }
    CopyQuad(&camera->world.row[3], position);
    if (update) {
        Camera_UpdateTransformInfo(camera);
    }
}

STATIC void FE_ResetCamera(s32 player)
{
    gCameraBehavior[player].yaw = gDefaultCameraYaw;
    gCameraBehavior[player].distance = 1.5625f;
    gCameraBehavior[player].height = 0.75f;
    pFEndData->camera[player]->ground =
        TrkInfo_GetTerrainInfoFunc(&pFEndData->camera[player]->terrain, &gvec4flt_1pCarFocus,
                                   &pFEndData->camera[player]->normal, "FE_Models.c", 421);
}

STATIC void FE_SetCarCameraPosition(s32 player, s32 numPlayers, s32 mode)
{
    Vec4 position;
    f32 slide;

    if (mode == 1) {
        gCameraBehavior[player].yaw += FE_FRAME_TIME * gCameraCircleRate;
    }
    slide = pFEndData->slide[player] / (f32)FE_SLIDE_END;
    if (mode == 0 || mode == 1) {
        f32 s, c;

        FE_SinCos(gCameraBehavior[player].yaw, &s, &c);
        position.x = s * gCameraBehavior[player].distance;
        position.z = c * gCameraBehavior[player].distance;
        position.y = pFEndData->camera[player]->ground + gCameraBehavior[player].height;
        position.w = 1.0f;
        Camera_LookAtTarget(&position,
                            numPlayers == 2 ? (player ? &gvec4flt_2pCarFocus2 : &gvec4flt_2pCarFocus1)
                                            : &gvec4flt_1pCarFocus,
                            &pFEndData->camera[player]->world);
        CopyQuad(&pFEndData->camera[player]->world.row[3], &position);
        if (numPlayers == 2) {
            FE_MOVE_CAMERA(player, 0, 0.22f);
            FE_MOVE_CAMERA(player, 1, 0.065f);
        } else {
            FE_MOVE_CAMERA(player, 0, -0.05f * slide);
            FE_MOVE_CAMERA(player, 1, 0.33f * slide);
        }
        if (pFEndData->screen == FE_SCREEN_CHAMP_AWARDS) {
            if (gFEData.numPlayers == 2) {
                FE_MOVE_CAMERA(player, 2, -0.73f);
            }
        } else if (numPlayers == 1) {
            if (!FE_VEHICLE(player) || FE_VEHICLE(player)->car->radius < 0.6f) {
                if (pFEndData->screen != FE_SCREEN_FEATURES_UNLOCKED) {
                    FE_MOVE_CAMERA(player, 2, 0.3f * (1.0f - slide));
                }
            } else {
                FE_MOVE_CAMERA(player, 2, -0.1f * (1.0f - slide));
                FE_MOVE_CAMERA(player, 1, 0.05f * (1.0f - slide));
            }
            if (pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
                FE_MOVE_CAMERA(player, 2, -0.32f);
                FE_MOVE_CAMERA(player, 2, 0.36f);
            }
        }
        Camera_UpdateTransformInfo(pFEndData->camera[player]);
    } else {
        Vec4 focus;
        f32 s, c;

        FE_SinCos(gCameraBehavior[player].yaw, &s, &c);
        position.x = s * gCameraBehavior[player].distance;
        position.z = c * gCameraBehavior[player].distance;
        position.y = pFEndData->camera[player]->ground - gCameraBehavior[player].height;
        position.w = 1.0f;
        if (numPlayers == 2) {
            if (player) {
                SET_VEC4(focus, gvec4flt_2pCarFocus2.x, gvec4flt_2pCarFocus2.y, gvec4flt_2pCarFocus2.z, gvec4flt_2pCarFocus2.w);
                focus.y -= 0.365f;
            } else {
                SET_VEC4(focus, gvec4flt_2pCarFocus1.x, gvec4flt_2pCarFocus1.y, gvec4flt_2pCarFocus1.z, gvec4flt_2pCarFocus1.w);
                focus.y -= 0.48f;
            }
        } else {
            SET_VEC4(focus, gvec4flt_1pCarFocus.x, gvec4flt_1pCarFocus.y, gvec4flt_1pCarFocus.z, gvec4flt_1pCarFocus.w);
            focus.y -= 0.423f;
        }
        Camera_LookAtTarget(&position, &focus, &pFEndData->camera[player]->world);
        pFEndData->camera[player]->world.row[1].x = -pFEndData->camera[player]->world.row[1].x;
        pFEndData->camera[player]->world.row[1].y = -pFEndData->camera[player]->world.row[1].y;
        pFEndData->camera[player]->world.row[1].z = -pFEndData->camera[player]->world.row[1].z;
        pFEndData->camera[player]->world.row[1].w = -pFEndData->camera[player]->world.row[1].w;
        CopyQuad(&pFEndData->camera[player]->world.row[3], &position);
        if (numPlayers == 2) {
            FE_MOVE_CAMERA(player, 0, 0.22f);
            FE_MOVE_CAMERA(player, 1, 0.065f);
        } else {
            FE_MOVE_CAMERA(player, 0, -0.05f * slide);
            FE_MOVE_CAMERA(player, 1, 0.33f * slide);
            if (!FE_VEHICLE(player) || FE_VEHICLE(player)->car->radius < 0.6f) {
                FE_MOVE_CAMERA(player, 2, 0.3f * (1.0f - slide));
            } else {
                FE_MOVE_CAMERA(player, 2, -0.1f * (1.0f - slide));
                FE_MOVE_CAMERA(player, 1, 0.05f * (1.0f - slide));
            }
        }
        Camera_UpdateTransformInfo(pFEndData->camera[player]);
    }
}

STATIC s32 FE_FindCarID(s32 id)
{
    s32 i;

    for (i = 0; i < 36; i++) {
        if (pDriverID[i].id == id) {
            return i;
        }
    }
    return -1;
}

void FE_PrepareCar(s32 slot, s32 what)
{
    if (what == 0) {
        Vec4 position;
        void *data = pFEndData->slots[slot].res->data;
        s32 number = slot + 10000;
        u32 id = pFEndData->slots[slot].res->key2 - 10000;
        u32 car = id / 3;
        u32 skin = id - car * 3;

        gCarSetup.cars[slot].carType = FE_FindCarID(car);
        gCarSetup.cars[slot].level = skin;
        Vec_SetOrigin(&position);
        pFEndData->slots[slot].vehicle =
            CarInit_CreateVehiclePhysicsFrontEnd(0, &position, number, data, &gFE_LightEnv2);
        pFEndData->slots[slot].vehicle->control.unk_168 &= ~1;
        pFEndData->slots[slot].vehicle->assembly->body->flags |= 1;
        if (gDropCar) {
            pFEndData->slots[slot].vehicle->body->matrix.row[3].y = 0.40625f;
            gDropCar--;
        } else {
            pFEndData->slots[slot].vehicle->body->matrix.row[3].y = 0.15625f;
        }
    } else if (what == 1 || what == 2) {
        if (pFEndData->slots[slot].vehicle) {
            pFEndData->slots[slot].vehicle->destroy(pFEndData->slots[slot].vehicle);
            pFEndData->slots[slot].vehicle = NULL;
            ParticleSystem_KillDeadSystems();
        }
        if (what == 1 && TG_spGetTextureGroup(slot + 2)) {
            TG_vFreeTextureGroupID(slot + 2);
        }
        if (pFEndData->slots[slot].res) {
            pFEndData->slots[slot].res->destroy(pFEndData->slots[slot].res);
            Circular_MemFreeFunc(pFEndData->slots[slot].res);
            pFEndData->slots[slot].res = NULL;
        }
    }
}

void FE_PrepareTrack(s32 numViewports, s32 carsPerViewport, s32 what, f32 yaw, f32 circleRate)
{
    s32 i;
    s32 y;

    if (what == 0) {
        gNumCarsInRace = 0;
        pFEndData->trackMesh = TrkInfo_ReturnTrackMesh();
        VM_vSetViewportMgrAssociatedTrackObject(pFEndData->trackMesh);
        VM_vSetNumberOfUsedViewports(numViewports);
        gCameraCircleRate = circleRate;
        gDefaultCameraYaw = yaw;
        gCarsPerViewport = carsPerViewport;
        for (i = 0; i < numViewports; i++) {
            VM_vSetCurrentViewport(i);
            VM_vSetCurrentViewportAssociatedCamera(pFEndData->camera[i]);
            Camera_SetFieldOfView(pFEndData->camera[i], 0, 1.0471976f);
            y = i * 448 / numViewports;
            Camera_SetViewport(pFEndData->camera[i], 1, 0.0f, y, 512.0f, 448 / numViewports);
            FE_ResetCamera(i);
            FE_SetCarCameraPosition(i, numViewports, 1);
        }
        ZERO_QUAD(gFE_LightEnv2.directions[0]);
        ZERO_QUAD(gFE_LightEnv2.directions[1]);
        ZERO_QUAD(gFE_LightEnv2.directions[2]);
        ZERO_QUAD(gFE_LightEnv2.unk_30);
        gFE_LightEnv2.directions[0].x = FE_SIN(2048.0f);
        gFE_LightEnv2.directions[0].y = FE_SIN(2048.0f);
        gFE_LightEnv2.directions[0].z = FE_SIN(2048.0f);
        gFE_LightEnv2.unk_30.w = 1.0f;
        gFE_LightEnv2.numLights = 1;
        gFE_LightEnv2.inWorldSpace = 1;
        SET_VEC4(gFE_LightEnv2.colors.row[0], 1.0f, 1.0f, 1.0f, 0.0f);
        ZERO_QUAD(gFE_LightEnv2.colors.row[1]);
        ZERO_QUAD(gFE_LightEnv2.colors.row[2]);
        gScrnY_ModScale = numViewports;
        SET_VEC4(gFE_LightEnv2.colors.row[LIGHT_AMBIENT], 1.0f, 1.0f, 1.0f, 1.0f);
        FO_vSetCurrentScaleFactor(1.0f, gScrnY_ModScale);
        gDropCar = numViewports * carsPerViewport;
#ifdef VERSION_RELEASE
        if (numViewports == 1) {
            if (carsPerViewport == 1) {
                pFEndData->vehicles[1] = NULL;
            }
        }
#endif
        if (pFEndData->screen == FE_SCREEN_FEATURES_UNLOCKED) {
            FE_PLACE_CARS(0.125f, 0.15625f, 0.0f, 0.0f);
        } else if (pFEndData->screen == FE_SCREEN_CHAMP_AWARDS) {
            if (carsPerViewport == 2) {
                FE_PLACE_CARS(0.63125f, 0.0f, 0.06875f, 0.0f);
            } else {
                FE_PLACE_CARS(0.253125f, 0.0f, 0.0f, 0.0f);
            }
        } else {
            FE_PLACE_CARS(0.0f, 0.0f, 0.0f, 0.0f);
        }
    } else if (what == 3) {
        VM_vSetNumberOfUsedViewports(numViewports);
        gCameraCircleRate = circleRate;
        gDefaultCameraYaw = yaw;
        gCarsPerViewport = carsPerViewport;
        for (i = 0; i < numViewports; i++) {
            VM_vSetCurrentViewport(i);
            VM_vSetCurrentViewportAssociatedCamera(pFEndData->camera[i]);
            Camera_SetFieldOfView(pFEndData->camera[i], 0, 1.0471976f);
            y = i * 448 / numViewports;
            Camera_SetViewport(pFEndData->camera[i], 1, 0.0f, y, 512.0f, 448 / numViewports);
            FE_ResetCamera(i);
            FE_SetCarCameraPosition(i, numViewports, 1);
        }
        gScrnY_ModScale = numViewports;
        FO_vSetCurrentScaleFactor(1.0f, gScrnY_ModScale);
        gDropCar = numViewports * carsPerViewport;
#ifdef VERSION_RELEASE
        if (numViewports == 1 && carsPerViewport == 1) {
            pFEndData->vehicles[1] = NULL;
        }
#endif
        if (carsPerViewport == 2) {
            FE_PLACE_CARS(0.3125f, 0.0f, -0.3125f, 0.0f);
        } else {
            FE_PLACE_CARS(0.0f, 0.0f, 0.0f, 0.0f);
        }
    } else if (what == 1) {
#ifdef VERSION_RELEASE
        for (i = 0; i < 2; i++) {
            pFEndData->vehicles[i] = NULL;
        }
#endif
        for (i = 0; i < 3; i++) {
            FE_PrepareCar(i, 1);
        }
        Camera_SetFieldOfView(pFEndData->camera[0], 0, 1.0471976f);
        Camera_SetFieldOfView(pFEndData->camera[1], 0, 1.0471976f);
        Camera_SetViewport(pFEndData->camera[0], 1, 0.0f, 0.0f, 512.0f, 448.0f);
        FO_vSetCurrentViewportFromCamera(pFEndData->camera[0]);
        PR_vSetCurrentViewportFromCamera(pFEndData->camera[0]);
        gScrnY_ModScale = 1.0f;
        FO_vSetCurrentScaleFactor(1.0f, 1.0f);
    }
}

#ifdef VERSION_RELEASE
STATIC void FE_SimulateVehicleControls(s32 player, s32 numViewports)
{
    f32 range;

    FE_VEHICLE(player)->control.flags = 0;
    gVehicleControl[player].timer -= FE_FRAME_TIME;
    if (gVehicleControl[player].timer < 0.0f) {
        if (gVehicleControl[player].flags & 1) {
            gVehicleControl[player].flags &= ~1;
            if (gVehicleControl[player].mode == 2) {
                gVehicleControl[player].timer = 0.2f;
            } else {
                gVehicleControl[player].timer = 3.0f + 2.0f * Misc_Rand2Float();
            }
        } else {
            if (gVehicleControl[player].mode == 2) {
                gVehicleControl[player].timer = 0.2f + 0.5f * Misc_Rand2Float();
                gVehicleControl[player].mode = 0;
            } else if (gVehicleControl[player].mode == 1 || (u32)Misc_Rand2() % 101 > 60) {
                FE_VEHICLE(player)->control.engine.gear = 1;
                if (numViewports == 1) {
                    range = 2.75f;
                } else {
                    range = 0.25f;
                }
                gVehicleControl[player].timer = 0.45f + range * Misc_Rand2Float();
                gVehicleControl[player].mode = 0;
            } else {
                gVehicleControl[player].timer = 0.2f + 0.5f * Misc_Rand2Float();
                if ((u32)Misc_Rand2() % 101 > 50) {
                    gVehicleControl[player].mode = 2;
                }
            }
            gVehicleControl[player].flags |= 1;
        }
    }
    if (gVehicleControl[player].flags & 1) {
        FE_VEHICLE(player)->control.flags |= CONTROL_THROTTLE;
        FE_VEHICLE(player)->control.throttle = 1.0f;
    } else {
        FE_VEHICLE(player)->control.flags |= CONTROL_HANDBRAKE;
        FE_VEHICLE(player)->control.brake = 1.0f;
    }
}
#else
STATIC void FE_SimulateVehicleControls(s32 player)
{
    FE_VEHICLE(player)->control.flags = 0;
    gVehicleControl[player].timer -= FE_FRAME_TIME;
    if (gVehicleControl[player].timer < 0.0f) {
        if (gVehicleControl[player].flags & 1) {
            gVehicleControl[player].timer = 3.0f + 2.0f * Misc_Rand2Float();
            gVehicleControl[player].flags &= ~1;
        } else {
            gVehicleControl[player].timer = 0.2f + 0.0f * Misc_Rand2Float();
            gVehicleControl[player].flags |= 1;
            if (Misc_Rand2() & 1) {
                FE_VEHICLE(player)->control.engine.gear = 1;
            }
        }
    }
    if (gVehicleControl[player].flags & 1) {
        FE_VEHICLE(player)->control.flags |= CONTROL_THROTTLE;
        FE_VEHICLE(player)->control.throttle = 1.0f;
    }
}
#endif

void FE_CarInit(s32 player)
{
    FE_VEHICLE(player)->car->driver->number = player;
    FE_InitVehicleControls(player);
#ifdef VERSION_RELEASE
    UAudio_ResendCarData(player);
#endif
}

STATIC void FE_InitVehicleControls(s32 player)
{
    FE_VEHICLE(player)->control.flags = 0;
#ifdef VERSION_RELEASE
    gVehicleControl[player].timer = 2.0f;
    gVehicleControl[player].mode = 1;
#else
    gVehicleControl[player].timer = 4.0f;
#endif
    gVehicleControl[player].flags = 0;
}

static inline f32 FE_SlideTo(f32 base, s32 slide, f32 range)
{
    f32 unit;
    f32 steps;

    return base + 0.0009765625f * (64.0f * (slide / range));
}

void FE_SimulateTrack(s32 numViewports)
{
    s32 i, j, k;

    VM_vPrepareViewportMgr();
    VM_vComputeAllViewportsTrackVisibility();
    TrkInfo_UpdateAnimationCounter(gSimuTickLastFrameDuration);
#ifdef VERSION_RELEASE
    Sfx_SimulateAllEffects(FE_FRAME_TIME);
#else
    if (gDisplayMask & 8) {
        Sfx_SimulateAllEffects(FE_FRAME_TIME);
    }
#endif
    for (i = 0; i < numViewports; i++) {
        s32 count = 1;

        if (i == 0 && gCarsPerViewport > 1) {
            count += gCarsPerViewport - 1;
        }
#ifdef VERSION_RELEASE
        while (count) {
            count--;
            if (FE_VEHICLE(i + count)) {
                FE_SimulateVehicleControls(i + count, numViewports);
                FE_VEHICLE(i + count)->update(FE_VEHICLE(i + count), FE_FRAME_TIME);
            }
        }
#else
        if (gDisplayMask & 4) {
            while (count) {
                count--;
                if (FE_VEHICLE(i + count)) {
                    FE_SimulateVehicleControls(i + count);
                    FE_VEHICLE(i + count)->update(FE_VEHICLE(i + count), FE_FRAME_TIME);
                }
            }
        }
#endif
        if (numViewports == 1) {
            gCameraBehavior[i].distance = FE_SlideTo(1.6875f, pFEndData->slide[i], 600.0f);
            gCameraBehavior[i].height = FE_SlideTo(0.875f, pFEndData->slide[i], 600.0f);
        } else {
            gCameraBehavior[i].distance = FE_SlideTo(2.375f, pFEndData->slide[i], 1100.0f);
            gCameraBehavior[i].height = FE_SlideTo(1.25f, pFEndData->slide[i], 500.0f);
        }
        FE_SetCarCameraPosition(i, numViewports, 1);
    }
    for (j = 0; j < 3; j++) {
        if (pFEndData->slots[j].res) {
            for (i = 0; i < numViewports; i++) {
                if (pFEndData->slots[j].vehicle == FE_VEHICLE(i)) {
                    break;
                }
            }
            if (i == numViewports) {
                Vehicle_StopTravelSounds(pFEndData->slots[j].vehicle);
            }
        }
    }
}

void FE_RenderInterfaceModel(s32 player, s32 model, f32 x, f32 y, f32 scale, f32 yaw, f32 pitch, f32 roll)
{
    f32 fov;

    Object_Init(pFEndData->model, Resources_Get(TAG_O3D, model)->data, 0);
    pFEndData->model->lightEnv = &gFE_LightEnv;
    ZERO_QUAD(gFE_LightEnv.directions[0]);
    ZERO_QUAD(gFE_LightEnv.directions[1]);
    ZERO_QUAD(gFE_LightEnv.directions[2]);
    ZERO_QUAD(gFE_LightEnv.unk_30);
    gFE_LightEnv.directions[0].x = FE_SIN(2048.0f);
    gFE_LightEnv.directions[0].y = FE_SIN(2048.0f);
    gFE_LightEnv.directions[0].z = FE_SIN(-2048.0f);
    gFE_LightEnv.directions[0].w = 1.0f;
    gFE_LightEnv.numLights = 1;
    gFE_LightEnv.inWorldSpace = 1;
    SET_VEC4(gFE_LightEnv.colors.row[0], 1.0f, 1.0f, 1.0f, 0.0f);
    ZERO_QUAD(gFE_LightEnv.colors.row[1]);
    ZERO_QUAD(gFE_LightEnv.colors.row[2]);
    SET_VEC4(gFE_LightEnv.colors.row[LIGHT_AMBIENT], 0.4f, 0.4f, 0.4f, 1.0f);
    Mat_SetIdentity(&pFEndData->model->matrix);
    Vec_SetOrigin(&pFEndData->model->matrix.row[3]);
    fov = 1.0471976f;
    Camera_SetFieldOfView(pFEndData->camera[player], 0, fov);
    VM_vSetCurrentViewport(player);
    VM_vSetCurrentViewportAssociatedCamera(pFEndData->camera[player]);
    if (model == 4) {
        FE_SetCarCameraPosition(player, pFEndData->savedNumPlayers, 0);
        FE_MOVE_CAMERA(player, 1, y);
        pFEndData->model->matrix.row[3].w = 0.9f;
        Camera_UpdateTransformInfo(pFEndData->camera[player]);
        gFE_LightEnv.numLights = 2;
        gFE_LightEnv.directions[1].x = -FE_SIN(2048.0f);
        gFE_LightEnv.directions[1].y = -FE_SIN(2048.0f);
        gFE_LightEnv.directions[1].z = -FE_SIN(-2048.0f);
        gFE_LightEnv.directions[1].w = 1.0f;
        SET_VEC4(gFE_LightEnv.colors.row[1], 1.0f, 1.0f, 1.0f, 0.0f);
        SET_VEC3(gFE_LightEnv.colors.row[LIGHT_AMBIENT], 0.5f, 0.5f, 0.5f);
        Object_vAddObjectToDisplayList(pFEndData->model, pFEndData->camera[player]);

        FE_SetCarCameraPosition(player, pFEndData->savedNumPlayers, 2);
        FE_MOVE_CAMERA(player, 1, 0.02f - y);
        pFEndData->model->matrix.row[3].w = 0.9f;
        Camera_UpdateTransformInfo(pFEndData->camera[player]);
        SET_VEC3(gFE_LightEnv.colors.row[0], 0.5f, 0.5f, 0.5f);
        SET_VEC3(gFE_LightEnv.colors.row[1], 0.5f, 0.5f, 0.5f);
        SET_VEC3(gFE_LightEnv.colors.row[LIGHT_AMBIENT], 0.0f, 0.0f, 0.0f);
        Object_vAddObjectToDisplayList(pFEndData->model, pFEndData->camera[player]);
        SET_VEC3(gFE_LightEnv.colors.row[0], 1.0f, 1.0f, 1.0f);
        SET_VEC3(gFE_LightEnv.colors.row[LIGHT_AMBIENT], 0.2f, 0.2f, 0.2f);
        FE_SetCarCameraPosition(player, pFEndData->savedNumPlayers, 0);
        pFEndData->model->matrix.row[3].w = 1.0f;
    } else {
        Vec4 position;
        Mat44 offset;
        Mat44 saved;

        mat44flt_EulerAngles(&pFEndData->model->matrix, 0.0f, 0.0f, 0.0f);
        Vec_AddScaledBy(-1.0f, &position, &pFEndData->model->matrix.row[3], &pFEndData->model->matrix.row[2]);
        if (model == 1 || model == 2 || model == 3) {
            Vec4 target;

            SET_VEC4(target, 0.0f, -0.03f, 0.0f, 1.0f);
            position.y += 0.5f;
            FE_SetCameraPosition(pFEndData->camera[player], &position, 0);
            Camera_LookAtTarget(&position, &target, &pFEndData->camera[player]->world);
            CopyQuad(&pFEndData->camera[player]->world.row[3], &position);
            Camera_UpdateTransformInfo(pFEndData->camera[player]);
        } else {
            FE_SetCameraPosition(pFEndData->camera[player], &position, 0);
            Camera_SetYawPitchRoll(0.0f, 0.0f, 0.0f, pFEndData->camera[player], 1);
        }
        mat44flt_EulerAngles(&pFEndData->model->matrix, yaw, pitch, roll);
        pFEndData->model->matrix.row[3].x = 0.0f;
        pFEndData->model->matrix.row[3].y = 0.0f;
        pFEndData->model->matrix.row[3].z = 0.0f;
        pFEndData->model->matrix.row[3].w = 3.0f * (1.0f / scale);

        Mat_SetIdentity(&offset);
        SET_VEC4(offset.row[3], -256.0f + x, -112.0f * (1.0f / gScrnY_ModScale) + 0.5f * y, 0.0f, 1.0f);
        Mat_Copy(&saved, &pFEndData->camera[player]->worldToScreen);
        Mat_Load(&saved);
        Mat_MulLoaded(&pFEndData->camera[player]->worldToScreen, &offset);
        Object_vAddObjectToDisplayList(pFEndData->model, pFEndData->camera[player]);
        Mat_Copy(&pFEndData->camera[player]->worldToScreen, &saved);
    }
}

void FE_RenderSplineMap(s32 group, s32 track, f32 x, f32 y)
{
    Vec4 position;
    f32 yaw;

    Object_Init(pFEndData->splineMap, Resources_Get(TAG_O3D, track + (group * 2 + 1000))->data, 0);
    pFEndData->splineMap->lightEnv = &gFE_LightEnv;
    ZERO_QUAD(gFE_LightEnv.directions[0]);
    ZERO_QUAD(gFE_LightEnv.directions[1]);
    ZERO_QUAD(gFE_LightEnv.directions[2]);
    ZERO_QUAD(gFE_LightEnv.unk_30);
    gFE_LightEnv.directions[0].x = FE_SIN(2048.0f);
    gFE_LightEnv.directions[0].y = FE_SIN(2048.0f);
    gFE_LightEnv.directions[0].z = FE_SIN(2048.0f);
    gFE_LightEnv.unk_30.w = 1.0f;
    gFE_LightEnv.numLights = 1;
    gFE_LightEnv.inWorldSpace = 1;
    SET_VEC4(gFE_LightEnv.colors.row[0], 1.3f, 1.3f, 1.95f, 1.0f);
    ZERO_QUAD(gFE_LightEnv.colors.row[1]);
    ZERO_QUAD(gFE_LightEnv.colors.row[2]);
    SET_VEC4(gFE_LightEnv.colors.row[LIGHT_AMBIENT], 0.1f, 0.1f, 0.1f, 1.0f);
    Mat_SetIdentity(&pFEndData->splineMap->matrix);
    Vec_SetOrigin(&pFEndData->splineMap->matrix.row[3]);
    VM_vSetCurrentViewport(0);
    VM_vSetCurrentViewportAssociatedCamera(pFEndData->camera[0]);
    CopyQuad(&position, &pFEndData->splineMap->matrix.row[3]);
    position.x += x;
    position.y += 1.35f + 0.00005f * pFEndData->mapDistance + y;
    position.z += -2.3f - 0.0002f * pFEndData->mapDistance;
    FE_SetCameraPosition(pFEndData->camera[0], &position, 0);
    Camera_SetYawPitchRoll(0.0f, 0.5f, 0.0f, pFEndData->camera[0], 1);
    yaw = 0.017453292f * (pFEndData->angle % 360);
    mat44flt_EulerAngles(&pFEndData->splineMap->matrix, yaw, 0.0f, 0.0f);
    pFEndData->splineMap->matrix.row[3].w = 1.18f;
    Object_vAddObjectToDisplayList(pFEndData->splineMap, pFEndData->camera[0]);
    pFEndData->splineMap->matrix.row[3].w = 1.0f;
}

#ifdef VERSION_RELEASE
void FE_RenderCarModel(s32 player, s32 numPlayers, s32 reflection)
{
    s32 count = 1;

    if (player == 0 && gCarsPerViewport > 1) {
        count += gCarsPerViewport - 1;
    }
    while (count) {
        if (!FE_VEHICLE(player)) {
            break;
        }
        if (reflection) {
            FE_SetCarCameraPosition(player, numPlayers, 2);
            if (gCarsPerViewport > 1) {
                VM_vSetCurrentViewport(0);
            } else {
                VM_vSetCurrentViewport(player);
            }
            FE_VEHICLE(player)->assembly->body->flags |= 1;
            Vehicle_Draw(FE_VEHICLE(player));
            FE_VEHICLE(player)->assembly->body->flags |= 1;
            VM_vAddCurrentViewportObjectsToDisplayList();
            FE_SetCarCameraPosition(player, numPlayers, 0);
        } else {
            if (gCarsPerViewport > 1) {
                VM_vSetCurrentViewport(0);
            } else {
                VM_vSetCurrentViewport(player);
            }
            gFE_LightEnv2.directions[0].x = gFE_LightEnv2.directions[0].y = gFE_LightEnv2.directions[0].z = 1.0f;
            Vec_Normalize3(&gFE_LightEnv2.directions[0], &gFE_LightEnv2.directions[0]);
            SET_VEC3(gFE_LightEnv2.colors.row[0], 0.9f, 0.9f, 0.7f);
            gFE_LightEnv2.colors.row[LIGHT_AMBIENT].x = gFE_LightEnv2.colors.row[LIGHT_AMBIENT].y = gFE_LightEnv2.colors.row[LIGHT_AMBIENT].z = 0.35f;
            FE_VEHICLE(player)->car->lighting = &gFE_LightEnv2;
            Vehicle_Draw(FE_VEHICLE(player));
            VM_vAddCurrentViewportObjectsToDisplayList();
        }
        count--;
        player++;
    }
}

static inline void FE_SetLodDistances(VM_Viewport *viewport)
{
    s32 i;
    f32 distance;
    f32 scale;
    f32 load;
    u32 cpu;

    distance = 0.015f * viewport->camera->distance;
    cpu = gCpuLoadMonitoring[19];
    if (cpu > 75) {
        if (cpu > 100) {
            cpu = 100;
        }
        scale = 1.0f - 0.024f * (cpu - 75);
    } else {
        scale = 1.0f;
    }
    load = gTimingOfDMAtoVIF1.load;
    if (load > 0.0f) {
        if (load > 1.0f) {
            load = 1.0f;
        }
        load = 1.0f - 0.6f * load;
        if (load < scale) {
            scale = load;
        }
    }
    distance *= scale;
    viewport->lodDistances[0] = distance;
    viewport->invLodDistance = 1.0f / distance;
    for (i = 1; i < 3; i++) {
        viewport->lodDistances[i] = 2.0f * viewport->lodDistances[i - 1];
    }
}

void FE_RenderTrack(s32 player, s32 numPlayers, s32 start)
{
    VM_Viewport *viewport;
    s32 i;

    if (start) {
        VM_vSetCurrentViewport(player);
        Camera_SelectCamera(pFEndData->camera[player]);
        viewport = &VM_gspCurrentViewportMgr->viewports[player];
        for (i = 0; i < 3; i++) {
            if (pFEndData->slots[i].res) {
                if (pFEndData->slots[i].vehicle == FE_VEHICLE(player)) {
                    Vehicle_PauseSfx(pFEndData->slots[i].vehicle, 0);
                } else {
                    Vehicle_PauseSfx(pFEndData->slots[i].vehicle, 1);
                }
            }
        }
        FE_SetLodDistances(VM_gspCurrentViewportMgr->spCurrent);
        gCurrentGlowDefsThisFrame = &gGlowDefsThisFrame;
        gCurrentGlowDefsThisFrame->count = 0;
        Camera_SetupTransformation(pFEndData->camera[player], NULL);
        DL_vSetCurrentDisplayList(0);
        DL_vSetCurrentDisplayListOffset(VM_gspCurrentViewportMgr->spCurrent->displayListOffset);
        FE_SetGenericViewportStates(pFEndData->camera[player]);
        DL_vSetCurrentDisplayList(0);
        DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
        FE_SetViewportScissor(viewport->camera);
        DS_vAddChangingStates();
        DS_FlushStates();
        FO_vSetCurrentViewportFromCamera(viewport->camera);
        PR_vSetCurrentViewportFromCamera(viewport->camera);
    } else {
        viewport = &VM_gspCurrentViewportMgr->viewports[player];
        FE_SetCarCameraPosition(player, numPlayers, 2);
        VM_vSetCurrentViewport(player);
        Sfx_RenderAllEffects(viewport);
        Sfx_RenderAllEffectsAfterRoadLayers(viewport);
        FE_SetCarCameraPosition(player, numPlayers, 0);
        Sfx_RenderAllEffects(viewport);
        Sfx_RenderAllEffectsAfterRoadLayers(viewport);
        TrkInfo_DisplayPanorama(viewport, viewport->camera);
        TK_vAddVisibleTrackToDisplayList(&viewport->visibility, viewport->camera, VM_gspCurrentViewportMgr->trackObject);
        LT_SetCurrentViewport(player);
        LT_spCurrentLightTrailMgr_g->current->first = NULL;
        TrkInfo_DrawLightGlows(&viewport->visibility);
        LT_vManageAllLightTrails(viewport->camera, gSimuTickLastFrameDuration);
        LT_SetCurrentViewport(player);
        LT_vRenderAllLightTrails(viewport->camera);
        ColGlow_RenderAllGlowInCurrentList(viewport);
        gCurrentGlowDefsThisFrame->count = 0;
        SF_vUpdateSunFlare();
        SF_vAddSunFlareToDisplayList();
    }
}
#else
void FE_RenderCarModel(s32 player, s32 numPlayers, s32 reflection)
{
    s32 count = 1;

    if (gDisplayMask & 4) {
        if (player == 0 && gCarsPerViewport > 1) {
            count += gCarsPerViewport - 1;
        }
        while (count) {
            if (!FE_VEHICLE(player)) {
                break;
            }
            if (reflection) {
                FE_SetCarCameraPosition(player, numPlayers, 2);
                if (gCarsPerViewport > 1) {
                    VM_vSetCurrentViewport(0);
                } else {
                    VM_vSetCurrentViewport(player);
                }
                FE_VEHICLE(player)->assembly->body->flags |= 1;
                Vehicle_Draw(FE_VEHICLE(player));
                FE_VEHICLE(player)->assembly->body->flags |= 1;
                VM_vAddCurrentViewportObjectsToDisplayList();
                FE_SetCarCameraPosition(player, numPlayers, 0);
            } else {
                if (gCarsPerViewport > 1) {
                    VM_vSetCurrentViewport(0);
                } else {
                    VM_vSetCurrentViewport(player);
                }
                gFE_LightEnv2.directions[0].x = gFE_LightEnv2.directions[0].y = gFE_LightEnv2.directions[0].z = 1.0f;
                Vec_Normalize3(&gFE_LightEnv2.directions[0], &gFE_LightEnv2.directions[0]);
                SET_VEC3(gFE_LightEnv2.colors.row[0], 0.9f, 0.9f, 0.7f);
                gFE_LightEnv2.colors.row[LIGHT_AMBIENT].x = gFE_LightEnv2.colors.row[LIGHT_AMBIENT].y = gFE_LightEnv2.colors.row[LIGHT_AMBIENT].z = 0.35f;
                FE_VEHICLE(player)->car->lighting = &gFE_LightEnv2;
                Vehicle_Draw(FE_VEHICLE(player));
                VM_vAddCurrentViewportObjectsToDisplayList();
            }
            count--;
            player++;
        }
    }
}

void FE_RenderTrack(s32 player, s32 numPlayers, s32 start)
{
    VM_Viewport *viewport;
    s32 i;

    if (start) {
        s32 j;
        VM_Viewport *current;
        f32 distance;

        VM_vSetCurrentViewport(player);
        Camera_SelectCamera(pFEndData->camera[player]);
        viewport = &VM_gspCurrentViewportMgr->viewports[player];
        for (i = 0; i < 3; i++) {
            if (pFEndData->slots[i].res) {
                if (pFEndData->slots[i].vehicle == FE_VEHICLE(player)) {
                    Vehicle_PauseSfx(pFEndData->slots[i].vehicle, 0);
                } else {
                    Vehicle_PauseSfx(pFEndData->slots[i].vehicle, 1);
                }
            }
        }
        current = VM_gspCurrentViewportMgr->spCurrent;
        distance = 0.015f * current->camera->distance;
        current->lodDistances[0] = distance;
        current->invLodDistance = 1.0f / distance;
        for (j = 1; j < 3; j++) {
            current->lodDistances[j] = 2.0f * current->lodDistances[j - 1];
        }
        gCurrentGlowDefsThisFrame = &gGlowDefsThisFrame;
        gCurrentGlowDefsThisFrame->count = 0;
        Camera_SetupTransformation(pFEndData->camera[player], NULL);
        DL_vSetCurrentDisplayList(0);
        DL_vSetCurrentDisplayListOffset(VM_gspCurrentViewportMgr->spCurrent->displayListOffset);
        FE_SetGenericViewportStates(pFEndData->camera[player]);
        DL_vSetCurrentDisplayList(0);
        DL_vSetDisplayListPosition(DL_FIRST, 0.0f);
        FE_SetViewportScissor(viewport->camera);
        DS_vAddChangingStates();
        DS_FlushStates();
        FO_vSetCurrentViewportFromCamera(viewport->camera);
        PR_vSetCurrentViewportFromCamera(viewport->camera);
    } else {
        viewport = &VM_gspCurrentViewportMgr->viewports[player];
        if (gDisplayMask & 8) {
            FE_SetCarCameraPosition(player, numPlayers, 2);
            VM_vSetCurrentViewport(player);
            if (gDisplayMask & 8) {
                Sfx_RenderAllEffects(viewport);
                Sfx_RenderAllEffectsAfterRoadLayers(viewport);
            }
            FE_SetCarCameraPosition(player, numPlayers, 0);
            if (gDisplayMask & 8) {
                Sfx_RenderAllEffects(viewport);
                Sfx_RenderAllEffectsAfterRoadLayers(viewport);
            }
        }
        if (gDisplayMask & 1) {
            TrkInfo_DisplayPanorama(viewport, viewport->camera);
        }
        if (gDisplayMask & 2) {
            TK_vAddVisibleTrackToDisplayList(&viewport->visibility, viewport->camera, VM_gspCurrentViewportMgr->trackObject);
        }
        if (gDisplayMask & 0x20) {
            LT_SetCurrentViewport(player);
            LT_spCurrentLightTrailMgr_g->current->first = NULL;
            TrkInfo_DrawLightGlows(&viewport->visibility);
            LT_vManageAllLightTrails(viewport->camera, gSimuTickLastFrameDuration);
        }
        LT_SetCurrentViewport(player);
        LT_vRenderAllLightTrails(viewport->camera);
        ColGlow_RenderAllGlowInCurrentList(viewport);
        gCurrentGlowDefsThisFrame->count = 0;
        SF_vUpdateSunFlare();
        if (gDisplayMask & 0x10) {
            SF_vAddSunFlareToDisplayList();
        }
    }
}
#endif

GLOBAL(u8 gCarsPerViewport[0x4]);
GLOBAL(u8 gCameraCircleRate[0x4]);
GLOBAL(u8 gvec4flt_1pCarFocus[0x10]);
GLOBAL(u8 gvec4flt_2pCarFocus1[0x10]);
GLOBAL(u8 gvec4flt_2pCarFocus2[0x10]);
GLOBAL(u8 gDropCar[0x1]);
GLOBAL(u8 gDefaultCameraYaw[0x4]);
GLOBAL(FE_VehicleState gVehicleControl[2]);
GLOBAL(u8 gCameraBehavior[0x18]);
GLOBAL(LightingEnv gFE_LightEnv2);
GLOBAL(LightingEnv gFE_LightEnv);
