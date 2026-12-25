/*
 * This file controls the lightning effects. A lightning system has two ends and a small
 * number of bolts. Each strike uses one free bolt and gives it a random path between the two
 * ends. The file decreases the brightness of the bolt with time, and it draws the bolt with
 * a glow at each end. The special effects module updates and draws all the systems one time
 * for each frame. No code in the game makes a lightning system, thus the list of systems
 * stays empty.
 */

#include "types.h"

#include "lldisst.h"
#include "ps2hw.h"
#include "lllist.h"
#include "lltexgrp.h"
#include "ucirc.h"
#include "ucolglow.h"
#include "umath.h"
#include "umisc.h"
#include "uparticl.h"
#include "uvupkt.h"
#include "vu0.h"
#include "vu0cross.h"
#include "ucamera.h"

typedef struct {
    Mat44 *parent;
    u8     unk_04[0xC];
    Vec4   position;
    s32    type;
    u8     unk_24[4];
    s32    glowShape;
    f32    glowSize;
} LightningEnd;
ASSERT_SIZE(LightningEnd, 0x30);

#define LIGHTNING_PARENT_POSITION 1
#define LIGHTNING_PARENT_MATRIX   2
#define LIGHTNING_ATTACHED        3

#define LIGHTNING_NO_GLOW 13

typedef struct {
    Mat44 matrix;
    Vec4  from;
    Vec4  to;
    Vec4 *points;
    s32   maxPoints;
    s32   numPoints;
    f32   life;
    f32   brightness;
    f32   flickerTimer;
    s32   flags;
    u8    unk_7C[4];
} LightningBolt;
ASSERT_SIZE(LightningBolt, 0x80);

#define BOLT_FREE 1

typedef struct Lightning {
    struct Lightning *next;
    s32            flags;
    u8             unk_08[8];
    LightningEnd   from;
    LightningEnd   to;
    u8             unk_70[0x10];
    LightningBolt *bolts;
    s32            maxBolts;
    s32            numBolts;
    u8             unk_8C[4];
    f32            flickerPeriod;
    f32            life;
    f32            dimSpeed;
    f32            fadeSpeed;
    f32            spread;
    f32            thickness;
} Lightning;

#define LIGHTNING_DESTROY 0x80000000

typedef struct {
    s32   count;
    s32   unk_04;
    Vec4 *points;
    Vec4 *color;
} CylinderSequence;

extern Camera *gpCurrentCamera;

static Lightning *gLightningList;

STATIC void Lightning_CreateBoltReferenceFrame(Mat44 *matrix, Vec4 *from, Vec4 *to, f32 spread)
{
    Vec4 up;
    Vec4 along;

    CopyQuad(&matrix->row[3], from);
    Vec_Sub(&matrix->row[2], from, to);
    Vec_Normalize(&along, &matrix->row[2]);
    if (AbsFloat(along.y) < 0.707f) {
        up.x = 0.0f;
        up.y = 1.0f;
        up.z = 0.0f;
        up.w = 0.0f;
    } else if (AbsFloat(along.x) < 0.707f) {
        up.x = 1.0f;
        up.y = 0.0f;
        up.z = 0.0f;
        up.w = 0.0f;
    } else {
        up.x = 0.0f;
        up.y = 0.0f;
        up.z = 1.0f;
        up.w = 0.0f;
    }
    Vec_CrossTo(&matrix->row[0], &along, &up);
    Vec_Normalize(&matrix->row[0], &matrix->row[0]);
    Vec_Scale(&matrix->row[0], &matrix->row[0], spread);
    Vec_CrossTo(&matrix->row[1], &matrix->row[0], &along);
}

