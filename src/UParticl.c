/*
 * This file controls the particle systems of the game. A particle system makes, moves,
 * bounces, fades and draws small sprites or small models. The file contains the settings for
 * explosions, exhaust fire, turbo flames, dust and the debris of the twister. It also
 * controls the fountains, which are particle systems that the track data puts at fixed
 * positions. The file sorts the visible systems by depth and draws them for each viewport.
 * Vehicles, power-ups and other effects use this file to make their particles.
 */

#include "uparticl.h"

#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "lltexgrp.h"
#include "ucirc.h"
#include "ucolglow.h"
#include "ures.h"
#include "umisc.h"
#include "fe_utils.h"
#include "uobject3d.h"
#include "usurface.h"
#include "uviewprt.h"
#include "uvupkt.h"
#include "vu0extra.h"
#include "ucamera.h"
#include "umath.h"
#include "utrkinfo.h"

void *Mem_cpy(void *dst, const void *src, s32 size);
void  ParticleFountain_UnPause(s32 id);

static ParticleTextureSource gParticleTextureSource[29] = {
    { 0x40, 0x3E0, 1, 1 },
    { 0x0, 0x300, 0, 0 },
    { 0x0, 0x3C0, 1, 1 },
#ifdef VERSION_RELEASE
    { 0x560, 0x3C0, 0, 0 },
    { 0x560, 0x3D0, 0, 0 },
#else
    { 0x40, 0x3C0, 0, 0 },
    { 0x40, 0x3D0, 0, 0 },
#endif
    { 0x50, 0x3C0, 1, 0 },
    { 0x50, 0x3D0, 1, 0 },
    { 0x60, 0x3C0, 1, 1 },
#ifdef VERSION_RELEASE
    { 0x570, 0x3C0, 0, 0 },
    { 0x570, 0x3D0, 0, 0 },
#else
    { 0x50, 0x3F0, 0, 0 },
    { 0x40, 0x3F0, 0, 0 },
#endif
    { 0x400, 0x380, 1, 0 },
    { 0x0, 0x380, 1, 1 },
    { 0x80, 0x3A0, 1, 1 },
    { 0xA0, 0x3A0, 1, 1 },
    { 0x40, 0x3A0, 1, 0 },
    { 0x60, 0x3A0, 1, 0 },
    { 0x40, 0x3B0, 1, 0 },
    { 0x60, 0x3B0, 1, 0 },
    { 0x80, 0x3C0, 1, 1 },
    { 0xC0, 0x3C0, 1, 1 },
    { 0xC0, 0x3A0, 1, 1 },
    { 0x100, 0x3C0, 0, 1 },
    { 0x140, 0x3C0, 0, 1 },
    { 0x180, 0x3C0, 0, 0 },
    { 0x1C0, 0x3C0, 0, 0 },
    { 0x180, 0x380, 0, 0 },
    { 0x1C0, 0x380, 0, 0 },
    { 0xE0, 0x3A0, 1, 1 },
    { 0x100, 0x340, 1, 1 },
};
static s32 gNumTextureSources = 29;
s32 gNumParticleTypes = 64;

typedef struct ParticleFountain {
    struct ParticleFountain *next;
    ParticleSystem *system;
    s32 kinds[2];
    s32 bursts[2];
    f32 radiusMin;
    f32 radiusMax;
    f32 speeds[2];
    s32 flags;
    f32 periods[2];
    f32 times[2];
    f32 timeVariances[2];
    f32 timer;
    s32 state;
    s32 id;
#ifdef VERSION_RELEASE
    s16 sound;
    s32 soundHandle;
#endif
} ParticleFountain;
#ifdef VERSION_RELEASE
ASSERT_SIZE(ParticleFountain, 0x58);
#else
ASSERT_SIZE(ParticleFountain, 0x50);
#endif

#define FOUNTAIN_GROUND_RELATIVE 1
#define FOUNTAIN_ONE_PLAYER    2
#define FOUNTAIN_PAUSED        4
#define FOUNTAIN_FINISH_LINE   8

typedef struct {
    Particle base;
    Mat44    matrix;
    s32      flags;
    f32      torqueX;
    f32      torqueY;
    f32      torqueZ;
#ifdef VERSION_RELEASE
    u8       unk_D0[0x40];
#endif
} RotatingParticle;
#ifdef VERSION_RELEASE
ASSERT_SIZE(RotatingParticle, 0x110);
#else
ASSERT_SIZE(RotatingParticle, 0xD0);
#endif

typedef struct {
    Particle  base;
    Object3D *model;
#ifdef VERSION_RELEASE
    u8        unk_84[0x3C];
#else
    u8        unk_84[0xC];
#endif
} O3DParticle;
#ifdef VERSION_RELEASE
ASSERT_SIZE(O3DParticle, 0xC0);
#else
ASSERT_SIZE(O3DParticle, 0x90);
#endif

#ifndef VERSION_RELEASE
extern s32 gNbParticleInfo;
extern s32 gNb1PlayerOnlyParticleInfo;
extern s32 gNbParticleFountain;
extern s32 gNb1PlayerOnlyParticleFountain;

extern void *gpDebugSphere;
#endif

typedef struct {
    ParticleSystem *system;
    f32             depth;
} ParticleSystemListEntry;

#define MAX_LISTED_SYSTEMS 500

typedef struct {
    ParticleSystemListEntry  entries[MAX_LISTED_SYSTEMS];
    ParticleSystemListEntry *sorted[MAX_LISTED_SYSTEMS];
    s32                      count;
} ParticleSystemList;

static ParticleFountain *gspParticleFountainList;
static ParticleSystem *gParticalSystemList;

typedef struct {
    s32 unk_00;
    f32 x;
    f32 y;
    f32 z;
    u8  unk_10[0x10];
} TrackPoint;
ASSERT_SIZE(TrackPoint, 0x20);

extern TrackPoint *gAICarNetwork;

s32 ActCar_FindNearestPoint(const Vec4 *position, s32 arg1);

extern u8 gInFrontEnd;
extern u8 gSplitScreen;

#define LENGTH(x) (0.0009765625f * (64.0f * (x)))

typedef struct {
    u8  unk_00[0x14];
    s32 kind;
    s32 texture;
    s32 flags;
    f32 gravity;
    f32 drag;
    f32 size;
    f32 sizeVariance;
    f32 growth;
    s32 spin;
    s32 unk_38;
    f32 life;
    f32 bounce;
    f32 color[4];
    f32 endColor[4];
    f32 fadeTime[4];
} ParticleInfoDef;

typedef struct {
    s32 id;
    u8  unk_04[4];
    f32 x, y, z;
    s32 kinds[2];
    s32 bursts[2];
    f32 heightOffset;
    s32 angleX;
    s32 angleY;
    s32 coneMax;
    s32 coneMin;
    f32 radiusMin;
    f32 radiusMax;
    f32 speeds[2];
    s32 flags;
    f32 periods[2];
    f32 time0;
    f32 timeVariance0;
    f32 time1;
    f32 timeVariance1;
    s16 sound;
    s16 maxParticles;
} ParticleFountainDef;

void SFXUtil_InitGlobalParticleGifData(void);
void mat44flt_EulerAngles(f32 a, f32 b, f32 c, Mat44 *matrix);

typedef union {
    u128 quad;
    u64  dwords[2];
} GifData;

static inline ParticleInfo *ParticleInfo_Get(s32 kind)
{
    return gNumParticleTypes <= kind ? NULL : &gParticleInfo[kind];
}

static inline s64 ParticleTexture_GetTex0(TX_Texture *texture, TX_Clut *clut, s32 tcc)
{
    s64 tex0 = (s64)texture->tbp | (s64)texture->tbw << 14 | (s64)texture->psm << 20 | (s64)texture->tw << 26 |
               (s64)texture->th << 30;

    tex0 = tex0 | (s64)tcc << 34 | (s64)clut->cbp << 37 | (s64)clut->cpsm << 51 | (s64)1 << 61;
    return tex0;
}

static inline s32 ParticleSystem_GetParticleSize(ParticleSystem *system)
{
    switch (system->type) {
    case PARTICLE_TYPE_SIMPLE:
        return SIMPLE_PARTICLE_SIZE;
    case PARTICLE_TYPE_ROTATING:
        return sizeof(RotatingParticle);
    case PARTICLE_TYPE_O3D:
        return sizeof(O3DParticle);
    }
    return SIMPLE_PARTICLE_SIZE;
}

static inline void ParticleInfo_Patch(s32 kind, Vec4 *color, Vec4 *endColor, Vec4 *fadeTime, Vec4 *shortFadeTime)
{
    ParticleInfo *info = ParticleInfo_Get(kind);

    info->flags &= ~PI_INITIALIZED;
    CopyQuadTo(color, &info->color);
    CopyQuadTo(endColor, &info->endColor);
    if (gSplitScreen && !gInFrontEnd) {
        CopyQuadTo(shortFadeTime, &info->fadeTime);
    } else {
        CopyQuadTo(fadeTime, &info->fadeTime);
    }
}

typedef struct {
    s32       count;
    Particle *particles;
} ParticleSequence;

extern Camera *gpCurrentCamera;
extern s32     gFrameIndex;
extern u32     gCpuLoadMonitoring[20];

void *Camera_SelectCamera(Camera *camera);
void *SFXUtil_GifPacket_Start(void);
void  SFXUtil_GifPacket_End(void);
void  SFXUtil_GifPacket_AddQuad(ScreenPoint *points, s32 *order, u8 r, u8 g, u8 b, u8 a);
void  SFXUtil_GifPacket_DefineTextureAndDrawMode(u128 tex0, s32 mode);
s32   Object3D_boAddObjectToDisplayList(Object3D *model, Camera *camera, Mat44 *matrix);
s32   UAudio_AddTravelSound(u16 sound, Vec4 *position, f32 a, f32 b);

#ifdef __MWERKS__
static inline void Vec_Bounce(void *v, const void *n, const f32 *bounce)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(v)
        lqc2 vf10, 0(n)
        lw $8, 0(bounce)
        vmul.xyz vf11, vf9, vf10
        qmtc2 $8, vf12
        vaddy.x vf11, vf11, vf11y
        lui $8, 0xBF00
        vaddz.x vf11, vf11, vf11z
        ctc2 $8, $vi21
        vmulx.xyzw vf10, vf10, vf11x
        vsubx.w vf14, vf0, vf12x
        vsub.xyzw vf15, vf9, vf10
        vmulai.xyzw ACC, vf10, I
        vmaddw.xyzw vf15, vf15, vf14w
        sqc2 vf15, 0(v)
        .set reorder
    }
}

static inline void Vec_StepColor(void *out, const void *color, const void *speed, const void *end, f32 dt)
{
    asm {
        .set noreorder
        lqc2 vf9, 0(speed)
        mfc1 $8, dt
        lqc2 vf13, 0(color)
        qmtc2 $8, vf11
        lqc2 vf14, 0(end)
        vaddax.xyzw ACC, vf13, vf0x
        vmaddx.xyzw vf15, vf9, vf11x
        vmax.xyzw vf16, vf15, vf14
        vmini.xyzw vf17, vf15, vf14
        sqc2 vf16, 0(out)
        sqc2 vf17, 0x10(out)
        .set reorder
    }
}

