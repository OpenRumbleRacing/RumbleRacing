/*
 * This file shows an object that breaks into small triangles. It gives each vertex of the
 * model its own speed and gives groups of vertices a spin. Then it moves the vertices until
 * they touch the ground. When all the pieces are on the ground, it removes the effect.
 */

#include "types.h"

#include "lldisst.h"
#include "ps2hw.h"
#include "ucirc.h"
#include "ufrag.h"
#include "umisc.h"
#include "uobject.h"
#include "uobject3d.h"
#include "utrkinfo.h"
#include "vu0extra.h"
#include "umath.h"

#define FRAG_VERTICES 24
#define FRAG_PIECES   6

typedef struct {
    u8 unk_00[0x10];
    struct {
        u8   unk_000[0x670];
        Vec4 vertices[FRAG_VERTICES];
    } fragments[1];
} FragSource;
ASSERT_SIZE(FragSource, 0x800);

typedef struct {
    f32 x, y, z;
    s32 alpha;
} FragVertex;

typedef struct {
    Vec4 angle;
    Vec4 spin;
} FragPiece;

typedef struct {
    Vec4  velocity;
    f32   ground;
    TrkPoly *poly;
    u8    unk_18[8];
} FragMotion;

typedef struct {
    FragVertex *vertices;
    Vec4      (*rotations)[3];
} FragBuffer;

typedef struct FragSystem {
    struct FragSystem *next;
    s32         flags;
    Object3D   *model;
    s32         numVertices;
    Vec4        position;
    FragBuffer  buffers[2];
    FragPiece   pieces[FRAG_PIECES];
    FragMotion *motions;
    f32         gravity;
    f32         drag;
    u8          unk_FC[4];
} FragSystem;
ASSERT_SIZE(FragSystem, 0x100);

#define FRAG_BUFFER_SIZE(count) ((count) * sizeof(FragVertex) + FRAG_PIECES * sizeof(Vec4[3]))

extern FragSystem *gFragList;
extern void *gpCurrentCamera;
extern s32   gCurrRenderBuffer;
extern s32   gFrameIndex;

void Object3D_AddFragmentsToDisplayList(void *camera, Vec4 *position, void *env, Object3D_Fragments *fragments,
                                        FragVertex *vertices, Vec4 (*rotations)[3]);
void *Mem_cpy(void *dst, const void *src, s32 size);
void mat44flt_EulerAngles(void *matrix, f32 x, f32 y, f32 z);
void Frag_KillAllSystems(void);

static inline void FragVertex_SetAlpha(void *vertex, s32 alpha)
{
    ((FragVertex *)vertex)->alpha = alpha;
}

FragSystem *Frag_Create(FragInit *init)
{
    FragSystem *system;
    s32 i;
    FragVertex *vertices;
    FragMotion *motion;
    Vec4 velocity;
    f32 x;
    f32 y;
    f32 z;
    s32 size;
    s32 numVertices;
    s32 j;
    s32 n;

    numVertices = init->object->model->fragments->count * FRAG_VERTICES;
    size = FRAG_BUFFER_SIZE(numVertices);
    system = Circular_MemAllocFunc(size * 2 + sizeof(FragSystem) + numVertices * sizeof(FragMotion), 2, OBJECT_ALIGN);
    if (!system) {
        return NULL;
    }
    system->buffers[0].vertices = (FragVertex *)(system + 1);
    system->buffers[1].vertices = (FragVertex *)((u8 *)system->buffers[0].vertices + size);
    system->motions = (FragMotion *)((u8 *)system->buffers[1].vertices + size);
    CopyQuad(&system->position, &init->object->matrix.row[3]);
    system->model = init->object->model;
    system->numVertices = numVertices;
    system->buffers[0].rotations = (Vec4 (*)[3])(system->buffers[0].vertices + system->numVertices);
    system->buffers[1].rotations = (Vec4 (*)[3])(system->buffers[1].vertices + system->numVertices);
    system->flags = init->flags;
    mat44flt_ExtractEulerAngles(&init->object->matrix, &x, &y, &z);
    for (i = 0; i < FRAG_PIECES; i++) {
        system->pieces[i].angle.x = x;
        system->pieces[i].angle.y = y;
        system->pieces[i].angle.z = z;
        system->pieces[i].angle.w = 0.0f;
        system->pieces[i].spin.x = init->spinMin + init->spinRange * Misc_Rand2Float();
        system->pieces[i].spin.y = init->spinMin + init->spinRange * Misc_Rand2Float();
        system->pieces[i].spin.z = init->spinMin + init->spinRange * Misc_Rand2Float();
        system->pieces[i].spin.w = 0.0f;
    }
    vertices = system->buffers[0].vertices;
    i = 0;
    for (n = 0; n < (u32)system->model->fragments->count; n++) {
        for (j = 0; j < FRAG_VERTICES; j++) {
            Mat_Load(&init->object->matrix);
            Vec_TransformLoaded(&vertices[i], &((FragSource *)system->model->fragments)->fragments[n].vertices[j]);
            i++;
        }
    }
    if (!(system->flags & FRAG_STILL_4) && !(system->flags & FRAG_STILL_2)) {
        for (i = 0; i < system->numVertices; i++) {
            motion = &system->motions[i];
            Vec_Sub(&velocity, &system->position, &vertices[i]);
            Vec_Normalize(&velocity, &velocity);
            Vec_Scale(&velocity, &velocity, init->speedMin + init->speedRange * Misc_Rand2Float());
            velocity.y += init->riseMin + init->riseRange * Misc_Rand2Float();
            Vec_Add(&motion->velocity, &init->velocity, &velocity);
            FragVertex_SetAlpha(&vertices[i], 0x80);
        }
    }
    for (i = 0; i < system->numVertices; i++) {
        motion = &system->motions[i];
        motion->poly = NULL;
        motion->ground = TrkInfo_GetTerrainInfoFunc(&motion->poly, (Vec4 *)&vertices[i], NULL, "UFrag.c", 121);
        if (!motion->poly) {
            motion->ground = 0.0f;
        }
    }
    size = FRAG_BUFFER_SIZE(system->numVertices);
    Mem_cpy(system->buffers[1].vertices, system->buffers[0].vertices, size);
    system->gravity = init->gravity;
    system->drag = init->drag;
    system->next = NULL;
    return system;
}

