/*
 * This file controls glow rings, which are short light effects. Each ring changes its size and
 * becomes transparent during a set time. The file keeps the rings in a list, updates them,
 * draws them and removes the old ones.
 */

#include "types.h"

#include "ucirc.h"
#include "ucolglow.h"
#include "usfx.h"

extern struct SFXGlow *gSFXGlowList;

typedef struct SFXGlow {
    struct SFXGlow *next;
    u8   unk_04[0xC];
    Vec4 position;
    s32  flags;
    f32  outerRadius;
    f32  innerRadius;
    f32  innerOffset;
    u32  color;
    f32  alpha;
    f32  fadeSpeed;
    f32  growth;
#ifdef VERSION_RELEASE
    Mat44 *matrix;
    u8   unk_44[0xC];
#endif
} SFXGlow;
#ifdef VERSION_RELEASE
ASSERT_SIZE(SFXGlow, 0x50);
#else
ASSERT_SIZE(SFXGlow, 0x40);
#endif

#define GLOW_DEAD 0x80000000
#ifdef VERSION_RELEASE
#define GLOW_INSIDE     1
#define GLOW_BOTH_SIDES 2
#endif

SFXGlow *SFXGlow_Create(SFXGlowInit *init);
void SFXGlow_KillAllSystems(void);

void SFXGlow_Render(SFXGlow *system);

STATIC SFXGlow *SFXGlow_Create(SFXGlowInit *init)
{
    SFXGlow *glow = Circular_MemAllocFunc(sizeof(SFXGlow), 2, OBJECT_ALIGN);

    if (!glow) {
        return NULL;
    }
    CopyQuad(&glow->position, &init->position);
    glow->flags = init->flags;
#ifdef VERSION_RELEASE
    glow->matrix = init->matrix;
#endif
    glow->outerRadius = init->radius;
    glow->alpha = init->alpha;
    glow->innerOffset = init->innerOffset;
    glow->color = FloatToInt(255.0f * init->red) | (FloatToInt(255.0f * init->blue) << 16 | FloatToInt(255.0f * init->green) << 8);
    glow->fadeSpeed = -glow->alpha / init->duration;
    glow->growth = (init->endRadius - init->radius) / init->duration;
    glow->innerRadius = glow->outerRadius + glow->innerOffset;
    glow->color = (glow->color & 0xFFFFFF) | FloatToInt(255.0f * glow->alpha) << 24;
    glow->next = NULL;
    return glow;
}

void SFXGlow_Destroy(void *glow)
{
    Circular_MemFreeFunc(glow);
}

void SFXGlow_Simulate(SFXGlow *glow, f32 dt)
{
    glow->outerRadius += glow->growth * dt;
    glow->innerRadius = glow->outerRadius + glow->innerOffset;
    if (glow->innerRadius < 0.0f) {
        glow->innerRadius = 0.0f;
    }
    glow->alpha += glow->fadeSpeed * dt;
    if (glow->alpha < 0.0f) {
        glow->alpha = 0.0f;
        glow->flags |= GLOW_DEAD;
    } else {
        glow->color = (glow->color & 0xFFFFFF) | FloatToInt(255.0f * glow->alpha) << 24;
    }
}

void SFXGlow_Render(SFXGlow *system)
{
#ifdef VERSION_RELEASE
    Vec4 *position = system->matrix ? &system->matrix->row[3] : &system->position;

    if (system->flags & GLOW_INSIDE) {
        ColGlow_AddSorted(position, 0, system->color, system->innerRadius, system->outerRadius, 2, 0.0f, 0);
    } else if (system->flags & GLOW_BOTH_SIDES) {
        ColGlow_AddSorted(position, 0, system->color, system->innerRadius, system->outerRadius, 2, 0.0f, 0);
        ColGlow_AddSorted(position, system->color, 0, system->outerRadius, system->outerRadius - system->innerOffset, 2,
                          0.0f, 0);
    }
#else
    ColGlow_AddPacked(&system->position, 0, system->color, system->innerRadius, system->outerRadius, 2, 0.0f, 0);
#endif
}

SFXGlow *SFXGlow_Add(SFXGlowInit *init)
{
    SFXGlow *glow = SFXGlow_Create(init);

    if (!glow) {
        return NULL;
    }
    if (gSFXGlowList) {
        glow->next = gSFXGlowList;
    }
    gSFXGlowList = glow;
    return glow;
}

STATIC void SFXGlow_KillDeadSystems(void)
{
    SFXGlow *next;
    SFXGlow *system;
    SFXGlow *prev;

    prev = NULL;
    for (system = gSFXGlowList; system; system = next) {
        next = system->next;
        if (system->flags & GLOW_DEAD) {
            if (prev) {
                prev->next = next;
            } else {
                gSFXGlowList = next;
            }
            SFXGlow_Destroy(system);
        } else {
            prev = system;
        }
    }
}

void SFXGlow_SimulateAll(f32 dt)
{
    SFXGlow *system;

    for (system = gSFXGlowList; system; system = system->next) {
        SFXGlow_Simulate(system, dt);
    }
    SFXGlow_KillDeadSystems();
}

void SFXGlow_RenderAll(void)
{
    SFXGlow *system;

    for (system = gSFXGlowList; system; system = system->next) {
        SFXGlow_Render(system);
    }
}

void SFXGlow_KillAllSystems(void)
{
    SFXGlow *system = gSFXGlowList;

    while (system) {
        SFXGlow *next = system->next;

        SFXGlow_Destroy(system);
        system = next;
    }
    gSFXGlowList = NULL;
}

void SFXGlow_InitModule(void)
{
    gSFXGlowList = NULL;
}

void SFXGlow_CloseModule(void)
{
    SFXGlow_KillAllSystems();
}

GLOBAL(struct SFXGlow *gSFXGlowList);