static inline f32 Misc_BitsToFloat(s32 value)
{
    register s32 bits = value;
    register f32 f;

    asm volatile {
        sll bits, bits, 9
        srl bits, bits, 9
        lui $8, 0x3F80
        or bits, bits, $8
        mtc1 bits, f
        mtc1 $8, $f4
        sub.s f, f, $f4
    }
    return f;
}
#else
static inline void Vec_Bounce(void *v, const void *n, const f32 *bounce)
{
    f32 *o = v;
    const f32 *p = n;
    f32 dot = o[0] * p[0] + o[1] * p[1] + o[2] * p[2];
    f32 keep = 1.0f - *bounce;
    s32 i;

    for (i = 0; i < 4; i++) {
        f32 across = p[i] * dot;

        o[i] = across * -0.5f + (o[i] - across) * keep;
    }
}

static inline void Vec_StepColor(void *out, const void *color, const void *speed, const void *end, f32 dt)
{
    f32 *o = out;
    const f32 *c = color, *s = speed, *e = end;
    s32 i;

    for (i = 0; i < 4; i++) {
        f32 x = c[i] + s[i] * dt;

        o[i] = x > e[i] ? x : e[i];
        o[i + 4] = x > e[i] ? e[i] : x;
    }
}

static inline f32 Misc_BitsToFloat(s32 value)
{
    union { u32 u; f32 f; } bits;

    bits.u = ((u32)value << 9 >> 9) | 0x3F800000;
    return bits.f - 1.0f;
}
#endif

#define SWAP_HALVES(bits) ((bits) >> 16 | (bits) << 16)

static inline void Particle_UpdateSinCos(Particle *particle, f32 angle)
{
    s32 index;
    f32 *table;

    table = MA_fpSinTable_g;
    index = FloatToInt(angle * ANGLE_UNITS);
    particle->sin = table[index & 0x3FFF];
    particle->cos = table[(index + 0x1000) & 0x3FFF];
}

static inline u8 ParticleSystem_IsVisible(ParticleSystem *system, VM_Viewport *viewport, f32 *depth)
{
    Vec4 center;
    Camera *camera = viewport->camera;

    if (system->poly && !(viewport->visibility.entries[system->poly->section].flags & TK_IN_VIEW)) {
        return 0;
    }
    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&center, &system->center);
    if ((u8)OL_eTestBoundingSphere(&center.x, system->radius, (OL_View *)camera, 0) == OL_SPHERE_OUTSIDE) {
        return 0;
    }
    if (depth != NULL) {
        *depth = center.z - system->largestRadius;
    }
    return 1;
}

static inline u8 ParticleSystem_IsInView(ParticleSystem *system, VM_Viewport *viewport)
{
    Vec4 center;
    Camera *camera = viewport->camera;

    if (system->poly && !(viewport->visibility.entries[system->poly->section].flags & TK_IN_VIEW)) {
        return 0;
    }
    Mat_Load(&camera->worldToView);
    Vec_TransformLoaded(&center, &system->center);
    if ((u8)OL_eTestBoundingSphere(&center.x, system->radius, (OL_View *)camera, 0) == OL_SPHERE_OUTSIDE) {
        return 0;
    }
    return 1;
}

static inline Particle *ParticleSystem_At(ParticleSystem *system, s32 index, s32 size)
{
    u8 *particles = system->particles;

    return (Particle *)(particles + index * size);
}

static inline void ParticleSystem_ResetCenter(ParticleSystem *system)
{
    if (system->flags & (PARTICLE_EMIT_WORLD | PARTICLE_EMIT_ROTATED) || system->flags & PARTICLE_LOCAL) {
        if (system->parent) {
            Mat_Load(system->parent);
            Vec_TransformLoaded(&system->center, &system->matrix.row[3]);
        } else {
            CopyQuad(&system->center, &system->matrix.row[3]);
        }
    } else {
        if (system->parent) {
            CopyQuad(&system->center, &system->parent->row[3]);
        } else {
            CopyQuad(&system->center, &system->matrix.row[3]);
        }
    }
}

#define ParticleSystem_SETUP_TRANSFORMATION(system, out)                                                    \
    {                                                                                                       \
        if ((system)->flags & PARTICLE_LOCAL) {                                                             \
            if ((system)->parent) {                                                                         \
                if ((system)->flags & PARTICLE_LOCAL_MATRIX) {                                              \
                    Mat_Load(&(system)->matrix);                                                            \
                    Mat_MulLoaded(&(out), (system)->parent);                                                \
                    Camera_SetupTransformation(NULL, &(out));                                               \
                } else if ((system)->flags & PARTICLE_LOCAL_POSITION) {                                     \
                    CopyQuad(&(out).row[0], &(system)->matrix.row[0]);                                      \
                    CopyQuad(&(out).row[1], &(system)->matrix.row[1]);                                      \
                    CopyQuad(&(out).row[2], &(system)->matrix.row[2]);                                      \
                    Vec_Add(&(out).row[3], &(system)->matrix.row[3], &(system)->parent->row[3]);            \
                    (out).row[3].w = 1.0f;                                                                  \
                    Camera_SetupTransformation(NULL, &(out));                                               \
                } else {                                                                                    \
                    Camera_SetupTransformation(NULL, &(system)->matrix);                                    \
                }                                                                                           \
            } else {                                                                                        \
                Camera_SetupTransformation(NULL, &(system)->matrix);                                        \
            }                                                                                               \
        } else {                                                                                            \
            Camera_SetupTransformation(NULL, NULL);                                                         \
        }                                                                                                   \
    }

static inline ParticleInfo *ParticleSystem_GetInfo(ParticleSystem *system, s32 kind)
{
    if (kind < 0) {
        return &system->info;
    }
    return &gParticleInfo[kind];
}

#define SIMPLE_AT(system, index) ((Particle *)((system)->particles + (index) * SIMPLE_PARTICLE_SIZE))

static inline void ParticleFountain_SetState(ParticleFountain *fountain, s32 state)
{
    f32 speed;
    f32 timer;

    fountain->timer = fountain->times[state] + fountain->timeVariances[state] * Misc_Rand2Float();
    fountain->system->period = fountain->periods[state];
    timer = 0.0f;
    if (timer != fountain->periods[state]) {
        timer = 0.01f;
    }
    fountain->system->timer = timer;
    fountain->system->kind = fountain->kinds[state];
    fountain->system->burst = fountain->bursts[state];
    fountain->system->speedMin = 0.5f * fountain->speeds[state];
    fountain->system->speedMax = fountain->speeds[state];
    fountain->system->radiusMin = fountain->radiusMin;
    speed = fountain->system->speedMin * fountain->system->period;
    if (speed > 0.0625f) {
        speed = 0.0625f;
    }
    fountain->system->radiusMax = speed + fountain->radiusMax;
}

STATIC void PV_vQuickSortParticleSystemListRange(ParticleSystemList *list, s32 first, s32 last)
{
    s32 i;
    s32 j;
    ParticleSystemListEntry **sorted;
    ParticleSystemListEntry **low;
    ParticleSystemListEntry **high;
    ParticleSystemListEntry *entry;
    f32 pivot;

    if (first < last) {
        i = first;
        j = last;
        sorted = list->sorted;
        low = &sorted[i];
        high = &sorted[j];
        pivot = sorted[(first + last) >> 1]->depth;
        while (i <= j) {
            while (i < last && (*low)->depth > pivot) {
                i++;
                low++;
            }
            while (first < j && (*high)->depth < pivot) {
                j--;
                high--;
            }
            if (i <= j) {
                entry = *low;
                *low = *high;
                *high = entry;
                i++;
                j--;
                low++;
                high--;
            }
        }
        if (first < j) {
            PV_vQuickSortParticleSystemListRange(list, first, j);
        }
        if (i < last) {
            PV_vQuickSortParticleSystemListRange(list, i, last);
        }
    }
}

void *ParticleSystem_GetTexture(s32 index)
{
    if (index != -1) {
        return gParticleTextureSource[index].texture;
    }
    return NULL;
}

void ParticleSystem_InitTextures(TX_TextureGroup *group)
{
    TextureID id;
    GifData data;
    s32 i;
    TX_Texture *texture;
    ParticleTextureSource *source;

    SFXUtil_InitGlobalParticleGifData();
    source = gParticleTextureSource;
    for (i = 0; i < gNumTextureSources; i++) {
        if (!gInFrontEnd || source->twoPlayer) {
            id.pos.x = source->x >> 4;
            id.pos.y = source->y >> 4;
            texture = &group->spTextures[TX_uiFindTextureIndexFromID(group, id.id)];
            source->texture = texture;
            data.dwords[1] = GS_TEX0_1;
            data.dwords[0] = ParticleTexture_GetTex0(texture, &group->spCluts[texture->clut], source->hasAlpha);
            source->tex0 = data.quad;
            data.dwords[1] = GS_TEX1_1;
            data.dwords[0] = 0x20;
            source->tex1 = data.quad;
        } else {
            source->texture = NULL;
            ZERO_QUAD(source->tex0);
            ZERO_QUAD(source->tex1);
        }
        source++;
    }
}

STATIC void ParticleSystem_PatchDependingOnNumberOfPlayers(void)
{
    Vec4 color;
    Vec4 endColor;
    Vec4 fadeTime;
    Vec4 shortFadeTime;

#define SET(v, a, b, c, d) (v).x = a, (v).y = b, (v).z = c, (v).w = d

    SET(color, 0.99f, 0.99f, 0.99f, 0.3f);
    ClearQuad(&endColor);
    Vec_SetOrigin(&fadeTime);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.25f);
    ParticleInfo_Patch(35, &color, &endColor, &fadeTime, &shortFadeTime);
    SET(color, 0.99f, 0.99f, 0.99f, 0.3f);
    ClearQuad(&endColor);
    Vec_SetOrigin(&fadeTime);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.25f);
    ParticleInfo_Patch(42, &color, &endColor, &fadeTime, &shortFadeTime);
    SET(color, 0.99f, 0.99f, 0.99f, 0.3f);
    ClearQuad(&endColor);
    SET(fadeTime, 0.0f, 0.0f, 0.0f, 2.0f);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.25f);
    ParticleInfo_Patch(43, &color, &endColor, &fadeTime, &shortFadeTime);
    SET(color, 0.65f, 0.65f, 1.0f, 0.5f);
    ClearQuad(&endColor);
    SET(fadeTime, 0.0f, 0.0f, 0.0f, 0.5f);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.25f);
    ParticleInfo_Patch(52, &color, &endColor, &fadeTime, &shortFadeTime);
    SET(color, 0.65f, 0.65f, 1.0f, 0.75f);
    ClearQuad(&endColor);
    SET(fadeTime, 0.0f, 0.0f, 0.0f, 0.5f);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.35f);
    ParticleInfo_Patch(53, &color, &endColor, &fadeTime, &shortFadeTime);
    SET(color, 0.162109375f, 0.169921875f, 0.02734375f, 0.5f);
    ClearQuad(&endColor);
    SET(fadeTime, 0.0f, 0.0f, 0.0f, 0.5f);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.25f);
    ParticleInfo_Patch(57, &color, &endColor, &fadeTime, &shortFadeTime);
    SET(color, 0.162109375f, 0.169921875f, 0.02734375f, 0.5f);
    ClearQuad(&endColor);
    SET(fadeTime, 0.0f, 0.0f, 0.0f, 0.5f);
    SET(shortFadeTime, 0.0f, 0.0f, 0.0f, 0.35f);
    ParticleInfo_Patch(58, &color, &endColor, &fadeTime, &shortFadeTime);
#undef SET
}

