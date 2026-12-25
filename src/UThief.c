/*
 * This file controls a glow effect that sends out lightning, for a power-up that steals. The
 * effect sends lightning to its own surface and to a target object near it. The effects module
 * simulates and draws all these effects in each frame. No code in the game makes this effect.
 */

#include "types.h"

#include "ucirc.h"
#include "ucolglow.h"
#include "umath.h"
#include "umisc.h"
#include "uphyobj.h"
#include "vu0.h"

typedef struct {
    u8     unk_00[4];
    s32    flags;
    u8     unk_08[0x38];
    Mat44 *target;
    u8     unk_44[0x40];
    s32    maxBolts;
} Lightning;

#define SYSTEM_DESTROY 0x80000000

typedef struct Thief {
    struct Thief   *next;
    s32             flags;
    u8              unk_08[0x38];
    Vec4            position;
    f32             radius;
    u32             innerColor;
    u32             outerColor;
    f32             sparkTimer;
    f32             beamTimer;
    u8              unk_64[8];
    PhysicalObject *victim;
    Lightning      *sparks;
    Lightning      *beam;
    Lightning      *unk_78;
} Thief;

extern Thief *gThiefList;
extern Vec4   gvec4flt_zero;

void Lightning_Strike(Lightning *system, Vec4 *from, Vec4 *to);

void Thief_KillAllSystems(void);

void Thief_Render(Thief *system);
void Thief_Destroy(Thief *system);

void Thief_Destroy(Thief *system)
{
    if (system->unk_78) {
        system->unk_78->flags |= SYSTEM_DESTROY;
    }
    if (system->sparks) {
        system->sparks->flags |= SYSTEM_DESTROY;
    }
    if (system->beam) {
        system->beam->flags |= SYSTEM_DESTROY;
    }
    Circular_MemFreeFunc(system);
}

void Thief_Simulate(Thief *system, f32 dt)
{
    Vec4 to;
    Vec4 delta;
    f32 yaw;
    f32 pitch;
    f32 sinYaw, cosYaw;
    f32 sinPitch, cosPitch;
    s32 angle;
    f32 *table;

    if (system->sparks) {
        system->sparkTimer -= dt;
        if (system->sparkTimer <= 0.0f) {
            yaw = 2.0f * PI * Misc_Rand2Float();
            pitch = PI * Misc_Rand2Float() - PI / 2.0f;
            table = MA_fpSinTable_g;
            angle = FloatToInt(ANGLE_UNITS * yaw);
            sinYaw = table[angle & 0x3FFF];
            cosYaw = table[(angle + 0x1000) & 0x3FFF];
            angle = FloatToInt(ANGLE_UNITS * pitch);
            sinPitch = table[angle & 0x3FFF];
            cosPitch = table[(angle + 0x1000) & 0x3FFF];
            to.x = system->radius * (cosYaw * cosPitch);
            to.y = system->radius * (sinYaw * cosPitch);
            to.z = sinPitch * system->radius;
            to.w = 1.0f;
            Lightning_Strike(system->sparks, &gvec4flt_zero, &to);
            system->sparkTimer = 0.25f / system->sparks->maxBolts;
        }
    }
    if (system->victim) {
        Vec_SubTo(&delta, &system->victim->body->matrix.row[3], &system->position);
        if (Vec_Length(&delta) < 1.5625f) {
            system->beam->target = &system->victim->body->matrix;
        } else {
            system->beam->target = NULL;
        }
    }
    if (system->beam && system->beam->target) {
        system->beamTimer -= dt;
        if (system->beamTimer <= 0.0f) {
            Lightning_Strike(system->beam, &gvec4flt_zero, &gvec4flt_zero);
            system->beamTimer = 0.25f / system->beam->maxBolts * (1.0f + 4.0f * Misc_Rand2Float());
        }
    }
}

void Thief_Render(Thief *system)
{
    ColGlow_AddPacked(&system->position, system->innerColor, system->outerColor, 0.0f, system->radius, 2, 0.0f, 0);
    ColGlow_AddPacked(&system->position, system->outerColor, system->innerColor, system->radius,
                      0.015625f + system->radius, 2, 0.0f, 0);
}

STATIC void Thief_KillDeadSystems(void)
{
    Thief *next;
    Thief *previous = NULL;
    Thief *system = gThiefList;

    while (system) {
        next = system->next;
        if (system->flags & SYSTEM_DESTROY) {
            if (previous) {
                previous->next = next;
            } else {
                gThiefList = next;
            }
            Thief_Destroy(system);
        } else {
            previous = system;
        }
        system = next;
    }
}

void Thief_SimulateAll(f32 dt)
{
    Thief *system;

    for (system = gThiefList; system; system = system->next) {
        Thief_Simulate(system, dt);
    }
    Thief_KillDeadSystems();
}

void Thief_RenderAll(void)
{
    Thief *system;

    for (system = gThiefList; system; system = system->next) {
        Thief_Render(system);
    }
}

void Thief_KillAllSystems(void)
{
    Thief *system = gThiefList;

    while (system) {
        Thief *next = system->next;

        Thief_Destroy(system);
        system = next;
    }
    gThiefList = NULL;
}

void Thief_InitModule(void)
{
    gThiefList = NULL;
}

void Thief_CloseModule(void)
{
    Thief_KillAllSystems();
}

GLOBAL(Thief *gThiefList);