STATIC void Lightning_GenerateBolt(LightningBolt *bolt, f32 thickness)
{
    s32 i;
    f32 dx;
    f32 z;
    f32 x;
    f32 y;
    f32 max;
    f32 step;
    f32 min;
    f32 wander;
    f32 slack;
    f32 dy;
    f32 length;

    z = 0.0f;
    x = 0.0f;
    y = 0.0f;
    step = 1.0f / (bolt->maxPoints - 1);
    bolt->numPoints = 0;
    slack = 0.0f;
    max = 2.0f * step;
    wander = 0.25f;
    min = step / 2.0f;
    for (i = 0; i < bolt->maxPoints; i++) {
        bolt->points[i].z = z;
        bolt->points[i].x = x;
        bolt->points[i].y = y;
        bolt->points[i].w = thickness;
        if (bolt->points[i].z >= 1.0f) {
            bolt->points[i].z = 1.0f;
            bolt->points[i].x = 0.0f;
            bolt->points[i].y = 0.0f;
            bolt->numPoints++;
            return;
        }
        length = min + (max - min) * Misc_Rand2Float();
        if (slack > 0.0f) {
            length += slack;
        }
        slack = step - length;
        if (slack < 0.0f) {
            slack = 0.0f;
        }
        z += length;
        if (z > 0.75f) {
            if (x > 0.0f) {
                dx = wander * -Misc_Rand2Float();
            } else {
                dx = wander * Misc_Rand2Float();
            }
            if (y > 0.0f) {
                dy = wander * -Misc_Rand2Float();
            } else {
                dy = wander * Misc_Rand2Float();
            }
        } else {
            if (x > 1.0f) {
                dx = wander * -Misc_Rand2Float();
            } else if (x < -1.0f) {
                dx = wander * Misc_Rand2Float();
            } else {
                dx = wander * (1.0f - 2.0f * Misc_Rand2Float());
            }
            if (y > 1.0f) {
                dy = wander * -Misc_Rand2Float();
            } else if (y < -1.0f) {
                dy = wander * Misc_Rand2Float();
            } else {
                dy = wander * (1.0f - 2.0f * Misc_Rand2Float());
            }
        }
        x += dx;
        y += dy;
        bolt->numPoints++;
    }
    bolt->points[bolt->numPoints - 1].z = 1.0f;
    bolt->points[bolt->numPoints - 1].x = 0.0f;
    bolt->points[bolt->numPoints - 1].y = 0.0f;
    bolt->points[bolt->numPoints - 1].w = thickness;
}

STATIC void Lightning_GetBoltPosition(LightningEnd *end, Vec4 *offset, Vec4 *out)
{
    Vec4 local;

    switch (end->type) {
    case LIGHTNING_PARENT_POSITION:
        if (end->parent) {
            Vec_Add(out, &end->position, &end->parent->row[3]);
            Vec_Add(out, offset, out);
        } else {
            Vec_Add(out, offset, &end->position);
        }
        break;
    case LIGHTNING_PARENT_MATRIX:
        Vec_Add(&local, offset, &end->position);
        Mat_Load(end->parent);
        Vec_TransformLoaded(out, &local);
        break;
    case LIGHTNING_ATTACHED:
        Vec_Add(out, offset, &end->position);
        break;
    case 0:
    default:
        CopyQuad(out, offset);
        break;
    }
    out->w = 1.0f;
}

STATIC LightningBolt *Lightning_GetFreeBolt(Lightning *system)
{
    s32 i;

    for (i = 0; i < system->maxBolts; i++) {
        if (system->bolts[i].flags & BOLT_FREE) {
            return &system->bolts[i];
        }
    }
    return NULL;
}

void Lightning_Strike(Lightning *system, Vec4 *from, Vec4 *to)
{
    Vec4 start;
    Vec4 end;
    LightningBolt *bolt;

    bolt = Lightning_GetFreeBolt(system);
    if (bolt) {
        CopyQuad(&bolt->from, from);
        CopyQuad(&bolt->to, to);
        Lightning_GetBoltPosition(&system->from, from, &start);
        Lightning_GetBoltPosition(&system->to, to, &end);
        Lightning_CreateBoltReferenceFrame(&bolt->matrix, &start, &end, system->spread);
        Lightning_GenerateBolt(bolt, system->thickness);
        bolt->life = system->life;
        bolt->brightness = 1.0f;
        bolt->flickerTimer = 0.0f;
        bolt->flags &= ~BOLT_FREE;
        system->numBolts++;
    }
}

