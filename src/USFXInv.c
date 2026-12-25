/*
 * This file controls the special effect of an invincible car. The effect has one to three
 * balls of light that move around the car. Each ball has a glow, a star and a trail. The
 * file makes the effect, moves the balls, draws them and removes the effect at the end.
 */

#include "types.h"

#include "ucirc.h"
#include "ucolglow.h"
#include "umath.h"
#include "umisc.h"
#include "usfx.h"
#include "vu0.h"

#define BOX(init) ((InvincibleBox *)(init)->box)

static inline void InvincibleSFX_GetDirection(f32 pitch, Vec4 *out, f32 yaw)
{
    f32 *table;
    s32 index;
    f32 sinYaw;
    f32 cosYaw;
    f32 c;
    f32 s;

    if (pitch == 0.0f) {
        out->y = 1.0f;
        out->z = 0.0f;
        out->x = 0.0f;
    } else {
        table = MA_fpSinTable_g;
        index = FloatToInt(ANGLE_UNITS * pitch);
        s = table[index & 0x3FFF];
        c = table[(index + 0x1000) & 0x3FFF];
        if (yaw == 0.0f) {
            out->x = 0.0f;
            out->y = c;
            out->z = s;
        } else {
            index = FloatToInt(ANGLE_UNITS * yaw);
            sinYaw = table[index & 0x3FFF];
            cosYaw = table[(index + 0x1000) & 0x3FFF];
            out->y = c;
            out->x = s * sinYaw;
            out->z = s * cosYaw;
        }
    }
    out->w = 0.0f;
}

extern InvincibleSFX *gInvincibleSFXList;

void InvincibleSFX_KillAllSystems(void);

void InvincibleSFX_Render(InvincibleSFX *system);
void InvincibleSFX_Destroy(InvincibleSFX *system);

InvincibleSFX *InvincibleSFX_Create(InvincibleSFXInit *init)
{
    InvincibleSFX *system;
    s32 i;
    PyroTrailInit trail;

    system = Circular_MemAllocFunc(sizeof(InvincibleSFX), 2, OBJECT_ALIGN);
    if (!system) {
        return NULL;
    }
    system->count = init->count;
    if (system->count > INVINCIBLE_MAX_ORBS) {
        system->count = INVINCIBLE_MAX_ORBS;
    } else if (system->count < 1) {
        system->count = 1;
    }
    system->flags = init->flags;
    system->matrix = init->matrix;
    system->radiusX = 1.5f * BOX(init)->halfSize[0];
    system->radiusY = 1.5f * BOX(init)->halfSize[1];
    system->radiusZ = 1.5f * BOX(init)->halfSize[2] / 3.0f;
    system->minZ = BOX(init)->minZ + BOX(init)->halfSize[2] / 4.0f;
    system->maxZ = BOX(init)->maxZ - BOX(init)->halfSize[2] / 4.0f;
    system->width = init->width;
    system->endWidth = 0.5f * system->width;
    system->glowSize = 3.0f * system->width;
    system->starSize = 4.28f * system->width;
    trail.startSize = system->width;
    trail.endSize = system->endWidth;
    if (system->flags & 1) {
        trail.colors[1][0] = 0.0f;
        trail.colors[1][1] = 0.0f;
        trail.colors[1][2] = 0.0f;
        trail.times[0] = 0.4f;
        trail.times[1] = 0.0f;
    } else {
        trail.colors[1][0] = 0.0f;
        trail.colors[1][1] = 0.5f;
        trail.colors[1][2] = 0.0f;
        trail.times[0] = 0.2f;
        trail.times[1] = 0.2f;
    }
    trail.colors[2][0] = 0.0f;
    trail.colors[2][1] = 0.0f;
    trail.colors[2][2] = 0.0f;
    trail.times[2] = 0.0f;
    trail.spacing = 0.03125f;
    trail.yaw = 0.0f;
    trail.pitch = 0.0f;
    trail.speed = 0.0f;
    trail.spread = 0.0f;
    trail.gravity = 0.0f;
    trail.drag = 0.0f;
    trail.flags = TRAIL_DRAW_LOCAL;
    trail.matrix = init->matrix;
    Vec_SetOrigin(&trail.position);
    trail.colors[0][0] = init->red;
    trail.colors[0][1] = init->green;
    trail.colors[0][2] = init->blue;
    for (i = 0; i < system->count; i++) {
        system->orbs[i].trail = PyroTrail_Create(&trail);
        if (system->orbs[i].trail) {
            system->orbs[i].yaw = 2.0f * PI * Misc_Rand2Float();
            system->orbs[i].pitch = 2.0f * PI * Misc_Rand2Float();
            system->orbs[i].yawSpeed = Misc_Rand2() & 1 ? -0.13872017f : 0.13872017f;
            system->orbs[i].pitchSpeed = Misc_Rand2() & 1 ? -0.069360085f : 0.069360085f;
            system->orbs[i].heightSpeed = 0.00832999963f * (system->maxZ - system->minZ);
            if (Misc_Rand2() & 1) {
                system->orbs[i].heightSpeed = -system->orbs[i].heightSpeed;
            }
            switch (i) {
            case 0:
                system->orbs[i].height = system->minZ;
                break;
            case 1:
                system->orbs[i].height = 0.0f;
                break;
            case 2:
            default:
                system->orbs[i].height = system->maxZ;
                break;
            }
            system->orbs[i].color = FloatToInt(255.0f * trail.colors[0][0]) |
                                    (FloatToInt(255.0f * trail.colors[0][2]) << 16 | 0x7F000000 | FloatToInt(255.0f * trail.colors[0][1]) << 8);
        }
    }
    system->next = NULL;
    return system;
}

