/*
 * This file controls all the special effects of a race. It starts, updates, draws and stops
 * the effect modules, such as particles, lightning, shockwaves and the twister. It also draws
 * the effects of each car, for example the turbo flames and the glow around the tires. Other
 * functions make the effects of power-up objects, frozen objects and water splashes.
 */

#include "types.h"

#include "lldisst.h"
#include "lllist.h"
#include "lltexgrp.h"
#include "ucolglow.h"
#include "umath.h"
#include "umisc.h"
#include "uparticl.h"
#include "uphyobj.h"
#include "upowerup.h"
#include "usurface.h"
#include "uactcar.h"
#include "uvehicle.h"
#include "utwister.h"
#include "uviewprt.h"
#include "vu0extra.h"
#include "vu0cross.h"
#include "ucamera.h"
#include "urace.h"
#include "ufrag.h"

void ParticleSystem_InitTextures(TX_TextureGroup *group);

#define SFXSurface_UPDATE_SCALE(surface)                                             \
    {                                                                                \
        Vec_Scale3To(&(surface)->unitSize, &(surface)->size, (surface)->radius);     \
        (surface)->invSize.x = 1.0f / (surface)->size.x;                             \
        (surface)->invSize.y = 1.0f / (surface)->size.y;                             \
        (surface)->invSize.z = 1.0f / (surface)->size.z;                             \
        (surface)->invSize.w = 1.0f;                                                 \
    }

typedef struct {
    ParticleSystem *system;
    f32             timer;
    void           *lightning;
    u8              unk_0C[4];
    Mat44           matrix;
} StormCloud;

extern SFXSurface     *gpTireGlow;
extern SFXSurface     *gpPowerupGlow;
extern CarActor       *gCarList[8];
extern s32             gNumCarsInRace;
extern s32             gNumPlayers;
extern s32             gNumPlayerView;
extern u8              gSplitScreen;
extern u8              gDrawingBackView[2];
extern u8              gDrawingMirror[2];
extern CameraTarget    gCameraTarget[];

void  SFXSurface_Render(void *surface);
void  SFXSurface_SimulateAll(f32 dt);
void  SFXUtil_GifPacket_Start(void);
void  SFXUtil_GifPacket_End(void);
void  SFXUtil_SetAlphaMode(void);
void  SFXUtil_SetPrimitiveMode(void);
void  ParticleSystem_Render(ParticleSystem *system, VM_Viewport *viewport, s32 options);
void  ParticleSystem_RenderAll(VM_Viewport *viewport);
void  SkidMark_InitModule(void);
void  SkidMark_CloseModule(void);
void  SkidMark_SimulateAll(f32 dt);
void  PyroTrail_InitModule(void);
void  PyroTrail_CloseModule(void);
void  PyroTrail_UpdateAll(f32 dt);
void  PyroTrail_RenderAll(void);
void  Shockwave_InitModule(void);
void  Shockwave_CloseModule(void);
void  Shockwave_SimulateAll(f32 dt);
void  Shockwave_RenderAll(void);
void  Lightning_InitModule(void);
void  Lightning_CloseModule(void);
void  Lightning_SimulateAll(f32 dt);
void  Lightning_RenderAll(void);
void  Lightning_Strike(void *system, Vec4 *from, Vec4 *to);
void  Thief_InitModule(void);
void  Thief_CloseModule(void);
void  Thief_SimulateAll(f32 dt);
void  Thief_RenderAll(void);
void  InvincibleSFX_InitModule(void);
void  InvincibleSFX_CloseModule(void);
void  InvincibleSFX_SimulateAll(f32 dt);
void  InvincibleSFX_RenderAll(void);
void  SFXGlow_InitModule(void);
void  SFXGlow_CloseModule(void);
void  SFXGlow_SimulateAll(f32 dt);
void  SFXGlow_RenderAll(void);
void  PhysicsTest_InitModule(void);
void  PhysicsTest_CleanupModule(void);
void  PhysicsTest_Simulate(f32 dt);
void  PhysicsTest_Draw(void);
void  PhysicsInterface_DrawAllFloatBars(void);