void Lightning_Destroy(Lightning *system)
{
    s32 i;

    if (system->bolts) {
        for (i = 0; i < system->maxBolts; i++) {
            Circular_MemFreeFunc(system->bolts[i].points);
        }
        Circular_MemFreeFunc(system->bolts);
    }
    Circular_MemFreeFunc(system);
}

STATIC void Lightning_SimulateBolt(Lightning *system, LightningBolt *bolt, f32 dt)
{
    f32 half;

    if (bolt->flags & BOLT_FREE) {
        return;
    }
    bolt->life -= system->fadeSpeed * dt;
    if (bolt->life <= 0.0f) {
        bolt->flags |= BOLT_FREE;
        system->numBolts--;
    }
    if (bolt->brightness > 0.2f) {
        bolt->brightness -= system->dimSpeed * dt;
        if (bolt->brightness <= 0.2f) {
            bolt->brightness = 0.2f;
        }
    }
    bolt->flickerTimer -= dt;
    if (bolt->flickerTimer <= 0.0f) {
        half = system->flickerPeriod / 2.0f;
        bolt->flickerTimer = half + half * Misc_Rand2Float();
        bolt->brightness = 0.5f + 0.5f * Misc_Rand2Float();
    }
}

void Lightning_Simulate(Lightning *system, f32 dt)
{
    s32 i;

    for (i = 0; i < system->maxBolts; i++) {
        Lightning_SimulateBolt(system, &system->bolts[i], dt);
    }
}