STATIC void ParticleInfo_Initialize(ParticleInfo *info)
{
    Vec4 scale;

    scale.x = 255.0f;
    scale.y = 255.0f;
    scale.z = 255.0f;
    scale.w = 255.0f;
    Vec_Mul(&info->endColor, &info->endColor, &scale);
    Vec_Mul(&info->color, &info->color, &scale);
    info->flags |= PI_INITIALIZED;
    info->acceleration.y = 2.0115292f * info->gravity;
    info->acceleration.x = 0.0f;
    info->acceleration.z = 0.0f;
    info->acceleration.w = 0.0f;
    if (info->gravity != 0.0f) {
        info->flags |= PI_ACCELERATES;
    }
    if (info->fadeTime.x > 0.0f) {
        info->colorSpeed.x = (info->endColor.x - info->color.x) / info->fadeTime.x;
    } else {
        info->colorSpeed.x = 0.0f;
    }
    if (info->fadeTime.y > 0.0f) {
        info->colorSpeed.y = (info->endColor.y - info->color.y) / info->fadeTime.y;
    } else {
        info->colorSpeed.y = 0.0f;
    }
    if (info->fadeTime.z > 0.0f) {
        info->colorSpeed.z = (info->endColor.z - info->color.z) / info->fadeTime.z;
    } else {
        info->colorSpeed.z = 0.0f;
    }
    if (info->fadeTime.w > 0.0f) {
        info->colorSpeed.w = (info->endColor.w - info->color.w) / info->fadeTime.w;
    } else {
        info->colorSpeed.w = 0.0f;
    }
}

void ParticleSystem_InitParticles(void)
{
    ParticleInfo *info;
    s32 i;

    ParticleSystem_PatchDependingOnNumberOfPlayers();
    info = gParticleInfo;
    for (i = 0; i < gNumParticleTypes; i++) {
        if (!(info->flags & PI_INITIALIZED)) {
            ParticleInfo_Initialize(info);
        }
        info++;
    }
}

void ParticleInfo_DownloadInstance(Resource *res)
{
    ParticleInfoDef *def;
    ParticleInfo *info;

    def = (ParticleInfoDef *)((u8 *)Resources_GetDataInBuffer(res->data, res->size, 'tACT', res->key2) - 4);
#ifndef VERSION_RELEASE
    gNbParticleInfo++;
    if (def->flags & PI_ONE_PLAYER) {
        gNb1PlayerOnlyParticleInfo++;
    }
#endif
    if ((!gSplitScreen || !(def->flags & PI_ONE_PLAYER)) && gFEData.lookBack == 1) {
        info = &gParticleInfo[def->kind];
        info->texture = def->texture;
        info->flags = def->flags;
        info->gravity = def->gravity;
        info->drag = def->drag;
        info->size = LENGTH(def->size);
        info->sizeVariance = LENGTH(def->sizeVariance);
        info->growth = LENGTH(def->growth);
        info->spin = PI * def->spin / 2048.0f;
        info->unk_20 = PI * def->unk_38 / 2048.0f;
        info->life = def->life;
        info->bounce = def->bounce;
        info->color.x = def->color[0];
        info->color.y = def->color[1];
        info->color.z = def->color[2];
        info->color.w = def->color[3];
        info->endColor.x = def->endColor[0];
        info->endColor.y = def->endColor[1];
        info->endColor.z = def->endColor[2];
        info->endColor.w = def->endColor[3];
        info->fadeTime.x = def->fadeTime[0];
        info->fadeTime.y = def->fadeTime[1];
        info->fadeTime.z = def->fadeTime[2];
        info->fadeTime.w = def->fadeTime[3];
    }
    Circular_MemFreeFunc(res);
}

void ParticleFountain_DownloadInstance(Resource *res)
{
    ParticleSystemInit init;
    ParticleFountainDef *def;
    ParticleFountain *fountain;

    def = (ParticleFountainDef *)((u8 *)Resources_GetDataInBuffer(res->data, res->size, 'tACT', res->key2) - 4);
    if ((!gSplitScreen || !(def->flags & FOUNTAIN_ONE_PLAYER)) && gFEData.lookBack == 1) {
        fountain = Circular_MemAllocFunc(sizeof(ParticleFountain), 2, OBJECT_ALIGN);
        if (!fountain) {
            Circular_MemFreeFunc(res);
            return;
        }
        ParticleSystemInit_SetupFountainBehavior(&init, def->kinds[0], def->maxParticles, PI * def->angleX / 2048.0f,
                                                 PI * def->angleY / 2048.0f, 0.0f,
                                                 PI * def->coneMax / 2048.0f,
                                                 LENGTH(def->speeds[0]));
        init.position.x = def->x;
        init.position.y = def->y;
        init.position.z = def->z;
        init.position.w = 1.0f;
        if (def->flags & FOUNTAIN_GROUND_RELATIVE) {
            init.flags |= PARTICLE_GROUND_RELATIVE;
        }
        fountain->system = ParticleSystem_Create(&init);
        if (!fountain->system) {
            Circular_MemFreeFunc(fountain);
            Circular_MemFreeFunc(res);
            return;
        }
        fountain->system->matrix.row[3].y += def->heightOffset;
        fountain->id = def->id;
        if (!def->bursts[1]) {
            def->periods[1] = 0.0f;
        }
        if (!def->bursts[0]) {
            def->periods[0] = 0.0f;
        }
        fountain->system->pitchMin = PI / 2.0f - PI * def->coneMin / 2048.0f;
        fountain->system->pitchMax = PI / 2.0f - PI * def->coneMax / 2048.0f;
        fountain->kinds[0] = def->kinds[0];
        fountain->kinds[1] = def->kinds[1];
        fountain->bursts[0] = def->bursts[0];
        fountain->bursts[1] = def->bursts[1];
        fountain->speeds[0] = LENGTH(def->speeds[0]);
        fountain->speeds[1] = LENGTH(def->speeds[1]);
        fountain->flags = def->flags;
        fountain->periods[0] = def->periods[0];
        fountain->periods[1] = def->periods[1];
        fountain->times[0] = def->time0;
        fountain->times[1] = def->time1;
        fountain->timeVariances[0] = def->timeVariance0;
        fountain->timeVariances[1] = def->timeVariance1;
        fountain->radiusMin = LENGTH(def->radiusMin);
        fountain->radiusMax = LENGTH(def->radiusMax);
#ifdef VERSION_RELEASE
        fountain->sound = def->sound;
        fountain->soundHandle = -1;
#endif
        fountain->next = gspParticleFountainList;
        gspParticleFountainList = fountain;
        fountain->state = 0;
        ParticleFountain_SetState(fountain, 0);
    }
#ifndef VERSION_RELEASE
    gNbParticleFountain++;
    if (def->flags & FOUNTAIN_ONE_PLAYER) {
        gNb1PlayerOnlyParticleFountain++;
    }
#endif
    Circular_MemFreeFunc(res);
}

#ifdef VERSION_RELEASE
void ParticleFountain_PostLoad(void)
{
    ParticleFountain *fountain;
    s32 index;
    Vec4 position;

    for (fountain = gspParticleFountainList; fountain; fountain = fountain->next) {
        if (!fountain->system->poly) {
            index = ActCar_FindNearestPoint(&fountain->system->matrix.row[3], 1);
            if (index >= 0) {
                position.x = gAICarNetwork[index].x;
                position.y = gAICarNetwork[index].y;
                position.z = gAICarNetwork[index].z;
                position.w = 1.0f;
                fountain->system->groundHeight = TrkInfo_GetTerrainInfoFunc(&fountain->system->poly, &position,
                                                                            &fountain->system->groundNormal, "UParticl.c", 0);
                fountain->system->groundNormal.w = 0.0f;
            }
        }
    }
}
#endif

void ParticleSystemInit_SetupExplosionBehavior(ParticleSystemInit *init, s32 kind, s32 count, f32 speed, f32 radius)
{
    init->type = PARTICLE_TYPE_SIMPLE;
    init->dampSpin = 0;
    init->flags = PARTICLE_STOPPING;
    init->maxParticles = count;
    init->speedMin = 0.0f;
    init->speedMax = speed;
    init->radiusMin = 0.0f;
    init->radiusMax = radius;
    init->coneMin = 0.0f;
    init->coneMax = PI / 2.0f;
    init->angleX = 0.0f;
    init->angleY = 0.0f;
    init->angleZ = 0.0f;
    init->turnSpeed = 0.0f;
    init->parent = NULL;
    init->velocity = NULL;
    init->angularVelocity = NULL;
    init->poly = NULL;
    init->period = 0.0f;
    init->kind = 0;
    init->burst = 0;
    init->models = NULL;
    init->unk_50 = 1.25f;
    ParticleSystemInit_SetDefaultParticleInfo(init, kind);
}

void ParticleSystemInit_SetupFountainBehavior(ParticleSystemInit *init, s32 kind, s32 count, f32 angleX, f32 angleY,
                                              f32 turnSpeed, f32 cone, f32 speed)
{
    init->type = PARTICLE_TYPE_SIMPLE;
    init->dampSpin = 0;
    init->flags = PARTICLE_EMIT_ROTATED | PARTICLE_EMIT_WORLD | PARTICLE_STILL_WHEN_HIDDEN | PARTICLE_NO_GROUND;
    if (count == 0) {
        count = 256;
    }
    init->maxParticles = count;
    init->period = 0.0166f;
    init->kind = kind;
    init->speedMin = speed / 2.0f;
    init->speedMax = speed;
    init->radiusMin = 0.0f;
    init->radiusMax = init->speedMax * init->period;
    init->coneMin = 0.0f;
    init->coneMax = cone / 2.0f;
    init->angleX = angleX;
    init->angleY = angleY;
    init->angleZ = 0.0f;
    init->turnSpeed = turnSpeed;
    init->parent = NULL;
    init->velocity = NULL;
    init->angularVelocity = NULL;
    init->poly = NULL;
    init->burst = 3;
    init->models = NULL;
    init->unk_50 = 1.25f;
}

void ParticleSystemInit_SetupTurboBehavior(ParticleSystemInit *init, ExhaustInfo *info, void *parent, Vec4 *velocity,
                                           Vec4 *angularVelocity, f32 pitch, f32 yaw)
{
    init->type = PARTICLE_TYPE_SIMPLE;
    init->dampSpin = 0;
    if (gInFrontEnd) {
        init->flags = PARTICLE_EMIT_ROTATED | PARTICLE_EMIT_WORLD;
    } else {
        init->flags = PARTICLE_EMIT_ROTATED | PARTICLE_EMIT_WORLD | PARTICLE_NOT_SORTED;
    }
    init->maxParticles = 30;
    init->period = 0.0f;
    init->kind = -1;
    init->speedMin = info->speed / 2.0f;
    init->speedMax = info->speed;
    init->radiusMin = 0.0f;
    init->radiusMax = 0.0625f + init->speedMax * init->period;
    init->coneMin = 0.0f;
    init->coneMax = PI / 64.0f;
    init->angleX = pitch;
    init->angleY = yaw;
    init->angleZ = 0.0f;
    init->turnSpeed = 0.0f;
    init->parent = parent;
    init->velocity = velocity;
    init->angularVelocity = angularVelocity;
    init->poly = NULL;
    init->burst = 0;
    init->models = NULL;
    ParticleSystemInit_SetDefaultParticleInfo(init, info->turboKind);
    init->unk_50 = 0.625f;
}