#ifdef __MWERKS__
static inline void Mat_CopyAxes(void *d, const void *s)
{
    asm {
        .set noreorder
        lq $8, 0(s)
        lq $9, 0x10(s)
        sq $8, 0(d)
        lq $8, 0x20(s)
        sq $9, 0x10(d)
        sq $8, 0x20(d)
        .set reorder
    }
}
#else
static inline void Mat_CopyAxes(void *d, const void *s)
{
    Vec4 *to = d;
    const Vec4 *from = s;

    to[0] = from[0];
    to[1] = from[1];
    to[2] = from[2];
}
#endif

extern TerrainEffect gTerrainData[TERRAIN_EFFECTS];

s32 Sfx_GetScrapeParticleID(u32 surface)
{
    switch (surface) {
    case 0:
    case 1:
    case 2:
    case 13:
    case 14:
    case 16:
        return -1;
    case 3:
    case 4:
        return 0x1C;
    case 5:
    case 9:
    case 10:
    case 11:
        return gTerrainData[surface].particleKind;
    case 17:
    case 18:
    case 19:
    default:
        return -2;
    }
}

void Sfx_InitTextures(void)
{
    ParticleSystem_InitTextures(TG_spGetTextureGroup(0));
}

#ifdef VERSION_RELEASE
void Sfx_RenderAllEffectsAfterRoadLayers(VM_Viewport *viewport)
{
    s32 i;
    s32 j;
    Vehicle *vehicle;
    s32 camera;
    CarActor *car;
    s32 type;
    s32 noise;
    u32 color;
    f32 grow;
    f32 radius;
    f32 inner;
    f32 outer;
    f32 size;
    f32 innerSize;
    f32 outerSize;
    f32 starSize;
    f32 offset;
    Vec4 world;
    Vec4 local;
    Vec4 shift;

    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    ParticleSystem_RenderAll(viewport);

    for (i = 0; i < gNumCarsInRace; i++) {
        vehicle = (Vehicle *)gCarList[i]->vehicle;
        if (vehicle->powerups & VEHICLE_PLAYER) {
            car = vehicle->car;
            if (gNumPlayers == 2 && car->driver->number == VM_GetCurrentIndex()) {
                if (gDrawingBackView[car->driver->number] || gDrawingMirror[car->driver->number]) {
                    continue;
                }
            }
            if (gNumPlayers == 1) {
                if (gDrawingBackView[car->driver->number] || gDrawingMirror[VM_GetCurrentIndex()]) {
                    continue;
                }
            }
            if (!AICamera_DrawCar(car->driver->number, car->vehicle)) {
                if (car->driver->number != VM_GetCurrentIndex()) {
                } else {
                    continue;
                }
            }
        } else {
            camera = -1;
            for (j = 0; j < gNumPlayerView; j++) {
                if (gCameraTarget[AICamera_GetAICamera(j)->target].vehicle == vehicle) {
                    camera = j;
                    break;
                }
            }
            if (camera >= 0 && !AICamera_DrawCar(camera, vehicle)) {
                if (camera == VM_GetCurrentIndex()) {
                    continue;
                }
            }
        }

        if (!(vehicle->powerups & VEHICLE_DRAWN)) {
            continue;
        }

        for (j = 0; j < vehicle->numExhausts; j++) {
            if (vehicle->exhausts[j].effects[1]) {
                ParticleSystem_Render(vehicle->exhausts[j].effects[1], viewport, 1);
            }
            if (vehicle->exhausts[j].effects[0]) {
                ParticleSystem_Render(vehicle->exhausts[j].effects[0], viewport, 1);
            }
        }

        if (vehicle->invincible) {
            InvincibleSFX_Render(vehicle->invincible);
        }

        if (vehicle->turboTimer > 1.5f) {
            grow = 2.0f * (vehicle->turboTimer - 1.5f);
            color = (u32)(64.0f * grow) << 24 | 0x7F7F7F;
            radius = 1.5f * vehicle->collision->radius - vehicle->collision->radius * grow;
            inner = radius - 0.015625f;
            ColGlow_AddPacked(&vehicle->body->matrix.row[3], 0, color, inner, radius, 3, 0.0f, 0);
            outer = 0.015625f + radius;
            ColGlow_AddPacked(&vehicle->body->matrix.row[3], color, 0, radius, outer, 3, 0.0f, 0);
        }

        if (vehicle->powerups & VEHICLE_POWERUP_TURBO) {
            type = gCarSetup.cars[vehicle->car->selection].carType;
            if (type == CAR_TYPE_REDNECK_ROCKET || type == CAR_TYPE_LAND_SHARK) {
                size = 0.125f;
                innerSize = 0.075f;
                outerSize = 0.1f;
                starSize = 0.25f;
                offset = 0.03125f;
            } else if (vehicle->control.engine.type == 1) {
                size = 0.375f;
                innerSize = 0.15f;
                outerSize = 0.2f;
                starSize = 0.5f;
                offset = 0.109375f;
            } else {
                size = 0.125f;
                innerSize = 0.0375f;
                outerSize = 0.05f;
                starSize = 0.125f;
                offset = 0.015625f;
            }
            for (j = 0; j < vehicle->numExhausts; j++) {
                Vec_AddScaled(&local, &vehicle->exhausts[j].direction, &vehicle->exhausts[j].position, offset);
                if (vehicle->exhausts[j].hotSpot > 1) {
                    Mat_Load(&vehicle->assembly->body->matrix);
                    Vec_TransformLoaded(&world, &local);
                } else {
                    Mat_Load(&vehicle->assembly->exhaust.matrix);
                    Vec_TransformLoaded(&world, &local);
                }
                noise = Misc_Rand2() & 0x2F000000;
                if (vehicle->powerups & VEHICLE_TURBO_PUSH) {
                    ColGlow_AddPacked(&world, 0xDF60607F, 0, 0.0f, size, 1, 0.0f, 0);
                } else {
                    ColGlow_AddPacked(&world, 0x7F60607F, 0, 0.0f, size, 1, 0.0f, 0);
                }
                ColGlow_AddPacked(&world, noise + 0x60607F, 0, innerSize, outerSize, 1, 0.0f, 0);
                ColGlow_AddPacked(&world, 0x7F60607F, 0, 0.0f, starSize, 4, PI / 2.0f, 0);
            }
        }

        if (vehicle->tireOffset != 0.0f) {
            gpTireGlow->color.w = vehicle->tireOffset / 0.03125f / 2.0f;
            gpTireGlow->radius = 1.2f * vehicle->suspension.wheelRadius.z;
            CopyQuad(&gpTireGlow->matrix.row[1], &vehicle->suspension.worldWheels[2].row[0]);
            CopyQuadTo(&vehicle->suspension.worldWheels[2].row[1], &gpTireGlow->matrix.row[0]);
            CopyQuad(&gpTireGlow->matrix.row[2], &vehicle->suspension.worldWheels[2].row[2]);
            CopyQuad(&gpTireGlow->matrix.row[3], &vehicle->suspension.worldWheels[2].row[3]);
            SFXSurface_UPDATE_SCALE(gpTireGlow);
            SFXSurface_Render(gpTireGlow);
            gpTireGlow->radius = 1.2f * vehicle->suspension.wheelRadius.w;
            CopyQuad(&gpTireGlow->matrix.row[1], &vehicle->suspension.worldWheels[3].row[0]);
            CopyQuadTo(&vehicle->suspension.worldWheels[3].row[1], &gpTireGlow->matrix.row[0]);
            CopyQuad(&gpTireGlow->matrix.row[2], &vehicle->suspension.worldWheels[3].row[2]);
            CopyQuad(&gpTireGlow->matrix.row[3], &vehicle->suspension.worldWheels[3].row[3]);
            SFXSurface_UPDATE_SCALE(gpTireGlow);
            SFXSurface_Render(gpTireGlow);
        }

        if (vehicle->surfaceScale != 0.0f && vehicle->surface) {
            if (vehicle->surfaceScale == 1.0f) {
                vehicle->surface->color.w = 0.5f;
            } else {
                vehicle->surface->color.w = vehicle->surfaceScale / 2.0f;
            }
            CopyQuadTo(&vehicle->body->matrix.row[1], &vehicle->surface->matrix.row[1]);
            vehicle->surface->unitSize.y = vehicle->surfaceScale;
            SFXSurface_UPDATE_SCALE(vehicle->surface);
            CopyQuad(&vehicle->surface->matrix.row[0], &vehicle->body->matrix.row[0]);
            CopyQuadTo(&vehicle->body->matrix.row[2], &vehicle->surface->matrix.row[2]);
            CopyQuadTo(&vehicle->body->matrix.row[3], &vehicle->surface->matrix.row[3]);
            Vec_Scale(&shift, &vehicle->body->matrix.row[2], vehicle->suspension.wheels[0].row[3].z);
            Vec_Add(&vehicle->surface->matrix.row[3], &shift, &vehicle->surface->matrix.row[3]);
            SFXSurface_Render(vehicle->surface);
        }
    }
}