STATIC void Lightning_RenderBolt(Lightning *system, LightningBolt *bolt)
{
    Mat44 matrix;
    CylinderSequence sequence;
    Vec4 color;
    Camera *camera;
    VP_VUPacketMgr *mgr;
    TX_Texture *texture;
    TX_TextureGroup *group;
    s64 tex0;
    s64 clamp;
    s64 miptbp1;

    camera = gpCurrentCamera;
    mgr = VP_spCurrentVUPacketMgr_g;
    if (bolt->numPoints <= 1 || bolt->flags & BOLT_FREE) {
        return;
    }
    if (system->from.type == LIGHTNING_ATTACHED) {
        Mat_Load(&bolt->matrix);
        Mat_MulLoaded(&matrix, system->from.parent);
    } else {
        Mat_Copy(&matrix, &bolt->matrix);
    }
    color.x = 200.0f;
    color.y = 200.0f;
    color.z = 255.0f;
    color.w = 255.0f * (bolt->life * bolt->brightness);

    DL_vSetCurrentDisplayList(1);
    DL_vSetDisplayListPosition(DL_LAST, 0.0f);
    DS_SetPrimMode(PRMODE_CTXT | PRMODE_ABE | PRMODE_TME | PRMODE_IIP);
    texture = ParticleSystem_GetTexture(20);
    group = TG_spGetTextureGroup(0);
    tex0 = TX_GetTex0(texture, group);
    clamp = TX_GetClamp(texture);
    miptbp1 = TX_GetMiptbp1(texture);
    DS_SetTexture(tex0, miptbp1, clamp);
    DS_SetAlpha(ALPHA_ADD);
    DS_SetVuProgram(VU_FLAT_CYLINDER);
    DS_SetNoClip(0);
    Camera_SetupTransformation(NULL, &matrix);
    DS_SetTransform(DS_TO_SCREEN, &camera->toScreen);
    DS_EnableTransform(DS_TO_SCREEN, 1);
    Camera_UpdateClippingPlanesWithScaleFactor(camera, NULL);
    DS_vSetCameraClippingPlanes(camera);
    DS_gspCurrentDisplayState->changed |= DS_RESTART_PROGRAM;
    DS_SetZMask(1);
    DS_SetCylinderClipBox(2048.0f, 2048.0f, 2000.01f, 2000.0f);
    DS_SetCylinderProjection(camera->distance, camera->aspectY * camera->invPixelRatio);
    DS_vAddChangingStates();
    DS_FlushStates();

    VP_SetFormat(mgr, 5, &spVUPacketFormats_g[5]);
    mgr->format->initDataSequence((VP_DataSequence *)&sequence);
    sequence.unk_04 = 1;
    sequence.count = bolt->numPoints;
    sequence.points = bolt->points;
    sequence.color = &color;
    mgr->format->addDataSequence((VP_DataSequence *)&sequence);
    VP_vFlushCurrentVUData();

    if (system->to.glowShape != LIGHTNING_NO_GLOW) {
        ScreenPointF screen;
        Vec4 point;
        Vec4 world;

        CopyQuad(&point, &bolt->points[bolt->numPoints - 1]);
        point.w = 1.0f;
        if (!Camera_ProjectPointToScreenFloat(NULL, &point, &screen) && !screen.clipped) {
            Mat_Load(&matrix);
            Vec_TransformLoaded(&world, &point);
            ColGlow_AddPacked(&world, FloatToInt(255.0f * (bolt->life * bolt->brightness)) << 24 | 0xFFD8D8, 0, 0.0f,
                              system->to.glowSize, system->to.glowShape, 0.0f, 0);
        }
    }
    if (system->from.glowShape != LIGHTNING_NO_GLOW) {
        ScreenPointF screen;
        Vec4 point;
        Vec4 world;

        CopyQuad(&point, &bolt->points[0]);
        point.w = 1.0f;
        if (!Camera_ProjectPointToScreenFloat(NULL, &point, &screen) && !screen.clipped) {
            Mat_Load(&matrix);
            Vec_TransformLoaded(&world, &point);
            ColGlow_AddPacked(&world, FloatToInt(255.0f * (bolt->life * bolt->brightness)) << 24 | 0xFFD8D8, 0, 0.0f,
                              system->from.glowSize, system->from.glowShape, PI / 2.0f, 0);
        }
    }
    DS_SetZMask(0);
    DS_vAddChangingStates();
    DS_FlushStates();
}

void Lightning_Render(Lightning *system)
{
    s32 i;

    for (i = 0; i < system->maxBolts; i++) {
        Lightning_RenderBolt(system, &system->bolts[i]);
    }
}

STATIC void Lightning_KillDeadSystems(void)
{
    Lightning *next;
    Lightning *previous = NULL;
    Lightning *system = gLightningList;

    while (system) {
        next = system->next;
        if (system->flags & LIGHTNING_DESTROY) {
            if (previous) {
                previous->next = next;
            } else {
                gLightningList = next;
            }
            Lightning_Destroy(system);
        } else {
            previous = system;
        }
        system = next;
    }
}

void Lightning_SimulateAll(f32 dt)
{
    Lightning *system;

    for (system = gLightningList; system; system = system->next) {
        Lightning_Simulate(system, dt);
    }
    Lightning_KillDeadSystems();
}

void Lightning_RenderAll(void)
{
    Lightning *system;

    for (system = gLightningList; system; system = system->next) {
        Lightning_Render(system);
    }
}

STATIC void Lightning_KillAllSystems(void)
{
    Lightning *system = gLightningList;

    while (system) {
        Lightning *next = system->next;

        Lightning_Destroy(system);
        system = next;
    }
    gLightningList = NULL;
}

void Lightning_InitModule(void)
{
    gLightningList = NULL;
}

void Lightning_CloseModule(void)
{
    Lightning_KillAllSystems();
}