void ParticleSystemInit_SetupExhaustFireBehavior(ParticleSystemInit *init, ExhaustInfo *info, void *parent,
                                                 Vec4 *velocity, Vec4 *angularVelocity, f32 pitch, f32 yaw)
{
    init->type = PARTICLE_TYPE_SIMPLE;
    init->dampSpin = 0;
    if (gInFrontEnd) {
        init->flags = PARTICLE_LOCAL_MATRIX;
    } else {
        init->flags = PARTICLE_LOCAL_MATRIX | PARTICLE_NOT_SORTED;
    }
    init->maxParticles = 30;
    init->period = 0.0166f;
    init->kind = -1;
    init->speedMin = info->speed / 2.0f;
    init->speedMax = info->speed;
    init->radiusMin = 0.0f;
    init->radiusMax = 0.0625f + init->speedMax * init->period;
    init->coneMin = 0.0f;
    init->coneMax = PI / 64.0f;
    init->angleX = pitch;
    init->angleY = yaw;
    init->angleZ = 0.0f;
    init->turnSpeed = 0.0f;
    init->parent = parent;
    init->velocity = velocity;
    init->angularVelocity = angularVelocity;
    init->poly = NULL;
    init->burst = 1;
    init->models = NULL;
    ParticleSystemInit_SetDefaultParticleInfo(init, info->fireKind);
    init->unk_50 = 0.625f;
}

void ParticleSystemInit_SetupTwisterDebriBehavior(f32 speed, f32 coneMin, f32 coneMax, ParticleSystemInit *init,
                                                  s32 kind, Mat44 *parent, f32 turnSpeed, ModelResourceList *models)
{
    init->type = PARTICLE_TYPE_O3D;
    init->dampSpin = 0;
    init->flags = PARTICLE_SQRT_RADIUS | PARTICLE_LOCAL_MATRIX;
    init->maxParticles = 64;
    init->period = 0.0f;
    init->kind = kind;
    init->speedMin = speed / 4.0f;
    init->speedMax = speed;
    init->radiusMin = 0.0625f;
    init->radiusMax = 0.25f;
    init->coneMin = coneMin;
    init->coneMax = coneMax;
    init->angleX = 0.0f;
    init->angleY = 0.0f;
    init->angleZ = 0.0f;
    init->turnSpeed = turnSpeed;
    init->parent = parent;
    init->velocity = NULL;
    init->angularVelocity = NULL;
    init->poly = NULL;
    init->spinX = PI;
    init->spinY = PI / 3.0f;
    init->spinZ = PI / 7.0f;
    init->burst = 0;
    init->models = models;
    init->unk_50 = 3.125f;
}

void ParticleSystemInit_SetupTwisterDustBehavior(ParticleSystemInit *init, s32 kind, Mat44 *parent)
{
    init->type = PARTICLE_TYPE_SIMPLE;
    init->dampSpin = 0;
    init->flags = PARTICLE_SQRT_RADIUS | PARTICLE_LOCAL_MATRIX | PARTICLE_STILL_WHEN_HIDDEN;
    init->maxParticles = 600;
    init->period = 0.05f;
    init->kind = kind;
    init->speedMin = 0.44568199f;
    init->speedMax = 1.5268980f;
    init->radiusMin = 0.125f;
    init->radiusMax = 0.75f;
    init->coneMin = 3.0f * PI / 8.0f;
    init->coneMax = PI / 2.0f;
    init->angleX = 0.0f;
    init->angleY = 0.0f;
    init->angleZ = 0.0f;
    init->turnSpeed = PI;
    init->parent = parent;
    init->velocity = NULL;
    init->angularVelocity = NULL;
    init->poly = NULL;
    init->burst = 4;
    init->models = NULL;
    init->unk_50 = 3.125f;
}

void ParticleSystemInit_SetupShockwaveDustBehavior(ParticleSystemInit *init)
{
    init->type = 0;
    init->dampSpin = 0;
    init->flags = PARTICLE_STOPPING;
    init->maxParticles = 200;
    init->period = 0.0f;
    init->angleX = 0.0f;
    init->angleY = 0.0f;
    init->angleZ = 0.0f;
    init->turnSpeed = 0.0f;
    init->parent = NULL;
    init->velocity = NULL;
    init->angularVelocity = NULL;
    init->poly = NULL;
    init->models = NULL;
    init->unk_50 = 1.875f;
}

void ParticleSystemInit_SetupTwisterParticlesBehavior(ParticleSystemInit *init, s32 kind, Mat44 *parent)
{
    init->type = PARTICLE_TYPE_SIMPLE;
    init->dampSpin = 0;
    init->flags = PARTICLE_OVERWRITE | PARTICLE_EMIT_WORLD;
    init->maxParticles = 200;
    init->period = 0.1f;
    init->kind = kind;
    init->speedMin = 1.25f;
    init->speedMax = 2.5f;
    init->radiusMin = 0.125f;
    init->radiusMax = 0.375f;
    init->coneMin = PI / 4.0f;
    init->coneMax = PI / 2.0f;
    init->angleX = 0.0f;
    init->angleY = 0.0f;
    init->angleZ = 0.0f;
    init->turnSpeed = 0.0f;
    init->parent = parent;
    init->velocity = NULL;
    init->angularVelocity = NULL;
    init->poly = NULL;
    init->burst = 5;
    init->models = NULL;
    init->unk_50 = 3.125f;
}

void ParticleSystemInit_SetDefaultParticleInfo(ParticleSystemInit *init, s32 kind)
{
    Mem_cpy(&init->info, &gParticleInfo[kind], sizeof(ParticleInfo));
}

ParticleSystem *ParticleSystem_Create(ParticleSystemInit *init)
{
    ParticleSystem *system;
    Particle *particle;
    u8 *particles;
    s32 i;
    s32 size;
    Vec4 position;

    system = Circular_MemAllocFunc(sizeof(ParticleSystem), 2, OBJECT_ALIGN);
    if (!system) {
        return NULL;
    }
    system->next = NULL;
    system->models = init->models;
    if (system->models) {
        system->type = PARTICLE_TYPE_O3D;
    } else {
        system->type = init->type;
    }
    system->dampSpin = init->dampSpin;
    Mem_cpy(&system->info, &init->info, sizeof(ParticleInfo));
    if (!(system->info.flags & PI_INITIALIZED)) {
        ParticleInfo_Initialize(&system->info);
    }
    system->period = init->period;
    system->timer = init->period;
    system->kind = init->kind;
    system->burst = init->burst;
    system->flags = init->flags;
    system->poly = NULL;
    system->capacityBlocks = init->maxParticles / 32;
    if (init->maxParticles % 32) {
        system->capacityBlocks++;
    }
    system->capacity = system->capacityBlocks * 32;
    system->count = 0;
    system->first = 0;
    system->particles = Circular_MemAllocFunc(system->capacity * ParticleSystem_GetParticleSize(system), 2, OBJECT_ALIGN);
    if (!system->particles) {
        Circular_MemFreeFunc(system);
        return NULL;
    }
    system->speedMin = init->speedMin;
    system->speedMax = init->speedMax;
    system->radiusMin = init->radiusMin;
    system->radiusMax = init->radiusMax;
    system->pitchMin = PI / 2.0f - init->coneMax;
    system->pitchMax = PI / 2.0f - init->coneMin;
    size = ParticleSystem_GetParticleSize(system);
    for (i = 0; i < system->capacity; i++) {
        particles = system->particles;
        ((Particle *)(particles + i * size))->flags = P_DEAD;
    }
    system->parent = init->parent;
    system->velocity = init->velocity;
    system->angularVelocity = init->angularVelocity;
    system->polySource = init->poly;
    if (init->parent && (system->flags & PARTICLE_LOCAL_MATRIX || system->flags & PARTICLE_LOCAL_POSITION)) {
        system->flags |= PARTICLE_LOCAL;
    }
    system->spinX = init->spinX;
    system->spinY = init->spinY;
    system->spinZ = init->spinZ;
    system->angleX = init->angleX;
    system->angleY = init->angleY;
    system->angleZ = init->angleZ;
    system->turnSpeed = init->turnSpeed;
    mat44flt_EulerAngles(init->angleX, init->angleY, init->angleZ, &system->matrix);
    CopyQuad(&system->matrix.row[3], &init->position);
    if (system->parent) {
        CopyQuad(&position, &system->parent->row[3]);
    } else {
        CopyQuad(&position, &system->matrix.row[3]);
    }
    system->groundHeight = TrkInfo_GetTerrainInfoFunc(&system->poly, &position, &system->groundNormal, "UParticl.c", 3231);
    system->groundNormal.w = 0.0f;
    if (system->poly && init->flags & PARTICLE_GROUND_RELATIVE) {
        system->matrix.row[3].y = system->groundHeight;
    }
    system->largestRadius = 0.0625f;
    system->radius = 0.0625f;
    return system;
}

void ParticleSystem_Destroy(ParticleSystem *system)
{
    if (system->models) {
        ModelResourceList_Destroy(system->models);
    }
    if (system->particles) {
        Circular_MemFreeFunc(system->particles);
    }
    Circular_MemFreeFunc(system);
}

void ParticleSystem_AddParticle(ParticleSystem *system, s32 kind, const Vec4 *position, const Vec4 *velocity)
{
    ParticleInfo *info;
    Particle *particle;
    u8 *particles;
    s32 size;
    s32 index;
    Vec4 ground;

    if (!system) {
        return;
    }
    if (system->count == 0) {
        ParticleSystem_ResetCenter(system);
        if (system->parent) {
            CopyQuad(&ground, &system->parent->row[3]);
        } else {
            CopyQuad(&ground, &system->matrix.row[3]);
        }
        if (!(system->flags & PARTICLE_NO_GROUND)) {
            if (system->polySource) {
                system->poly = *system->polySource;
            } else {
                system->groundHeight = TrkInfo_GetTerrainInfoFunc(&system->poly, &ground, &system->groundNormal, "UParticl.c", 3306);
                system->groundNormal.w = 0.0f;
            }
        }
        system->radius = 0.0625f;
    }
    if (system->flags & (PARTICLE_PAUSED | PARTICLE_NOT_DRAWN)) {
        return;
    }
    if (kind == -1) {
        info = &system->info;
    } else {
        info = &gParticleInfo[kind];
    }
    if (system->flags & PARTICLE_OVERWRITE) {
        if (system->count == system->capacity) {
            if (++system->first >= system->capacity) {
                system->first = 0;
            }
            system->count--;
        }
    } else if (system->count >= system->capacity) {
        return;
    }
    size = ParticleSystem_GetParticleSize(system);
    index = system->first + system->count;
    if (index >= system->capacity) {
        index -= system->capacity;
    }
    system->count++;
    particles = system->particles;
    particle = (Particle *)(particles + index * size);
    if (info->flags & PI_RANDOM_SPIN) {
        particle->angleY = info->spin * (1.0f - 2.0f * Misc_Rand2Float());
    } else {
        particle->angleY = info->spin;
    }
    if (velocity) {
        CopyQuad(&particle->velocity, velocity);
    } else {
        ClearQuad(&particle->velocity);
    }
    if (system->flags & PARTICLE_LOCAL) {
        Vec_Sub3(&particle->position, &system->matrix.row[3], position);
        particle->position.w = 1.0f;
    } else {
        CopyQuad(&particle->position, position);
    }
    CopyQuad(&particle->color, &info->color);
    particle->life = info->life;
    particle->flags = (u16)info->flags;
    particle->unk_0C = 0.0f;
    particle->poly = system->poly;
    if (info->sizeVariance != 0.0f) {
        particle->size = info->size + 2.0f * info->sizeVariance * Misc_Rand2Float() - info->sizeVariance;
    } else {
        particle->size = info->size;
    }
    particle->halfSize = 0.5f * particle->size;
    if (info->colorSpeed.w == 0.0f) {
        particle->flags |= P_FADED_A;
    }
    if (info->colorSpeed.x == 0.0f) {
        particle->flags |= P_FADED_R;
    }
    if (info->colorSpeed.y == 0.0f) {
        particle->flags |= P_FADED_G;
    }
    if (info->colorSpeed.z == 0.0f) {
        particle->flags |= P_FADED_B;
    }
    if ((particle->flags & P_FADED) == P_FADED) {
        info->flags |= PI_LIVE_WHEN_FADED;
    }
    particle->kind = kind;
    if (system->type == PARTICLE_TYPE_O3D) {
        ((O3DParticle *)particle)->model = ModelResourceList_GetNewModel(system->models);
        particle->angleX = particle->angleY = particle->angleZ = 0.0f;
        particle->spinX = system->spinX * (1.0f - 2.0f * Misc_Rand2Float());
        particle->spinY = system->spinY * (1.0f - 2.0f * Misc_Rand2Float());
        particle->spinZ = system->spinZ * (1.0f - 2.0f * Misc_Rand2Float());
    } else if (system->type == PARTICLE_TYPE_ROTATING) {
        particle->angleX = particle->angleY = particle->angleZ = 0.0f;
        particle->spinX = system->spinX;
        particle->spinY = system->spinY;
        particle->spinZ = system->spinZ;
    } else {
        if (particle->flags & PI_RANDOM_ANGLE) {
            particle->angleX = 2.0f * PI * Misc_Rand2Float();
        } else {
            particle->angleX = 0.0f;
        }
        Particle_UpdateSinCos(particle, particle->angleX);
    }
    system->flags |= PARTICLE_STARTED;
}