void Sfx_RenderAllEffects(VM_Viewport *viewport)
{
    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    SFXUtil_GifPacket_Start();
    SFXUtil_SetAlphaMode();
    SFXUtil_SetPrimitiveMode();
    SFXUtil_GifPacket_End();
    if (gpTwister) {
        Twister_Render(gpTwister);
    }
    PhysicsTest_Draw();
    PhysicsInterface_DrawAllFloatBars();
    Shockwave_RenderAll();
    Lightning_RenderAll();
    Thief_RenderAll();
    PyroTrail_RenderAll();
    SFXSurface_RenderAll();
    Frag_RenderAll();
    InvincibleSFX_RenderAll();
    SFXGlow_RenderAll();

    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}
#else
void Sfx_RenderAllEffectsAfterRoadLayers(VM_Viewport *viewport)
{
    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    ParticleSystem_RenderAll(viewport);
}

void Sfx_RenderAllEffects(VM_Viewport *viewport)
{
    s32 i;
    s32 j;
    Vehicle *vehicle;
    s32 camera;
    CarActor *car;
    s32 type;
    s32 noise;
    u32 color;
    f32 grow;
    f32 radius;
    f32 inner;
    f32 outer;
    f32 size;
    f32 innerSize;
    f32 outerSize;
    f32 starSize;
    f32 offset;
    Vec4 world;
    Vec4 local;
    Vec4 shift;

    DL_vSetCurrentDisplayList(VM_gspCurrentViewportMgr->numDisplayLists - 1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    SFXUtil_GifPacket_Start();
    SFXUtil_SetAlphaMode();
    SFXUtil_SetPrimitiveMode();
    SFXUtil_GifPacket_End();
    if (gpTwister) {
        Twister_Render(gpTwister);
    }
    PhysicsTest_Draw();
    PhysicsInterface_DrawAllFloatBars();
    Shockwave_RenderAll();
    Lightning_RenderAll();
    Thief_RenderAll();
    PyroTrail_RenderAll();
    SFXSurface_RenderAll();
    Frag_RenderAll();
    InvincibleSFX_RenderAll();
    SFXGlow_RenderAll();

    for (i = 0; i < gNumCarsInRace; i++) {
        vehicle = (Vehicle *)gCarList[i]->vehicle;
        if (vehicle->powerups & VEHICLE_PLAYER) {
            car = vehicle->car;
            if (gNumPlayers == 2 && car->driver->number == VM_GetCurrentIndex()) {
                if (gDrawingBackView[car->driver->number] || gDrawingMirror[car->driver->number]) {
                    continue;
                }
            }
            if (gNumPlayers == 1) {
                if (gDrawingBackView[car->driver->number] || gDrawingMirror[VM_GetCurrentIndex()]) {
                    continue;
                }
            }
            if (!AICamera_DrawCar(car->driver->number, car->vehicle)) {
                if (car->driver->number != VM_GetCurrentIndex()) {
                } else {
                    continue;
                }
            }
        } else {
            camera = -1;
            for (j = 0; j < gNumPlayerView; j++) {
                if (gCameraTarget[AICamera_GetAICamera(j)->target].vehicle == vehicle) {
                    camera = j;
                    break;
                }
            }
            if (camera >= 0 && !AICamera_DrawCar(camera, vehicle)) {
                if (camera == VM_GetCurrentIndex()) {
                    continue;
                }
            }
        }

        for (j = 0; j < vehicle->numExhausts; j++) {
            if (vehicle->exhausts[j].effects[1]) {
                ParticleSystem_Render(vehicle->exhausts[j].effects[1], viewport, 1);
            }
            if (vehicle->exhausts[j].effects[0]) {
                ParticleSystem_Render(vehicle->exhausts[j].effects[0], viewport, 1);
            }
        }

        if (vehicle->powerups & VEHICLE_STUNT) {
            ColGlow_AddPacked(&vehicle->body->matrix.row[3], 0xC000407F, 0, 0.0f, 2.0f * vehicle->collision->radius, 4,
                              PI / 2.0f + (vehicle->rollAngle + vehicle->pitchAngle), 0);
        }

        if (vehicle->turboTimer > 1.5f) {
            grow = 2.0f * (vehicle->turboTimer - 1.5f);
            color = (u32)(64.0f * grow) << 24 | 0x7F7F7F;
            radius = 1.5f * vehicle->collision->radius - vehicle->collision->radius * grow;
            inner = radius - 0.015625f;
            ColGlow_AddPacked(&vehicle->body->matrix.row[3], 0, color, inner, radius, 3, 0.0f, 0);
            outer = 0.015625f + radius;
            ColGlow_AddPacked(&vehicle->body->matrix.row[3], color, 0, radius, outer, 3, 0.0f, 0);
        }

        if (vehicle->powerups & VEHICLE_POWERUP_TURBO) {
            type = gCarSetup.cars[vehicle->car->selection].carType;
            if (type == CAR_TYPE_REDNECK_ROCKET || type == CAR_TYPE_LAND_SHARK) {
                size = 0.125f;
                innerSize = 0.075f;
                outerSize = 0.1f;
                starSize = 0.25f;
                offset = 0.03125f;
            } else if (vehicle->control.engine.type == 1) {
                size = 0.375f;
                innerSize = 0.15f;
                outerSize = 0.2f;
                starSize = 0.5f;
                offset = 0.109375f;
            } else {
                size = 0.125f;
                innerSize = 0.0375f;
                outerSize = 0.05f;
                starSize = 0.125f;
                offset = 0.015625f;
            }
            for (j = 0; j < vehicle->numExhausts; j++) {
                Vec_AddScaled(&local, &vehicle->exhausts[j].direction, &vehicle->exhausts[j].position, offset);
                if (vehicle->exhausts[j].hotSpot > 1) {
                    Mat_Load(&vehicle->assembly->body->matrix);
                    Vec_TransformLoaded(&world, &local);
                } else {
                    Mat_Load(&vehicle->assembly->exhaust.matrix);
                    Vec_TransformLoaded(&world, &local);
                }
                noise = Misc_Rand2() & 0x2F000000;
                if (vehicle->powerups & VEHICLE_TURBO_PUSH) {
                    ColGlow_AddPacked(&world, 0xDF60607F, 0, 0.0f, size, 1, 0.0f, 0);
                } else {
                    ColGlow_AddPacked(&world, 0x7F60607F, 0, 0.0f, size, 1, 0.0f, 0);
                }
                ColGlow_AddPacked(&world, noise + 0x60607F, 0, innerSize, outerSize, 1, 0.0f, 0);
                ColGlow_AddPacked(&world, 0x7F60607F, 0, 0.0f, starSize, 4, PI / 2.0f, 0);
            }
        }

        if (vehicle->tireOffset != 0.0f) {
            gpTireGlow->color.w = vehicle->tireOffset / 0.03125f / 2.0f;
            gpTireGlow->radius = 1.2f * vehicle->suspension.wheelRadius.z;
            CopyQuad(&gpTireGlow->matrix.row[1], &vehicle->suspension.worldWheels[2].row[0]);
            CopyQuadTo(&vehicle->suspension.worldWheels[2].row[1], &gpTireGlow->matrix.row[0]);
            CopyQuad(&gpTireGlow->matrix.row[2], &vehicle->suspension.worldWheels[2].row[2]);
            CopyQuad(&gpTireGlow->matrix.row[3], &vehicle->suspension.worldWheels[2].row[3]);
            SFXSurface_UPDATE_SCALE(gpTireGlow);
            SFXSurface_Render(gpTireGlow);
            gpTireGlow->radius = 1.2f * vehicle->suspension.wheelRadius.w;
            CopyQuad(&gpTireGlow->matrix.row[1], &vehicle->suspension.worldWheels[3].row[0]);
            CopyQuadTo(&vehicle->suspension.worldWheels[3].row[1], &gpTireGlow->matrix.row[0]);
            CopyQuad(&gpTireGlow->matrix.row[2], &vehicle->suspension.worldWheels[3].row[2]);
            CopyQuad(&gpTireGlow->matrix.row[3], &vehicle->suspension.worldWheels[3].row[3]);
            SFXSurface_UPDATE_SCALE(gpTireGlow);
            SFXSurface_Render(gpTireGlow);
        }

        if (vehicle->surfaceScale != 0.0f && vehicle->surface) {
            if (vehicle->surfaceScale == 1.0f) {
                vehicle->surface->color.w = 0.5f;
            } else {
                vehicle->surface->color.w = vehicle->surfaceScale / 2.0f;
            }
            CopyQuadTo(&vehicle->body->matrix.row[1], &vehicle->surface->matrix.row[1]);
            vehicle->surface->unitSize.y = vehicle->surfaceScale;
            SFXSurface_UPDATE_SCALE(vehicle->surface);
            CopyQuad(&vehicle->surface->matrix.row[0], &vehicle->body->matrix.row[0]);
            CopyQuadTo(&vehicle->body->matrix.row[2], &vehicle->surface->matrix.row[2]);
            CopyQuadTo(&vehicle->body->matrix.row[3], &vehicle->surface->matrix.row[3]);
            Vec_Scale(&shift, &vehicle->body->matrix.row[2], vehicle->suspension.wheels[0].row[3].z);
            Vec_Add(&vehicle->surface->matrix.row[3], &shift, &vehicle->surface->matrix.row[3]);
            SFXSurface_Render(vehicle->surface);
        }
    }

    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}
#endif

void Sfx_SimulateAllEffects(f32 dt)
{
    SkidMark_SimulateAll(dt);
    ParticleSystem_UpdateAll(dt);
    PyroTrail_UpdateAll(dt);
    if (gpTwister) {
        Twister_Update(gpTwister, dt);
    }
    Shockwave_SimulateAll(dt);
    Lightning_SimulateAll(dt);
    Thief_SimulateAll(dt);
    SFXSurface_SimulateAll(dt);
    Frag_SimulateAll(dt);
    InvincibleSFX_SimulateAll(dt);
    SFXGlow_SimulateAll(dt);
    PhysicsTest_Simulate(dt);
}

void Sfx_InitModule(void)
{
    SFXSurfaceInit init;

    Twister_InitModule();
    SkidMark_InitModule();
    ParticleSystem_InitModule();
    PyroTrail_InitModule();
    Lightning_InitModule();
    Thief_InitModule();
    Frag_InitModule();
    Shockwave_InitModule();
    InvincibleSFX_InitModule();
    SFXGlow_InitModule();
    PhysicsTest_InitModule();
    init.radiusFunc = SFXSurface_ConstantRadiusFunction;
    init.radius = 0.1875f;
    init.yawMin = 0.0f;
    init.yawMax = PI;
    init.pitchMin = 0.0f;
    init.pitchMax = 2.0f * PI;
    init.columns = 10;
    init.rows = 19;
    init.color.x = 0.992f;
    init.color.y = 0.81f;
    init.color.z = 0.0f;
    init.color.w = 0.1f;
    init.sideScale = 0.0f;
    init.endScale = 1.0f;
    init.unk_54 = 2;
    init.unk_58 = -1;
    init.flags = SURFACE_COLORED;
    gpPowerupGlow = SFXSurface_Create(&init);
}

void Sfx_CloseModule(void)
{
    if (gpPowerupGlow) {
        SFXSurface_Destroy(gpPowerupGlow);
        gpPowerupGlow = NULL;
    }
    SFXGlow_CloseModule();
    InvincibleSFX_CloseModule();
    PyroTrail_CloseModule();
    ParticleSystem_InitModule();
    SkidMark_CloseModule();
    if (gpTwister) {
        Twister_Destroy(gpTwister);
    }
    Shockwave_CloseModule();
    Frag_CloseModule();
    Thief_CloseModule();
    Lightning_CloseModule();
    Twister_CloseModule();
    PhysicsTest_CleanupModule();
}

void SFX_SimulatePowerup(PowerUpActor *self, f32 dt)
{
    if (self->invincibleOn && self->invincible) {
        InvincibleSFX_Simulate(self->invincible, dt);
    }
    self->invincibleOn = 0;
}

void SFX_RenderPowerup(PowerUpActor *self)
{
    f32 *size = &self->glowSize;

    ColGlow_AddSorted(&self->center, 0, 0x60FFA8A8, 0.0f, *size, 2, 0.0f, 0);
    ColGlow_AddSorted(&self->center, 0, 0x60FFA8A8, *size + 0.1f * *size, *size, 2,
                      0.0f, 0);
    ColGlow_AddSorted(&self->center, 0, 0x80FFB8B8, 3.0f * *size, 0.0f, 4, PI / 2.0f, 0);
    if (self->invincible) {
        InvincibleSFX_Render(self->invincible);
    }
    self->invincibleOn = 1;
}

void SFX_InitPowerup(PowerUpActor *self)
{
#ifdef VERSION_RELEASE
    f32 baseRadius;
    f32 radius;

#endif
#ifdef VERSION_RELEASE
    if (self->base.model) {
        baseRadius = self->base.radius;
        radius = self->radius;
        if (baseRadius > radius) {
            radius = baseRadius;
        }
        self->glowSize = 0.9f * radius;
    } else {
        self->glowSize = self->radius;
    }
#else
    self->glowSize = self->radius;
#endif
    self->unk_FC = 0;
    self->unk_100 = 0.1f;
    self->invincibleOn = 0;
    self->invincible = NULL;
}

void SFX_CleanupPowerup(PowerUpActor *self)
{
    if (self->invincible) {
        InvincibleSFX_Destroy(self->invincible);
        self->invincible = NULL;
    }
}

ParticleSystem *SFX_CreateFreeze(Mat44 *matrix)
{
    ParticleSystemInit init;

    init.type = PARTICLE_TYPE_SIMPLE;
    init.dampSpin = 0;
    init.flags = PARTICLE_EMIT_WORLD;
    init.maxParticles = 51;
    init.period = 0.0332f;
    init.kind = 0x26;
    init.speedMin = 0.3125f;
    init.speedMax = 0.625f;
    init.radiusMin = 0.0f;
    init.radiusMax = 0.3125f + init.speedMax * init.period;
    init.coneMin = 0.0f;
    init.coneMax = PI;
    init.angleX = 0.0f;
    init.angleY = 0.0f;
    init.angleZ = 0.0f;
    init.turnSpeed = 0.0f;
    init.parent = matrix;
    init.velocity = NULL;
    init.angularVelocity = NULL;
    init.poly = NULL;
    init.burst = 2;
    init.models = NULL;
    init.unk_50 = 1.25f;
    Vec_SetOrigin(&init.position);
    return ParticleSystem_AddParticleSystem(&init);
}

void SFX_SimulateStormCloud(StormCloud *cloud, Vehicle *vehicle, f32 dt)
{
    Vec4 from;
    Vec4 to;

    if (vehicle) {
        if (cloud->system) {
            if (AbsFloat(vehicle->body->matrix.row[2].y) < 0.9f) {
                cloud->system->matrix.row[2].x = vehicle->body->matrix.row[2].x;
                cloud->system->matrix.row[2].z = vehicle->body->matrix.row[2].z;
                cloud->system->matrix.row[2].y = 0.0f;
                cloud->system->matrix.row[2].w = 0.0f;
                Vec_Normalize(&cloud->system->matrix.row[2], &cloud->system->matrix.row[2]);
                Vec_CrossInto(&cloud->system->matrix.row[1], &cloud->system->matrix.row[2], &cloud->system->matrix.row[0]);
            }
            Mat_CopyAxes(&cloud->matrix, &cloud->system->matrix);
        } else {
            Mat_SetIdentity(&cloud->matrix);
        }
        CopyQuad(&cloud->matrix.row[3], &vehicle->body->matrix.row[3]);
        cloud->timer -= dt;
        if (cloud->timer <= 0.0f) {
            cloud->timer = 0.5f + 2.0f * Misc_RandFloat();
            vehicle->powerups |= 0x200;
            if (cloud->lightning) {
                Vec_SetOrigin(&from);
                Vec_SetOrigin(&to);
                Lightning_Strike(cloud->lightning, &from, &to);
            }
        }
    }
}

void SFX_WaterSplash(PhysicalObject *object)
{
    ParticleSystem *system;
    ParticleSystemInit init;
    Vec4 velocity;

    init.coneMin = PI / 4.0f;
    init.coneMax = PI;
    init.speedMin = 0.25f * object->body->speed;
    init.speedMax = 0.5f * object->body->speed;
    init.radiusMin = 0.0f;
    init.radiusMax = 0.03125f;
    init.angleX = 0.0f;
    init.angleY = 0.0f;
    init.angleZ = 0.0f;
    init.turnSpeed = 0.0f;
    init.spinX = 0.0f;
    init.spinY = 0.0f;
    init.spinZ = 0.0f;
    init.parent = NULL;
    init.velocity = NULL;
    init.angularVelocity = NULL;
    init.maxParticles = 100;
    init.flags = PARTICLE_STOPPING;
    init.poly = object->flags & OBJECT_VEHICLE ? object->collision->poly : NULL;
    init.period = 0.0f;
    init.kind = 0;
    init.burst = 0;
    init.models = NULL;
    init.type = PARTICLE_TYPE_SIMPLE;
    init.dampSpin = 0;
    init.unk_50 = 0.625f;
    CopyQuad(&init.position, &object->body->matrix.row[3]);
    CopyQuad(&velocity, &object->body->velocity);
    velocity.y = 0.0f;
    system = ParticleSystem_AddParticleSystem(&init);
    if (system) {
        ParticleSystem_AddBurst(system, 0x35, &object->body->matrix.row[3], &velocity, gSplitScreen ? 10 : 50);
    }
}

#ifdef VERSION_RELEASE
void Sfx_PostLoad(void)
{
    ParticleFountain_PostLoad();
}
#endif

GLOBAL(TerrainEffect gTerrainData[20]);
GLOBAL(u8 gWallData[0x17C]);
GLOBAL(SFXSurface *gpPowerupGlow);