STATIC void Frag_Destroy(void *system)
{
    Circular_MemFreeFunc(system);
}

STATIC void Frag_Simulate(FragSystem *system, f32 dt)
{
    s32 i;
    Vec4 (*rotations)[3];
    FragVertex *vertices;
    FragMotion *motion;
    s32 remaining;
    s32 size;

    vertices = system->buffers[gCurrRenderBuffer ^ 1].vertices;
    rotations = system->buffers[gCurrRenderBuffer ^ 1].rotations;
    size = FRAG_BUFFER_SIZE(system->numVertices);
    Mem_cpy(system->buffers[gCurrRenderBuffer ^ 1].vertices, system->buffers[gCurrRenderBuffer].vertices, size);
    for (i = 0; i < FRAG_PIECES; i++) {
        FragPiece *piece = &system->pieces[i];

        Vec_AddScaled3(&piece->angle, &piece->spin, &piece->angle, dt);
        mat44flt_EulerAngles(rotations[i], piece->angle.x, piece->angle.y, piece->angle.z);
    }
    remaining = system->numVertices;
    for (i = 0; i < system->numVertices; i++) {
        motion = &system->motions[i];
        if (vertices[i].y <= motion->ground) {
            vertices[i].alpha = 0;
            remaining--;
        } else {
            if (((gFrameIndex ^ i) & 31) == 0) {
                motion->ground = TrkInfo_GetTerrainInfoFunc(&motion->poly, (Vec4 *)&vertices[i], NULL, "UFrag.c", 174);
                if (!motion->poly) {
                    motion->ground = 0.0f;
                }
            }
            motion->velocity.y += system->gravity * dt;
            Vec_Scale3(&motion->velocity, &motion->velocity, 1.0f - system->drag * dt);
            Vec_AddScaled3(&vertices[i], &motion->velocity, &vertices[i], dt);
        }
    }
    if (!remaining) {
        system->flags |= FRAG_DESTROY;
    }
}

STATIC void Frag_Render(FragSystem *system)
{
    Object3D_AddFragmentsToDisplayList(gpCurrentCamera, &system->position, 0, system->model->fragments,
                                       system->buffers[gCurrRenderBuffer].vertices,
                                       system->buffers[gCurrRenderBuffer].rotations);
}

FragSystem *Frag_Add(FragInit *init)
{
    FragSystem *system = Frag_Create(init);

    if (system) {
        if (gFragList) {
            system->next = gFragList;
        }
        gFragList = system;
    }
    return system;
}

STATIC void Frag_KillDeadSystems(void)
{
    FragSystem *next;
    FragSystem *previous = NULL;
    FragSystem *system = gFragList;

    while (system) {
        next = system->next;
        if (system->flags & FRAG_DESTROY) {
            if (previous) {
                previous->next = next;
            } else {
                gFragList = next;
            }
            Frag_Destroy(system);
        } else {
            previous = system;
        }
        system = next;
    }
}

void Frag_SimulateAll(f32 dt)
{
    FragSystem *system;

    for (system = gFragList; system; system = system->next) {
        Frag_Simulate(system, dt);
    }
    Frag_KillDeadSystems();
    gCurrRenderBuffer ^= 1;
}

void Frag_RenderAll(void)
{
    FragSystem *system = gFragList;

    DS_SetAlpha(ALPHA_BLEND);
    DS_gspCurrentDisplayState->texaTa0 = 0x40;
    DS_gspCurrentDisplayState->texaTa1 = 0x80;
    DS_gspCurrentDisplayState->texaAem = 1;
    DS_gspCurrentDisplayState->changed |= DS_CHANGED_TEXA;
    DS_vAddChangingStates();
    DS_FlushStates();
    for (; system; system = system->next) {
        Frag_Render(system);
    }
}

void Frag_KillAllSystems(void)
{
    FragSystem *system = gFragList;

    while (system) {
        FragSystem *next = system->next;

        Frag_Destroy(system);
        system = next;
    }
    gFragList = NULL;
}

void Frag_InitModule(void)
{
    gFragList = NULL;
}

void Frag_CloseModule(void)
{
    Frag_KillAllSystems();
}

GLOBAL(s32 gCurrRenderBuffer);
GLOBAL(FragSystem *gFragList);