STATIC void ParticleSystem_ComputeDispersionPositionAndVelocity(ParticleSystem *system, const Mat44 *matrix,
                                                                const Vec4 *velocity, Vec4 *position, Vec4 *out)
{
    f32 speed;
    f32 speedRange;
    f32 radiusRange;
    u32 bits;
    f32 cosPitch;
    f32 sinYaw;
    f32 across;
    f32 sinPitch;
    f32 angle;
    f32 cosYaw;
    f32 speedAcross;
    f32 radius;
    f32 fraction;
    f32 pitchRange;

    bits = Misc_Rand2();
    pitchRange = system->pitchMax - system->pitchMin;
    speedRange = system->speedMax - system->speedMin;
    radiusRange = system->radiusMax - system->radiusMin;
    if (speedRange > 0.0f) {
        speed = system->speedMin + speedRange * Misc_BitsToFloat(bits);
    } else {
        speed = system->speedMax;
    }
    bits = SWAP_HALVES(bits);
    fraction = Misc_BitsToFloat(bits);
    if (system->flags & PARTICLE_SQRT_RADIUS) {
        fraction = sqrtf(fraction);
    }
    if (radiusRange > 0.0f) {
        radius = system->radiusMin + radiusRange * fraction;
    } else {
        radius = system->radiusMax;
    }
    bits = Misc_Rand2();
    angle = 2.0f * PI * Misc_BitsToFloat(bits);
    SinCos(angle, &sinYaw, &cosYaw);
    bits = SWAP_HALVES(bits);
    if (pitchRange > 0.0f) {
        angle = system->pitchMin + pitchRange * Misc_BitsToFloat(bits);
    } else {
        angle = system->pitchMax;
    }
    SinCos(angle, &sinPitch, &cosPitch);
    across = radius * cosPitch;
    speedAcross = speed * cosPitch;
    position->x = across * cosYaw;
    position->y = radius * sinPitch;
    position->z = across * sinYaw;
    position->w = 1.0f;
    out->x = speedAcross * cosYaw;
    out->y = speed * sinPitch;
    out->z = speedAcross * sinYaw;
    out->w = 0.0f;
    if (velocity) {
        Vec_Add(out, out, velocity);
    }
    if (matrix) {
        Mat_Load(matrix);
        Vec_RotateLoaded(position, position);
        Vec_RotateLoaded(out, out);
    }
}

STATIC void ParticleSystem_ComputeDispersionPositionAndVelocity3DObject(ParticleSystem *system, O3DParticle *particle,
                                                                        const Mat44 *matrix, const Vec4 *velocity,
                                                                        Vec4 *position, Vec4 *out)
{
    f32 speed;
    f32 speedRange;
    f32 radius;
    f32 radiusRange;
    f32 fraction;

    speedRange = system->speedMax - system->speedMin;
    radiusRange = system->radiusMax - system->radiusMin;
    if (speedRange > 0.0f) {
        speed = system->speedMin + speedRange * Misc_Rand2Float();
    } else {
        speed = system->speedMax;
    }
    fraction = Misc_Rand2Float();
    if (system->flags & PARTICLE_SQRT_RADIUS) {
        fraction = sqrtf(fraction);
    }
    if (radiusRange > 0.0f) {
        radius = system->radiusMin + radiusRange * fraction;
    } else {
        radius = system->radiusMax;
    }
    CopyQuad(position, &particle->model->boxMin);
    Vec_Normalize3(out, position);
    Vec_AddScaled3(position, out, position, radius);
    Vec_Scale3(out, out, speed);
    out->w = 0.0f;
    if (velocity) {
        Vec_Add(out, out, velocity);
    }
    if (matrix) {
        Mat_Load(matrix);
        Vec_RotateLoaded(position, position);
        Vec_RotateLoaded(out, out);
    }
}