void InvincibleSFX_Destroy(InvincibleSFX *system)
{
    s32 i;

    for (i = 0; i < system->count; i++) {
        if (system->orbs[i].trail) {
            PyroTrail_Destroy(system->orbs[i].trail);
        }
    }
    Circular_MemFreeFunc(system);
}

void InvincibleSFX_Simulate(InvincibleSFX *system, f32 dt)
{
    s32 i;

    for (i = 0; i < system->count; i++) {
        if (system->orbs[i].trail) {
            system->orbs[i].yaw += system->orbs[i].yawSpeed;
            system->orbs[i].pitch += system->orbs[i].pitchSpeed;
            system->orbs[i].height += system->orbs[i].heightSpeed;
            if (system->orbs[i].heightSpeed > 0.0f && system->orbs[i].height > system->maxZ) {
                system->orbs[i].heightSpeed = -system->orbs[i].heightSpeed;
            } else if (system->orbs[i].heightSpeed < 0.0f && system->orbs[i].height < system->minZ) {
                system->orbs[i].heightSpeed = -system->orbs[i].heightSpeed;
            }
            {
                f32 pitch = system->orbs[i].pitch;
                Vec4 *out = &system->orbs[i].trail->position;
                f32 yaw = system->orbs[i].yaw;

                InvincibleSFX_GetDirection(pitch, out, yaw);
            }
            if (!(system->flags & 2)) {
                if (system->orbs[i].trail->position.y < 0.0f) {
                    system->orbs[i].trail->position.y = -system->orbs[i].trail->position.y;
                }
            }
            system->orbs[i].trail->position.x *= system->radiusX;
            system->orbs[i].trail->position.y *= system->radiusY;
            system->orbs[i].trail->position.z *= system->radiusZ;
            system->orbs[i].trail->position.z += system->orbs[i].height;
            system->orbs[i].trail->position.w = 1.0f;
            PyroTrail_Simulate(system->orbs[i].trail, dt);
        }
    }
}

void InvincibleSFX_Render(InvincibleSFX *system)
{
    s32 i;
    Vec4 position;

    for (i = 0; i < system->count; i++) {
        if (system->orbs[i].trail) {
            Mat_Load(system->matrix);
            Vec_TransformLoaded(&position, &system->orbs[i].trail->position);
            ColGlow_AddPacked(&position, system->orbs[i].color, 0, 0.0f, system->glowSize, 1, 0.0f, 0);
            ColGlow_AddPacked(&position, system->orbs[i].color, 0, 0.0f, system->starSize, 4, PI / 2.0f, 0);
            PyroTrail_Render(system->orbs[i].trail);
        }
    }
}

InvincibleSFX *InvincibleSFX_Add(InvincibleSFXInit *init)
{
    InvincibleSFX *system = InvincibleSFX_Create(init);

    if (system) {
        if (gInvincibleSFXList) {
            system->next = gInvincibleSFXList;
        }
        gInvincibleSFXList = system;
    }
    return system;
}

STATIC void InvincibleSFX_KillDeadSystems(void)
{
    InvincibleSFX *next;
    InvincibleSFX *system;
    InvincibleSFX *prev;

    prev = NULL;
    for (system = gInvincibleSFXList; system; system = next) {
        next = system->next;
        if (system->flags & INVINCIBLE_DEAD) {
            if (prev) {
                prev->next = next;
            } else {
                gInvincibleSFXList = next;
            }
            InvincibleSFX_Destroy(system);
        } else {
            prev = system;
        }
    }
}

void InvincibleSFX_SimulateAll(f32 dt)
{
    InvincibleSFX *system;

    for (system = gInvincibleSFXList; system; system = system->next) {
        InvincibleSFX_Simulate(system, dt);
    }
    InvincibleSFX_KillDeadSystems();
}

void InvincibleSFX_RenderAll(void)
{
    InvincibleSFX *system;

    for (system = gInvincibleSFXList; system; system = system->next) {
        InvincibleSFX_Render(system);
    }
}

void InvincibleSFX_KillAllSystems(void)
{
    InvincibleSFX *system = gInvincibleSFXList;

    while (system) {
        InvincibleSFX *next = system->next;

        InvincibleSFX_Destroy(system);
        system = next;
    }
    gInvincibleSFXList = NULL;
}

void InvincibleSFX_InitModule(void)
{
    gInvincibleSFXList = NULL;
}

void InvincibleSFX_CloseModule(void)
{
    InvincibleSFX_KillAllSystems();
}

GLOBAL(InvincibleSFX *gInvincibleSFXList);