void ParticleSystem_AddBurst(ParticleSystem *system, s32 kind, const Vec4 *position, const Vec4 *velocity, s32 count)
{
    s32 wrappedLast;
    s32 runs;
    s32 room;
    s32 index;
    s32 size;
    s32 last;
    s32 flags;
    s32 i;
    ParticleInfo *info;
    Particle *particle;
    Mat44 *matrix;
    f32 infoSize;
    f32 variance;
    f32 range;
    u8 varies;
    Vec4 offset;
    Mat44 rotation;
    Vec4 ground;
    Vec4 cross;

    room = system->capacity - system->count;
    runs = 1;
    index = system->first;
    size = ParticleSystem_GetParticleSize(system);
    if (!system) {
        return;
    }
#ifdef VERSION_RELEASE
    if (gTimingOfDMAtoVIF1.load > 0.0f) {
        return;
    }
    if (gCpuLoadMonitoring[19] <= 90) {
        if (gCpuLoadMonitoring[19] > 80) {
            count >>= 1;
        } else if (gCpuLoadMonitoring[19] > 70) {
            count = (count * 3) >> 2;
        }
#else
    if (gCpuLoadMonitoring[19] <= 100) {
        if (gCpuLoadMonitoring[19] > 85) {
            count >>= 1;
        } else if (gCpuLoadMonitoring[19] > 70) {
            count = count * 75 / 100;
        }
#endif
    } else {
        return;
    }
    if (!count) {
        return;
    }
    if (system->count == 0) {
        ParticleSystem_ResetCenter(system);
        if (system->parent) {
            CopyQuad(&ground, &system->parent->row[3]);
        } else {
            CopyQuad(&ground, &system->matrix.row[3]);
        }
        if (!(system->flags & PARTICLE_NO_GROUND)) {
            if (system->polySource) {
                system->poly = *system->polySource;
            } else {
                system->groundHeight = TrkInfo_GetTerrainInfoFunc(&system->poly, &ground, &system->groundNormal, "UParticl.c", 3621);
                system->groundNormal.w = 0.0f;
            }
        }
        system->radius = 0.0625f;
    }
    if (system->flags & (PARTICLE_PAUSED | PARTICLE_NOT_DRAWN)) {
        return;
    }
    if (!count) {
        count = system->capacity;
    }
    if (system->flags & PARTICLE_OVERWRITE) {
        if (room < count) {
            room = count - room;
            index += room;
            if (index >= system->capacity) {
                index -= system->capacity;
            }
            system->first = index;
            system->count -= room;
        }
    } else if (room < count) {
        count = room;
    }
    if (kind == -1) {
        info = &system->info;
    } else {
        info = &gParticleInfo[kind];
    }
    infoSize = info->size;
    varies = info->sizeVariance != 0.0f;
    if (varies) {
        variance = info->sizeVariance;
        range = 2.0f * variance;
    }
    system->flags |= PARTICLE_STARTED;
    index = system->first + system->count;
    if (index >= system->capacity) {
        index -= system->capacity;
    }
    last = index + count - 1;
    if (last >= system->capacity) {
        wrappedLast = last - system->capacity;
        runs = 2;
        last = system->capacity - 1;
    }
    flags = (u16)info->flags;
    if (info->colorSpeed.w == 0.0f) {
        flags |= P_FADED_A;
    }
    if (info->colorSpeed.x == 0.0f) {
        flags |= P_FADED_R;
    }
    if (info->colorSpeed.y == 0.0f) {
        flags |= P_FADED_G;
    }
    if (info->colorSpeed.z == 0.0f) {
        flags |= P_FADED_B;
    }
    if ((flags & P_FADED) == P_FADED) {
        info->flags |= PI_LIVE_WHEN_FADED;
    }
    if (system->flags & PARTICLE_EMIT_ROTATED) {
        matrix = system->parent;
        if (matrix) {
            Mat_Load(&system->matrix);
            Mat_MulLoaded(&rotation, matrix);
            matrix = &rotation;
        } else {
            matrix = &system->matrix;
        }
    } else {
        matrix = NULL;
    }
    for (i = 0; i < runs; i++) {
        for (; index <= last; index++) {
            particle = ParticleSystem_At(system, index, size);
            particle->poly = system->poly;
            if (info->flags & PI_RANDOM_SPIN) {
                particle->angleY = info->spin * (1.0f - 2.0f * Misc_Rand2Float());
            } else {
                particle->angleY = info->spin;
            }
            if (system->type == PARTICLE_TYPE_O3D) {
                ((O3DParticle *)particle)->model = ModelResourceList_GetNewModel(system->models);
                particle->angleX = particle->angleY = particle->angleZ = 0.0f;
                particle->spinX = system->spinX;
                particle->spinY = system->spinY;
                particle->spinZ = system->spinZ;
                if (system->flags & PARTICLE_FROM_SURFACE) {
                    ParticleSystem_ComputeDispersionPositionAndVelocity3DObject(system, (O3DParticle *)particle, matrix,
                                                                                velocity, &offset, &particle->velocity);
                } else {
                    ParticleSystem_ComputeDispersionPositionAndVelocity(system, matrix, velocity, &offset,
                                                                        &particle->velocity);
                }
            } else {
                if (system->type == PARTICLE_TYPE_ROTATING) {
                    particle->angleX = particle->angleY = particle->angleZ = 0.0f;
                    particle->spinX = system->spinX;
                    particle->spinY = system->spinY;
                    particle->spinZ = system->spinZ;
                    ((RotatingParticle *)particle)->flags = 0;
                    ((RotatingParticle *)particle)->torqueX = 0.0f;
                    ((RotatingParticle *)particle)->torqueY = 0.0f;
                    ((RotatingParticle *)particle)->torqueZ = 0.0f;
                } else {
                    if (particle->flags & PI_RANDOM_ANGLE) {
                        particle->angleX = 2.0f * PI * Misc_Rand2Float();
                    } else {
                        particle->angleX = 0.0f;
                    }
                    Particle_UpdateSinCos(particle, particle->angleX);
                }
                ParticleSystem_ComputeDispersionPositionAndVelocity(system, matrix, velocity, &offset,
                                                                    &particle->velocity);
            }
            if (system->flags & PARTICLE_EMIT_WORLD) {
                if (matrix) {
                    Vec_Add(&particle->position, &matrix->row[3], &offset);
                } else {
                    if (system->parent) {
                        Vec_Add(&offset, &offset, &system->parent->row[3]);
                    }
                    Vec_Add(&particle->position, &system->matrix.row[3], &offset);
                }
            } else if (position) {
                Vec_Add(&particle->position, &offset, position);
            } else {
                CopyQuad(&particle->position, &offset);
            }
            particle->position.w = 1.0f;
            if (system->velocity) {
                if (system->angularVelocity) {
                    Vec_Cross(&cross, system->angularVelocity, &offset);
                    Vec_Add(&particle->velocity, &cross, &particle->velocity);
                }
                Vec_AddTo(&particle->velocity, &particle->velocity, system->velocity);
            }
            CopyQuad(&particle->color, &info->color);
            particle->life = info->life;
            particle->flags = flags;
            particle->unk_0C = 0.0f;
            if (varies) {
                particle->size = infoSize + range * Misc_Rand2Float() - variance;
            } else {
                particle->size = infoSize;
            }
            particle->halfSize = 0.5f * particle->size;
            particle->kind = kind;
        }
        last = wrappedLast;
        index = 0;
    }
    system->count += count;
}

STATIC void Particle_UpdateARGB(Particle *particle, const Vec4 *speed, const Vec4 *end, f32 dt)
{
    Vec4 limits[2];
    Vec4 *color = &particle->color;
    s32 flags;

    Vec_StepColor(limits, color, speed, end, dt);
    flags = particle->flags;
#define STEP(c)                                     \
    if (*(s32 *)&speed->c < 0) {                    \
        color->c = limits[0].c;                     \
    } else if (*(s32 *)&speed->c != 0) {            \
        color->c = limits[1].c;                     \
    }
    STEP(x)
    STEP(y)
    STEP(z)
    STEP(w)
#undef STEP
#define TEST(c, flag)                               \
    if (*(s32 *)&color->c == *(s32 *)&end->c) {     \
        flags |= flag;                              \
    }
    TEST(x, P_FADED_R)
    TEST(y, P_FADED_G)
    TEST(z, P_FADED_B)
    TEST(w, P_FADED_A)
#undef TEST
    particle->flags = flags;
}

STATIC void Particle_TemperatureRampARGB(Particle *particle, const Vec4 *speed, const Vec4 *end, f32 dt)
{
    Vec4 delta;
    Vec4 *color;
    s32 flags;
    f32 value;

    color = &particle->color;
    flags = particle->flags;
    Vec_Scale(&delta, speed, dt);
#define STEP(c, flag)                               \
    if (delta.c > 0.0f) {                           \
        value = color->c + delta.c;                 \
        if (value >= end->c) {                      \
            color->c = end->c;                      \
            flags |= flag;                          \
        } else {                                    \
            color->c = value;                       \
        }                                           \
    } else if (delta.c < 0.0f) {                    \
        value = color->c + delta.c;                 \
        if (value <= end->c) {                      \
            color->c = end->c;                      \
            flags |= flag;                          \
        } else {                                    \
            color->c = value;                       \
        }                                           \
    }
    STEP(w, P_FADED_A)
    if (!(flags & P_FADED_B)) {
        STEP(z, P_FADED_B)
    } else if (!(flags & P_FADED_G)) {
        STEP(y, P_FADED_G)
    } else if (!(flags & P_FADED_R)) {
        STEP(x, P_FADED_R)
    }
#undef STEP
    particle->flags = flags;
}

void ParticleSystem_Simulate(ParticleSystem *system, f32 dt)
{
    s32 lastKind;
    s32 size;
    s32 tested;
    s32 i;
    s32 index;
    s32 turn;
    TrkPoly *poly;
    s32 infoFlags;
    u8 accelerates;
    f32 farthest;
    f32 distance;
    f32 drag;
    f32 largest;
    f32 height;
    Particle *particle;
    u8 *particles;
    ParticleInfo *info;
    Vec4 change;
    Vec4 colorSpeed;
    Vec4 endColor;
    Vec4 acceleration;
    Vec4 normal;
    Vec4 ground;
    Vec4 delta;
    Vec4 position;

    lastKind = -2;
    size = ParticleSystem_GetParticleSize(system);
    tested = 0;
    if (system->flags & PARTICLE_DRAWN) {
        system->flags &= ~PARTICLE_NOT_DRAWN;
    } else {
        system->flags |= PARTICLE_NOT_DRAWN;
    }
    system->flags &= ~PARTICLE_DRAWN;
    if (system->flags & (PARTICLE_EMIT_WORLD | PARTICLE_EMIT_ROTATED) || system->flags & PARTICLE_LOCAL) {
        if (system->parent) {
            CopyQuad(&system->center, &system->parent->row[3]);
        } else {
            CopyQuad(&system->center, &system->matrix.row[3]);
        }
    } else {
        if (system->parent) {
            CopyQuad(&system->center, &system->parent->row[3]);
        } else {
            CopyQuad(&system->center, &system->matrix.row[3]);
        }
    }
    if (system->parent) {
        CopyQuad(&ground, &system->parent->row[3]);
    } else {
        CopyQuad(&ground, &system->matrix.row[3]);
    }
    if (!(system->flags & PARTICLE_NO_GROUND)) {
        if (system->polySource) {
            system->poly = *system->polySource;
        } else {
            system->groundHeight = TrkInfo_GetTerrainInfoFunc(&system->poly, &ground, &system->groundNormal, "UParticl.c", 4156);
            system->groundNormal.w = 0.0f;
        }
    }
    if (system->flags & (PARTICLE_PAUSED | PARTICLE_NOT_DRAWN) && system->flags & PARTICLE_STILL_WHEN_HIDDEN) {
        return;
    }
    if (system->count > 0) {
        if (system->turnSpeed != 0.0f) {
            system->angleX += system->turnSpeed * dt;
            mat44flt_EulerAngles(system->angleX, system->angleY, system->angleZ, &system->matrix);
        }
        index = system->first;
        farthest = 0.00390625f;
        largest = 0.0f;
        turn = 0;
        for (i = 0; i < system->count; i++) {
            particle = ParticleSystem_At(system, index, size);
            if (!(particle->flags & P_DEAD)) {
                if (!(index & 7) || i == system->count - 1) {
                    if (system->flags & PARTICLE_LOCAL) {
                        distance = particle->position.x * particle->position.x +
                                   particle->position.y * particle->position.y +
                                   particle->position.z * particle->position.z;
                    } else {
                        Vec_Sub(&delta, &particle->position, &system->center);
                        distance = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
                    }
                    if (particle->size > largest) {
                        largest = particle->size;
                    }
                    if (distance > farthest) {
                        farthest = distance;
                    }
                }
                if (lastKind != particle->kind) {
                    info = ParticleSystem_GetInfo(system, particle->kind);
                    infoFlags = info->flags;
                    drag = info->drag;
                    if (infoFlags & PI_ACCELERATES) {
                        accelerates = 1;
                    } else {
                        accelerates = 0;
                    }
                    CopyQuad(&colorSpeed, &info->colorSpeed);
                    CopyQuad(&endColor, &info->endColor);
                    CopyQuad(&acceleration, &info->acceleration);
                    lastKind = particle->kind;
                }
                if (particle->life > 0.0f) {
                    particle->life -= dt;
                    if (particle->life <= 0.0f) {
                        particle->flags |= P_DEAD;
                    }
                }
                if ((particle->flags & P_FADED) != P_FADED) {
                    if (infoFlags & PI_TEMPERATURE) {
                        Particle_TemperatureRampARGB(particle, &colorSpeed, &endColor, dt);
                    } else {
                        Particle_UpdateARGB(particle, &colorSpeed, &endColor, dt);
                    }
                } else if (!(infoFlags & PI_LIVE_WHEN_FADED)) {
                    particle->flags |= P_DEAD;
                }
                if (!(particle->flags & P_RESTING)) {
                    if (infoFlags & PI_ON_GROUND) {
                        if (particle->flags & P_NO_GROUND) {
                            particle->flags |= P_DEAD;
                            goto next;
                        }
                        if (!((turn + gFrameIndex) & 7) || !tested) {
                            if (system->flags & PARTICLE_LOCAL) {
                                CopyQuad(&position, &particle->position);
                            } else {
                                CopyQuad(&position, &particle->position);
                            }
                            height = TrkInfo_GetTerrainInfoFunc(&particle->poly, &position, &normal, "UParticl.c", 4302);
                            normal.w = 0.0f;
                            poly = particle->poly;
                            tested = 1;
                            if (!poly) {
                                particle->flags |= P_DEAD;
                                goto next;
                            }
                            if (particle->position.y < height && particle->velocity.y < 0.0f) {
                                if (infoFlags & PI_DIE_ON_GROUND) {
                                    particle->flags |= P_DEAD;
                                } else if (infoFlags & PI_STICK) {
stick:
                                    particle->position.y = height;
                                    ClearQuad(&particle->velocity);
                                    particle->angleY = 0.0f;
                                    particle->flags |= P_RESTING;
                                } else if (infoFlags & PI_BOUNCE) {
                                    if (sqrtf(particle->velocity.x * particle->velocity.x +
                                              particle->velocity.y * particle->velocity.y +
                                              particle->velocity.z * particle->velocity.z) < 0.3125f) {
                                        goto stick;
                                    }
                                    particle->position.y = height;
                                    {
                                        Vec4 *v = &particle->velocity;
                                        Vec4 *n = &normal;
                                        f32 *bounce = &info->bounce;

                                        Vec_Bounce(v, n, bounce);
                                    }
                                }
                            }
                        }
                        turn++;
                        particle->flags &= ~P_NO_GROUND;
                    }
                    if (accelerates || drag != 0.0f) {
                        if (drag != 0.0f) {
                            Vec_Scale(&change, &particle->velocity, -drag);
                        } else {
                            ClearQuad(&change);
                        }
                        if (accelerates) {
                            Vec_Add(&change, &change, &acceleration);
                        }
                        Vec_AddScaled(&particle->velocity, &change, &particle->velocity, dt);
                    }
                    particle->size += info->growth * dt;
                    particle->halfSize = 0.5f * particle->size;
                    Vec_AddScaled3(&particle->position, &particle->velocity, &particle->position, dt);
                    if (system->type == PARTICLE_TYPE_O3D) {
                        particle->angleX += particle->spinX * dt;
                        particle->angleY += particle->spinY * dt;
                        particle->angleZ += particle->spinZ * dt;
                    } else if (system->type == PARTICLE_TYPE_ROTATING) {
                        RotatingParticle *rotating = (RotatingParticle *)particle;

                        rotating->base.angleX += rotating->base.spinX * dt;
                        rotating->base.angleY += rotating->base.spinY * dt;
                        rotating->base.angleZ += rotating->base.spinZ * dt;
                        mat44flt_EulerAngles(rotating->base.angleX, rotating->base.angleY, rotating->base.angleZ,
                                             &rotating->matrix);
                        if (system->dampSpin == 1) {
                            rotating->torqueX -= 0.1f * rotating->base.spinX;
                            rotating->torqueY -= 0.1f * rotating->base.spinY;
                            rotating->torqueZ -= 0.1f * rotating->base.spinZ;
                            rotating->flags |= 1;
                        }
                        if (rotating->flags & 1) {
                            rotating->base.spinX += rotating->torqueX * dt;
                            rotating->base.spinY += rotating->torqueY * dt;
                            rotating->base.spinZ += rotating->torqueZ * dt;
                            rotating->torqueX = 0.0f;
                            rotating->torqueY = 0.0f;
                            rotating->torqueZ = 0.0f;
                            rotating->flags &= ~1;
                        }
                    } else if (particle->angleY != 0.0f) {
                        particle->angleX += particle->angleY * dt;
                        Particle_UpdateSinCos(particle, particle->angleX);
                    }
                } else if (infoFlags & PI_ON_GROUND) {
                    turn = 0;
                    tested = 0;
                    particle->flags &= ~P_NO_GROUND;
                }
            }
next:
            if (++index >= system->capacity) {
                index = 0;
            }
        }
        system->radius = largest + sqrtf(farthest);
        if (system->radius > system->largestRadius) {
            system->largestRadius = system->radius;
        }
    }
    if (system->kind != -2 && system->timer > 0.0f) {
        system->timer -= dt;
        if (system->timer <= 0.0f) {
            system->timer = system->period;
            ParticleSystem_AddBurst(system, system->kind, NULL, NULL, system->burst);
        }
    }
    if (system->count > 0) {
        while (system->count > 0) {
            particles = system->particles;
            particle = (Particle *)(particles + system->first * size);
            if (!(particle->flags & P_DEAD)) {
                break;
            }
            system->count--;
            if (++system->first >= system->capacity) {
                system->first = 0;
            }
        }
    } else if ((system->flags & (PARTICLE_STARTED | PARTICLE_STOPPING)) == (PARTICLE_STARTED | PARTICLE_STOPPING)) {
        system->flags |= PARTICLE_DESTROY;
    }
}

STATIC void ParticleSystem_RenderSimple(ParticleSystem *system, VM_Viewport *viewport)
{
    ParticleSequence sprites;
    Particle *particle;
    u8 glow;
    s32 shape;
    s64 miptbp1;
    f32 radius;
    s32 index;
    Mat44 matrix;
    ParticleInfo *info;
    f32 inner;
    Vec4 position;
    s64 tex0;
    u32 color;
    f32 edge;
    s32 flags;
    s32 count;
    TX_TextureGroup *group;
    Particle *batch;
    ParticleSequence points;
    Camera *camera;
    VP_VUPacketMgr *mgr;
    s64 clamp;
    s32 lastKind;
    s32 size;
    s32 i;
    TX_Texture *texture;

    camera = gpCurrentCamera;
    mgr = VP_spCurrentVUPacketMgr_g;
    lastKind = -2;
    if (system->flags & PARTICLE_PAUSED || system->flags & PARTICLE_NOT_DRAWN) {
        return;
    }
    if (system->count <= 0) {
        return;
    }
    ParticleSystem_SETUP_TRANSFORMATION(system, matrix);
    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetNoClip(0);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    DS_SetTransform(DS_TO_CLIP, &camera->toClip);
    DS_EnableTransform(DS_TO_CLIP, 1);
    DS_SetZMask(1);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_vAddChangingStates();
    DS_FlushStates();
    index = system->first;
    batch = SIMPLE_AT(system, index);
    count = 0;
#define SEND_BATCH()                                                    \
    if (flags & PI_SPRITE) {                                            \
        sprites.count = count;                                          \
        sprites.particles = batch;                                      \
        mgr->format->addDataSequence((VP_DataSequence *)&sprites);      \
    } else {                                                            \
        points.count = count;                                           \
        points.particles = batch;                                       \
        mgr->format->addDataSequence((VP_DataSequence *)&points);       \
    }
    for (i = 0; i < system->count; i++) {
        if (index >= system->capacity) {
            continue;
        }
        particle = SIMPLE_AT(system, index);
        if (particle->flags & PI_ON_GROUND &&
            (!particle->poly || !(viewport->visibility.entries[particle->poly->section].flags & TK_IN_VIEW))) {
            particle->flags |= P_NO_GROUND;
        }
        if (!(particle->flags & P_DEAD)) {
            if (lastKind != particle->kind) {
                info = ParticleSystem_GetInfo(system, particle->kind);
                flags = info->flags;
                if (flags & PI_SPRITE && info->sizeVariance == 0.0f) {
                    size = FloatToInt(info->size);
                } else {
                    size = 0;
                }
                if (count > 0) {
                    SEND_BATCH()
                    VP_vFlushCurrentVUData();
                }
                if (flags & (PI_GLOW | PI_GLOW_SHAPE_7 | PI_GLOW_RING | PI_GLOW_SHAPE_4 | PI_GLOW_SHAPE_5 |
                             PI_GLOW_SHAPE_6)) {
                    glow = 1;
                } else {
                    glow = 0;
                }
                if (!glow) {
                    if (!(flags & PI_SPRITE) && info->texture != -1) {
                        DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
                        texture = gParticleTextureSource[info->texture].texture;
                        group = TG_spGetTextureGroup(0);
                        tex0 = TX_GetTex0(texture, group);
                        clamp = TX_GetClamp(texture);
                        miptbp1 = TX_GetMiptbp1(texture);
                        DS_SetTexture(tex0, miptbp1, clamp);
                    } else {
                        DS_SetPrimMode(PRMODE_ABE | PRMODE_IIP);
                    }
                    if (flags & PI_ADD) {
                        DS_SetAlpha(ALPHA_ADD);
                    } else if (flags & PI_SUBTRACT) {
                        DS_SetAlpha(ALPHA_SUBTRACT);
                    } else {
                        DS_SetAlpha(ALPHA_BLEND);
                    }
                    if (flags & PI_SPRITE) {
                        DS_SetVuProgram(VU_PARTICLE);
                        DS_gspCurrentDisplayState->fadeDistance = 0.5f;
                        DS_gspCurrentDisplayState->changed |= DS_CHANGED_UNK_510;
                        VP_SetFormat(mgr, 3, &spVUPacketFormats_g[3]);
                        mgr->format->initDataSequence((VP_DataSequence *)&sprites);
                    } else {
                        DS_SetVuProgram(VU_FLAT_RECT);
                        DS_SetRectClipBox(2048.0f, 2048.0f, 2000.01f, 2000.0f);
                        DS_gspCurrentDisplayState->projection[0] = camera->aspectY * camera->invPixelRatio;
                        DS_gspCurrentDisplayState->projection[1] = camera->scaledViewRatio;
                        DS_gspCurrentDisplayState->projection[2] = camera->distance;
                        DS_gspCurrentDisplayState->projection[3] = camera->halfViewW;
                        DS_gspCurrentDisplayState->projection[4] = camera->centerX - 2048.0f;
                        DS_gspCurrentDisplayState->projection[5] = camera->centerY - 2048.0f;
                        DS_gspCurrentDisplayState->changed |= DS_CHANGED_PROJECTION;
                        VP_SetFormat(mgr, 4, &spVUPacketFormats_g[4]);
                        mgr->format->initDataSequence((VP_DataSequence *)&points);
                    }
                    DS_vAddChangingStates();
                    DS_FlushStates();
                }
                lastKind = particle->kind;
                count = 0;
                batch = SIMPLE_AT(system, index);
            }
            if (glow) {
                if (system->flags & PARTICLE_LOCAL) {
                    if (system->parent) {
                        if (system->flags & (PARTICLE_LOCAL_MATRIX | PARTICLE_LOCAL_POSITION)) {
                            Mat_Load(&matrix);
                            Vec_TransformLoaded(&position, &particle->position);
                        } else {
                            Mat_Load(&system->matrix);
                            Vec_TransformLoaded(&position, &particle->position);
                        }
                    } else {
                        Mat_Load(&system->matrix);
                        Vec_TransformLoaded(&position, &particle->position);
                    }
                } else {
                    CopyQuad(&position, &particle->position);
                }
                color = FloatToInt(particle->color.w) << 24 | FloatToInt(particle->color.z) << 16 |
                        FloatToInt(particle->color.y) << 8 | FloatToInt(particle->color.x);
                radius = particle->size / 2.0f;
                if (flags & PI_GLOW) {
                    ColGlow_AddPacked(&position, color, 0, 0.0f, radius, 1, 0.0f, 0);
                }
                if (flags & PI_GLOW_RING) {
                    edge = 0.1f * radius;
                    inner = radius - edge;
                    ColGlow_AddPacked(&position, 0, color, inner, radius, 1, 0.0f, 0);
                    inner = radius + edge;
                    ColGlow_AddPacked(&position, color, 0, radius, inner, 1, 0.0f, 0);
                }
                if (flags & (PI_GLOW_SHAPE_7 | PI_GLOW_SHAPE_4 | PI_GLOW_SHAPE_5 | PI_GLOW_SHAPE_6)) {
                    if (flags & PI_GLOW_SHAPE_7) {
                        shape = 7;
                    } else if (flags & PI_GLOW_SHAPE_6) {
                        shape = 6;
                    } else if (flags & PI_GLOW_SHAPE_5) {
                        shape = 5;
                    } else {
                        shape = 4;
                    }
                    ColGlow_AddPacked(&position, color, 0, 0.0f, radius, shape, PI / 2.0f + particle->angleX, 0);
                }
                if (++index >= system->capacity) {
                    index = 0;
                }
                batch = SIMPLE_AT(system, index);
            } else {
                count++;
                if (++index >= system->capacity) {
                    if (count > 0) {
                        SEND_BATCH()
                        VP_vFlushCurrentVUData();
                    }
                    index = 0;
                    batch = SIMPLE_AT(system, index);
                    count = 0;
                }
            }
        } else {
            if (count > 0) {
                SEND_BATCH()
                VP_vFlushCurrentVUData();
                count = 0;
            }
            if (++index >= system->capacity) {
                index = 0;
            }
            batch = SIMPLE_AT(system, index);
        }
    }
    if (count > 0) {
        SEND_BATCH()
    }
#undef SEND_BATCH
    VP_vFlushCurrentVUData();
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

STATIC void ParticleSystem_RenderRotating(ParticleSystem *system)
{
    s32 mode;
    RotatingParticle *particle;
    s32 flags;
    u128 tex0;
    s32 i;
    Mat44 matrix;
    ParticleInfo *info;
    s32 index;
    s32 lastKind;
    s32 size;
    Vec4 side;
    Vec4 up;
    Vec4 sum;
    Vec4 difference;
    Vec4 corners[4];

    lastKind = -2;
    if (system->count > 0) {
        ParticleSystem_SETUP_TRANSFORMATION(system, matrix);
        index = system->first;
        SFXUtil_GifPacket_Start();
        for (i = 0; i < system->count; i++) {
            particle = &((RotatingParticle *)system->particles)[index];
            if (!(particle->base.flags & P_DEAD)) {
                if (lastKind != particle->base.kind) {
                    info = ParticleSystem_GetInfo(system, particle->base.kind);
                    flags = info->flags;
                    if (flags & PI_SPRITE && info->sizeVariance == 0.0f) {
                        size = FloatToInt(8.0f * info->size);
                    } else {
                        size = 0;
                    }
                    if (info->texture != -1) {
                        tex0 = gParticleTextureSource[info->texture].tex0;
                    } else {
                        tex0 = QUAD_ZERO;
                    }
                    if (flags & PI_ADD) {
                        mode = 2;
                    } else if (flags & PI_SUBTRACT) {
                        mode = 3;
                    } else if (flags & PI_BLEND_100) {
                        mode = 1;
                    } else {
                        mode = 0;
                    }
                    SFXUtil_GifPacket_DefineTextureAndDrawMode(tex0, mode);
                    lastKind = particle->base.kind;
                }
                {
                    s32 order[4] = { 0, 1, 2, 3 };
                    ScreenPoint points[4];

                    Vec_Scale(&side, &particle->matrix.row[0], particle->base.size);
                    Vec_Scale(&up, &particle->matrix.row[2], particle->base.size);
                    Vec_Add(&sum, &up, &side);
                    Vec_Sub(&difference, &up, &side);
                    Vec_Add(&corners[0], &sum, &particle->base.position);
                    Vec_Add(&corners[1], &difference, &particle->base.position);
                    Vec_Sub(&corners[2], &difference, &particle->base.position);
                    Vec_Sub(&corners[3], &sum, &particle->base.position);
                    if (!Camera_ProjectPointToScreenList(NULL, corners, points, 4, 0.0f)) {
                        SFXUtil_GifPacket_AddQuad(points, order, FloatToInt(particle->base.color.x),
                                                  FloatToInt(particle->base.color.y), FloatToInt(particle->base.color.z),
                                                  FloatToInt(particle->base.color.w));
                    }
                }
            }
            if (++index >= system->capacity) {
                index = 0;
            }
        }
        SFXUtil_GifPacket_End();
    }
}

STATIC void ParticleSystem_RenderO3D(ParticleSystem *system)
{
    Mat44 matrix;
    O3DParticle *particle;
    s32 i;
    Mat44 rotation;
    Mat44 combined;
    Vec4 center;
    s32 index;

    if (system->flags & (PARTICLE_PAUSED | PARTICLE_NOT_DRAWN)) {
        return;
    }
    if (system->count <= 0) {
        return;
    }
    if (system->flags & PARTICLE_LOCAL) {
        if (system->parent) {
            if (system->flags & PARTICLE_LOCAL_MATRIX) {
                Mat_Load(&system->matrix);
                Mat_MulLoaded(&matrix, system->parent);
                Camera_SetupTransformation(NULL, &matrix);
            } else if (system->flags & PARTICLE_LOCAL_POSITION) {
                CopyQuad(&matrix.row[0], &system->matrix.row[0]);
                CopyQuad(&matrix.row[1], &system->matrix.row[1]);
                CopyQuad(&matrix.row[2], &system->matrix.row[2]);
                Vec_Add(&matrix.row[3], &system->matrix.row[3], &system->parent->row[3]);
                matrix.row[3].w = 1.0f;
                Camera_SetupTransformation(NULL, &matrix);
            } else {
                Mat_Copy(&matrix, &system->matrix);
                Camera_SetupTransformation(NULL, &matrix);
            }
        } else {
            Mat_Copy(&matrix, &system->matrix);
            Camera_SetupTransformation(NULL, &matrix);
        }
    } else {
        Camera_SetupTransformation(NULL, NULL);
    }
    index = system->first;
    for (i = 0; i < system->count; i++) {
        particle = &((O3DParticle *)system->particles)[index];
        if (!(particle->base.flags & P_DEAD)) {
            mat44flt_EulerAngles(particle->base.angleX, particle->base.angleY, particle->base.angleZ, &rotation);
            CopyQuad(&rotation.row[3], &particle->base.position);
            if (system->flags & PARTICLE_CENTER_MODELS) {
                center.x = -particle->model->boxMin.v[0];
                center.y = -particle->model->boxMin.v[1];
                center.z = -particle->model->boxMin.v[2];
                center.w = particle->model->boxMin.v[3];
                Mat_Load(&rotation);
                Vec_TransformLoaded(&rotation.row[3], &center);
            }
            if (system->flags & PARTICLE_LOCAL) {
                Mat_Load(&rotation);
                Mat_MulLoaded(&combined, &matrix);
                Object3D_boAddObjectToDisplayList(particle->model, gpCurrentCamera, &combined);
            } else {
                Object3D_boAddObjectToDisplayList(particle->model, gpCurrentCamera, &rotation);
            }
        }
        if (++index >= system->capacity) {
            index = 0;
        }
    }
}

void ParticleSystem_Render(ParticleSystem *system, VM_Viewport *viewport, s32 options)
{
#ifndef VERSION_RELEASE
    Camera_SelectCamera(viewport->camera);
#endif
    if (options & 1 && !ParticleSystem_IsInView(system, viewport)) {
        return;
    }
    system->flags |= PARTICLE_DRAWN;
    if (system->type == PARTICLE_TYPE_O3D) {
        ParticleSystem_RenderO3D(system);
    } else if (system->type == PARTICLE_TYPE_ROTATING) {
        ParticleSystem_RenderRotating(system);
    } else {
        ParticleSystem_RenderSimple(system, viewport);
    }
}

ParticleSystem *ParticleSystem_AddParticleSystem(ParticleSystemInit *init)
{
    ParticleSystem *system = ParticleSystem_Create(init);

    if (!system) {
        return NULL;
    }
    if (gParticalSystemList) {
        system->next = gParticalSystemList;
    }
    gParticalSystemList = system;
    return system;
}

void ParticleSystem_KillDeadSystems(void)
{
    ParticleSystem *next;
    ParticleSystem *system;
    ParticleSystem *prev;

    prev = NULL;
    for (system = gParticalSystemList; system; system = next) {
        next = system->next;
        if (system->flags & PARTICLE_DESTROY) {
            if (prev) {
                prev->next = next;
            } else {
                gParticalSystemList = next;
            }
            ParticleSystem_Destroy(system);
        } else {
            prev = system;
        }
    }
}

STATIC void ParticleFountain_UnPause(s32 id)
{
    ParticleFountain *fountain;

    for (fountain = gspParticleFountainList; fountain; fountain = fountain->next) {
        if (fountain->id == id) {
            fountain->flags &= ~FOUNTAIN_PAUSED;
            break;
        }
    }
}

void ParticleFountain_StartFinishLineFountains(s32 player)
{
    s32 mask;
    ParticleFountain *fountain;

    if (player >= 0 && player < 3) {
        mask = FOUNTAIN_FINISH_LINE << player;
        for (fountain = gspParticleFountainList; fountain; fountain = fountain->next) {
            if (fountain->flags & mask) {
                fountain->flags &= ~FOUNTAIN_PAUSED;
            }
        }
    }
}

void ParticleFountain_SendMail(s32 id, s32 msg, s32 arg)
{
    switch (msg) {
    case MSG_FOUNTAIN_UNPAUSE:
        ParticleFountain_UnPause(id);
        break;
    }
}

STATIC void ParticleFountain_Simulate(ParticleFountain *fountain, f32 dt)
{
    if (fountain->flags & FOUNTAIN_PAUSED) {
        return;
    }
#ifdef VERSION_RELEASE
    if (fountain->soundHandle < 0 && fountain->sound > 0) {
        fountain->soundHandle = UAudio_AddTravelSound(fountain->sound, &fountain->system->matrix.row[3], 1.0f, 1.0f);
    }
#endif
    fountain->timer -= dt;
    if (fountain->timer <= 0.0f) {
        if (!fountain->state) {
            fountain->state = 1;
            ParticleFountain_SetState(fountain, 1);
        } else {
            fountain->state = 0;
            ParticleFountain_SetState(fountain, 0);
        }
    }
    ParticleSystem_Simulate(fountain->system, dt);
}

STATIC void ParticleFountain_SimulateAll(f32 dt)
{
    ParticleFountain *fountain;

    for (fountain = gspParticleFountainList; fountain; fountain = fountain->next) {
        ParticleFountain_Simulate(fountain, dt);
    }
}

STATIC void ParticleFountain_RenderAll(ParticleSystemList *list, VM_Viewport *viewport)
{
    ParticleFountain *fountain;
    ParticleSystem *system;
    ParticleSystemListEntry *entry;
    f32 depth;

    for (fountain = gspParticleFountainList; fountain; fountain = fountain->next) {
        if (!(fountain->flags & FOUNTAIN_PAUSED)) {
            system = fountain->system;
            if (ParticleSystem_IsVisible(system, viewport, &depth)) {
                if (list->count < MAX_LISTED_SYSTEMS) {
                    entry = &list->entries[list->count];
                    entry->system = system;
                    entry->depth = depth;
                    list->sorted[list->count] = entry;
                    list->count++;
                }
            }
        }
    }
}

void ParticleSystem_UpdateAll(f32 dt)
{
    ParticleSystem *system;

    for (system = gParticalSystemList; system; system = system->next) {
        ParticleSystem_Simulate(system, dt);
    }
    ParticleFountain_SimulateAll(dt);
    ParticleSystem_KillDeadSystems();
}

void ParticleSystem_RenderAll(VM_Viewport *viewport)
{
    ParticleSystemList list;
    s32 n;
    ParticleSystemListEntry **sorted;
    ParticleSystem *system;
    ParticleSystemListEntry *entry;
    f32 depth;

    system = gParticalSystemList;
#ifdef VERSION_RELEASE
    Camera_SelectCamera(viewport->camera);
#endif
    list.count = 0;
    for (; system; system = system->next) {
        if (!(system->flags & PARTICLE_NOT_SORTED)) {
            if (ParticleSystem_IsVisible(system, viewport, &depth)) {
                if (list.count < MAX_LISTED_SYSTEMS) {
                    entry = &list.entries[list.count];
                    entry->system = system;
                    entry->depth = depth;
                    list.sorted[list.count] = entry;
                    list.count++;
                }
            }
        }
    }
    ParticleFountain_RenderAll(&list, viewport);
    PV_vQuickSortParticleSystemListRange(&list, 0, list.count - 1);
    sorted = list.sorted;
    for (n = list.count; n > 0; n--) {
#ifdef VERSION_RELEASE
        ParticleSystem_Render((*sorted)->system, viewport, 0);
#else
        ParticleSystem_Render((*sorted)->system, viewport, 1);
#endif
        sorted++;
    }
}

void ParticleSystem_InitModule(void)
{
#ifndef VERSION_RELEASE
    SFXSurfaceInit init;

    init.radiusFunc = SFXSurface_ConstantRadiusFunction;
    init.radius = 0.0625f;
    init.yawMin = 0.0f;
    init.yawMax = PI;
    init.pitchMin = 0.0f;
    init.pitchMax = 2.0f * PI;
    init.columns = 9;
    init.rows = 9;
    init.color.x = 0.248f;
    init.color.y = 0.1677500009536743f;
    init.color.z = 0.0525f;
    init.color.w = 0.25f;
    init.sideScale = 1.0f;
    init.endScale = 1.0f;
    init.unk_54 = 2;
    init.unk_58 = -1;
    init.flags = SURFACE_COLORED;
#endif
    gParticalSystemList = NULL;
    gspParticleFountainList = NULL;
#ifndef VERSION_RELEASE
    gpDebugSphere = SFXSurface_Create(&init);
#endif
}

ModelResourceList *ModelResourceList_CreateFromGlobals(s32 first, s32 last)
{
    s32 i;
    ModelResourceList *list;

    list = Circular_MemAllocFunc(sizeof(ModelResourceList), 2, OBJECT_ALIGN);
    if (!list) {
        return NULL;
    }
    list->count = last - first + 1;
    list->models = Circular_MemAllocFunc(list->count * sizeof(void *), 2, OBJECT_ALIGN);
    if (!list->models) {
        Circular_MemFreeFunc(list);
        return NULL;
    }
    for (i = 0; i < list->count; i++) {
        list->models[i] = Resources_Get('o3d ', first + i)->data;
    }
    list->next = 0;
    return list;
}

void ModelResourceList_Destroy(ModelResourceList *list)
{
    Circular_MemFreeFunc(list->models);
    Circular_MemFreeFunc(list);
}

void *ModelResourceList_GetNewModel(ModelResourceList *list)
{
    void *model = list->models[list->next++];

    if (list->next >= list->count) {
        list->next = 0;
    }
    return model;
}

GLOBAL(ParticleInfo gParticleInfo[64]);
GLOBAL(void *gpDebugSphere);
